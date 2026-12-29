// Skorbis QoL Bundle - Left Button Skills: spells, curses, summons and auras that the game lets only the right button have.
//
// 1. skills.txt, column leftskill: while the tables load we set it for the class skills that have it off. Everything else is the game's own: the
//    list at the left button, the host's check, the click. Left out: passives, the two skills that take an item as their target (Telekinesis,
//    Iron Golem: on the left they would act on every item, chest and person you click, and Iron Golem uses the item up), Consume (a click that
//    misses would sacrifice your own demon) and auras that cost mana (Prayer, Sanctuary: the loader's copy may cost none).
// 2. The game turns an aura on only when it is picked for the right button. For the left one the loader's "start an aura" does it, for every
//    player of the game hosted here. An aura on the right and one on the left run at the same time. The same aura from an item goes first: ours
//    would add its level to the item's and pulse beside it.
// 3. A character who had such a skill on the left button gets a mark in his own data (the loader's character data, saved with him). Only for him:
//    switched off again (or one of the two switches), a hotkey from before, or the save, can still put such a skill on the left button. Then the host
//    picks the skill that was there before, or Attack. The host's own check refuses the hotkey, so its left button may never have the skill: only the
//    player's side shows it and casts it. So that side is looked at too, and the host then tells it the right skill again. The hotkeys stay as they are,
//    so they work again when this is switched on again. The mark stays too: nobody can ask the game whether an old hotkey is left. No mark = nothing
//    of this runs.
// All are fixed when the tables load: a change needs a restart. No hook, no address.
#include "qol.h"
#include "settings_model.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/plugin_data.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <map>

