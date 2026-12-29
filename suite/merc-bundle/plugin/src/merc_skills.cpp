// Skorbis Merc Bundle - some skills need help: Fend for the Act 2 mercenary, Nova for the Act 3 one, Teeth or Bone Spear for the Act 4 one.
// The data mod gives him the skill (option "Reworked mercenaries"). The game lets a monster strike once with it, with Fend's own damage and attack
// rating, and then does not go on to the next target as it does for a player. So after each of his Fends this part lets him strike the others
// he can reach too, with the loader's "cast a skill": the game does the same hit again, with his weapon and everything on it, and picks the
// next one in his reach itself. That call only takes skills with a value in skills.txt ItemEffect, so the data mod gives Fend one.
// Nova: the game's AI casts it whatever the distance, so most of them hit nobody (OnCastStart).
// No hook. Needs D2RLoader 1.4.2 or newer; without it he strikes one target.

#include "merc.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/skills.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <string>
#include <vector>

namespace {

namespace Fight = D2RL::Combat;
namespace Unt   = D2RL::Units;

constexpr std::uint32_t FendSkill = 30;   // skills.txt row
constexpr std::size_t   MostTargets = 4;  // of one Fend, the first one included
constexpr int           LeastReach = 3;   // subtiles
constexpr std::uint32_t NovaSkill = 48, LightningSkill = 49;
constexpr int           NovaReach = 11;
constexpr std::uint32_t TeethSkill = 67, SpearSkill = 84;
constexpr int           SpellReach = 14;   // who counts for the choice between the two
constexpr double        SpearWorth = 7.0;  // one enemy in Bone Spear's line = so many in front of Teeth: it does about 3.5 times the damage, and only every second one in front gets a tooth

const D2RL::CombatService* Combat = nullptr;
const D2RL::SkillService*  Skills = nullptr;
bool                       Works = false, NovaWorks = false;
std::atomic_uint           None {0};   // bit = a Rework of which hireling.txt has nothing. 0 also before it was read
constexpr std::uint32_t    StrafeSkill = 26, OrdersSkill = 149, DoubleThrowSkill = 140;

auto Info(const D2RL::PluginContext* context, D2RL::UnitHandle unit, Unt::UnitInfo& out) -> bool {
	out = {};
	out.structSize = Unt::UnitInfoSize;
	return unit != D2RL::InvalidUnitHandle && Units->getUnitInfo(context, unit, &out) == Unt::Result::Success;
}

auto Distance(const Unt::UnitInfo& a, const Unt::UnitInfo& b) -> int {
	return std::max(std::abs(static_cast<int>(a.x) - static_cast<int>(b.x)), std::abs(static_cast<int>(a.y) - static_cast<int>(b.y)));
}

}  // namespace

// the enemies around him, the nearest first
auto Enemies(const D2RL::PluginContext* context, D2RL::UnitHandle merc, const Unt::UnitInfo& him, int reach) -> std::vector<Near> {
	std::vector<Near> out;
	Unt::UnitQuery    query {};
	query.structSize = Unt::UnitQuerySize;
	query.kindMask   = Unt::KindMonster;
	query.classId    = Unt::InvalidUnitId;
	query.owner      = D2RL::InvalidUnitHandle;
	query.center     = merc;
	query.radius     = static_cast<std::uint32_t>(reach) * 2;
	std::vector<Unt::UnitInfo> found;
	const auto visit = [](const D2RL::PluginContext*, const Unt::UnitInfo* info, void* to) noexcept -> Unt::Visit {
		try {
			static_cast<std::vector<Unt::UnitInfo>*>(to)->push_back(*info);
		} catch (...) {
			return Unt::Visit::Stop;
		}
		return Unt::Visit::Continue;
	};
	if (Units->forEachUnit(context, &query, visit, &found, nullptr) != Unt::Result::Success) return out;
	constexpr std::uint32_t Enemy = Unt::UnitAttackable | Unt::UnitValidTarget;
	for (const auto& one : found) {
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		Unt::MonsterInfo info {};
		info.structSize = Unt::MonsterInfoSize;
		if ((one.flags & (Unt::UnitDeadOrDying | Unt::UnitInTown)) != 0 || (one.flags & Enemy) != Enemy || one.owner != D2RL::InvalidUnitHandle || Distance(him, one) > reach
			|| Units->handleFromIdentity(context, &one.identity, &unit) != Unt::Result::Success || unit == merc
			|| Units->getMonsterInfo(context, unit, &info) != Unt::Result::Success || info.hirelingAct != 0) continue;
		out.push_back({unit, Distance(him, one), one});
	}
	std::stable_sort(out.begin(), out.end(), [](const Near& a, const Near& b) { return a.distance < b.distance; });
	return out;
}

