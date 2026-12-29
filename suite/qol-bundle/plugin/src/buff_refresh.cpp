// Skorbis QoL Bundle - Buff Refresh ([buff_refresh], on at first): your buff cast again at a lower level keeps the better one and starts its time anew.
//
// The better buff keeps all its numbers, only its end moves: it gets its own full time again, the time it had when it was cast ([S] 2026-12-27). When that
// cast was not seen (the module was off): the time of the new cast, never less than what is left. The game does it in three ways,
// so there are three here (class Way, read in the game's code, D2R 3.4.95032):
//   Refuse  the game asks the loader, sees the higher level and refuses. We only move the end afterwards.
//   Self    the game takes the old one off first, then the new one goes on (armors, Fade, Burst of Speed, hexes ...). So we answer the cast before that:
//           it is paid as always, but its effect is left out. The better buff is never touched.
//   Shout   the game writes the new numbers into the old buff, on the one who shouts and on everybody a missile of the shout meets, and asks nobody.
//           The others: we let the missile pass who has the better one. The one who shouts: there is no way in between, so the old numbers are written back
//           in the same moment, before anything goes to a screen, and life, mana and stamina that were cut with them.
// What is weaker: a lower level, and no number of the new cast (the game's own formulas for the one who casts: synergies, masteries) is better than what
// is there. A shout keeps no level, there only the numbers count, and with the same numbers (Battle Command) the time. Is one number better, the game
// does it as always. The same level or a higher one, another skill, buffs without an end (Bone Armor, Cyclone Armor, Psychic Ward), auras, curses, poison, shrines: as the game does it.
// Whose: cast by a player (from an item too), on himself, his party, his mercenaries and summons; the better one must come from a player too.
// A mercenary's casts do not count: he shouts by himself, and your Battle Orders would never end. A cast an item does by itself (Fade of Treachery) leaves
// the better one alone, but does not start its time anew either.
// Host only (single player or the host of a TCP/IP game, for all players in it), no hook. The Status HUD (UI Bundle) reads the end from the same state.
#include "qol.h"
#include "settings_model.h"
#include "timed_states.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/threads.h>

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace Fight = D2RL::Combat;
namespace Life  = D2RL::Lifecycle;
namespace Sta   = D2RL::Stats;
namespace Tab   = D2RL::DataTables;
namespace Unt   = D2RL::Units;

constexpr const char*   Sect      = "buff_refresh";
constexpr int           MostTries = 5;     // the loader may be busy with the unit
constexpr std::size_t   MostWait  = 256, MostGivers = 1024, MostShouts = 64;
constexpr int           StatSlots = 6;     // aurastat1 to aurastat6
constexpr std::uint32_t LifeStat = 6, ManaStat = 8, StaminaStat = 10, SkillStat = 350, LevelStat = 351;   // rows of itemstatcost.txt; the last two: who made this state

enum class Way { Refuse, Self, Shout };
struct Kind { std::uint32_t skill; Way way; const char* name; };   // rows of skills.txt: buffs with a time; some hit monsters by themselves, but they are cast as a buff
constexpr Kind Kinds[] = {
	{52, Way::Refuse, "Enchant"}, {57, Way::Refuse, "Thunder Storm"}, {58, Way::Refuse, "Energy Shield"}, {277, Way::Refuse, "Blade Shield"}, {408, Way::Refuse, "Cold Enchant"},
	{409, Way::Refuse, "Lightning Enchant"},
	{40, Way::Self, "Frozen Armor"}, {50, Way::Self, "Shiver Armor"}, {60, Way::Self, "Chilling Armor"}, {117, Way::Self, "Holy Shield"}, {249, Way::Self, "Armageddon"}, {250, Way::Self, "Hurricane"},
	{258, Way::Self, "Burst of Speed"}, {267, Way::Self, "Fade"}, {278, Way::Self, "Venom"}, {385, Way::Self, "Hex Bane"}, {386, Way::Self, "Hex Siphon"}, {389, Way::Self, "Hex Purge"},
	{138, Way::Shout, "Shout"}, {149, Way::Shout, "Battle Orders"}, {155, Way::Shout, "Battle Command"},
};
auto KindOf(std::uint32_t skill) noexcept -> const Kind* {
	for (const auto& kind : Kinds) if (kind.skill == skill) return &kind;
	return nullptr;
}

