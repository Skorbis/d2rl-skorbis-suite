// Skorbis UI Bundle - module "Rune Upgrades" ([rune_upgrades], off at first).
//
// The tooltip of a rune says what the Horadric Cube makes of it ("3 Thul Runes + Chipped Topaz = Amn Rune") and, below in grey, what makes
// the rune itself. The recipes come from the game's own loaded cube table, so the ones of another mod are right too.
//
// SDK only, no hook: a tooltip addition, the data tables, the game's strings. The SDK has no names for the input and output columns of the cube
// table (the game reads them with code of its own), so their places in a row are written down here (CubeRow) and checked: the size of a
// row, the places of the two columns the SDK does know, and that every recipe that is on names items that exist. A difference = no line.
// Left out, because the line would say too little: recipes with a kind of item in them ("any chipped gem", the game has no name for a kind), with a
// wish for an input (its quality, sockets, ethereal, a certain unique ...) or a condition (class, difficulty, date, stats). Console "skrune".

#include "bundle.h"
#include "settings_model.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/localization.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace Tab = D2RL::DataTables;
namespace Tip = D2RL::SharedEvents;

const char* const Sect = "rune_upgrades";

const D2RL::PluginContext*       Ctx    = nullptr;
const D2RL::DataTableService*    Tables = nullptr;
const D2RL::ItemService*         Items_ = nullptr;
const D2RL::LocalizationService* Loc    = nullptr;
Tip::ListenerHandle Listener = Tip::InvalidHandle, BodyListener = Tip::InvalidHandle;
Tip::Result Took = Tip::Result::Success;   // what the loader said to the tooltip listener
std::string Status = "not started";

auto On() noexcept -> bool { return SkorbisBundleOn() && SkorbisCfgBool(Sect, "enabled", false); }

// ---- the cube table (D2R 3.4.95032) ------------------------------------------------------------------------------------------
namespace CubeRow {
constexpr std::size_t Size = 0x16C, Enabled = 0x00, Difficulty = 0x01, Class = 0x02, Condition = 0x03, InputCount = 0x0C;   // u8 each: 0, 0xFF and 0 = no limit
constexpr std::size_t Input = 0x14, InputSize = 10, Inputs = 7;   // u16 flags, i32 item or kind, u8 quality (0 = any), u8 quantity (0 = 1), u16 unique or set number (with flag 0x40)
constexpr std::size_t Output = 0x5E;                              // u16 flags, i32 item, u8 quality, u8 quantity (0 = 1), u8, u8 what it is
constexpr std::uint16_t IsItem = 1, IsKind = 2;                   // any other flag is a wish
constexpr std::uint8_t  AnyClass = 0xFF;
constexpr std::uint8_t  MakesItem = 0xFC;
}
template <class T> auto Rd(const std::uint8_t* row, std::size_t at) noexcept -> T {
	T v {};
	std::memcpy(&v, row + at, sizeof(T));
	return v;
}

struct Part { std::uint32_t item; int count; };
struct Recipe { std::vector<Part> in; Part out; };
struct Book {
	bool                known = false;   // looked at
	Tab::Bank           bank {};
	std::uint64_t       revision = 0;
	std::vector<Recipe> recipes;         // the ones that make a rune
	std::uint32_t       rows = 0;
	const char*         stop = "not read yet, point at a rune first";
} Cube;
std::uint32_t Reads = 0;                 // of the table: a new number = the lines have to be written again

