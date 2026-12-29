// Skorbis Merc Bundle - No Death in Town: poison, fire or open wounds from the field do not kill a mercenary who stands in town.
// The game takes that life in ticks. A tick that would kill him in town is left out (SDK registerLifeTickListener), so he waits with the life
// he has left. Only the life is spared: the poison itself runs out in its own time, then he recovers as always. In the field he dies as before.
// No hook, no address. Runs on the host, for every mercenary in the game: who has one is known from Hireling.txt (MonsterInfo::hirelingAct), so all
// of Several Mercenaries, the one of Act 4 and the thrower count. As a guest the host decides, nothing of this runs then.
// The idea: RuffnecKk's prevent-merc-death-in-town (MIT, see CREDITS.md). Our own code.
#include "merc.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/game_rules.h>

#include <atomic>
#include <string>

namespace {

namespace Fight = D2RL::Combat;
namespace Unt   = D2RL::Units;

constexpr std::uint32_t QuietFrames = 250;   // the same one again within 10 seconds: no new line in the log

const D2RL::PluginContext*   Ctx    = nullptr;
const D2RL::CombatService*   Combat = nullptr;
const D2RL::GameRuleService* Rules  = nullptr;
Fight::ListenerHandle        Listener = Fight::InvalidHandle;
std::atomic_bool             Works {false};
std::atomic_uint             Spared {0};    // ticks left out since the start

// game thread
D2RL::UnitHandle LastUnit = D2RL::InvalidUnitHandle;
std::uint32_t    LastFrame = 0;

auto On() noexcept -> bool { return CfgBool("bundle", "enabled", true) && CfgBool("no_death_in_town", "enabled", true); }

auto MercInTown(const D2RL::PluginContext* context, D2RL::UnitHandle unit) noexcept -> bool {
	Unt::MonsterInfo monster {};
	monster.structSize = Unt::MonsterInfoSize;
	if (Units->getMonsterInfo(context, unit, &monster) != Unt::Result::Success || monster.structSize < Unt::MonsterInfoHirelingActFieldEnd || monster.hirelingAct == 0) return false;   // a player or a monster
	Unt::UnitInfo him {};
	him.structSize = Unt::UnitInfoSize;
	bool town = false;
	return Units->getUnitInfo(context, unit, &him) == Unt::Result::Success && him.levelId != 0
		&& Rules->isTownLevel(context, him.levelId, &town) == D2RL::GameRules::Result::Success && town;
}

void Note(const D2RL::PluginContext* context, const Fight::LifeTickEvent& event) {
	Unt::SessionInfo session {};
	session.structSize = Unt::SessionInfoSize;
	if (Units->getSessionInfo(context, &session) != Unt::Result::Success) return;
	const bool again = event.unit == LastUnit && session.frame - LastFrame < QuietFrames;
	LastUnit  = event.unit;
	LastFrame = session.frame;
	if (!again) context->LogInfo(("No Death in Town: a mercenary in town stays alive, state " + std::to_string(event.stateId) + ", life left " + std::to_string(event.life / 256) + ".").c_str());
}

// game thread, for every tick that takes life: the cheap questions first
void __cdecl OnTick(const D2RL::PluginContext* context, Fight::LifeTickEvent* event, void*) noexcept {
	if (!Works.load() || event == nullptr || event->action != Fight::LifeTickAction::Native) return;
	if (event->lethal == 0 && event->amount < event->life) return;   // amount: another plugin may have made it bigger
	if (!On() || !MercInTown(context, event->unit)) return;
	event->action = Fight::LifeTickAction::Skip;
	Spared.fetch_add(1);
	try {
		Note(context, *event);
	} catch (...) {
	}
}

}  // namespace

void MercTownInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (Units == nullptr || context->QueryService(&Rules) != D2RL::ServiceQueryResult::Success || !D2RL::HasGameRuleServiceField(Rules, D2RL::GameRuleServiceIsTownLevelFieldEnd)
		|| context->QueryService(&Combat) != D2RL::ServiceQueryResult::Success || !D2RL::HasCombatServiceField(Combat, D2RL::CombatServiceRegisterLifeTickListenerFieldEnd)) return;
	Fight::LifeTickListener tick {};
	tick.structSize = Fight::LifeTickListenerSize;
	tick.callback   = OnTick;
	Works.store(Combat->registerLifeTickListener(context, &tick, &Listener) == Fight::Result::Success);
}

void MercTownUnload() noexcept {
	Works.store(false);
	if (Listener != Fight::InvalidHandle) (void)Combat->unregisterListener(Ctx, Listener);
	Listener = Fight::InvalidHandle;
}

auto MercTownStatus() -> std::string {
	if (!Works.load()) return "No Death in Town: off, poison can kill a mercenary in town as in the normal game (this D2RLoader can not do more, 1.4.2 or newer can)";
	if (!On()) return "No Death in Town: switched off, poison can kill a mercenary in town as in the normal game";
	return "No Death in Town: on, " + std::to_string(Spared.load()) + " deadly ticks left out";
}
