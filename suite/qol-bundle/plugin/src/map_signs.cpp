// Skorbis QoL Bundle - modules "Map Signs" ([map_signs]) and "Monster Dots" ([monster_dots]).
//
// Map Signs: a round sign on the map for the important drops on the ground (uniques, sets, runes from a chosen one up, shards, keys,
// organs, essences, statues), on the small and the big map. A drop far away stays on the map until it is picked up (we remember it).
// Also here: chests, super chests, wells (red = health, blue = mana, purple = water) and shrines (each type its own symbol, with the name, when wanted) until they are used, and an open circle (green at first) for the other
// things to open (barrels, urns, corpses, ...).
// A perfect unique or set item has its sign in a purple circle, also before it is identified (perfect.cpp, PerfectDrop). A drop that meets a ticked
// rule of the Loot Filter has a pentagram, with the switch and the colour of Loot Filter Marks (loot_marks.cpp); both together: the pentagram in purple.
// Monster Dots: a dot for every living monster near the player: normal, minion, champion, unique; a skull (and the name, when wanted)
// for super uniques and bosses. The game only knows the monsters in the rooms around the player.
// No hook: ground items, units, tables, map projection and drawing are all SDK (how strong and where a second map: map_look.cpp). The pictures are the cells of one sprite of the data
// mod (panel/skorbisqol/signs, order in sign_cells.inc). Drawn above the map's lines, but only where nothing else of the game's UI is: with a
// window, menu, tooltip or name on the screen, and on top of the HUD's pictures and texts, they are drawn below the game's UI (class Cover).
// Console "sksign".

#include "qol.h"
#include "overlay_draw.h"
#include "settings_model.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/widgets.h>
#include <D2RLPlugin/world.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

const char* const Sect  = "map_signs";
const char* const MSect = "monster_dots";
const char* const Atlas = "data/hd/global/ui/panel/skorbisqol/signs.sprite";

const D2RL::PluginContext*       Ctx     = nullptr;
const D2RL::OverlayService*      Overlay = nullptr;
const D2RL::UnitService*         Units   = nullptr;
const D2RL::InventoryService*    Inv     = nullptr;
const D2RL::DataTableService*    Tables  = nullptr;
const D2RL::LocalizationService* Loc     = nullptr;
const D2RL::WorldService*        World   = nullptr;
const D2RL::PanelService*        UiPanels  = nullptr;
const D2RL::SharedEventService*  Events  = nullptr;
const D2RL::StatService*         StatSvc = nullptr;
D2RL::SharedEvents::ListenerHandle HoverCb = D2RL::SharedEvents::InvalidHandle;
D2RL::Overlay::ListenerHandle    TopCb   = D2RL::Overlay::InvalidListenerHandle;
D2RL::Overlay::ListenerHandle    DrawCb  = D2RL::Overlay::InvalidListenerHandle;
bool        Ready  = false;
std::string Status = "not started";

// ---- the pictures ------------------------------------------------------------------------------------------------------------
const char* const Cells[] = {
#include "sign_cells.inc"
};
constexpr int CellCount = static_cast<int>(sizeof(Cells) / sizeof(Cells[0]));
constexpr int CellSize = 96, CellsARow = 12;
auto CellOf(const char* name) -> int {
	for (int i = 0; i < CellCount; ++i) if (std::string(Cells[i]) == name) return i;
	return -1;
}
int CellRune, CellShard, CellMaterial, CellUnique, CellSet, CellDotSmall, CellDotBig, CellBoss, CellRing, CellChest, CellSuperChest, CellWell, CellHealth, CellMana;
int CellShrine[23];   // by Shrines row, 0 = type not known
float SizeChest, SizeSuper, SizeWell, SizeShrine;   // the pictures fill their cell differently (a glow needs room)
// the look of the icons: painted (ne_), painted with stone basins (pa_), round signs (ro_), plain shapes (pl_), the first drawings (old)
void PickLook(const std::string& look, bool roundLid) {
	const std::string l = look == "round" ? "ro_" : look == "plain" ? "pl_" : look == "stone" ? "pa_" : "ne_";
	const bool painted = look != "round" && look != "plain" && look != "stone" && look != "drawn";
	SizeChest = painted ? 28.0f : 25.0f; SizeSuper = painted ? 38.0f : 32.0f; SizeWell = painted ? 36.0f : 30.0f; SizeShrine = painted ? 46.0f : 37.0f;
	const bool old = look == "drawn";
	const auto cell = [&](const char* name, const char* before) { return CellOf(old ? before : (l + name).c_str()); };
	CellChest = cell("chest", "chest"); CellSuperChest = cell("super", "super_chest");
	if (painted && roundLid) { CellChest = CellOf("ne_chest2"); CellSuperChest = CellOf("ne_super2"); }
	CellWell = cell("water", "well"); CellHealth = cell("life", "well_health"); CellMana = cell("mana", "well_mana");
	for (int i = 0; i < 23; ++i) {
		char name[8];
		std::snprintf(name, sizeof(name), "s%02d", i);
		CellShrine[i] = cell(name, "shrine");
		if (CellShrine[i] < 0) CellShrine[i] = CellShrine[0];
	}
	CellShrine[2] = CellHealth;   // Health and Mana Shrine are the life and the mana well
	CellShrine[3] = CellMana;
}

// ---- the colours, each a setting: the dots by rank, the names over skulls, the circle round other things and the names of shrines -------------
enum Col : int { CNormal = 0, CMinion, CChampion, CUnique, CSuper, CMonsterName, CCircle, CShrineName, CPerfect, ColCount };
const struct { const char* sect; const char* key; const char* def; } Cols[ColCount] = {
	{MSect, "normal_color", "255,255,255"}, {MSect, "minion_color", "226,184,84"}, {MSect, "champion_color", "72,130,255"}, {MSect, "unique_color", "226,184,84"},
	{MSect, "super_unique_color", "255,138,30"}, {MSect, "name_color", "255,190,110"}, {Sect, "clickables_color", "90,215,60"}, {Sect, "shrine_name_color", "255,190,110"}, {Sect, "perfect_color", "190,100,255"}};

// ---- settings (UI thread) ------------------------------------------------------------------------------------------------------
struct Settings {
	bool  perfect = true, rules = false;   // rules: Loot Filter Marks wants signs
	std::uint32_t ruleColour = 0;
	bool  drops = true, specific = false, unique = true, set = true, runes = true, shards = true, materials = true;
	bool  chests = true, superChests = true, things = true, marks = false, shrineName = false;
	int   runeFrom = 24;   // Ist
	char  runeColours = 'r';   // set in Label Signs: r = the colour of the name, t = by kind, c = every rune its own
	bool  full = false, stones = false;        // set there too: the game's pictures in the exact signs
	float size = 1;
	bool  dots = true, big = true, normal = true, minion = true, champion = true, uniqueMon = true, super = true, boss = true, superName = true, bossName = true;
	float farThings = 0, farShrines = 0, farMonsters = 0;   // in map units, 0 = as far as the game knows
	std::uint32_t rgb[ColCount] {};   // 0xRRGGBB, order of Col
} Cfg;
std::uint32_t CfgGen = 0xFFFFFFFF;
const char* const RuneNames[33] = {"El", "Eld", "Tir", "Nef", "Eth", "Ith", "Tal", "Ral", "Ort", "Thul", "Amn", "Sol", "Shael", "Dol", "Hel", "Io", "Lum",
	"Ko", "Fal", "Lem", "Pul", "Um", "Mal", "Ist", "Gul", "Vex", "Ohm", "Lo", "Sur", "Ber", "Jah", "Cham", "Zod"};

// "How far": yards in the settings, 1.5 map units each
auto Far(const char* sect, const char* key) -> float { const std::string v = CfgText(sect, key, "all"); return v == "all" ? 0.0f : std::clamp(std::strtof(v.c_str(), nullptr), 5.0f, 200.0f) * 1.5f; }
auto FarOptions() -> std::vector<SkModel::Opt> { return {{"all", "As far as the game knows"}, {"40", "40 yards"}, {"30", "30 yards"}, {"20", "20 yards"}, {"10", "10 yards"}}; }