// The code of an item ("r10") = its key in the game's strings. The SDK gives no column "code" of this table, so its place in a row is looked up:
// where the row of the hovered rune has the code the SDK tells for it, and the code found there leads back to the row it is in.
std::size_t CodeAt = SIZE_MAX;
auto RowCode(const Tab::TableView& items, std::uint32_t item, std::size_t at) noexcept -> std::uint32_t {   // 0 = not a code
	const auto code = Rd<std::uint32_t>(static_cast<const std::uint8_t*>(items.rows) + static_cast<std::size_t>(item) * items.rowSize, at);
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	return code != 0 && Tables->findRowByCode(Ctx, items.bank, Tab::TableId::Items, code, &row) == Tab::Result::Success && row.rowIndex == item ? code : 0;
}
auto ItemRows(Tab::Bank bank, Tab::TableView& items) noexcept -> bool {
	items = {};
	items.structSize = Tab::TableViewSize;
	return Tables->getTable(Ctx, bank, Tab::TableId::Items, &items) == Tab::Result::Success && items.rows != nullptr;
}
void FindCode(Tab::Bank bank, std::uint32_t item, std::uint32_t code) noexcept {
	Tab::TableView items {};
	if (!ItemRows(bank, items) || item >= items.rowCount) return;
	if (CodeAt != SIZE_MAX && CodeAt + 4 <= items.rowSize && RowCode(items, item, CodeAt) == code) return;
	CodeAt = SIZE_MAX;
	for (std::size_t at = 0; at + 4 <= items.rowSize; ++at)
		if (Rd<std::uint32_t>(static_cast<const std::uint8_t*>(items.rows) + static_cast<std::size_t>(item) * items.rowSize, at) == code
			&& RowCode(items, item, at) == code && RowCode(items, 0, at) != 0) { CodeAt = at; return; }
}
auto CodeText(std::uint32_t code) -> std::string {
	std::string text;
	for (int shift = 0; shift < 32; shift += 8)
		if (const char c = static_cast<char>((code >> shift) & 0xFF); c != '\0' && c != ' ') text += c;
	return text;
}
auto Code(Tab::Bank bank, std::uint32_t item) -> std::string {
	Tab::TableView items {};
	return CodeAt != SIZE_MAX && ItemRows(bank, items) && item < items.rowCount && CodeAt + 4 <= items.rowSize ? CodeText(RowCode(items, item, CodeAt)) : std::string();
}

auto IsRune(std::uint32_t item) noexcept -> bool {
	bool yes = false;
	return Items_->isItemClassOfType(Ctx, item, D2RL::Inventory::MakeItemTypeFourCC("rune"), &yes) == D2RL::Items::Result::Success && yes;
}

auto PlaceIs(const char* name, std::size_t offset) noexcept -> bool {   // true also when the SDK does not know the column
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	return Tables->getColumnInfo(Ctx, Tab::TableId::CubeMain, name, &column) != Tab::Result::Success || column.offset == offset;
}

void AddPart(std::vector<Part>& parts, std::uint32_t item, int count) {
	for (auto& p : parts) if (p.item == item) { p.count += count; return; }
	parts.push_back({item, count});
}

auto ReadRow(const std::uint8_t* row, std::uint32_t items, Recipe& r, bool& broken) -> bool {   // false = not one of ours
	bool plain = row[CubeRow::Difficulty] == 0 && row[CubeRow::Class] == CubeRow::AnyClass && row[CubeRow::Condition] == 0;
	for (std::size_t i = 0; i < CubeRow::Inputs; ++i) {
		const std::size_t at = CubeRow::Input + i * CubeRow::InputSize;
		const auto flags = Rd<std::uint16_t>(row, at);
		if ((flags & (CubeRow::IsItem | CubeRow::IsKind)) == 0) continue;
		const auto item = Rd<std::int32_t>(row, at + 2);
		if ((flags & CubeRow::IsItem) == 0 || item == -1) { plain = false; continue; }
		if (item < 0 || static_cast<std::uint32_t>(item) >= items) { broken = true; return false; }
		if (flags != CubeRow::IsItem || row[at + 6] != 0) { plain = false; continue; }
		AddPart(r.in, static_cast<std::uint32_t>(item), (std::max)(1, static_cast<int>(row[at + 7])));
	}
	if (row[CubeRow::Output + 9] != CubeRow::MakesItem) return false;
	const auto out = Rd<std::int32_t>(row, CubeRow::Output + 2);
	if (out < 0 || static_cast<std::uint32_t>(out) >= items) { broken = true; return false; }
	r.out = {static_cast<std::uint32_t>(out), (std::max)(1, static_cast<int>(row[CubeRow::Output + 7]))};
	return plain && !r.in.empty() && IsRune(r.out.item);
}