namespace {

void __cdecl OnCastDone(const D2RL::PluginContext* context, const Fight::SkillResultEvent* event, void*) noexcept {
	// Monster = his own decision. Our casts come back here as Plugin
	if (event == nullptr || event->cast.skillId != FendSkill || event->cast.source != Fight::SkillSource::Monster) return;
	if (event->outcome != Fight::SkillCastOutcome::Failed && event->outcome != Fight::SkillCastOutcome::Done) return;
	try {
		Unt::MonsterInfo merc {};
		merc.structSize = Unt::MonsterInfoSize;
		Unt::UnitInfo him {};
		if (Units->getMonsterInfo(context, event->cast.caster, &merc) != Unt::Result::Success || merc.hirelingAct != 2 || !Info(context, event->cast.caster, him)) return;
		// his reach = the distance the game just let him strike over
		Unt::UnitInfo first {};
		const int     reach  = std::max(LeastReach, Info(context, event->cast.targetUnit, first) ? Distance(him, first) : 0);
		auto          others = Enemies(context, event->cast.caster, him, reach);
		std::erase_if(others, [&](const Near& one) { return one.unit == event->cast.targetUnit; });
		if (others.size() > MostTargets - 1) others.resize(MostTargets - 1);
		for (const auto& one : others) {
			Fight::CastSkillRequest request {};
			request.structSize = Fight::CastSkillRequestSize;
			request.caster     = event->cast.caster;
			request.targetUnit = one.unit;
			request.skillId    = FendSkill;
			request.level      = event->cast.level;
			Fight::CastSkillResult result {};
			result.structSize = Fight::CastSkillResultSize;
			(void)Combat->castSkill(context, &request, &result);
		}
	} catch (...) {
	}
}

// Act 4: the game rolls dice between Teeth and Bone Spear. Here the better one for this fight goes out: Bone Spear counts who stands in its
// line, Teeth who stands in front of him. About the same = the game's choice stays.
auto BetterSpell(const D2RL::PluginContext* context, const Fight::SkillStartEvent& event, const Unt::UnitInfo& him) -> std::uint32_t {
	double tx = event.cast.targetX, ty = event.cast.targetY;
	if (Unt::UnitInfo target {}; Info(context, event.cast.targetUnit, target)) { tx = target.x; ty = target.y; }
	tx -= him.x;
	ty -= him.y;
	const double length = std::sqrt(tx * tx + ty * ty);
	if (length < 0.5) return event.cast.skillId;
	int line = 0, front = 0;
	for (const auto& one : Enemies(context, event.cast.caster, him, SpellReach)) {
		const double x = static_cast<double>(one.info.x) - him.x, y = static_cast<double>(one.info.y) - him.y;
		const double ahead = (x * tx + y * ty) / length;
		if (ahead <= 0) continue;
		front += 1;
		line += std::abs(x * ty - y * tx) / length <= 1.5 ? 1 : 0;
	}
	const double spear = std::max(line, 1) * SpearWorth, teeth = front;
	return teeth > spear * 1.2 ? TeethSkill : spear > teeth * 1.2 ? SpearSkill : event.cast.skillId;
}

// he casts this one at the same target instead; false = the game's own goes on
auto CastInstead(const D2RL::PluginContext* context, const Fight::SkillStartEvent& event, std::uint32_t skill) -> bool {
	std::int32_t level = 0;
	if (Skills->getSkillLevel(context, event.cast.caster, skill, D2RL::InvalidUnitHandle, D2RL::Skills::LevelKind::Effective, &level) != Unt::Result::Success || level <= 0) return false;
	Fight::CastSkillRequest request {};
	request.structSize = Fight::CastSkillRequestSize;
	request.caster     = event.cast.caster;
	request.targetUnit = event.cast.targetUnit;
	request.targetX    = event.cast.targetX;
	request.targetY    = event.cast.targetY;
	request.skillId    = skill;
	request.level      = level;
	Fight::CastSkillResult result {};
	result.structSize = Fight::CastSkillResultSize;
	return Combat->castSkill(context, &request, &result) == Fight::Result::Success && result.outcome == Fight::SkillCastOutcome::Done;
}

// Nova reaches 11 subtiles (measured: 11 hits, 12 does not). Nobody that near = he casts his Lightning at the same target instead
void __cdecl OnCastStart(const D2RL::PluginContext* context, Fight::SkillStartEvent* event, void*) noexcept {
	if (event == nullptr || (event->cast.skillId != NovaSkill && event->cast.skillId != TeethSkill && event->cast.skillId != SpearSkill) || event->cast.source != Fight::SkillSource::Monster || event->action != Fight::SkillStartAction::Native) return;
	try {
		Unt::MonsterInfo merc {};
		merc.structSize = Unt::MonsterInfoSize;
		Unt::UnitInfo him {};
		const bool    nova = event->cast.skillId == NovaSkill;
		if (Units->getMonsterInfo(context, event->cast.caster, &merc) != Unt::Result::Success || merc.hirelingAct != (nova ? 3U : 4U) || !Info(context, event->cast.caster, him)) return;
		if (!nova) {
			const auto better = BetterSpell(context, *event, him);
			if (better != event->cast.skillId && CastInstead(context, *event, better)) event->action = Fight::SkillStartAction::Skip;
			return;
		}
		for (const auto& one : Enemies(context, event->cast.caster, him, NovaReach)) {
			const int x = static_cast<int>(one.info.x) - static_cast<int>(him.x), y = static_cast<int>(one.info.y) - static_cast<int>(him.y);
			if (x * x + y * y < (NovaReach + 1) * (NovaReach + 1)) return;
		}
		if (CastInstead(context, *event, LightningSkill)) event->action = Fight::SkillStartAction::Skip;
	} catch (...) {
	}
}

}  // namespace

