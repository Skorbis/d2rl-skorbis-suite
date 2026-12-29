// Skorbis QoL Bundle - Armory: the game side (see armory.h). D2RLoader's own functions only, no hook. Two exceptions, both byte-checked
// calls: which picture a ring or an amulet has stands in its bytes (PictureOf, sk_item_bytes.cpp: the game's own writer), and the game shows a skill key
// that we set only after a call of its own function (armory_keys.cpp).
//
// Everything of a switch happens inside ONE call on the host's game thread, so nothing else can happen in between:
//   1. read the character again and make the plan again; only the plan the player said yes to is carried out,
//   2. stat and skill points (read back and compared),
//   3. the charms one by one and the gear one body place after the other, each an item transaction of the loader (with the page of the Charm Inventory that module
//      runs it for us), then the token. After every one of them all items are looked at: a transaction can fail in the middle and lose what it held, so only
//      what is there counts, never the answer (Mover in armory_plan.cpp),
//   4. the skills on the mouse buttons and, a moment later as commands of the player, the skill keys: they never stop a switch,
//   and when anything of 2 or 3 is refused, the way back; when an item is missing, nothing more is moved in this game. No item is ever created or
//   destroyed here; the only thing that is used up is the one token, and it is the last step. When everything is full, the vault of the Safeguards Bundle takes
//   old gear (armory_vault.cpp): a step like the others, with the same look after it.
// The builds lie in the character's own data (<name>.d2rlp next to the save), one key per build.

#include "armory.h"
#include "armory_charms.h"
#include "armory_loader.h"
#include "armory_page.h"
#include "qol.h"
#include "settings_model.h"
#include "sk_item_bytes.h"
#include "stash_stack.h"
#include "unpersonalize.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/plugin_data.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <utility>

namespace Armory {

namespace {

namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;
namespace Tab = D2RL::DataTables;
using UR = D2RL::Units::Result;
using IR = Itm::Result;

constexpr std::uint32_t StatStrength = 0, StatEnergy = 1, StatDexterity = 2, StatVitality = 3, StatFreeStats = 4, StatFreeSkills = 5, StatLife = 6, StatMaxLife = 7,
	StatMana = 8, StatMaxMana = 9, StatStamina = 10, StatMaxStamina = 11, StatQuantity = 70, StatDurability = 72, StatCharges = 204, StatStrengthPerLevel = 220, StatDexterityPerLevel = 221;
constexpr std::uint32_t TokenCode = Itm::MakeItemCode("toa");
constexpr auto          CharmType = Inv::MakeItemTypeFourCC("char");
// the numbers armory_view.cpp and its tests use without the SDK
static_assert(static_cast<int>(Itm::Quality::Inferior) == 1 && static_cast<int>(Itm::Quality::Magic) == 4 && static_cast<int>(Itm::Quality::Set) == 5 && static_cast<int>(Itm::Quality::Rare) == 6
	&& static_cast<int>(Itm::Quality::Unique) == 7 && static_cast<int>(Itm::Quality::Crafted) == 8 && Itm::ItemFlagRuneword == 0x04000000);

const D2RL::PluginContext*      Ctx       = nullptr;
const D2RL::InventoryService*   Inventory = nullptr;
const D2RL::ItemService*        ItemSvc   = nullptr;
const D2RL::UnitService*        Units     = nullptr;
const D2RL::StatService*        Stats     = nullptr;
const D2RL::SkillService*       Skills    = nullptr;
const D2RL::CombatService*      Combat    = nullptr;
const D2RL::DataTableService*   Tables    = nullptr;
const D2RL::PluginDataService*  Data      = nullptr;
const D2RL::ChatCommandService* Chat      = nullptr;
bool                            Ready     = false;
std::string                     NotReady  = "not started";

void Log(const std::string& text) { Ctx->LogInfo(("Armory: " + text).c_str()); }

// ---- names and pictures of items: only the UI thread can ask the game for them -------------------------------------------------------------

struct Face { std::string name; std::uint32_t graphic = 0; };
std::mutex                               FaceLock;
std::map<std::uint64_t, Face>            Faces;   // unit handle -> what it looks like

auto CleanName(std::string text) -> std::string {   // the game writes from the bottom line up: base, then name; the loader can add " (99)"
	if (const auto cut = text.rfind('\n'); cut != std::string::npos) text.erase(0, cut + 1);
	while (!text.empty() && (text.back() == ' ' || text.back() == '\r')) text.pop_back();
	if (!text.empty() && text.back() == ')') {
		const auto at = text.rfind(" (");
		if (at != std::string::npos && at + 3 < text.size() && std::all_of(text.begin() + static_cast<std::ptrdiff_t>(at) + 2, text.end() - 1, [](char c) { return c >= '0' && c <= '9'; })) text.resize(at);
	}
	return text;
}

// The worn items and what lies in the two inventories. All pictures; the names of the charms only once, they do not change and there can be 180 of them.
auto __cdecl CollectFace(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* to) noexcept -> Inv::IterationAction {
	try {
		(*static_cast<std::map<std::uint64_t, Face>*>(to))[item->unit].graphic = item->graphic;   // here on the UI thread: the host's copy always says 0
	} catch (...) {
		return Inv::IterationAction::Stop;
	}
	return Inv::IterationAction::Continue;
}

auto __cdecl CollectSocketFace(const D2RL::PluginContext* context, const Itm::ItemInfo* item, std::uint32_t, void* to) noexcept -> D2RL::Units::Visit {
	return CollectFace(context, item, to) == Inv::IterationAction::Continue ? D2RL::Units::Visit::Continue : D2RL::Units::Visit::Stop;
}

void FacesOfWorn() {   // UI thread
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success) return;
	const auto collect = [&](std::uint32_t containers, std::map<std::uint64_t, Face>& faces) {
		const Inv::ItemFilter filter {Inv::ItemFilterSize, 0, containers, 0};
		return Inventory->forEachInventoryItem(Ctx, player, &filter, CollectFace, &faces) == Inv::Result::Success;
	};
	const auto name = [](std::uint64_t unit) {
		char          text[400] {};
		std::uint32_t size = 0;
		return ItemSvc->getItemName(Ctx, unit, text, sizeof(text), &size) == IR::Success ? CleanName(text) : std::string();
	};
	std::map<std::uint64_t, Face> faces, carried;
	if (!collect(Itm::ContainerBit(Itm::ItemContainer::Equipment), faces)) return;
	std::vector<std::uint64_t> worn;                // what is in their sockets too: a jewel has more than one picture
	for (auto& [unit, face] : faces) { face.name = name(unit); worn.push_back(unit); }
	for (const auto unit : worn) (void)ItemSvc->forEachSocketedItem(Ctx, unit, CollectSocketFace, &faces, nullptr);
	(void)collect(Itm::ContainerBit(Itm::ItemContainer::Inventory) | Itm::ContainerBit(Itm::ItemContainer::CustomPage), carried);
	static std::map<std::uint64_t, Face> known;   // charms, from the last time in this game
	static std::uint64_t                 knownIn = 0;
	if (std::uint64_t game = 0; GameNumber(game) && std::exchange(knownIn, game) != game) known.clear();
	for (auto& [unit, face] : carried) {
		if (const auto it = known.find(unit); it != known.end() && !it->second.name.empty()) { face.name = it->second.name; continue; }
		bool charm = false;
		if (ItemSvc->isItemOfType(Ctx, unit, CharmType, &charm) == IR::Success && charm) face.name = name(unit);
	}
	known = carried;
	faces.merge(carried);
	std::lock_guard<std::mutex> guard(FaceLock);
	Faces = std::move(faces);
}

// ---- what stands in the way on the screen: UI thread ----------------------------------------------------------------------------------------

auto ScreenStops() -> std::vector<std::string> {
	std::vector<std::string> out;
	D2RL::Panels::UiState    state {};
	state.structSize = D2RL::Panels::UiStateSize;
	D2RL::Panels::ContainerView view {};
	view.structSize = D2RL::Panels::ContainerViewSize;
	if (Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success || Panels->getContainerView(Ctx, &view) != D2RL::Panels::Result::Success) return {"The screen could not be read."};
	const auto open = [&](D2RL::Panels::StockPanel panel) { return (state.openStockPanels & (1ULL << static_cast<std::uint32_t>(panel))) != 0; };
	using enum D2RL::Panels::StockPanel;
	if (open(Trade)) out.emplace_back("Close the trade first.");
	if (open(Vendor) || view.kind == D2RL::Panels::ContainerKind::Vendor || open(Imbue)) out.emplace_back("Close the shop first.");
	if (open(HoradricCube)) out.emplace_back("Close the Horadric Cube first.");
	if (DepositBusy()) out.emplace_back("Your stash is still being filled.");   // also by itself, right after the stash opened
	if ((state.flags & (D2RL::Panels::UiNpcDialogOpen | D2RL::Panels::UiPauseMenuOpen | D2RL::Panels::UiBlocksWorldActions)) != 0) out.emplace_back("Close the menu or dialog first.");
	return out;
}

// ---- the open stash: only there gear may change --------------------------------------------------------------------------------------------------
// The window takes the place of the stash, so "opened from the stash" counts until the window closes or the player walks away from that spot.

// Stash Anywhere with only the Chronicle tab is no stash for this: it takes Chronicle items alone.

std::atomic<std::uint32_t> Visit {0};   // 0 = not from the stash, else the number of this visit
std::atomic_bool           OnlyTab {false};   // the window was opened from a stash with only the Chronicle tab
constexpr int              Away = 4;    // subtiles; walking closes the stash too

auto WholeStash() -> bool {   // UI thread; the chest or Stash Anywhere, the window is the same
	if (StashChronicleOnly()) return false;
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.openStockPanels & (1ULL << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Stash))) != 0;
}
auto SameSpot(D2RL::UnitHandle unit, const D2RL::Units::UnitInfo& now) -> bool {   // game thread
	static std::uint32_t    visit = 0, x = 0, y = 0, level = 0;
	static D2RL::UnitHandle who   = D2RL::InvalidUnitHandle;
	const std::uint32_t     v     = Visit.load();
	if (v == 0) return false;
	if (v != visit) { visit = v; x = now.x; y = now.y; level = now.levelId; who = unit; }
	const auto far = [](std::uint32_t a, std::uint32_t b) { return (a > b ? a - b : b - a) > static_cast<std::uint32_t>(Away); };
	if (who == unit && level == now.levelId && !far(x, now.x) && !far(y, now.y)) return true;
	Visit.compare_exchange_strong(visit, 0);   // gone: coming back does not count
	return false;
}

// ---- the game's tables: game thread -----------------------------------------------------------------------------------------------------------

auto Column(const Tab::RowView& row, const char* name) -> std::optional<std::int64_t> {
	Tab::ColumnInfo info {};
	info.structSize = Tab::ColumnInfoSize;
	if (Tables->getColumnInfo(Ctx, row.tableId, name, &info) != Tab::Result::Success || info.type == Tab::ColumnType::Ascii || info.type == Tab::ColumnType::Code) return std::nullopt;
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = info.type;
	if (Tables->readColumn(Ctx, &row, &info, &value) != Tab::Result::Success) return std::nullopt;
	return value.integer;
}

