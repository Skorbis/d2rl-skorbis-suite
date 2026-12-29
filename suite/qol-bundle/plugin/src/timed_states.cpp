// Skorbis QoL Bundle - timed states: what the modules Shrines, Several Curses and Safe after Loading share, and the console command skstates.
//
// skstates        = the states on the player, on four friends near him and on the three monsters next to him, and what our modules changed last
// skstates watch  = every state the game puts on somebody becomes a log line, until skstates watch again (at most 300 lines)
// The listener here changes nothing. It comes last, so it sees what is left after every other listener. What one of them refuses it does not see: our own say it themselves.
#include "timed_states.h"
#include "qol.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bitset>
#include <cmath>
#include <deque>
#include <limits>
#include <mutex>

#include <D2RLPlugin/threads.h>

namespace SkStates {

const D2RL::CombatService* Combat = nullptr;
const D2RL::StatService*   Stats  = nullptr;
const D2RL::UnitService*   Units  = nullptr;

}  // namespace SkStates

namespace {

namespace Fight = D2RL::Combat;
namespace Life  = D2RL::Lifecycle;
namespace Sta   = D2RL::Stats;
namespace Tab   = D2RL::DataTables;
namespace Unt   = D2RL::Units;
using namespace SkStates;

constexpr int           Monsters = 3;
constexpr int           MostFriends = 4;
constexpr std::uint32_t Around   = 40;    // subtiles, about 27 yards
constexpr int           MostWatch = 300;
constexpr int           MostOwners = 16;
constexpr std::uint32_t IronGolem = 291;  // row of monstats.txt
constexpr double        FriendRadius = 30;   // subtiles = 20 yards
constexpr std::uint32_t AskState  = 39;   // row of states.txt that no skill and no item uses, see RootByLoader
constexpr std::uint32_t Converted = 53;   // row of states.txt: a monster under Conversion, soon an enemy again

const D2RL::PluginContext*    Ctx    = nullptr;
const D2RL::DataTableService* Tables = nullptr;
int                        Tried = 0;   // 1 = works, -1 = does not
Fight::ListenerHandle      Asker = Fight::InvalidHandle;
Fight::ListenerHandle      Watcher = Fight::InvalidHandle;
std::atomic_int            WatchLeft {0};
std::string                Note;   // game thread: goes behind the next line of skstates watch

struct Named { std::uint32_t state; const char* name; bool curse; };
constexpr Named Names[] = {   // rows of states.txt, D2R 3.4; curse = the column "curse"
	{2, "Poison", false}, {9, "Amplify Damage", true}, {11, "Cold", false}, {19, "Weaken", true}, {23, "Dim Vision", true}, {27, "Taunt", true},
	{55, "Iron Maiden", true}, {56, "Terror", true}, {57, "Attract", true}, {58, "Life Tap", true}, {59, "Confuse", true}, {60, "Decrepify", true},
	{61, "Lower Resist", true}, {89, "Battle Cry", true}, {113, "Defense Curse", true}, {114, "Blood Mana", true}, {115, "Burning", false},
	{128, "Armor Shrine", true}, {129, "Combat Shrine", true}, {130, "Resist Lightning Shrine", true}, {131, "Resist Fire Shrine", true},
	{132, "Resist Cold Shrine", true}, {133, "Resist Poison Shrine", true}, {134, "Skill Shrine", true}, {135, "Mana Recharge Shrine", true},
	{136, "Stamina Shrine", true}, {137, "Experience Shrine", true}, {141, "Blood Lust", true}, {156, "Cloak of Shadows", true}, {159, "Fade", false},
};
constexpr std::size_t MostStates = 1024;
std::bitset<MostStates> Learned;   // game thread: states of a mod that came as a curse

std::mutex               Lock;
std::deque<std::string>  LastChanges;
std::vector<std::string> Lines;   // the console takes text on the UI thread only
std::vector<std::string (*)()> Statuses;

auto OriginName(Fight::Origin origin) -> const char* {
	constexpr const char* names[] = {"game", "crushing blow", "Mirrored Blades", "Open Wounds", "slow of an item", "burn", "poison", "plugin", "chill", "freeze"};
	const auto i = static_cast<std::size_t>(origin);
	return i < std::size(names) ? names[i] : "?";
}
auto ActionName(Fight::StateAction action) -> const char* {
	constexpr const char* names[] = {"as the game does it", "refused", "updates the old one", "replaces one", "comes beside the others"};
	const auto i = static_cast<std::size_t>(action);
	return i < std::size(names) ? names[i] : "?";
}

void __cdecl OnState(const D2RL::PluginContext*, Fight::TimedStateEvent* event, void*) noexcept {
	if (event == nullptr || !Fight::HasTimedStateEventField(event, Fight::TimedStateEventReplaceCurseListFieldEnd)) return;
	if (event->isCurse != 0 && event->stateId < MostStates) Learned.set(event->stateId);
	WatchState(*event);
}

auto __cdecl OnStat(const D2RL::PluginContext*, const Sta::StatEntry* entry, void* user) noexcept -> Unt::Visit {
	try {
		static_cast<std::vector<Sta::StatEntry>*>(user)->push_back(*entry);
	} catch (...) {
		return Unt::Visit::Stop;
	}
	return Unt::Visit::Continue;
}
auto __cdecl OnList(const D2RL::PluginContext* context, const Sta::StatListInfo* info, Sta::StatListRef list, void* user) noexcept -> Unt::Visit {
	if ((info->flags & Sta::ListHasState) == 0) return Unt::Visit::Continue;
	try {
		List one;
		one.id     = info->listId;
		one.state  = info->stateId;
		one.source = info->source;
		one.frames = (info->flags & Sta::ListTimed) != 0 ? static_cast<int>(info->remainingFrames) : NoEnd;
		if ((info->flags & Sta::ListHasSourceSkill) != 0) {
			one.skill = info->sourceSkillId;
			one.level = static_cast<int>(info->sourceSkillLevel);
		}
		(void)Stats->forEachListStat(context, list, OnStat, &one.stats, nullptr);
		static_cast<std::vector<List>*>(user)->push_back(std::move(one));
	} catch (...) {
		return Unt::Visit::Stop;
	}
	return Unt::Visit::Continue;
}

// ---- who stands behind a unit ---------------------------------------------------------------------------------------------------------------

// UnitInfo has no owner for a mercenary or an Iron Golem, but the loader does know it: the notice it sends before a state goes on somebody names
// who stands behind the one who gives it. So the unit "gives" itself a state, we read the notice and refuse the state: nothing happens to it.
struct Question { bool open = false, answered = false; Life::UnitIdentity root {}; } Ask;   // game thread
bool Asks = true;
void __cdecl OnAsk(const D2RL::PluginContext*, Fight::TimedStateEvent* event, void*) noexcept {
	if (event == nullptr || event->origin != Fight::Origin::Plugin || !Ask.open || event->stateId != AskState) return;
	if (Fight::HasTimedStateEventField(event, Fight::TimedStateEventRootOwnerFieldEnd)) Ask.root = event->sourceRootOwner;
	Ask.open      = false;
	Ask.answered  = true;
	event->action = Fight::StateAction::Reject;
}
auto RootByLoader(D2RL::UnitHandle unit) -> D2RL::UnitHandle {
	if (!Asks) return D2RL::InvalidUnitHandle;
	Fight::TimedStateRequest request {};
	request.structSize = Fight::TimedStateRequestSize;
	request.unit = request.source = unit;
	request.stateId  = AskState;
	request.duration = 1;
	Fight::TimedStateResult result {};
	result.structSize = Fight::TimedStateResultSize;
	Ask = {};
	Ask.root.type = Life::UnitType::Invalid;
	Ask.open = true;
	const auto done = Combat->applyTimedState(Ctx, &request, &result);
	Ask.open = false;
	if (done == Fight::Result::Success && result.action != Fight::StateAction::Reject) {   // must not happen: take it off again and ask no more
		(void)Combat->endTimedState(Ctx, unit, result.listId);
		Asks = false;
		Ctx->LogInfo("skstates: the loader did not ask us about a state, owners are not looked up any more.");
	}
	return Ask.answered && Ask.root.type == Life::UnitType::Player ? HandleOf(Ask.root) : D2RL::InvalidUnitHandle;
}

auto __cdecl OnOne(const D2RL::PluginContext*, const Unt::PlayerInfo* info, void* user) noexcept -> Unt::Visit {
	try {
		if ((info->flags & Unt::PlayerHasUnit) != 0) static_cast<std::vector<Player>*>(user)->push_back({info->unit, info->partyId, info->name});
	} catch (...) {
		return Unt::Visit::Stop;
	}
	return Unt::Visit::Continue;
}
auto __cdecl OnNear(const D2RL::PluginContext*, const Unt::UnitInfo* info, void* user) noexcept -> Unt::Visit {
	try {
		static_cast<std::vector<Unt::UnitInfo>*>(user)->push_back(*info);
	} catch (...) {
		return Unt::Visit::Stop;
	}
	return Unt::Visit::Continue;
}

// ---- console --------------------------------------------------------------------------------------------------------------------------------

// A piece of a Bone Wall or Bone Prison: it belongs to the one who cast it as a summon does, but is no helper. In monstats.txt only these five rows
// (340 to 344) have a 1 in "noAura": the game's own mark for a unit that takes nothing from auras.
auto IsWall(Tab::Bank bank, const Unt::UnitInfo& info) -> bool {
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	int none = 0;
	return info.identity.type == Life::UnitType::Monster && Tables->getRow(Ctx, bank, Tab::TableId::MonStats, info.identity.classId, &row) == Tab::Result::Success
		&& Column(Tab::TableId::MonStats, row, "noAura", none) && none > 0;
}

struct Near { D2RL::UnitHandle unit; Unt::UnitInfo info; double distance; };
auto __cdecl OnUnit(const D2RL::PluginContext*, const Unt::UnitInfo* info, void* user) noexcept -> Unt::Visit {
	try {
		if ((info->flags & Unt::UnitDeadOrDying) == 0 && (info->flags & Unt::UnitAttackable) != 0) static_cast<std::vector<Near>*>(user)->push_back({D2RL::InvalidUnitHandle, *info, 0});
	} catch (...) {
		return Unt::Visit::Stop;
	}
	return Unt::Visit::Continue;
}
void Say(const std::string& line) {
	Ctx->LogInfo(line.c_str());
	const std::lock_guard<std::mutex> guard(Lock);
	Lines.push_back(line);
}
void SayUnit(const std::string& who, D2RL::UnitHandle unit) {
	const auto lists = ListsOf(unit);
	Say(who + (lists.empty() ? ": no states" : ":"));
	for (const auto& one : lists) {
		std::string line = "  " + StateName(one.state) + " (" + std::to_string(one.state) + (IsCurse(one.state) ? ", curse" : "") + "): " + Seconds(one.frames) + ", "
			+ (one.skill != 0 ? "skill " + std::to_string(one.skill) + " level " + std::to_string(one.level) : "no skill") + ", from " + UnitName(one.source);
		for (std::size_t i = 0; i < one.stats.size() && i < 8; ++i) line += (i == 0 ? "; stats " : ", ") + std::to_string(one.stats[i].statId) + " = " + std::to_string(one.stats[i].value);
		Say(line);
	}
}
auto Speed(D2RL::UnitHandle player) -> std::string {   // the copy of the thread that asks
	int value = 0;
	return Stats->readStat(Ctx, player, 67, 0, Sta::ValueKind::Effective, &value) == Sta::Result::Success ? std::to_string(value) : "not known";
}
void Collect() {
	std::vector<std::string (*)()> statuses;
	std::deque<std::string>        last;
	{
		const std::lock_guard<std::mutex> guard(Lock);
		statuses = Statuses;
		last     = LastChanges;
	}
	for (const auto status : statuses) Say(status());
	Unt::SessionInfo session {};
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	Unt::UnitInfo    at {};
	if (!Hosted(session) || Units->getLocalPlayer(Ctx, &player) != Unt::Result::Success || !Info(player, at)) {
		Say("skstates: no game hosted here.");
		return;
	}
	SayUnit("You, " + UnitName(at.identity), player);
	Say("  speed, stat 67: " + Speed(player) + " in the game");
	Scene scene;
	if (Begin(player, scene)) {
		LookAround(scene, D2RL::InvalidUnitHandle);
		int sides = 0;
		for (const auto& one : scene.friends) {
			if (one.unit == player || sides == MostFriends) continue;
			++sides;
			SayUnit("Your side, " + one.who, one.unit);
		}
		if (const auto more = static_cast<int>(scene.friends.size()) - 1 - sides; more > 0) Say("... and " + std::to_string(more) + " more of your side.");
	}
	Unt::UnitQuery query {};
	query.structSize = Unt::UnitQuerySize;
	query.kindMask   = Unt::KindMonster;
	query.classId    = Unt::InvalidUnitId;
	query.owner      = D2RL::InvalidUnitHandle;
	query.center     = player;
	query.radius     = Around;
	std::vector<Near> found;
	(void)Units->forEachUnit(Ctx, &query, OnUnit, &found, nullptr);
	for (auto& one : found) one.distance = std::hypot(static_cast<double>(one.info.x) - at.x, static_cast<double>(one.info.y) - at.y);
	std::sort(found.begin(), found.end(), [](const Near& a, const Near& b) { return a.distance < b.distance; });
	int shown = 0;
	for (auto& one : found) {
		if (shown == Monsters) break;
		one.unit = HandleOf(one.info.identity);
		if (one.unit == D2RL::InvalidUnitHandle || IsWall(session.bank, one.info) || IsHelper(one.unit) || std::any_of(scene.friends.begin(), scene.friends.end(), [&](const Friend& his) { return his.unit == one.unit; })) continue;
		++shown;
		char yards[24];
		std::snprintf(yards, sizeof(yards), ", %.1f yards", one.distance * 2 / 3);
		SayUnit(UnitName(one.info.identity) + yards, one.unit);
	}
	if (shown == 0) Say("No monster near you.");
	Say(last.empty() ? "Our modules changed nothing yet." : "What our modules changed last:");
	for (const auto& line : last) Say("  " + line);
}
void __cdecl Print(const D2RL::PluginContext* context, void*) noexcept {
	try {
		const std::lock_guard<std::mutex> guard(Lock);
		if (D2RL::UnitHandle player = D2RL::InvalidUnitHandle; Units->getLocalPlayer(context, &player) == Unt::Result::Success) {   // different numbers = the walk jumps back
			Lines.push_back("Speed, stat 67: " + Speed(player) + " on your screen");
			context->LogInfo(Lines.back().c_str());
		}
		for (const auto& line : Lines) context->WriteConsoleMessage(line.c_str());
		Lines.clear();
	} catch (...) {
	}
}
void __cdecl Report(const D2RL::PluginContext* context, void*) noexcept {
	try {
		Collect();
	} catch (...) {
	}
	(void)Threads->runOnUiThread(context, Print, nullptr);
}
auto SkstatesCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	try {
		const std::string args = command->args != nullptr ? std::string(command->args, command->argsLength) : std::string();
		if (args.find("watch") != std::string::npos) {
			const bool on = WatchLeft.load() <= 0;
			WatchLeft.store(on ? MostWatch : 0);
			const char* const text = on ? "skstates watch: on, the next 300 states go into the log." : "skstates watch: off.";
			command->plugin->WriteConsoleMessage(text);
			command->plugin->LogInfo(text);
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (Threads->runOnGameThread(command->plugin, Report, nullptr) != D2RL::Threads::Result::Success) command->plugin->WriteConsoleMessage("skstates: no game hosted here.");
		return D2RL::ConsoleCommandResult::Handled;
	} catch (...) {
		return D2RL::ConsoleCommandResult::Failed;
	}
}

}  // namespace

