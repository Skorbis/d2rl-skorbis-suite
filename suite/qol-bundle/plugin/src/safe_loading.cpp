// Skorbis QoL Bundle - Safe after Loading ([safe_loading], on at first): after a loading screen nobody hurts you until you act.
//
// It starts when a player joins the game and when he arrives through a waypoint, a portal, stairs or a door (OnEntry). Every other way into an area with a loading screen
// (a ride with an NPC) shows as a jump: another area and far away within one frame (OnFrame). Walking over the border of two areas is none, a Teleport reaches less far.
// It ends with his first command to attack, cast, change a skill, or use an item or an object (OnCommand), or when he walks, or after 60 seconds of the game (OnFrame; the game's pause does not count).
// A command to walk is no proof: the game sends some by itself, half a second after a door he clicked and when he dodges. So the player at this PC must have a button, a key or
// the stick in use as well (player_input.h). Of the other players in a multiplayer game nothing is known, their commands to walk count after the first second.
// While it runs: no hit takes life or has any effect, no poison, burn or open wound ticks, and no curse, poison, cold or slow is put on him. His mercenaries and summons
// have the same, each of them until it hits something. In a multiplayer game the loader does not say whose mercenary (or Iron Golem) it is, so there they are left out.
// Host only, no hook.
#include "player_input.h"
#include "qol.h"
#include "settings_model.h"
#include "timed_states.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/world.h>