const D2RL::PluginContext*    Ctx    = nullptr;
const D2RL::DataTableService* Tables = nullptr;
const D2RL::SkillService*     Skills = nullptr;
std::string                   Status = "off: not started";
bool                          Ready  = false;
Fight::ListenerHandle         StateCb = Fight::InvalidHandle, StartCb = Fight::InvalidHandle, CastCb = Fight::InvalidHandle, DoneCb = Fight::InvalidHandle, MissileCb = Fight::InvalidHandle;

auto On() noexcept -> bool { return Ready && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }

// everything below: host game thread

struct Wait { Life::UnitIdentity unit; std::uint64_t list; int frames; std::uint32_t skill; int tries; };
std::vector<Wait> Waiting;
struct Voice {   // the last shout of somebody: his missiles are on their way
	D2RL::UnitHandle caster;
	std::uint32_t    skill, missile, state;
	int              level, frames;
	bool             player, renew;   // renew = no item did it by itself
	std::map<D2RL::UnitHandle, bool> met;   // true = the missile passes him
};
std::vector<Voice> Shouts;
std::map<std::pair<std::uint64_t, std::uint32_t>, bool> Givers;   // by unit and skill: the shout that is on him came from a player. The game keeps the name of the first one who shouted
struct Before { bool open = false; D2RL::UnitHandle caster = D2RL::InvalidUnitHandle; std::uint32_t skill = 0; int frames = 0; SkStates::List old; Sta::StatVitals vitals {}; bool renew = true, late = false; } Own;   // a shout is on, this is what the one who shouts had
std::map<std::pair<D2RL::UnitHandle, std::uint32_t>, bool> Procs;   // Way::Refuse, by caster and skill: did an item do the last cast by itself? The state's own notice does not say
std::map<std::pair<std::uint64_t, std::uint32_t>, int> FullTime;   // by unit and skill: how long the buff that is on him lasts from its cast on, in frames
std::uint64_t Game = 0;

void Forget() {
	Waiting.clear();
	Shouts.clear();
	Givers.clear();
	FullTime.clear();
	Procs.clear();
	Own = {};
}
// false = no game hosted here
auto SameGame(Unt::SessionInfo& session) -> bool {
	if (!SkStates::Hosted(session)) return false;
	if (session.generation != Game) Forget();   // of another game: the loader has thrown our call away
	Game = session.generation;
	return true;
}

// ---- the end is moved after the cast: inside the notice the loader still holds the state --------------------------------------------------------------

void __cdecl Move(const D2RL::PluginContext*, void*) noexcept;
void Queue(const Wait& one) {
	if (Waiting.size() >= MostWait) return;
	const bool first = Waiting.empty();
	Waiting.push_back(one);
	if (first && Threads->runOnGameThread(Ctx, Move, nullptr) != D2RL::Threads::Result::Success) Waiting.clear();
}
void Renew(const Life::UnitIdentity& unit, std::uint64_t list, int frames, std::uint32_t skill) {
	Unt::SessionInfo session {};
	if (list != 0 && frames > 0 && SameGame(session)) Queue({unit, list, frames, skill, 0});
}
auto NameOf(std::uint32_t skill) -> std::string { return KindOf(skill) != nullptr ? KindOf(skill)->name : "skill " + std::to_string(skill); }
auto StatIn(const SkStates::List& list, std::uint32_t stat) -> int {   // 0 = not there
	const auto it = std::find_if(list.stats.begin(), list.stats.end(), [&](const auto& one) { return one.statId == stat && one.layer == 0; });
	return it != list.stats.end() ? it->value : 0;
}
// -1 = not known: a shout keeps none
auto LevelOf(const SkStates::List& list, std::uint32_t skill) -> int {
	if (list.skill == skill && list.level > 0) return list.level;
	return StatIn(list, SkillStat) == static_cast<int>(skill) && StatIn(list, LevelStat) > 0 ? StatIn(list, LevelStat) : -1;
}
auto Stays(std::uint32_t skill, int level) -> std::string { return "Buff Refresh: " + NameOf(skill) + (level > 0 ? " stays at level " + std::to_string(level) : " stays as strong as it was"); }

