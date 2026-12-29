// Skorbis QoL Bundle - Summons Stay ([summons_stay], on at first): your summons are there again in the next game.
//
// Once a second, and when the character leaves (right before the save), we write down which summons live beside him and how much life they have. That
// list is his own block in the character's data file, so it always belongs to the save it lies beside. One second after he stands in the next game
// they come back one by one, at the level the skill has NOW, items included. Skill gone = nothing.
// They come back by the loader's castSkill: the skill's own code runs, so it is the summon you get by casting. summonPet of the loader is not used: it
// makes the unit and gives it the passive effects, but not its level, defence, attack rating and gear, nor its place on the game's list of units that a
// cast summon is put on. Its own description sends you to castSkill for the full skill.
//   - castSkill refuses a skill whose column ItemEffect in skills.txt is empty. While the tables load we set it to 1 for our skills that have it empty.
//     The column is only asked when an item casts a skill, never for a cast by hand. Fixed when the tables load: switching on needs a restart.
//   - A skeleton is made out of a corpse. We put one beside him (a Fallen, no experience, no drop) and the skill takes it away at once.
//     There is never a second one: if a cast should fail, the same corpse serves the next try.
// The place: free ground around him, from near to far. A big army fills it, so without a free place we look again every second (summons walk on) for a
// minute, and then in the next area.
// The game's own limits count: nothing comes back beyond the most he may have, and nothing takes the place of a living one (the Iron Golem, a new cast).
// A bound demon and the summoned ones share one limit (pettype.txt, pool), and the game would send the bound one away for ours: so it counts too, and as long as
// we can not tell whether there is one, no demon is summoned. A skill he has only from charges brings nothing: that would be a summon without a charge.
// Never twice: summons do not outlive a game, and the list is used once in a game. What did not come back yet stays on the list. Leaving within a second
// or a crash changes nothing: the next game begins with the list that lies beside the save it loads.
// Left out: traps, Hydras, Decoy, mercenaries; the Iron Golem and the bound demon (the game saves both itself); revived monsters: summonPet refuses Revive, and
// a revival made anew would have its full time again in every game, because no service of the loader can read or set the time a revived monster has left.
// The elements of the Skeletal Mages are rolled by the game each time.
// Multiplayer: only the character of the PC that hosts. A guest's summons do not come back. The loader compares changed tables: every PC needs the same switch.
// Console sksummons. No hook, no address.
#include "qol.h"
#include "settings_model.h"
#include "timed_states.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/encounters.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/plugin_data.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/world.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