// Gheed's Fortune, Annihilus, the Hellfire Torch and the crafted sunder charms: a character may carry only one of those with the same number. 0 = no limit.
auto CarryOne(Tab::Bank bank, const Itm::ItemInfo& info) -> std::uint32_t {
	if (info.quality != Itm::Quality::Unique || info.qualityRecordId < 0) return 0;
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	if (Tables->getRow(Ctx, bank, Tab::TableId::UniqueItems, static_cast<std::uint32_t>(info.qualityRecordId), &row) != Tab::Result::Success) return UINT32_MAX;
	const auto number = Column(row, "carry1");
	return number ? static_cast<std::uint32_t>((std::max)(*number, std::int64_t {0})) : UINT32_MAX;   // not readable: as if all of them had the same
}

struct ClassFacts { std::array<std::int32_t, 4> least {}; std::int32_t life = 0, stamina = 0, mana = 0; };   // per point, in quarters

auto ReadClass(Tab::Bank bank, std::uint32_t classId) -> std::optional<ClassFacts> {
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	if (Tables->getRow(Ctx, bank, Tab::TableId::CharStats, classId, &row) != Tab::Result::Success) return std::nullopt;
	ClassFacts facts;
	const std::pair<const char*, std::int32_t*> want[] = {{"str", &facts.least[0]}, {"int", &facts.least[1]}, {"dex", &facts.least[2]}, {"vit", &facts.least[3]},
		{"LifePerVitality", &facts.life}, {"StaminaPerVitality", &facts.stamina}, {"ManaPerMagic", &facts.mana}};
	for (const auto& [name, to] : want) {
		const auto value = Column(row, name);
		if (!value || *value < 1 || *value > 255) return std::nullopt;   // not the column we think it is
		*to = static_cast<std::int32_t>(*value);
	}
	return facts;
}

// ---- the character: game thread -----------------------------------------------------------------------------------------------------------------

enum class Stash { Closed, Open, OnlyTab };   // OnlyTab: open now, with the Chronicle tab alone

std::uint64_t RefusedItem = 0;   // game thread: a piece the game would not take at the last Equip. The numbers of items are new in every game
std::uint64_t LostIn = 0;   // game thread: the number of the game in which items got lost, or could not be read after a step. Nothing is moved in it any more

struct Me {
	D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	ClassFacts         facts;
	std::uint32_t      tokenClass = 0;
	State              state;
	std::int32_t       left = -1, right = -1;
};

auto Stat(D2RL::UnitHandle unit, std::uint32_t id, D2RL::Stats::ValueKind kind, std::int32_t& value) -> bool {
	value = 0;
	return Stats->readStat(Ctx, unit, id, 0, kind, &value) == D2RL::Stats::Result::Success;
}
auto Effective(D2RL::UnitHandle unit, std::uint32_t id) -> std::int32_t {
	std::int32_t value = 0;
	(void)Stat(unit, id, D2RL::Stats::ValueKind::Effective, value);
	return value;
}

auto __cdecl CollectSkill(const D2RL::PluginContext*, const D2RL::Skills::SkillEntry* entry, void* to) noexcept -> D2RL::Units::Visit {
	try {
		if ((entry->flags & D2RL::Skills::SkillFromItem) == 0 && entry->baseLevel > 0) static_cast<std::vector<std::pair<std::uint32_t, std::int32_t>>*>(to)->emplace_back(entry->skillId, entry->baseLevel);
	} catch (...) {
		return D2RL::Units::Visit::Stop;
	}
	return D2RL::Units::Visit::Continue;
}

// What a skill key can have beside the own points. The game keeps one entry for each skill of the character himself, and what worn gear gives without charges
// (Enigma, Call to Arms) is such an entry too, with 0 own points: its key has no item in it. Only charges have an entry for each item. A tome or scroll has an entry of its own (217 to 220);
// empty it can not be used, and the host takes no key for it.
auto __cdecl CollectUsable(const D2RL::PluginContext*, const D2RL::Skills::SkillEntry* entry, void* to) noexcept -> D2RL::Units::Visit {
	try {
		if ((entry->flags & D2RL::Skills::SkillFromItem) == 0 && entry->effectiveLevel > 0) static_cast<std::set<std::uint32_t>*>(to)->insert(entry->skillId);
	} catch (...) {
		return D2RL::Units::Visit::Stop;
	}
	return D2RL::Units::Visit::Continue;
}
auto UsableSkills(D2RL::UnitHandle unit) -> std::set<std::uint32_t> {
	std::set<std::uint32_t> skills;
	if (Skills->forEachSkill(Ctx, unit, CollectUsable, &skills, nullptr) != UR::Success) skills.clear();   // then only the own points count
	return skills;
}

auto __cdecl SayScroll(const D2RL::PluginContext*, const D2RL::Skills::SkillEntry* entry, void* to) noexcept -> D2RL::Units::Visit {
	try {
		if (entry->skillId >= 217 && entry->skillId <= 220) *static_cast<std::string*>(to) += " " + std::to_string(entry->skillId) + " own " + std::to_string(entry->baseLevel) + " level " + std::to_string(entry->effectiveLevel) + " charges " + std::to_string(entry->charges) + ";";
	} catch (...) {
		return D2RL::Units::Visit::Stop;
	}
	return D2RL::Units::Visit::Continue;
}

// false = something could not be read: then points are never touched
auto ReadPointsOf(D2RL::UnitHandle unit, Tab::Bank bank, std::uint32_t classId, Points& points, std::int32_t& freeStats, std::int32_t& freeSkills) -> bool {
	using enum D2RL::Stats::ValueKind;
	points = {};
	if (!Stat(unit, StatStrength, Base, points.strength) || !Stat(unit, StatEnergy, Base, points.energy) || !Stat(unit, StatDexterity, Base, points.dexterity)
		|| !Stat(unit, StatVitality, Base, points.vitality) || !Stat(unit, StatFreeStats, Base, freeStats) || !Stat(unit, StatFreeSkills, Base, freeSkills)) return false;
	std::vector<std::pair<std::uint32_t, std::int32_t>> all;
	if (Skills->forEachSkill(Ctx, unit, CollectSkill, &all, nullptr) != UR::Success) return false;
	for (const auto& [skill, rank] : all) {
		Tab::RowView row {};
		row.structSize = Tab::RowViewSize;
		if (Tables->findRowById(Ctx, bank, Tab::TableId::Skills, skill, &row) != Tab::Result::Success) return false;
		const auto owner = Column(row, "charclass");
		if (!owner) return false;
		if (*owner == static_cast<std::int64_t>(classId)) points.skills[skill] = rank;   // not Attack, Throw, Unsummon ...
	}
	return true;
}

// What an item gives to skills: all, a class, a tree, an element, one skill, one skill for any class
constexpr std::uint32_t SkillStats[] {127, 83, 188, 126, 107, 97};
auto __cdecl CollectGift(const D2RL::PluginContext*, const D2RL::Stats::StatEntry* stat, void* to) noexcept -> D2RL::Units::Visit {
	try {
		if (stat->value != 0 && std::find(std::begin(SkillStats), std::end(SkillStats), stat->statId) != std::end(SkillStats)) static_cast<std::vector<SkillGift>*>(to)->push_back({stat->statId, stat->layer, stat->value});
	} catch (...) {
		return D2RL::Units::Visit::Stop;
	}
	return D2RL::Units::Visit::Continue;
}
auto SkillKinds(Tab::Bank bank, std::uint32_t classId) -> std::map<std::uint32_t, SkillKind> {
	std::map<std::uint32_t, SkillKind> out = KindsOfGame(classId);
	for (auto& [skill, kind] : out) {   // a mod can have other trees and elements
		Tab::RowView row {}, desc {};
		row.structSize = desc.structSize = Tab::RowViewSize;
		if (Tables->findRowById(Ctx, bank, Tab::TableId::Skills, skill, &row) != Tab::Result::Success) continue;
		if (const auto element = Column(row, "etype")) kind.element = static_cast<std::uint32_t>(*element);
		const auto text = Column(row, "skilldesc");
		if (!text || *text < 0 || Tables->findRowById(Ctx, bank, Tab::TableId::SkillDesc, static_cast<std::uint32_t>(*text), &desc) != Tab::Result::Success) continue;
		if (const auto page = Column(desc, "skillpage"); page && *page >= 1 && *page <= 3) kind.tree = static_cast<std::uint32_t>(*page - 1);
	}
	return out;
}
// The stats of a set piece also have the bonus it gets for other pieces of its set, and that depends on what is worn: armory_skill_levels.cpp counts it
auto Gifts(const Itm::ItemInfo& info, std::uint32_t record) -> std::vector<SkillGift> {
	std::vector<SkillGift> out;
	(void)Stats->forEachStat(Ctx, info.unit, D2RL::Stats::ValueKind::Effective, CollectGift, &out, nullptr);
	return info.quality == Itm::Quality::Set ? WithoutSet(std::move(out), record) : out;
}
// For the log: what we count against what the game says now (it also has what lasts only for a while)
auto SayLevels(const Me& me) -> std::string {
	struct All { std::map<std::uint32_t, std::int32_t> levels; } all;
	(void)Skills->forEachSkill(Ctx, me.unit, [](const D2RL::PluginContext*, const D2RL::Skills::SkillEntry* entry, void* to) noexcept -> D2RL::Units::Visit {
		try {
			if ((entry->flags & D2RL::Skills::SkillFromItem) == 0) static_cast<All*>(to)->levels[entry->skillId] = entry->effectiveLevel;
		} catch (...) {
			return D2RL::Units::Visit::Stop;
		}
		return D2RL::Units::Visit::Continue;
	}, &all, nullptr);
	const auto  ours = LevelsNow(me.state);
	std::string text, wrong;
	for (const auto& [skill, kind] : me.state.skillKinds) {
		const auto a = ours.find(skill);
		const auto b = std::as_const(all.levels).find(skill);
		const int  x = a != ours.end() ? a->second : 0, y = b != all.levels.end() ? b->second : 0;
		if (x != 0 || y != 0) text += " " + SkillName(static_cast<std::int32_t>(skill)) + " " + std::to_string(x) + "/" + std::to_string(y) + ",";
		if (x != y) wrong += " " + SkillName(static_cast<std::int32_t>(skill)) + " (tree " + std::to_string(kind.tree) + ", element " + std::to_string(kind.element) + ")";
	}
	for (const auto& item : me.state.items) if (item.spot.where == Where::Body || item.charm) for (const auto& gift : item.skills) text += " [" + (item.charm ? "charm" : std::to_string(item.spot.x)) + ": " + std::to_string(gift.stat) + "/" + std::to_string(gift.layer) + " +" + std::to_string(gift.value) + "]";
	return "skill levels, ours/the game's:" + text + (me.state.skillKinds.empty() ? " the skills are not known" : wrong.empty() ? " ALL THE SAME" : " DIFFERENT:" + wrong);
}

