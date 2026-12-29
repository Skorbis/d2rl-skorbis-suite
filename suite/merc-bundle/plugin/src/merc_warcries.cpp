// Skorbis Merc Bundle - the Act 5 mercenary with the war cries (option "Reworked mercenaries"): Battle Orders, Battle Cry, War Cry and Whirlwind.
// Battle Cry and War Cry are the game's own choice. The other two need help:
// - Battle Orders (and Shout, the one who throws): the game's AI casts it only when his own has run out. Here he shouts as soon as he or the
//   player has none.
// - Whirlwind: the game lets a mercenary choose a skill only when he stands next to his target, and then there is no way to spin along: it
//   turns into a normal blow. So he starts it here, with a point behind the enemies. The data mod gives him the move of one of the Ancients.
//   The dust around him is a state, the game takes it off at the end of the way. When he is cut short (a town portal in the middle of it) it
//   stays for ever (seen), so here it goes as soon as he does something else.
// Idea of the Whirlwind at a distance: Project Diablo 2, seen in synpoox's pd2-resurrected (see CREDITS.md). Our own code.
// No hook. One function of the game is called; without D2RLoader 1.4.2 or with another game build he has the game's own choice only.

#include "merc.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/game_functions.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/stats.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>

namespace {

namespace Unt = D2RL::Units;

constexpr std::uint32_t WhirlwindSkill = 151;   // skills.txt row
struct Cry { std::uint32_t skill, state; };                        // rows of skills.txt and states.txt
constexpr Cry           Cries[] = {{149, 32}, {138, 26}};          // Battle Orders, Shout
constexpr std::uint32_t WhirlState = 174;                          // row of states.txt
constexpr std::uint8_t  AttackMode = 4, SequenceMode = 14;
// in subtiles
constexpr int           OrdersReach = 12;   // he shouts only with the player this near
constexpr int           WhirlMost   = 10;   // enemies at this distance or nearer count
constexpr int           WhirlWay    = 10;   // how far he spins
constexpr int           Leash       = 14;   // not further from the player
constexpr std::uint32_t WhirlRest   = 50, OrdersRest = 50;   // frames from one to the next (25 a second)

const D2RL::SkillService* Skills = nullptr;
const D2RL::StatService*  Stats  = nullptr;
const D2RL::CombatService* Combat = nullptr;
bool                      Works  = false;
std::atomic_uint          Whirls {0}, Shouts {0}, Dust {0};

struct Turn { std::uint32_t whirl = 0, shout = 0; };   // game thread: not before this frame
std::map<D2RL::UnitHandle, Turn> Next;
std::uint64_t                    Game = 0;

struct Spot { int x = 0, y = 0; };
auto Apart(Spot a, Spot b) -> int { return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)); }
auto Place(const Unt::UnitInfo& unit) -> Spot { return {static_cast<int>(unit.x), static_cast<int>(unit.y)}; }

auto Info(const D2RL::PluginContext* context, D2RL::UnitHandle unit, Unt::UnitInfo& out) -> bool {
	out = {};
	out.structSize = Unt::UnitInfoSize;
	return Units->getUnitInfo(context, unit, &out) == Unt::Result::Success;
}

// The game's own "a monster uses a skill". The loader has a call for it too, but that one picks the cast mode, and the Act 5 mercenary has no
// such move: he would stand there for ever (seen). Here the mode is ours to say. false = not called
constexpr std::uint64_t UseSkillRva = 0x4A7BC0;   // game build 3.4.95032
constexpr unsigned char UseSkillBytes[] = {0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x41};
using UseSkillFn = std::int64_t(__fastcall*)(D2RL::Native::Game* game, D2RL::Native::Unit* unit, std::uint8_t mode, std::int32_t skill, D2RL::Native::Unit* target, std::int32_t x, std::int32_t y, std::uint8_t);
struct Use { std::uint8_t mode = 0; std::uint32_t skill = 0; Spot at; bool self = false, called = false; };
auto UseSkill(const D2RL::PluginContext* context, D2RL::UnitHandle unit, std::uint8_t mode, std::uint32_t skill, Spot at, bool self) -> bool {
	Use use {mode, skill, at, self};
	const auto call = [](const D2RL::PluginContext* ctx, D2RL::Native::Game* game, D2RL::Native::Unit* monster, void* to) noexcept {
		auto& u = *static_cast<Use*>(to);
		if (game == nullptr || monster == nullptr) return;
		u.called = true;
		(void)reinterpret_cast<UseSkillFn>(ctx->exeBase + UseSkillRva)(game, monster, u.mode, static_cast<std::int32_t>(u.skill), u.self ? monster : nullptr, u.at.x, u.at.y, 0);
	};
	return Units->withNativeUnit(context, unit, call, &use) == Unt::Result::Success && use.called;
}

auto HasSkill(const D2RL::PluginContext* context, D2RL::UnitHandle unit, std::uint32_t skill) -> bool {
	std::int32_t level = 0;
	return Skills->getSkillLevel(context, unit, skill, D2RL::InvalidUnitHandle, D2RL::Skills::LevelKind::Effective, &level) == Unt::Result::Success && level > 0;
}

// Battle Orders or Shout as soon as he or the player has none
auto Shout(const D2RL::PluginContext* context, D2RL::UnitHandle merc, D2RL::UnitHandle player, Spot here, Spot home) -> bool {
	if (Apart(here, home) > OrdersReach) return false;
	for (const Cry cry : Cries) {
		if (!HasSkill(context, merc, cry.skill)) continue;
		bool his = false, yours = false;
		if (Stats->hasState(context, merc, cry.state, &his) != D2RL::Stats::Result::Success || Stats->hasState(context, player, cry.state, &yours) != D2RL::Stats::Result::Success || (his && yours)) continue;
		if (!UseSkill(context, merc, AttackMode, cry.skill, {}, true)) continue;
		Shouts += 1;
		return true;
	}
	return false;
}

