// Skorbis QoL Bundle - timed states (shrines, curses, buffs) for the modules that change them, and the console command skstates.
#pragma once

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

namespace SkStates {

extern const D2RL::CombatService* Combat;
extern const D2RL::StatService*   Stats;
extern const D2RL::UnitService*   Units;

auto Init(const D2RL::PluginContext* context) noexcept -> bool;   // the first call does it: services, skstates; false = this loader is too old
void Unload() noexcept;

// the rest: host game thread, plain copies
inline constexpr int NoEnd = 0x7FFFFFFF;
struct List {
	std::uint64_t                 id     = 0;
	std::uint32_t                 state  = 0, skill = 0;   // skill 0 = not known
	int                           level  = 0, frames = 0;  // frames left, 25 = 1 second
	D2RL::Lifecycle::UnitIdentity source {};
	std::vector<D2RL::Stats::StatEntry> stats;
};
auto ListsOf(D2RL::UnitHandle unit) -> std::vector<List>;      // every state with a list, one state may have several
auto Info(D2RL::UnitHandle unit, D2RL::Units::UnitInfo& out) noexcept -> bool;
auto HandleOf(const D2RL::Lifecycle::UnitIdentity& who) noexcept -> D2RL::UnitHandle;
auto IsHelper(D2RL::UnitHandle unit) noexcept -> bool;         // a mercenary of any player or a summon the loader knows the owner of: not skeletons, golems, wolves ..., see LookAround
auto IsConverted(D2RL::UnitHandle unit) noexcept -> bool;      // a monster under Conversion
auto PlayerBehind(D2RL::UnitHandle unit) noexcept -> D2RL::UnitHandle;   // himself, or whose mercenary or summon it is; invalid = nobody's or not known
auto Hosted(D2RL::Units::SessionInfo& session) noexcept -> bool;   // single player or the host of a multiplayer game
auto Column(D2RL::DataTables::TableId table, const D2RL::DataTables::RowView& row, const char* name, int& out) -> bool;   // a number of a table, empty = -1

// friends near somebody: he himself, his party, their mercenaries and summons (Enchant on Everyone, Shrines)
struct Player { D2RL::UnitHandle unit; std::uint32_t party; std::string name; };
struct Friend { D2RL::UnitHandle unit; double distance; std::string who; bool player; bool merc = false; };
struct Scene {
	std::vector<Player>    players;
	D2RL::UnitHandle       caster = D2RL::InvalidUnitHandle;
	const Player*          lead   = nullptr;   // the player behind the caster
	D2RL::Units::UnitInfo  at {};              // the caster
	std::vector<Friend>    friends;
	int                    others = 0;         // near him, but not for us: enemies, town people, and who can not have a state (hydras, traps, ravens, vines) or is a wall of bones
	D2RL::DataTables::Bank bank = D2RL::DataTables::Bank::Rotw;
};
auto Begin(D2RL::UnitHandle caster, Scene& scene) -> bool;     // who casts, and the players of the game; false = no player stands behind him
void LookAround(Scene& scene, D2RL::UnitHandle also);          // every living friend within 20 yards of the caster, himself too; also = this one, however far he is
auto LeadOf(const Scene& scene, D2RL::UnitHandle unit) -> const Player*;   // the player a unit belongs to, nullptr = nobody
auto Friends(const Player* a, const Player* b) -> bool;        // the same player or one party

constexpr auto IsShrine(std::uint32_t state) noexcept -> bool { return state >= 128 && state <= 137; }   // rows of states.txt
auto IsCurse(std::uint32_t state) noexcept -> bool;            // the game treats it as a curse; it does so with the shrines too
auto StateName(std::uint32_t state) -> std::string;            // "Decrepify" / "state 77"
auto Seconds(int frames) -> std::string;                       // "96 s" / "no end"
auto UnitName(const D2RL::Lifecycle::UnitIdentity& who) -> std::string;   // "player #1"

// Buff Refresh (buff_refresh.cpp): a player's weaker cast of so many frames did not take the place of this list. With the module on its time starts anew
void BuffKept(D2RL::UnitHandle unit, std::uint64_t list, int frames, D2RL::UnitHandle caster) noexcept;
auto BuffsRenew() noexcept -> bool;                            // the module is on

void Changed(const std::string& line) noexcept;                // log line; skstates shows the last ones
auto Watching() noexcept -> bool;                              // skstates watch is on
void WatchLine(const std::string& line) noexcept;              // one of its lines
void WatchNote(const std::string& note) noexcept;              // what our module thinks of this event, goes behind its line
void WatchState(const D2RL::Combat::TimedStateEvent& event) noexcept;   // the line of an event; for a listener that refuses it, as nobody after that one sees it
void AddStatus(std::string (*status)());                       // skstates starts with these lines

// shrines and curses beside each other: several_curses.cpp decides for both, also when only one of the two modules is on
inline constexpr std::size_t  All = 1000;
inline constexpr std::int32_t LastButOne = std::numeric_limits<std::int32_t>::min() + 1;   // priority of its listener: only skstates watch comes later
auto MostOf(const char* section, const char* key, const char* first) -> std::size_t;   // a limit of the settings: 1 to 4 or all
auto ShrinesAtOnce() noexcept -> std::size_t;                  // shrines.cpp; 0 = the module is off
auto DecidesBeside() noexcept -> bool;                         // several_curses.cpp: it works

}  // namespace SkStates