auto __cdecl CollectInfo(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* to) noexcept -> Inv::IterationAction {
	try {
		static_cast<std::vector<Itm::ItemInfo>*>(to)->push_back(*item);
	} catch (...) {
		return Inv::IterationAction::Stop;
	}
	return Inv::IterationAction::Continue;
}

struct Sum {
	std::uint32_t value = 2166136261U;
	void Add(std::uint32_t number) { for (int i = 0; i < 4; ++i) value = (value ^ ((number >> (8 * i)) & 0xFF)) * 16777619U; }
};
auto __cdecl SumSocket(const D2RL::PluginContext*, const Itm::ItemInfo* item, std::uint32_t index, void* to) noexcept -> D2RL::Units::Visit {
	auto& sum = *static_cast<Sum*>(to);
	sum.Add(index);
	sum.Add(item->code);
	sum.Add(static_cast<std::uint32_t>(item->quality));
	sum.Add(item->generationSeed);
	return D2RL::Units::Visit::Continue;
}
auto __cdecl CollectSocket(const D2RL::PluginContext*, const Itm::ItemInfo* item, std::uint32_t, void* to) noexcept -> D2RL::Units::Visit {
	try {
		const bool row = item->quality == Itm::Quality::Unique || item->quality == Itm::Quality::Set;   // a jewel with a picture of its own
		Filling    one {item->code, static_cast<std::uint32_t>(item->quality), row ? static_cast<std::uint32_t>(item->qualityRecordId + 1) : 0, item->graphic};
		{
			std::lock_guard<std::mutex> guard(FaceLock);
			if (const auto it = Faces.find(item->unit); it != Faces.end()) one.graphic = it->second.graphic;
		}
		static_cast<Sockets*>(to)->in.push_back(one);
	} catch (...) {
		return D2RL::Units::Visit::Stop;
	}
	return D2RL::Units::Visit::Continue;
}

auto KeyOf(const Itm::ItemInfo& info) -> ItemKey {
	ItemKey key;
	key.code    = info.code;
	key.quality = static_cast<std::uint32_t>(info.quality);
	const bool row = info.quality == Itm::Quality::Unique || info.quality == Itm::Quality::Set || info.quality == Itm::Quality::Inferior;
	key.record  = row ? static_cast<std::uint32_t>(info.qualityRecordId + 1) : 0;
	key.level   = info.itemLevel;
	key.flags   = info.nativeFlags & (Itm::ItemFlagEthereal | Itm::ItemFlagRuneword);
	key.sockets = info.socketCount;
	key.seed    = info.generationSeed;   // the only seed the game saves (itemSeed is new after every load)
	for (std::size_t i = 0; i < 3; ++i) { key.affixes[i] = info.prefixIds[i]; key.affixes[i + 3] = info.suffixIds[i]; }
	// the rolls: the item's own stats, without the ones that change by use
	Sum                     sum;
	Itm::ItemDetails        details {};
	details.structSize = Itm::ItemDetailsSize;
	if (ItemSvc->getItemDetails(Ctx, info.handle, &details, nullptr, 0) == IR::Success && details.statCount > 0 && details.statCount < 1000) {
		std::vector<Itm::ItemStatValue> stats(details.statCount);
		if (ItemSvc->getItemDetails(Ctx, info.handle, &details, stats.data(), static_cast<std::uint32_t>(stats.size())) == IR::Success) {
			std::sort(stats.begin(), stats.end(), [](const auto& a, const auto& b) { return std::tie(a.statId, a.layer, a.value) < std::tie(b.statId, b.layer, b.value); });
			for (const auto& s : stats) {
				if (s.statId == StatQuantity || s.statId == StatDurability || s.statId == StatCharges) continue;
				sum.Add(s.statId);
				sum.Add(s.layer);
				sum.Add(static_cast<std::uint32_t>(s.value));
			}
		}
	}
	(void)ItemSvc->forEachSocketedItem(Ctx, info.unit, SumSocket, &sum, nullptr);
	key.sum = sum.value;
	return key;
}

int  Active = 0;   // game thread: the weapon set in use, from the last ReadMe
auto Hand(int body) -> int { return HandOf(body, Active); }

auto __cdecl CollectCharges(const D2RL::PluginContext*, const D2RL::Stats::StatEntry* stat, void* to) noexcept -> D2RL::Units::Visit {
	try {
		if (stat->statId == StatCharges) static_cast<std::set<std::uint32_t>*>(to)->insert(stat->layer >> 6);   // the layer is skill * 64 + level. Used up charges keep the stat
	} catch (...) {
		return D2RL::Units::Visit::Stop;
	}
	return D2RL::Units::Visit::Continue;
}
auto ChargesOf(D2RL::UnitHandle item) -> std::optional<std::set<std::uint32_t>> {
	std::set<std::uint32_t> skills;
	if (Stats->forEachStat(Ctx, item, D2RL::Stats::ValueKind::Effective, CollectCharges, &skills, nullptr) != D2RL::Stats::Result::Success) return std::nullopt;
	return skills;
}
auto LostKeys(const State& s) -> std::string {   // for the log: keys for charges that the item of their number has not got
	std::string text;
	for (std::size_t i = 0; i < s.keys.size(); ++i) {
		const SkillKey& key = s.keys[i];
		if (key.item == 0) continue;
		const auto it = std::find_if(s.items.begin(), s.items.end(), [&](const Item& item) { return item.unit == key.item; });
		if (it != s.items.end() && (!it->charges || it->charges->count(static_cast<std::uint32_t>(key.charge)) != 0)) continue;
		text += (text.empty() ? "" : ", ") + std::to_string(i + 1) + " " + SkillName(key.charge) + (it == s.items.end() ? " (its item is not here)" : " (its number is that of " + (it->name.empty() ? std::string("another item") : it->name) + ")");
	}
	return text;
}

auto PlaceOf(D2RL::UnitHandle owner, const Spot& spot) -> Itm::ItemPlace {
	Itm::ItemPlace place {};
	place.structSize = Itm::ItemPlaceSize;
	place.owner      = owner;
	place.placement  = Itm::Placement::Exact;
	place.x          = static_cast<std::uint32_t>(spot.x);
	place.y          = static_cast<std::uint32_t>(spot.y);
	switch (spot.where) {
	case Where::Body:      place.container = Itm::ItemContainer::Equipment; place.x = static_cast<std::uint32_t>(Hand(spot.x)); break;
	case Where::Inventory: place.container = Itm::ItemContainer::Inventory; break;
	case Where::Cube:      place.container = Itm::ItemContainer::Cube; break;
	case Where::Personal:  place.container = Itm::ItemContainer::PersonalStash; break;
	case Where::Shared:    place.container = Itm::ItemContainer::SharedStash; place.page = static_cast<std::uint32_t>(spot.page); break;
	case Where::Page:      place.container = Itm::ItemContainer::CustomPage; break;   // the Charm Inventory puts its page in, see RunWithPage
	case Where::Else:      place.container = Itm::ItemContainer::Unknown; break;   // refused by the loader
	}
	return place;
}

auto GridOf(D2RL::UnitHandle owner, Where where, int page, const std::vector<Item>& items, Grid& grid) -> bool {
	auto place = PlaceOf(owner, {where, page, 0, 0});
	Inv::ContainerInfo info {};
	info.structSize = Inv::ContainerInfoSize;
	if (Inventory->getContainerInfo(Ctx, &place, &info) != Inv::Result::Success) return false;
	grid = {where, page, static_cast<int>(info.width), static_cast<int>(info.height)};
	std::uint32_t used = 0;
	for (const auto& item : items) if (item.spot.where == where && item.spot.page == page) used += static_cast<std::uint32_t>(item.width * item.height);
	// something lies there that we did not see: leave this page alone
	return info.width > 0 && info.height > 0 && info.width <= 64 && info.height <= 64 && used + info.freeCells == info.width * info.height;
}

auto TokenEntry(D2RL::UnitHandle unit, std::uint32_t tokenClass, Inv::AdvancedStashEntry& entry) -> bool { return SkStash::Stack(Inventory, Ctx, unit, tokenClass, entry); }   // none there yet = 0

