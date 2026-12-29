// Skorbis QoL Bundle - Shrines ([shrines], on at first).
//
// Full time: "curse duration reduced by" (Fade, Cleansing, items) makes shrines shorter too, because all ten shrine states carry the curse mark in states.txt.
// The loader tells us about a state after that cut and before it starts, so the listener puts the time of shrines.txt back. The curse mark itself stays: with it a new
// shrine replaces the old one, and a curse replaces a shrine. How many run at the same time and what goes for what is decided in several_curses.cpp, for both kinds in
// one place; here is only the number for the shrines (at_once), the time and the friends.
//
// Two ways lead here. The state itself (OnState), and the click on the shrine (OnOperate) as a net: when a shrine started and the listener was not asked,
// After sets the time on the running state.
//
// Longer shrines: the same place, times 1.5 to 5. What a shrine gives stays as the game has it.
//
// Friends: when a shrine has started on a player, his friends near him (timed_states: the same ones as Enchant on Everyone) get the same state with the same numbers from
// us. The game works them out for him: a Combat Shrine gives everybody HIS chance to hit. The time is cut for each friend by his own "curse duration
// reduced by", unless "Always their full time" is on. Ours come with the origin Plugin, and only a shrine of the game itself is shared, so nothing goes round in a circle.
// The game fills the stamina when its own Stamina Shrine ends; for the one a friend has from us OnEnd and Fill do it.
// Shrines that give no state (health, mana, gems, portal ...) have nothing to share.
//
// Host only, no hook; a guest gets what the host has set, for his own shrines too. The timer of the Status HUD (UI Bundle) reads the end from the same state, so it is right by itself.
#include "qol.h"
#include "settings_model.h"
#include "timed_states.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/world.h>