namespace {

namespace Data  = D2RL::PluginData;
namespace Enc   = D2RL::Encounters;
namespace Fight = D2RL::Combat;
namespace Life  = D2RL::Lifecycle;
namespace Sta   = D2RL::Stats;
namespace Tab   = D2RL::DataTables;
namespace Unt   = D2RL::Units;
namespace Wor   = D2RL::World;

constexpr const char*   Sect       = "summons_stay";
constexpr const char*   Key        = "summons";     // our block in the character's data
constexpr std::uint32_t Magic      = 0x4D534B53;    // "SKSM"
constexpr std::uint32_t EveryFrame = 2;             // one summon each time, the game runs 25 frames a second
constexpr std::uint32_t LookEvery  = 25;
constexpr std::uint32_t FirstWait  = 25;            // he has stood in the game for this long
constexpr std::uint32_t LongEnough = 1500;          // a minute without success in one area: next try in another one
constexpr int           Rounds     = 3;             // in so many areas, then we give up
constexpr int           Farthest   = 16;            // subtiles from him, about 11 yards
constexpr std::size_t   Most       = 200;
constexpr int           Full       = 1000;          // life in thousandths
constexpr std::uint32_t LifeStat   = 6;
constexpr std::uint32_t IronGolem  = 291, GolemType = 3;   // monstats.txt, pettype.txt
constexpr std::uint32_t DemonType = 20, BoundType = 21;    // pettype.txt: summoned demons, the bound demon
constexpr std::uint32_t BoundStates[] = {227, 207};        // states.txt: bind_demon_underling, bind_demon
constexpr std::uint32_t ChargedSkill = 204;                // itemstatcost.txt: charges of an item, the layer is skill * 64 + level
constexpr std::uint32_t WaitFrames = 25;                   // the loader is busy or something can not be read: again after this long
constexpr int           MostUnread = 20;                   // so often in one game, then the kind stays on the list for the next game
constexpr std::uint32_t CorpseOf   = 19;            // monstats.txt: Fallen

struct Kind { std::uint32_t skill, monster, type; bool corpse; const char* name; };   // rows of skills.txt, monstats.txt, pettype.txt (monster is read from skills.txt; another type there = another skill, not ours)
constexpr Kind Kinds[] = {
	{32, 357, 2, false, "Valkyrie"},
	{70, 363, 4, true, "Skeleton Warrior"}, {80, 364, 5, true, "Skeletal Mage"}, {75, 289, 3, false, "Clay Golem"}, {85, 290, 3, false, "Blood Golem"}, {94, 292, 3, false, "Fire Golem"},
	{221, 420, 10, false, "Raven"}, {222, 426, 14, false, "Poison Creeper"}, {226, 425, 13, false, "Oak Sage"}, {227, 421, 11, false, "Spirit Wolf"}, {231, 427, 14, false, "Carrion Vine"},
	{236, 424, 13, false, "Heart of Wolverine"}, {237, 422, 12, false, "Dire Wolf"}, {241, 428, 14, false, "Solar Creeper"}, {246, 423, 13, false, "Spirit of Barbs"}, {247, 429, 15, false, "Grizzly"},
	{268, 418, 16, false, "Shadow Warrior"}, {279, 419, 16, false, "Shadow Master"},
	{373, 743, 20, false, "Goatman"}, {376, 744, 20, false, "Tainted"}, {377, 745, 20, false, "Defiler"},
};
constexpr std::size_t KindCount = std::size(Kinds);

const D2RL::PluginContext*     Ctx    = nullptr;
const D2RL::DataTableService*  Tables = nullptr;
const D2RL::SkillService*      Skills = nullptr;
const D2RL::PluginDataService* Store  = nullptr;
const D2RL::EncounterService*  Meet   = nullptr;
const D2RL::WorldService*      World  = nullptr;
const D2RL::LifecycleService*  Cycle  = nullptr;

Tab::TableEditListenerHandle  TableCb  = 0;
Life::ListenerHandle          PlayerCb = 0;
Enc::ListenerHandle           SpawnCb  = Enc::InvalidListenerHandle;
D2RL::Threads::CallbackHandle FrameCb  = D2RL::Threads::InvalidCallbackHandle;
bool                          Ready = false;
const char*                   Why   = "off: needs D2RLoader 1.4.2 or newer";

std::atomic_bool Enabled {false};   // the switch, read when the settings change
std::atomic_int  Loads {0}, Opened {0}, Failed {0}, KeptNow {0}, WaitingNow {0}, BackNow {0};

void Log(const std::string& text) { Ctx->LogInfo(("Summons Stay: " + text).c_str()); }

// ---- the tables ---------------------------------------------------------------------------------------------------------------------------------------

auto Column(Tab::TableId table, const char* name, Tab::ColumnInfo& column) -> bool {
	column            = {};
	column.structSize = Tab::ColumnInfoSize;
	return Tables->getColumnInfo(Ctx, table, name, &column) == Tab::Result::Success;
}
auto Read(const Tab::RowView& row, const Tab::ColumnInfo& column) -> std::int64_t {   // -1 = can not be read
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	return Tables->readColumn(Ctx, &row, &column, &value) == Tab::Result::Success ? value.integer : -1;
}
auto Cell(Tab::Bank bank, Tab::TableId table, std::uint32_t index, const char* name) -> std::int64_t {
	Tab::ColumnInfo column {};
	Tab::RowView    row {};
	row.structSize = Tab::RowViewSize;
	return Column(table, name, column) && Tables->getRow(Ctx, bank, table, index, &row) == Tab::Result::Success ? Read(row, column) : -1;
}

auto SameType(std::int64_t type, const Kind& kind) noexcept -> bool { return type < 0 || type == kind.type; }   // -1 = can not be read

void __cdecl OnTables(const D2RL::PluginContext*, const Tab::TableEditEvent*, void*) noexcept {   // the thread that loads the tables
	++Loads;
	Opened.store(0);
	Failed.store(0);
	try {
		if (!CfgBool("bundle", "enabled", true) || !CfgBool(Sect, "enabled", true)) return;
		Tab::ColumnInfo effect {};
		if (!Column(Tab::TableId::Skills, "ItemEffect", effect)) {
			++Failed;
			Log("the column ItemEffect of skills.txt was not found, only a few summons can come back.");
			return;
		}
		Tab::ColumnInfo type {};
		const bool knows = Column(Tab::TableId::Skills, "pettype", type);
		for (const auto bank : {Tab::Bank::Classic, Tab::Bank::Lod, Tab::Bank::Rotw}) {
			for (const auto& kind : Kinds) {
				Tab::RowView row {};
				row.structSize = Tab::RowViewSize;
				if (Tables->findRowById(Ctx, bank, Tab::TableId::Skills, kind.skill, &row) != Tab::Result::Success || (knows && !SameType(Read(row, type), kind))) continue;   // this game version has another skill there or none
				const auto now = Read(row, effect);
				if (now > 0) continue;
				Tab::ColumnValue one {};
				one.structSize = Tab::ColumnValueSize;
				one.type       = effect.type;
				one.integer    = 1;
				if (now == 0 && Tables->writeColumn(Ctx, &row, &effect, &one) == Tab::Result::Success) ++Opened;
				else ++Failed;
			}
		}
		Log(std::to_string(Opened.load()) + " rows of skills.txt changed (all game versions together), " + std::to_string(Failed.load()) + " failed.");
	} catch (...) {
		++Failed;
	}
}

// ---- this game, host's game thread ----------------------------------------------------------------------------------------------------------------------

struct Summon { std::uint32_t kind = 0; int life = Full; };   // kind = index into Kinds
struct Living { D2RL::UnitHandle unit = D2RL::InvalidUnitHandle; std::uint32_t kind = KindCount, type = 0; int life = Full; };   // KindCount = none of ours: the Iron Golem or a bound demon
struct Trouble {
	int           rounds = 0, unread = 0;
	std::uint32_t since = 0;       // the first failed try on this level, 0 = none
	std::uint32_t area  = 0;       // where we tried last
	std::uint32_t level = 0;       // not again on this level, 0 = none
	std::uint32_t next  = 0;       // not before this frame
	bool          told  = false;
};

struct ThisGame {
	bool                on = false;        // his character is in a game that runs on this PC
	std::uint64_t       generation = 0;
	D2RL::PlayerHandle  player = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle    unit   = D2RL::InvalidUnitHandle;
	Tab::Bank           bank   = Tab::Bank::Rotw;
	std::uint32_t       start = 0, look = 0;   // frames; start 0 = no frame yet
	std::uint32_t       place = 0;             // counts the places we tried
	std::vector<Summon> pending;
	std::array<Trouble, KindCount>       trouble {};
	std::array<std::uint32_t, KindCount> monster {};   // 0 = this game version does not have the skill
	std::array<int, KindCount>           back {};
	std::map<D2RL::UnitHandle, D2RL::UnitHandle> owners;   // summon -> who made it, told by the game when it appears
	D2RL::UnitHandle    corpse = D2RL::InvalidUnitHandle;  // ours, not used yet
	std::vector<std::uint8_t> written;
	std::string         last;                  // what went wrong last, for sksummons
} Now;

auto __cdecl CountPlayer(const D2RL::PluginContext*, const Unt::PlayerInfo*, void*) noexcept -> Unt::Visit { return Unt::Visit::Continue; }
auto Players() -> std::uint32_t {   // 0 = can not be read
	std::uint32_t count = 0;
	return SkStates::Units->forEachPlayer(Ctx, CountPlayer, nullptr, &count) == Unt::Result::Success ? count : 0;
}

auto __cdecl OnUnit(const D2RL::PluginContext*, const Unt::UnitInfo* info, void* user) noexcept -> Unt::Visit {
	try {
		const auto monster = info->identity.classId;
		if ((info->flags & Unt::UnitDeadOrDying) == 0 && monster != 0 && (monster == IronGolem || std::find(Now.monster.begin(), Now.monster.end(), monster) != Now.monster.end()))
			static_cast<std::vector<Unt::UnitInfo>*>(user)->push_back(*info);
	} catch (...) {
		return Unt::Visit::Stop;
	}
	return Unt::Visit::Continue;
}
// His summons of our kinds and his Iron Golem; everybody = those of all players. The loader names no owner for many summons: then the one who made it counts, and with one player in the game they are all his.
auto Standing(std::vector<Living>& list, bool everybody = false) -> bool {
	list.clear();
	Unt::UnitQuery query {};
	query.structSize = Unt::UnitQuerySize;
	query.kindMask   = Unt::KindMonster;
	query.classId    = Unt::InvalidUnitId;
	query.owner      = D2RL::InvalidUnitHandle;
	query.center     = D2RL::InvalidUnitHandle;
	std::vector<Unt::UnitInfo> found;
	if (SkStates::Units->forEachUnit(Ctx, &query, OnUnit, &found, nullptr) != Unt::Result::Success) return false;
	const auto players = Players();
	if (players == 0) return false;
	const bool all = everybody || players == 1;
	for (const auto& info : found) {
		Living one;
		one.unit = SkStates::HandleOf(info.identity);
		if (one.unit == D2RL::InvalidUnitHandle) continue;
		const auto made = Now.owners.find(one.unit);
		const auto owner = made != Now.owners.end() ? made->second : info.owner;
		const bool open  = owner == D2RL::InvalidUnitHandle && info.identity.classId == IronGolem;   // nobody known: it may be his, and a golem of ours would end it
		if (!all && owner != Now.unit && !open) continue;
		const auto at = std::find(Now.monster.begin(), Now.monster.end(), info.identity.classId);
		one.kind = static_cast<std::uint32_t>(at - Now.monster.begin());
		one.type = at != Now.monster.end() ? Kinds[one.kind].type : GolemType;
		Sta::StatVitals vitals {};
		vitals.structSize = Sta::StatVitalsSize;
		if (SkStates::Stats->readVitals(Ctx, one.unit, &vitals) == Sta::Result::Success && vitals.maxLife > 0)
			one.life = std::clamp(static_cast<int>(static_cast<std::int64_t>(vitals.life) * Full / vitals.maxLife), 1, Full);
		list.push_back(one);
	}
	return true;
}

auto __cdecl OnAnyUnit(const D2RL::PluginContext*, const Unt::UnitInfo* info, void* user) noexcept -> Unt::Visit {
	try {
		if ((info->flags & Unt::UnitDeadOrDying) == 0) static_cast<std::vector<Unt::UnitInfo>*>(user)->push_back(*info);
	} catch (...) {
		return Unt::Visit::Stop;
	}
	return Unt::Visit::Continue;
}
// Living bound demons that are his or may be his, -1 = can not tell
auto Bound() -> int {
	Unt::UnitQuery query {};
	query.structSize = Unt::UnitQuerySize;
	query.kindMask   = Unt::KindMonster;
	query.classId    = Unt::InvalidUnitId;
	query.owner      = D2RL::InvalidUnitHandle;
	query.center     = D2RL::InvalidUnitHandle;
	std::vector<Unt::UnitInfo> found;
	std::uint32_t              seen = 0;
	if (SkStates::Units->forEachUnit(Ctx, &query, OnAnyUnit, &found, &seen) != Unt::Result::Success) return -1;
	int count = 0;
	for (const auto& info : found) {
		const auto unit = SkStates::HandleOf(info.identity);
		if (unit == D2RL::InvalidUnitHandle) return -1;
		bool bound = false;
		for (const auto state : BoundStates) {
			bool active = false;
			if (SkStates::Stats->hasState(Ctx, unit, state, &active) != Sta::Result::Success) return -1;
			bound = bound || active;
		}
		if (bound && (info.owner == D2RL::InvalidUnitHandle || info.owner == Now.unit)) ++count;
	}
	return count;
}

// ---- the list in the character's data ------------------------------------------------------------------------------------------------------------------------

struct Head { std::uint32_t magic, count; };
struct Entry { std::uint16_t skill, life; };
static_assert(sizeof(Head) == 8 && sizeof(Entry) == 4);

auto Target() -> Data::Target { return {Data::TargetSize, Data::Scope::Character, 0, 0, Now.player}; }
auto KindOf(std::uint32_t skill) -> std::uint32_t {
	return static_cast<std::uint32_t>(std::find_if(std::begin(Kinds), std::end(Kinds), [&](const Kind& one) { return one.skill == skill; }) - std::begin(Kinds));
}
auto Load(std::vector<Summon>& list) -> bool {   // false = there is no list we can read
	list.clear();
	std::vector<std::uint8_t> bytes(sizeof(Head) + Most * sizeof(Entry));
	std::uint32_t             size = 0;
	const auto                who  = Target();
	Head                      head {};
	if (Store->getData(Ctx, &who, Key, bytes.data(), static_cast<std::uint32_t>(bytes.size()), &size) != Data::Result::Success || size < sizeof(Head)) return false;
	std::memcpy(&head, bytes.data(), sizeof(head));
	if (head.magic != Magic || head.count > Most || size != sizeof(Head) + head.count * sizeof(Entry)) return false;
	for (std::uint32_t i = 0; i < head.count; ++i) {
		Entry one {};
		std::memcpy(&one, bytes.data() + sizeof(Head) + i * sizeof(Entry), sizeof(one));
		if (const auto kind = KindOf(one.skill); kind < KindCount) list.push_back({kind, std::clamp<int>(one.life, 1, Full)});
	}
	return true;
}
// Those that live, then those that still have to come back
void Save(const std::vector<Living>& living) {
	std::vector<Entry> list;
	for (const auto& one : living)
		if (one.kind < KindCount && list.size() < Most) list.push_back({static_cast<std::uint16_t>(Kinds[one.kind].skill), static_cast<std::uint16_t>(one.life >= Full - 5 ? Full : std::max(one.life / 20 * 20, 1))});
	for (const auto& one : Now.pending)
		if (list.size() < Most) list.push_back({static_cast<std::uint16_t>(Kinds[one.kind].skill), static_cast<std::uint16_t>(one.life)});
	const Head                head {Magic, static_cast<std::uint32_t>(list.size())};
	std::vector<std::uint8_t> bytes(sizeof(Head) + list.size() * sizeof(Entry));
	std::memcpy(bytes.data(), &head, sizeof(head));
	if (!list.empty()) std::memcpy(bytes.data() + sizeof(Head), list.data(), list.size() * sizeof(Entry));
	KeptNow.store(static_cast<int>(list.size()));
	if (bytes == Now.written) return;
	const auto who = Target();
	const auto put = Store->setData(Ctx, &who, Key, bytes.data(), static_cast<std::uint32_t>(bytes.size()));
	if (put == Data::Result::Success) Now.written = std::move(bytes);
	else Now.last = "the list could not be written, result " + std::to_string(static_cast<std::uint32_t>(put));
}
auto Text(const std::vector<Summon>& list) -> std::string {
	std::string text;
	for (std::uint32_t kind = 0; kind < KindCount; ++kind) {
		const auto count = std::count_if(list.begin(), list.end(), [&](const Summon& one) { return one.kind == kind; });
		if (count > 0) text += (text.empty() ? "" : ", ") + std::to_string(count) + " x " + Kinds[kind].name;
	}
	return text.empty() ? "none" : text;
}

// ---- bringing them back ------------------------------------------------------------------------------------------------------------------------------------

struct Level { std::uint32_t skill = 0; int learned = 0, item = 0; };
struct Charges { std::uint32_t skill = 0; bool found = false; };
auto __cdecl OnItemStat(const D2RL::PluginContext*, const Sta::StatEntry* entry, void* user) noexcept -> Unt::Visit {
	auto& charges = *static_cast<Charges*>(user);
	if (entry->statId == ChargedSkill && entry->layer >> 6 == charges.skill) charges.found = true;
	return charges.found ? Unt::Visit::Stop : Unt::Visit::Continue;
}
// Used up charges look like a skill the item simply gives: the item's own stats tell
auto ByCharges(D2RL::UnitHandle item, std::uint32_t skill) noexcept -> bool {
	Charges charges {skill, false};
	(void)SkStates::Stats->forEachStat(Ctx, item, Sta::ValueKind::Effective, OnItemStat, &charges, nullptr);
	return charges.found;
}
auto __cdecl OnSkill(const D2RL::PluginContext*, const D2RL::Skills::SkillEntry* entry, void* user) noexcept -> Unt::Visit {
	auto& level = *static_cast<Level*>(user);
	if (entry->skillId == level.skill) {
		const bool item = (entry->flags & D2RL::Skills::SkillFromItem) != 0;
		if ((entry->flags & D2RL::Skills::SkillHasCharges) != 0 || (item && ByCharges(entry->ownerItem, entry->skillId))) return Unt::Visit::Continue;
		auto& slot = item ? level.item : level.learned;
		slot       = std::max(slot, entry->effectiveLevel);
	}
	return Unt::Visit::Continue;
}
// The learned skill, else the one a worn item gives without charges. 0 = he does not have it, -1 = can not be read
auto LevelNow(std::uint32_t skill) -> int {
	Level level {skill};
	if (Skills->forEachSkill(Ctx, Now.unit, OnSkill, &level, nullptr) != Unt::Result::Success) return -1;
	return level.learned > 0 ? level.learned : level.item;
}
void DropKind(std::uint32_t kind, const std::string& why) {
	const auto gone = std::erase_if(Now.pending, [&](const Summon& one) { return one.kind == kind; });
	Now.last = std::to_string(gone) + " x " + Kinds[kind].name + " stay away: " + why;
	Log(Now.last + ".");
}

// Free ground around him, where no wall, thing or summon stands: number 0 is right beside him, then in growing circles. Always in his own area
constexpr Wor::Point    Ways[]  = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {-1, -1}, {1, -1}};
constexpr int           Rings[] = {3, 5, 8, 11, 14};
constexpr std::uint32_t Places  = 1 + static_cast<std::uint32_t>(std::size(Ways) * std::size(Rings));
auto PlaceNear(const Unt::UnitInfo& at, std::uint32_t number, Wor::Point& free) -> bool {
	const Wor::Point me {static_cast<std::int32_t>(at.x), static_cast<std::int32_t>(at.y)};
	Wor::Point       want = me;
	if (number > 0) {
		const auto& way  = Ways[(number - 1) % std::size(Ways)];
		const int   ring = Rings[(number - 1) / std::size(Ways) % std::size(Rings)];
		want = {me.x + way.x * ring, me.y + way.y * ring};
	}
	return World->findFreeTile(Ctx, at.levelId, &want, 2, &free) == Wor::Result::Success && std::max(std::abs(free.x - me.x), std::abs(free.y - me.y)) <= Farthest;
}
auto CorpseNear(const Unt::UnitInfo& at, bool& busy) -> D2RL::UnitHandle {
	Unt::UnitInfo info {};
	if (SkStates::Info(Now.corpse, info) && info.levelId == at.levelId && info.identity.classId == CorpseOf && (info.flags & Unt::UnitDeadOrDying) != 0) return Now.corpse;   // left over from the last try
	Now.corpse = D2RL::InvalidUnitHandle;
	Enc::SpawnMonsterRequest request {};
	request.structSize    = Enc::SpawnMonsterRequestSize;
	request.rank          = Enc::SpawnRank::Normal;
	request.classId       = CorpseOf;
	request.superUniqueId = Unt::InvalidUnitId;
	request.levelId       = at.levelId;
	request.owner         = D2RL::InvalidUnitHandle;
	request.corpse        = 1;
	D2RL::UnitHandle        corpse = D2RL::InvalidUnitHandle;
	auto                    made   = Enc::Result::NotFound;
	std::vector<Wor::Point> tried;   // several numbers may lead to the same ground
	for (std::uint32_t number = 0; number < Places && made != Enc::Result::Success && made != Enc::Result::Busy; ++number) {
		Wor::Point free {};
		if (!PlaceNear(at, number, free) || std::any_of(tried.begin(), tried.end(), [&](const Wor::Point& one) { return one.x == free.x && one.y == free.y; })) continue;
		tried.push_back(free);
		request.x = free.x;
		request.y = free.y;
		made      = Meet->spawnMonster(Ctx, &request, &corpse);
	}
	busy = made == Enc::Result::Busy;
	if (made != Enc::Result::Success) {
		Now.last = "no free place for a skeleton in area " + std::to_string(at.levelId) + " (" + std::to_string(tried.size()) + " places tried, result " + std::to_string(static_cast<std::uint32_t>(made)) + ")";
		return D2RL::InvalidUnitHandle;
	}
	Now.corpse = corpse;
	return corpse;
}

