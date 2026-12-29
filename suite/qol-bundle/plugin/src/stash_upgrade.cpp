// Skorbis QoL Bundle - Stash Upgrade: a rune, gem or rejuvenation potion of the stack tabs one step up or down.
//   Shift + right click on a stack   one step up, by the recipe of the Horadric Cube: "3 Thul + 1 Chipped Topaz -> 1 Amn". The gem comes out of the stash too
//   Alt + right click on a stack     one step back down: exactly what the step up takes
// A Horadric Cube has to lie in the inventory or the stash. One click = one step.
//
// The recipes are the ones of the game's own loaded cube table, so another mod's are right too. Only plain ones count: some of the same (and gems, for a rune) make one of
// the next, no limit, no wish, no second output, no property. Every step down has to be the mirror of the one step up, else going up and down could make items out of nothing. So
// left out are: recipes that start with the same item or make the same item, rings (A makes B, B makes A), and a recipe whose result the cube also makes in another way out of
// what a step down gives back.
//
// The change itself is ONE item transaction of the loader with all counts in it (AdvancedStashChange, less here and more there), no item is ever in the hand or on the ground. The loader
// says: when the preparation fails nothing is changed, and when a change fails it tries to put everything back. That can fail too, so the counts are read before and after; should
// they ever differ from what they must be, the module stops until the next start and the log has the numbers. Both sides are counts of the same stash.
// Everything is decided on the host's game thread. A guest in a TCP/IP game has no such thread: nothing is sent, a line says so.
//
// The game itself does nothing with a right click on such a stack unless Ctrl is held (then three come out), so both clicks were free. The click is taken before the game
// sees it, but after the lists of Stash Navigation, which may lie over the stacks. SDK only: no hook, no address.
// The idea and the two clicks: d2rl-rune-gem-quick-upgrade by MadMike (MIT, see CREDITS.md). Our own code.
#include "qol.h"
#include "first_clicks.h"
#include "settings_model.h"

// an own copy of the text on the screen: the one of Identify All stands at its button
#define SkNotice SkUpgradeNotice
#include "screen_notice.h"
#undef SkNotice

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/sounds.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace In  = D2RL::Input;
namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;
namespace Tab = D2RL::DataTables;
namespace Wid = D2RL::Widgets;

constexpr const char*   Sect     = "stash_upgrade";
constexpr std::uint32_t CubeCode = Itm::MakeItemCode("box");

const D2RL::PluginContext*       Ctx       = nullptr;
const D2RL::InputService*        Input     = nullptr;
const D2RL::InventoryService*    Inventory = nullptr;
const D2RL::ItemService*         ItemSvc   = nullptr;
const D2RL::UnitService*         Units     = nullptr;
const D2RL::DataTableService*    Tables    = nullptr;
const D2RL::LocalizationService* Loc       = nullptr;
const D2RL::ChatCommandService*  Chat      = nullptr;   // null = an answer that can not be drawn is only in the log
const D2RL::SoundService*        Sound     = nullptr;   // null = no sound
bool               Listening  = false;   // there only while it is switched on
const char*                      NotReady  = "Not started";               // nullptr = the loader has everything
std::atomic_bool                 Stopped {false};                         // counts were not what they must be: off until the next start
std::atomic_uint                 Ups {0}, Downs {0}, Known {0};           // steps, recipes: for "skqol status"

auto On() noexcept -> bool { return CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }

// ---- the recipes (host's game thread) ------------------------------------------------------------------------------------------------------------------

// The cube table of D2R 3.4.95032 as D2RLoader 1.4.2 compiles it (item numbers of four bytes, so its rows are longer than the game's own). The SDK names only two of its columns; the
// others were compared with cubemain.txt, all 227 rows. The size of a row, the two columns and every item number are checked.
namespace Row {
constexpr std::size_t Size = 0x16C, Enabled = 0x00, Difficulty = 0x01, Class = 0x02, Condition = 0x03, InputCount = 0x0C, Version = 0x0E, FirstSeason = 0x10, LastSeason = 0x12;
constexpr std::size_t Input = 0x14, InputSize = 10, Inputs = 7;     // u16 flags, i32 item or kind, u8 quality (0 = any), u8 quantity (0 = 1), u16 unique or set number
constexpr std::size_t Output = 0x5E, OutputSize = 0x5B, Outputs = 3; // u16 flags, i32 item, u8 quality, u8 quantity (0 = 1), u8, u8 what it is (0 = there is none, 1 to 4 = a portal)
constexpr std::size_t Mod = 0x77, ModSize = 12, Mods = 5;            // of the first output: i32 property (-1 = none), u16 parameter, u16 least, u16 most, u8 chance
constexpr std::uint16_t IsItem = 1, IsKind = 2;                      // any other flag is a wish
constexpr std::uint8_t  AnyClass = 0xFF, MakesItem = 0xFC, MakesKind = 0xFD;   // 0xFE and 0xFF: the item that was put in, changed
constexpr std::uint16_t Expansion = 100;                             // Version: a recipe that classic characters do not have
}
template <class T> auto Rd(const std::uint8_t* row, std::size_t at) noexcept -> T {
	T v {};
	std::memcpy(&v, row + at, sizeof(T));
	return v;
}

struct Part { std::uint32_t item; int count; auto operator==(const Part&) const -> bool = default; };   // item = its class
struct Recipe { Part main, gem, out; auto operator==(const Recipe&) const -> bool = default; };           // gem.count 0 = none
struct Book {
	bool                known = false;   // looked at
	Tab::Bank           bank {};
	std::uint64_t       revision = 0;
	std::vector<Recipe> recipes;         // the ones that are used
	bool                strange = false; // not the table we know: no recipes
} Cube;

auto PlaceIs(const char* name, std::size_t offset) noexcept -> bool {
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	return Tables->getColumnInfo(Ctx, Tab::TableId::CubeMain, name, &column) != Tab::Result::Success || column.offset == offset;
}