namespace {

namespace Cmd   = D2RL::ClientCommands;
namespace Fight = D2RL::Combat;
namespace Life  = D2RL::Lifecycle;
namespace Net   = D2RL::Network;
namespace Unt   = D2RL::Units;
namespace Wor   = D2RL::World;

constexpr const char* Sect    = "safe_loading";
constexpr int         Longest = 60 * 25;   // frames
constexpr int         Travel  = 10 * 25;   // a way that somebody stopped is forgotten after this
constexpr int         Settle  = 10;        // commands from before the arrival may still come in for this long,
constexpr int         Walking = 25;        // those to walk even longer
constexpr double      Jump    = 100;       // subtiles

const D2RL::PluginContext* Ctx = nullptr;
std::string                Status = "off: not started";
bool                       Ready  = false;
bool                       KnowsInput = false;

auto On() noexcept -> bool { return Ready && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }

// ---- who is safe (game thread) --------------------------------------------------------------------------------------------------------------

struct Guard {
	bool          here  = false;   // false = on the way to an area
	std::uint32_t level = 0;       // where to
	int           left  = 0;       // frames
	int           hits = 0, ticks = 0, states = 0;   // what was stopped
	std::uint32_t early = 0;       // a command of the first frames, see Settle
	std::uint64_t at    = 0;       // the arrival, NowMs()
	int           walks = 0;       // commands to walk that were not his
	std::set<D2RL::UnitHandle> fought {};   // his mercenaries and summons that hit something: not safe any more
};
std::map<D2RL::UnitHandle, Guard> Guards;   // by player
struct Place { std::uint32_t level, x, y; };
std::map<D2RL::UnitHandle, Place> Places;   // by player, one frame ago
std::uint64_t                     Game = 0;

void NewGame(std::uint64_t game) {
	if (game == Game) return;
	Guards.clear();
	Places.clear();
	Game = game;
}
auto Where(D2RL::UnitHandle player) -> std::uint32_t {
	Unt::UnitInfo info {};
	return SkStates::Info(player, info) ? info.levelId : 0;
}
void Start(D2RL::UnitHandle player, Guard& guard) {
	guard       = {};
	guard.here  = true;
	guard.level = Where(player);
	guard.left  = Longest;
	guard.at    = NowMs();
	SkStates::Changed("Safe after Loading: a player is safe in area " + std::to_string(guard.level) + " until the first act, at most 60 s");
}
void End(D2RL::UnitHandle player, const std::string& why) {
	const auto it = Guards.find(player);
	if (it == Guards.end()) return;
	const Guard guard = it->second;
	Guards.erase(it);
	if (guard.here) {
		SkStates::Changed("Safe after Loading: over after " + SkStates::Seconds(Longest - guard.left) + ", " + why + ". Stopped: " + std::to_string(guard.hits) + " hits, "
			+ std::to_string(guard.ticks) + " ticks of poison or fire, " + std::to_string(guard.states) + " curses and other states. Mercenaries and summons that fought: " + std::to_string(guard.fought.size())
			+ ". Walk commands that were not the player's: " + std::to_string(guard.walks));
	}
}
// the guard of a unit: a player's own, or that of the player behind a mercenary or a summon
auto GuardOf(D2RL::UnitHandle unit) -> Guard* {
	if (Guards.empty() || !On()) return nullptr;
	auto it = Guards.find(unit);
	if (it == Guards.end()) it = Guards.find(SkStates::PlayerBehind(unit));
	if (it == Guards.end() || it->second.fought.contains(unit)) return nullptr;
	if (!it->second.here) {
		if (Where(it->first) != it->second.level) return nullptr;
		Start(it->first, it->second);   // he arrived this moment
	}
	return &it->second;
}

// ---- start and end --------------------------------------------------------------------------------------------------------------------------

void __cdecl OnPlayer(const D2RL::PluginContext*, const Life::HostPlayerEvent* event, void*) noexcept {
	if (event == nullptr) return;
	try {
		NewGame(event->generation);
		if (event->kind == Life::HostEventKind::PlayerLeaving) {
			Guards.erase(event->unit);
			Places.erase(event->unit);
		} else if (On() && event->unit != D2RL::InvalidUnitHandle) Start(event->unit, Guards[event->unit]);
	} catch (...) {
	}
}

auto __cdecl OnEntry(const D2RL::PluginContext*, const Wor::LevelEntryEvent* event, Wor::LevelEntryDecision* decision, void*) noexcept -> Wor::Result {
	if (event == nullptr || decision == nullptr || decision->action != Wor::LevelEntryAction::Native || !On()) return Wor::Result::Success;
	try {
		Guard way;
		way.level = event->toLevel;
		way.left  = Travel;
		Guards[event->player] = way;
	} catch (...) {
	}
	return Wor::Result::Success;
}

constexpr auto Acts = Cmd::MakeOpcodeMask(Cmd::WalkXYOpcode, Cmd::WalkIdOpcode, Cmd::RunXYOpcode, Cmd::RunIdOpcode, Cmd::MoveInDirectionOpcode,
	Cmd::LeftSkillXYOpcode, Cmd::LeftStartSkillIdOpcode, Cmd::LeftStartSkillIdShiftOpcode, Cmd::LeftPathSkillXYOpcode, Cmd::LeftPathSkillIdOpcode, Cmd::LeftPathSkillIdShiftOpcode,
	Cmd::RightSkillXYOpcode, Cmd::RightStartSkillIdOpcode, Cmd::RightStartSkillIdShiftOpcode, Cmd::RightPathSkillXYOpcode, Cmd::RightPathSkillIdOpcode, Cmd::RightPathSkillIdShiftOpcode,
	Cmd::AttackSkillXYOpcode, Cmd::AttackSkillIdOpcode, Cmd::AttackSkillIdShiftOpcode, Cmd::UseItemOpcode, Cmd::OperateItemOpcode,
	Cmd::SetSkillOpcode, Cmd::OperateObjectOpcode);
auto Walk(std::uint32_t opcode) noexcept -> bool { return opcode <= Cmd::RunIdOpcode || opcode == Cmd::MoveInDirectionOpcode; }
auto ActName(std::uint32_t opcode, const std::string& with = "") -> std::string {
	const char* const what = opcode == Cmd::UseItemOpcode || opcode == Cmd::OperateItemOpcode ? "used an item" : opcode == Cmd::SetSkillOpcode ? "changed a skill"
		: opcode == Cmd::OperateObjectOpcode ? "used an object" : Walk(opcode) ? "moved" : "attacked or cast";
	return what + std::string(" (command ") + std::to_string(opcode) + (with.empty() ? "" : ", " + with) + ")";
}
// the first frames are over: does he still do what a command of theirs told him? One from before the arrival has come to nothing
auto Busy(D2RL::UnitHandle player) -> bool {
	constexpr std::uint32_t Still[] = {0, 1, 2, 3, 4, 5, 6, 9, 17, 19};   // modes of a player: dying, standing, walking, running, hit, standing and walking in town, blocking, dead, thrown back
	Unt::UnitInfo info {};
	return SkStates::Info(player, info) && std::find(std::begin(Still), std::end(Still), info.mode) == std::end(Still);
}
auto __cdecl OnPlace(const D2RL::PluginContext*, const Unt::PlayerInfo* info, void*) noexcept -> Unt::Visit {
	try {
		Unt::UnitInfo now {};
		if ((info->flags & Unt::PlayerHasUnit) == 0 || !SkStates::Info(info->unit, now) || now.levelId == 0) return Unt::Visit::Continue;
		const auto old = Places.find(info->unit);
		if (old != Places.end() && old->second.level != now.levelId
			&& std::hypot(static_cast<double>(now.x) - old->second.x, static_cast<double>(now.y) - old->second.y) > Jump) {
			auto& guard = Guards[info->unit];
			if (!guard.here || guard.level != now.levelId) Start(info->unit, guard);
		}
		Places[info->unit] = {now.levelId, now.x, now.y};
	} catch (...) {
	}
	return Unt::Visit::Continue;
}
void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Threads::HostFrameEvent* event, void*) noexcept {
	if (event == nullptr) return;
	try {
		NewGame(event->generation);
		if (On()) (void)SkStates::Units->forEachPlayer(context, OnPlace, nullptr, nullptr);
		else Places.clear();
		if (Guards.empty()) return;
		PlayerInputLook();
		std::vector<std::pair<D2RL::UnitHandle, std::string>> over;
		for (auto& [player, guard] : Guards) {
			if (!guard.here && Where(player) == guard.level) Start(player, guard);
			guard.left -= static_cast<int>(event->framesSinceLast);
			const bool settled = guard.here && guard.early != 0 && Longest - guard.left > Settle;
			if (guard.left <= 0 || !On()) over.emplace_back(player, On() ? "the time is up" : "switched off");
			else if (settled && Busy(player)) over.emplace_back(player, ActName(guard.early) + " at once");
			if (settled) guard.early = 0;
		}
		for (const auto& [player, why] : over) End(player, why);
	} catch (...) {
	}
}