auto ReadMe(Me& me, const std::vector<std::string>& screen, Stash stash) -> bool {
	if (Units->getLocalPlayer(Ctx, &me.unit) != UR::Success || Units->toPlayerHandle(Ctx, me.unit, &me.player) != UR::Success) return false;
	State& s = me.state;
	s.stops  = screen;
	s.refused = RefusedItem;
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	D2RL::Units::UnitInfo unit {};
	unit.structSize = D2RL::Units::UnitInfoSize;
	D2RL::Units::PlayerInfo who {};
	who.structSize = D2RL::Units::PlayerInfoSize;
	if (Units->getSessionInfo(Ctx, &session) != UR::Success || Units->getUnitInfo(Ctx, me.unit, &unit) != UR::Success || Units->getPlayerInfo(Ctx, me.unit, &who) != UR::Success) return false;
	if (session.role != D2RL::Units::SessionRole::SinglePlayer && session.role != D2RL::Units::SessionRole::MultiplayerHost) s.stops.emplace_back("Only in your own game.");
	if ((unit.flags & D2RL::Units::UnitDeadOrDying) != 0) s.stops.emplace_back("You are dead.");
	const bool here = SameSpot(me.unit, unit) || stash == Stash::Open;
	if (stash == Stash::OnlyTab || (!here && ((unit.flags & D2RL::Units::UnitInTown) == 0 || !CfgBool("armory", "equip_in_town", false))))
		s.stops.emplace_back(stash == Stash::OnlyTab || OnlyTab.load() ? "Only the Chronicle tab: use your chest." : "Open your stash first.");
	s.freePoints = CfgBool("armory", "free_points", false);
	D2RL::ItemHandle cursor = D2RL::InvalidItemHandle;
	if (Inventory->getCursorItem(Ctx, me.player, &cursor) != Inv::Result::NotFound) s.stops.emplace_back("Put down the item on the cursor first.");
	s.classId = who.classId;
	s.level   = who.level;

	Tab::Bank bank = session.bank;
	(void)Tables->getUnitBank(Ctx, me.unit, &bank);
	const auto facts = ReadClass(bank, s.classId);
	s.pointsKnown = ReadPointsOf(me.unit, bank, s.classId, s.points, s.freeStats, s.freeSkills) && facts.has_value();
	if (facts) {
		me.facts = *facts;
		s.least  = facts->least;
		// nobody has less than a new character: then it is not this class's row
		if (s.points.strength < s.least[0] || s.points.energy < s.least[1] || s.points.dexterity < s.least[2] || s.points.vitality < s.least[3]) s.pointsKnown = false;
	}
	if (static bool told = false; !s.pointsKnown && !told) {
		told = true;
		Log(std::string("the points can not be read safely (class table ") + (facts ? "read" : "not read") + ", " + std::to_string(s.points.skills.size()) + " skills): saving and changing points is off");
	}
	D2RL::Skills::ActiveSkills active {};
	active.structSize = D2RL::Skills::ActiveSkillsSize;
	if (Skills->getActiveSkills(Ctx, me.unit, &active) == UR::Success) {   // only learned ones: a skill of an item goes with the item
		if (active.left.skillId != D2RL::Skills::NoSkill && active.left.ownerItem == D2RL::InvalidUnitHandle) me.left = s.left = static_cast<std::int32_t>(active.left.skillId);
		if (active.right.skillId != D2RL::Skills::NoSkill && active.right.ownerItem == D2RL::InvalidUnitHandle) me.right = s.right = static_cast<std::int32_t>(active.right.skillId);
		if (active.left.skillId != D2RL::Skills::NoSkill && active.left.ownerItem != D2RL::InvalidUnitHandle) s.mouseCharges[0] = static_cast<std::int32_t>(active.left.skillId);
		if (active.right.skillId != D2RL::Skills::NoSkill && active.right.ownerItem != D2RL::InvalidUnitHandle) s.mouseCharges[1] = static_cast<std::int32_t>(active.right.skillId);
	}

	s.keys       = KeysNow();
	s.gearSkills = UsableSkills(me.unit);
	s.skillKinds = SkillKinds(bank, s.classId);
	for (const auto& [skill, rank] : s.points.skills) s.gearSkills.erase(skill);   // those go by the points of the build

	Inv::WeaponState weapons {};
	weapons.structSize = Inv::WeaponStateSize;
	if (Inventory->getWeaponState(Ctx, me.unit, &weapons) != Inv::Result::Success) return false;
	s.weaponSet = Active = weapons.activeSet == 1 ? 1 : 0;   // before the items: their places depend on it

	if (std::uint64_t game = 0; LostIn != 0 && GameNumber(game) && game == LostIn) s.stops.emplace_back("An Equip went wrong in this game. Read the chat.");

	std::vector<Itm::ItemInfo> infos;
	if (Inventory->forEachInventoryItem(Ctx, me.player, nullptr, CollectInfo, &infos) != Inv::Result::Success) return false;
	std::map<std::uint64_t, Face> faces;
	{
		std::lock_guard<std::mutex> guard(FaceLock);
		faces = Faces;
	}
	std::int32_t wornStrength = 0, wornDexterity = 0;
	const auto gives = [&](D2RL::UnitHandle item, std::uint32_t flat, std::uint32_t perLevel) { return Effective(item, flat) + Effective(item, perLevel) * static_cast<std::int32_t>(s.level) / 8; };
	for (const auto& info : infos) {
		if (info.container == Itm::ItemContainer::Socket) continue;   // goes with its item
		if (info.container == Itm::ItemContainer::Belt) s.potionsInUpperRows = s.potionsInUpperRows || info.x >= 4 || info.y > 0;
		Item item;
		item.id         = info.unit;
		item.unit       = info.runtimeId;
		item.spot       = SpotOf(info, Active);
		item.width      = static_cast<int>(info.width);
		item.height     = static_cast<int>(info.height);
		item.identified = (info.stateFlags & Itm::ItemStateIdentified) != 0;
		item.token      = info.code == TokenCode;
		item.graphic    = info.graphic;
		if (const auto it = faces.find(info.unit); it != faces.end()) { item.name = it->second.name; item.graphic = it->second.graphic; }
		(void)ItemSvc->isItemOfType(Ctx, info.unit, CharmType, &item.charm);
		if (item.charm) item.carry = CarryOne(bank, info);
		if (std::any_of(s.keys.begin(), s.keys.end(), [&](const SkillKey& key) { return key.item != 0 && key.item == info.runtimeId; })) item.charges = ChargesOf(info.unit);
		if (item.spot.where != Where::Else && !item.token) {
			item.key = KeyOf(info);
			Itm::ItemRequirements need {};
			need.structSize = Itm::ItemRequirementsSize;
			if (ItemSvc->getItemRequirements(Ctx, info.unit, me.unit, &need) == IR::Success) {
				item.needLevel     = static_cast<int>(need.level);
				item.needStrength  = static_cast<int>(need.strength);
				item.needDexterity = static_cast<int>(need.dexterity);
				item.classFits     = need.classId == UINT32_MAX || need.classId == s.classId;
			}
			item.givesStrength  = gives(info.unit, StatStrength, StatStrengthPerLevel);
			item.givesDexterity = gives(info.unit, StatDexterity, StatDexterityPerLevel);
			item.red            = IsRed(info);
			if (item.identified) item.skills = Gifts(info, item.key.record);
			item.broken         = IsBroken(info);
		}
		if (item.spot.where == Where::Body) {
			const bool hand = item.spot.x == 4 || item.spot.x == 5 || item.spot.x >= 11;
			if (!item.red && !item.broken && (!hand || (item.spot.x >= 11) == (s.weaponSet == 1))) {   // what is red or broken gives nothing
				wornStrength += item.givesStrength;
				wornDexterity += item.givesDexterity;
			}
		}
		s.items.push_back(std::move(item));
	}
	ReadPage(me.unit, s);
	// What the charms give counts for new gear, but never more than what is really there beside points and worn gear. Set bonuses are not counted.
	std::int32_t charmStrength = 0, charmDexterity = 0;
	for (const auto& item : s.items) if (item.charm && item.identified && item.needLevel <= static_cast<int>(s.level) && ((item.spot.where == Where::Inventory && s.inventoryCounts) || (item.spot.where == Where::Page && s.pageCounts))) {
		charmStrength += item.givesStrength;
		charmDexterity += item.givesDexterity;
	}
	s.charmStrength  = std::clamp(Effective(me.unit, StatStrength) - s.points.strength - wornStrength, 0, (std::max)(0, charmStrength));
	s.charmDexterity = std::clamp(Effective(me.unit, StatDexterity) - s.points.dexterity - wornDexterity, 0, (std::max)(0, charmDexterity));

	// what comes off goes into the inventory, then the own stash, then the shared pages
	Grid grid;
	for (const auto where : {Where::Inventory, Where::Personal}) if (GridOf(me.unit, where, 0, s.items, grid)) s.grids.push_back(grid);
	for (int page = 0; page < 1000; ++page) {   // the loader's most are 999
		grid = {};
		const bool good = GridOf(me.unit, Where::Shared, page, s.items, grid);
		if (grid.width == 0) break;   // no more tabs
		if (good) s.grids.push_back(grid);
	}

	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	s.materialsOpen = false;
	if (Tables->findRowByCode(Ctx, bank, Tab::TableId::Items, TokenCode, &row) == Tab::Result::Success) {
		me.tokenClass = row.rowIndex;
		Inv::AdvancedStashEntry entry {};
		if (TokenEntry(me.unit, me.tokenClass, entry)) {
			s.materials     = static_cast<int>(entry.count);
			s.materialsOpen = entry.count < entry.capacity;
		}
	}
	return true;
}

// Which of its pictures a ring, an amulet or a charm has: the loader's number for it is always 0 (1.4.2-beta), but the item's own bytes have it, behind its
// code, seed, level and quality (as in the vault window of the Safeguards Bundle). Only for the picture; when anything is not where it should be: the first one.
auto PictureOf(D2RL::UnitHandle player, const Item& item) -> std::uint32_t {
	struct Known { std::uint32_t code; std::size_t at; };   // the first bit of the seed: the code takes more or less room
	constexpr Known known[] = {{Itm::MakeItemCode("rin"), 85}, {Itm::MakeItemCode("amu"), 82}, {Itm::MakeItemCode("jew"), 87}, {Itm::MakeItemCode("cm1"), 84}, {Itm::MakeItemCode("cm2"), 83},
		{Itm::MakeItemCode("cm3"), 84}, {Itm::MakeItemCode("cs2"), 82}};
	std::size_t at = 0;
	for (const auto& one : known) if (one.code == item.key.code) at = one.at;
	static const bool can = SkItemBytes::Check(Ctx).empty() && D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativeUnitFieldEnd);
	if (at == 0 || !can) return item.graphic;
	struct Native { void* game = nullptr; void* unit = nullptr; };
	const auto of = [](D2RL::UnitHandle unit) {
		Native found;
		(void)Units->withNativeUnit(Ctx, unit, [](const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* one, void* to) noexcept { *static_cast<Native*>(to) = {game, one}; }, &found);
		return found;
	};
	const Native me = of(player), it = of(item.id);
	std::string  bytes;
	if (!SkItemBytes::WriteOneItem(Ctx, me.game, me.unit, it.unit, bytes)) return item.graphic;
	bytes = SkItemBytes::WithoutOwner(std::move(bytes));
	const auto read = [&](std::size_t from, int count) {
		std::uint32_t value = 0;
		for (int i = 0; i < count; ++i, ++from) if (from / 8 < bytes.size() && ((static_cast<unsigned char>(bytes[from / 8]) >> (from % 8)) & 1) != 0) value |= 1U << i;
		return value;
	};
	return read(at, 32) == item.key.seed && read(at + 39, 4) == item.key.quality && read(at + 43, 1) == 1 ? read(at + 44, 3) : item.graphic;
}

struct Glance { std::vector<Seen> items; bool whole = true; };
auto __cdecl CollectSeen(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* to) noexcept -> Inv::IterationAction {
	auto& glance = *static_cast<Glance*>(to);
	try {
		if (Seen seen; SeenOf(*item, Active, seen)) glance.items.push_back(seen);
	} catch (...) {
		glance.whole = false;   // half a list would look like lost items
		return Inv::IterationAction::Stop;
	}
	return Inv::IterationAction::Continue;
}

// ---- the hands of the plan: game thread --------------------------------------------------------------------------------------------------------------

class GameHands final : public Hands {
public:
	GameHands(Me& me, Tab::Bank bank) : me_(me), bank_(bank) {}

	auto SetStats(const Points& to, std::int32_t freeStats) -> bool override {
		using enum D2RL::Stats::ValueKind;
		if (!known_) {   // once, before the first change: the way back counts from here too, also when only a part got through
			known_ = Stat(me_.unit, StatEnergy, Base, energy_) && Stat(me_.unit, StatVitality, Base, vitality_) && Stat(me_.unit, StatMaxLife, Base, life_) && Stat(me_.unit, StatMaxMana, Base, mana_)
				&& Stat(me_.unit, StatMaxStamina, Base, stamina_);
			if (!known_) return false;
		}
		// life, mana and stamina per point: quarters of a point, in the game's 1/256 = 64 each. The goal is fixed first, so it comes out right
		// also when the game itself should move one of them with the stat.
		const std::int32_t life    = life_ + (to.vitality - vitality_) * me_.facts.life * 64;
		const std::int32_t stamina = stamina_ + (to.vitality - vitality_) * me_.facts.stamina * 64;
		const std::int32_t mana    = mana_ + (to.energy - energy_) * me_.facts.mana * 64;
		if (life < 256 || mana < 0 || stamina < 0) return false;
		const bool good = Put(StatStrength, to.strength) && Put(StatEnergy, to.energy) && Put(StatDexterity, to.dexterity) && Put(StatVitality, to.vitality) && Put(StatMaxLife, life)
			&& Put(StatMaxMana, mana) && Put(StatMaxStamina, stamina) && Put(StatFreeStats, freeStats);
		if (good) { Cap(StatLife, StatMaxLife); Cap(StatMana, StatMaxMana); Cap(StatStamina, StatMaxStamina); }
		return good;
	}
	auto ChangeSkill(std::uint32_t skill, std::int32_t by, bool check) -> bool override {
		std::int32_t rank = 0;
		const auto   r = Combat->changeSkillRank(Ctx, me_.unit, skill, by, D2RL::Combat::RankUsePoints | (check ? D2RL::Combat::RankCheckRequirements : 0U), &rank);
		if (r != D2RL::Combat::Result::Success) Log("skill " + std::to_string(skill) + " by " + std::to_string(by) + ": result " + std::to_string(static_cast<unsigned>(r)));
		return r == D2RL::Combat::Result::Success;
	}
	auto ReadPoints(Points& points, std::int32_t& freeStats, std::int32_t& freeSkills) -> bool override { return ReadPointsOf(me_.unit, bank_, me_.state.classId, points, freeStats, freeSkills); }
	void HandsOffSkills() override { Pick(0, 0); }
	void HandsOnSkills(std::int32_t left, std::int32_t right) override { Pick(left >= 0 ? left : me_.left, right >= 0 ? right : me_.right); }