namespace SkStates {

auto Init(const D2RL::PluginContext* context) noexcept -> bool {
	if (Tried != 0) return Tried > 0;
	Tried = -1;
	Ctx   = context;
	if (Threads == nullptr || context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetSessionInfoFieldEnd)
		|| context->QueryService(&Stats) != D2RL::ServiceQueryResult::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceForEachListStatFieldEnd)
		|| context->QueryService(&Combat) != D2RL::ServiceQueryResult::Success || !D2RL::HasCombatServiceField(Combat, D2RL::CombatServiceSetTimedStateStatFieldEnd)
		|| context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)) return false;
	Fight::TimedStateListener state {};
	state.structSize = Fight::TimedStateListenerSize;
	state.priority   = std::numeric_limits<std::int32_t>::min();
	state.stateId    = Fight::AnyState;
	state.callback   = OnState;
	Fight::TimedStateListener ask = state;
	ask.priority = std::numeric_limits<std::int32_t>::max();   // before everybody: our question is refused before another plugin sees it
	ask.stateId  = AskState;
	ask.callback = OnAsk;
	if (Combat->registerTimedStateListener(context, &state, &Watcher) != Fight::Result::Success || Combat->registerTimedStateListener(context, &ask, &Asker) != Fight::Result::Success) {
		Unload();
		return false;
	}
	if (!context->RegisterConsoleCommand("skstates", SkstatesCommand, "Skorbis: the states (shrines, curses, buffs) on you, your friends near you and the monsters next to you. skstates watch = log every new one."))
		context->LogInfo("Console command skstates could not be registered.");
	Tried = 1;
	return true;
}
void Unload() noexcept {
	if (Watcher != Fight::InvalidHandle) (void)Combat->unregisterListener(Ctx, Watcher);
	if (Asker != Fight::InvalidHandle) (void)Combat->unregisterListener(Ctx, Asker);
	Watcher = Asker = Fight::InvalidHandle;
	Tried   = -1;
}

