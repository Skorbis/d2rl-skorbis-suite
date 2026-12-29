// Skorbis QoL Bundle - Armory, the part without the game: what a saved build is, how its items are found again, the whole plan of a
// switch and how it is carried out, looked at or taken back. No SDK in here, so tests/armory_tests.cpp runs all of it offline.
//
// A switch is worked out completely before the first item moves (MakePlan). Problems = nothing happens. Carrying it out (Run) goes
// through Hands, which is the game in armory.cpp and a small pretend world in the tests.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace Armory {

constexpr int BodyFirst = 1, BodyLast = 12;   // the game's body locations: 1 head ... 10 gloves, 11 + 12 the second weapon set
auto SlotName(int body) -> const char*;

// ---- what is saved ---------------------------------------------------------------------------------------------------------------

struct ItemKey {   // recognises an item. seed = the one the game saves (0 for some items), sum = its rolled stats and what is in its sockets
	std::uint32_t code = 0, quality = 0, record = 0, level = 0, flags = 0, sockets = 0, seed = 0, sum = 0;
	std::array<std::uint32_t, 6> affixes {};
	auto operator==(const ItemKey&) const -> bool = default;
};
struct Points {   // spent points only
	std::int32_t strength = 0, energy = 0, dexterity = 0, vitality = 0;
	std::map<std::uint32_t, std::int32_t> skills;   // Skills.txt row -> rank, own class only, no zeros
	auto operator==(const Points&) const -> bool = default;
};
constexpr int KeyCount = 16;                                 // the game's skill keys, the first is F1 when nobody changed the Controls
constexpr std::int32_t KeyEmpty = -1, KeyLeave = -2;        // KeyLeave = not known or a key for the charges of an item: never saved, not touched while that item is worn
struct SkillKey {
	std::int32_t skill = KeyLeave;
	bool         left  = false;   // for the left mouse button
	std::uint32_t item = 0;       // the item whose charges it uses (Item::unit), 0 = none; only of the character now, never saved
	std::int32_t  charge = -1;    // the skill of those charges
	auto operator==(const SkillKey&) const -> bool = default;
};
using SkillKeys = std::array<SkillKey, KeyCount>;
using KeyCharges = std::array<std::int32_t, KeyCount>;       // the skill of the charges on each key, -1 = none
constexpr auto NoCharges() -> KeyCharges { KeyCharges none {}; none.fill(-1); return none; }
struct SavedItem {
	int           body = 0;
	ItemKey       key;
	std::string   name;
	std::uint32_t graphic = 0;             // only to draw it, also when it is gone: which picture of a ring ...
	int           width = 1, height = 1;   // ... and how many cells it takes
};
// The charms of a build, box by box: the character inventory and the page of the Charm Inventory (armory_charms.*).
constexpr int MostSide = 16;                       // a box that is larger is left alone
enum class Bag : std::uint32_t { Inventory, Page };
struct SavedCharm { Bag bag = Bag::Inventory; int x = 0, y = 0; SavedItem item; };   // item.body is not used
struct SavedCharms {
	bool known  = false;                           // false = saved without charms (a build from before them): all charms are left alone
	bool ignore = false;                           // "Ignore character inventory": no charm in there is moved, none goes in
	std::array<int, 2>      width {}, height {};   // of the two boxes; 0 = that one could not be read when the build was saved: its charms are left alone
	std::vector<SavedCharm> list;
	std::vector<SavedCharm> others;                // what else lay in the inventory, only to look at
};
struct Build {
	std::string            name;
	std::int32_t           colour = -1;             // of its tab, 0xRRGGBB, -1 = the usual one
	std::uint32_t          classId = 0, level = 0;
	Points                 points;
	std::int32_t           left = -1, right = -1;   // the skills on the mouse buttons, -1 = leave them. The game has them for each weapon set: those of the set in use
	SkillKeys              keys;                    // one skill has one key. A build that was saved without keys leaves them all
	std::array<std::int32_t, 2> mouseCharges {-1, -1};   // left, right: the skill of an item's charges on that button. Only to look at too: Equip leaves such a button alone
	KeyCharges             charges = NoCharges();   // only to look at: a key for charges goes with its item, Equip never sets it
	std::vector<SavedItem> gear;                    // a body location that is not in here is empty in this build
	SavedCharms            charms;
};
auto Write(const Build& build) -> std::string;
auto Read(const std::string& text, Build& build) -> bool;   // false = damaged or from a newer version: never used

// ---- what is there now --------------------------------------------------------------------------------------------------------------