void ReadSettings() {
	if (CfgGen == CfgGeneration()) return;
	CfgGen = CfgGeneration();
	const bool on = MarksOn();
	Cfg.drops     = CfgBool(Sect, "enabled", true) && on;
	Cfg.specific  = CfgText(Sect, "signs", "general") == "exact";
	Cfg.perfect   = CfgBool(Sect, "perfect", true);
	Cfg.rules     = LootMarksSign();
	Cfg.ruleColour = LootMarksColour();
	Cfg.unique    = CfgBool(Sect, "uniques", true);
	Cfg.set       = CfgBool(Sect, "sets", true);
	Cfg.runes     = CfgBool(Sect, "runes", true);
	Cfg.shards    = CfgBool(Sect, "shards", true);
	Cfg.materials = CfgBool(Sect, "materials", true);
	Cfg.chests      = CfgBool(Sect, "chests", true);
	Cfg.superChests = CfgBool(Sect, "super_chests", true);
	const std::string marks = CfgText(Sect, "shrines_wells", "icons");
	Cfg.marks       = marks == "icons" || marks == "names";
	Cfg.shrineName  = marks == "names";
	Cfg.things      = CfgBool(Sect, "clickables", true);
	Cfg.farThings   = Far(Sect, "distance");
	Cfg.farShrines  = Far(Sect, "distance_shrines");
	Cfg.farMonsters = Far(MSect, "distance");
	for (int i = 0; i < ColCount; ++i) {
		const SkModel::Colour c = SkModel::RgbOr(CfgText(Cols[i].sect, Cols[i].key, Cols[i].def), Cols[i].def);
		Cfg.rgb[i] = static_cast<std::uint32_t>(c.r) << 16 | static_cast<std::uint32_t>(c.g) << 8 | static_cast<std::uint32_t>(c.b);
	}
	PickLook(CfgText(Sect, "icon_look", "painted"), CfgText(Sect, "chest_shape", "straight") == "round");
	Cfg.size      = std::clamp(CfgFloat(Sect, "size_percent", 100), 50.0f, 200.0f) / 100.0f;
	const std::string from = CfgText(Sect, "runes_from", "Ist");
	Cfg.runeFrom = 24;
	for (int i = 0; i < 33; ++i) if (from == RuneNames[i]) Cfg.runeFrom = i + 1;
	const std::string colours = CfgText("label_signs", "rune_colours", "text");
	Cfg.runeColours = colours == "kind" ? 't' : colours == "many" ? 'c' : 'r';
	Cfg.full      = CfgText("label_signs", "look", "one") == "full";
	Cfg.stones    = colours == "stones";
	Cfg.dots      = CfgBool(MSect, "enabled", true) && on;
	Cfg.big       = CfgText(MSect, "size", "big") != "small";
	Cfg.normal    = CfgBool(MSect, "normal", true);
	Cfg.minion    = CfgBool(MSect, "minion", true);
	Cfg.champion  = CfgBool(MSect, "champion", true);
	Cfg.uniqueMon = CfgBool(MSect, "unique", true);
	Cfg.super     = CfgBool(MSect, "super_unique", true);
	Cfg.boss      = CfgBool(MSect, "boss", true);
	Cfg.superName = CfgBool(MSect, "super_unique_name", true);
	Cfg.bossName  = CfgBool(MSect, "boss_name", true);
}

// ---- which sign (UI thread) ------------------------------------------------------------------------------------------------------
auto ItemCell(const D2RL::Items::ItemInfo& it) -> int {   // -1 = no sign on the map
	char code[5] {static_cast<char>(it.code), static_cast<char>(it.code >> 8), static_cast<char>(it.code >> 16), static_cast<char>(it.code >> 24), 0};
	for (int i = 3; i >= 0 && (code[i] == ' ' || code[i] == 0); --i) code[i] = 0;
	const std::string c = code;
	if (c.size() == 3 && c[0] == 'r' && c[1] >= '0' && c[1] <= '3' && c[2] >= '0' && c[2] <= '9') {
		const int n = (c[1] - '0') * 10 + c[2] - '0';
		if (!Cfg.runes || n < Cfg.runeFrom || n > 33) return -1;
		if (!Cfg.specific) return CellRune;
		const int own = CellOf((Cfg.runeColours + c.substr(1)).c_str());
		return own >= 0 ? own : CellOf(code);
	}
	if (c.size() == 3 && c[0] == 'x' && c[1] == 'a' && c[2] >= '1' && c[2] <= '5') return !Cfg.shards ? -1 : Cfg.specific ? CellOf(code) : CellShard;
	const bool more = c.size() == 3 && c[0] == 'u' && c[1] == 'm' && c[2] >= '1' && c[2] <= '6';   // the ancients' jewel fragments: no sign of their own
	static const char* const Mat[] = {"pk1", "pk2", "pk3", "dhn", "mbr", "bey", "ua1", "ua2", "ua3", "ua4", "ua5", "tes", "ceh", "bet", "fed", "toa"};
	if (more || std::any_of(std::begin(Mat), std::end(Mat), [&](const char* m) { return c == m; })) {
		if (!Cfg.materials) return -1;
		const int own = Cfg.specific ? CellOf(code) : -1;
		return own >= 0 ? own : CellMaterial;
	}
	if (it.quality == D2RL::Items::Quality::Unique) {
		if (!Cfg.unique) return -1;
		return Cfg.specific && c == "cjw" ? CellOf("cjw") : Cfg.specific && c == "jew" ? CellOf("jew_unique") : CellUnique;
	}
	if (it.quality == D2RL::Items::Quality::Set) return Cfg.set ? CellSet : -1;
	return -1;
}

// ---- state (UI thread) -------------------------------------------------------------------------------------------------------------
struct Drop { float x, y; std::uint32_t code, level; D2RL::Items::ItemInfo info; std::uint32_t seen; int perfect = 0; std::vector<std::uint64_t> rules {}; };   // perfect: PerfectDrop; rules: LootMarkRules
std::unordered_map<std::uint32_t, Drop> Drops;   // by runtime id
struct Use { D2RL::Units::UnitInfo unit; std::uint32_t shrine = 0; int super = -1; bool near = false; };   // shrine: Shrines row, asked while it is near; super: SuperChest
std::unordered_map<std::uint64_t, Use> Objects;   // unused chests, wells, shrines, ...: by what stands where
// not by unit id: the game gives a chest a new one when you come back to it, and the old one would stay on the map for good
auto PlaceOf(const D2RL::Units::UnitInfo& u) -> std::uint64_t {
	return static_cast<std::uint64_t>(u.levelId & 0x3FF) << 54 | static_cast<std::uint64_t>(u.identity.classId & 0xFFF) << 42
		| static_cast<std::uint64_t>(static_cast<std::uint32_t>(u.x) & 0x1FFFFF) << 21 | (static_cast<std::uint32_t>(u.y) & 0x1FFFFF);
}
std::uint64_t Game = 0, DropsAt = 0;
std::uint64_t ObjectsAt = 0;
// Signs are for loot, not for things a player had and dropped again: no sign for an item that was in the player's hands before, or that
// lies somewhere else than where it was seen first (then another player carried it). By unit id, it stays the same when an item changes its place.
std::unordered_set<std::uint32_t> Held;
struct Spot { std::int32_t x, y; };
std::unordered_map<std::uint32_t, Spot> FirstSeen;
// Gold has no such history, a pile the player drops is a new one: it is his when his own gold went down by just that amount around the time it came up
constexpr std::uint32_t GoldCode = 0x20646C67, StatGold = 14;   // "gld "
constexpr std::uint64_t GoldMs = 3000;
struct GoldMove { std::int32_t amount; std::uint32_t id; std::uint64_t at; };   // id: of the pile
std::vector<GoldMove> GoldGone, GoldNew;
std::int32_t GoldHad = -1;   // -1 = not known
void OwnGold(const D2RL::PluginContext* c, D2RL::UnitHandle player) {   // after the look at the ground
	const std::uint64_t now = NowMs();
	std::int32_t gold = 0;
	if (StatSvc == nullptr || StatSvc->readStat(c, player, StatGold, 0, D2RL::Stats::ValueKind::Effective, &gold) != D2RL::Stats::Result::Success) return;
	if (GoldHad > gold) GoldGone.push_back({GoldHad - gold, 0, now});
	GoldHad = gold;
	for (auto* all : {&GoldGone, &GoldNew}) std::erase_if(*all, [&](const GoldMove& m) { return now - m.at > GoldMs; });
	for (auto& gone : GoldGone)
		for (auto& pile : GoldNew)
			if (gone.amount != 0 && gone.amount == pile.amount) {
				Held.insert(pile.id);
				gone.amount = pile.amount = 0;
			}
}
std::uint32_t Scan = 0, LastItems = 0, LastUnits = 0, LastObjects = 0, UnitResult = 0, ItemResult = 0;

auto MarkOf(const Drop& d) -> SignMark {
	const bool perfect = Cfg.drops && Cfg.perfect && d.perfect == 1, rule = Cfg.rules && LootMarksStand(d.rules);   // also for a far one: an unticked rule takes its sign away
	return perfect && rule ? SignMark::Both : perfect ? SignMark::Perfect : rule ? SignMark::Filter : SignMark::None;
}
auto CellFor(const Drop& d, SignMark mark) -> int {   // -1 = no sign on the map
	const int cell = Cfg.drops ? ItemCell(d.info) : -1;
	if (mark == SignMark::Filter || mark == SignMark::Both) return cell < 0 ? CellUnique : cell;   // the pentagram takes its place
	if (mark != SignMark::Perfect || cell >= 0) return cell;
	return d.info.quality == D2RL::Items::Quality::Unique ? CellUnique : d.info.quality == D2RL::Items::Quality::Set ? CellSet : -1;   // also with the signs of all uniques or sets switched off
}