// UI thread. false = no recipes (Cube.stop says why)
auto ReadCube(Tab::Bank bank) -> bool {
	Tab::TableView cube {}, items {};
	cube.structSize = items.structSize = Tab::TableViewSize;
	if (Tables->getTable(Ctx, bank, Tab::TableId::CubeMain, &cube) != Tab::Result::Success
		|| Tables->getTable(Ctx, bank, Tab::TableId::Items, &items) != Tab::Result::Success) return false;   // while the tables load: ask again
	if (Cube.known && Cube.bank == bank && Cube.revision == cube.revision) return !Cube.recipes.empty();
	Cube = {};
	Cube.known    = true;
	Cube.bank     = bank;
	Cube.revision = cube.revision;
	Cube.rows     = cube.rowCount;
	++Reads;
	if (cube.rows == nullptr || cube.rowCount == 0) { Cube.stop = "the cube table is empty"; return false; }
	if (cube.rowSize != CubeRow::Size || !PlaceIs("enabled", CubeRow::Enabled) || !PlaceIs("numinputs", CubeRow::InputCount)) {
		Cube.stop = "the cube table of this game version is different";
		return false;
	}
	bool broken = false;
	const auto* row = static_cast<const std::uint8_t*>(cube.rows);
	for (std::uint32_t i = 0; i < cube.rowCount && !broken; ++i, row += cube.rowSize) {
		Recipe r;
		if (row[CubeRow::Enabled] != 0 && ReadRow(row, items.rowCount, r, broken)) Cube.recipes.push_back(std::move(r));
	}
	if (broken) Cube.recipes.clear();
	Cube.stop = broken ? "the cube table of this game version is different" : Cube.recipes.empty() ? "no recipe makes a rune" : "ok";
	return !Cube.recipes.empty();
}

// ---- names and lines --------------------------------------------------------------------------------------------------------------
constexpr const char* White = "\xEE\x81\xBE" "0";
constexpr const char* Grey  = "\xEE\x81\xBE" "5";
constexpr const char* Rune  = "\xEE\x81\xBE" "8";   // the orange of a rune's name

// without colour codes and the grammar mark some languages have in front ("[fs]"); of several lines the last one, which the game shows on top
auto Clean(const std::string& s) -> std::string {
	std::string out;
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
	return out;
}

auto Name(std::uint32_t item) -> std::string {
	const std::string code = Code(Cube.bank, item);
	char text[512] {};
	if (code.empty() || Loc->getStringByKey(Ctx, ("d2r:" + code).c_str(), text, sizeof(text), nullptr) != D2RL::Localization::Result::Success) return {};
	return Clean(text);
}

auto Language() -> std::string {
	D2RL::Localization::LanguageInfo info {};
	info.structSize = D2RL::Localization::LanguageInfoSize;
	if (!D2RL::HasLocalizationServiceField(Loc, D2RL::LocalizationServiceGetLanguageFieldEnd) || Loc->getLanguage(Ctx, &info) != D2RL::Localization::Result::Success) return {};
	return {info.code, strnlen(info.code, sizeof(info.code))};
}

// "Chipped Topaz", "3 Thul Runes", in other languages "3x Thul-Rune": only the English plural is known
auto Counted(const Part& part, bool english) -> std::string {
	const std::string name = Name(part.item);
	if (name.empty() || part.count == 1) return name;
	const std::string n = std::to_string(part.count);
	return english && name.ends_with(" Rune") ? n + " " + name + "s" : n + "x " + name;
}

auto Line(const Recipe& r, bool english, const char* colour, const char* result) -> std::string {   // empty = a name is missing
	std::string line = colour;
	for (std::size_t i = 0; i < r.in.size(); ++i) {
		const std::string part = Counted(r.in[i], english);
		if (part.empty()) return {};
		line += (i == 0 ? "" : " + ") + part;
	}
	const std::string out = Counted(r.out, english);
	return out.empty() ? out : line + " = " + result + out + (colour[0] != '\0' ? White : "");   // the game's own line above goes on in white
}

// for skrune: what became of the last rune that was pointed at
struct { std::uint32_t code = 0, item = 0; Tab::Bank bank {}; std::size_t up = 0, from = 0; std::string text; int body = -1; std::string shown; } Seen;   // body: 1 = the text is in the tooltip

struct { std::uint32_t item = 0, reads = 0, settings = 0; std::uint64_t at = 0; std::size_t up = 0, from = 0; std::string text; } Last;   // the text of the last rune, for two seconds