struct SkillGift { std::uint32_t stat = 0, layer = 0; std::int32_t value = 0; };   // what an item adds to skills: ItemStatCost row, its layer (class, tree, skill ...)
struct SkillKind { std::uint32_t tree = 0, element = 0; };                          // of a skill: 0 to 2 as in "+x to <tree>"; the game's number of its element, 0 = none
enum class Where : std::uint32_t { Body, Inventory, Cube, Personal, Shared, Page, Else, Vault };   // Page = the Charm Inventory: only charms go in and out; Else = cursor, belt ...: never touched. Vault: only as a goal, only for worn gear
struct Spot {
	Where where = Where::Else;
	int   page = 0, x = 0, y = 0;   // Body: x = body location; Shared: page = tab
	auto operator==(const Spot&) const -> bool = default;
};
struct Item {
	std::uint64_t id = 0;            // names it while this game runs
	std::uint32_t unit = 0;          // the game's own number of it, as in a skill key
	ItemKey       key;
	Spot          spot;
	int           width = 1, height = 1;
	int           needLevel = 0, needStrength = 0, needDexterity = 0;
	bool          classFits = true, identified = true, token = false, charm = false;
	std::uint32_t carry = 0;         // unique items with the same number here: the game lets a character carry only one of them. 0 = no limit
	int           givesStrength = 0, givesDexterity = 0;
	std::string   name;
	std::uint32_t graphic = 0;       // as in SavedItem
	std::optional<std::set<std::uint32_t>> charges {};   // skills it has charges of, also used up ones. Only read for an item that a skill key names; none = not known
	bool          red = false;       // the game's own mark "may not be worn": such a piece gives nothing while it is worn (see OrderMoves)
	bool          broken = false;    // no durability left: it gives nothing, and it cannot be put on before it is repaired
	bool          vaultTakes = false;   // the vault of the Safeguards Bundle would take it ...
	std::string   vaultNot;             // ... or why not. Both only when State::vault says that somebody asked
	std::vector<SkillGift> skills {};   // only of gear and charms
};
struct Grid { Where where = Where::Personal; int page = 0, width = 0, height = 0; };   // one page of the stash, the inventory ...
struct State {
	std::vector<std::string> stops;           // reasons outside this file: not in town, a trade ...
	std::uint32_t     classId = 0, level = 0;
	Points            points;
	std::array<std::int32_t, 4> least {};     // strength, energy, dexterity, vitality of a fresh character of this class
	std::int32_t      freeStats = 0, freeSkills = 0;
	std::int32_t      left = -1, right = -1;  // the skills on the mouse buttons, -1 = none that is learned
	SkillKeys         keys;                   // KeyLeave = not known, or the key belongs to an item
	std::map<std::uint32_t, SkillKind> skillKinds;   // the skills of the class; empty = not known, then only the points are shown
	std::array<std::int32_t, 2> mouseCharges {-1, -1};   // charges of an item on the left, the right button
	std::set<std::uint32_t> gearSkills;       // skills without an own point: from worn gear (Enigma ...), from a tome or scroll. Without charges
	bool              freePoints = false;     // setting: a change of points takes no token
	bool              pointsKnown = true;     // false = this loader or these tables do not let us set points
	int               weaponSet = 0;          // the active one
	int               charmStrength = 0, charmDexterity = 0;   // what stays whatever is worn (charms)
	bool              potionsInUpperRows = false;              // the belt holds potions a character without a belt cannot hold
	bool              pageThere = false;      // the Charm Inventory can be read and changed; page = its size
	Grid              page {Where::Page, 0, 0, 0};
	bool              oneOfEach = false;      // it takes only one of each unique charm
	bool              pageCounts = true, inventoryCounts = true;   // charms in there work
	std::string       pageNote;               // why not, for the window; "" = there is nothing to say
	bool              countsKnown = true;     // false = the two before are a guess: a charm that comes in then gives nothing
	std::vector<Item> items;
	std::vector<Grid> grids;                  // where a piece that comes off may go, in this order: inventory, own stash, shared pages
	int               materials = 0;          // tokens in the Materials tab
	bool              materialsOpen = true;   // the character has that tab
	bool              testFull = false;       // a test: old gear finds no room anywhere, charms do ("skqol armory test full")
	bool              vault = false;          // there is a vault that was asked about the worn pieces (armory_vault.cpp does it only when there is no room)
	std::uint64_t     refused = 0;            // a piece the game did not let the character wear at the last try, only for a warning
};

auto SameItem(const ItemKey& a, const ItemKey& b) -> bool;
// Which item of the list is this one? -1 = not there. The same seed is the same item; without a seed everything else must be the same.
// taken = already used for another place.
auto Find(const std::vector<Item>& items, const ItemKey& key, int body, const std::vector<bool>& taken) -> int;

// ---- the plan ------------------------------------------------------------------------------------------------------------------------