	auto SkillsNow() -> std::set<std::uint32_t> override { return UsableSkills(me_.unit); }
	auto SetKeys(const std::vector<KeyChange>& keys) -> bool override {
		for (const auto& key : keys) Log("skill key " + std::to_string(key.key + 1) + (key.to.skill < 0 ? " empty" : " skill " + std::to_string(key.to.skill) + (key.to.left ? " left" : "")));
		return KeysSet(keys);
	}

	auto MoveAll(const std::vector<Move>& moves, Token token, std::uint64_t tokenItem) -> Answer override {
		if (std::any_of(moves.begin(), moves.end(), [&](const Move& m) { return Refused(m.item, m.to); })) return Answer::Refused;
		if (std::any_of(moves.begin(), moves.end(), [](const Move& m) { return m.from.where == Where::Page || m.to.where == Where::Page; }))   // always alone: see Steps
			return moves.size() == 1 && token == Token::None ? RunWithPage(me_.unit, moves[0].item, PlaceOf(me_.unit, moves[0].to)) : Answer::Refused;
		std::vector<Itm::ExistingItemOperation> ops;
		const auto place = [&](std::uint64_t unit, const Itm::ItemPlace& to) {
			Itm::ExistingItemOperation op {};
			op.structSize = Itm::ExistingItemOperationSize;
			op.kind       = Itm::ExistingItemOperationKind::Place;
			if (Units->toItemHandle(Ctx, unit, &op.item) != UR::Success) return false;
			op.place = to;
			ops.push_back(op);
			return true;
		};
		for (const auto& move : moves) {
			if (!place(move.item, PlaceOf(me_.unit, move.to))) return Answer::Refused;
			if (move.to.where == Where::Body && move.from.where != Where::Body) Unmark(move.item, ops.back().item);
		}
		if (token == Token::Loose) {   // into the Materials tab and out of its count, in the same step
			Itm::ItemPlace to {};
			to.structSize = Itm::ItemPlaceSize;
			to.owner      = me_.unit;
			to.container  = Itm::ItemContainer::AdvancedStash;
			if (!place(tokenItem, to)) return Answer::Refused;
		}
		if (token != Token::None) {
			Itm::ExistingItemOperation op {};
			op.structSize  = Itm::ExistingItemOperationSize;
			op.kind        = Itm::ExistingItemOperationKind::AdvancedStashChange;
			op.item        = D2RL::InvalidItemHandle;
			op.stashChange = {me_.tokenClass, -1};
			ops.push_back(op);
		}
		if (ops.empty()) return Answer::Done;
		const Itm::ExistingItemTransaction tx {Itm::ExistingItemTransactionSize, 0, me_.player, static_cast<std::uint32_t>(ops.size()), 0, ops.data()};
		Itm::ExistingItemTransactionResult result {};
		result.structSize = Itm::ExistingItemTransactionResultSize;
		const auto r = ItemSvc->executeExistingItemTransaction(Ctx, &tx, &result);
		if (r != IR::Success) Log("step of " + std::to_string(ops.size()) + " refused: result " + std::to_string(static_cast<unsigned>(r)) + ", at " + (result.failureIndex == Itm::NoFailedOperation ? std::string("?") : std::to_string(result.failureIndex)));
		if (r == IR::NoSpace) for (const auto& move : moves) if (move.to.where == Where::Body) Why(move.item);
		return AnswerOf(r);
	}
	auto ToVault(std::uint64_t item) -> Answer override { return Refused(item, {Where::Vault, 0, 0, 0}) ? Answer::Refused : VaultPut(item); }
	auto FromVault(std::uint64_t item) -> Return override { return VaultBack(item); }
	void RefuseLast(const Plan& plan) {   // a test: "skqol armory test back". Not "on again" of a piece that only goes off and on: it has to come back
		for (const auto& move : plan.moves) if (!move.wake) last_ = move;
		if (last_.item == 0) for (const auto& move : plan.moves) if (move.to.where != Where::Body) last_ = move;
	}
	auto Look(std::vector<Seen>& items, int& tokens) -> bool override {
		Glance glance;
		const auto r = Inventory->forEachInventoryItem(Ctx, me_.player, nullptr, CollectSeen, &glance);
		if (r != Inv::Result::Success || !glance.whole) { Log("the items could not be read: result " + std::to_string(static_cast<unsigned>(r))); return false; }
		int empty = 0;   // the place above is what the item says. Does its place on the body say so too?
		for (auto& seen : glance.items) {
			if (seen.spot.where != Where::Body || !slots_) continue;
			const auto       place = PlaceOf(me_.unit, seen.spot);
			D2RL::UnitHandle there = D2RL::InvalidUnitHandle;
			if (Inventory->getItemAtPlace(Ctx, &place, &there) != Inv::Result::NotFound) continue;
			seen.placed = false;
			++empty;
		}
		if (empty > 0 && !looked_) {   // before anything has moved: then this question does not work here
			slots_ = false;
			for (auto& seen : glance.items) seen.placed = seen.placed || seen.spot.where == Where::Body;
			Log("the places on the body cannot be asked");
		}
		looked_ = true;
		items   = std::move(glance.items);
		Inv::AdvancedStashEntry entry {};
		tokens = me_.tokenClass != 0 && TokenEntry(me_.unit, me_.tokenClass, entry) ? static_cast<int>(entry.count) : -1;
		return true;
	}
	void Note(const std::string& text) override { Log(text); }
	auto WhyNot(std::uint64_t item) -> std::string override { return item == whyItem_ ? why_ : ""; }

private:
	// A piece that came off while it was red still has the game's mark "may not be worn", also after a load, and the loader refuses it as long as that is
	// there, however strong the character is. By hand the game takes the mark off itself when the piece is picked up; here we do. Is the character too weak
	// after all, the game marks the piece again as soon as it is worn.
	void Unmark(D2RL::UnitHandle unit, D2RL::ItemHandle item) {
		Itm::ItemInfo info {};
		info.structSize = Itm::ItemInfoSize;
		if (ItemSvc->getItemInfoForUnit(Ctx, unit, &info) != IR::Success || (info.nativeFlags & Itm::ItemFlagNoEquip) == 0) return;
		bool done = false;
		const auto r = ItemSvc->editNativeItem(Ctx, item, [](const D2RL::PluginContext* context, D2RL::Native::Unit* native, void* to) noexcept { *static_cast<bool*>(to) = SkUnname::ClearNoEquip(context, native); }, &done);
		Log("item " + std::to_string(unit) + " was marked as not to be worn: " + (done ? "mark taken off" : "the mark is still there (" + std::to_string(static_cast<unsigned>(r)) + ")"));
	}
	// For the log: what the game itself says about a piece the loader did not take, and the strength and dexterity it counts at this moment.
	void Why(D2RL::UnitHandle item) {
		Itm::ItemRequirements need {};
		need.structSize = Itm::ItemRequirementsSize;
		const auto r = ItemSvc->getItemRequirements(Ctx, item, me_.unit, &need);
		std::string text = "not worn: item " + std::to_string(item);
		if (r != IR::Success) text += ", its needs can not be read (" + std::to_string(static_cast<unsigned>(r)) + ")";
		else text += " needs level " + std::to_string(need.level) + ", strength " + std::to_string(need.strength) + ", dexterity " + std::to_string(need.dexterity) + "; the game says " + (need.usable != 0 ? "yes" : "no") + " (" + std::to_string(need.failedMask) + ")";
		Itm::ItemInfo info {};
		info.structSize = Itm::ItemInfoSize;
		if (ItemSvc->getItemInfoForUnit(Ctx, item, &info) == IR::Success) text += (info.nativeFlags & Itm::ItemFlagNoEquip) != 0 ? ", marked as not to be worn" : ", not marked";
		for (const auto& [name, id] : {std::pair {"strength", StatStrength}, std::pair {"dexterity", StatDexterity}}) {
			text += std::string("; ") + name;
			for (const auto kind : {D2RL::Stats::ValueKind::Base, D2RL::Stats::ValueKind::Effective, D2RL::Stats::ValueKind::Native}) {
				std::int32_t value = 0;
				text += " " + (Stat(me_.unit, id, kind, value) ? std::to_string(value) : std::string("?"));
			}
		}
		Log(text + " (own, with everything, without rules of plugins)");
		whyItem_ = item;
		why_.clear();
		if (r != IR::Success) return;
		const std::pair<std::uint32_t, std::string> lacks[] = {{Itm::RequirementLevel, "level " + std::to_string(need.level) + "."},
			{Itm::RequirementStrength, std::to_string(need.strength) + " strength, and you had " + std::to_string(Effective(me_.unit, StatStrength)) + " at that moment."},
			{Itm::RequirementDexterity, std::to_string(need.dexterity) + " dexterity, and you had " + std::to_string(Effective(me_.unit, StatDexterity)) + " at that moment."}};
		for (const auto& [bit, what] : lacks) if (why_.empty() && (need.failedMask & bit) != 0) why_ = "It needs " + what;
	}
	auto Put(std::uint32_t id, std::int32_t to) -> bool {
		std::int32_t now = 0;
		if (!Stat(me_.unit, id, D2RL::Stats::ValueKind::Base, now)) return false;
		if (now == to) return true;   // the loader refuses a write that changes nothing
		const auto r = Stats->setStat(Ctx, me_.unit, id, 0, to);
		const bool good = Stat(me_.unit, id, D2RL::Stats::ValueKind::Base, now) && now == to;   // what counts is what is there
		if (!good) Log("stat " + std::to_string(id) + " to " + std::to_string(to) + ": result " + std::to_string(static_cast<unsigned>(r)) + ", is " + std::to_string(now));
		return good;
	}
	void Cap(std::uint32_t id, std::uint32_t most) {   // never more life than the new maximum; not a reason to stop
		const std::int32_t top = Effective(me_.unit, most);
		if (top > 0 && Effective(me_.unit, id) > top) (void)Put(id, top);
	}
	void Pick(std::int32_t left, std::int32_t right) {   // not important enough to stop for
		if (left >= 0) (void)Combat->setActiveSkill(Ctx, me_.unit, D2RL::Combat::SkillHand::Left, static_cast<std::uint32_t>(left), D2RL::InvalidUnitHandle);
		if (right >= 0) (void)Combat->setActiveSkill(Ctx, me_.unit, D2RL::Combat::SkillHand::Right, static_cast<std::uint32_t>(right), D2RL::InvalidUnitHandle);
	}
	auto Refused(std::uint64_t item, const Spot& to) -> bool {
		if (last_.item == 0 || last_.item != item || !(last_.to == to)) return false;
		Log("test: the last step is refused");
		return true;
	}
	Me&          me_;
	Tab::Bank    bank_;
	Move         last_;
	bool         known_ = false;
	bool         slots_ = true, looked_ = false;
	std::uint64_t whyItem_ = 0;   // the last piece that was not taken, and what she lacked for it
	std::string  why_;
	std::int32_t energy_ = 0, vitality_ = 0, life_ = 0, mana_ = 0, stamina_ = 0;
};