auto GroupOf(std::uint32_t type) -> std::int64_t { return Cell(Now.bank, Tab::TableId::PetType, type, "group"); }
auto OneLimit(std::uint32_t a, std::uint32_t b) -> bool {   // both types count for the same limit
	if (a == b || (a == DemonType && b == BoundType)) return true;   // the demons always, also when the table can not be read
	const auto pool = Cell(Now.bank, Tab::TableId::PetType, a, "pool");
	return pool > 0 && pool == Cell(Now.bank, Tab::TableId::PetType, b, "pool");
}

enum class Outcome { Came, Failed, Busy, Unread };
// One cast. Came = a new summon of this kind stands there
auto Cast(const Kind& kind, std::uint32_t index, int level, int life, const Unt::UnitInfo& at) -> Outcome {
	std::vector<Living> before, after;
	if (!Standing(before, true)) return Outcome::Unread;
	Fight::CastSkillRequest request {};
	request.structSize = Fight::CastSkillRequestSize;
	request.caster     = Now.unit;
	request.targetUnit = D2RL::InvalidUnitHandle;
	request.skillId    = kind.skill;
	request.level      = level;
	if (kind.corpse) {
		bool busy = false;
		request.targetUnit = CorpseNear(at, busy);
		if (request.targetUnit == D2RL::InvalidUnitHandle) return busy ? Outcome::Busy : Outcome::Failed;
	} else {
		Wor::Point free {};
		bool       found = false;
		for (std::uint32_t i = 0; i < Places && !found; ++i) found = PlaceNear(at, Now.place++ % Places, free);   // the game looks around this point itself
		if (!found) {
			Now.last = std::string("no free place for a ") + kind.name + " in area " + std::to_string(at.levelId);
			return Outcome::Failed;
		}
		request.targetX = free.x;
		request.targetY = free.y;
	}
	Fight::CastSkillResult result {};
	result.structSize = Fight::CastSkillResultSize;
	const auto done = SkStates::Combat->castSkill(Ctx, &request, &result);
	if (done == Fight::Result::Success && Standing(after, true)) {
		const auto born = std::find_if(after.begin(), after.end(), [&](const Living& one) {
			return one.kind == index && std::none_of(before.begin(), before.end(), [&](const Living& old) { return old.unit == one.unit; });
		});
		if (born != after.end()) {
			Now.owners[born->unit] = Now.unit;
			if (kind.corpse) Now.corpse = D2RL::InvalidUnitHandle;   // used up
			Sta::StatVitals vitals {};
			vitals.structSize = Sta::StatVitalsSize;
			if (life < Full && SkStates::Stats->readVitals(Ctx, born->unit, &vitals) == Sta::Result::Success && vitals.maxLife > 0)
				(void)SkStates::Stats->setStat(Ctx, born->unit, LifeStat, 0, std::max(static_cast<int>(static_cast<std::int64_t>(vitals.maxLife) * life / Full), 256));
			return Outcome::Came;
		}
	}
	Now.last = std::string(kind.name) + " level " + std::to_string(level) + " did not come in area " + std::to_string(at.levelId) + ": cast " + std::to_string(static_cast<std::uint32_t>(done))
		+ ", outcome " + std::to_string(static_cast<std::uint32_t>(result.outcome));
	return done == Fight::Result::Busy ? Outcome::Busy : Outcome::Failed;
}