// 0 = none of ours, 1 = rune, 2 = rejuvenation potion, from 3 on the colours of the gems. false = the game could not say
auto Family(std::uint32_t item, int& family) noexcept -> bool {
	static constexpr Inv::ItemTypeFourCC Types[] = {Inv::MakeItemTypeFourCC("rune"), Inv::MakeItemTypeFourCC("rpot"), Inv::MakeItemTypeFourCC("gema"), Inv::MakeItemTypeFourCC("gemt"),
		Inv::MakeItemTypeFourCC("gems"), Inv::MakeItemTypeFourCC("geme"), Inv::MakeItemTypeFourCC("gemr"), Inv::MakeItemTypeFourCC("gemd"), Inv::MakeItemTypeFourCC("gemz")};
	family = 0;
	int n = 0;
	for (const auto& type : Types) {
		bool yes = false;
		++n;
		if (ItemSvc->isItemClassOfType(Ctx, item, type, &yes) != Itm::Result::Success) return false;
		if (yes) { family = n; return true; }
	}
	return true;
}

enum class Look { Ours, Other, Broken, NotNow };

// why a recipe that is on is not one of ours, for the log
enum Why : std::size_t { Limit, Season, ForExpansion, SecondOutput, NoItem, Amount, Property, Wish, Sum, Shape, Reasons };
constexpr const char* WhyText[Reasons] = {"difficulty, class or condition", "season", "not for classic", "more than one output", "makes no item", "makes several", "properties", "a wish or a kind of item",
	"other number of inputs", "not some of the same for one of the next"};

auto ReadRow(const std::uint8_t* row, std::uint32_t items, Tab::Bank bank, Recipe& r, Why& why) -> Look {
	const auto other = [&why](Why reason) { why = reason; return Look::Other; };
	const auto season = [row](std::size_t at) { const auto v = Rd<std::uint16_t>(row, at); return v != 0 && v != 0xFFFF; };
	if (row[Row::Difficulty] != 0 || row[Row::Class] != Row::AnyClass || row[Row::Condition] != 0) return other(Limit);
	if (season(Row::FirstSeason) || season(Row::LastSeason)) return other(Season);
	if (bank == Tab::Bank::Classic && Rd<std::uint16_t>(row, Row::Version) >= Row::Expansion) return other(ForExpansion);
	// one output, one piece, no property on it
	for (std::size_t i = 1; i < Row::Outputs; ++i) if (row[Row::Output + i * Row::OutputSize + 9] != 0) return other(SecondOutput);
	if (row[Row::Output + 9] != Row::MakesItem) return other(NoItem);
	if (row[Row::Output + 7] > 1) return other(Amount);
	for (std::size_t i = 0; i < Row::Mods; ++i) {
		const std::size_t at = Row::Mod + i * Row::ModSize;
		if (Rd<std::int32_t>(row, at) != -1 && std::any_of(row + at, row + at + 11, [](std::uint8_t b) { return b != 0; })) return other(Property);
	}
	const auto out = Rd<std::int32_t>(row, Row::Output + 2);
	if (out < 0 || static_cast<std::uint32_t>(out) >= items) return Look::Broken;
	std::vector<Part> in;
	int               all = 0;
	for (std::size_t i = 0; i < Row::Inputs; ++i) {
		const std::size_t at    = Row::Input + i * Row::InputSize;
		const auto        flags = Rd<std::uint16_t>(row, at);
		if ((flags & (Row::IsItem | Row::IsKind)) == 0) continue;
		const auto item = Rd<std::int32_t>(row, at + 2);
		if (flags != Row::IsItem || item == -1 || row[at + 6] != 0) return other(Wish);
		if (item < 0 || static_cast<std::uint32_t>(item) >= items) return Look::Broken;
		const int  count = (std::max)(1, static_cast<int>(row[at + 7]));
		const auto same  = std::find_if(in.begin(), in.end(), [item](const Part& p) { return p.item == static_cast<std::uint32_t>(item); });
		if (same != in.end()) same->count += count;
		else in.push_back({static_cast<std::uint32_t>(item), count});
		all += count;
	}
	if (all != row[Row::InputCount]) return other(Sum);
	if (in.empty() || in.size() > 2) return other(Shape);
	int made = 0, first = 0, second = 0;
	if (!Family(static_cast<std::uint32_t>(out), made) || !Family(in[0].item, first) || (in.size() == 2 && !Family(in[1].item, second))) return Look::NotNow;
	if (in.size() == 2 && first != 1) {   // the rune first
		std::swap(in[0], in[1]);
		std::swap(first, second);
	}
	if (made == 0 || first != made || in[0].count < 2 || in[0].item == static_cast<std::uint32_t>(out) || (in.size() == 2 && (made != 1 || second < 3))) return other(Shape);
	r = {in[0], in.size() == 2 ? in[1] : Part {0, 0}, {static_cast<std::uint32_t>(out), 1}};
	return Look::Ours;
}

// Any recipe that is on, also one of a ladder, a class or with a wish: what it takes and what it makes, for the look at ways around ours
struct Kind { bool known = false; Inv::ItemTypeFourCC type {}; int count = 0; };   // known false = could be anything
struct Way {
	std::vector<Part> in;
	std::vector<Kind> inKinds, outKinds;
	std::vector<std::uint32_t> out;
	bool   plain = false;   // it is `same`
	Recipe same {};
};