void Trace(const Me& me, const std::vector<std::uint64_t>& vault) {   // for the log, after items got lost: what the loader still knows of each
	Glance glance;
	if (Inventory->forEachInventoryItem(Ctx, me.player, nullptr, CollectSeen, &glance) != Inv::Result::Success) return;
	for (const auto& item : me.state.items) {
		if (std::any_of(glance.items.begin(), glance.items.end(), [&](const Seen& seen) { return seen.id == item.id && seen.placed; })) continue;
		if (std::find(vault.begin(), vault.end(), item.id) != vault.end()) continue;
		Itm::ItemInfo info {};
		info.structSize = Itm::ItemInfoSize;
		const auto       r      = ItemSvc->getItemInfoForUnit(Ctx, item.id, &info);
		D2RL::ItemHandle handle = D2RL::InvalidItemHandle;
		const auto       h      = Units->toItemHandle(Ctx, item.id, &handle);
		Log("missing item " + std::to_string(item.id) + ": info " + std::to_string(static_cast<unsigned>(r)) + ", handle " + std::to_string(static_cast<unsigned>(h)) + ", container " + std::to_string(static_cast<unsigned>(info.container))
			+ ", page " + std::to_string(info.inventoryPage) + ", at " + std::to_string(info.x) + "," + std::to_string(info.y) + ", body " + std::to_string(info.bodyLocation));
	}
}

// ---- the saved builds: game thread ---------------------------------------------------------------------------------------------------------------------

auto KeyName(int build) -> std::string { return "armory.build." + std::to_string(build); }
auto TargetOf(D2RL::PlayerHandle player) -> D2RL::PluginData::Target { return {D2RL::PluginData::TargetSize, D2RL::PluginData::Scope::Character, 0, 0, player}; }

enum class Stored { Empty, Good, Unreadable };
auto Load(D2RL::PlayerHandle player, int index, Build& build) -> Stored {
	const auto    target = TargetOf(player);
	const auto    key    = KeyName(index);
	std::uint32_t size   = 0;
	const auto    r      = Data->getData(Ctx, &target, key.c_str(), nullptr, 0, &size);
	if (r == D2RL::PluginData::Result::NotFound) return Stored::Empty;
	if ((r != D2RL::PluginData::Result::BufferTooSmall && r != D2RL::PluginData::Result::Success) || size == 0 || size > 65536) return Stored::Unreadable;
	std::string text(size, '\0');
	if (Data->getData(Ctx, &target, key.c_str(), text.data(), size, &size) != D2RL::PluginData::Result::Success) return Stored::Unreadable;
	return Read(text, build) ? Stored::Good : Stored::Unreadable;
}
auto Store(D2RL::PlayerHandle player, int index, const Build& build) -> bool {
	const auto target = TargetOf(player);
	const auto text   = Write(build);
	Build      check;
	return Read(text, check) && Data->setData(Ctx, &target, KeyName(index).c_str(), text.data(), static_cast<std::uint32_t>(text.size())) == D2RL::PluginData::Result::Success;
}

// ---- the view ---------------------------------------------------------------------------------------------------------------------------------------------

std::mutex    ViewLock;
View          Current;
std::atomic_bool Telling {false};       // the console wants the next view as text
struct Shown { int build = -1; std::uint32_t number = 0; std::uint64_t player = 0; Plan plan; };   // game thread: the plan of the last view
Shown         Last, Before;   // Before: a look can still be on its way when the question opens, so the view before the last one counts too

void ShowView(Me& me, int picked, const std::string& message, bool good, std::uint32_t answers) {
	View view;
	Build chosen;
	auto  state = Stored::Empty;
	std::array<BuildTab, Builds> tabs;
	for (int i = 0; i < Builds; ++i) {
		Build      build;
		const auto s = Load(me.player, i, build);
		tabs[static_cast<std::size_t>(i)] = {s != Stored::Empty, s != Stored::Unreadable, build.name.empty() ? "Build " + std::to_string(i + 1) : build.name, build.colour};
		if (i == picked) { chosen = std::move(build); state = s; }
	}
	Before = std::exchange(Last, {});
	if (state == Stored::Good) {
		const Plan plan = PlanWithVault(me.state, chosen);
		view = MakeView(me.state, chosen, plan);
		if (Telling.load()) Log(SayLevels(me));
		for (auto& slot : view.gear) if (slot.unit != 0)   // the real picture while the piece is there: builds of old test versions have only the first one of a ring
			if (const auto it = std::find_if(me.state.items.begin(), me.state.items.end(), [&](const Item& item) { return item.id == slot.unit; }); it != me.state.items.end()) {
				Item one = *it;
				one.graphic = slot.item.graphic;   // should its bytes not be readable: the saved one
				slot.item.graphic = PictureOf(me.unit, one);
			}
		Last = {picked, 0, me.unit, plan};
		const SocketNote note = SocketsKept(me.player, picked, chosen);
		for (int body = BodyFirst; body <= BodyLast; ++body) if (Slot& slot = view.gear[static_cast<std::size_t>(body)]; slot.state != Piece::None && slot.item.key.sockets > 0) {
			const auto kept = note.find(SocketPlace(-1, body));
			slot.sockets = WithPictures(slot.unit != 0 ? SocketsFor(slot.unit) : Sockets {}, kept != note.end() ? kept->second : Sockets {});
			if (slot.unit != 0) for (const auto& item : me.state.items) if (item.id == slot.unit) slot.item.key.sockets = item.key.sockets;   // some may be new since the save
		}
		view.mercs = MercsSeen(me.unit, me.player, picked, chosen, me.state.items, Telling.load(), note);
	} else {
		view.charms = MakeCharmsView(me.state, nullptr, nullptr);
		view.mercs  = MercsNone();
	}
	view.tabs    = std::move(tabs);
	view.picked  = picked;
	view.message = message;
	view.good    = good;
	view.answers = answers;
	std::lock_guard<std::mutex> guard(ViewLock);
	view.number = Current.number + 1;
	Last.number = view.number;
	Current     = std::move(view);
}

// ---- jobs: UI thread -> game thread ---------------------------------------------------------------------------------------------------------------------------

enum class Do { Look, Save, Rename, Delete, Ignore, Wear };
struct Job { Do what = Do::Look; int build = -1; std::string name; std::int32_t colour = -1; std::uint32_t number = 0; std::vector<std::string> screen; Stash stash = Stash::Closed; std::uint64_t game = 0; std::shared_ptr<const MercWordList> words; };
std::mutex        JobLock;
std::vector<Job>  Jobs;
std::atomic_bool  TestBack {false};      // console, once: the next Equip is refused at its last step
std::atomic_bool  Working {false};       // jobs are being done right now
std::string       Message;               // game thread: stays until the next job that is not a look
bool              Good = true;
std::uint32_t     Answers = 0;

void __cdecl ChatOnUi(const D2RL::PluginContext*, void* text) noexcept {
	const std::string* line = static_cast<std::string*>(text);
	if (Chat != nullptr) (void)Chat->postLocalLine(Ctx, line->c_str());
	delete line;
}
void SayView(const View& view) {
	const auto say = [](const std::string& text) { Ctx->WriteConsoleMessage(text.c_str()); Log(text); };
	for (int i = 0; i < Builds; ++i) if (const BuildTab& tab = view.tabs[static_cast<std::size_t>(i)]; tab.used) say((i == view.picked ? "> " : "  ") + std::to_string(i + 1) + " " + (tab.readable ? tab.name : "not readable"));
	if (view.there) {
		for (int body = BodyFirst; body <= BodyLast; ++body) if (const Slot& slot = view.gear[static_cast<std::size_t>(body)]; slot.state != Piece::None) say(std::string("  ") + SlotName(body) + ": " + slot.item.name + " - " + slot.where);
		if (const CharmsView& c = view.charms; !c.known) say("  Charms: saved without them, they are left alone.");
		else {
			const auto move = CharmsMove(c, false), warn = CharmsWarn(c);
			say("  Charms: " + std::to_string(c.count[0]) + " for the inventory" + (c.alone[0] ? " (left alone)" : "") + ", " + std::to_string(c.count[1]) + " for the Charm Inventory" + (c.alone[1] ? " (left alone)" : "") + ". "
				+ (move.empty() ? "None of them moves." : move + ".") + (warn.empty() ? "" : " " + warn + "."));
			for (const auto& cell : c.cells) if (cell.is == CharmIs::Missing || cell.is == CharmIs::NoRoom || cell.is == CharmIs::Twin) say("    " + cell.slot.item.name + " - " + cell.slot.where);
		}
		say("  Saved at level " + std::to_string(view.level) + (view.wears ? ". You wear this build." : view.canWear ? ". Ready:" : "."));
		for (const auto& text : view.question) say("  " + text);
		for (const auto& text : MercsLines(view)) say(text);
	} else if (view.picked >= 0) say("Nothing is saved there.");
	if (!view.warning.empty()) say("  " + view.warning);
	for (const auto& text : view.stops) say("  Not now: " + text);
	if (!view.message.empty()) say(view.message);
}
void __cdecl SayOnUi(const D2RL::PluginContext*, void*) noexcept {
	try {
		SayView(Get());
	} catch (...) {
	}
}