// Something can not be read: the others go on, this kind waits a second. Too often = it stays on the list for the next game
void Unread(std::uint32_t index, std::uint32_t frame, const char* what) {
	auto& trouble = Now.trouble[index];
	trouble.next  = frame + WaitFrames;
	Now.last      = std::string(Kinds[index].name) + " waits: " + what + " can not be read";
	if (++trouble.unread == MostUnread) Log(Now.last + ". Not again in this game, it stays on the list.");
}

// One summon at a time
void BringBack(const Unt::UnitInfo& at, std::uint32_t frame) {
	for (std::size_t i = 0; i < Now.pending.size(); ++i) {
		const auto  index   = Now.pending[i].kind;
		const auto& kind    = Kinds[index];
		auto&       trouble = Now.trouble[index];
		if (trouble.area != at.levelId) {   // another area: a new minute
			trouble.area  = at.levelId;
			trouble.since = 0;
			trouble.next  = 0;
		}
		if (trouble.level == at.levelId || frame < trouble.next || trouble.unread >= MostUnread) continue;
		trouble.level = 0;
		if (Now.monster[index] == 0) return DropKind(index, "this game version does not have the skill");
		if (Cell(Now.bank, Tab::TableId::Skills, kind.skill, "ItemEffect") <= 0) {   // switched on after the start: they wait on the list
			if (!trouble.told) Log(std::string(kind.name) + " waits for a restart of Diablo II.");
			trouble.told = true;
			continue;
		}
		const int level = LevelNow(kind.skill);
		if (level == 0) return DropKind(index, "you do not have the skill any more, or only from charges");
		int                 most = 0;
		std::vector<Living> living;
		if (level < 0 || Skills->evaluateSkillCalc(Ctx, Now.unit, kind.skill, level, D2RL::Skills::SkillCalcField::PetMax, &most) != Unt::Result::Success) {
			Unread(index, frame, "the skill");
			continue;
		}
		const int bound = kind.type == DemonType ? Bound() : 0;
		if (bound < 0 || !Standing(living)) {
			Unread(index, frame, "who stands beside you");
			continue;
		}
		most = std::max(most, 1);
		const auto group = GroupOf(kind.type);
		if (bound + std::count_if(living.begin(), living.end(), [&](const Living& one) { return OneLimit(kind.type, one.type); }) >= most)
			return DropKind(index, "you have as many as you may have (" + std::to_string(most) + (bound > 0 ? ", the bound demon counts" : "") + ")");
		if (group > 0 && std::any_of(living.begin(), living.end(), [&](const Living& one) { return one.type != kind.type && GroupOf(one.type) == group; })) return DropKind(index, "the game does not allow them beside those you have");
		switch (Cast(kind, index, level, Now.pending[i].life, at)) {
		case Outcome::Came:
			Now.pending.erase(Now.pending.begin() + static_cast<std::ptrdiff_t>(i));
			trouble.since = 0;
			Now.back[index] += 1;
			BackNow.fetch_add(1);
			if (Now.pending.empty()) Log("all are back.");
			return;
		case Outcome::Busy:   // not a try
			trouble.next = frame + WaitFrames;
			continue;
		case Outcome::Unread:
			Unread(index, frame, "who stands beside you");
			continue;
		case Outcome::Failed: break;
		}
		if (trouble.since == 0) {
			trouble.since = frame;
			Log(Now.last + ". Trying again every second.");
		}
		trouble.next = frame + WaitFrames;
		if (frame - trouble.since < LongEnough) continue;   // meanwhile the others
		trouble.since = 0;
		trouble.level = at.levelId;
		Log(Now.last + (++trouble.rounds < Rounds ? ". Next try in another area." : "."));
		if (trouble.rounds >= Rounds) return DropKind(index, "they could not be summoned");
	}
}