struct Move {
	std::uint64_t item = 0;
	Spot          from, to;
	bool          wake = false;      // off and at once on again at the same place, so that the game looks again who is red. Left out when nobody is
	auto operator==(const Move&) const -> bool = default;
};
struct KeyChange { int key = 0; SkillKey to; auto operator==(const KeyChange&) const -> bool = default; };   // key from 0 on; to.skill = KeyEmpty: clear it
enum class Token : std::uint32_t { None, Materials, Loose };
struct Found { int body = 0; std::string name; int index = -1; bool stays = false; };   // one line of the window, index into State::items, -1 = missing; stays = it is worn where it belongs
enum class CharmIs : std::uint32_t { Right, Shifts, Comes, Missing, NoRoom, Twin, Left };   // Shifts = goes to its saved place in the same box; NoRoom, Twin
struct FoundCharm { int index = -1; CharmIs is = CharmIs::Left; };                             // (one of its kind is there) = stays where it is; Left = left alone
struct CharmPlan {
	std::vector<FoundCharm> found;             // one for each of the build's list
	std::vector<bool>       carried;           // for each of found: it lies in one of the two boxes now
	std::vector<int>        out;               // charms that are not in the build and go to the stash: index into State::items
	int comes = 0, shifts = 0, missing = 0, noRoom = 0, twins = 0;
	auto Warns() const -> bool { return missing + noRoom + twins > 0; }
};
struct Plan {
	std::vector<std::string> problems;   // not empty = it must not run
	std::vector<Found>       gear;
	std::vector<Move>        moves;      // in this order
	std::map<std::uint64_t, std::string> names;   // of the items, as far as they are known: to name one that is not there any more
	int                      missing = 0;   // so many saved pieces are nowhere: their places stay empty
	CharmPlan                charms;
	bool                     points = false;   // stat or skill points change
	Points                   before, after;
	std::int32_t             freeStatsBefore = 0, freeSkillsBefore = 0, freeStatsAfter = 0, freeSkillsAfter = 0;
	Token                    token = Token::None;
	std::uint64_t            tokenItem = 0;    // Loose: this one
	Spot                     tokenSpot;
	Move                     stir;             // only for the way back after new points or out of the vault: off and on again, so that the game looks again who is red. item 0 = not needed, or none
	std::int32_t             left = -1, right = -1;   // as in Build, but only what the character has learned afterwards
	bool                     hands = false;           // one of the two is another one now
	std::vector<KeyChange>   keys;                    // the skill keys that change, in this order. Only a forecast when gear or points change too: what new gear gives is not known before
	SkillKeys                keysNow, keysWant;       // Run works them out again when everything is on
	bool                     noRoom = false;          // a problem is only that an old piece has no place: worth asking the vault
	std::map<std::uint64_t, std::string> toVault;     // the pieces that go into the vault, with their names
	auto Ok() const -> bool { return problems.empty(); }
	auto Nothing() const -> bool { return moves.empty() && !points && !hands && keys.empty(); }
	auto Same(const Plan& other) const -> bool;   // does the same: the question the player said yes to still holds
};
// The keys that change when the character has these skills. One skill has one key, as in the game: the old one is cleared.
auto KeyChanges(const SkillKeys& now, SkillKeys want, const std::set<std::uint32_t>& skills) -> std::vector<KeyChange>;
auto MakePlan(const State& now, const Build& build, bool full = false) -> Plan;   // full = the same was asked without the vault, and old gear had no room: then only the ways with the vault are tried

// Keys that were asked for and have not arrived at the host yet.
struct KeyWait {
	static constexpr std::uint64_t Patience = 3000;   // ms
	std::vector<KeyChange> keys;
	std::uint64_t          game = 0, since = 0;
	void Arrived(int key);                               // the host took a command for this key, also one of the player: the last one counts
	auto Late(std::uint64_t now) -> bool;                // true once: some never arrived, or the host said no
	void Over(SkillKeys& now) const;                     // the keys as they will be
};

// ---- carrying it out --------------------------------------------------------------------------------------------------------------------