auto DoJob(const Job& job) -> int {   // the build to show afterwards
	const auto answer = [&](const std::string& text, bool good = false) {
		Message = text;
		Good    = good;
		++Answers;
		Tell(text);
	};
	if (job.what == Do::Look) return job.build;
	Message.clear();
	Me me;
	if (!ReadMe(me, job.screen, job.stash)) { answer("Your character could not be read. Nothing was changed."); return job.build; }
	if (job.what != Do::Wear && (job.build < 0 || job.build >= Builds)) return -1;
	if (job.what == Do::Save || job.what == Do::Wear) if (const auto lost = LostKeys(me.state); !lost.empty()) Log("skill keys the game shows empty, their charges are gone: " + lost);
	switch (job.what) {
	case Do::Save: {
		if (!me.state.pointsKnown) { answer("Not saved: your points could not be read."); break; }
		Build build;
		build.name    = job.name;
		build.colour  = job.colour;
		bool ignore = false;
		if (Build old; Load(me.player, job.build, old) == Stored::Good) {
			if (job.name.empty()) { build.name = old.name; build.colour = old.colour; }   // the tab stays as it is
			ignore = old.charms.ignore;
		}
		if (build.name.empty()) build.name = "Build " + std::to_string(job.build + 1);
		build.classId = me.state.classId;
		build.level   = me.state.level;
		build.points  = me.state.points;
		build.left    = me.left;
		build.right   = me.right;
		build.mouseCharges = me.state.mouseCharges;
		build.keys    = me.state.keys;
		for (std::size_t i = 0; i < build.charges.size(); ++i) build.charges[i] = build.keys[i].item != 0 ? build.keys[i].charge : -1;
		for (const auto& item : me.state.items) if (item.spot.where == Where::Body && item.spot.x >= BodyFirst && item.spot.x <= BodyLast) build.gear.push_back({item.spot.x, item.key, item.name, PictureOf(me.unit, item), item.width, item.height});
		for (auto& item : me.state.items) if (item.spot.where == Where::Inventory || item.spot.where == Where::Page) item.graphic = PictureOf(me.unit, item);
		build.charms = CharmsNow(me.state, ignore);
		const bool done = Store(me.player, job.build, build);
		Log("charms of it: " + std::to_string(build.charms.list.size()) + ", inventory " + std::to_string(build.charms.width[0]) + "x" + std::to_string(build.charms.height[0]) + ", Charm Inventory "
			+ std::to_string(build.charms.width[1]) + "x" + std::to_string(build.charms.height[1]) + (ignore ? ", the inventory is left alone" : "") + ", " + std::to_string(Write(build).size()) + " bytes");
		std::string gear;
		for (const auto skill : me.state.gearSkills) if (skill > 5) gear += (gear.empty() ? "" : ", ") + std::to_string(skill) + " " + SkillName(static_cast<std::int32_t>(skill));
		Log("skill keys of it: " + KeysText(build.keys) + "; skills without own points: " + (gear.empty() ? "none" : gear));
		std::string scrolls;
		(void)Skills->forEachSkill(Ctx, me.unit, SayScroll, &scrolls, nullptr);
		Log("tomes and scrolls:" + (scrolls.empty() ? std::string(" none") : scrolls));
		SocketNote note;                               // what is in the sockets, only for the pictures
		for (const auto& item : me.state.items) if (item.spot.where == Where::Body && item.key.sockets > 0) if (auto in = SocketsFor(item.id); in.known) {
			JewelPictures(me.unit, item.id, in);
			note[SocketPlace(-1, item.spot.x)] = std::move(in);
		}
		const Kept mercs = done ? MercsSave(me.unit, me.player, job.build, build, job.words.get(), note) : Kept::Good;   // beside it: the build stays saved whatever happens there
		if (done) SocketsKeep(me.player, job.build, build, note);
		const auto noUse = NoUse(me.state);
		answer(!done ? "Not saved: the loader did not take it." : SavedText(build.name, mercs, noUse), done);
		if (const auto more = done ? NoUseText(mercs, noUse) : ""; !more.empty()) Tell(more);
		if (done && !me.state.pageNote.empty()) Tell(me.state.pageNote);
		break;
	}
	case Do::Rename: {
		Build build;
		if (Load(me.player, job.build, build) != Stored::Good) break;
		if (!job.name.empty()) build.name = job.name;
		build.colour = job.colour;
		if (!Store(me.player, job.build, build)) answer("Not changed: the loader did not take it.");
		break;
	}
	case Do::Delete: {
		const auto target = TargetOf(me.player);
		const auto r      = Data->removeData(Ctx, &target, KeyName(job.build).c_str());
		if (r == D2RL::PluginData::Result::Success) MercsDelete(me.player, job.build);
		answer(r == D2RL::PluginData::Result::Success ? "The saved build is deleted. Your items stay." : "Not deleted: the loader refused.", r == D2RL::PluginData::Result::Success);
		break;
	}
	case Do::Ignore: {
		Build build;
		if (Load(me.player, job.build, build) != Stored::Good || !build.charms.known) break;
		build.charms.ignore = job.colour != 0;
		if (!Store(me.player, job.build, build)) answer("Not changed: the loader did not take it.");
		break;
	}
	case Do::Wear: {
		const Shown shown = job.number == Before.number ? Before : Last;
		Build       build;
		if (shown.build < 0 || shown.player != me.unit || Load(me.player, shown.build, build) != Stored::Good) { answer("Pick a build first."); break; }
		const Plan plan = PlanWithVault(me.state, build);
		if (job.number != shown.number || !plan.Same(shown.plan)) { answer("Something has changed since then. Look again and confirm once more."); return shown.build; }
		Tab::Bank bank = Tab::Bank::Rotw;
		if (Tables->getUnitBank(Ctx, me.unit, &bank) != Tab::Result::Success) { answer("Your character could not be read. Nothing was changed."); return shown.build; }
		Log("wear \"" + build.name + "\": " + std::to_string(plan.moves.size()) + " moves, points " + (plan.points ? "yes" : "no") + ", token " + std::to_string(static_cast<unsigned>(plan.token)) + ", skill keys (forecast) " + std::to_string(plan.keys.size())
			+ ", charms: " + std::to_string(plan.charms.comes) + " come, " + std::to_string(plan.charms.shifts) + " change places, " + std::to_string(plan.charms.out.size()) + " go to the stash, " + std::to_string(plan.charms.missing)
			+ " missing, " + std::to_string(plan.charms.noRoom) + " without room, " + std::to_string(plan.charms.twins) + " there already");
		for (const auto& m : plan.moves) Log("  item " + std::to_string(m.item) + ": " + std::to_string(static_cast<unsigned>(m.from.where)) + "/" + std::to_string(m.from.page) + " " + std::to_string(m.from.x) + "," + std::to_string(m.from.y)
			+ " -> " + std::to_string(static_cast<unsigned>(m.to.where)) + "/" + std::to_string(m.to.page) + " " + std::to_string(m.to.x) + "," + std::to_string(m.to.y));
		GameHands hands(me, bank);
		if (!plan.moves.empty() && TestBack.exchange(false)) hands.RefuseLast(plan);
		Outcome   end;
		try {
			end = Run(plan, hands);
		} catch (...) {   // no memory in the middle of it
			LostIn = job.game;
			answer("Equip was stopped in the middle by an error. Look if all your items are there before you go on.");
			return shown.build;
		}
		if (end.lost) { LostIn = job.game; Trace(me, end.vault); }
		if (end.refused != 0 || end.end == End::Done) RefusedItem = end.refused;
		Message = end.text;   // the window has room for one line, the chat tells everything
		Good    = end.end == End::Done;
		++Answers;
		for (const auto& line : Report(me.state, build, plan, end)) Tell(line);
		return shown.build;
	}
	case Do::Look: break;
	}
	return job.build;
}

// One call for each job and no "queued" flag: the loader throws the call away when the game ends, and the flag would stay. A job that was left over
// that way is not done in the next game.
void __cdecl OnGame(const D2RL::PluginContext*, void*) noexcept {
	struct Now { Now() { Working.store(true); } ~Now() { Working.store(false); } } now;
	try {
		std::uint64_t game = 0;
		if (!GameNumber(game)) return;
		std::vector<Job> jobs;
		{
			std::lock_guard<std::mutex> guard(JobLock);
			jobs.swap(Jobs);
		}
		std::erase_if(jobs, [&](const Job& job) { return job.game != game; });
		if (jobs.empty()) return;
		int show = -1;
		for (const auto& job : jobs) show = DoJob(job);
		Me         me;
		const auto start = std::chrono::steady_clock::now();
		const bool read  = ReadMe(me, jobs.back().screen, jobs.back().stash);
		static bool timed = false;
		if (const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(); read && (!timed || ms > 30)) {
			Log("read " + std::to_string(me.state.items.size()) + " items, " + std::to_string(me.state.grids.size()) + " stash pages in " + std::to_string(ms) + " ms");
			timed = true;
		}
		static D2RL::UnitHandle owner = D2RL::InvalidUnitHandle;
		if (read && owner != me.unit) {   // another game: the last answer is not for this character
			if (jobs.back().what == Do::Look) Message.clear();
			owner = me.unit;
		}
		if (read) ShowView(me, show, Message, Good, Answers);
		else {
			std::lock_guard<std::mutex> guard(ViewLock);
			Current = {};
			Last    = {};
			Before  = {};
		}
		if (Telling.exchange(false)) (void)Threads->runOnUiThread(Ctx, SayOnUi, nullptr);
	} catch (...) {
		Log("stopped by an internal error");
	}
}

void Queue(Job job) noexcept {   // UI thread
	try {
		if (!On() || !GameNumber(job.game)) return;
		job.screen = ScreenStops();
		job.stash  = WholeStash() ? Stash::Open : StashChronicleOnly() ? Stash::OnlyTab : Stash::Closed;
		FacesOfWorn();
		if (job.what == Do::Save) job.words = MercWordsNow();
		{
			std::lock_guard<std::mutex> guard(JobLock);
			std::erase_if(Jobs, [&](const Job& old) { return old.game != job.game; });
			if (Jobs.size() >= 8) return;
			Jobs.push_back(std::move(job));
		}
		if (Threads->runOnGameThread(Ctx, OnGame, nullptr) != D2RL::Threads::Result::Success) {   // not the host, or no game
			std::lock_guard<std::mutex> guard(JobLock);
			Jobs.clear();
			std::lock_guard<std::mutex> view(ViewLock);
			const auto number = Current.number + 1;
			Current        = {};
			Current.number = number;
			Current.message = "The Armory works only in your own game.";
			Current.good    = false;
		}
	} catch (...) {
	}
}

auto Plain(const std::string& name) -> std::string {   // printable ASCII, no spaces at the ends
	std::string out;
	for (const char c : name) if (c >= 32 && c < 127 && out.size() < MostName && (c != ' ' || !out.empty())) out.push_back(c);
	while (!out.empty() && out.back() == ' ') out.pop_back();
	return out;
}