auto ListsOf(D2RL::UnitHandle unit) -> std::vector<List> {
	std::vector<List> lists;
	(void)Stats->forEachStatList(Ctx, unit, Sta::AllStatLists, OnList, &lists, nullptr);
	return lists;
}
auto Info(D2RL::UnitHandle unit, Unt::UnitInfo& out) noexcept -> bool {
	out = {};
	out.structSize = Unt::UnitInfoSize;
	return unit != D2RL::InvalidUnitHandle && Units->getUnitInfo(Ctx, unit, &out) == Unt::Result::Success;
}
auto HandleOf(const Life::UnitIdentity& who) noexcept -> D2RL::UnitHandle {
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	return Units->handleFromIdentity(Ctx, &who, &unit) == Unt::Result::Success ? unit : D2RL::InvalidUnitHandle;
}
// The loader names no owner for a mercenary and for an Iron Golem. With one player in the game they can only be his.
static auto Ownerless(D2RL::UnitHandle unit, const Unt::UnitInfo& info) noexcept -> bool {
	if (info.identity.type != Life::UnitType::Monster) return false;
	Unt::MonsterInfo monster {};
	monster.structSize = Unt::MonsterInfoSize;
	return info.identity.classId == IronGolem || (Units->getMonsterInfo(Ctx, unit, &monster) == Unt::Result::Success && monster.hirelingAct != 0);
}
static auto __cdecl OnPlayer(const D2RL::PluginContext*, const Unt::PlayerInfo* info, void* user) noexcept -> Unt::Visit {
	if ((info->flags & Unt::PlayerHasUnit) != 0) *static_cast<D2RL::UnitHandle*>(user) = info->unit;
	return Unt::Visit::Continue;
}
auto PlayerBehind(D2RL::UnitHandle unit) noexcept -> D2RL::UnitHandle {
	Unt::UnitInfo info {};
	for (int i = 0; i < MostOwners && Info(unit, info); ++i) {
		if (info.identity.type == Life::UnitType::Player) return unit;
		if (Ownerless(unit, info)) {
			D2RL::UnitHandle only  = D2RL::InvalidUnitHandle;
			std::uint32_t    count = 0;
			return Units->forEachPlayer(Ctx, OnPlayer, &only, &count) == Unt::Result::Success && count == 1 ? only : D2RL::InvalidUnitHandle;
		}
		if (info.owner == D2RL::InvalidUnitHandle || info.owner == unit) break;
		unit = info.owner;
	}
	return D2RL::InvalidUnitHandle;
}
auto IsHelper(D2RL::UnitHandle unit) noexcept -> bool {
	Unt::UnitInfo info {}, owner {};
	if (!Info(unit, info) || info.identity.type != Life::UnitType::Monster) return false;
	return Ownerless(unit, info) || (Info(info.owner, owner) && owner.identity.type == Life::UnitType::Player);
}