struct News { std::uint32_t skill; int level, was, now, count; };
void __cdecl Move(const D2RL::PluginContext*, void*) noexcept {
	try {
		const auto        list = std::exchange(Waiting, {});
		std::vector<News> news;   // one shout reaches many: one line in the log for all of them
		Unt::SessionInfo  session {};
		if (!Ready || !SkStates::Hosted(session) || session.generation != Game) return;
		for (auto one : list) {
			const auto unit  = SkStates::HandleOf(one.unit);
			const auto lists = SkStates::ListsOf(unit);
			const auto buff  = std::find_if(lists.begin(), lists.end(), [&](const SkStates::List& it) { return it.id == one.list; });
			if (buff == lists.end() || buff->frames == SkStates::NoEnd || buff->frames >= one.frames) continue;   // gone, replaced after all, or it lasts longer anyway
			const auto done = SkStates::Combat->setTimedStateExpiry(Ctx, unit, one.list, static_cast<std::uint32_t>(one.frames));
			if (done == Fight::Result::Busy && ++one.tries < MostTries) {
				Queue(one);
				continue;
			}
			if (done != Fight::Result::Success) {
				SkStates::Changed("Buff Refresh: the time of " + NameOf(one.skill) + " could not be set, result " + std::to_string(static_cast<unsigned>(done)));
				continue;
			}
			const int  level = LevelOf(*buff, one.skill);
			const auto same  = std::find_if(news.begin(), news.end(), [&](const News& it) { return it.skill == one.skill && it.level == level && it.now == one.frames; });
			if (same != news.end()) ++same->count;
			else news.push_back({one.skill, level, buff->frames, one.frames, 1});
		}
		for (const auto& one : news)
			SkStates::Changed(Stays(one.skill, one.level) + ", time " + SkStates::Seconds(one.was) + " -> " + SkStates::Seconds(one.now) + (one.count > 1 ? ", on " + std::to_string(one.count) + " units" : ""));
	} catch (...) {
	}
}

// ---- which cast is a weaker one -----------------------------------------------------------------------------------------------------------------------

auto Cell(const Tab::RowView& row, const char* name) -> int {   // -1 = none
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	if (Tables->getColumnInfo(Ctx, Tab::TableId::Skills, name, &column) != Tab::Result::Success) return -1;
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	return Tables->readColumn(Ctx, &row, &column, &value) == Tab::Result::Success && value.integer >= 0 && value.integer < 0x7FFF ? static_cast<int>(value.integer) : -1;
}
auto SkillRow(Tab::Bank bank, std::uint32_t skill, Tab::RowView& row) -> bool {
	row            = {};
	row.structSize = Tab::RowViewSize;
	return Tables->findRowById(Ctx, bank, Tab::TableId::Skills, skill, &row) == Tab::Result::Success;
}
auto Calc(D2RL::UnitHandle caster, std::uint32_t skill, int level, D2RL::Skills::SkillCalcField field, int& value) -> bool {
	return Skills->evaluateSkillCalc(Ctx, caster, skill, level, field, &value) == Unt::Result::Success;
}

enum class New { Weaker, Same, Better };   // the numbers of the new cast; Better = at least one is, or they can not be read
auto Compare(Tab::Bank bank, D2RL::UnitHandle caster, std::uint32_t skill, int level, const SkStates::List& old) -> New {
	Tab::RowView row {};
	if (!SkillRow(bank, skill, row)) return New::Better;
	auto result = New::Same;
	for (int slot = 0; slot < StatSlots; ++slot) {
		const int  stat = Cell(row, ("aurastat" + std::to_string(slot + 1)).c_str());
		const auto has  = std::find_if(old.stats.begin(), old.stats.end(), [&](const auto& one) { return static_cast<int>(one.statId) == stat && one.layer == 0; });
		if (stat < 0 || has == old.stats.end()) continue;   // not in this state: a number of the skill for something else
		int        value = 0;
		const auto field = static_cast<D2RL::Skills::SkillCalcField>(static_cast<std::uint32_t>(D2RL::Skills::SkillCalcField::AuraStatCalc1) + static_cast<std::uint32_t>(slot));
		if (!Calc(caster, skill, level, field, value) || (has->value < 0 ? value < has->value : value > has->value)) return New::Better;   // a number below zero (Hex Bane) is stronger the lower it is
		if (value != has->value) result = New::Weaker;
	}
	return result;
}
// true = the old one is to stay
auto Keep(Tab::Bank bank, D2RL::UnitHandle caster, std::uint32_t skill, int level, int frames, const SkStates::List& old) -> bool {
	const int  has   = LevelOf(old, skill);
	const auto cast  = has >= 0 && level >= has ? New::Better : Compare(bank, caster, skill, level, old);
	if (has < 0) return cast == New::Weaker || (cast == New::Same && old.frames > frames);
	if (cast == New::Better && level < has)
		SkStates::Changed("Buff Refresh: " + NameOf(skill) + " level " + std::to_string(level) + " is not weaker than level " + std::to_string(has) + " in every number, the game decides");
	return level < has && cast != New::Better;
}