struct Command { std::string args; };
void __cdecl CommandOnUi(const D2RL::PluginContext*, void* data) noexcept {
	const auto* command = static_cast<Command*>(data);
	try {
		const auto say = [](const char* text) { Ctx->WriteConsoleMessage(text); };
		const std::string a = command->args.substr((std::min)(command->args.size(), command->args.find_first_not_of(' ')));
		const auto after = [&](const char* word) -> std::optional<std::string> {   // the command starts with it
			return a.rfind(word, 0) != 0 ? std::nullopt : std::optional<std::string>(a.substr(std::char_traits<char>::length(word)));
		};
		const auto number = [](const std::string& text) { return !text.empty() && text[0] >= '1' && text[0] < '1' + Builds && (text.size() == 1 || text[1] == ' ') ? text[0] - '1' : -1; };
		if (!On()) say(Status().c_str());
		else if (after("open")) WindowToggle();
		else if (after("pad")) WindowPadCommand();
		else if (const auto s = after("save "); s && number(*s) >= 0) {
			const auto name = Plain(s->substr(1));
			Telling.store(true);
			Save(number(*s), name.empty() ? "Build " + s->substr(0, 1) : name, -1);
		} else if (const auto w = after("show "); w && number(*w) >= 0) {
			Telling.store(true);
			Look(number(*w));
		} else if (after("wear yes")) {
			Telling.store(true);
			Wear(Get().number);
		} else if (after("test full")) {   // this one and the next are not in the list below
			say(VaultTestFull() ? "Armory test: from now on old gear finds no room anywhere. The same command again ends it." : "Armory test: old gear finds room again.");
		} else if (after("test back")) {
			TestBack.store(true);
			say("Armory test: the next Equip is refused at its last step, so everything must go back.");
		} else say("Commands: skqol armory show <1-5> | save <1-5> <name> (replaces what is there) | wear yes (the build shown last) | open");
	} catch (...) {
	}
	delete command;
}

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	using Q = D2RL::ServiceQueryResult;
	if (Threads == nullptr || Panels == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetContainerViewFieldEnd)
		|| context->QueryService(&Inventory) != Q::Success || !D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServiceAdvancedStashFieldEnd)
		|| context->QueryService(&ItemSvc) != Q::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequirementsFieldEnd)
		|| context->QueryService(&Units) != Q::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetLocalPlayerFieldEnd)
		|| context->QueryService(&Stats) != Q::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceSetStatFieldEnd)
		|| context->QueryService(&Skills) != Q::Success || !D2RL::HasSkillServiceField(Skills, D2RL::SkillServiceForEachSkillFieldEnd)
		|| context->QueryService(&Combat) != Q::Success || !D2RL::HasCombatServiceField(Combat, D2RL::CombatServiceChangeSkillRankFieldEnd)
		|| context->QueryService(&Tables) != Q::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
		|| context->QueryService(&Data) != Q::Success || !D2RL::HasPluginDataServiceField(Data, D2RL::PluginDataServiceRemoveDataFieldEnd)) return "needs D2RLoader 1.4.2 or newer";
	return nullptr;
}

constexpr const char* MarkDefault = "60,220,255";   // Ice Blue of the palette, = Choice::mark in armory_view.h

}  // namespace

void Tell(const std::string& text) {
	Log(text);
	for (const auto& part : ChatLines(text, 230)) {   // the game shows 256 bytes of a line
		auto* line = new std::string("Armory: " + part);
		if (Threads->runOnUiThread(Ctx, ChatOnUi, line) != D2RL::Threads::Result::Success) delete line;
	}
}

auto MarkColour() -> std::int32_t {
	const SkModel::Colour c = SkModel::RgbOr(CfgText("armory", "mark_color", MarkDefault), MarkDefault);
	return c.r << 16 | c.g << 8 | c.b;
}

void Settings() noexcept {
	SkModel::RegisterSection({
		.name = "Armory",
		.desc = "Saved builds: gear, stats and skills",
		.enSection = "armory",
		.enKey = "enabled",
		.enDefault = "true",
		.items = [] {
			using namespace SkModel;
			return std::vector<SkModel::Item> {
				X("Five builds for each character. Equip brings one back: the gear"), X("from the stash, charms, points, mouse skills and skill keys."),
				B("Equip anywhere in town", "armory", "equip_in_town", "false"),
				X("Off: only from your open stash (also with Stash Anywhere, but"), X("not when that shows only the Chronicle tab)."),
				B("Other points cost nothing", "armory", "free_points", "false"),
				X("Off: other stats or skills use up one Token of Absolution."),
				B("Page Skills: keys, L / R on the trees", "armory", "tree_marks", "false"),
				X("Off: only in the row \"Active Skill Bindings\" below them."),
				C("Colour of L / R", "armory", "mark_color", MarkDefault, false),
				X("Works with the Lock on too: what it puts on is locked again."),
				X("All full? Old gear goes into the vault (Safeguards Bundle)."),
				X("Its button: Stash Buttons. A key: Options > Controls > Skorbis."),
			};
		},
		.note = []() -> const char* { return Ready ? nullptr : NotReady.c_str(); },
	});
}

auto HandFull() noexcept -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle   item   = D2RL::InvalidItemHandle;
	return Ready && Inventory->getLocalPlayer(Ctx, &player) == Inv::Result::Success && Inventory->getCursorItem(Ctx, player, &item) == Inv::Result::Success;
}

void AtStash(bool yes, bool onlyTab) noexcept {
	static std::atomic<std::uint32_t> count {0};
	OnlyTab.store(yes && onlyTab);
	Visit.store(yes && !onlyTab ? ++count : 0);
}
auto Busy() noexcept -> bool {
	if (Working.load() || WindowOpen()) return true;
	std::uint64_t game = 0;
	if (!GameNumber(game)) return false;
	std::lock_guard<std::mutex> guard(JobLock);
	return std::any_of(Jobs.begin(), Jobs.end(), [&](const Job& job) { return job.what == Do::Wear && job.game == game; });
}

void Init(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	VaultInit(context);   // in any case: the vault looks for it once
	RowInit(context);     // this one too
	if (const char* why = WhyNot(context); why != nullptr) { NotReady = why; return; }
	if (context->QueryService(&Chat) != D2RL::ServiceQueryResult::Success || !D2RL::HasChatCommandServiceField(Chat, D2RL::ChatCommandServicePostLocalLineFieldEnd)) Chat = nullptr;
	Ready = true;
	VaultServices(ItemSvc);
	KeysInit(context);
	PageInit(context);
	MercsInit(context);
	WindowInit(context);
	ButtonInit(context);
}

auto On() noexcept -> bool { return Ready && CfgBool("bundle", "enabled", true) && CfgBool("armory", "enabled", true); }
auto Status() -> std::string { return On() ? "Armory: on, " + WindowStatus() + ", " + ButtonStatus() + ", " + KeysStatus() + ", " + PageStatus() + ", " + VaultStatus() : "Armory: off - " + (Ready ? std::string("switched off in the settings") : NotReady); }
auto Get() -> View {
	std::lock_guard<std::mutex> guard(ViewLock);
	return Current;
}
void Look(int build) noexcept { Queue({Do::Look, build}); }
void Save(int build, const std::string& name, std::int32_t colour) noexcept { Queue({Do::Save, build, Plain(name), colour}); }
void Rename(int build, const std::string& name, std::int32_t colour) noexcept { Queue({Do::Rename, build, Plain(name), colour}); }
void Delete(int build) noexcept { Queue({Do::Delete, build}); }
void Ignore(int build, bool on) noexcept { Queue({Do::Ignore, build, {}, on ? 1 : 0}); }
void Wear(std::uint32_t number) noexcept { Queue({Do::Wear, -1, {}, -1, number}); }
auto TextOf(std::uint64_t unit) -> std::string {
	std::uint32_t size = 0;
	if (!Ready || unit == 0 || ItemSvc->getItemTooltipForUnit(Ctx, unit, nullptr, 0, &size) != IR::BufferTooSmall || size < 2 || size > 65536) return "";
	std::string text(size, '\0');
	if (ItemSvc->getItemTooltipForUnit(Ctx, unit, text.data(), size, &size) != IR::Success) return "";
	text.resize(std::char_traits<char>::length(text.c_str()));
	return text;
}
auto KeyFor(const D2RL::Items::ItemInfo& info) -> ItemKey {
	Itm::ItemInfo with = info;   // the lists by unit give no handle, and the rolls can only be read with one
	if (with.handle == D2RL::InvalidItemHandle && Units->toItemHandle(Ctx, info.unit, &with.handle) != UR::Success) with.handle = D2RL::InvalidItemHandle;
	return KeyOf(with);
}
auto PictureFor(D2RL::UnitHandle player, const Item& item) -> std::uint32_t { return PictureOf(player, item); }
auto SocketsFor(D2RL::UnitHandle item) -> Sockets {
	Sockets out;
	out.known = ItemSvc->forEachSocketedItem(Ctx, item, CollectSocket, &out, nullptr) == IR::Success && out.in.size() <= MostSockets;
	return out;
}
void JewelPictures(D2RL::UnitHandle player, D2RL::UnitHandle item, Sockets& sockets) {   // for the loader each of them has picture 0, see PictureOf
	constexpr std::uint32_t Jewel = Itm::MakeItemCode("jew");
	static const bool       can   = SkItemBytes::Check(Ctx).empty() && D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativeUnitFieldEnd);
	if (!can || !sockets.known || std::none_of(sockets.in.begin(), sockets.in.end(), [](const Filling& one) { return one.code == Jewel; })) return;
	std::vector<std::uint32_t> seeds;
	seeds.reserve(MostSockets);
	const auto collect = [](const D2RL::PluginContext*, const Itm::ItemInfo* one, std::uint32_t, void* to) noexcept -> D2RL::Units::Visit {
		auto& list = *static_cast<std::vector<std::uint32_t>*>(to);
		if (list.size() == MostSockets) return D2RL::Units::Visit::Stop;
		list.push_back(one->generationSeed);
		return D2RL::Units::Visit::Continue;
	};
	if (ItemSvc->forEachSocketedItem(Ctx, item, collect, &seeds, nullptr) != IR::Success || seeds.size() != sockets.in.size()) return;
	struct Native { void* game = nullptr; void* unit = nullptr; };
	const auto of = [](D2RL::UnitHandle unit) {
		Native found;
		(void)Units->withNativeUnit(Ctx, unit, [](const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* one, void* to) noexcept { *static_cast<Native*>(to) = {game, one}; }, &found);
		return found;
	};
	const Native me = of(player), it = of(item);
	std::string  bytes;
	if (!SkItemBytes::WriteOneItem(Ctx, me.game, me.unit, it.unit, bytes)) return;   // the writer does not look whose item it is: also for a mercenary's
	for (std::size_t i = 0; i < seeds.size(); ++i) if (sockets.in[i].code == Jewel)
		if (const int picture = JewelPicture(bytes, seeds[i], sockets.in[i].quality); picture >= 0) sockets.in[i].graphic = static_cast<std::uint32_t>(picture);
}
auto NameFor(std::string text) -> std::string { return CleanName(std::move(text)); }
auto PerfectOf(std::uint64_t unit, bool now) -> int {
	D2RL::ItemHandle item = D2RL::InvalidItemHandle;   // made and used on this thread only: it is one of the client's copy
	if (!Ready || unit == 0 || Units->toItemHandle(Ctx, unit, &item) != UR::Success) return 0;
	return PerfectItemState(Ctx, item, now);
}
void ConsoleCommand(const std::string& args) noexcept {
	if (Threads == nullptr || Ctx == nullptr) return;
	try {
		auto* command = new Command {args};
		if (Threads->runOnUiThread(Ctx, CommandOnUi, command) != D2RL::Threads::Result::Success) delete command;
	} catch (...) {
	}
}

}  // namespace Armory