struct Kind { bool boss = false; std::string name; bool npc = false; bool read = false; bool friendly = false; };   // friendly: fights for the player or for nobody (Act 5 soldiers)
std::unordered_map<std::uint32_t, Kind> Kinds;   // by MonStats class

auto Column(D2RL::DataTables::Bank bank, D2RL::DataTables::TableId table, std::uint32_t id, const char* name, std::int64_t& out) -> bool {
	D2RL::DataTables::RowView row {};
	row.structSize = D2RL::DataTables::RowViewSize;
	D2RL::DataTables::ColumnInfo column {};
	column.structSize = D2RL::DataTables::ColumnInfoSize;
	if (Tables->findRowById(Ctx, bank, table, id, &row) != D2RL::DataTables::Result::Success
		|| Tables->getColumnInfo(Ctx, table, name, &column) != D2RL::DataTables::Result::Success) return false;
	D2RL::DataTables::ColumnValue value {};
	value.structSize = D2RL::DataTables::ColumnValueSize;
	value.type = column.type;
	if (Tables->readColumn(Ctx, &row, &column, &value) != D2RL::DataTables::Result::Success) return false;
	out = value.integer;
	return true;
}
// names: the loader has no name columns for these tables, so the text keys are the ones of the game's own tables ("Fallen")
struct MonsterNameKey { std::uint32_t id; const char* key; };
#include "monster_names.inc"
template <std::size_t N>
auto KeyOf(const MonsterNameKey (&table)[N], std::uint32_t id) -> std::string {
	for (const auto& k : table) if (k.id == id) return k.key;
	return {};
}
auto TextOf(const std::string& key) -> std::string {
	char text[256] {};
	std::uint32_t need = 0;
	if (key.empty() || Loc == nullptr || Loc->getStringByKey(Ctx, ("d2r:" + key).c_str(), text, sizeof(text), &need) != D2RL::Localization::Result::Success) return {};
	std::string s = text;   // names can carry a colour code
	for (std::size_t at; (at = s.find("\xC3\xBF" "c")) != std::string::npos && at + 4 <= s.size();) s.erase(at, 4);
	return s;
}
auto KindOf(D2RL::DataTables::Bank bank, std::uint32_t cls) -> const Kind& {
	Kind& k = Kinds[cls];
	if (k.read) return k;
	k.read = true;
	std::int64_t v = 0;
	k.boss = Column(bank, D2RL::DataTables::TableId::MonStats, cls, "boss", v) && v != 0;
	k.npc  = Column(bank, D2RL::DataTables::TableId::MonStats, cls, "npc", v) && v != 0;
	k.friendly = Column(bank, D2RL::DataTables::TableId::MonStats, cls, "Align", v) && v != 0;
	k.name = TextOf(KeyOf(MonsterNameKeys, cls));
	return k;
}
enum class Thing : std::uint8_t { None, Chest, Well, Health, Mana, Shrine, Other };
std::unordered_map<std::uint32_t, Thing> Things;   // by Objects class
auto ThingOf(D2RL::DataTables::Bank bank, std::uint32_t cls) -> Thing {
	const auto at = Things.find(cls);
	if (at != Things.end()) return at->second;
	std::int64_t fn = 0, kind = 0, click = 1;
	Thing t = Thing::None;
	(void)Column(bank, D2RL::DataTables::TableId::Objects, cls, "Selectable0", click);   // 0 = torches, gold heaps and the like, which carry such a number too
	if (click != 0 && Column(bank, D2RL::DataTables::TableId::Objects, cls, "OperateFn", fn)) {
		switch (fn) {
		case 4: t = Thing::Chest; break;   // which of them are super chests is not in the table: SuperChest
		case 2:   // the table calls health and mana wells shrines too: Parm0 1 = health, 2 = mana, 3 = a real shrine
			(void)Column(bank, D2RL::DataTables::TableId::Objects, cls, "Parm0", kind);
			t = kind == 1 ? Thing::Health : kind == 2 ? Thing::Mana : Thing::Shrine;
			break;
		case 22: t = Thing::Well; break;
		case 30: case 39: case 40: case 41: case 57: case 58: case 59: t = Thing::Chest; break;        // trapped and quest chests
		// casket, urn / basket, barrels, corpse / crate / hidden stash, armor stand, weapon rack, bookshelf, Wirt, jungle stash, evil urn
		case 1: case 3: case 5: case 7: case 14: case 19: case 20: case 26: case 33: case 51: case 68: t = Thing::Other; break;
		default: break;
		}
	}
	return Things[cls] = t;
}
// the sparkling chests (InitFn 57) carry the mark too, but Skorbis counts them as normal chests
auto Sparkling(const D2RL::Units::UnitInfo& u) -> bool {
	std::int64_t init = 0;
	return Column(u.bank, D2RL::DataTables::TableId::Objects, u.identity.classId, "InitFn", init) && init == 57;
}
// Map Reveal: an object of the level's own list. The game's numbers 574 to 581 only say what the host puts there: a shrine of this type, a super chest, a chest
auto FixedThing(D2RL::DataTables::Bank bank, std::uint32_t cls, int& super, std::uint32_t& shrine) -> Thing {
	std::int64_t init = 0;
	if (cls < 574 || cls > 581 || !Column(bank, D2RL::DataTables::TableId::Objects, cls, "InitFn", init) || init != 79) return ThingOf(bank, cls);
	if (cls >= 580) { super = cls == 580 ? 1 : 0; return Thing::Chest; }
	static constexpr std::uint32_t Rows[] = {6, 7, 0, 12, 13, 14};   // Shrines rows: armor, combat, a resistance (which one is not known), skill, mana recharge, stamina
	shrine = Rows[cls - 574];
	return Thing::Shrine;
}
std::unordered_map<std::uint32_t, std::string> ShrineNames;   // by Shrines row
auto ShrineType(const D2RL::PluginContext* c, const D2RL::Units::UnitInfo& u) -> std::uint32_t {   // 0 = not known
	D2RL::UnitHandle h = D2RL::InvalidUnitHandle;
	D2RL::World::ObjectInfo o {};
	o.structSize = D2RL::World::ObjectInfoSize;
	if (World == nullptr || Units->handleFromIdentity(c, &u.identity, &h) != D2RL::Units::Result::Success
		|| World->getObjectInfo(c, h, &o) != D2RL::World::Result::Success || o.shrineType == D2RL::Lifecycle::InvalidUnitId) return 0;
	return o.shrineType;
}
auto ShrineName(std::uint32_t type) -> std::string {
	if (type == 0) return {};
	const auto at = ShrineNames.find(type);
	if (at != ShrineNames.end()) return at->second;
	return ShrineNames[type] = TextOf("ShrId" + std::to_string(type));
}
std::unordered_map<std::uint32_t, std::string> SuperNames;
auto SuperName(std::uint32_t row) -> const std::string& {
	const auto at = SuperNames.find(row);
	if (at != SuperNames.end()) return at->second;
	return SuperNames[row] = TextOf(KeyOf(SuperUniqueNameKeys, row));
}

// ---- what is drawn (UI thread -> render thread) --------------------------------------------------------------------------------------
struct Mark { float x, y, size; int cell; std::uint32_t tint; std::string name; bool inside = true; float alpha = 1; bool above = false; std::uint32_t nameTint = 0xFFFFFF; SignMark mark = SignMark::None; };
struct Picture { std::vector<Mark> marks; std::uint32_t perfect = 0, rule = 0; std::uint64_t at = 0; float px = 1; D2RL::Overlay::Rect clip {}; } Shown;
std::mutex Lock;
std::atomic<float> ScreenW {0}, ScreenH {0};