auto IsConverted(D2RL::UnitHandle unit) noexcept -> bool {
	bool converted = false;
	return Stats->hasState(Ctx, unit, Converted, &converted) == Sta::Result::Success && converted;
}

// ---- friends ---------------------------------------------------------------------------------------------------------------------------------

auto Column(Tab::TableId table, const Tab::RowView& row, const char* name, int& out) -> bool {
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	if (Tables->getColumnInfo(Ctx, table, name, &column) != Tab::Result::Success) return false;
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	if (Tables->readColumn(Ctx, &row, &column, &value) != Tab::Result::Success) return false;
	out = value.integer >= 0 && value.integer < 0x7FFF ? static_cast<int>(value.integer) : -1;   // empty = -1
	return true;
}

// the player a unit belongs to, nullptr = nobody (enemies, town people, the guards in Kurast too: they are of the
// same kind as the mercenaries of Act 3, so only the loader's answer counts)
auto LeadOf(const Scene& scene, D2RL::UnitHandle unit) -> const Player* {
	const auto player = [&](D2RL::UnitHandle who) -> const Player* {
		const auto at = std::find_if(scene.players.begin(), scene.players.end(), [&](const Player& one) { return one.unit == who; });
		return at != scene.players.end() ? &*at : nullptr;
	};
	Unt::UnitInfo info {};
	auto          now = unit;
	for (int i = 0; i < MostOwners && Info(now, info); ++i) {
		if (info.identity.type == Life::UnitType::Player) return player(now);
		if (info.owner == D2RL::InvalidUnitHandle || info.owner == now) break;
		now = info.owner;
	}
	return player(RootByLoader(now));
}
auto Friends(const Player* a, const Player* b) -> bool { return a != nullptr && b != nullptr && (a == b || (a->party == b->party && a->party != Unt::InvalidPartyId)); }