auto TextFor(std::uint32_t item) -> const std::string& {
	const std::uint64_t now = SkorbisNowMs();
	if (Last.at != 0 && Last.item == item && Last.reads == Reads && Last.settings == SkorbisCfgGeneration() && now - Last.at < 2000) return Last.text;
	constexpr std::size_t MostUp = 3, MostFrom = 2;   // a mod can have many
	const bool english = Language() == "enUS";
	std::vector<std::string> up, from;
	const auto add = [](std::vector<std::string>& lines, std::size_t most, std::string line) {
		if (!line.empty() && lines.size() < most && std::find(lines.begin(), lines.end(), line) == lines.end()) lines.push_back(std::move(line));
	};
	for (const auto& r : Cube.recipes) {
		if (std::any_of(r.in.begin(), r.in.end(), [item](const Part& p) { return p.item == item; })) add(up, MostUp, Line(r, english, White, Rune));
		else if (r.out.item == item && SkorbisCfgBool(Sect, "made_from", true)) add(from, MostFrom, Line(r, english, Grey, ""));
	}
	Last.up   = up.size();
	Last.from = from.size();
	Last.text.clear();
	for (const auto* lines : {&up, &from}) for (const auto& line : *lines) Last.text += (Last.text.empty() ? "" : "\n") + line;
	Last.item     = item;
	Last.reads    = Reads;
	Last.settings = SkorbisCfgGeneration();
	Last.at       = now;
	return Last.text;
}

void __cdecl OnTooltip(const D2RL::PluginContext* context, Tip::ItemTooltipEvent* event, void*) noexcept {
	if (event == nullptr || event->structSize < Tip::ItemTooltipEventRequiredSize || event->text == nullptr || !On()) return;
	try {
		D2RL::Items::ItemInfo info {};
		info.structSize = D2RL::Items::ItemInfoSize;
		if (Items_->getItemInfo(context, event->item, &info) != D2RL::Items::Result::Success || !IsRune(info.classId)) return;
		Tab::Bank bank = Tab::Bank::Rotw;
		if (Tables->getUnitBank(context, info.unit, &bank) != Tab::Result::Success) bank = Tab::Bank::Rotw;
		Seen = {};
		Seen.code = info.code;
		Seen.item = info.classId;
		Seen.bank = bank;
		FindCode(bank, info.classId, info.code);
		if (!ReadCube(bank)) return;
		const std::string& text = TextFor(info.classId);
		Seen.up   = Last.up;
		Seen.from = Last.from;
		if (text.empty() || text.size() >= event->capacity) return;
		std::memcpy(event->text, text.c_str(), text.size() + 1);
		event->length = static_cast<std::uint32_t>(text.size());
		Seen.text = text;
		Seen.body = 0;
	} catch (...) {
		event->text[0] = '\0';
		event->length  = 0;
	}
}

// only looks: did the line reach the tooltip, and where (for skrune). Changes nothing
void __cdecl OnBody(const D2RL::PluginContext* context, Tip::ItemTooltipEditEvent* event, void*) noexcept {
	if (event == nullptr || event->part != Tip::ItemTooltipEditPart::Body || event->text == nullptr || Seen.body != 0 || Seen.text.empty()) return;
	try {
		D2RL::Items::ItemInfo info {};
		info.structSize = D2RL::Items::ItemInfoSize;
		if (Items_->getItemInfo(context, event->item, &info) != D2RL::Items::Result::Success || info.classId != Seen.item) return;
		Seen.shown = event->text;
		const std::string line = Clean(Seen.text.substr(0, Seen.text.find('\n')));
		for (std::size_t at = 0; at <= Seen.shown.size() && Seen.body == 0;) {
			const std::size_t end = (std::min)(Seen.shown.find('\n', at), Seen.shown.size());
			if (Clean(Seen.shown.substr(at, end - at)) == line) Seen.body = 1;
			at = end + 1;
		}
	} catch (...) {}
}