// ---- events ----------------------------------------------------------------------------------------------------------------------------------------------

void Look() {
	std::vector<Living> living;
	if (!Standing(living)) return;   // rather the list of a second ago than an empty one
	Save(living);
	if (Now.owners.size() > 256) std::erase_if(Now.owners, [&](const auto& one) { return std::none_of(living.begin(), living.end(), [&](const Living& unit) { return unit.unit == one.first; }); });
}

void Joined(const Life::HostPlayerEvent& event) {
	Now = {};
	KeptNow.store(0);
	WaitingNow.store(0);
	BackNow.store(0);
	Unt::SessionInfo session {};
	if (event.unit == D2RL::InvalidUnitHandle || !SkStates::Hosted(session)) return;
	Now.on         = true;
	Now.generation = event.generation;
	Now.player     = event.player;
	Now.unit       = event.unit;
	Now.bank       = session.bank;
	for (std::size_t i = 0; i < KindCount; ++i) {
		const auto monster = Cell(Now.bank, Tab::TableId::Skills, Kinds[i].skill, "summon"), type = Cell(Now.bank, Tab::TableId::Skills, Kinds[i].skill, "pettype");
		if (SameType(type, Kinds[i])) Now.monster[i] = monster > 0 && monster < 0xFFFF ? static_cast<std::uint32_t>(monster) : Kinds[i].monster;
	}
	if (!Enabled.load() || !Load(Now.pending) || Now.pending.empty()) return;
	WaitingNow.store(static_cast<int>(Now.pending.size()));
	Log("on the list: " + Text(Now.pending) + ".");
}