auto Key(const Life::UnitIdentity& unit, std::uint32_t skill) -> std::pair<std::uint64_t, std::uint32_t> { return {static_cast<std::uint64_t>(unit.type) << 32 | unit.id, skill}; }
// a buff goes on for so long; 0 = not known
void Lasts(const Life::UnitIdentity& unit, std::uint32_t skill, int frames) {
	if (FullTime.size() >= MostGivers) FullTime.clear();
	if (frames > 0) FullTime[Key(unit, skill)] = frames;
	else FullTime.erase(Key(unit, skill));
}
// the full time of the better buff that stays, at least that of the weaker cast
auto FullAgain(const Life::UnitIdentity& unit, std::uint32_t skill, int frames) -> int {
	const auto full = FullTime.find(Key(unit, skill));
	return full != FullTime.end() ? (std::max)(full->second, frames) : frames;
}
void Landed(const Life::UnitIdentity& unit, std::uint32_t skill, bool player, int frames) {
	Lasts(unit, skill, frames);
	if (Givers.size() >= MostGivers) Givers.clear();
	Givers[Key(unit, skill)] = player;
}
// a buff with an end, given by a player
auto Ours(const Life::UnitIdentity& unit, std::uint32_t skill, const SkStates::List& one) -> bool {
	if (one.frames == SkStates::NoEnd || one.frames <= 0) return false;
	const auto giver = Givers.find(Key(unit, skill));
	return giver != Givers.end() ? giver->second : one.source.type != Life::UnitType::Monster;
}
auto Find(D2RL::UnitHandle unit, std::uint32_t state, SkStates::List& out) -> bool {
	for (auto& one : SkStates::ListsOf(unit)) {
		if (one.state != state) continue;
		out = std::move(one);
		return true;
	}
	return false;
}

// a cast begins; the state of Thunder Storm and Blade Shield comes in this step already
void Mark(const Fight::SkillCastIdentity& cast) {
	Unt::SessionInfo session {};
	if (!SameGame(session)) return;
	if (Procs.size() >= MostGivers) Procs.clear();
	Procs[{cast.caster, cast.skillId}] = cast.source == Fight::SkillSource::ItemProc;
}
auto IsProc(D2RL::UnitHandle caster, std::uint32_t skill) -> bool {
	const auto it = Procs.find({caster, skill});
	return it != Procs.end() && it->second;
}
void __cdecl OnStart(const D2RL::PluginContext*, Fight::SkillStartEvent* event, void*) noexcept {
	if (event == nullptr) return;
	const auto* const kind = KindOf(event->cast.skillId);
	if (kind == nullptr || kind->way != Way::Refuse || !On()) return;
	try {
		Mark(event->cast);
	} catch (...) {
	}
}

// ---- Refuse: the loader's notice before a state goes on ----------------------------------------------------------------------------------------------