// the code of a row of ItemTypes: four bytes of the row that lead back to it
auto KindOf(Tab::Bank bank, std::int32_t type, int count) noexcept -> Kind {
	Tab::RowView row {}, back {};
	row.structSize = back.structSize = Tab::RowViewSize;
	if (type < 0 || Tables->getRow(Ctx, bank, Tab::TableId::ItemTypes, static_cast<std::uint32_t>(type), &row) != Tab::Result::Success || row.row == nullptr) return {false, {}, count};
	for (std::size_t at = 0; at + 4 <= row.rowSize; ++at) {
		const auto code = Rd<std::uint32_t>(static_cast<const std::uint8_t*>(row.row), at);
		if (code == 0 || Tables->findRowByCode(Ctx, bank, Tab::TableId::ItemTypes, code, &back) != Tab::Result::Success || back.rowIndex != static_cast<std::uint32_t>(type)) continue;
		Kind kind {true, {}, count};
		for (int i = 0; i < 4; ++i) if (const char c = static_cast<char>((code >> (8 * i)) & 0xFF); c != ' ') kind.type.value[i] = c;
		return kind;
	}
	return {false, {}, count};
}
auto IsOf(std::uint32_t item, const Kind& kind) noexcept -> bool {   // not sure = yes
	bool yes = true;
	return !kind.known || ItemSvc->isItemClassOfType(Ctx, item, kind.type, &yes) != Itm::Result::Success || yes;
}

auto ReadWay(const std::uint8_t* row, Tab::Bank bank) -> Way {
	Way way;
	for (std::size_t i = 0; i < Row::Inputs; ++i) {
		const std::size_t at    = Row::Input + i * Row::InputSize;
		const auto        flags = Rd<std::uint16_t>(row, at);
		const auto        item  = Rd<std::int32_t>(row, at + 2);
		const int         count = (std::max)(1, static_cast<int>(row[at + 7]));
		if ((flags & Row::IsKind) != 0) way.inKinds.push_back(KindOf(bank, item, count));
		else if ((flags & Row::IsItem) != 0 && item < 0) way.inKinds.push_back({false, {}, count});
		else if ((flags & Row::IsItem) != 0) way.in.push_back({static_cast<std::uint32_t>(item), count});
	}
	for (std::size_t i = 0; i < Row::Outputs; ++i) {
		const std::size_t at   = Row::Output + i * Row::OutputSize;
		const auto        item = Rd<std::int32_t>(row, at + 2);
		if (row[at + 9] == Row::MakesItem && item >= 0) way.out.push_back(static_cast<std::uint32_t>(item));
		else if (row[at + 9] == Row::MakesKind) way.outKinds.push_back(KindOf(bank, item, 1));
	}
	return way;
}

// Does the cube make r's result also out of something that steps down from it give back? An item it names: yes, however many. A kind of item ("any rune"): only when it can take
// fewer of ours than the steps down give, for "3 healing + 3 mana potions + gem = Full Rejuvenation" could be filled with six Rejuvenation Potions, and that is no gain.
auto WayAround(const Recipe& r, const std::vector<Recipe>& all, const std::vector<Way>& ways) -> bool {
	std::vector<Part> back;
	const Recipe*     step   = &r;
	std::int64_t      amount = 1;
	for (std::size_t i = 0; step != nullptr && i <= all.size(); ++i) {
		if (step->gem.count > 0) back.push_back({step->gem.item, step->gem.count});
		amount = (std::min)(amount * step->main.count, std::int64_t {1000000});
		back.push_back({step->main.item, static_cast<int>(amount)});
		const auto below = std::find_if(all.begin(), all.end(), [step](const Recipe& o) { return o.out.item == step->main.item; });
		step = below != all.end() ? &*below : nullptr;
	}
	return std::any_of(ways.begin(), ways.end(), [&](const Way& way) {
		if (way.plain && way.same == r) return false;
		if (std::find(way.out.begin(), way.out.end(), r.out.item) == way.out.end()
			&& std::none_of(way.outKinds.begin(), way.outKinds.end(), [&r](const Kind& k) { return IsOf(r.out.item, k); })) return false;
		return std::any_of(back.begin(), back.end(), [&way](const Part& b) {
			if (std::any_of(way.in.begin(), way.in.end(), [&b](const Part& p) { return p.item == b.item; })) return true;
			int taken = 0;
			for (const auto& k : way.inKinds) if (IsOf(b.item, k)) taken += k.count;
			return taken > 0 && taken < b.count;
		});
	});
}

// Steps up from r's result that end at r's start: "3 A = B, 3 B = A". A step down in such a ring makes more and more
auto InRing(const Recipe& r, const std::vector<Recipe>& all) -> bool {
	std::uint32_t item = r.out.item;
	for (std::size_t i = 0; i <= all.size(); ++i) {
		if (item == r.main.item) return true;
		const auto next = std::find_if(all.begin(), all.end(), [item](const Recipe& o) { return o.main.item == item; });
		if (next == all.end()) return false;
		item = next->out.item;
	}
	return true;
}

// the bytes of a row, for the log
auto Bytes(const std::uint8_t* row) -> std::string {
	static constexpr char Digits[] = "0123456789abcdef";
	std::string s;
	for (std::size_t i = 0; i < Row::Size; ++i) {
		s += Digits[row[i] >> 4U];
		s += Digits[row[i] & 15U];
		if (i % 4 == 3) s += ' ';
	}
	return s;
}

// No recipe at all is never right: "3 El = Eld" as the table has it, or the first recipe that is on
void LogRow(const Tab::TableView& cube, Tab::Bank bank) {
	Tab::RowView el {}, eld {};
	el.structSize = eld.structSize = Tab::RowViewSize;
	const bool known = Tables->findRowByCode(Ctx, bank, Tab::TableId::Items, Itm::MakeItemCode("r01"), &el) == Tab::Result::Success
		&& Tables->findRowByCode(Ctx, bank, Tab::TableId::Items, Itm::MakeItemCode("r02"), &eld) == Tab::Result::Success;
	const std::uint8_t* found = nullptr;
	const auto*         row   = static_cast<const std::uint8_t*>(cube.rows);
	std::uint32_t       number = 0;
	bool                right  = false;
	for (std::uint32_t i = 0; i < cube.rowCount && !right; ++i, row += cube.rowSize) {
		if (row[Row::Enabled] == 0) continue;
		right = known && Rd<std::uint32_t>(row, Row::Input + 2) == el.rowIndex && Rd<std::uint32_t>(row, Row::Output + 2) == eld.rowIndex;
		if (found != nullptr && !right) continue;
		found  = row;
		number = i;
	}
	if (found == nullptr) { Ctx->LogInfo("Stash Upgrade: no row of the cube table is on."); return; }
	Ctx->LogInfo(("Stash Upgrade: row " + std::to_string(number) + (right ? " (3 El = Eld): " : " (the first one that is on, 3 El = Eld was not found): ")).c_str());
	const std::string bytes = Bytes(found);
	for (std::size_t at = 0; at < bytes.size(); at += 144) Ctx->LogInfo(("  " + bytes.substr(at, 144)).c_str());   // 64 bytes a line
}