void MercSkillsInit(const D2RL::PluginContext* context) noexcept {
	if (Units == nullptr || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceForEachUnitFieldEnd) || context->QueryService(&Combat) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasCombatServiceField(Combat, D2RL::CombatServiceCastSkillFieldEnd)) return;
	Fight::SkillResultListener listener {};
	listener.structSize = Fight::SkillResultListenerSize;
	listener.callback   = OnCastDone;
	Fight::ListenerHandle handle = 0;
	Works = Combat->registerSkillResultListener(context, &listener, &handle) == Fight::Result::Success;
	if (context->QueryService(&Skills) != D2RL::ServiceQueryResult::Success || !D2RL::HasSkillServiceField(Skills, D2RL::SkillServiceForEachSkillFieldEnd)) return;
	Fight::SkillStartListener start {};
	start.structSize = Fight::SkillStartListenerSize;
	start.callback   = OnCastStart;
	NovaWorks = Combat->registerSkillStartListener(context, &start, &handle) == Fight::Result::Success;
}

// The option is one of the data mod, and the plugin sees only the table: in the game's own one nobody in these acts has these skills
void MercSkillsReadTables(const D2RL::PluginContext* context) noexcept {
	namespace Tab = D2RL::DataTables;
	None.store(0);
	if (Tables == nullptr) return;
	const char* const names[] = {"Act", "Skill1", "Skill2", "Skill3", "Skill4", "Skill5", "Skill6"};
	Tab::ColumnInfo   columns[std::size(names)] {};
	for (std::size_t i = 0; i < std::size(names); ++i) {
		columns[i].structSize = Tab::ColumnInfoSize;
		if (Tables->getColumnInfo(context, Tab::TableId::Hireling, names[i], &columns[i]) != Tab::Result::Success) return;
	}
	std::uint32_t index = 0;
	unsigned      none  = 7;
	const auto    has   = [&none](Rework which) { none &= ~(1U << static_cast<unsigned>(which)); };
	for (; index < 4096; ++index) {
		Tab::RowView row {};
		row.structSize = Tab::RowViewSize;
		if (Tables->getRow(context, Tab::Bank::Rotw, Tab::TableId::Hireling, index, &row) != Tab::Result::Success) break;
		std::int64_t act = 0;
		for (std::size_t i = 0; i < std::size(names); ++i) {
			Tab::ColumnValue value {};
			value.structSize = Tab::ColumnValueSize;
			value.type       = columns[i].type;
			if (Tables->readColumn(context, &row, &columns[i], &value) != Tab::Result::Success) return;   // not known: then nothing is said about it
			if (i == 0) act = value.integer;
			else if ((act == 2 && value.integer == FendSkill) || (act == 3 && value.integer == NovaSkill)) has(Rework::Any);
			else if (act == 1 && value.integer == StrafeSkill) has(Rework::Act1);
			else if (act == 5 && (value.integer == OrdersSkill || value.integer == DoubleThrowSkill)) has(Rework::Act5);
		}
	}
	if (index > 0) None.store(none);
}

auto MercSkillsOff(Rework which) noexcept -> bool { return (None.load() & (1U << static_cast<unsigned>(which))) != 0; }

auto MercSkillsStatus() -> std::string {
	if (MercSkillsOff()) return std::string("New skills: none in the game's tables (\"Reworked mercenaries\" is off in D2RMM, or another mod changed them)") + (NovaWorks ? ". Teeth or Bone Spear (Act 4) by the fight" : "");
	return (Works ? "New skills: Fend (Act 2) up to " + std::to_string(MostTargets) + " targets" : std::string("New skills: Fend (Act 2) one target (this D2RLoader can not do more, 1.4.2 or newer can)"))
		+ (NovaWorks ? ", Nova (Act 3) only with an enemy near, Teeth or Bone Spear (Act 4) by the fight" : ", Nova (Act 3) at any distance");
}