void __cdecl OnState(const D2RL::PluginContext*, Fight::TimedStateEvent* event, void*) noexcept {
	if (event == nullptr || !Fight::HasTimedStateEventField(event, Fight::TimedStateEventReplaceCurseListFieldEnd) || event->origin != Fight::Origin::Native || event->action != Fight::StateAction::Native
		|| event->isCurse != 0 || event->duration <= 0 || event->source.type != Life::UnitType::Player) return;
	const auto* const kind = KindOf(event->skillId);
	if (kind == nullptr || kind->way != Way::Refuse || !On()) return;
	try {
		Unt::SessionInfo session {};
		if (event->hasExisting == 0 || event->existingLevel <= event->level) {   // this one goes on
			if (SameGame(session)) Lasts(event->target, event->skillId, event->duration);
			return;
		}
		const auto       target = SkStates::HandleOf(event->target), caster = SkStates::HandleOf(event->source);
		if (target == D2RL::InvalidUnitHandle || caster == D2RL::InvalidUnitHandle || (event->target.type != Life::UnitType::Player && !SkStates::IsHelper(target)) || !SameGame(session)) return;
		const auto lists = SkStates::ListsOf(target);
		const auto old   = std::find_if(lists.begin(), lists.end(), [&](const SkStates::List& one) { return one.id == event->replaceList; });
		if (old == lists.end() || old->skill != event->skillId || !Ours(event->target, event->skillId, *old) || !Keep(session.bank, caster, event->skillId, event->level, event->duration, *old)) return;
		if (!IsProc(caster, event->skillId)) Renew(event->target, old->id, FullAgain(event->target, event->skillId, event->duration), event->skillId);
	} catch (...) {
	}
}

// ---- Self and Shout: before the cast takes effect ----------------------------------------------------------------------------------------------------

void __cdecl OnCast(const D2RL::PluginContext*, Fight::SkillDoEvent* event, void*) noexcept {
	if (event == nullptr) return;
	const auto* const kind = KindOf(event->cast.skillId);
	if (kind == nullptr) return;
	if (kind->way == Way::Refuse) {
		try {
			if (On()) Mark(event->cast);   // once more: between start and effect an item may have done the same
		} catch (...) {
		}
		return;
	}
	if (kind->way == Way::Shout) Own.open = false;
	if (!On()) {
		if (!Givers.empty() || !Shouts.empty()) Forget();   // what lands now we do not see
		return;
	}
	if (event->action != Fight::SkillDoAction::Native) return;
	try {
		Unt::SessionInfo session {};
		Unt::UnitInfo    from {};
		Tab::RowView     row {};
		int              frames = 0;
		const auto       caster = event->cast.caster;
		const auto       skill  = event->cast.skillId;
		if (!SkStates::Info(caster, from) || !SameGame(session) || !SkillRow(session.bank, skill, row) || !Calc(caster, skill, event->cast.level, D2RL::Skills::SkillCalcField::AuraLenCalc, frames)) return;
		const bool player = from.identity.type == Life::UnitType::Player;
		const int  state  = Cell(row, "aurastate");
		if (state <= 0 || frames <= 0 || (!player && (kind->way == Way::Self || !SkStates::IsHelper(caster)))) return;
		const bool     renew = event->cast.source != Fight::SkillSource::ItemProc;
		SkStates::List old;
		const bool     keep = player && Find(caster, static_cast<std::uint32_t>(state), old) && Ours(from.identity, skill, old) && Keep(session.bank, caster, skill, event->cast.level, frames, old);
		if (kind->way == Way::Self) {
			if (!keep) {
				Lasts(from.identity, skill, frames);
				return;
			}
			event->action = Fight::SkillDoAction::Handled;   // paid, but without its effect: that is the state and nothing else
			if (renew) Renew(from.identity, old.id, FullAgain(from.identity, skill, frames), skill);
			return;
		}
		std::erase_if(Shouts, [&](const Voice& one) { return one.caster == caster && one.skill == skill; });
		if (Shouts.size() >= MostShouts) Shouts.erase(Shouts.begin());
		if (const int missile = Cell(row, "srvmissilea"); missile > 0)
			Shouts.push_back({caster, skill, static_cast<std::uint32_t>(missile), static_cast<std::uint32_t>(state), event->cast.level, frames, player, renew, {}});
		if (!keep) {
			Landed(from.identity, skill, player, frames);
			return;
		}
		Sta::StatVitals vitals {};
		vitals.structSize = Sta::StatVitalsSize;
		if (SkStates::Stats->readVitals(Ctx, caster, &vitals) != Sta::Result::Success) return;
		Own = {true, caster, skill, frames, std::move(old), vitals, renew};
	} catch (...) {
	}
}

// ---- Shout: the others -------------------------------------------------------------------------------------------------------------------------------