// false = ask again later: the tables load
auto ReadCube(Tab::Bank bank) -> bool {
	Tab::TableView cube {}, items {};
	cube.structSize = items.structSize = Tab::TableViewSize;
	if (Tables->getTable(Ctx, bank, Tab::TableId::CubeMain, &cube) != Tab::Result::Success || Tables->getTable(Ctx, bank, Tab::TableId::Items, &items) != Tab::Result::Success) return false;
	if (Cube.known && Cube.bank == bank && Cube.revision == cube.revision) return true;
	Book book;
	book.known    = true;
	book.bank     = bank;
	book.revision = cube.revision;
	book.strange  = cube.rows == nullptr || cube.rowSize != Row::Size || !PlaceIs("enabled", Row::Enabled) || !PlaceIs("numinputs", Row::InputCount);
	std::vector<Recipe> all;
	std::vector<Way>    ways;
	std::uint32_t       enabled = 0, left[Reasons] {};
	const auto* row = static_cast<const std::uint8_t*>(cube.rows);
	for (std::uint32_t i = 0; i < cube.rowCount && !book.strange; ++i, row += cube.rowSize) {
		if (row[Row::Enabled] == 0) continue;
		Recipe     r {};
		Why        why  = Shape;
		const Look look = ReadRow(row, items.rowCount, bank, r, why);
		if (look == Look::NotNow) return false;
		++enabled;
		if (look == Look::Other) ++left[why];
		book.strange = look == Look::Broken;
		if (look == Look::Ours && std::find(all.begin(), all.end(), r) == all.end()) all.push_back(r);
		ways.push_back(ReadWay(row, bank));
		ways.back().plain = look == Look::Ours;
		ways.back().same  = r;
	}
	if (!book.strange) {
		std::vector<Recipe> single;
		for (const auto& r : all)
			if (std::count_if(all.begin(), all.end(), [&r](const Recipe& o) { return o.main.item == r.main.item || o.out.item == r.out.item; }) == 1) single.push_back(r);
		for (const auto& r : single) if (!InRing(r, single) && !WayAround(r, single, ways)) book.recipes.push_back(r);
	}
	Ctx->LogInfo(("Stash Upgrade: " + (book.strange ? std::string("the cube table of this game version is different, no recipe is used.")
		: std::to_string(book.recipes.size()) + " recipes for one step up and back, " + std::to_string(all.size() - book.recipes.size()) + " left out because the way up and down would not be the same.")).c_str());
	std::string reasons;
	for (std::size_t i = 0; i < Reasons; ++i) if (left[i] != 0) reasons += (reasons.empty() ? "" : ", ") + std::string(WhyText[i]) + " " + std::to_string(left[i]);
	Ctx->LogInfo(("Stash Upgrade: the cube table has " + std::to_string(cube.rowCount) + " rows of " + std::to_string(cube.rowSize) + " bytes, " + std::to_string(enabled) + " are on, " + std::to_string(all.size())
		+ " are simple ones. The others: " + (reasons.empty() ? std::string("none") : reasons) + ".").c_str());
	if (book.recipes.empty() && cube.rows != nullptr && cube.rowSize == Row::Size) LogRow(cube, bank);
	Known.store(static_cast<unsigned>(book.recipes.size()));
	Cube = std::move(book);
	return true;
}

// The code of an item ("r10"), for its name. The SDK gives no such column: its place in a row is where the row of the clicked item has its code, and where the
// codes of the other items lead back to their own rows. 0 = not found
auto CodeOf(Tab::Bank bank, std::uint32_t known, std::uint32_t knownCode, std::uint32_t item) noexcept -> std::uint32_t {
	if (item == known) return knownCode;
	Tab::TableView items {};
	items.structSize = Tab::TableViewSize;
	if (Tables->getTable(Ctx, bank, Tab::TableId::Items, &items) != Tab::Result::Success || items.rows == nullptr || known >= items.rowCount || item >= items.rowCount) return 0;
	const auto* rows = static_cast<const std::uint8_t*>(items.rows);
	const auto* from = rows + static_cast<std::size_t>(known) * items.rowSize;
	const auto* to   = rows + static_cast<std::size_t>(item) * items.rowSize;
	for (std::size_t at = 0; at + 4 <= items.rowSize; ++at) {
		if (Rd<std::uint32_t>(from, at) != knownCode) continue;
		const auto   code = Rd<std::uint32_t>(to, at);
		Tab::RowView row {};
		row.structSize = Tab::RowViewSize;
		if (code != 0 && Tables->findRowByCode(Ctx, bank, Tab::TableId::Items, code, &row) == Tab::Result::Success && row.rowIndex == item) return code;
	}
	return 0;
}

// ---- one step (host's game thread) ---------------------------------------------------------------------------------------------------------------------

enum class Say { Done, NoRecipe, NoCube, Short, Full, NoTab, NoStack, Busy, Refused, Stopped };
struct Named { std::uint32_t code; int count; };
struct Answer { Say say = Say::Refused; bool up = true; std::vector<Named> in, out; Named full {}; };   // in -> out; full = the stack without room (count = what it holds at most) or the one that is not there yet

struct Line { std::uint32_t item; int change; std::uint32_t before = 0; };   // a stack of the stash