namespace {

namespace Fight = D2RL::Combat;
namespace Life  = D2RL::Lifecycle;
namespace Tab   = D2RL::DataTables;
namespace Unt   = D2RL::Units;
namespace Wor   = D2RL::World;

constexpr const char*   Sect     = "shrines";
constexpr std::uint32_t Stamina    = 136; // row of states.txt
constexpr std::uint32_t StaminaNow = 10;  // stamina
constexpr std::uint32_t Shorter    = 109; // curse duration reduced by

const D2RL::PluginContext*    Ctx    = nullptr;
const D2RL::DataTableService* Tables = nullptr;
const D2RL::WorldService*     World  = nullptr;
std::string                   Status = "off: not started";
bool                          Ready  = false;
Fight::ListenerHandle         StateListener   = Fight::InvalidHandle;
Fight::ListenerHandle         EndListener     = Fight::InvalidHandle;
Wor::ListenerHandle           OperateListener = 0;

auto On() noexcept -> bool { return Ready && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }

// ---- shrines.txt ----------------------------------------------------------------------------------------------------------------------------
// the effect of a shrine = its column Code. State 128 is the first one here
constexpr std::array<int, 10> CodeOfState {6, 7, 10, 8, 9, 11, 12, 13, 14, 15};
constexpr std::array<int, 10> UsualFrames {2400, 2400, 3600, 3600, 3600, 3600, 2400, 2400, 4800, 3600};   // D2R 3.4, for a loader that can not read the columns

auto Column(const Tab::RowView& row, const char* name, int& out) -> bool {
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	if (Tables->getColumnInfo(Ctx, Tab::TableId::Shrines, name, &column) != Tab::Result::Success) return false;
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	if (Tables->readColumn(Ctx, &row, &column, &value) != Tab::Result::Success) return false;
	out = static_cast<int>(value.integer);
	return true;
}
auto ShrineRow(Tab::Bank bank, std::uint32_t index, int& code, int& frames) -> bool {
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	return Tables->getRow(Ctx, bank, Tab::TableId::Shrines, index, &row) == Tab::Result::Success && Column(row, "Code", code) && Column(row, "Duration in frames", frames);
}
// the time a shrine has without any cut; a mod may have changed it
auto FullFrames(std::uint32_t state) -> int {
	Unt::SessionInfo session {};
	if (!SkStates::Hosted(session)) return 0;
	const auto at = static_cast<std::size_t>(state - 128);
	int code = 0, frames = 0;
	for (std::uint32_t i = 0; ShrineRow(session.bank, i, code, frames); ++i) if (code == CodeOfState[at] && frames > 0) return frames;
	return code == 0 && frames == 0 ? UsualFrames[at] : 0;   // no row at all = not readable
}
auto StateOfCode(int code) -> std::uint32_t {   // 0 = this shrine gives no state
	const auto at = std::find(CodeOfState.begin(), CodeOfState.end(), code);
	return at != CodeOfState.end() ? 128 + static_cast<std::uint32_t>(at - CodeOfState.begin()) : 0;
}

// ---- the time -------------------------------------------------------------------------------------------------------------------------------

auto Times() noexcept -> float { return CfgBool(Sect, "longer", true) ? std::clamp(CfgFloat(Sect, "times", 2), 1.0f, 10.0f) : 1.0f; }
auto Wanted(std::uint32_t state, int was) -> int {
	const int full = CfgBool(Sect, "full_time", true) ? (std::max)(was, FullFrames(state)) : was;
	return static_cast<int>(std::lround(static_cast<float>(full) * Times()));
}
auto TimeText(std::uint32_t state, int was, int now) -> std::string {
	return "Shrines: " + SkStates::StateName(state) + " runs " + SkStates::Seconds(now) + (now > was ? ", the game gave " + SkStates::Seconds(was) : ", as the game gave it");
}

auto Shares() noexcept -> bool { return On() && CfgBool(Sect, "friends", true); }
// who gets a share: "players", "players_mercs" or "all" (summons too)
auto Who() -> std::string { return CfgText(Sect, "friends_who", "all"); }
auto Gets(const std::string& who, const SkStates::Friend& one) -> bool { return one.player || (one.merc && who != "players") || (who != "players" && who != "players_mercs"); }

struct Gift { bool open = false; std::uint32_t state = 0; Life::UnitIdentity to {}; int frames = 0; } Giving;   // game thread: a friend gets this one right now
struct Taken {
	Life::UnitIdentity player;
	std::uint32_t      state;
	bool               seen;         // OnState had it
	std::uint64_t      oldList = 0;  // the same shrine ran already, or what the game found on him
	int                oldFrames = 0;
};
std::vector<Taken> Open;   // game thread
std::uint64_t      OpenGame = 0;
void NewGame() {   // the loader throws AfterCall away when the game ends: what waited for it is of no use any more
	Unt::SessionInfo session {};
	if (!SkStates::Hosted(session) || session.generation == OpenGame) return;
	OpenGame = session.generation;
	Open.clear();
}

void After();
void __cdecl AfterCall(const D2RL::PluginContext*, void*) noexcept {
	try {
		After();
	} catch (...) {
	}
	Open.clear();
}

void __cdecl OnState(const D2RL::PluginContext*, Fight::TimedStateEvent* event, void*) noexcept {
	if (event == nullptr || !SkStates::IsShrine(event->stateId)) return;
	if (event->origin == Fight::Origin::Plugin && Giving.open && event->stateId == Giving.state && event->target.type == Giving.to.type && event->target.id == Giving.to.id) {
		Giving.open = false;
		if (CfgBool(Sect, "full_time", true)) event->duration = Giving.frames;   // the game has cut it by his own share
		return;
	}
	if (event->target.type != Life::UnitType::Player) return;
	if (event->origin == Fight::Origin::Plugin || event->action == Fight::StateAction::Reject || event->duration <= 0) return;
	try {
		NewGame();
		const std::uint64_t old = Fight::HasTimedStateEventField(event, Fight::TimedStateEventReplaceListFieldEnd) ? event->replaceList : 0;
		if (On()) {
			const int was = event->duration;
			event->duration = Wanted(event->stateId, was);
			for (auto& one : Open) {
				if (one.state != event->stateId || one.player.id != event->target.id) continue;
				one.seen    = true;
				one.oldList = old;
			}
			SkStates::Changed(TimeText(event->stateId, was, event->duration));
		}
		if (Shares()
			&& std::none_of(Open.begin(), Open.end(), [&](const Taken& one) { return one.state == event->stateId && one.player.id == event->target.id; })) {
			Open.push_back({event->target, event->stateId, true, old});   // it did not come from a click
			if (Threads->runOnGameThread(Ctx, AfterCall, nullptr) != D2RL::Threads::Result::Success) Open.pop_back();
		}
	} catch (...) {
	}
}

// a player is about to use an object
auto __cdecl OnOperate(const D2RL::PluginContext* context, const Wor::ObjectOperateEvent* event, Wor::OperationEdit*, void*) noexcept -> Wor::Result {
	Wor::ObjectInfo object {};
	object.structSize = Wor::ObjectInfoSize;
	if (event == nullptr || !On() || World->getObjectInfo(context, event->object, &object) != Wor::Result::Success || object.shrineType == Unt::InvalidUnitId || object.used) return Wor::Result::Success;
	try {
		Unt::SessionInfo session {};
		Unt::UnitInfo    player {};
		int              code = 0, frames = 0;
		if (!SkStates::Hosted(session) || !SkStates::Info(event->player, player)) return Wor::Result::Success;
		if (!ShrineRow(session.bank, object.shrineType, code, frames)) code = static_cast<int>(object.shrineType);   // in the game's own table both are the same number
		const auto state = StateOfCode(code);
		if (state == 0) return Wor::Result::Success;
		Taken taken {player.identity, state, false};
		for (const auto& list : SkStates::ListsOf(event->player)) {
			if (list.state != state) continue;
			taken.oldList   = list.id;
			taken.oldFrames = list.frames;
		}
		NewGame();
		Open.push_back(taken);
		if (Threads->runOnGameThread(context, AfterCall, nullptr) != D2RL::Threads::Result::Success) Open.pop_back();
	} catch (...) {
	}
	return Wor::Result::Success;
}

struct Copy { D2RL::UnitHandle player; std::uint64_t list; };
std::vector<Copy> Copies;   // game thread: Stamina Shrines that friends have from us

void __cdecl Fill(const D2RL::PluginContext* context, void*) noexcept {
	std::erase_if(Copies, [&](const Copy& one) {
		if (one.list != 0) return false;   // still runs
		D2RL::Stats::StatVitals vitals {};
		vitals.structSize = D2RL::Stats::StatVitalsSize;
		if (SkStates::Stats->readVitals(context, one.player, &vitals) == D2RL::Stats::Result::Success && vitals.stamina < vitals.maxStamina) {
			const auto done = SkStates::Stats->setStat(context, one.player, StaminaNow, 0, vitals.maxStamina);
			SkStates::Changed(done == D2RL::Stats::Result::Success ? "Shrines: Stamina Shrine is over, stamina filled" : "Shrines: Stamina Shrine is over, filling the stamina FAILED");
		}
		return true;
	});
}
void __cdecl OnEnd(const D2RL::PluginContext* context, const Fight::TimedStateEndEvent* event, void*) noexcept {
	if (event == nullptr) return;
	for (auto& one : Copies) {
		if (one.list != event->listId || one.player != event->unit) continue;
		one.list = 0;
		if (event->reason == Fight::TimedStateEndReason::UnitDied) one.player = D2RL::InvalidUnitHandle;
		(void)Threads->runOnGameThread(context, Fill, nullptr);
	}
}

void Remember(D2RL::UnitHandle player, std::uint64_t list) {
	std::erase_if(Copies, [](const Copy& one) { Unt::UnitInfo info {}; return !SkStates::Info(one.player, info); });   // of another game
	Copies.push_back({player, list});
}

// ---- friends --------------------------------------------------------------------------------------------------------------------------------

auto Give(D2RL::UnitHandle player, const SkStates::Friend& to, const SkStates::List& shrine, int frames) -> std::string {   // "" = he has it
	Unt::UnitInfo info {};
	if (!SkStates::Info(to.unit, info)) return "gone";
	Fight::TimedStateRequest request {};
	request.structSize = Fight::TimedStateRequestSize;
	request.unit       = to.unit;
	request.source     = player;
	request.stateId    = shrine.state;
	request.skillId    = shrine.skill;
	request.level      = shrine.level;
	request.duration   = frames;
	for (const auto& stat : shrine.stats) if (stat.value != 0 && request.statCount < Fight::MaxTimedStateStats) request.stats[request.statCount++] = {stat.statId, stat.layer, stat.value, 0};
	Fight::TimedStateResult result {};
	result.structSize = Fight::TimedStateResultSize;
	Giving = {true, shrine.state, info.identity, frames};
	const auto done = SkStates::Combat->applyTimedState(Ctx, &request, &result);
	Giving = {};
	if (done != Fight::Result::Success) return "result " + std::to_string(static_cast<unsigned>(done));
	if (result.action == Fight::StateAction::Reject || result.listId == 0) {
		int share = 0;
		return SkStates::Stats->readStat(Ctx, to.unit, Shorter, 0, D2RL::Stats::ValueKind::Effective, &share) == D2RL::Stats::Result::Success && share >= 100
			? "curse duration reduced by 100% or more, no shrine as in the game" : "refused";
	}
	if (to.player && shrine.state == Stamina) Remember(to.unit, result.listId);
	return "";
}
void Share(D2RL::UnitHandle player, std::uint32_t state, int now) {
	const auto lists  = SkStates::ListsOf(player);
	const auto shrine = std::find_if(lists.begin(), lists.end(), [&](const SkStates::List& it) { return it.state == state && it.frames != SkStates::NoEnd; });
	SkStates::Scene scene;
	if (shrine == lists.end() || !SkStates::Begin(player, scene)) return;
	SkStates::LookAround(scene, D2RL::InvalidUnitHandle);
	// his own share cuts it, not that of the one who used the shrine
	const int   full   = CfgBool(Sect, "full_time", true) ? 0 : FullFrames(state);
	const int   frames = full > 0 ? static_cast<int>(std::lround(static_cast<float>(full) * Times())) : now;
	const auto  sharers = Who();
	int         got    = 0;
	std::string who, failed;
	for (const auto& one : scene.friends) {
		if (one.unit == player || !Gets(sharers, one)) continue;
		if (const auto why = Give(player, one, *shrine, frames); why.empty()) {
			if (++got <= 8) who += (who.empty() ? "" : ", ") + one.who;
		} else failed += (failed.empty() ? "" : ", ") + one.who + " [" + why + "]";
	}
	if (got == 0 && failed.empty()) return;
	SkStates::Changed("Shrines: " + SkStates::StateName(state) + " for " + std::to_string(got) + (got == 1 ? " friend" : " friends") + " near you too" + (who.empty() ? "" : ": " + who)
		+ (got > 8 ? ", ..." : "") + (failed.empty() ? "" : "; not given: " + failed));
}

// the shrine has started
void After() {
	for (const auto& one : Open) {
		const auto unit  = SkStates::HandleOf(one.player);
		const auto lists = SkStates::ListsOf(unit);
		const auto list  = std::find_if(lists.begin(), lists.end(), [&](const SkStates::List& it) { return it.state == one.state && it.frames != SkStates::NoEnd; });
		if (list == lists.end() || (!one.seen && list->id == one.oldList && list->frames <= one.oldFrames)) {
			Ctx->LogInfo(("Shrines: " + SkStates::StateName(one.state) + " did not start.").c_str());
			continue;
		}
		int now = list->frames;
		if (!one.seen) {
			now = Wanted(one.state, list->frames);
			const auto done = SkStates::Combat->setTimedStateExpiry(Ctx, unit, list->id, static_cast<std::uint32_t>(now));
			SkStates::Changed(TimeText(one.state, list->frames, now) + ", set on the running state" + (done == Fight::Result::Success ? "" : ": FAILED, result " + std::to_string(static_cast<unsigned>(done))));
		}
		if (Shares()) Share(unit, one.state, now);
	}
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("In multiplayer the host needs these."),
		E("Shrines at the same time", Sect, "at_once", "all", {{"1", "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"}, {"all", "All"}}),
		X("One too many: the oldest goes. The same one again: new time."),
		X("A curse never ends a shrine. More than one shrine makes the"),
		X("game easier, 1 = as in the normal game."),
		B("Always their full time", Sect, "full_time", "true"),
		X("\"Curse duration reduced by\" (Fade, Cleansing, some items)"),
		X("does not make them shorter any more, as long as it is"),
		X("below 100%: from 100% on the game gives you no shrine."),
		X("The next two are more than comfort: they make the game"),
		X("easier."),
		B("Your shrines for friends near you", Sect, "friends", "true"),
		E("Shared with", Sect, "friends_who", "all", {{"players", "Allied players"}, {"players_mercs", "Allied players + mercs"}, {"all", "All friendly units"}}),
		X("All friendly units = summons too. 20 yards around you. Only"),
		X("shrines that last a while, not health, mana, gems ..."),
		B("Shrines last longer", Sect, "longer", "true"),
		E("How long", Sect, "times", "2", {{"1.5", "1.5 times"}, {"2", "2 times"}, {"3", "3 times"}, {"4", "4 times"}, {"5", "5 times"}}),
	};
}
auto Note() -> const char* { return Ready ? nullptr : "Does not work with this D2RLoader version"; }

}  // namespace