static auto NameOf(const Scene& scene, D2RL::UnitHandle unit, const Unt::UnitInfo& info, const Player* lead, bool& merc) -> std::string {
	merc = false;
	if (info.identity.type == Life::UnitType::Player) return lead->name;
	Unt::MonsterInfo monster {};
	monster.structSize = Unt::MonsterInfoSize;
	merc = Units->getMonsterInfo(Ctx, unit, &monster) == Unt::Result::Success && monster.hirelingAct != 0;
	return (merc ? "mercenary of act " + std::to_string(monster.hirelingAct) : "summon " + std::to_string(info.identity.classId)) + " #" + std::to_string(info.identity.id)
		+ (scene.players.size() > 1 ? " of " + lead->name : "");
}

// who casts, and the players of the game; false = no player stands behind him
auto Begin(D2RL::UnitHandle caster, Scene& scene) -> bool {
	Unt::SessionInfo session {};
	session.structSize = Unt::SessionInfoSize;
	if (Units->getSessionInfo(Ctx, &session) != Unt::Result::Success || (session.role != Unt::SessionRole::SinglePlayer && session.role != Unt::SessionRole::MultiplayerHost)
		|| Units->forEachPlayer(Ctx, OnOne, &scene.players, nullptr) != Unt::Result::Success || !Info(caster, scene.at)) return false;
	scene.bank   = session.bank;
	scene.caster = caster;
	scene.lead   = LeadOf(scene, caster);
	return scene.lead != nullptr;
}