void __cdecl OnPlayer(const D2RL::PluginContext*, const Life::HostPlayerEvent* event, void*) noexcept {
	if (event == nullptr) return;
	try {
		if (event->kind == Life::HostEventKind::PlayerJoined) {
			if ((event->flags & Life::HostPlayerLocal) != 0) Joined(*event);
			return;
		}
		if (event->kind != Life::HostEventKind::PlayerLeaving || !Now.on || event->player != Now.player) return;
		if (Enabled.load()) {   // the save comes right after this
			Look();
			std::vector<Summon> kept;
			(void)Load(kept);
			Log("the character leaves, kept for the next game: " + Text(kept) + ".");
		} else {   // no old list for the day he switches it on again
			const auto who = Target();
			(void)Store->removeData(Ctx, &who, Key);
		}
		Now = {};
		WaitingNow.store(0);
	} catch (...) {
		Now.on = false;
	}
}

void __cdecl OnFrame(const D2RL::PluginContext*, const D2RL::Threads::HostFrameEvent* event, void*) noexcept {
	if (event == nullptr || !Now.on || !Enabled.load()) return;
	try {
		if (event->generation != Now.generation) {   // that game is over
			Now = {};
			return;
		}
		const auto frame = std::max(event->frame, 1U);
		Unt::UnitInfo at {};
		if (!SkStates::Info(Now.unit, at) || at.levelId == 0) return;
		if (Now.start == 0) Now.start = Now.look = frame;
		if (!Now.pending.empty()) {
			if ((at.flags & Unt::UnitDeadOrDying) != 0) {   // his summons die with him
				Now.pending.clear();
				Log("you died, nobody comes back.");
			} else if (frame - Now.start >= FirstWait) {
				BringBack(at, frame);
			}
		}
		WaitingNow.store(static_cast<int>(Now.pending.size()));
		if (frame - Now.look < LookEvery) return;
		Now.look = frame;
		Look();
	} catch (...) {
	}
}