namespace {

namespace Data  = D2RL::PluginData;
namespace Fight = D2RL::Combat;
namespace Tab   = D2RL::DataTables;
namespace Unt   = D2RL::Units;

constexpr const char*   Sect      = "left_button";
constexpr std::size_t   MostSkills = 4096;
constexpr std::uint32_t LookEvery = 5;     // host frames, the game runs 25 a second
constexpr std::uint32_t PulseGap  = 150;   // an aura pulses every 50 frames: nothing for this long = it does not run any more
constexpr std::uint32_t RetryGap  = 50;
constexpr std::int32_t  MostLevel = 99;
constexpr std::uint32_t Attack    = 0;     // the row of skills.txt every character has

const D2RL::PluginContext*    Ctx    = nullptr;
const D2RL::DataTableService* Tables = nullptr;
const D2RL::CombatService*    Combat = nullptr;
const D2RL::SkillService*     Skills = nullptr;
const D2RL::UnitService*      Units  = nullptr;
const D2RL::PluginDataService* Store = nullptr;

Tab::TableEditListenerHandle  TableCb = 0;
Fight::ListenerHandle         PulseCb = Fight::InvalidHandle;
D2RL::Threads::CallbackHandle FrameCb = D2RL::Threads::InvalidCallbackHandle, UiCb = D2RL::Threads::InvalidCallbackHandle;
bool                          CanEdit = false, CanAura = false, CanPick = false;

// ---- the table, on the thread that loads it -------------------------------------------------------------------------------------------------------

std::atomic_int Loads {0}, Opened {0}, Failed {0};
std::atomic_bool AurasOn {false};
std::array<std::atomic_bool, MostSkills> LeftAura {};   // by skill: an aura that may be on the left button
std::array<std::atomic_bool, MostSkills> Ours {};       // by skill: opened by us
std::array<std::atomic_bool, MostSkills> Shut {};       // by skill: this module would open it, but is switched off
std::atomic_bool AnyShut {false};

struct Columns {
	Tab::ColumnInfo left {}, charclass {}, passive {}, aura {}, aurastate {}, targetItem {}, targetPet {}, targetOnly {}, mana {}, moreMana {};
	auto Find(const D2RL::PluginContext* context) -> bool {
		const auto one = [&](const char* name, Tab::ColumnInfo& column) {
			column.structSize = Tab::ColumnInfoSize;
			return Tables->getColumnInfo(context, Tab::TableId::Skills, name, &column) == Tab::Result::Success;
		};
		return one("leftskill", left) && one("charclass", charclass) && one("passive", passive) && one("aura", aura) && one("aurastate", aurastate) && one("TargetItem", targetItem)
			&& one("TargetPet", targetPet) && one("TargetableOnly", targetOnly) && one("mana", mana) && one("lvlmana", moreMana);
	}
};
auto Read(const D2RL::PluginContext* context, const Tab::RowView& row, const Tab::ColumnInfo& column) -> std::int64_t {   // -1 = can not be read
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	return Tables->readColumn(context, &row, &column, &value) == Tab::Result::Success ? value.integer : -1;
}

// one row; false = it should have been changed and was not
auto OpenRow(const D2RL::PluginContext* context, const Tab::RowView& row, const Columns& columns, bool spells, bool auras) -> bool {
	const auto cls = Read(context, row, columns.charclass);
	if (cls < 0 || cls >= 0xFF || Read(context, row, columns.passive) != 0 || Read(context, row, columns.targetItem) != 0) return true;   // no class = monsters, scrolls, item skills
	const auto state  = Read(context, row, columns.aurastate);
	const bool isAura = Read(context, row, columns.aura) == 1 && state > 0 && state < 0xFFFF;
	if (Read(context, row, columns.targetPet) == 1 && Read(context, row, columns.targetOnly) == 1) return true;   // Consume
	if (isAura && (Read(context, row, columns.mana) > 0 || Read(context, row, columns.moreMana) > 0)) return true;   // Prayer, Sanctuary
	if (isAura ? !auras : !spells) {
		if (row.rowIndex < MostSkills && Read(context, row, columns.left) == 0) {
			Shut[row.rowIndex].store(true);
			AnyShut.store(true);
		}
		return true;
	}
	if (isAura && row.rowIndex < MostSkills) LeftAura[row.rowIndex].store(true);
	if (Read(context, row, columns.left) != 0) return true;   // it can already
	Tab::ColumnValue on {};
	on.structSize = Tab::ColumnValueSize;
	on.type       = columns.left.type;
	on.integer    = 1;
	if (Tables->writeColumn(context, &row, &columns.left, &on) != Tab::Result::Success) return false;
	++Opened;
	if (row.rowIndex < MostSkills) Ours[row.rowIndex].store(true);
	return true;
}

void __cdecl OnTables(const D2RL::PluginContext* context, const Tab::TableEditEvent*, void*) noexcept {
	++Loads;
	Opened.store(0);
	Failed.store(0);
	AurasOn.store(false);
	AnyShut.store(false);
	for (auto& one : LeftAura) one.store(false);
	for (auto& one : Ours) one.store(false);
	for (auto& one : Shut) one.store(false);
	try {
		if (!CfgBool("bundle", "enabled", true)) return;
		const bool on = CfgBool(Sect, "enabled", true), spells = on && CfgBool(Sect, "spells", true), auras = on && CfgBool(Sect, "auras", true) && CanAura;
		Columns    columns;
		if (!columns.Find(context)) {
			if (!on) return;
			++Failed;
			context->LogInfo("Left Button Skills: a column of skills.txt was not found, nothing is changed.");
			return;
		}
		for (const auto bank : {Tab::Bank::Classic, Tab::Bank::Lod, Tab::Bank::Rotw}) {
			Tab::TableView table {};
			table.structSize = Tab::TableViewSize;
			if (Tables->getTable(context, bank, Tab::TableId::Skills, &table) != Tab::Result::Success) continue;
			for (std::uint32_t i = 0; i < table.rowCount; ++i) {
				Tab::RowView row {};
				row.structSize = Tab::RowViewSize;
				if (Tables->getRow(context, bank, Tab::TableId::Skills, i, &row) == Tab::Result::Success && !OpenRow(context, row, columns, spells, auras)) ++Failed;
			}
		}
		AurasOn.store(auras);
		if (on) context->LogInfo(("Left Button Skills: " + std::to_string(Opened.load()) + " rows of skills.txt changed (all game versions together), " + std::to_string(Failed.load()) + " failed; auras " + (auras ? "too." : "not.")).c_str());
	} catch (...) {
		++Failed;
	}
}

// ---- the aura of the left button, on the host's game thread ------------------------------------------------------------------------------------------

struct Mine {
	std::uint32_t     skill = 0;
	std::int32_t      level = 0;
	Fight::AuraHandle aura  = Fight::InvalidAura;
	std::uint32_t     pulse = 0;       // frame of the last pulse of ours
	std::uint32_t     item  = 0;       // frame of the last pulse of the same aura from an item, 0 = none
	std::uint32_t     next  = 0;       // not before this frame
	std::int32_t      told  = 0;       // what the log knows: the level that is on, -1 = a start that failed
};
std::map<D2RL::UnitHandle, Mine> Players;
std::uint64_t                    Game = 0;
std::uint32_t                    Now  = 0;
std::atomic_int                  Running {0};

struct Left { std::uint32_t skill = 0; std::int32_t level = 0; };   // skill 0 = no aura there
auto AuraOnLeft(const D2RL::PluginContext* context, D2RL::UnitHandle player) -> Left {
	D2RL::Skills::ActiveSkills now {};
	now.structSize = D2RL::Skills::ActiveSkillsSize;
	if (Skills->getActiveSkills(context, player, &now) != Unt::Result::Success) return {};
	const auto skill = now.left.skillId;
	if (skill >= MostSkills || !LeftAura[skill].load() || skill == now.right.skillId) return {};   // the same aura on both: the right one does it
	Left left {skill, 0};
	if (Skills->getSkillLevel(context, player, skill, now.left.ownerItem, D2RL::Skills::LevelKind::Effective, &left.level) != Unt::Result::Success || left.level <= 0) return {};
	left.level = std::min(left.level, MostLevel);
	return left;
}

// false = the loader is busy with it: it still runs, the handle stays for the next look
auto Stop(const D2RL::PluginContext* context, Mine& mine) -> bool {
	if (mine.aura != Fight::InvalidAura && Combat->stopAura(context, mine.aura) == Fight::Result::Busy) return false;
	mine.aura = Fight::InvalidAura;
	return true;
}

void Start(const D2RL::PluginContext* context, D2RL::UnitHandle player, Mine& mine) {
	Fight::AuraStartRequest request {};
	request.structSize = Fight::AuraStartRequestSize;
	request.unit       = player;
	request.skillId    = mine.skill;
	request.level      = mine.level;
	mine.pulse = Now;   // the first pulse comes inside the call
	mine.next  = Now + RetryGap;
	const auto result = Combat->startAura(context, &request, &mine.aura);
	if (result != Fight::Result::Success) mine.aura = Fight::InvalidAura;
	const std::int32_t news = result == Fight::Result::Success ? mine.level : -1;
	if (news != mine.told) {
		context->LogInfo(("Left Button Skills: aura " + std::to_string(mine.skill) + " level " + std::to_string(mine.level)
			+ (result == Fight::Result::Success ? " is on." : " did not start (" + std::to_string(static_cast<std::uint32_t>(result)) + "), next try in 2 seconds.")).c_str());
	}
	mine.told = news;
}

// the living players of this game
auto Living(const D2RL::PluginContext* context) -> std::vector<D2RL::UnitHandle> {
	Unt::UnitQuery query {};
	query.structSize = Unt::UnitQuerySize;
	query.flags      = Unt::SkipPlayerHelpers;
	query.kindMask   = Unt::KindPlayer;
	query.classId    = Unt::InvalidUnitId;
	query.owner      = D2RL::InvalidUnitHandle;
	query.center     = D2RL::InvalidUnitHandle;
	std::vector<D2RL::Lifecycle::UnitIdentity> found;
	const auto visit = [](const D2RL::PluginContext*, const Unt::UnitInfo* info, void* to) noexcept -> Unt::Visit {
		try {
			if ((info->flags & Unt::UnitDeadOrDying) == 0) static_cast<std::vector<D2RL::Lifecycle::UnitIdentity>*>(to)->push_back(info->identity);
			return Unt::Visit::Continue;
		} catch (...) {
			return Unt::Visit::Stop;
		}
	};
	(void)Units->forEachUnit(context, &query, visit, &found, nullptr);
	std::vector<D2RL::UnitHandle> players;
	for (const auto& who : found) {
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		if (Units->handleFromIdentity(context, &who, &unit) == Unt::Result::Success && unit != D2RL::InvalidUnitHandle) players.push_back(unit);
	}
	return players;
}

// ---- the mark, and switched off: such a skill does not stay on the left button. Only the player of this PC, only as host; a guest is left alone. ---------------

constexpr const char* MarkKey = "left_button";   // in the character's own data
enum class Mark { Unknown, None, There };
struct Before {
	Mark                      mark  = Mark::Unknown;
	int                       tries = 0;       // to read or write the mark
	std::uint64_t             game  = 0;
	D2RL::Skills::ActiveSkill skill {D2RL::Skills::NoSkill, 0, D2RL::InvalidUnitHandle};   // the last one that may be there
	D2RL::Skills::ActiveSkill back {D2RL::Skills::NoSkill, 0, D2RL::InvalidUnitHandle};   // TellAgain: the right one, still to be put back in place of helper
	std::uint32_t             helper = D2RL::Skills::NoSkill;
	std::uint32_t             since = 0;
	int                       times = 0;       // in this minute
	bool                      stop  = false;   // not again in this game
	std::uint32_t             told  = D2RL::Skills::NoSkill;   // the log knows this one
} Last;

// the table as it is now: another plugin or a mod may have opened the skill after us
auto IsShut(const D2RL::PluginContext* context, std::uint32_t skill) -> bool {
	Unt::SessionInfo session {};
	session.structSize = Unt::SessionInfoSize;
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	Tab::ColumnInfo left {};
	left.structSize = Tab::ColumnInfoSize;
	return Units->getSessionInfo(context, &session) == Unt::Result::Success && Tables->getRow(context, session.bank, Tab::TableId::Skills, skill, &row) == Tab::Result::Success
		&& Tables->getColumnInfo(context, Tab::TableId::Skills, "leftskill", &left) == Tab::Result::Success && Read(context, row, left) == 0;
}

// The player's side, UI thread. Watched = the game (its number) in which a character with the mark plays while skills are shut, 0 = none.
std::atomic<std::uint64_t> Watched {0};
std::atomic<std::uint32_t> Seen {D2RL::Skills::NoSkill};   // the skill that is shut and stands on his left button, for the host
void __cdecl OnUi(const D2RL::PluginContext* context, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	const auto game = Watched.load();
	if (event == nullptr || game == 0 || (event->flags & D2RL::Threads::ClientUpdateInGame) == 0 || event->generation != game) return;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Skills::ActiveSkills now {};
	now.structSize = D2RL::Skills::ActiveSkillsSize;
	if (Units->getLocalPlayer(context, &player) != Unt::Result::Success || Skills->getActiveSkills(context, player, &now) != Unt::Result::Success) return;
	const auto skill = now.left.skillId;
	Seen.store(skill < MostSkills && Shut[skill].load() ? skill : D2RL::Skills::NoSkill);
}

// The other skills of his that may be on the left button, not "than" (and not row 5, the swing of the left hand).
auto Others(const D2RL::PluginContext* context, D2RL::UnitHandle player, std::uint32_t than) -> std::vector<D2RL::Skills::ActiveSkill> {
	struct Found { std::uint32_t than; std::vector<D2RL::Skills::ActiveSkill> list; } found {than, {}};
	const auto visit = [](const D2RL::PluginContext*, const D2RL::Skills::SkillEntry* entry, void* to) noexcept -> Unt::Visit {
		try {
			auto& out = *static_cast<Found*>(to);
			if (entry->skillId != out.than && entry->skillId != 5 && entry->effectiveLevel > 0 && entry->ownerItem == D2RL::InvalidUnitHandle) out.list.push_back({entry->skillId, 0, entry->ownerItem});
			return Unt::Visit::Continue;
		} catch (...) {
			return Unt::Visit::Stop;
		}
	};
	(void)Skills->forEachSkill(context, player, visit, &found, nullptr);
	Unt::SessionInfo session {};
	session.structSize = Unt::SessionInfoSize;
	Tab::ColumnInfo left {};
	left.structSize = Tab::ColumnInfoSize;
	if (Units->getSessionInfo(context, &session) != Unt::Result::Success || Tables->getColumnInfo(context, Tab::TableId::Skills, "leftskill", &left) != Tab::Result::Success) return {};
	std::erase_if(found.list, [&](const D2RL::Skills::ActiveSkill& one) {
		Tab::RowView row {};
		row.structSize = Tab::RowViewSize;
		return Tables->getRow(context, session.bank, Tab::TableId::Skills, one.skillId, &row) != Tab::Result::Success || Read(context, row, left) != 1;
	});
	return found.list;
}
// The host has the right skill, only the player's side shows another one. To choose the same skill again may change nothing and send nothing, so the
// host takes another one first and then goes back. The loader busy at the way back: Last.back keeps the right one until it is there.
auto TellAgain(const D2RL::PluginContext* context, D2RL::UnitHandle player, const D2RL::Skills::ActiveSkill& skill) -> Fight::Result {
	const auto pick = [&](const D2RL::Skills::ActiveSkill& one) { return Combat->setActiveSkill(context, player, Fight::SkillHand::Left, one.skillId, one.ownerItem); };
	auto       helper = D2RL::Skills::NoSkill;
	for (const auto& other : Others(context, player, skill.skillId)) {
		const auto there = pick(other);
		if (there == Fight::Result::Busy) return there;
		if (there != Fight::Result::Success) continue;
		helper = other.skillId;
		break;
	}
	const auto back = pick(skill);
	if (back == Fight::Result::Busy && helper != D2RL::Skills::NoSkill) {
		Last.back   = skill;
		Last.helper = helper;
	}
	return back;
}

// one look at the left button: with a skill of ours there the character gets the mark; with the mark a skill that is shut now goes away
void PickBefore(const D2RL::PluginContext* context, const D2RL::Threads::HostFrameEvent& event) {
	if (event.generation != Last.game) {
		Last      = {};
		Last.game = event.generation;
		Seen.store(D2RL::Skills::NoSkill);
	}
	Watched.store(!Last.stop && Last.mark == Mark::There && AnyShut.load() ? event.generation : 0);
	const bool opened = Opened.load() > 0, shut = AnyShut.load();
	if (Last.stop || (Last.mark == Mark::None && !opened) || (Last.mark == Mark::There && !shut)) return;   // nothing to do in this game
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	if (Last.mark == Mark::Unknown) {
		D2RL::PlayerHandle who = D2RL::InvalidPlayerHandle;
		if (Units->getLocalPlayer(context, &player) != Unt::Result::Success || Units->toPlayerHandle(context, player, &who) != Unt::Result::Success) return;
		const Data::Target character {Data::TargetSize, Data::Scope::Character, 0, 0, who};
		std::uint32_t size = 0;
		const auto r = Store->getData(context, &character, MarkKey, nullptr, 0, &size);
		if (r == Data::Result::BufferTooSmall || r == Data::Result::Success) Last.mark = Mark::There;
		else if (r == Data::Result::NotFound) Last.mark = Mark::None;
		else if (++Last.tries >= 50) {   // his data can not be read: leave everything alone in this game
			Last.stop = true;
			context->LogInfo(("Left Button Skills: the character's data can not be read (" + std::to_string(static_cast<std::uint32_t>(r)) + "), old hotkeys are left alone in this game.").c_str());
		}
		if (Last.mark == Mark::There && shut) context->LogInfo("Left Button Skills: switched off, and this character had such a skill on the left button: old hotkeys for it are put right.");
		return;
	}
	Unt::UnitInfo    info {};
	info.structSize = Unt::UnitInfoSize;
	D2RL::Skills::ActiveSkills now {};
	now.structSize = D2RL::Skills::ActiveSkillsSize;
	if (Units->getLocalPlayer(context, &player) != Unt::Result::Success || Units->getUnitInfo(context, player, &info) != Unt::Result::Success || (info.flags & Unt::UnitDeadOrDying) != 0
		|| Skills->getActiveSkills(context, player, &now) != Unt::Result::Success || now.left.skillId == D2RL::Skills::NoSkill) return;
	const auto seen  = Seen.exchange(D2RL::Skills::NoSkill);
	auto       skill = now.left.skillId;
	if (Last.mark == Mark::None) {
		D2RL::PlayerHandle who = D2RL::InvalidPlayerHandle;
		if (skill >= MostSkills || !Ours[skill].load() || Units->toPlayerHandle(context, player, &who) != Unt::Result::Success) return;
		const Data::Target character {Data::TargetSize, Data::Scope::Character, 0, 0, who};
		constexpr std::uint8_t one = 1;
		const auto r = Store->setData(context, &character, MarkKey, &one, sizeof(one));
		if (r == Data::Result::Success) Last.mark = Mark::There;
		else if (++Last.tries >= 50) {
			Last.stop = true;
			context->LogInfo(("Left Button Skills: the mark in the character's data could not be written (" + std::to_string(static_cast<std::uint32_t>(r)) + "). Switched off later, old hotkeys still work.").c_str());
		}
		return;
	}
	if (Last.back.skillId != D2RL::Skills::NoSkill) {
		if (skill == Last.helper) {
			const auto back = Combat->setActiveSkill(context, player, Fight::SkillHand::Left, Last.back.skillId, Last.back.ownerItem);
			if (back == Fight::Result::Busy) return;   // in the next look
			if (back == Fight::Result::Success) {
				Last.skill = Last.back;
				context->LogInfo(("Left Button Skills: switched off, skill " + std::to_string(Last.back.skillId) + " is on the left button again.").c_str());
			}
			Last.back.skillId = D2RL::Skills::NoSkill;   // gone: then the helper stays, it may be there
			return;
		}
		Last.back.skillId = D2RL::Skills::NoSkill;   // he has chosen another one himself
	}
	const bool host = skill < MostSkills && Shut[skill].load() && IsShut(context, skill);
	if (!host) {
		Last.skill = now.left;
		if (seen >= MostSkills || !IsShut(context, seen)) return;
		skill = seen;
	}
	auto result = Fight::Result::NotFound;
	auto picked = Last.skill;
	if (!host) result = TellAgain(context, player, picked);
	else if (picked.skillId != D2RL::Skills::NoSkill) result = Combat->setActiveSkill(context, player, Fight::SkillHand::Left, picked.skillId, picked.ownerItem);
	if (result != Fight::Result::Success && result != Fight::Result::Busy) {   // nothing known yet (the save had it), or that skill is gone
		picked = {Attack, 0, D2RL::InvalidUnitHandle};
		result = Combat->setActiveSkill(context, player, Fight::SkillHand::Left, Attack, D2RL::InvalidUnitHandle);
	}
	if (result == Fight::Result::Busy) return;   // in the next look
	if (event.frame - Last.since > 25 * 60) {
		Last.since = event.frame;
		Last.times = 0;
	}
	Last.stop = result != Fight::Result::Success || ++Last.times >= 120;   // never a fight with the game or another plugin
	if (skill == Last.told && !Last.stop) return;
	Last.told = skill;
	context->LogInfo(("Left Button Skills: switched off, skill " + std::to_string(skill) + " can not stay on the left button. " + (result == Fight::Result::Success
		? "Skill " + std::to_string(picked.skillId) + " is there again" : "The loader did not change it (" + std::to_string(static_cast<std::uint32_t>(result)) + ")") + (Last.stop ? ", not again in this game." : ".")).c_str());
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Threads::HostFrameEvent* event, void*) noexcept {
	if (event == nullptr) return;
	try {
		if (CanPick && (AnyShut.load() || Opened.load() > 0) && CfgBool("bundle", "enabled", true)) PickBefore(context, *event);
	} catch (...) {
	}
	if (!AurasOn.load() && Players.empty()) return;
	try {
		if (event->generation != Game) {   // a new game: the old handles are gone with the old one
			Game = event->generation;
			Players.clear();
		}
		Now = std::max(event->frame, 1U);
		const auto living = AurasOn.load() ? Living(context) : std::vector<D2RL::UnitHandle> {};
		for (auto it = Players.begin(); it != Players.end();) {
			const bool here = std::find(living.begin(), living.end(), it->first) != living.end();
			it = here || !Stop(context, it->second) ? std::next(it) : Players.erase(it);
		}
		int running = 0;
		for (const auto player : living) {
			const auto left = AuraOnLeft(context, player);
			auto&      mine = Players[player];
			const bool gear = mine.item != 0 && Now - mine.item < PulseGap;
			if (mine.aura != Fight::InvalidAura && (left.skill != mine.skill || left.level != mine.level || gear || Now - mine.pulse > PulseGap) && !Stop(context, mine)) {
				++running;
				continue;
			}
			if (left.skill != mine.skill) mine = {};
			mine.skill = left.skill;
			mine.level = left.level;
			if (left.skill != 0 && mine.aura == Fight::InvalidAura && !gear && Now >= mine.next) Start(context, player, mine);
			running += mine.aura != Fight::InvalidAura ? 1 : 0;
		}
		Running.store(running);
	} catch (...) {
	}
}

void __cdecl OnPulse(const D2RL::PluginContext*, Fight::AuraTickEvent* event, void*) noexcept {
	if (event == nullptr) return;
	const auto it = Players.find(event->unit);
	if (it == Players.end() || it->second.skill != event->skillId) return;
	if (event->source == Fight::AuraSource::Item) it->second.item = Now;
	if (event->source == Fight::AuraSource::Plugin) it->second.pulse = Now;
}

// ---- settings ---------------------------------------------------------------------------------------------------------------------------------

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		R(B("Spells, curses and summons", Sect, "spells", "true")),
		R(B("Auras", Sect, "auras", "true")),
		X("Use a skill with a click on a monster, or Shift + click."),
		X("Clicks on the ground, items and people work as always."),
		X("Not: Telekinesis, Iron Golem, Consume, Prayer, Sanctuary."),
		X("An aura on the left runs beside the one on the right:"),
		X("two auras at once make the game a lot easier. The left"),
		X("button then only walks, it does not attack."),
		X("An item with the same aura counts instead of the left one."),
		X("Switched off again, old hotkeys for these skills do not"),
		X("change the left button any more, in your own game."),
		X("In multiplayer all players need the same choice here."),
	};
}
auto Note() -> const char* { return CanEdit ? nullptr : "Does not work with this D2RLoader version"; }

}  // namespace

void LeftButtonSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Left Button Skills",
		.desc = "Spells and auras on the left button",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.restart = true,
		.items = Items,
		.note = Note,
	});
}

auto LeftButtonStatus() -> std::string {
	if (!CanEdit) return "Left Button Skills: off: needs D2RLoader 1.4.2 or newer";
	const bool wanted = CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true);
	if (Loads.load() == 0) return std::string("Left Button Skills: ") + (wanted ? "on, starts with the game's tables" : "off");
	const bool active = Opened.load() > 0 || AurasOn.load();
	const std::string watch = Watched.load() != 0 ? ", old hotkeys of this character are put right" : "";
	return std::string("Left Button Skills: ") + (active ? "on, " + std::to_string(Opened.load()) + " rows changed, " + std::to_string(Running.load()) + " auras of left buttons run" : "off") + watch
		+ (Failed.load() > 0 ? ", " + std::to_string(Failed.load()) + " failed" : "") + (active != wanted ? " (the settings say something else: restart Diablo II)" : "");
}

auto LeftButtonInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceWriteColumnFieldEnd)) return false;
	if (Threads != nullptr && D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceUnregisterCallbackFieldEnd) && D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd)
		&& context->QueryService(&Units) == D2RL::ServiceQueryResult::Success && D2RL::HasUnitServiceField(Units, D2RL::UnitServiceForEachUnitFieldEnd)
		&& context->QueryService(&Skills) == D2RL::ServiceQueryResult::Success && D2RL::HasSkillServiceField(Skills, D2RL::SkillServiceGetActiveSkillsFieldEnd)
		&& context->QueryService(&Combat) == D2RL::ServiceQueryResult::Success && D2RL::HasCombatServiceField(Combat, D2RL::CombatServiceStopAuraFieldEnd)) {
		Fight::AuraTickListener pulse {};
		pulse.structSize = Fight::AuraTickListenerSize;
		pulse.callback   = OnPulse;
		D2RL::Threads::HostFrameCallbackRegistration frame {};
		frame.structSize  = D2RL::Threads::HostFrameCallbackRegistrationSize;
		frame.everyFrames = LookEvery;
		frame.callback    = OnFrame;
		CanAura = Combat->registerAuraTickListener(context, &pulse, &PulseCb) == Fight::Result::Success
			&& Threads->registerHostFrameCallback(context, &frame, &FrameCb) == D2RL::Threads::Result::Success;
		D2RL::Threads::ClientUpdateCallbackRegistration update {};
		update.structSize    = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
		update.minIntervalMs = 100;
		update.callback      = OnUi;
		CanPick = CanAura && D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd)
			&& Threads->registerClientUpdateCallback(context, &update, &UiCb) == D2RL::Threads::Result::Success && D2RL::HasCombatServiceField(Combat, D2RL::CombatServiceSetActiveSkillFieldEnd) && context->QueryService(&Store) == D2RL::ServiceQueryResult::Success
			&& D2RL::HasPluginDataServiceField(Store, D2RL::PluginDataServiceGetDataFieldEnd);
	}
	if (!CanAura) context->LogInfo("Left Button Skills: auras stay on the right button, this D2RLoader can not start one.");
	const Tab::TableEditListener edit {Tab::TableEditListenerSize, 0, 0, 0, OnTables, nullptr};
	CanEdit = Tables->registerTableEditListener(context, &edit, &TableCb) == Tab::Result::Success;
	return CanEdit;
}

void LeftButtonUnload() noexcept {
	if (TableCb != 0) (void)Tables->unregisterTableEditListener(Ctx, TableCb);
	if (FrameCb != D2RL::Threads::InvalidCallbackHandle) (void)Threads->unregisterCallback(Ctx, FrameCb);
	if (UiCb != D2RL::Threads::InvalidCallbackHandle) (void)Threads->unregisterCallback(Ctx, UiCb);
	if (PulseCb != Fight::InvalidHandle) (void)Combat->unregisterListener(Ctx, PulseCb);
	TableCb = 0;
	FrameCb = UiCb = D2RL::Threads::InvalidCallbackHandle;
	PulseCb = Fight::InvalidHandle;
	CanEdit = CanAura = CanPick = false;   // the loader ends the auras of a plugin that unloads
}