// The game puts no state on a monster nobody can attack
static auto CanHaveIt(const Scene& scene, const Unt::UnitInfo& info) -> bool {
	if (info.identity.type != Life::UnitType::Monster) return true;
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	int second = -1, attackable = 0;
	if (Tables->getRow(Ctx, scene.bank, Tab::TableId::MonStats, info.identity.classId, &row) != Tab::Result::Success || !Column(Tab::TableId::MonStats, row, "MonStatsEx", second) || second < 0
		|| Tables->getRow(Ctx, scene.bank, Tab::TableId::MonStats2, static_cast<std::uint32_t>(second), &row) != Tab::Result::Success
		|| !Column(Tab::TableId::MonStats2, row, "isAtt", attackable)) return (info.flags & Unt::UnitAttackable) != 0;
	return attackable > 0;
}

// every living friend near the caster, himself too; also = the clicked one, however far he is
void LookAround(Scene& scene, D2RL::UnitHandle also) {
	Unt::UnitQuery query {};
	query.structSize = Unt::UnitQuerySize;
	query.flags      = Unt::SkipPlayerHelpers;
	query.kindMask   = Unt::KindPlayer | Unt::KindMonster;
	query.classId    = Unt::InvalidUnitId;
	query.owner      = D2RL::InvalidUnitHandle;
	query.center     = scene.caster;
	query.radius     = static_cast<std::uint32_t>(FriendRadius) + 1;
	std::vector<Unt::UnitInfo> found;
	if (Units->forEachUnit(Ctx, &query, OnNear, &found, nullptr) != Unt::Result::Success) found.clear();
	std::vector<D2RL::UnitHandle> list {scene.caster};
	if (also != D2RL::InvalidUnitHandle && also != scene.caster) list.push_back(also);
	for (const auto& one : found) if (const auto unit = HandleOf(one.identity); unit != D2RL::InvalidUnitHandle && std::find(list.begin(), list.end(), unit) == list.end()) list.push_back(unit);
	for (const auto unit : list) {
		Unt::UnitInfo info {};
		if (!Info(unit, info) || (info.flags & Unt::UnitDeadOrDying) != 0
			|| (info.identity.type != Life::UnitType::Player && info.identity.type != Life::UnitType::Monster)) continue;
		const double distance = std::hypot(static_cast<double>(info.x) - scene.at.x, static_cast<double>(info.y) - scene.at.y);
		if (distance > FriendRadius && unit != also) continue;
		const Player* const lead = LeadOf(scene, unit);
		if (!Friends(lead, scene.lead) || IsConverted(unit) || IsWall(scene.bank, info) || !CanHaveIt(scene, info)) {
			scene.others += 1;
			continue;
		}
		bool merc = false;
		auto name = NameOf(scene, unit, info, lead, merc);
		scene.friends.push_back({unit, distance, std::move(name), info.identity.type == Life::UnitType::Player, merc});
	}
}