// ---- above the map's lines or below all UI (UI thread) ---------------------------------------------------------------------------------
// The overlay has two places: below all of the game's UI (the map's lines go over our marks) and above all of it (our marks go over windows
// and tooltips). So a mark goes above only while the screen is free: no window, menu, dialog, chat, tooltip or name, and no HUD part there.
struct Box { float l, t, r, b; };
namespace W = D2RL::Widgets;
struct CoverState { bool all = true; std::string why = "not looked yet"; std::vector<Box> hud; } Cover;
float LookUs = 0;   // what the look costs, microseconds, smoothed
float LookFreeUs = 0, LookMaxUs = 0;   // the same only while the screen was free, and the worst one
std::uint64_t NameAt = 0;   // the game showed the name of an object, a player or an NPC
struct Child { W::WidgetHandle h; std::string name, type; };
auto __cdecl OnChild(const D2RL::PluginContext*, const W::WidgetInfo* info, void* data) noexcept -> W::Visit {
	static_cast<std::vector<Child>*>(data)->push_back({info->widget, info->name, info->typeName});
	return W::Visit::Continue;
}
auto ShownChildren(const D2RL::PluginContext* c, W::WidgetHandle parent) -> std::vector<Child> {
	std::vector<Child> all;
	std::uint32_t count = 0;
	(void)Widgets->forEachChildWidget(c, parent, OnChild, &all, &count);
	std::erase_if(all, [&](const Child& w) {
		W::State st {};
		return w.h == W::InvalidHandle || Widgets->getWidgetState(c, w.h, &st) != W::Result::Success || !st.visible;
	});
	return all;
}
auto BoxOf(const D2RL::PluginContext* c, W::WidgetHandle h, Box& b) -> bool {
	W::LayoutRect r {};
	r.structSize = W::LayoutRectSize;
	if (Widgets->getWidgetLayoutRect(c, h, &r) != W::Result::Success || r.width < 1 || r.height < 1) return false;
	const W::Point lt {r.x, r.y}, rb {r.x + r.width, r.y + r.height};
	W::Point a {}, z {};
	if (Widgets->uiToOverlayPoint(c, &lt, &a) != W::Result::Success || Widgets->uiToOverlayPoint(c, &rb, &z) != W::Result::Success) return false;
	b = {a.x, a.y, z.x, z.y};
	return true;
}
// panels that belong to the HUD; every other panel on the screen counts as a window
auto IsHud(const std::string& n) -> bool {
	static const char* const Names[] = {"HUDPanel", "HUDWarnings", "HUDMonsterHealth", "HUDLevelNames", "HUDMessagePanel", "HireablesPanel", "MiniMenuPanel",
		"skorbis-ui-bundle/MiniViews", "skorbis-ui-bundle/BuffHud"};
	return std::any_of(std::begin(Names), std::end(Names), [&](const char* h) { return n == h; });
}
// always there and empty while no window is open: the frames beside the windows, the tooltips (asked for above), the console and the like
auto IsFrame(const std::string& n) -> bool {
	static const char* const Names[] = {"AutoMap", "PanelBordersPanel", "FocusManager", "TooltipsPanel", "InGameMoviePlayerPanel", "ConsolePanel",
		"ShowItemsPanel",        // the item names while Alt is held: a mark under a name goes below by itself (FreeAt)
		"CandidateListPanel"};   // suggestions while typing Chinese and the like, stays for good once the chat was open
	return std::any_of(std::begin(Names), std::end(Names), [&](const char* h) { return n == h; });
}
// the pictures and texts of a HUD panel: a widget without a size or as big as half the screen only holds others
// The HUD has close to 1000 of them (Mini Views, Status HUD) and asking for all at once took 10 to 19 ms. So it is a round over many frames:
// a little of it in every frame, and the last full round counts until the next one is done.
struct HudRound {
	struct Todo { W::WidgetHandle h; int deep; bool open; };   // open: ask for its children, else for its own state and size
	std::vector<Todo> todo;
	std::vector<Box> found;
	bool running = false;
	std::uint64_t doneAt = 0;
} Round;
auto __cdecl OnHudChild(const D2RL::PluginContext*, const W::WidgetInfo* info, void* data) noexcept -> W::Visit {
	if (info->widget != W::InvalidHandle) Round.todo.push_back({info->widget, *static_cast<const int*>(data), false});
	return W::Visit::Continue;
}
void HudStep(const D2RL::PluginContext* c, const std::vector<Child>& panels) {
	constexpr std::uint64_t PauseMs = 300;
	constexpr auto Budget = std::chrono::microseconds(150);
	if (!Round.running) {
		if (Round.doneAt != 0 && NowMs() - Round.doneAt < PauseMs) return;
		Round.todo.clear();
		Round.found.clear();
		for (const auto& p : panels) if (IsHud(p.name)) Round.todo.push_back({p.h, 0, true});
		Round.running = true;
	}
	const auto from = std::chrono::steady_clock::now();
	const float most = 0.25f * ScreenW.load() * ScreenH.load();
	while (!Round.todo.empty() && std::chrono::steady_clock::now() - from < Budget) {
		const auto t = Round.todo.back();
		Round.todo.pop_back();
		if (t.open) {
			int deep = t.deep;
			std::uint32_t count = 0;
			(void)Widgets->forEachChildWidget(c, t.h, OnHudChild, &deep, &count);
			continue;
		}
		W::State st {};
		Box b {};
		if (Widgets->getWidgetState(c, t.h, &st) != W::Result::Success || !st.visible) continue;   // hidden, or gone since the last frame
		if (BoxOf(c, t.h, b) && (b.r - b.l) * (b.b - b.t) < most) Round.found.push_back(b);
		else if (t.deep < 3) Round.todo.push_back({t.h, t.deep + 1, true});
	}
	if (!Round.todo.empty()) return;
	// a part inside another one adds nothing
	std::sort(Round.found.begin(), Round.found.end(), [](const Box& a, const Box& b) { return (a.r - a.l) * (a.b - a.t) > (b.r - b.l) * (b.b - b.t); });
	Cover.hud.clear();
	for (const auto& b : Round.found)
		if (std::none_of(Cover.hud.begin(), Cover.hud.end(), [&](const Box& o) { return b.l >= o.l && b.t >= o.t && b.r <= o.r && b.b <= o.b; })) Cover.hud.push_back(b);
	Round.running = false;
	Round.doneAt = NowMs();
}
void LookAtScreen(const D2RL::PluginContext* c) {
	const auto below = [](std::string why) { Cover.all = true; Cover.why = std::move(why); };
	Cover.all = false;
	Cover.why.clear();
	const std::uint64_t now = NowMs();
	D2RL::Panels::UiState ui {};
	ui.structSize = D2RL::Panels::UiStateSize;
	if (UiPanels == nullptr || UiPanels->getUiState(c, &ui) != D2RL::Panels::Result::Success) return below("no panel service");
	if ((ui.flags & ~D2RL::Panels::UiControllerInput) != 0) return below("menu, talk or chat");
	if ((ui.openStockPanels & ~(1ull << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Automap))) != 0) return below("window");
	if (now - NameAt < 120) return below("name under the mouse");
	if (TipBoxShown(120)) return below("tooltip");
	W::UiFocus focus {};
	focus.structSize = W::UiFocusSize;
	if (Widgets->getUiFocus(c, &focus) == W::Result::Success && (focus.hovered.flags & W::FocusPresent) != 0 && std::string(focus.hovered.panelName) != "AutoMap")
		return below("mouse on " + std::string(focus.hovered.panelName) + "/" + focus.hovered.widgetName);   // its tooltip can be anywhere
	const auto panels = ShownChildren(c, W::InvalidHandle);
	for (const auto& p : panels) if (!IsFrame(p.name) && !IsHud(p.name)) return below("panel " + p.name);
	HudStep(c, panels);
	if (Round.doneAt == 0) return below("first look at the HUD not done yet");
}
auto FreeAt(const Mark& m, float px, const GroundLabel* labels, int count) -> bool {
	const float half = m.size * px / 2 * 0.8f, wide = m.name.empty() ? half : std::max(half, 5.5f * px * static_cast<float>(m.name.size()));
	const Box me {m.x - wide, m.y - half - (m.name.empty() ? 0 : 24 * px), m.x + wide, m.y + half};
	const auto hit = [&](const Box& o) { return me.l < o.r && o.l < me.r && me.t < o.b && o.t < me.b; };
	for (const auto& o : Cover.hud) if (hit(o)) return false;
	for (int i = 0; i < count; ++i) if (hit({labels[i].x, labels[i].y, labels[i].x + labels[i].w, labels[i].y + labels[i].h})) return false;
	return true;
}
void __cdecl OnHover(const D2RL::PluginContext*, D2RL::SharedEvents::HoverDisplayEvent* e, void*) noexcept {
	if (e != nullptr && e->kind != D2RL::SharedEvents::HoverDisplayKind::Monster) NameAt = NowMs();
}

struct UnitScan { std::vector<D2RL::Units::UnitInfo> list; };
auto __cdecl OnUnit(const D2RL::PluginContext*, const D2RL::Units::UnitInfo* info, void* data) noexcept -> D2RL::Units::Visit {
	static_cast<UnitScan*>(data)->list.push_back(*info);
	return D2RL::Units::Visit::Continue;
}
auto __cdecl OnItem(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* data) noexcept -> D2RL::Inventory::IterationAction {
	const auto level = *static_cast<std::uint32_t*>(data);
	++LastItems;
	if (!LootShown(item->runtimeId)) return D2RL::Inventory::IterationAction::Continue;   // hidden by the Loot Filter: no sign
	const auto [first, isNew] = FirstSeen.try_emplace(item->runtimeId, Spot {item->x, item->y});
	if (isNew && item->code == GoldCode) GoldNew.push_back({item->quantity, item->runtimeId, NowMs()});
	if (first->second.x != item->x || first->second.y != item->y) Held.insert(item->runtimeId);
	if (Held.contains(item->runtimeId)) { Drops.erase(item->runtimeId); return D2RL::Inventory::IterationAction::Continue; }
	Drop& d = Drops[item->runtimeId];
	d = {static_cast<float>(item->x), static_cast<float>(item->y), item->code, level, *item, Scan, Cfg.drops && Cfg.perfect ? PerfectDrop(*item) : 0, Cfg.rules ? LootMarkRules(*item) : std::vector<std::uint64_t> {}};
	return D2RL::Inventory::IterationAction::Continue;
}