auto Entry(D2RL::UnitHandle player, std::uint32_t item, Inv::AdvancedStashEntry& entry) noexcept -> Inv::Result {
	entry = {};
	entry.structSize = Inv::AdvancedStashEntrySize;
	return Inventory->getAdvancedStashEntry(Ctx, player, item, &entry);
}

auto __cdecl FindCube(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* userData) noexcept -> Inv::IterationAction {
	if (item == nullptr || item->code != CubeCode) return Inv::IterationAction::Continue;
	*static_cast<bool*>(userData) = true;
	return Inv::IterationAction::Stop;
}
auto HasCube(D2RL::PlayerHandle player, D2RL::UnitHandle unit) noexcept -> bool {
	bool found = false;
	(void)Inventory->forEachItemOfUnit(Ctx, unit, Itm::ContainerBit(Itm::ItemContainer::Inventory) | Itm::ContainerBit(Itm::ItemContainer::PersonalStash), FindCube, &found, nullptr);
	if (found) return true;
	const Inv::ItemFilter shared {.structSize = Inv::ItemFilterSize, .flags = 0, .containerMask = Itm::ContainerBit(Itm::ItemContainer::SharedStash), .reserved = 0};
	(void)Inventory->forEachInventoryItem(Ctx, player, &shared, FindCube, &found);
	return found;
}

auto CodeText(std::uint32_t code) -> std::string {
	std::string s;
	for (int i = 0; i < 4; ++i) if (const char c = static_cast<char>((code >> (8 * i)) & 0xFF); c > ' ') s += c;
	return s;
}

void Step(std::uint32_t code, Answer& answer) {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
	Tab::Bank          bank   = Tab::Bank::Rotw;
	Tab::RowView       row {};
	row.structSize = Tab::RowViewSize;
	if (StashChronicleOnly() || Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success || Units->handleFromPlayer(Ctx, player, &unit) != D2RL::Units::Result::Success
		|| Tables->getUnitBank(Ctx, unit, &bank) != Tab::Result::Success) return;
	if (Tables->findRowByCode(Ctx, bank, Tab::TableId::Items, code, &row) != Tab::Result::Success || !ReadCube(bank)) { answer.say = Say::Busy; return; }
	const std::uint32_t item   = row.rowIndex;
	const auto          recipe = std::find_if(Cube.recipes.begin(), Cube.recipes.end(), [&](const Recipe& r) { return (answer.up ? r.main.item : r.out.item) == item; });
	if (recipe == Cube.recipes.end()) { answer.say = Say::NoRecipe; return; }

	// what goes out first, then what comes in; every stack once
	const int         sign = answer.up ? 1 : -1;
	std::vector<Line> lines {{recipe->main.item, -sign * recipe->main.count}};
	if (recipe->gem.count > 0) lines.push_back({recipe->gem.item, -sign * recipe->gem.count});
	lines.insert(answer.up ? lines.end() : lines.begin(), Line {recipe->out.item, sign * recipe->out.count});
	for (const auto& l : lines) (l.change < 0 ? answer.in : answer.out).push_back({CodeOf(bank, item, code, l.item), l.change < 0 ? -l.change : l.change});

	if (!HasCube(player, unit)) { answer.say = Say::NoCube; return; }
	for (auto& l : lines) {
		Inv::AdvancedStashEntry entry {};
		const auto              read = Entry(unit, l.item, entry);
		if (read == Inv::Result::Unavailable && l.change > 0) { answer.full = {CodeOf(bank, item, code, l.item), 0}; continue; }   // no stack yet: the loader (1.4.2) refuses that, only an item can make one
		if (read == Inv::Result::Unavailable) { answer.say = Say::Short; return; }   // never had one
		if (read != Inv::Result::Success || (entry.flags & Inv::AdvancedStashTabAvailable) == 0
			|| (entry.flags & (Inv::AdvancedStashRemoveOnly | Inv::AdvancedStashPreviousSeason)) != 0) { answer.say = Say::NoTab; return; }
		l.before = entry.count;
		if (l.change < 0 && entry.count < static_cast<std::uint32_t>(-l.change)) { answer.say = Say::Short; return; }
		if (l.change > 0 && (entry.count > entry.capacity || entry.capacity - entry.count < static_cast<std::uint32_t>(l.change))) {
			answer.say  = Say::Full;
			answer.full = {CodeOf(bank, item, code, l.item), static_cast<int>(entry.capacity)};
			return;
		}
	}

	std::vector<Itm::ExistingItemOperation> ops;
	for (const auto& l : lines) {
		Itm::ExistingItemOperation op {};
		op.structSize  = Itm::ExistingItemOperationSize;
		op.kind        = Itm::ExistingItemOperationKind::AdvancedStashChange;
		op.item        = D2RL::InvalidItemHandle;
		op.stashChange = {l.item, l.change};
		ops.push_back(op);
	}
	const Itm::ExistingItemTransaction tx {Itm::ExistingItemTransactionSize, 0, player, static_cast<std::uint32_t>(ops.size()), 0, ops.data()};
	Itm::ExistingItemTransactionResult result {};
	result.structSize = Itm::ExistingItemTransactionResultSize;
	const auto r = ItemSvc->executeExistingItemTransaction(Ctx, &tx, &result);

	// the counts say what happened, not the answer alone
	bool        moved = true, still = true;
	std::string log;
	for (const auto& l : lines) {
		Inv::AdvancedStashEntry entry {};
		const auto              read = Entry(unit, l.item, entry);
		const bool              seen = read == Inv::Result::Success || (read == Inv::Result::Unavailable && (l.before == 0 || static_cast<std::int64_t>(l.before) + l.change == 0));   // no stack = none
		const std::uint32_t     now  = read == Inv::Result::Success ? entry.count : 0;
		moved = moved && seen && static_cast<std::int64_t>(now) == static_cast<std::int64_t>(l.before) + l.change;
		still = still && seen && now == l.before;
		log += (log.empty() ? "" : ", ") + CodeText(CodeOf(bank, item, code, l.item)) + " " + std::to_string(l.before) + " -> " + (seen ? std::to_string(now) : std::string("?"));
	}
	const std::string number = " (result " + std::to_string(static_cast<unsigned>(r)) + ")";
	const std::string way    = answer.up ? "up" : "down";
	if (moved) {
		(answer.up ? Ups : Downs).fetch_add(1);
		answer.say = Say::Done;
		Ctx->LogInfo(("Stash Upgrade: one step " + way + ": " + log + (r == Itm::Result::Success ? "." : number + ".")).c_str());
	} else if (still && r != Itm::Result::Success) {
		answer.say = r == Itm::Result::Busy ? Say::Busy : answer.full.code != 0 ? Say::NoStack : Say::Refused;
		Ctx->LogInfo(("Stash Upgrade: one step " + way + " refused" + number + ", nothing changed: " + log + ".").c_str());
	} else {
		Stopped.store(true);
		answer.say = Say::Stopped;
		Ctx->LogInfo(("Stash Upgrade: STOPPED until the next start, the counts are not what they must be after one step " + way + number + ": " + log + ".").c_str());
	}
}

