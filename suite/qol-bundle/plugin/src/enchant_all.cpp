// Skorbis QoL Bundle - Enchant on Everyone: a cast of Enchant goes on every friend near the caster.
//
// The game's own cast goes through. When it is done, everybody else gets the same state from here: same skill, level, time and numbers. The game
// works the numbers out for the caster alone, never for the target, so they are the same for all; that ranged weapons get only a third is not in the
// state either. We only put states on units and cast nothing, so nothing here can start the next round.
// One case needs help before the cast: the clicked friend has a stronger one. The game would refuse the whole cast, or put the weaker one over it.
// Then we do its work and the others get theirs. With no friend but the caster himself everything stays the game's.
// Runs where the game is hosted, no hook. Who is a friend and near: timed_states.
#include "qol.h"
#include "settings_model.h"
#include "timed_states.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <mutex>
#include <utility>

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

namespace {

namespace Fight = D2RL::Combat;
namespace Sta   = D2RL::Stats;
namespace Tab   = D2RL::DataTables;
namespace Unt   = D2RL::Units;
using SkStates::Begin;
using SkStates::Column;
using SkStates::Friend;
using SkStates::Friends;
using SkStates::LeadOf;
using SkStates::LookAround;
using SkStates::Scene;

constexpr const char* Sect = "enchant_all";

struct Kind { std::uint32_t skill; const char* name; };   // rows of skills.txt; nobody can cast the other two yet
constexpr Kind Kinds[] = {{52, "Enchant"}, {408, "Cold Enchant"}, {409, "Lightning Enchant"}};

constexpr int           NearlyOver = 250;   // frames = 10 seconds
constexpr int           NoEnd      = std::numeric_limits<int>::max();
constexpr std::size_t   StatSlots  = 6;     // aurastat1 to aurastat6

const D2RL::PluginContext*    Ctx    = nullptr;
const D2RL::CombatService*    Combat = nullptr;
const D2RL::DataTableService* Tables = nullptr;
const D2RL::SkillService*     Skills = nullptr;
const D2RL::StatService*      Stats  = nullptr;
const D2RL::UnitService*      Units  = nullptr;
std::string                   Status = "off: not started";
bool                          Ready  = false;
std::array<Fight::ListenerHandle, 3> Listeners {};

auto On() noexcept -> bool { return CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }

auto KindOf(std::uint32_t skill) noexcept -> const Kind* {
	for (const auto& kind : Kinds) if (kind.skill == skill) return &kind;
	return nullptr;
}

// ---- one Enchant: what a cast gives, or what somebody has -----------------------------------------------------------------------------------

struct Buff {
	bool                       there  = false;
	std::uint32_t              skill  = 0, state = 0;    // skill, level 0 = not known
	int                        level  = 0, frames = 0;
	std::uint64_t              list   = 0;
	std::array<int, StatSlots> stats  {-1, -1, -1, -1, -1, -1};   // least damage, most damage, chance to hit, ...
	std::array<int, StatSlots> values {};
};
auto Strength(const Buff& buff) -> std::pair<int, int> { return {buff.values[0] + buff.values[1], buff.values[2]}; }
auto Numbers(const Buff& buff) -> std::string {
	return "level " + (buff.level > 0 ? std::to_string(buff.level) : "?") + ", " + std::to_string(buff.values[0]) + "-" + std::to_string(buff.values[1]) + " damage, " + std::to_string(buff.values[2])
		+ "% to hit, " + (buff.frames == NoEnd ? "no end" : std::to_string(buff.frames / 25) + " s");
}

// the state and the stats of a skill, without numbers
auto Shape(Tab::Bank bank, std::uint32_t skill, Buff& out) -> bool {
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	int state = -1;
	if (Tables->findRowById(Ctx, bank, Tab::TableId::Skills, skill, &row) != Tab::Result::Success || !Column(Tab::TableId::Skills, row, "aurastate", state) || state <= 0) return false;
	for (std::size_t i = 0; i < StatSlots; ++i) if (!Column(Tab::TableId::Skills, row, ("aurastat" + std::to_string(i + 1)).c_str(), out.stats[i])) return false;
	out.skill = skill;
	out.state = static_cast<std::uint32_t>(state);
	return true;
}

// the numbers of a cast, with the game's own formulas
auto Fill(D2RL::UnitHandle caster, int level, Buff& out) -> bool {
	const auto calc = [&](D2RL::Skills::SkillCalcField field, int& value) { return Skills->evaluateSkillCalc(Ctx, caster, out.skill, level, field, &value) == Unt::Result::Success; };
	if (!calc(D2RL::Skills::SkillCalcField::AuraLenCalc, out.frames) || out.frames <= 0) return false;
	for (std::size_t i = 0; i < StatSlots; ++i) {
		const auto field = static_cast<D2RL::Skills::SkillCalcField>(static_cast<std::uint32_t>(D2RL::Skills::SkillCalcField::AuraStatCalc1) + i);
		if (out.stats[i] >= 0 && !calc(field, out.values[i])) return false;
	}
	out.level = level;
	out.there = true;
	return true;
}

// what this unit has of the same state now, the strongest when there are several
struct Search { const Buff* shape; Buff best; };
auto __cdecl OnList(const D2RL::PluginContext* context, const Sta::StatListInfo* info, Sta::StatListRef list, void* user) noexcept -> Unt::Visit {
	auto& search = *static_cast<Search*>(user);
	Buff  one    = *search.shape;
	one.there    = true;
	one.skill    = (info->flags & Sta::ListHasSourceSkill) != 0 ? info->sourceSkillId : 0;
	one.level    = (info->flags & Sta::ListHasSourceSkill) != 0 ? static_cast<int>(info->sourceSkillLevel) : 0;
	one.frames   = (info->flags & Sta::ListTimed) != 0 ? static_cast<int>(info->remainingFrames) : NoEnd;
	one.list     = info->listId;
	one.values   = {};
	for (std::size_t i = 0; i < StatSlots; ++i) if (one.stats[i] >= 0) (void)Stats->readListStat(context, list, static_cast<std::uint32_t>(one.stats[i]), 0, &one.values[i]);
	if (!search.best.there || Strength(one) > Strength(search.best)) search.best = one;
	return Unt::Visit::Continue;
}
auto Has(D2RL::UnitHandle unit, const Buff& shape) -> Buff {
	Search search {&shape, {}};
	return Stats->forEachStatList(Ctx, unit, shape.state, OnList, &search, nullptr) == Sta::Result::Success ? search.best : Buff {};
}

// ---- the exchange: this list goes when ours comes, in one step ------------------------------------------------------------------------------

struct Exchange { std::uint32_t state = 0; std::uint64_t list = 0; } Swap;   // game thread; list 0 = none
void __cdecl OnState(const D2RL::PluginContext*, Fight::TimedStateEvent* event, void*) noexcept {
	if (event == nullptr || event->origin != Fight::Origin::Plugin || Swap.list == 0 || event->stateId != Swap.state || !Fight::HasTimedStateEventField(event, Fight::TimedStateEventReplaceListFieldEnd)) return;
	event->replaceList = Swap.list;
	event->action      = Fight::StateAction::ReplaceExisting;
	Swap.list          = 0;
}

// ---- the casts ------------------------------------------------------------------------------------------------------------------------------

// The game keeps the higher level of the same skill, whatever its numbers are (synergies, masteries)
auto GameRefuses(const Buff& old, const Buff& cast) -> bool { return old.there && old.skill == cast.skill && old.level > cast.level; }
auto Stronger(const Buff& old, const Buff& cast) -> bool { return old.there && old.frames > NearlyOver && Strength(old) > Strength(cast); }
auto Same(const Buff& old, const Buff& cast) -> bool { return old.there && Strength(old) == Strength(cast) && old.frames >= cast.frames - 5; }
auto Gains(const Buff& old, const Buff& cast) -> bool { return !Stronger(old, cast) && !Same(old, cast); }

auto Give(const Scene& scene, const Friend& to, const Buff& old, const Buff& cast) -> std::string {   // "" = he has it
	const bool refresh = old.there && old.skill == cast.skill && old.level == cast.level && Strength(old) == Strength(cast);
	const bool easy    = refresh || (old.skill == cast.skill && old.level < cast.level);
	Fight::TimedStateRequest request {};
	request.structSize = Fight::TimedStateRequestSize;
	request.unit       = to.unit;
	request.source     = scene.caster;
	request.stateId    = cast.state;
	request.skillId    = cast.skill;
	request.level      = cast.level;
	request.duration   = cast.frames;
	for (std::size_t i = 0; i < StatSlots; ++i) {
		if (cast.stats[i] < 0 || cast.values[i] == 0) continue;
		auto& stat  = request.stats[request.statCount++];
		stat.statId = static_cast<std::uint32_t>(cast.stats[i]);
		stat.value  = cast.values[i];
	}
	Fight::TimedStateResult result {};
	result.structSize = Fight::TimedStateResultSize;
	if (old.there && !easy) Swap = {cast.state, old.list};   // the game's rule could keep the old one
	const auto done = Combat->applyTimedState(Ctx, &request, &result);
	Swap = {};
	if (done != Fight::Result::Success) return "result " + std::to_string(static_cast<std::uint32_t>(done));
	return result.action == Fight::StateAction::Reject ? "refused" : "";
}

auto Ours(const Fight::SkillCastIdentity& cast) noexcept -> const Kind* { return Ready && cast.source != Fight::SkillSource::Plugin && On() ? KindOf(cast.skillId) : nullptr; }

auto Alone(const Scene& scene) -> bool { return std::none_of(scene.friends.begin(), scene.friends.end(), [&](const Friend& one) { return one.unit != scene.caster; }); }

void __cdecl OnCast(const D2RL::PluginContext*, Fight::SkillDoEvent* event, void*) noexcept {
	if (event == nullptr || event->action != Fight::SkillDoAction::Native || Ours(event->cast) == nullptr) return;
	try {
		Scene scene;
		Buff  cast;
		if (!Begin(event->cast.caster, scene) || !Shape(scene.bank, event->cast.skillId, cast) || !Fill(scene.caster, event->cast.level, cast)) return;
		// clicked on nobody or on an enemy: the game gives it to the caster
		const auto  target = event->cast.targetUnit != D2RL::InvalidUnitHandle && Friends(LeadOf(scene, event->cast.targetUnit), scene.lead) ? event->cast.targetUnit : scene.caster;
		const auto  old    = Has(target, cast);
		if (!Stronger(old, cast) && !GameRefuses(old, cast)) return;
		LookAround(scene, target);
		if (Alone(scene) || std::none_of(scene.friends.begin(), scene.friends.end(), [&](const Friend& one) { return one.unit == target; })) return;
		const bool any = (SkStates::BuffsRenew() && scene.at.identity.type == D2RL::Lifecycle::UnitType::Player) || std::any_of(scene.friends.begin(), scene.friends.end(), [&](const Friend& one) { return Gains(Has(one.unit, cast), cast); });
		event->action = any ? Fight::SkillDoAction::Handled : Fight::SkillDoAction::Skip;   // Handled = the rest of the cast runs as after the game's own
		if (!any) Ctx->LogInfo("Enchant on Everyone: everybody near has a stronger one, this cast changes nothing.");
	} catch (...) {
	}
}

void __cdecl OnDone(const D2RL::PluginContext*, const Fight::SkillResultEvent* event, void*) noexcept {
	if (event == nullptr || (event->outcome != Fight::SkillCastOutcome::Done && event->outcome != Fight::SkillCastOutcome::Handled)) return;
	const Kind* const kind = Ours(event->cast);
	if (kind == nullptr) return;
	try {
		Scene scene;
		Buff  cast;
		if (!Begin(event->cast.caster, scene)) return;
		if (!Shape(scene.bank, event->cast.skillId, cast) || !Fill(scene.caster, event->cast.level, cast)) {
			Ctx->LogInfo("Enchant on Everyone: the numbers of this cast could not be read, only the game's own cast counts.");
			return;
		}
		LookAround(scene, event->cast.targetUnit);
		if (Alone(scene)) return;
		std::string got, had, kept, failed;
		const auto  add = [](std::string& to, const std::string& who) { to += (to.empty() ? "" : ", ") + who; };
		for (const auto& one : scene.friends) {
			const Buff old = Has(one.unit, cast);
			if (Stronger(old, cast)) {
				SkStates::BuffKept(one.unit, old.list, cast.frames, scene.caster);
				add(kept, one.who);
			}
			else if (Same(old, cast)) add(had, one.who);
			else if (const auto why = Give(scene, one, old, cast); why.empty()) add(got, one.who);
			else add(failed, one.who + " [" + why + "]");
		}
		std::string line = std::string("Enchant on Everyone: ") + kind->name + " " + Numbers(cast) + ". From us: " + (got.empty() ? "nobody" : got) + ".";
		if (!had.empty()) line += " From the game's cast: " + had + ".";
		if (!kept.empty()) line += " Keeps a stronger one: " + kept + ".";
		if (!failed.empty()) line += " FAILED: " + failed + ".";
		if (scene.others > 0) line += " Others near: " + std::to_string(scene.others) + ".";
		Ctx->LogInfo(line.c_str());
	} catch (...) {
	}
}

// ---- console skenchant: every friend near you and the Enchant he has, also with the switch off ------------------------------------------------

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
void Collect(const D2RL::PluginContext* context) {
	const auto say = [context](const std::string& line) {
		context->LogInfo(line.c_str());
		const std::lock_guard<std::mutex> guard(LinesLock);
		Lines.push_back(line);
	};
	Scene            scene;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	if (Units->getLocalPlayer(context, &player) != Unt::Result::Success || !Begin(player, scene)) {
		say("skenchant: no game hosted here.");
		return;
	}
	LookAround(scene, D2RL::InvalidUnitHandle);
	say(EnchantAllStatus() + ". " + std::to_string(scene.friends.size()) + " friends within 20 yards, " + std::to_string(scene.others)
		+ " others (enemies, town people, hydras, traps, ravens, vines):");
	for (const auto& one : scene.friends) {
		char yards[24];
		std::snprintf(yards, sizeof(yards), ", %.1f yards: ", one.distance * 2 / 3);
		std::string line;
		for (const auto& kind : Kinds) {
			Buff shape;
			if (!Shape(scene.bank, kind.skill, shape)) continue;
			if (const Buff now = Has(one.unit, shape); now.there) line += (line.empty() ? "" : "; ") + std::string(kind.name) + " " + Numbers(now);
		}
		say("  " + one.who + yards + (line.empty() ? "nothing" : line));
	}
}
void __cdecl Report(const D2RL::PluginContext* context, void*) noexcept {
	try {
		Collect(context);
	} catch (...) {
	}
	(void)Threads->runOnUiThread(context, Print, nullptr);
}
auto SkenchantCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	const bool ok = command != nullptr && command->plugin != nullptr && Ready && Threads != nullptr && Threads->runOnGameThread(command->plugin, Report, nullptr) == D2RL::Threads::Result::Success;
	return ok ? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("Your Enchant goes on you, your mercenaries, your summons"),
		X("and your party, 20 yards around you. You pay the mana once."),
		X("A mercenary who casts Enchant does the same. Whoever has a"),
		X("stronger Enchant keeps it. In multiplayer the host needs this."),
	};
}
auto Note() -> const char* { return Ready ? nullptr : "Does not work with this D2RLoader version"; }

}  // namespace

void EnchantAllSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Enchant on Everyone",
		.desc = "Enchant goes on every friend near you",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto EnchantAllStatus() -> std::string { return "Enchant on Everyone: " + (!Ready ? Status : std::string(On() ? "on" : "off")); }

auto EnchantAllInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (!SkStates::Init(context) || context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetSessionInfoFieldEnd)
		|| context->QueryService(&Stats) != D2RL::ServiceQueryResult::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceReadListStatFieldEnd)
		|| context->QueryService(&Skills) != D2RL::ServiceQueryResult::Success || !D2RL::HasSkillServiceField(Skills, D2RL::SkillServiceEvaluateSkillCalcFieldEnd)
		|| context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
		|| context->QueryService(&Combat) != D2RL::ServiceQueryResult::Success || !D2RL::HasCombatServiceField(Combat, D2RL::CombatServiceRegisterSkillResultListenerFieldEnd)) {
		Status = "off: needs D2RLoader 1.4.2 or newer";
		return false;
	}
	Fight::TimedStateListener state {};
	state.structSize = Fight::TimedStateListenerSize;
	state.priority   = std::numeric_limits<std::int32_t>::max();   // before everybody, as the exchange has to stand when the others look
	state.stateId    = Fight::AnyState;
	state.callback   = OnState;
	Fight::SkillDoListener cast {};
	cast.structSize = Fight::SkillDoListenerSize;
	cast.callback   = OnCast;
	Fight::SkillResultListener done {};
	done.structSize = Fight::SkillResultListenerSize;
	done.callback   = OnDone;
	if (Combat->registerTimedStateListener(context, &state, &Listeners[0]) != Fight::Result::Success
		|| Combat->registerSkillDoListener(context, &cast, &Listeners[1]) != Fight::Result::Success
		|| Combat->registerSkillResultListener(context, &done, &Listeners[2]) != Fight::Result::Success) {
		Status = "off: the loader refused the listener";
		EnchantAllUnload();
		return false;
	}
	if (!context->RegisterConsoleCommand("skenchant", SkenchantCommand, "Skorbis: Enchant on Everyone: the friends near you and the Enchant they have."))
		context->LogInfo("Enchant on Everyone: console command skenchant could not be registered.");
	Ready = true;
	return true;
}

void EnchantAllUnload() noexcept {
	Ready = false;
	for (auto& one : Listeners) {
		if (one != Fight::InvalidHandle) (void)Combat->unregisterListener(Ctx, one);
		one = Fight::InvalidHandle;
	}
}