auto __cdecl OnOwnItem(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void*) noexcept -> D2RL::Inventory::IterationAction {
	if (item->container != D2RL::Items::ItemContainer::Ground) Held.insert(item->runtimeId);
	return D2RL::Inventory::IterationAction::Continue;
}

void ScanDrops(const D2RL::PluginContext* c, const D2RL::Units::UnitInfo& me) {
	D2RL::PlayerHandle player {};
	if (Inv->getLocalPlayer(c, &player) != D2RL::Inventory::Result::Success) return;
	++Scan;
	LastItems = 0;
	const D2RL::Inventory::ItemFilter filter {D2RL::Inventory::ItemFilterSize, 0, D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Ground), 0};
	// five times a second only what he carries: the shared stash can have thousands of items. The stash every 5 seconds: what lies there is his too
	const std::uint32_t stash = D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::PersonalStash) | D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::SharedStash);
	const D2RL::Inventory::ItemFilter his {D2RL::Inventory::ItemFilterSize, 0, Scan % 25 == 1 ? D2RL::Items::AllItemContainers : D2RL::Items::AllItemContainers & ~stash, 0};
	(void)Inv->forEachInventoryItem(c, player, &his, OnOwnItem, nullptr);
	std::uint32_t level = me.levelId;
	const auto r = Inv->forEachGroundItem(c, player, &filter, OnItem, &level);
	ItemResult = static_cast<std::uint32_t>(r);
	if (r != D2RL::Inventory::Result::Success) return;
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	if (Units->getLocalPlayer(c, &unit) == D2RL::Units::Result::Success) OwnGold(c, unit);
	for (const auto id : Held) Drops.erase(id);
	// not on the list any more although we stand near it = picked up
	for (auto it = Drops.begin(); it != Drops.end();) {
		const float dx = it->second.x - static_cast<float>(me.x), dy = it->second.y - static_cast<float>(me.y);
		const bool gone = it->second.seen != Scan && it->second.level == me.levelId && dx * dx + dy * dy < 30 * 30;
		if (!gone && it->second.perfect < 0 && it->second.seen != Scan) it->second.perfect = PerfectDrop(it->second.info);   // the answer came after the player had left
		it = gone ? Drops.erase(it) : std::next(it);
	}
	if (Drops.size() > 4000) Drops.clear();
	if (FirstSeen.size() > 40000) FirstSeen.clear();
}