// A state without an end can not be ended by a plugin, one with a time can end by itself: the same state once more, for a moment
void EndDust(const D2RL::PluginContext* context, D2RL::UnitHandle merc, const Unt::UnitInfo& him) {
	bool has = false;
	if (Combat == nullptr || him.mode == SequenceMode || (him.flags & Unt::UnitDeadOrDying) != 0
		|| Stats->hasState(context, merc, WhirlState, &has) != D2RL::Stats::Result::Success || !has) return;
	D2RL::Stats::StatListInfo list {};
	list.structSize = D2RL::Stats::StatListInfoSize;
	if (Stats->getStateInfo(context, merc, WhirlState, &list) == D2RL::Stats::Result::Success && (list.flags & D2RL::Stats::ListTimed) != 0) return;   // on its way out
	D2RL::Combat::TimedStateRequest request {};
	request.structSize = D2RL::Combat::TimedStateRequestSize;
	request.unit       = merc;
	request.source     = merc;
	request.stateId    = WhirlState;
	request.level      = 1;
	request.duration   = 3;
	D2RL::Combat::TimedStateResult result {};
	result.structSize = D2RL::Combat::TimedStateResultSize;
	if (Combat->applyTimedState(context, &request, &result) == D2RL::Combat::Result::Success) Dust += 1;
}

// 16 ways to go, the one with most enemies beside it
auto Whirl(const D2RL::PluginContext* context, D2RL::UnitHandle merc, const Unt::UnitInfo& him, Spot here, Spot home) -> bool {
	if (!HasSkill(context, merc, WhirlwindSkill)) return false;
	const auto enemies = Enemies(context, merc, him, WhirlMost);
	Spot best = here;
	int  most = 0;
	for (int dx = -2; dx <= 2; ++dx) {
		for (int dy = -2; dy <= 2; ++dy) {
			if (std::max(std::abs(dx), std::abs(dy)) != 2) continue;
			const Spot there {here.x + dx * WhirlWay / 2, here.y + dy * WhirlWay / 2};
			if (Apart(there, home) > Leash) continue;
			const double length = std::sqrt(static_cast<double>(dx * dx + dy * dy));
			int          beside = 0;
			for (const auto& one : enemies) {
				const double x = static_cast<double>(one.info.x) - here.x, y = static_cast<double>(one.info.y) - here.y, ahead = (x * dx + y * dy) / length;
				beside += ahead > -1 && ahead < WhirlWay + 2 && std::abs(x * dy - y * dx) / length <= 2.5 ? 1 : 0;
			}
			if (beside > most) {
				most = beside;
				best = there;
			}
		}
	}
	if (most == 0 || !UseSkill(context, merc, SequenceMode, WhirlwindSkill, best, false)) return false;
	Whirls += 1;
	return true;
}

}  // namespace

auto MercWarcries(const D2RL::PluginContext* context, const D2RL::GameFunctions::MonsterAiCall& call) -> bool {
	if (!Works || !CfgBool("bundle", "enabled", true)) return false;
	Unt::MonsterInfo merc {};
	merc.structSize = Unt::MonsterInfoSize;
	if (Units->getMonsterInfo(context, call.monster, &merc) != Unt::Result::Success || merc.hirelingAct != 5) return false;
	Unt::SessionInfo session {};
	session.structSize = Unt::SessionInfoSize;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	Unt::UnitInfo    him {}, you {};
	if (Info(context, call.monster, him)) EndDust(context, call.monster, him);   // in town too
	if (Units->getSessionInfo(context, &session) != Unt::Result::Success || !AloneInGame(context) || Units->getLocalPlayer(context, &player) != Unt::Result::Success
		|| !Info(context, call.monster, him) || !Info(context, player, you) || ((him.flags | you.flags) & (Unt::UnitDeadOrDying | Unt::UnitInTown)) != 0) return false;
	if (session.generation != Game) {
		Game = session.generation;
		Next.clear();
	}
	auto& next = Next[call.monster];
	if (session.frame >= next.shout && Shout(context, call.monster, player, Place(him), Place(you))) {
		next.shout = session.frame + OrdersRest;
		return true;
	}
	if (session.frame >= next.whirl && Whirl(context, call.monster, him, Place(him), Place(you))) {
		next.whirl = session.frame + WhirlRest;
		return true;
	}
	return false;
}

void MercWarcriesInit(const D2RL::PluginContext* context) noexcept {
	if (Units == nullptr || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceForEachUnitFieldEnd) || context->QueryService(&Skills) != D2RL::ServiceQueryResult::Success
		|| context->QueryService(&Stats) != D2RL::ServiceQueryResult::Success) return;
	if (!D2RL::HasStatServiceField(Stats, D2RL::StatServiceGetStateInfoFieldEnd) || context->QueryService(&Combat) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasCombatServiceField(Combat, D2RL::CombatServiceApplyTimedStateFieldEnd)) Combat = nullptr;
	Works = SkCall::May(context, UseSkillRva, UseSkillBytes);
}

auto MercWarcriesStatus() -> std::string {
	if (MercSkillsOff(Rework::Act5)) return "War cries (Act 5): none in the game's tables";
	if (!Works) return "War cries (Act 5): the game's own choice, no Whirlwind (this D2RLoader or game build can not do more)";
	return "War cries (Act 5): Battle Orders and Shout at once (" + std::to_string(Shouts.load()) + "), Whirlwind through the enemies (" + std::to_string(Whirls.load()) + ", left-over dust taken off " + std::to_string(Dust.load()) + ")";
}