auto SkStates::ShrinesAtOnce() noexcept -> std::size_t {
	try {
		return On() ? MostOf(Sect, "at_once", "all") : 0;
	} catch (...) {
		return 0;
	}
}

void ShrinesSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Shrines",
		.desc = "Several at once, full time, for friends",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto ShrinesStatus() -> std::string {
	if (!Ready) return "Shrines: " + Status;
	if (!On()) return "Shrines: off";
	std::string text = "Shrines: on, ";
	if (!SkStates::DecidesBeside()) text += "one at a time (the loader refused the listener)";
	else if (const auto most = SkStates::ShrinesAtOnce(); most >= SkStates::All) text += "all at the same time";
	else text += "at most " + std::to_string(most) + " at the same time";
	if (CfgBool(Sect, "full_time", true)) text += ", full time";
	if (Times() != 1.0f) {
		char times[16];
		std::snprintf(times, sizeof(times), ", %g times", static_cast<double>(Times()));
		text += times;
	}
	if (Shares()) text += Who() == "players" ? ", for allied players near you too" : Who() == "players_mercs" ? ", for allied players and mercenaries near you too" : ", for all friendly units near you too";
	return text;
}

auto ShrinesInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (!SkStates::Init(context) || context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
		|| context->QueryService(&World) != D2RL::ServiceQueryResult::Success || !D2RL::HasWorldServiceField(World, D2RL::WorldServiceRegisterObjectOperateListenerFieldEnd)) {
		Status = "off: needs D2RLoader 1.4.2 or newer";
		return false;
	}
	Fight::TimedStateListener state {};
	state.structSize = Fight::TimedStateListenerSize;
	state.flags      = Fight::ListenerSelectCurse;
	state.stateId    = Fight::AnyState;
	state.callback   = OnState;
	Fight::TimedStateEndListener end {};
	end.structSize = Fight::TimedStateEndListenerSize;
	end.stateId    = Stamina;
	end.callback   = OnEnd;
	Wor::ObjectOperateListenerRegistration operate {};
	operate.structSize = Wor::ObjectOperateListenerRegistrationSize;
	operate.callback   = OnOperate;
	if (SkStates::Combat->registerTimedStateListener(context, &state, &StateListener) != Fight::Result::Success
		|| SkStates::Combat->registerTimedStateEndListener(context, &end, &EndListener) != Fight::Result::Success
		|| World->registerObjectOperateListener(context, &operate, &OperateListener) != Wor::Result::Success) {
		Status = "off: the loader refused the listener";
		ShrinesUnload();
		return false;
	}
	SkStates::AddStatus(ShrinesStatus);
	Ready = true;
	return true;
}

void ShrinesUnload() noexcept {
	Ready = false;
	if (StateListener != Fight::InvalidHandle) (void)SkStates::Combat->unregisterListener(Ctx, StateListener);
	if (EndListener != Fight::InvalidHandle) (void)SkStates::Combat->unregisterListener(Ctx, EndListener);
	if (OperateListener != 0) (void)World->unregisterListener(Ctx, OperateListener);
	StateListener   = EndListener = Fight::InvalidHandle;
	OperateListener = 0;
}