void __cdecl OnSpawned(const D2RL::PluginContext*, const Enc::MonsterSpawnedEvent* event, void*) noexcept {
	if (event == nullptr || !Now.on || !Enabled.load() || event->owner == D2RL::InvalidUnitHandle) return;
	try {
		if (std::find(Now.monster.begin(), Now.monster.end(), event->classId) != Now.monster.end() || event->classId == IronGolem) Now.owners[event->monster] = event->owner;
	} catch (...) {
	}
}

// ---- console sksummons -------------------------------------------------------------------------------------------------------------------------------------

std::mutex               LinesLock;
std::vector<std::string> Lines;   // the console takes text on the UI thread only
void __cdecl Print(const D2RL::PluginContext* context, void*) noexcept {
	try {
		const std::lock_guard<std::mutex> guard(LinesLock);
		for (const auto& line : Lines) context->WriteConsoleMessage(line.c_str());
		Lines.clear();
	} catch (...) {
	}
}
void Say(const std::string& line) {
	Ctx->LogInfo(line.c_str());
	const std::lock_guard<std::mutex> guard(LinesLock);
	Lines.push_back(line);
}
void Collect() {
	Say(SummonsStayStatus());
	if (!Now.on) {
		Say("sksummons: no game hosted here.");
		return;
	}
	std::vector<Living> living;
	if (!Standing(living)) Say("Your summons can not be read now.");
	Say("Beside you: " + std::to_string(living.size()) + (living.empty() ? "" : ":"));
	for (const auto& one : living) {
		int        level = 0;
		const bool known = SkStates::Stats->readStat(Ctx, one.unit, 12, 0, Sta::ValueKind::Effective, &level) == Sta::Result::Success;
		Sta::StatVitals vitals {};
		vitals.structSize = Sta::StatVitalsSize;
		(void)SkStates::Stats->readVitals(Ctx, one.unit, &vitals);
		Say(std::string("  ") + (one.kind < KindCount ? Kinds[one.kind].name : "Iron Golem (the game keeps it itself)") + ": level " + (known ? std::to_string(level) : "?") + ", life "
			+ std::to_string(vitals.life / 256) + " / " + std::to_string(vitals.maxLife / 256));
	}
	if (const int bound = Bound(); bound != 0) Say(bound < 0 ? std::string("  bound demon: can not tell") : "  " + std::to_string(bound) + " x bound demon (the game keeps it itself)");
	std::vector<Summon> kept;
	Say("On the list beside your save: " + (Load(kept) ? Text(kept) : std::string("no list")));
	std::vector<Summon> back;
	for (std::uint32_t kind = 0; kind < KindCount; ++kind) back.insert(back.end(), static_cast<std::size_t>(Now.back[kind]), Summon {kind, Full});
	Say("Came back in this game: " + Text(back));
	Say("Still to come: " + Text(Now.pending));
	if (!Now.last.empty()) Say("Last trouble: " + Now.last);
}
void __cdecl Report(const D2RL::PluginContext* context, void*) noexcept {
	try {
		Collect();
	} catch (...) {
	}
	(void)Threads->runOnUiThread(context, Print, nullptr);
}
auto SksummonsCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	if (Threads->runOnGameThread(command->plugin, Report, nullptr) != D2RL::Threads::Result::Success) command->plugin->WriteConsoleMessage("sksummons: no game hosted here.");
	return D2RL::ConsoleCommandResult::Handled;
}