struct Member { D2RL::UnitHandle unit; std::uint32_t party; };
auto __cdecl OnPlayer(const D2RL::PluginContext*, const Unt::PlayerInfo* info, void* user) noexcept -> Unt::Visit {
	try {
		if ((info->flags & Unt::PlayerHasUnit) != 0) static_cast<std::vector<Member>*>(user)->push_back({info->unit, info->partyId});
	} catch (...) {
		return Unt::Visit::Stop;
	}
	return Unt::Visit::Continue;
}
// Whose mercenary it is the loader does not tell with several players in the game: then he is a friend when all of them are in one party
auto IsFriend(D2RL::UnitHandle caster, D2RL::UnitHandle target) -> bool {
	std::vector<Member> players;
	if (SkStates::Units->forEachPlayer(Ctx, OnPlayer, &players, nullptr) != Unt::Result::Success) return false;
	const auto me = std::find_if(players.begin(), players.end(), [&](const Member& one) { return one.unit == caster; });
	if (me == players.end()) return false;
	const auto with = [&](const Member& one) { return one.unit == caster || (one.party == me->party && one.party != Unt::InvalidPartyId); };
	const auto lead = SkStates::PlayerBehind(target);
	return lead == D2RL::InvalidUnitHandle ? std::all_of(players.begin(), players.end(), with) : std::any_of(players.begin(), players.end(), [&](const Member& one) { return one.unit == lead && with(one); });
}

// true = the missile passes him, he keeps what he has
auto Passes(const Voice& voice, D2RL::UnitHandle target) -> bool {
	Unt::SessionInfo session {};
	Unt::UnitInfo    info {};
	if (!SameGame(session) || !SkStates::Info(target, info) || (info.identity.type != Life::UnitType::Player && !SkStates::IsHelper(target))) return false;
	SkStates::List old;
	if (voice.player && Find(target, voice.state, old) && Ours(info.identity, voice.skill, old) && IsFriend(voice.caster, target)
		&& Keep(session.bank, voice.caster, voice.skill, voice.level, voice.frames, old)) {
		if (voice.renew) Renew(info.identity, old.id, FullAgain(info.identity, voice.skill, voice.frames), voice.skill);
		return true;
	}
	Landed(info.identity, voice.skill, voice.player, voice.frames);
	return false;
}
void __cdecl OnMissile(const D2RL::PluginContext*, Fight::MissileCollisionEvent* event, void*) noexcept {
	if (event == nullptr || Shouts.empty() || event->action != Fight::MissileCollisionAction::Continue) return;   // every missile of the game comes here
	const auto voice = std::find_if(Shouts.begin(), Shouts.end(), [&](const Voice& one) { return one.missile == event->missileId && one.caster == event->owner; });
	if (voice == Shouts.end() || !On()) return;
	try {
		auto known = voice->met.find(event->targetUnit);   // a ring of missiles: one look for each unit is enough
		if (known == voice->met.end()) {
			auto       copy   = *voice;   // Passes may clear the list
			const bool passes = Passes(copy, event->targetUnit);
			const auto again  = std::find_if(Shouts.begin(), Shouts.end(), [&](const Voice& one) { return one.missile == copy.missile && one.caster == copy.caster; });
			if (again == Shouts.end()) return;
			known = again->met.emplace(event->targetUnit, passes).first;
		}
		if (known->second) event->action = Fight::MissileCollisionAction::Skip;
	} catch (...) {
	}
}

// ---- Shout: the one who shouts, right after the game wrote the weaker numbers ------------------------------------------------------------------------

// what was cut with the lower maximum comes back, never more than there was. Not cut: nothing to do. The mana of the cast may come back with it, a few points
void Refill(D2RL::UnitHandle unit, std::uint32_t stat, int before, int lowMost, int now, int most) {
	if (before <= lowMost || now >= before) return;
	const int value = (std::min)({before, now + (before - lowMost), most});
	if (value > now && SkStates::Stats->setStat(Ctx, unit, stat, 0, value) != Sta::Result::Success) SkStates::Changed("Buff Refresh: stat " + std::to_string(stat) + " could not be filled up again");
}