// ---- the answer (UI thread) ----------------------------------------------------------------------------------------------------------------------------

struct Spot { Wid::WidgetHandle panel = Wid::InvalidHandle, box = Wid::InvalidHandle, slot = Wid::InvalidHandle; } Clicked;   // the stack of the last click
bool                Below = false;   // the text stands under the stack: the game's tooltip is above it
std::mutex          AnswerLock;
std::vector<Answer> Answers;

auto Shown(Wid::WidgetHandle widget) noexcept -> bool {
	Wid::State state {};
	return widget != Wid::InvalidHandle && Widgets->getWidgetState(Ctx, widget, &state) == Wid::Result::Success && state.visible;
}

// Where the text belongs: over the stack, or under it when the item's tooltip is over it. Gone when the stack is not on the screen any more
auto Place(Wid::ScreenRect& rect) noexcept -> bool {
	if (!Shown(Clicked.panel) || !Shown(Clicked.box) || !Shown(Clicked.slot) || Widgets->getWidgetScreenRect(Ctx, Clicked.slot, &rect) != Wid::Result::Success || rect.width <= 0) return false;
	float l = 0, t = 0, r = 0, b = 0;
	if (TipBoxReal(l, t, r, b, 200)) Below = t + b < 2 * rect.y + rect.height;
	if (Below) {   // from the top of the screen on: no room above it, so the text goes below
		rect.height += rect.y;
		rect.y = 0;
	}
	return true;
}

// the item's name without colour codes and the grammar mark some languages have in front ("[fs]"); "Tal", not "Tal Rune"
auto Name(std::uint32_t code) -> std::string {
	char text[512] {};
	if (code == 0 || Loc->getStringByKey(Ctx, ("d2r:" + CodeText(code)).c_str(), text, sizeof(text), nullptr) != D2RL::Localization::Result::Success) return CodeText(code);
	const std::string_view s = text;
	std::string            out;
	const auto at = [&s](std::size_t i) { return i < s.size() ? static_cast<unsigned char>(s[i]) : 0; };
	for (std::size_t i = 0; i < s.size();) {
		if (at(i) == 0xEE && at(i + 1) == 0x81 && at(i + 2) == 0xBE) { i += 4; continue; }
		if (at(i) == 0xC3 && at(i + 1) == 0xBF && at(i + 2) == 'c') { i += 4; continue; }
		out += s[i++];
	}
	while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
	if (const auto line = out.rfind('\n'); line != std::string::npos) out.erase(0, line + 1);
	if (!out.empty() && out.front() == '[') if (const auto end = out.find(']'); end != std::string::npos && end <= 4) out.erase(0, end + 1);
	out.erase(0, (std::min)(out.find_first_not_of(' '), out.size()));
	if (constexpr std::string_view rune = " Rune"; out.size() > rune.size() && out.ends_with(rune)) out.resize(out.size() - rune.size());
	return out.empty() ? CodeText(code) : out;
}
auto List(const std::vector<Named>& items) -> std::string {
	std::string s;
	for (const auto& i : items) s += (s.empty() ? "" : " + ") + std::to_string(i.count) + " " + Name(i.code);
	return s;
}

auto Text(const Answer& a) -> std::string {
	switch (a.say) {
	case Say::Done:     return List(a.in) + " -> " + List(a.out);
	case Say::NoRecipe: return a.up ? "No simple cube recipe takes this one step up" : "No step back down from this";
	case Say::NoCube:   return "You need a Horadric Cube in the inventory or the stash";
	case Say::Short:    return "Not enough in the stash: it takes " + List(a.in);
	case Say::Full:     return Name(a.full.code) + ": the stack is full (" + std::to_string(a.full.count) + "). Nothing changed";
	case Say::NoStack:  return "The stash has no " + Name(a.full.code) + " yet: put one in first. Nothing changed";
	case Say::NoTab:    return "This stack can not be changed";
	case Say::Busy:     return "Not possible right now, try again. Nothing changed";
	case Say::Refused:  return "D2RLoader refused it. Nothing changed";
	case Say::Stopped:  return "Something is wrong with the counts. Stash Upgrade is off until you start the game again, the log has the numbers";
	}
	return {};
}

void Tell(const std::string& text) noexcept {
	if (!SkUpgradeNotice::Show(text) && Chat != nullptr) (void)Chat->postLocalLine(Ctx, text.c_str());
}

// what the game plays when such an item falls down
void Play(const Answer& a) noexcept {
	if (Sound == nullptr || a.out.empty()) return;
	const char first = static_cast<char>(a.out.front().code & 0xFF), second = static_cast<char>((a.out.front().code >> 8) & 0xFF);
	D2RL::Sounds::SoundRequest request {};
	request.structSize = D2RL::Sounds::SoundRequestSize;
	request.kind       = D2RL::Sounds::SoundKind::Name;
	request.name       = first == 'r' && second == 'v' ? "item_potion" : first == 'r' ? "item_rune" : first == 's' ? "item_monsterbone" : "item_gem";
	request.source     = D2RL::InvalidUnitHandle;
	request.volume     = 1.0f;
	(void)Sound->playSound(Ctx, &request, nullptr);
}