// ---- settings ----------------------------------------------------------------------------------------------------------------------------------------------

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("Leave a game and your summons are beside you again in the"),
		X("next one, at the level your skill has then: skeletons and"),
		X("mages, golems, Valkyrie, wolves, bear, ravens, vines,"),
		X("spirits, shadows and the demons a Warlock summons."),
		X("This makes the game easier: no corpses and no mana needed."),
		X("They keep their share of life. The game's limits count."),
		X("A skill you have only from charges brings nothing back."),
		X("Not: revived monsters, traps, Hydras, Decoy. The Iron Golem"),
		X("and a bound demon are saved by the game itself."),
		X("Skeletal Mages may come back with other elements."),
		X("In multiplayer only for the one who hosts, and all players"),
		X("need the same choice here."),
	};
}
auto Note() -> const char* { return Ready ? nullptr : "Does not work with this D2RLoader version"; }

}  // namespace

void SummonsStaySettings() noexcept {
	SkModel::RegisterSection({
		.name = "Summons Stay",
		.desc = "Summons come along to the next game",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.restart = true,
		.items = Items,
		.note = Note,
	});
}

auto SummonsStayStatus() -> std::string {
	if (!Ready) return std::string("Summons Stay: ") + Why;
	if (!Enabled.load()) return "Summons Stay: off";
	std::string text = "Summons Stay: on";
	if (Loads.load() == 0) return text + ", starts with the game's tables";
	if (Opened.load() == 0 && Failed.load() == 0) text += " (most summons need a restart of Diablo II first)";
	if (Failed.load() > 0) text += ", " + std::to_string(Failed.load()) + " skills could not be opened";
	return text + ", " + std::to_string(KeptNow.load()) + " on the list, " + std::to_string(BackNow.load()) + " came back in this game, " + std::to_string(WaitingNow.load()) + " still to come";
}

auto SummonsStayInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	using Query = D2RL::ServiceQueryResult;
	if (!SkStates::Init(context) || !D2RL::HasCombatServiceField(SkStates::Combat, D2RL::CombatServiceCastSkillFieldEnd) || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceUnregisterCallbackFieldEnd)
		|| !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd)
		|| context->QueryService(&Tables) != Query::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceWriteColumnFieldEnd)
		|| context->QueryService(&Skills) != Query::Success || !D2RL::HasSkillServiceField(Skills, D2RL::SkillServiceEvaluateSkillCalcFieldEnd)
		|| context->QueryService(&Store) != Query::Success || !D2RL::HasPluginDataServiceField(Store, D2RL::PluginDataServiceRequiredSize)
		|| context->QueryService(&Meet) != Query::Success || !D2RL::HasEncounterServiceField(Meet, D2RL::EncounterServiceSummonPetFieldEnd)
		|| context->QueryService(&World) != Query::Success || !D2RL::HasWorldServiceField(World, D2RL::WorldServiceFindFreeTileFieldEnd)
		|| context->QueryService(&Cycle) != Query::Success || !D2RL::HasLifecycleServiceField(Cycle, D2RL::LifecycleServiceRegisterHostPlayerListenerFieldEnd)) return false;
	const Tab::TableEditListener edit {Tab::TableEditListenerSize, 0, 0, 0, OnTables, nullptr};
	Life::HostPlayerListener player {};
	player.structSize = Life::HostPlayerListenerSize;
	player.events     = Life::HostEventBit(Life::HostEventKind::PlayerJoined) | Life::HostEventBit(Life::HostEventKind::PlayerLeaving);
	player.callback   = OnPlayer;
	Enc::MonsterSpawnedListenerRegistration spawned {};
	spawned.structSize = Enc::MonsterSpawnedListenerRegistrationSize;
	spawned.callback   = OnSpawned;
	D2RL::Threads::HostFrameCallbackRegistration frame {};
	frame.structSize  = D2RL::Threads::HostFrameCallbackRegistrationSize;
	frame.everyFrames = EveryFrame;
	frame.callback    = OnFrame;
	SummonsStayRefresh();
	if (Tables->registerTableEditListener(context, &edit, &TableCb) != Tab::Result::Success || Cycle->registerHostPlayerListener(context, &player, &PlayerCb) != Life::Result::Success
		|| Meet->registerMonsterSpawnedListener(context, &spawned, &SpawnCb) != Enc::Result::Success || Threads->registerHostFrameCallback(context, &frame, &FrameCb) != D2RL::Threads::Result::Success) {
		Why = "off: the loader refused a listener";
		SummonsStayUnload();
		return false;
	}
	if (!context->RegisterConsoleCommand("sksummons", SksummonsCommand, "Skorbis: Summons Stay: which summons are beside you, which are on the list, which came back."))
		context->LogInfo("Summons Stay: console command sksummons could not be registered.");
	Ready = true;
	return true;
}

void SummonsStayRefresh() noexcept { Enabled.store(CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true)); }

void SummonsStayUnload() noexcept {
	Ready = false;
	Enabled.store(false);
	if (TableCb != 0) (void)Tables->unregisterTableEditListener(Ctx, TableCb);
	if (FrameCb != D2RL::Threads::InvalidCallbackHandle) (void)Threads->unregisterCallback(Ctx, FrameCb);
	if (SpawnCb != Enc::InvalidListenerHandle) (void)Meet->unregisterListener(Ctx, SpawnCb);
	if (PlayerCb != 0) (void)Cycle->unregisterListener(Ctx, PlayerCb);
	TableCb  = 0;
	FrameCb  = D2RL::Threads::InvalidCallbackHandle;
	SpawnCb  = Enc::InvalidListenerHandle;
	PlayerCb = 0;
}