void Collect(const D2RL::PluginContext* c) {
	ReadSettings();
	Picture p;
	p.at = NowMs();
	p.px = std::max(0.5f, ScreenH.load() / 1440.0f);
	p.perfect = Cfg.rgb[CPerfect];
	p.rule = Cfg.ruleColour;
	const bool drops = Cfg.drops || (Cfg.rules && LootMarksInUse());
	std::uint64_t game = 0;
	D2RL::Overlay::AutomapInfo map {};
	map.structSize = D2RL::Overlay::AutomapInfoSize;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo me {};
	me.structSize = D2RL::Units::UnitInfoSize;
	const bool in = (drops || Cfg.dots) && GameNumber(game) && Units->getLocalPlayer(c, &player) == D2RL::Units::Result::Success
		&& Units->getUnitInfo(c, player, &me) == D2RL::Units::Result::Success;
	if (in && game != Game) { Game = game; Drops.clear(); Held.clear(); FirstSeen.clear(); GoldGone.clear(); GoldNew.clear(); GoldHad = -1; Objects.clear(); Kinds.clear(); SuperNames.clear(); Things.clear(); ShrineNames.clear(); SuperChestNewGame(); }
	if (in && drops && p.at - DropsAt > 200) { DropsAt = p.at; ScanDrops(c, me); }   // also with the map closed: remember what fell
	const auto within = [&](float x, float y, float limit) { return limit <= 0 || std::hypot(x - static_cast<float>(me.x), y - static_cast<float>(me.y)) <= limit; };
	const bool useThings = in && Cfg.drops && (Cfg.chests || Cfg.superChests || Cfg.things || Cfg.marks);
	if (useThings && p.at - ObjectsAt > 100) {   // also with the map closed: remember what we came by
		ObjectsAt = p.at;
		UnitScan scan;
		D2RL::Units::UnitQuery q {};
		q.structSize = D2RL::Units::UnitQuerySize;
		q.kindMask = D2RL::Units::KindObject;
		q.classId = D2RL::Lifecycle::InvalidUnitId;
		(void)Units->forEachUnit(c, &q, OnUnit, &scan, nullptr);
		LastObjects = static_cast<std::uint32_t>(scan.list.size());
		for (const auto& u : scan.list) {
			if (u.mode == 0 && (u.flags & D2RL::Units::UnitInTown) == 0) {   // mode 0 = not opened yet
				Use& o = Objects[PlaceOf(u)];
				o.unit = u;
				const Thing t = ThingOf(u.bank, u.identity.classId);
				o.near = o.near || within(static_cast<float>(u.x), static_cast<float>(u.y), t == Thing::Chest || t == Thing::Other ? Cfg.farThings : Cfg.farShrines);
				if (o.shrine == 0 && Cfg.marks && t == Thing::Shrine) o.shrine = ShrineType(c, u);
				if (o.super < 0 && t == Thing::Chest) o.super = Sparkling(u) ? 0 : SuperChest(u.identity.id);
			} else Objects.erase(PlaceOf(u));
		}
	}
	if (in && Overlay->getAutomapInfo(c, &map) == D2RL::Overlay::Result::Success && map.shown != 0) {
		p.clip = map.rectangle;
		float unused = 0;
		const bool both = MapSecond(unused, unused, unused);   // then the big map needs the marks outside the small one too
		const auto place = [&](float x, float y, float size, int cell, std::uint32_t tint, std::string name = {}, Col nameColour = CMonsterName) {
			const D2RL::Overlay::WorldPosition w {x, y};
			D2RL::Overlay::Point at {};
			bool visible = false;
			if (cell >= 0 && Overlay->worldToAutomap(c, &w, &at, &visible) == D2RL::Overlay::Result::Success && (visible || both))
				p.marks.push_back({at.x, at.y, size, cell, tint, std::move(name), visible, 1, false, Cfg.rgb[nameColour]});
		};
		if (useThings) {
			const auto sign = [&](Thing t, float x, float y, int super, std::uint32_t shrine) {
				switch (t) {
				case Thing::Chest:
					if (super > 0 ? Cfg.superChests : Cfg.chests)
						place(x, y, (super > 0 ? SizeSuper : SizeChest) * Cfg.size, super > 0 ? CellSuperChest : CellChest, 0xFFFFFF);
					break;
				case Thing::Health: if (Cfg.marks) place(x, y, SizeWell * Cfg.size, CellHealth, 0xFFFFFF); break;
				case Thing::Mana:   if (Cfg.marks) place(x, y, SizeWell * Cfg.size, CellMana, 0xFFFFFF); break;
				case Thing::Well:   if (Cfg.marks) place(x, y, SizeWell * Cfg.size, CellWell, 0xFFFFFF); break;
				case Thing::Shrine: if (Cfg.marks) place(x, y, SizeShrine * Cfg.size, CellShrine[shrine < 23 ? shrine : 0], 0xFFFFFF, Cfg.shrineName ? ShrineName(shrine) : std::string {}, CShrineName); break;
				case Thing::Other:  if (Cfg.things) place(x, y, 15 * Cfg.size, CellRing, Cfg.rgb[CCircle]); break;
				default: break;
				}
			};
			std::vector<RevealedThing> fixed;   // Map Reveal: what stands at fixed places in the rooms where the player was not yet
			const bool whole = (me.flags & D2RL::Units::UnitInTown) == 0 && MapRevealThings(me.levelId, fixed);
			for (const auto& f : fixed) {
				int super = 0;
				std::uint32_t shrine = 0;
				const Thing t = FixedThing(me.bank, f.cls, super, shrine);
				sign(t, f.x, f.y, super, shrine);
			}
			for (const auto& [where, o] : Objects)   // far ones stay on the map
				if (o.unit.levelId == me.levelId && (o.near || whole))
					sign(ThingOf(o.unit.bank, o.unit.identity.classId), static_cast<float>(o.unit.x), static_cast<float>(o.unit.y), o.super, o.shrine);
		}
		if (Cfg.dots) {
			UnitScan scan;
			scan.list.reserve(256);
			D2RL::Units::UnitQuery q {};
			q.structSize = D2RL::Units::UnitQuerySize;
			q.kindMask = D2RL::Units::KindMonster;
			q.classId = D2RL::Lifecycle::InvalidUnitId;
			UnitResult = static_cast<std::uint32_t>(Units->forEachUnit(c, &q, OnUnit, &scan, nullptr));
			LastUnits = static_cast<std::uint32_t>(scan.list.size());
			std::vector<Mark> top;
			const float k = Cfg.big ? 1.0f : 0.0f;
			for (const auto& u : scan.list) {
				if ((u.flags & (D2RL::Units::UnitDeadOrDying | D2RL::Units::UnitInTown)) != 0 || (u.flags & D2RL::Units::UnitAttackable) == 0
					|| u.owner != D2RL::InvalidUnitHandle || u.levelId != me.levelId) continue;
				const Kind& kind = KindOf(u.bank, u.identity.classId);
				if (kind.npc || kind.friendly) continue;
				D2RL::UnitHandle h = D2RL::InvalidUnitHandle;
				D2RL::Units::MonsterInfo m {};
				m.structSize = D2RL::Units::MonsterInfoSize;
				if (Units->handleFromIdentity(c, &u.identity, &h) == D2RL::Units::Result::Success) (void)Units->getMonsterInfo(c, h, &m);
				if (m.hirelingAct != 0) continue;
				const float x = static_cast<float>(u.preciseX) / 65536.0f, y = static_cast<float>(u.preciseY) / 65536.0f;
				if (!within(x, y, Cfg.farMonsters)) continue;
				const std::size_t before = p.marks.size();
				// sizes in pixels of a 1440 high window: cell size (the picture fills most of it)
				if (kind.boss) {
					if (Cfg.boss) place(x, y, 50 + 10 * k, CellBoss, 0xFFFFFF, Cfg.bossName ? kind.name : std::string {});
				} else if ((m.typeFlags & D2RL::Units::MonsterSuperUnique) != 0) {
					if (Cfg.super) place(x, y, 15.5f + 4.5f * k, CellDotBig, Cfg.rgb[CSuper], Cfg.superName ? SuperName(m.superUniqueId) : std::string {});
				} else if ((m.typeFlags & D2RL::Units::MonsterChampion) != 0) {   // before unique: champions have both flags
					if (Cfg.champion) place(x, y, 12.5f + 3.3f * k, CellDotBig, Cfg.rgb[CChampion]);
				} else if ((m.typeFlags & D2RL::Units::MonsterUnique) != 0) {
					if (Cfg.uniqueMon) place(x, y, 13.4f + 3.9f * k, CellDotBig, Cfg.rgb[CUnique]);
				} else if ((m.typeFlags & D2RL::Units::MonsterMinion) != 0) {
					if (Cfg.minion) place(x, y, 6.2f + 2.8f * k, CellDotSmall, Cfg.rgb[CMinion]);
				} else if (Cfg.normal) place(x, y, 4.8f + 2.5f * k, CellDotSmall, Cfg.rgb[CNormal]);
				// bosses over uniques over the small ones
				if (p.marks.size() > before && p.marks.back().cell != CellDotSmall) { top.push_back(std::move(p.marks.back())); p.marks.pop_back(); }
			}
			std::stable_sort(top.begin(), top.end(), [](const Mark& a, const Mark& b) { return a.size < b.size; });
			for (auto& t : top) p.marks.push_back(std::move(t));
		}
		if (drops)
			for (const auto& [id, d] : Drops) {
				if (d.level != me.levelId) continue;
				const SignMark    mark   = MarkOf(d);
				const std::size_t before = p.marks.size();
				place(d.x, d.y, 42 * Cfg.size, CellFor(d, mark), 0xFFFFFF);
				if (p.marks.size() > before) p.marks.back().mark = mark;
			}
	}
	// as strong as the map itself (the game's option Automap Opacity); with "both" the same marks stand on the big map too
	const float midX = (p.clip.left + p.clip.right) / 2, midY = (p.clip.top + p.clip.bottom) / 2;
	const auto away = [](const Mark& m, float x, float y) { return std::hypot(m.x - x, m.y - y); };
	std::vector<Mark> second;
	float bigX = 0, bigY = 0, ratio = 1;
	if (!p.marks.empty() && MapSecond(bigX, bigY, ratio)) {
		second = p.marks;
		for (auto& m : second) {
			m.x = bigX + (m.x - midX) * ratio;
			m.y = bigY + (m.y - midY) * ratio;
			m.size *= MapBigScale();   // like the game's own marks
			m.alpha = MapOpacity(me.act, true, away(m, bigX, bigY), true);
		}
	}
	std::erase_if(p.marks, [](const Mark& m) { return !m.inside; });
	const bool big = MapIsBig();
	for (auto& m : p.marks) {
		if (big) m.size *= MapBigScale();
		m.alpha = MapOpacity(me.act, big, away(m, midX, midY));
	}
	p.marks.insert(p.marks.begin(), std::make_move_iterator(second.begin()), std::make_move_iterator(second.end()));
	if (!p.marks.empty()) {
		const auto from = std::chrono::steady_clock::now();
		LookAtScreen(c);
		const float us = std::chrono::duration<float, std::micro>(std::chrono::steady_clock::now() - from).count();
		LookUs = LookUs * 0.95f + 0.05f * us;
		if (!Cover.all) { LookFreeUs = LookFreeUs * 0.95f + 0.05f * us; LookMaxUs = std::max(LookMaxUs, us); }
		if (!Cover.all) {
			GroundLabel labels[64];
			const int count = LabelsShown() ? GroundLabels(labels, 64) : 0;
			for (auto& m : p.marks) m.above = FreeAt(m, p.px, labels, count);
		}
	}
	const std::lock_guard<std::mutex> hold(Lock);
	Shown = std::move(p);
}

std::atomic_bool Queued {false};
void __cdecl Poll(const D2RL::PluginContext* context, void*) noexcept {
	Queued.store(false);
	Collect(context);
}

// ---- the game's own marks -------------------------------------------------------------------------------------------------------------------
// The map draws one gold mark for shrines and for health and mana wells and a blue one for water wells, over our icons. While the tables load
// we take those marks out (column AutoMap) when our icons are chosen. Read at game start: a change needs a restart. Our icons are the
// default; a changed table counts when players of a multiplayer game are compared, so every PC needs the same choice.
D2RL::DataTables::TableEditListenerHandle TableCb = 0;
std::uint32_t MarksOff = 0, MarksFailed = 0;
void __cdecl OnTables(const D2RL::PluginContext* context, const D2RL::DataTables::TableEditEvent*, void*) noexcept {
	MarksOff = MarksFailed = 0;
	if (!MarksOn() || !CfgBool(Sect, "enabled", true) || CfgText(Sect, "shrines_wells", "icons") == "game") return;
	D2RL::DataTables::ColumnInfo column {};
	column.structSize = D2RL::DataTables::ColumnInfoSize;
	if (Tables->getColumnInfo(context, D2RL::DataTables::TableId::Objects, "AutoMap", &column) != D2RL::DataTables::Result::Success) { ++MarksFailed; return; }
	for (const auto bank : {D2RL::DataTables::Bank::Classic, D2RL::DataTables::Bank::Lod, D2RL::DataTables::Bank::Rotw})
		for (std::uint32_t id = 0; id < 4096; ++id) {
			D2RL::DataTables::RowView row {};
			row.structSize = D2RL::DataTables::RowViewSize;
			if (Tables->findRowById(context, bank, D2RL::DataTables::TableId::Objects, id, &row) != D2RL::DataTables::Result::Success) break;
			std::int64_t fn = 0, mark = 0;
			if (!Column(bank, D2RL::DataTables::TableId::Objects, id, "OperateFn", fn) || (fn != 2 && fn != 22)
				|| !Column(bank, D2RL::DataTables::TableId::Objects, id, "AutoMap", mark) || mark == 0) continue;
			D2RL::DataTables::ColumnValue value {};
			value.structSize = D2RL::DataTables::ColumnValueSize;
			value.type = column.type;
			++(Tables->writeColumn(context, &row, &column, &value) == D2RL::DataTables::Result::Success ? MarksOff : MarksFailed);
		}
}

// ---- drawing (render thread) ------------------------------------------------------------------------------------------------------------
D2RL::Overlay::ImageHandle Image = D2RL::Overlay::InvalidImageHandle;
D2RL::Overlay::FontHandle  Font  = D2RL::Overlay::InvalidFontHandle;
std::uint64_t ImageTry = 0;
std::uint32_t ImageResult = 0, FontResult = 0, Drawn = 0, DrawnTop = 0;