void __cdecl OnCommand(const D2RL::PluginContext* context, const Net::ClientCommandEvent* event, void*) noexcept {
	if (Guards.empty() || event == nullptr || !Net::HasClientCommandEventField(event, offsetof(Net::ClientCommandEvent, player) + sizeof(D2RL::PlayerHandle))) return;
	try {
		D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
		if (SkStates::Units->handleFromPlayer(context, event->player, &player) != Unt::Result::Success) return;
		const auto it = Guards.find(player);
		if (it == Guards.end() || !it->second.here) return;
		const int since = Longest - it->second.left;
		if (Walk(event->opcode)) {
			D2RL::UnitHandle local = D2RL::InvalidUnitHandle;
			if (KnowsInput && SkStates::Units->getLocalPlayer(context, &local) == Unt::Result::Success && local == player) {
				if (const auto with = PlayerInputNow(it->second.at); !with.empty()) End(player, ActName(event->opcode, with));
				else ++it->second.walks;
			} else if (since > Walking) {
				End(player, ActName(event->opcode));
			}
			return;
		}
		if (since > Settle) End(player, ActName(event->opcode));
		else it->second.early = event->opcode;
	} catch (...) {
	}
}

// ---- what is stopped ------------------------------------------------------------------------------------------------------------------------

// a mercenary or a summon hit something: it is not safe any more
void Fought(const Fight::HitIdentity& hit) {
	Unt::UnitInfo info {};
	auto          unit = hit.attacker;
	if (SkStates::Info(unit, info) && info.identity.type == Life::UnitType::Missile) unit = info.owner != D2RL::InvalidUnitHandle ? info.owner : hit.source;
	if (!SkStates::IsHelper(unit)) return;
	if (const auto it = Guards.find(SkStates::PlayerBehind(unit)); it != Guards.end() && it->second.here) it->second.fought.insert(unit);
}
void __cdecl OnHit(const D2RL::PluginContext*, Fight::HitEvent* event, void*) noexcept {
	if (Guards.empty() || event == nullptr || event->action != Fight::HitAction::Native) return;
	try {
		if (Guard* const guard = GuardOf(event->hit.target); guard != nullptr) {
			event->action = Fight::HitAction::Cancel;
			++guard->hits;
		} else {
			Fought(event->hit);
		}
	} catch (...) {
	}
}
void __cdecl OnCrushing(const D2RL::PluginContext*, Fight::CrushingBlowEvent* event, void*) noexcept {
	if (Guards.empty() || event == nullptr || event->damage <= 0) return;
	try {
		if (GuardOf(SkStates::HandleOf(event->target)) != nullptr) event->damage = 0;   // the hit itself is counted in OnHit
	} catch (...) {
	}
}
void __cdecl OnTick(const D2RL::PluginContext*, Fight::LifeTickEvent* event, void*) noexcept {
	if (Guards.empty() || event == nullptr || event->action != Fight::LifeTickAction::Native || event->amount <= 0) return;
	try {
		if (Guard* const guard = GuardOf(event->unit); guard != nullptr) {
			event->action = Fight::LifeTickAction::Skip;
			++guard->ticks;
		}
	} catch (...) {
	}
}
// no shrine, nothing from himself or from his side
auto Harmful(const Fight::TimedStateEvent& event) noexcept -> bool {
	switch (event.origin) {
		case Fight::Origin::ItemOpenWounds:
		case Fight::Origin::ItemSlow:
		case Fight::Origin::Burn:
		case Fight::Origin::Poison:
		case Fight::Origin::Chill:
		case Fight::Origin::Freeze: return true;
		case Fight::Origin::Native: return event.isCurse != 0 && !SkStates::IsShrine(event.stateId) && event.sourceRootOwner.type == Life::UnitType::Monster;
		default: return false;
	}
}
void __cdecl OnState(const D2RL::PluginContext*, Fight::TimedStateEvent* event, void*) noexcept {
	if (Guards.empty() || event == nullptr || event->action == Fight::StateAction::Reject || !Fight::HasTimedStateEventField(event, Fight::TimedStateEventReplaceCurseListFieldEnd) || !Harmful(*event)) return;
	try {
		if (Guard* const guard = GuardOf(SkStates::HandleOf(event->target)); guard != nullptr) {
			event->action = Fight::StateAction::Reject;
			++guard->states;
		}
	} catch (...) {
	}
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("After a loading screen you take no damage and no curses"),
		X("until you move, attack, cast, change a skill or use"),
		X("something, 60 seconds at most."),
		X("Entering the game, waypoint, portal, stairs and doors."),
		X("Your mercenaries and summons are safe too, each until it"),
		X("hits something (in multiplayer only summons)."),
		X("This makes the game easier, it is more than comfort."),
		X("In multiplayer the host needs this."),
	};
}
auto Note() -> const char* { return Ready ? nullptr : "Does not work with this D2RLoader version"; }

}  // namespace

void SafeLoadingSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Safe after Loading",
		.desc = "No damage after loading until you act",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto SafeLoadingStatus() -> std::string { return "Safe after Loading: " + (!Ready ? Status : std::string(On() ? "on" : "off")); }

namespace {
// skstates, game thread: who is safe now
auto StatusNow() -> std::string {
	std::string line = SafeLoadingStatus();
	for (const auto& [player, guard] : Guards) line += guard.here ? ", a player is safe for " + SkStates::Seconds(guard.left) + " more" : ", a player is on his way to area " + std::to_string(guard.level);
	return line;
}
}  // namespace

auto SafeLoadingInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::NetworkService*   network   = nullptr;
	const D2RL::WorldService*     world     = nullptr;
	using Query = D2RL::ServiceQueryResult;
	if (!SkStates::Init(context) || context->QueryService(&lifecycle) != Query::Success || !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRegisterHostPlayerListenerFieldEnd)
		|| context->QueryService(&network) != Query::Success || !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceUnobserveClientCommandsFieldEnd)
		|| context->QueryService(&world) != Query::Success || !D2RL::HasWorldServiceField(world, D2RL::WorldServiceUnregisterListenerFieldEnd)
		|| !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd)) {
		Status = "off: needs D2RLoader 1.4.2 or newer";
		return false;
	}
	// The loader takes all of them away again when the plugin unloads
	Life::HostPlayerListener player {};
	player.structSize = Life::HostPlayerListenerSize;
	player.events     = Life::HostEventBit(Life::HostEventKind::PlayerJoined) | Life::HostEventBit(Life::HostEventKind::PlayerLeaving);
	player.callback   = OnPlayer;
	Wor::LevelEntryListenerRegistration entry {};
	entry.structSize = Wor::LevelEntryListenerRegistrationSize;
	entry.priority   = -100;   // after a listener that may stop the way
	entry.callback   = OnEntry;
	D2RL::Threads::HostFrameCallbackRegistration frame {};
	frame.structSize  = D2RL::Threads::HostFrameCallbackRegistrationSize;
	frame.everyFrames = 1;
	frame.callback    = OnFrame;
	Net::ClientCommandObserverRegistration command {};
	command.structSize = Net::ClientCommandObserverRegistrationSize;
	command.opcodes    = Acts;
	command.callback   = OnCommand;
	Fight::HitListener hit {};
	hit.structSize = Fight::HitListenerSize;
	hit.callback   = OnHit;
	Fight::CrushingBlowListener crushing {};
	crushing.structSize = Fight::CrushingBlowListenerSize;
	crushing.callback   = OnCrushing;
	Fight::LifeTickListener tick {};
	tick.structSize = Fight::LifeTickListenerSize;
	tick.callback   = OnTick;
	Fight::TimedStateListener state {};
	state.structSize = Fight::TimedStateListenerSize;
	state.flags      = Fight::ListenerIncludeCold;
	state.stateId    = Fight::AnyState;
	state.callback   = OnState;
	Life::ListenerHandle             playerHandle  = 0;
	Wor::ListenerHandle              entryHandle   = 0;
	D2RL::Threads::CallbackHandle    frameHandle   = 0;
	Net::ClientCommandObserverHandle commandHandle = 0;
	std::array<Fight::ListenerHandle, 4> fight {};
	if (lifecycle->registerHostPlayerListener(context, &player, &playerHandle) != Life::Result::Success || world->registerLevelEntryListener(context, &entry, &entryHandle) != Wor::Result::Success
		|| Threads->registerHostFrameCallback(context, &frame, &frameHandle) != D2RL::Threads::Result::Success
		|| network->observeClientCommands(context, &command, &commandHandle) != Net::Result::Success
		|| SkStates::Combat->registerHitListener(context, &hit, &fight[0]) != Fight::Result::Success || SkStates::Combat->registerCrushingBlowListener(context, &crushing, &fight[1]) != Fight::Result::Success
		|| SkStates::Combat->registerLifeTickListener(context, &tick, &fight[2]) != Fight::Result::Success || SkStates::Combat->registerTimedStateListener(context, &state, &fight[3]) != Fight::Result::Success) {
		Status = "off: the loader refused a listener";   // Ready stays false: those that are in do nothing
		return false;
	}
	KnowsInput = PlayerInputInit(context);
	if (!KnowsInput) context->LogInfo("Safe after Loading: this loader does not tell what the player presses, every command to walk counts.");
	SkStates::AddStatus(StatusNow);
	Ready = true;
	return true;
}

void SafeLoadingUnload() noexcept {
	Ready = false;
	PlayerInputUnload();
}
