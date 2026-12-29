// Skorbis Merc Bundle - weapon skills of the two new types (option "Reworked mercenaries"): the Act 5 one with Double Throw, the Rogue with Strafe.
// - His strength in his throws: a mercenary's own damage grows with his level and goes into every blow, but the game leaves it out when he
//   throws, so his axes did as much as nothing. Here it goes into each hit of Double Throw, raised by the skill and by Throwing Mastery as
//   they raise the axe's. (His stats item_throw_mindamage and _maxdamage do not help: only the window counts them.)
// - Without something to throw in both hands Double Throw does nothing at all. Then he does his normal attack, the throw of Madawc (the data
//   mod gives him that missile).
// - Throwing Mastery gives a chance to pierce, but the game hands that part of it only to players (97 axes of his, 97 hits). It is a plain stat
//   that every missile asks its thrower for, so he gets it here.
// - Strafe takes only the damage of the bow. Without one her arrows hit for 0, so then they do her own damage.
// No hook. Needs D2RLoader 1.4.2 or newer.

#include "merc.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/game_functions.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/stats.h>

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <map>
#include <string>
#include <utility>

namespace {

namespace Ai    = D2RL::GameFunctions;
namespace Fight = D2RL::Combat;
namespace Tab   = D2RL::DataTables;
namespace Unt   = D2RL::Units;

constexpr std::uint32_t ThrowSkill = 140, ThrowMastery = 135, StrafeSkill = 26;   // skills.txt rows
constexpr std::uint32_t LevelStat = 12, DamagePercent = 25, PierceStat = 166;     // itemstatcost.txt rows
// in subtiles
constexpr int           Look = 18, Throw = 12, Leash = 14;

const D2RL::GameFunctionService* Functions = nullptr;
const D2RL::SkillService*      Skills    = nullptr;
const D2RL::StatService*       Stats     = nullptr;
const D2RL::ItemService*       ItemSvc   = nullptr;
const D2RL::CombatService*     Combat    = nullptr;
bool                           Throws = false, Arrows = false;

auto Level(const D2RL::PluginContext* context, D2RL::UnitHandle unit, std::uint32_t skill) -> int {
	std::int32_t level = 0;
	return Skills != nullptr && Skills->getSkillLevel(context, unit, skill, D2RL::InvalidUnitHandle, D2RL::Skills::LevelKind::Effective, &level) == Unt::Result::Success ? level : 0;
}

auto Stat(const D2RL::PluginContext* context, D2RL::UnitHandle unit, std::uint32_t stat) -> int {
	std::int32_t value = 0;
	return Stats->readStat(context, unit, stat, 0, D2RL::Stats::ValueKind::Effective, &value) == D2RL::Stats::Result::Success ? value : 0;
}

auto Info(const D2RL::PluginContext* context, D2RL::UnitHandle unit, Unt::UnitInfo& out) -> bool {
	out = {};
	out.structSize = Unt::UnitInfoSize;
	return Units->getUnitInfo(context, unit, &out) == Unt::Result::Success;
}

auto Hands(const D2RL::PluginContext* context, D2RL::UnitHandle unit, D2RL::UnitHandle& right, D2RL::UnitHandle& left) -> bool {
	D2RL::Inventory::WeaponState state {};
	state.structSize = D2RL::Inventory::WeaponStateSize;
	if (Inventory->getWeaponState(context, unit, &state) != D2RL::Inventory::Result::Success) return false;
	right = state.primaryRight;
	left  = state.primaryLeft;
	return true;
}

auto Thrown(const D2RL::PluginContext* context, D2RL::UnitHandle item) -> bool {
	bool is = false;
	return item != D2RL::InvalidUnitHandle && ItemSvc->isItemOfType(context, item, D2RL::Inventory::MakeItemTypeFourCC("thro"), &is) == D2RL::Items::Result::Success && is;
}

// What a mercenary of this kind and level does without a weapon, as hireling.txt has it: the game adds it in the middle of a blow, no stat
// of his shows it. The row of his class with the highest level he has reached, then so much more a level
struct Range { int least = 0, most = 0; };
auto LevelDamage(const D2RL::PluginContext* context, std::uint32_t monsterClass, int level) -> Range {
	static std::map<std::pair<std::uint32_t, int>, Range> known;   // game thread
	if (const auto is = known.find({monsterClass, level}); is != known.end()) return is->second;
	const char* const names[] = {"Version", "Class", "Level", "Dmg-Min", "Dmg-Max", "Dmg/Lvl"};
	Tab::ColumnInfo   columns[std::size(names)] {};
	for (std::size_t i = 0; i < std::size(names); ++i) {
		columns[i].structSize = Tab::ColumnInfoSize;
		if (Tables == nullptr || Tables->getColumnInfo(context, Tab::TableId::Hireling, names[i], &columns[i]) != Tab::Result::Success) return {};
	}
	Range best {};
	int   from = -1;
	for (std::uint32_t index = 0; index < 4096; ++index) {
		Tab::RowView row {};
		row.structSize = Tab::RowViewSize;
		if (Tables->getRow(context, Tab::Bank::Rotw, Tab::TableId::Hireling, index, &row) != Tab::Result::Success) break;
		int cells[std::size(names)] {};
		for (std::size_t i = 0; i < std::size(names); ++i) {
			Tab::ColumnValue value {};
			value.structSize = Tab::ColumnValueSize;
			value.type       = columns[i].type;
			if (Tables->readColumn(context, &row, &columns[i], &value) == Tab::Result::Success) cells[i] = static_cast<int>(value.integer);
		}
		if (cells[0] != 100 || cells[1] != static_cast<int>(monsterClass) || cells[2] > level || cells[2] <= from) continue;
		from = cells[2];
		const int more = (level - from) * cells[5] / 8;
		best = {cells[3] + more, cells[4] + more};
	}
	known[{monsterClass, level}] = best;
	return best;
}

// his own damage with this much more percent, as the event wants it (256 = one point)
auto OwnDamage(const D2RL::PluginContext* context, D2RL::UnitHandle merc, const Fight::HitIdentity& hit, int percent) -> int {
	Unt::UnitInfo him {};
	if (!Info(context, merc, him)) return 0;
	const auto [least, high] = LevelDamage(context, him.identity.classId, Stat(context, merc, LevelStat));
	const int most = std::max(least, high), one = least + static_cast<int>(hit.hitId % static_cast<std::uint64_t>(most - least + 1));
	return one * (100 + percent + Stat(context, merc, DamagePercent)) * 256 / 100 * ((hit.flags & Fight::HitCritical) != 0 ? 2 : 1);
}

void __cdecl OnDamage(const D2RL::PluginContext* context, Fight::DamageBuildEvent* event, void*) noexcept {
	if (event == nullptr) return;
	// Of the others: Strafe without a bow, it would do nothing at all, and every normal throw of his (skill 0). He throws Madawc's axe with
	// whatever he holds, and the game counts only that. Without a weapon it has 1 point from the data mod, or the game would not ask here
	const bool throws = event->hit.skillId == ThrowSkill, strafe = event->hit.skillId == StrafeSkill && event->damage[0] == 0,
		normal = event->hit.skillId == 0 && (event->hit.flags & Fight::HitMissile) != 0;
	if (!throws && !strafe && !normal) return;
	try {
		// the event names the player as the source, he gets the kills of his mercenaries. The missile knows who threw it
		Unt::UnitInfo missile {};
		Unt::MonsterInfo merc {};
		merc.structSize = Unt::MonsterInfoSize;
		if (!CfgBool("bundle", "enabled", true) || !Info(context, event->hit.attacker, missile) || Units->getMonsterInfo(context, missile.owner, &merc) != Unt::Result::Success) return;
		const auto who = missile.owner;
		const int level = event->hit.skillLevel;
		if (!strafe) {
			// the percents of both skills in skills.txt
			if (const int mastery = Level(context, who, ThrowMastery); merc.hirelingAct == 5 && MercThrows(context, who))
				event->damage[0] += OwnDamage(context, who, event->hit, (throws ? 8 + 8 * level : 0) + (mastery > 0 ? 23 + 5 * mastery : 0));
			return;
		}
		D2RL::UnitHandle right = D2RL::InvalidUnitHandle, left = D2RL::InvalidUnitHandle;
		if (merc.hirelingAct == 1 && Hands(context, who, right, left) && right == D2RL::InvalidUnitHandle && left == D2RL::InvalidUnitHandle) event->damage[0] = OwnDamage(context, who, event->hit, 5 * level);
	} catch (...) {
	}
}

// the percent of Throwing Mastery in skills.txt: up to 55, less with every level
void GivePierce(const D2RL::PluginContext* context, D2RL::UnitHandle merc) {
	const int    level = Level(context, merc, ThrowMastery), want = level > 0 ? 110 * level / (level + 6) * 55 / 100 : 0;
	std::int32_t has   = 0;
	if (Stats->readStat(context, merc, PierceStat, 0, D2RL::Stats::ValueKind::Base, &has) == D2RL::Stats::Result::Success && has != want) (void)Stats->setStat(context, merc, PierceStat, 0, want);
}

}  // namespace