// called twice a frame: first below the game's UI, then (top) above it
auto Draw(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, bool top) noexcept -> D2RL::Overlay::FrameResult {
	ScreenW.store(frame->screenWidth);
	ScreenH.store(frame->screenHeight);
	std::uint32_t& drawn = top ? DrawnTop : Drawn;
	if (!top && !Queued.exchange(true) && Threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
	Picture p;
	{
		const std::lock_guard<std::mutex> hold(Lock);
		p = Shown;
	}
	drawn = 0;
	std::erase_if(p.marks, [&](const Mark& m) { return m.above != top; });
	const std::uint64_t now = NowMs();
	if (p.at == 0 || now - p.at > 200 || p.marks.empty()) return D2RL::Overlay::FrameResult::Nothing;
	if (Image == D2RL::Overlay::InvalidImageHandle) {
		if (ImageTry != 0 && now - ImageTry < 5000) return D2RL::Overlay::FrameResult::Nothing;
		ImageTry = now;
		ImageResult = static_cast<std::uint32_t>(Overlay->loadImage(context, Atlas, 0, &Image, nullptr));
		if (Image == D2RL::Overlay::InvalidImageHandle) return D2RL::Overlay::FrameResult::Nothing;
		const D2RL::Overlay::FontDescription f {D2RL::Overlay::FontDescriptionSize, D2RL::Overlay::FontFlags::None, D2RL::Overlay::FontSource::ResourceFile, 0,
			"data/hd/ui/fonts/exocetblizzardot-medium.otf"};
		FontResult = static_cast<std::uint32_t>(Overlay->createFont(context, &f, &Font));
	}
	for (const auto& m : p.marks) {
		const float half = m.size * p.px / 2;
		if (SignMarked(context, Overlay, frame->canvas, Image, m.cell, m.mark, p.perfect, p.rule, m.x, m.y, 2 * half, m.alpha)) { ++drawn; continue; }
		if (SignFull(context, Overlay, frame->canvas, Image, m.cell, Cfg.full, Cfg.stones, m.x, m.y, 2 * half, m.alpha)) { ++drawn; continue; }
		const D2RL::Overlay::Rect to {m.x - half, m.y - half, m.x + half, m.y + half};
		const D2RL::Overlay::ImageRect from {static_cast<std::uint32_t>(m.cell % CellsARow * CellSize), static_cast<std::uint32_t>(m.cell / CellsARow * CellSize), CellSize, CellSize};
		D2RL::Overlay::Color tint = SkDraw::Rgb(m.tint);
		tint.alpha = m.alpha;
		if (Overlay->drawImage(context, frame->canvas, Image, &to, &from, &tint) == D2RL::Overlay::Result::Success) ++drawn;
	}
	if (Font != D2RL::Overlay::InvalidFontHandle)
		for (const auto& m : p.marks) {
			if (m.name.empty()) continue;
			D2RL::Overlay::TextStyle s {};
			s.structSize = D2RL::Overlay::TextStyleSize;
			s.size = 17 * p.px;
			s.alignment = D2RL::Overlay::TextAlignment::Center;
			s.color = SkDraw::Rgb(m.nameTint, m.alpha);
			s.outlineColor = SkDraw::Rgba(0, 0, 0, 0.9f * m.alpha);
			s.outlineWidth = std::max(1.0f, 1.6f * p.px);
			const D2RL::Overlay::Point at {m.x, m.y - (m.size * 0.36f + 19) * p.px};
			(void)Overlay->drawStyledText(context, frame->canvas, Font, m.name.c_str(), static_cast<std::uint32_t>(m.name.size()), &at, &s);
		}
	return D2RL::Overlay::FrameResult::Drawn;
}
auto __cdecl OnDraw(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept -> D2RL::Overlay::FrameResult { return Draw(context, frame, false); }
auto __cdecl OnDrawTop(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept -> D2RL::Overlay::FrameResult { return Draw(context, frame, true); }

// ---- console, Options > Extensions ---------------------------------------------------------------------------------------------------------
void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	char line[420];
	std::size_t marks = 0;
	{
		const std::lock_guard<std::mutex> hold(Lock);
		marks = Shown.marks.size();
	}
	std::snprintf(line, sizeof(line), "sksign: %s; signs %s, dots %s; %u ground items near (result %u), %zu remembered, %u monsters (result %u), %u objects; %zu marks, %u drawn; picture %s (result %u), font %s (result %u)",
		Status.c_str(), Cfg.drops ? "on" : "off", Cfg.dots ? "on" : "off", LastItems, ItemResult, Drops.size(), LastUnits, UnitResult, LastObjects, marks, Drawn,
		Image != D2RL::Overlay::InvalidImageHandle ? "loaded" : "NOT loaded", ImageResult, Font != D2RL::Overlay::InvalidFontHandle ? "loaded" : "NOT loaded", FontResult);
	context->LogInfo(line);
	context->WriteConsoleMessage(line);
	std::snprintf(line, sizeof(line), "sksign: %zu things to use remembered, game marks taken out %u, failed %u", Objects.size(), MarksOff, MarksFailed);
	context->LogInfo(line);
	context->WriteConsoleMessage(line);
	std::snprintf(line, sizeof(line), "sksign: %u above the map, %u below; %s%s; %zu HUD parts, look %.0f us (free screen %.0f, worst %.0f)", DrawnTop, Drawn, Cover.all ? "all below: " : "screen free", Cover.why.c_str(), Cover.hud.size(), LookUs, LookFreeUs, LookMaxUs);
	context->LogInfo(line);
	context->WriteConsoleMessage(line);
	for (const auto& w : ShownChildren(context, W::InvalidHandle)) {
		Box b {};
		(void)BoxOf(context, w.h, b);
		context->LogInfo(("sksign: panel \"" + w.name + "\" (" + w.type + ") " + std::to_string(static_cast<int>(b.l)) + "," + std::to_string(static_cast<int>(b.t)) + " - "
			+ std::to_string(static_cast<int>(b.r)) + "," + std::to_string(static_cast<int>(b.b)) + (IsHud(w.name) ? ", HUD" : "")).c_str());
	}
	for (const auto& b : Cover.hud) {
		std::snprintf(line, sizeof(line), "sksign: HUD part %.0f,%.0f - %.0f,%.0f", b.l, b.t, b.r, b.b);
		context->LogInfo(line);
	}
	for (const auto& [id, d] : Drops) {
		const char code[5] {static_cast<char>(d.code), static_cast<char>(d.code >> 8), static_cast<char>(d.code >> 16), 0, 0};
		static const char* const MarkNames[] = {"", ", perfect", ", rule of the Loot Filter", ", perfect + rule of the Loot Filter"};
		const SignMark mark = MarkOf(d);
		const int      cell = CellFor(d, mark);
		std::snprintf(line, sizeof(line), "sksign: item %u %s quality %u level %u at %.0f,%.0f, sign %s%s%s%s", id, code, static_cast<unsigned>(d.info.quality), d.level, d.x, d.y,
			cell < 0 ? "none" : Cells[cell], MarkNames[static_cast<int>(mark)], d.perfect < 0 ? ", perfect: not known yet" : "", d.seen == Scan ? "" : " (remembered)");
		context->LogInfo(line);
	}
	for (const auto& [where, o] : Objects) {
		if (ThingOf(o.unit.bank, o.unit.identity.classId) != Thing::Chest) continue;
		std::snprintf(line, sizeof(line), "sksign: chest %u class %u level %u at %u,%u: %s", o.unit.identity.id, o.unit.identity.classId, o.unit.levelId, static_cast<unsigned>(o.unit.x), static_cast<unsigned>(o.unit.y),
			o.super > 0 ? "SUPER" : o.super == 0 ? "normal" : "not known");
		context->LogInfo(line);
	}
	for (const auto& [row, name] : SuperNames) context->LogInfo(("sksign: super unique " + std::to_string(row) + " \"" + name + "\"").c_str());
	for (const auto& [row, name] : ShrineNames) context->LogInfo(("sksign: shrine " + std::to_string(row) + " \"" + name + "\"").c_str());
	for (const auto& [cls, k] : Kinds) {
		std::snprintf(line, sizeof(line), "sksign: monster class %u \"%s\"%s%s%s", cls, k.name.c_str(), k.boss ? " boss" : "", k.npc ? " npc" : "", k.friendly ? " friendly" : "");
		context->LogInfo(line);
	}
}
auto SksignCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return Threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto ColourItem(const char* label, Col c) -> SkModel::Item { return SkModel::C(label, Cols[c].sect, Cols[c].key, Cols[c].def); }
auto SignItems() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Opt> runes;
	for (const char* n : RuneNames) runes.push_back({n, n});
	return {
		E("Signs", Sect, "signs", "general", {{"general", "One sign per kind"}, {"exact", "The exact sign"}}),
		N("Size", Sect, "size_percent", "100", 50, 200, 10, U::Pct100),
		H("Show"),
		B("Uniques", Sect, "uniques", "true"),
		B("Sets", Sect, "sets", "true"),
		B("Own circle for perfect items", Sect, "perfect", "true"),
		B("Runes", Sect, "runes", "true"),
		E("Runes from", Sect, "runes_from", "Ist", runes),
		B("Worldstone Shards", Sect, "shards", "true"),
		B("Keys, organs, essences, statues", Sect, "materials", "true"),
		H("Things to use"),
		B("Chests", Sect, "chests", "true"),
		B("Super chests", Sect, "super_chests", "true"),
		B("Other things (circle)", Sect, "clickables", "true"),
		R(E("Shrines and wells", Sect, "shrines_wells", "icons", {{"game", "Retail"}, {"icons", "Icons"}, {"names", "Icons + names"}})),
		H("How far"),
		E("Chests and other things", Sect, "distance", "all", FarOptions()),
		E("Shrines and wells", Sect, "distance_shrines", "all", FarOptions()),
		X("They come on the map when you are this near, then they stay."),
		X("Monsters: on the page Monster Dots."),
		H("Colours"),
		ColourItem("Circle of perfect items", CPerfect),
		ColourItem("Circle of other things", CCircle),
		ColourItem("Names of shrines", CShrineName),
		H("Icons"),
		E("Icon look", Sect, "icon_look", "painted", {{"painted", "Painted"}, {"stone", "Painted, stone wells"}, {"round", "Round signs"}, {"plain", "Plain shapes"}, {"drawn", "First drawings"}}),
		E("Chests (Painted)", Sect, "chest_shape", "straight", {{"straight", "Straight"}, {"round", "Round lid"}}),
		X("Retail or icons: in multiplayer the same choice on every PC."),
		X("Drops stay on the map until they are picked up."),
		X("Perfect: every roll of a unique or set item is at its best,"), X("its defense too when that can roll. Also before you identify it"), X("(in a game of somebody else only after that)."),
		X("A thing you drop yourself gets no sign."),
	};
}
auto DotItems() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		E("Size", MSect, "size", "big", {{"big", "Big"}, {"small", "Small"}}),
		E("How far", MSect, "distance", "all", FarOptions()),
		H("Show"),
		B("Normal monsters", MSect, "normal", "true"),
		B("Minions", MSect, "minion", "true"),
		B("Champions", MSect, "champion", "true"),
		B("Uniques", MSect, "unique", "true"),
		B("Super uniques", MSect, "super_unique", "true"),
		B("With the name", MSect, "super_unique_name", "true", true),
		B("Bosses", MSect, "boss", "true"),
		B("With the name", MSect, "boss_name", "true", true),
		H("Colours"),
		ColourItem("Normal monsters", CNormal), ColourItem("Minions", CMinion), ColourItem("Champions", CChampion),
		ColourItem("Uniques", CUnique), ColourItem("Super uniques", CSuper), ColourItem("Names", CMonsterName),
		X("The skull of a boss is a picture and keeps its colours."),
		X("Only monsters near you: the game knows no others."),
	};
}

}  // namespace

void MapSignsSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Map Signs",
		.desc = "Signs on the map for good drops",
		.enSection = Sect,
		.enKey = "enabled",
		.items = SignItems,
		.note = MarksNote,
	});
	SkModel::RegisterSection({
		.name = "Monster Dots",
		.desc = "Dots and skulls on the map for monsters",
		.enSection = MSect,
		.enKey = "enabled",
		.items = DotItems,
		.note = MarksNote,
	});
}

auto MapSignsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	ReadSettings();
	CellRune = CellOf("any_rune"); CellShard = CellOf("any_shard"); CellMaterial = CellOf("any_material"); CellUnique = CellOf("unique"); CellSet = CellOf("set");
	CellDotSmall = CellOf("dot_small"); CellDotBig = CellOf("dot_big"); CellBoss = CellOf("boss"); CellRing = CellOf("ring");
	if (!context->RegisterConsoleCommand("sksign", SksignCommand, "Skorbis: Map Signs and Monster Dots state (drops, monsters, pictures)."))
		context->LogInfo("Map Signs: console command sksign could not be registered.");
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceWorldToAutomapFieldEnd)
		|| context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceForEachUnitFieldEnd)
		|| context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
		|| context->QueryService(&Inv) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(Inv, D2RL::InventoryServiceGroundItemsFieldEnd)) {
		Status = "off: needs D2RLoader 1.4.2 or newer";
		context->LogInfo(("Map Signs: " + Status).c_str());
		return false;
	}
	if (context->QueryService(&Loc) != D2RL::ServiceQueryResult::Success || !D2RL::HasLocalizationServiceField(Loc, D2RL::LocalizationServiceRequiredSize)) Loc = nullptr;
	if (context->QueryService(&StatSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasStatServiceField(StatSvc, D2RL::StatServiceReadStatFieldEnd)) StatSvc = nullptr;
	if (context->QueryService(&World) != D2RL::ServiceQueryResult::Success || !D2RL::HasWorldServiceField(World, D2RL::WorldServiceGetObjectInfoFieldEnd)) World = nullptr;
	const D2RL::Overlay::FrameListenerRegistration draw {.structSize = D2RL::Overlay::FrameListenerRegistrationSize, .flags = 0, .priority = -1, .reserved = 0,
		.phase = D2RL::Overlay::Phase::BeforeGameUi, .minIntervalMs = 0, .callback = OnDraw, .userData = nullptr};
	if (Overlay->registerFrameListener(context, &draw, &DrawCb) != D2RL::Overlay::Result::Success) {
		Status = "off: overlay callback refused";
		context->LogInfo(("Map Signs: " + Status).c_str());
		return false;
	}
	// above the map's lines: only when we can see what else is on the screen; high priority = our other drawings go over the marks
	if (context->QueryService(&UiPanels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(UiPanels, D2RL::PanelServiceGetUiStateFieldEnd)
		|| !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceUiToOverlayPointFieldEnd)) UiPanels = nullptr;
	const D2RL::SharedEvents::HoverDisplayListener hover {D2RL::SharedEvents::HoverDisplayListenerSize, 0, 0, 0, OnHover, nullptr};
	if (context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceHoverDisplayFieldEnd)
		|| Events->registerHoverDisplayListener(context, &hover, &HoverCb) != D2RL::SharedEvents::Result::Success) UiPanels = nullptr;
	auto top = draw;
	top.phase = D2RL::Overlay::Phase::AfterGameUi;
	top.priority = 100;
	top.callback = OnDrawTop;
	if (UiPanels != nullptr && Overlay->registerFrameListener(context, &top, &TopCb) != D2RL::Overlay::Result::Success) UiPanels = nullptr;
	if (UiPanels == nullptr) context->LogInfo("Map Signs: the marks stay below the map's lines.");
	if (D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceWriteColumnFieldEnd)) {
		const D2RL::DataTables::TableEditListener edit {D2RL::DataTables::TableEditListenerSize, 0, 0, 0, OnTables, nullptr};
		if (Tables->registerTableEditListener(context, &edit, &TableCb) != D2RL::DataTables::Result::Success) context->LogInfo("Map Signs: the game's own marks stay (no table edit).");
	}
	Ready = true;
	Status = "ready";
	context->LogInfo("Map Signs and Monster Dots ready (console sksign).");
	return true;
}

void MapSignsUnload() noexcept {
	if (Overlay == nullptr || Ctx == nullptr) return;
	if (DrawCb != D2RL::Overlay::InvalidListenerHandle) (void)Overlay->unregisterListener(Ctx, DrawCb);
	if (TopCb != D2RL::Overlay::InvalidListenerHandle) (void)Overlay->unregisterListener(Ctx, TopCb);
	if (HoverCb != D2RL::SharedEvents::InvalidHandle) (void)Events->unregisterHoverDisplayListener(Ctx, HoverCb);
	TopCb = D2RL::Overlay::InvalidListenerHandle;
	HoverCb = D2RL::SharedEvents::InvalidHandle;
	if (TableCb != 0) (void)Tables->unregisterTableEditListener(Ctx, TableCb);
	TableCb = 0;
	SignFullUnload(Ctx, Overlay);
	if (Image != D2RL::Overlay::InvalidImageHandle) (void)Overlay->releaseImage(Ctx, Image);
	if (Font != D2RL::Overlay::InvalidFontHandle) (void)Overlay->releaseFont(Ctx, Font);
	DrawCb = D2RL::Overlay::InvalidListenerHandle;
	Image  = D2RL::Overlay::InvalidImageHandle;
	Font   = D2RL::Overlay::InvalidFontHandle;
}