// "No" is not enough to know: a step of the loader can fail in the middle and not put everything back (seen in the game 2026-12-27: a belt with potions
// in all rows came off, result 3, six worn pieces gone). Refused = for sure before anything moved. NotSure = something may have happened.
enum class Answer : std::uint32_t { Done, Refused, NotSure };
enum class Return : std::uint32_t { Worn, NotYet, Never, Unwhole };   // a piece out of the vault, see Hands::FromVault
struct Seen {   // one item of the character: worn, inventory, cube, belt, cursor, charm page, stash and shared stash. What is in sockets goes with its item
	std::uint64_t id = 0;
	std::uint32_t code = 0, seed = 0;
	Spot          spot;
	bool          placed = true;   // false = the game still knows it, but it lies nowhere: lost
	bool          upper  = false;  // a potion in an upper row of the belt
	bool          red = false;     // worn, in use, and marked by the game: it gives nothing. Never a broken one: that is no question of points
};
struct Hands {   // the game. What it answers is never the last word: Run looks for itself after every step
	virtual ~Hands() = default;
	virtual auto SetStats(const Points& to, std::int32_t freeStats) -> bool = 0;       // the four stats and the free points
	virtual auto ChangeSkill(std::uint32_t skill, std::int32_t by, bool check) -> bool = 0;   // check = only when the game lets the player do it
	virtual auto ReadPoints(Points& points, std::int32_t& freeStats, std::int32_t& freeSkills) -> bool = 0;
	virtual void HandsOffSkills() = 0;                                                  // no skill that may go away stays on a mouse button
	virtual void HandsOnSkills(std::int32_t left, std::int32_t right) = 0;              // -1 = the one from before HandsOffSkills
	virtual auto SkillsNow() -> std::set<std::uint32_t> = 0;                            // all a key can have: own points, worn gear, tomes; not the charges of items
	virtual auto SetKeys(const std::vector<KeyChange>& keys) -> bool = 0;               // the last step of all, never a reason to stop. false = the keys stay as they were
	virtual auto MoveAll(const std::vector<Move>& moves, Token token, std::uint64_t tokenItem) -> Answer = 0;   // one step. Only Mover in armory_plan.cpp calls it and the two below
	// One worn piece into the vault of the Safeguards Bundle. Done = in there and nowhere else; NotSure = the vault has a note of it, and nobody can say where it is.
	virtual auto ToVault(std::uint64_t item) -> Answer = 0;
	// On again at its old place, also when it never left. item = the number it had before; for the game it is another one now. NotYet = its place is taken
	// or it can not be put on now: may be asked again. Never = it stays in the vault, a second time can not be better. Unwhole = he has it, but not all that was in its sockets
	virtual auto FromVault(std::uint64_t item) -> Return = 0;
	virtual auto Look(std::vector<Seen>& items, int& tokens) -> bool = 0;               // all of them; tokens = in the Materials tab, -1 = not known. false = could not be read
	virtual auto WhyNot(std::uint64_t) -> std::string { return ""; }                    // what the character lacked for the piece of the last step that was refused, "" = not known
	virtual void Note(const std::string& text) = 0;                                     // for the log
};
enum class End : std::uint32_t { Done, Nothing, Undone, Broken };   // Undone = all as before, looked at; Broken = not
struct Outcome {
	End                      end = End::Nothing;
	std::string              text;                  // for the window: two short lines at the most
	bool                     keysRefused = false;
	bool                     lost = false;          // items are missing (or doubled, or could not be read): nothing more may be moved in this game
	std::vector<std::string> lines;                 // for the chat, when the text is not enough
	std::vector<std::int32_t> keysMissed {};       // skills of its keys that the character has not got now
	std::vector<std::uint64_t> vault;               // Broken, and these stayed in the vault
	std::uint64_t            refused = 0;           // the piece the game did not let the character wear, 0 = it was not that
	std::vector<std::string> red {};                // it is done, but the game still has these as red (no room to take a piece off and on)
};
constexpr std::array<int, 8> FirstSkill {6, 36, 66, 96, 126, 221, 251, 373};   // by class, 30 each: the trees in mod.js
auto PieceName(const Plan& plan, std::uint64_t item) -> std::string;   // short enough for one line of the window
auto Run(const Plan& plan, Hands& hands) -> Outcome;
// What happened, for the chat: how many pieces went on, where each old one is now, what was missing. now = the character before it.
auto Report(const State& now, const Build& build, const Plan& plan, const Outcome& outcome) -> std::vector<std::string>;
auto ChatLines(const std::string& text, std::size_t most) -> std::vector<std::string>;   // the chat cuts a long line: in parts, after a sentence or between two words
auto PlaceName(const Spot& spot) -> std::string;   // "Stash", "Shared 2" ...

// The levels of the character's own skills with everything that gives some (armory_skill_levels.cpp): as they are now, and with the build on.
auto KindsOfGame(std::uint32_t classId) -> std::map<std::uint32_t, SkillKind>;   // from the unchanged game's tables
auto WithoutSet(std::vector<SkillGift> gifts, std::uint32_t record) -> std::vector<SkillGift>;   // the stats of a set piece without the bonus it has for other pieces of its set; record = ItemKey::record
auto LevelsNow(const State& now) -> std::map<std::uint32_t, std::int32_t>;
auto LevelsWith(const State& now, const Build& build, const Plan& plan) -> std::map<std::uint32_t, std::int32_t>;

}  // namespace Armory