auto MercThrows(const D2RL::PluginContext* context, D2RL::UnitHandle merc) -> bool { return Throws && Level(context, merc, ThrowSkill) > 0; }

auto MercThrowerTurn(const D2RL::PluginContext* context, const Ai::MonsterAiCall& call) -> bool {
	if (!CfgBool("bundle", "enabled", true) || !MercThrows(context, call.monster)) return false;
	Unt::UnitInfo him {}, you {};
	if (!Info(context, call.monster, him) || (him.flags & (Unt::UnitDeadOrDying | Unt::UnitInTown)) != 0) return false;
	GivePierce(context, call.monster);
	D2RL::UnitHandle right = D2RL::InvalidUnitHandle, left = D2RL::InvalidUnitHandle, player = D2RL::InvalidUnitHandle;
	if (!Hands(context, call.monster, right, left) || (Thrown(context, right) && Thrown(context, left))) return false;
	if (!AloneInGame(context) || Units->getLocalPlayer(context, &player) != Unt::Result::Success || !Info(context, player, you)
		|| std::max(std::abs(static_cast<int>(him.x) - static_cast<int>(you.x)), std::abs(static_cast<int>(him.y) - static_cast<int>(you.y))) > Leash) return false;
	const auto enemies = Enemies(context, call.monster, him, Look);
	if (enemies.empty()) return false;
	const auto& target = enemies.front();
	if (target.distance <= Throw) return Functions->aiAttack(context, call.call, target.unit, 1) == Ai::Result::Success;
	return Functions->aiMoveTo(context, call.call, target.unit, 0, 0, Ai::AiMoveMode::Approach) == Ai::Result::Success;
}