std::vector<Before> Later;   // the loader was busy: once more in the next frame
void __cdecl Again(const D2RL::PluginContext*, void*) noexcept;
void PutBack(const Before& own) {
	SkStates::List now;
	Unt::UnitInfo  info {};
	if (!SkStates::Info(own.caster, info) || (info.flags & Unt::UnitDeadOrDying) != 0 || !Find(own.caster, own.old.state, now)) return;
	Sta::StatVitals low {}, high {};
	low.structSize = high.structSize = Sta::StatVitalsSize;
	const bool vitals = SkStates::Stats->readVitals(Ctx, own.caster, &low) == Sta::Result::Success;
	const int  frames = own.renew ? (std::max)(own.old.frames, FullAgain(info.identity, own.skill, own.frames)) : own.old.frames;
	auto       result = Fight::Result::Success;
	for (const auto& stat : own.old.stats) {
		const auto same = std::find_if(now.stats.begin(), now.stats.end(), [&](const auto& one) { return one.statId == stat.statId && one.layer == stat.layer; });
		if (same != now.stats.end() && same->value == stat.value) continue;
		if (result == Fight::Result::Success) result = SkStates::Combat->setTimedStateStat(Ctx, own.caster, now.id, stat.statId, stat.layer, stat.value);
	}
	if (result == Fight::Result::Success) result = SkStates::Combat->setTimedStateExpiry(Ctx, own.caster, now.id, static_cast<std::uint32_t>(frames));
	const auto first = result;
	if (result != Fight::Result::Success) {   // then the same buff again as a new state in place of this one
		Fight::TimedStateRequest request {};
		request.structSize = Fight::TimedStateRequestSize;
		request.unit = request.source = own.caster;
		request.stateId  = own.old.state;
		request.duration = frames;
		for (const auto& stat : own.old.stats) if (request.statCount < Fight::MaxTimedStateStats) request.stats[request.statCount++] = {stat.statId, stat.layer, stat.value, 0};
		Fight::TimedStateResult made {};
		made.structSize = Fight::TimedStateResultSize;
		result = SkStates::Combat->applyTimedState(Ctx, &request, &made);
		if (result == Fight::Result::Success && made.action == Fight::StateAction::Reject) result = Fight::Result::Refused;
	}
	if (result == Fight::Result::Busy && !own.late) {
		if (Threads->runOnGameThread(Ctx, Again, nullptr) == D2RL::Threads::Result::Success) {   // one call for each, a spare one finds nothing
			Later.push_back(own);
			Later.back().late = true;
			return;
		}
	}
	if (result != Fight::Result::Success) {
		Landed(info.identity, own.skill, true, own.frames);
		SkStates::Changed("Buff Refresh: " + NameOf(own.skill) + " could NOT be put back, results " + std::to_string(static_cast<unsigned>(first)) + " and " + std::to_string(static_cast<unsigned>(result)));
		return;
	}
	if (vitals && SkStates::Stats->readVitals(Ctx, own.caster, &high) == Sta::Result::Success) {
		// in the same call nobody can have hit him: whatever is missing went with the shout. A frame later only what was cut comes back
		Refill(own.caster, LifeStat, own.vitals.life, own.late ? low.maxLife : (std::min)(high.life, own.vitals.life - 1), high.life, high.maxLife);
		Refill(own.caster, ManaStat, own.vitals.mana, low.maxMana, high.mana, high.maxMana);
		Refill(own.caster, StaminaStat, own.vitals.stamina, low.maxStamina, high.stamina, high.maxStamina);
	}
	SkStates::Changed(Stays(own.skill, -1) + " on you, time " + SkStates::Seconds(own.old.frames) + " -> " + SkStates::Seconds(frames) + (first != Fight::Result::Success ? " (second way, the first gave " + std::to_string(static_cast<unsigned>(first)) + ")" : ""));
}
void __cdecl Again(const D2RL::PluginContext*, void*) noexcept {
	try {
		const auto       all = std::exchange(Later, {});
		Unt::SessionInfo session {};
		if (!Ready || !SkStates::Hosted(session) || session.generation != Game) return;
		for (const auto& own : all) PutBack(own);
	} catch (...) {
	}
}
void __cdecl OnDone(const D2RL::PluginContext*, const Fight::SkillResultEvent* event, void*) noexcept {
	if (event == nullptr || !Own.open || event->cast.caster != Own.caster || event->cast.skillId != Own.skill) return;
	try {
		const auto own = std::exchange(Own, {});
		if (event->outcome == Fight::SkillCastOutcome::Done) PutBack(own);   // else nothing was written
	} catch (...) {
	}
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("You cast a buff again, but at a lower level, for example"),
		X("without the gear for it: the better one stays as it is and"),
		X("gets its full time again. In the normal game the weaker one"),
		X("takes its place, or the better one just runs out."),
		X("This makes prebuffing stronger: put on your best gear once"),
		X("and keep that buff all game. It is more than comfort."),
		X("Your own casts, on you, your party, your mercenaries and"),
		X("your summons: the shouts, armors, Enchant, Holy Shield, Fade,"),
		X("Burst of Speed, Venom, storms, hexes and the like. No auras,"),
		X("curses, poison or shrines. The host needs this."),
	};
}
auto Note() -> const char* { return Ready ? nullptr : "Does not work with this D2RLoader version"; }

}  // namespace

