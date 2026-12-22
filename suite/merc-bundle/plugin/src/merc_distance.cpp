// Skorbis Merc Bundle - the casters keep their distance. The game's own rule for a mercenary who fights from afar is weak: only with an enemy
// 3 steps away, only every second time, and then 4 steps. So he stands in the middle of the monsters. Here he looks for a better place as
// soon as one comes close: away from all of them, but still near the player. Then he casts for a while before he moves again.
// No hook: the loader lets a plugin run before a monster's own AI and ask for a move. Needs D2RLoader 1.4.2 or newer.
// The Act 5 ones with the war cries (merc_warcries.cpp) and with the throwing axes (merc_weapons.cpp) get their turn here too: a plugin can wrap an AI only once.

#include "merc.h"

#include <D2RLPlugin/game_functions.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace {

namespace Ai  = D2RL::GameFunctions;
namespace Unt = D2RL::Units;

constexpr std::uint32_t HireableAi = 61;   // monai.txt row "Hireable", every mercenary of the game
// all in subtiles
constexpr int           TooClose   = 6;    // an enemy at this distance or nearer: look for a better place
constexpr int           LookAround = 20;
constexpr int           StepLong = 9, StepShort = 5;
constexpr int           Gain       = 3;    // the new place must be so much better, or he stays and casts
constexpr int           Leash      = 14;   // not further from the player; the game calls him back at 16
constexpr std::uint32_t Rest       = 45;   // frames from one move to the next (25 a second)

const D2RL::GameFunctionService* Functions = nullptr;
bool                             Works     = false;
std::atomic_uint                 Moves {0};

std::map<D2RL::UnitHandle, std::uint32_t> Next;   // game thread: not before this frame
std::uint64_t                             Game = 0;

auto Wanted(std::uint32_t act) -> bool {
	if (!CfgBool("bundle", "enabled", true) || !CfgBool("keep_distance", "enabled", true)) return false;
	return act == 4 || ((act == 1 || act == 3) && CfgText("keep_distance", "who", "Act 1, 3 and 4") == "Act 1, 3 and 4");
}

auto Info(const D2RL::PluginContext* context, D2RL::UnitHandle unit, Unt::UnitInfo& out) -> bool {
	out = {};
	out.structSize = Unt::UnitInfoSize;
	return Units->getUnitInfo(context, unit, &out) == Unt::Result::Success;
}

struct Spot { int x = 0, y = 0; };
auto Apart(Spot a, Spot b) -> int { return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)); }
auto Room(Spot at, const std::vector<Near>& enemies) -> int {   // how far the nearest enemy is from there
	int room = LookAround;
	for (const auto& one : enemies) room = std::min(room, Apart(at, {static_cast<int>(one.info.x), static_cast<int>(one.info.y)}));
	return room;
}

// true = he moves now
auto StepAway(const D2RL::PluginContext* context, const Ai::MonsterAiCall& call) -> bool {
	Unt::MonsterInfo merc {};
	merc.structSize = Unt::MonsterInfoSize;
	if (Units->getMonsterInfo(context, call.monster, &merc) != Unt::Result::Success) return false;
	// the Act 5 one who throws counts as the ones of Act 1 and 3
	if (!Wanted(merc.hirelingAct) && (merc.hirelingAct != 5 || !Wanted(1) || !MercThrows(context, call.monster))) return false;
	Unt::SessionInfo session {};
	session.structSize = Unt::SessionInfoSize;
	if (Units->getSessionInfo(context, &session) != Unt::Result::Success) return false;
	if (session.generation != Game) {
		Game = session.generation;
		Next.clear();
	}
	if (const auto next = Next.find(call.monster); next != Next.end() && session.frame < next->second) return false;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	Unt::UnitInfo    him {}, you {};
	if (!AloneInGame(context) || Units->getLocalPlayer(context, &player) != Unt::Result::Success || !Info(context, call.monster, him) || !Info(context, player, you)
		|| (him.flags & (Unt::UnitDeadOrDying | Unt::UnitInTown)) != 0) return false;
	const auto enemies = Enemies(context, call.monster, him, LookAround);
	if (enemies.empty() || enemies.front().distance > TooClose) return false;
	const Spot here {static_cast<int>(him.x), static_cast<int>(him.y)}, home {static_cast<int>(you.x), static_cast<int>(you.y)};
	const int  now = Room(here, enemies);
	if (Apart(here, home) > Leash) return false;   // the game brings him back first
	Spot best = here;
	int  most = now + Gain - 1;
	for (const int step : {StepShort, StepLong}) {
		for (int dx = -1; dx <= 1; ++dx) {
			for (int dy = -1; dy <= 1; ++dy) {
				const Spot there {here.x + dx * step, here.y + dy * step};
				if ((dx == 0 && dy == 0) || Apart(there, home) > Leash) continue;
				// not through the monsters: the first steps already lead away from them
				if (Room({here.x + dx * 2, here.y + dy * 2}, enemies) <= now || Room({here.x + dx * 4, here.y + dy * 4}, enemies) <= now + 1) continue;
				if (const int room = Room(there, enemies); room > most) {
					most = room;
					best = there;
				}
			}
		}
	}
	Next[call.monster] = session.frame + Rest;   // nothing better: no new search at every tick either
	if (best.x == here.x && best.y == here.y) return false;
	if (Functions->aiMoveTo(context, call.call, D2RL::InvalidUnitHandle, best.x, best.y, Ai::AiMoveMode::Approach) != Ai::Result::Success) return false;
	Moves += 1;
	return true;
}

void __cdecl OnThink(const D2RL::PluginContext* context, std::uint32_t, const Ai::MonsterAiCall* call, void*) noexcept {
	if (call == nullptr) return;
	bool moved = false;
	try {
		moved = MercThrowerTurn(context, *call) || StepAway(context, *call) || MercWarcries(context, *call);
	} catch (...) {
	}
	if (!moved) (void)Functions->callPreviousFunction(context, call->call, nullptr);
}

}  // namespace

void MercDistanceInit(const D2RL::PluginContext* context) noexcept {
	if (Units == nullptr || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceForEachUnitFieldEnd) || context->QueryService(&Functions) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasGameFunctionServiceField(Functions, D2RL::GameFunctionServiceWrapMonsterAiFieldEnd)) return;
	Ai::MonsterAiWrapRegistration wrap {};
	wrap.structSize = Ai::MonsterAiWrapRegistrationSize;
	wrap.records    = &HireableAi;
	wrap.count      = 1;
	wrap.callback   = OnThink;
	Ai::MonsterAiWrapHandle handle = Ai::InvalidMonsterAiWrapHandle;
	Works = Functions->wrapMonsterAi(context, &wrap, &handle) == Ai::Result::Success;
}

auto MercDistanceStatus() -> std::string {
	if (!Works) return "Keep distance: the game decides (this D2RLoader can not do more, 1.4.2 or newer can)";
	if (!Wanted(4)) return "Keep distance: switched off, the game decides";
	return std::string("Keep distance: ") + (Wanted(3) ? "Act 1, 3 and 4, and the one who throws" : "Act 4") + ", " + std::to_string(Moves.load()) + " moves";
}