// ---- console, Options > Extensions ---------------------------------------------------------------------------------------------------
void __cdecl LogState(const D2RL::PluginContext* context, void*) noexcept {
	try {
		const std::string head = "Rune Upgrades: " + Status + ", " + (On() ? "on" : "off") + "; cube table: " + Cube.stop + ", " + std::to_string(Cube.rows) + " rows, "
			+ std::to_string(Cube.recipes.size()) + " make a rune (language " + Language() + "). The list is in the plugin log.";
		context->WriteConsoleMessage(head.c_str());
		context->LogInfo(head.c_str());
		std::string last = "Last rune: ";
		if (Seen.item == 0) last += "none yet, point at one with the switch on.";
		else {
			std::string text = Seen.text;
			for (std::size_t at = 0; (at = text.find('\n', at)) != std::string::npos;) text.replace(at, 1, " | ");
			last += CodeText(Seen.code) + " (item " + std::to_string(Seen.item) + ", bank " + std::to_string(static_cast<unsigned>(Seen.bank)) + "), name \"" + Name(Seen.item) + "\", "
				+ std::to_string(Seen.up) + " made of it, " + std::to_string(Seen.from) + " make it; code in a row at " + (CodeAt == SIZE_MAX ? "nowhere" : std::to_string(CodeAt))
				+ "; region Attributes, above Required Level, listener " + std::to_string(static_cast<unsigned>(Took)) + " (0 = ok); "
				+ (Seen.body == 1 ? "in the tooltip" : Seen.body == 0 ? "NOT in the tooltip" : "no line given") + ": " + (text.empty() ? "-" : text);
		}
		context->WriteConsoleMessage(last.c_str());
		context->LogInfo(last.c_str());
		for (std::size_t at = 0; at < Seen.shown.size();) {   // as the game stores it: the lowest line first
			const std::size_t end = (std::min)(Seen.shown.find('\n', at), Seen.shown.size());
			context->LogInfo(("  tooltip | " + Clean(Seen.shown.substr(at, end - at))).c_str());
			at = end + 1;
		}
		const bool english = Language() == "enUS";
		for (const auto& r : Cube.recipes) {
			const std::string line = Line(r, english, "", "");
			context->LogInfo(("  " + (line.empty() ? "a name is missing for item " + std::to_string(r.out.item) : line)).c_str());
		}
	} catch (...) {}
}
auto SkruneCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	return command != nullptr && command->plugin != nullptr && threads->runOnUiThread(command->plugin, LogState, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("The tooltip of a rune shows what the cube makes of it:"),
		X("\"3 Thul Runes + Chipped Topaz = Amn Rune\"."),
		B("Also show what makes this rune", Sect, "made_from", "true"),
		X("The recipes come from the game, also the ones of other mods."),
	};
}
auto Note() -> const char* { return Listener != Tip::InvalidHandle ? nullptr : "Needs a newer D2RLoader"; }

}  // namespace

auto RuneUpgradesInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Rune Upgrades",
		.desc = "Cube recipes in the tooltip of runes",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "false",
		.items = Items,
		.note = Note,
	});
	if (!context->RegisterConsoleCommand("skrune", SkruneCommand, "Skorbis: Rune Upgrades state; the recipes it knows go to the log."))
		context->LogInfo("Rune Upgrades: console command skrune could not be registered.");
	if (context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
		|| context->QueryService(&Items_) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(Items_, D2RL::ItemServiceUnitReadsFieldEnd)
		|| context->QueryService(&Loc) != D2RL::ServiceQueryResult::Success || !D2RL::HasLocalizationServiceField(Loc, D2RL::LocalizationServiceRequiredSize)) Status = "off: needs a newer D2RLoader";
	else {
		const Tip::ItemTooltipListener listener {
			.structSize = Tip::ItemTooltipListenerSize,
			.flags      = 0,
			.priority   = 0,
			.slot       = 10,
			.region     = Tip::ItemTooltipRegion::Attributes,
			.position   = Tip::ItemTooltipPosition::AboveAnchor,
			.anchor     = Tip::ItemTooltipAnchor::RequiredLevel,
			.fallback   = Tip::ItemTooltipFallback::RegionBottom,
			.callback   = OnTooltip,
			.userData   = nullptr,
		};
		Took = events->registerItemTooltipListener(context, &listener, &Listener);
		Status = Took == Tip::Result::Success ? "ready" : "off: the loader took no tooltip listener (" + std::to_string(static_cast<unsigned>(Took)) + ")";
		if (Took != Tip::Result::Success) Listener = Tip::InvalidHandle;
		else if (D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceItemTooltipEditFieldEnd)) {
			Tip::ItemTooltipEditListener look {};
			look.structSize = Tip::ItemTooltipEditListenerSize;
			look.priority   = -1000;   // after the others: what is shown in the end
			look.callback   = OnBody;
			if (events->registerItemTooltipEditListener(context, &look, &BodyListener) != Tip::Result::Success) BodyListener = Tip::InvalidHandle;
		}
	}
	context->LogInfo(("Rune Upgrades: " + Status + " (console skrune).").c_str());
	return Status == "ready";
}

void RuneUpgradesUnload() noexcept {
	if (Listener != Tip::InvalidHandle) (void)events->unregisterItemTooltipListener(Ctx, Listener);
	if (BodyListener != Tip::InvalidHandle) (void)events->unregisterItemTooltipEditListener(Ctx, BodyListener);
	Listener = BodyListener = Tip::InvalidHandle;
}