void MercWeaponsInit(const D2RL::PluginContext* context) noexcept {
	using Query = D2RL::ServiceQueryResult;
	if (Units == nullptr || Inventory == nullptr || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceForEachUnitFieldEnd) || context->QueryService(&Skills) != Query::Success || context->QueryService(&Stats) != Query::Success
		|| !D2RL::HasStatServiceField(Stats, D2RL::StatServiceSetStatFieldEnd) || context->QueryService(&ItemSvc) != Query::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)) return;
	Throws = context->QueryService(&Functions) == Query::Success && D2RL::HasGameFunctionServiceField(Functions, D2RL::GameFunctionServiceWrapMonsterAiFieldEnd);
	if (context->QueryService(&Combat) != Query::Success || !D2RL::HasCombatServiceField(Combat, D2RL::CombatServiceRegisterDamageBuildListenerFieldEnd)) return;
	Fight::DamageBuildListener listener {};
	listener.structSize = Fight::DamageBuildListenerSize;
	listener.callback   = OnDamage;
	Fight::ListenerHandle handle = 0;
	Arrows = Combat->registerDamageBuildListener(context, &listener, &handle) == Fight::Result::Success;
}

auto MercWeaponsStatus() -> std::string {
	if (MercSkillsOff(Rework::Act5) && MercSkillsOff(Rework::Act1)) return "Throwing (Act 5), Strafe (Act 1): none in the game's tables";
	return std::string("Throwing (Act 5): ") + (Arrows ? "with his own damage" : "only the weapon's damage (this D2RLoader can not do more, 1.4.2 or newer can)")
		+ (Throws ? "" : ", nothing without throwing weapons") + (Arrows ? "" : ". Strafe (Act 1) does nothing without a bow");
}