// Enchant on Everyone keeps a stronger Enchant without a cast of the game, so nothing would tell us
void SkStates::BuffKept(D2RL::UnitHandle unit, std::uint64_t list, int frames, D2RL::UnitHandle caster) noexcept {
	try {
		Unt::UnitInfo info {}, from {};
		if (!On() || !Info(unit, info) || !Info(caster, from) || from.identity.type != Life::UnitType::Player) return;
		for (const auto& one : ListsOf(unit)) if (one.id == list && !IsProc(caster, one.skill) && KindOf(one.skill) != nullptr && Ours(info.identity, one.skill, one)) Renew(info.identity, list, FullAgain(info.identity, one.skill, frames), one.skill);
	} catch (...) {
	}
}
auto SkStates::BuffsRenew() noexcept -> bool { return On(); }

void BuffRefreshSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Buff Refresh",
		.desc = "A weaker cast renews your better buff",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto BuffRefreshStatus() -> std::string { return "Buff Refresh: " + (!Ready ? Status : std::string(On() ? "on" : "off")); }

auto BuffRefreshInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (!SkStates::Init(context) || context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
		|| context->QueryService(&Skills) != D2RL::ServiceQueryResult::Success || !D2RL::HasSkillServiceField(Skills, D2RL::SkillServiceEvaluateSkillCalcFieldEnd)
		|| !D2RL::HasCombatServiceField(SkStates::Combat, D2RL::CombatServiceRegisterMissileCollisionListenerFieldEnd)) {
		Status = "off: needs D2RLoader 1.4.2 or newer";
		return false;
	}
	Fight::TimedStateListener state {};
	state.structSize = Fight::TimedStateListenerSize;
	state.stateId    = Fight::AnyState;
	state.callback   = OnState;
	Fight::SkillStartListener start {};
	start.structSize = Fight::SkillStartListenerSize;
	start.callback   = OnStart;
	Fight::SkillDoListener cast {};
	cast.structSize = Fight::SkillDoListenerSize;
	cast.callback   = OnCast;
	Fight::SkillResultListener done {};
	done.structSize = Fight::SkillResultListenerSize;
	done.callback   = OnDone;
	Fight::MissileCollisionListener missile {};
	missile.structSize = Fight::MissileCollisionListenerSize;
	missile.callback   = OnMissile;
	if (SkStates::Combat->registerTimedStateListener(context, &state, &StateCb) != Fight::Result::Success
		|| SkStates::Combat->registerSkillStartListener(context, &start, &StartCb) != Fight::Result::Success
		|| SkStates::Combat->registerSkillDoListener(context, &cast, &CastCb) != Fight::Result::Success
		|| SkStates::Combat->registerSkillResultListener(context, &done, &DoneCb) != Fight::Result::Success
		|| SkStates::Combat->registerMissileCollisionListener(context, &missile, &MissileCb) != Fight::Result::Success) {
		Status = "off: the loader refused a listener";
		BuffRefreshUnload();
		return false;
	}
	SkStates::AddStatus(BuffRefreshStatus);
	Ready = true;
	return true;
}

void BuffRefreshRefresh() noexcept {}   // the switch is read at every cast

void BuffRefreshUnload() noexcept {
	Ready = false;
	for (auto* const one : {&StateCb, &StartCb, &CastCb, &DoneCb, &MissileCb}) {
		if (*one != Fight::InvalidHandle) (void)SkStates::Combat->unregisterListener(Ctx, *one);
		*one = Fight::InvalidHandle;
	}
}