void __cdecl TellAnswers(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<Answer> all;
		{
			const std::lock_guard<std::mutex> hold(AnswerLock);
			all.swap(Answers);
		}
		if (all.empty()) return;
		Tell(Text(all.back()));   // a click that came sooner has its line in the log
		if (all.back().say == Say::Done) Play(all.back());
	} catch (...) {}
}

// Host's game thread. What was clicked comes with the call: nothing to remember, and the loader throws a call away when its game is over
constexpr std::uintptr_t UpBit = std::uintptr_t {1} << 32U;
static_assert(sizeof(std::uintptr_t) == 8);
void __cdecl Work(const D2RL::PluginContext*, void* userData) noexcept {
	try {
		const auto what = reinterpret_cast<std::uintptr_t>(userData);
		Answer     answer;
		answer.up = (what & UpBit) != 0;
		if (Stopped.load()) answer.say = Say::Stopped;
		else Step(static_cast<std::uint32_t>(what & 0xFFFFFFFFU), answer);
		{
			const std::lock_guard<std::mutex> hold(AnswerLock);
			Answers.push_back(std::move(answer));
		}
		(void)Threads->runOnUiThread(Ctx, TellAnswers, nullptr);
	} catch (...) {
		Ctx->LogInfo("Stash Upgrade: an internal error, the last step may have no line here.");
	}
}

// ---- the click (UI thread) -----------------------------------------------------------------------------------------------------------------------------

struct Search { float x, y; Wid::WidgetHandle slot = Wid::InvalidHandle; std::uint32_t code = 0; };

// The slots of the stack tabs have the code of their item as name; the runes of the data mod's "Socketables" tab have "s_" in front
auto __cdecl LookAtSlot(const D2RL::PluginContext*, const Wid::WidgetInfo* info, void* userData) noexcept -> Wid::Visit {
	auto&            search = *static_cast<Search*>(userData);
	Wid::ScreenRect  at {};
	std::string_view name = info->name;
	if (info->widget == Wid::InvalidHandle || std::strcmp(info->typeName, "AdvancedStashSlotWidget") != 0 || !Shown(info->widget)
		|| Widgets->getWidgetScreenRect(Ctx, info->widget, &at) != Wid::Result::Success || search.x < at.x || search.y < at.y || search.x >= at.x + at.width || search.y >= at.y + at.height) return Wid::Visit::Continue;
	if (name.starts_with("s_")) name.remove_prefix(2);
	if (name.empty() || name.size() > 4) return Wid::Visit::Continue;
	const auto c = [name](std::size_t i) { return i < name.size() ? name[i] : ' '; };
	search.slot  = info->widget;
	search.code  = Itm::MakeItemCode(c(0), c(1), c(2), c(3));
	return Wid::Visit::Stop;
}

// the stack under the pointer, code 0 = none
auto StackUnder(float x, float y, Spot& spot) noexcept -> std::uint32_t {
	D2RL::Panels::ContainerView view {};
	view.structSize = D2RL::Panels::ContainerViewSize;
	if (Panels->getContainerView(Ctx, &view) != D2RL::Panels::Result::Success || view.kind != D2RL::Panels::ContainerKind::AdvancedStash) return 0;
	if (Widgets->findPanel(Ctx, "BankExpansionLayout", &spot.panel) != Wid::Result::Success || !Shown(spot.panel)) return 0;
	// the stacks of the season before are shown: our counts are the ones of the other tab
	Wid::WidgetHandle before = Wid::InvalidHandle, toggle = Wid::InvalidHandle;
	bool              old    = false;
	if (Widgets->findWidget(Ctx, spot.panel, "PreviousSeasonToggleDisplay", &before) == Wid::Result::Success && Shown(before)
		&& Widgets->findWidget(Ctx, before, "ShowPreviousLadderSeasonToggle", &toggle) == Wid::Result::Success
		&& Widgets->getToggleState(Ctx, toggle, &old) == Wid::Result::Success && old) return 0;
	for (const char* name : {"advancedstash_gems", "advancedstash_runes", "advancedstash_materials"}) {
		if (Widgets->findWidget(Ctx, spot.panel, name, &spot.box) != Wid::Result::Success || !Shown(spot.box)) continue;
		Search        search {x, y};
		std::uint32_t count = 0;
		(void)Widgets->forEachChildWidget(Ctx, spot.box, LookAtSlot, &search, &count);
		if (search.code == 0) continue;
		spot.slot = search.slot;
		return search.code;
	}
	return 0;
}

auto HandEmpty() noexcept -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle   item   = D2RL::InvalidItemHandle;
	return Inventory->getLocalPlayer(Ctx, &player) == Inv::Result::Success && Inventory->getCursorItem(Ctx, player, &item) == Inv::Result::NotFound;
}

void Ask(std::uint32_t code, bool up) noexcept {
	try {
		D2RL::Units::SessionInfo session {};
		session.structSize = D2RL::Units::SessionInfoSize;
		if (Units->getSessionInfo(Ctx, &session) == D2RL::Units::Result::Success && session.role == D2RL::Units::SessionRole::MultiplayerClient) {
			Tell("Stash Upgrade works only for the host of the game");
			return;
		}
		if (Threads->runOnGameThread(Ctx, Work, reinterpret_cast<void*>((up ? UpBit : 0) | code)) != D2RL::Threads::Result::Success) Tell(Text({.say = Say::Busy}));
	} catch (...) {}
}