auto Hosted(Unt::SessionInfo& session) noexcept -> bool {
	session = {};
	session.structSize = Unt::SessionInfoSize;
	return Units->getSessionInfo(Ctx, &session) == Unt::Result::Success && (session.role == Unt::SessionRole::SinglePlayer || session.role == Unt::SessionRole::MultiplayerHost);
}
auto IsCurse(std::uint32_t state) noexcept -> bool {
	for (const auto& one : Names) if (one.state == state) return one.curse;
	return state < MostStates && Learned.test(state);
}
auto StateName(std::uint32_t state) -> std::string {
	for (const auto& one : Names) if (one.state == state) return one.name;
	return "state " + std::to_string(state);
}
auto MostOf(const char* section, const char* key, const char* first) -> std::size_t {
	std::string text = CfgText(section, key, first);
	if (text != "all" && (text.size() != 1 || text[0] < '1' || text[0] > '4')) text = first;
	return text == "all" ? All : static_cast<std::size_t>(text[0] - '0');
}
auto Seconds(int frames) -> std::string { return frames == NoEnd ? "no end" : std::to_string((frames + 12) / 25) + " s"; }
auto UnitName(const Life::UnitIdentity& who) -> std::string {
	constexpr const char* kinds[] = {"player", "monster", "object", "missile", "item", "tile", "deleted unit"};
	const auto kind = static_cast<std::size_t>(who.type);
	if (kind >= std::size(kinds)) return "nobody";
	return std::string(kinds[kind]) + " #" + std::to_string(who.id) + (who.type != Life::UnitType::Player && who.classId != Life::InvalidUnitId ? " (row " + std::to_string(who.classId) + ")" : "");
}
auto Watching() noexcept -> bool { return WatchLeft.load(std::memory_order_relaxed) > 0; }
void WatchNote(const std::string& note) noexcept {
	try {
		Note = note;
	} catch (...) {
	}
}
void WatchLine(const std::string& line) noexcept {
	if (!Watching()) return;
	WatchLeft.fetch_sub(1);
	Ctx->LogInfo(line.c_str());
}
void WatchState(const Fight::TimedStateEvent& event) noexcept {
	if (!Watching()) return;
	try {
		WatchLine("skstates watch: " + StateName(event.stateId) + " (" + std::to_string(event.stateId) + (event.isCurse != 0 ? ", curse" : "") + ") on " + UnitName(event.target)
			+ " from " + UnitName(event.source) + ", behind it " + UnitName(event.sourceRootOwner) + "; by " + OriginName(event.origin) + ", skill " + std::to_string(event.skillId) + " level "
			+ std::to_string(event.level) + ", " + std::to_string(event.duration) + " frames, stat " + std::to_string(event.statId) + " = " + std::to_string(event.value) + "; there already: "
			+ (event.hasExisting != 0 ? "level " + std::to_string(event.existingLevel) + ", " + std::to_string(event.existingFramesLeft) + " frames" : "no") + ", same kind "
			+ std::to_string(event.sameKindCount) + "; " + ActionName(event.action) + (Note.empty() ? "" : "; " + Note));
		Note.clear();
	} catch (...) {
	}
}
void Changed(const std::string& line) noexcept {
	try {
		Ctx->LogInfo((line + ".").c_str());
		const std::lock_guard<std::mutex> guard(Lock);
		LastChanges.push_back(line);
		if (LastChanges.size() > 8) LastChanges.pop_front();
	} catch (...) {
	}
}
void AddStatus(std::string (*status)()) {
	const std::lock_guard<std::mutex> guard(Lock);
	Statuses.push_back(status);
}

}  // namespace SkStates