// before the game's windows, after the lists of Stash Navigation
auto __cdecl OnClick(const D2RL::PluginContext*, In::InputEvent* event, void*) noexcept -> In::InputEventResult {
	static bool taken = false;   // the button is down since a click of ours: its release is ours too
	if (event == nullptr || event->code != static_cast<std::uint32_t>(In::MouseButton::Right)) return In::InputEventResult::Native;
	if (event->kind != In::InputEventKind::Down) return std::exchange(taken, false) ? In::InputEventResult::Consume : In::InputEventResult::Native;
	taken = false;
	const auto held = [event](In::ModifierState a) { return (event->modifiers & static_cast<std::uint32_t>(a)) != 0; };
	const bool shift = held(In::ModifierState::LeftShift) || held(In::ModifierState::RightShift), alt = held(In::ModifierState::LeftAlt) || held(In::ModifierState::RightAlt);
	// AltGr comes as right Alt + left Ctrl
	const bool ctrl = held(In::ModifierState::RightControl) || (held(In::ModifierState::LeftControl) && !held(In::ModifierState::RightAlt));
	if (ctrl || shift == alt || (alt && !StashUpgradeDown()) || StashChronicleOnly()) return In::InputEventResult::Native;
	Spot                spot;
	const std::uint32_t code = StackUnder(event->uiX, event->uiY, spot);
	if (code == 0 || DepositBlocker(true) != nullptr || !HandEmpty()) return In::InputEventResult::Native;
	Clicked = spot;
	Below   = false;
	taken   = true;
	Ask(code, shift);
	return In::InputEventResult::Consume;
}

void Listen(bool on) noexcept {
	if (on == Listening) return;
	if (!on) {
		(void)FirstClicks(Ctx, FirstClicksOf::StashUpgrade, nullptr);
		Listening = false;
		return;
	}
	if (static bool drawn = false; !std::exchange(drawn, true)) {   // the first time it is switched on
		SkUpgradeNotice::Host host;
		host.context = Ctx;
		host.panels  = Panels;
		host.threads = Threads;
		host.game    = GameNumber;
		host.place   = Place;
		if (!SkUpgradeNotice::Init(host)) Ctx->LogInfo("Stash Upgrade: the loader took no overlay listener, the answers are only in the chat.");
	}
	Listening = FirstClicks(Ctx, FirstClicksOf::StashUpgrade, OnClick);
	if (!Listening) Ctx->LogInfo("Stash Upgrade: off - D2RLoader did not take the listener for the mouse.");
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("On a stack in the Socketables and Materials tabs:"),
		X("Shift + right click = one step up, as in the cube"),
		X("(3 Tal = 1 Ral, a gem comes out of the stash too)."),
		X("Runes, gems and rejuvenation potions. You need a"),
		X("Horadric Cube in the inventory or the stash."),
		B("Alt + right click: one step back down", Sect, "down", "false"),
		X("More than comfort: up costs the same as in the cube,"),
		X("but a step down does not exist in the game."),
	};
}
auto Note() -> const char* { return NotReady; }

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	using Query = D2RL::ServiceQueryResult;
	if (Threads == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetContainerViewFieldEnd) || !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceSetTabSelectionFieldEnd)
		|| context->QueryService(&Input) != Query::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceUnregisterListenerFieldEnd)
		|| context->QueryService(&Inventory) != Query::Success || !D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServiceAdvancedStashFieldEnd)
		|| context->QueryService(&ItemSvc) != Query::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceUnitReadsFieldEnd)
		|| context->QueryService(&Units) != Query::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetSessionInfoFieldEnd)
		|| context->QueryService(&Tables) != Query::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
		|| context->QueryService(&Loc) != Query::Success || !D2RL::HasLocalizationServiceField(Loc, D2RL::LocalizationServiceRequiredSize)) return "Needs D2RLoader 1.4.2 or newer";
	return nullptr;
}

}  // namespace

void StashUpgradeSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Stash Upgrade",
		.desc = "Runes, gems, potions one step up",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto StashUpgradeInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx      = context;
	NotReady = WhyNot(context);
	if (NotReady != nullptr) return false;
	if (context->QueryService(&Chat) != D2RL::ServiceQueryResult::Success || !D2RL::HasChatCommandServiceField(Chat, D2RL::ChatCommandServicePostLocalLineFieldEnd)) Chat = nullptr;
	if (context->QueryService(&Sound) != D2RL::ServiceQueryResult::Success || !D2RL::HasSoundServiceField(Sound, D2RL::SoundServiceRequiredSize)) Sound = nullptr;
	StashUpgradeRefresh();
	return true;
}

void StashUpgradeRefresh() noexcept {
	if (NotReady == nullptr) Listen(On());
}

void StashUpgradeUnload() noexcept {
	if (NotReady != nullptr) return;
	Listen(false);
	SkUpgradeNotice::Unload();
	NotReady = "Not started";
}

auto StashUpgradeDown() noexcept -> bool { return CfgBool(Sect, "down", false); }

auto StashUpgradeOn() noexcept -> bool { return NotReady == nullptr && Listening && !Stopped.load(); }

auto StashUpgradeStackUnderPointer() noexcept -> std::uint32_t {
	In::InputState state {};
	state.structSize = In::InputStateSize;
	Spot spot;
	return StashUpgradeOn() && Input->getInputState(Ctx, &state) == In::Result::Success ? StackUnder(state.uiX, state.uiY, spot) : 0;
}

auto StashUpgradeStatus() -> std::string {
	if (NotReady != nullptr) return std::string("Stash Upgrade: off - ") + NotReady;
	if (Stopped.load()) return "Stash Upgrade: STOPPED until the next start - counts were not what they must be, see the log";
	if (!On()) return "Stash Upgrade: off";
	if (!Listening) return "Stash Upgrade: off - D2RLoader did not take the listener for the mouse";
	return std::string("Stash Upgrade: on, down ") + (StashUpgradeDown() ? "on, " : "off, ") + std::to_string(Ups.load()) + " steps up, " + std::to_string(Downs.load()) + " down, "
		+ (Known.load() == 0 ? std::string("recipes not read yet") : std::to_string(Known.load()) + " recipes");
}
