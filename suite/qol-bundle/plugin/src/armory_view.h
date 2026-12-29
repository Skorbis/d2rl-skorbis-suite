// Skorbis QoL Bundle - what the Armory window shows, worked out from the character, a saved build and the plan. No SDK in here, so
// tests/armory_draw.cpp runs it offline and tools/draw_armory.py makes a picture of it.
#pragma once

#include "armory_plan.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Armory {

constexpr int Builds = 5;    // = BUILDS in mod.js armoryWindow()
constexpr std::size_t MostName = 20;

struct BuildTab { bool used = false, readable = true; std::string name; std::int32_t colour = -1; };   // colour 0xRRGGBB, -1 = the usual one
enum class Piece : std::uint32_t { None, Stays, Comes, Missing };
struct Filling { std::uint32_t code = 0, quality = 0, record = 0, graphic = 0; };   // a rune, gem or jewel in a socket, only to draw it; record as in ItemKey
struct Sockets { bool known = false; std::vector<Filling> in; };                     // in the order of the sockets. The empty ones: ItemKey::sockets. Not known = none are drawn
struct Slot {                                          // one of the twelve places of a build
	Piece         state = Piece::None;
	SavedItem     item;                                  // its name and all its picture needs
	std::string   where;                                 // "Worn", "Stash", "Shared 2", "Not found"
	std::uint64_t unit = 0;                              // to ask for its text while it is there
	Sockets       sockets;
};
enum class Cost : std::uint32_t { Same, Token, Free, Spend, NotPossible };   // what other points take; Spend = only free points are spent
struct CharmCell { int box = 0, x = 0, y = 0; CharmIs is = CharmIs::Left; bool other = false; Slot slot; };   // other = no charm, only to look at
struct CharmsView {                                    // the page Inventory (armory_charm_look.cpp). [0] = the character inventory, [1] = the Charm Inventory
	bool                     known = false, ignore = false;      // known = the build was saved with charms
	std::array<int, 2>       width {}, height {}, count {};      // cells of each box, 0 = there is none; charms in it
	std::array<bool, 2>      alone {};                           // nothing in there is moved
	std::vector<CharmCell>   cells;
	int                      comes = 0, shifts = 0, out = 0, missing = 0, noRoom = 0, twins = 0;
	std::string              pageNote;                           // why the Charm Inventory is left alone
	auto Warns() const -> bool { return missing + noRoom + twins > 0; }
};
struct MercLook;                                       // armory_mercs.h
struct View {                                          // made on the game thread
	std::uint32_t                    number = 0;         // changes with every new view
	std::array<BuildTab, Builds>          tabs;
	int                              picked = -1;
	bool                             there = false;      // the picked build is saved and readable
	std::array<Slot, BodyLast + 1>   gear;               // by body location
	int                              comes = 0, stays = 0, missing = 0;
	CharmsView                       charms;
	std::string                      old;                // the sentence where the gear and the charms go that make room, "" = nothing does
	Cost                             cost = Cost::Same;
	int                              tokens = 0;         // all that Equip could take: Materials tab, shared pages, own stash, cube, inventory
	int                              inTab = 0;          // so many of them are in the Materials tab
	std::uint32_t                    level = 0, levelNow = 0, classId = 0;
	Points                           saved, have;        // the points of the build and those now
	std::map<std::uint32_t, std::int32_t> levels;        // of the skills with the gear and the charms of the build; empty = not known
	std::int32_t                     freeStats = 0, freeSkills = 0, freeStatsNow = 0, freeSkillsNow = 0;   // left after Equip, left now
	std::int32_t                     left = -1, right = -1, leftNow = -1, rightNow = -1;                   // skills on the mouse buttons
	SkillKeys                        keysSaved;          // the build's own keys: the page Skills
	KeyCharges                       chargesSaved = NoCharges();
	std::array<std::int32_t, 2>      mouseCharges {-1, -1}, mouseChargesNow {-1, -1};                     // of an item, on the left and the right button
	int                              keys = 0;                                                              // so many skill keys change
	bool                             keysSure = true;                                                       // false = gear or points change too: what they give is not known before
	std::vector<std::string>         stops;              // why it cannot be worn now
	std::string                      message;            // answer to the last thing done
	std::uint32_t                    answers = 0;        // changes with every new message
	bool                             good = true;        // the message is not a complaint
	bool                             canWear = false, wears = false;   // wears = nothing would change
	bool                             rest = false;       // something is missing, and all the rest is on already
	std::vector<std::string>         question;           // what "Equip" asks, below its title
	std::string                      warning;            // its first line when pieces are missing, in red
	std::shared_ptr<const MercLook>  mercs;              // the page Mercenaries; only while it is open, null = not read
};

// The picked build and the plan for it. tabs, number and message are filled by the caller.
auto MakeView(const State& now, const Build& build, const Plan& plan) -> View;
auto MakeCharmsView(const State& now, const Build* build, const Plan* plan) -> CharmsView;   // build nullptr = only the empty boxes

// vault = so many pieces of gear go into the vault. charms, gear = so many charms, and gear or not, go to the three other places
auto OldGearText(bool inventory, bool own, bool shared, int vault = 0, int charms = 0, bool gear = true) -> std::string;
auto SaveQuestion() -> std::vector<std::string>;         // what Save over a build asks
constexpr int AskWide = 920, AskSize = 26;               // room for a line of the question and its letters, = SkaAskL in mod.js. Every line has to fit

// ---- drawing ---------------------------------------------------------------------------------------------------------------------------

struct Box { int x = 0, y = 0, width = 0, height = 0; };
// The window as the look sees it: parts by name, their places are in mod.js armoryWindow(). The game side only sends on what changed.
struct Screen {
	virtual ~Screen() = default;
	virtual auto At(const std::string& part) -> Box = 0;                                      // its own place in the layout
	virtual void Show(const std::string& part, bool on) = 0;                                  // at its own place, or away
	virtual void Say(const std::string& part, char colour, const std::string& text) = 0;      // the part has one text box for each of its colours; "" = none
	virtual void Place(const std::string& part, int x, int y, int width, int height) = 0;     // somewhere else, and shown
	virtual void Image(const std::string& part, const std::string& file, int x, int y, int width, int height) = 0;   // fits it into the box; "" = away
	virtual void Tint(const std::string& part, std::int32_t colour) = 0;
	virtual void Rest(const std::string& pool, int from, int most) { for (int i = from; i < most; ++i) Show(pool + std::to_string(i), false); }   // those of a row of parts that are not used
	virtual void Button(const std::string& part, bool on, bool enabled = true) = 0;
	std::vector<std::string> shown;                                                            // icons that lie in the row of the skill bindings
	std::map<std::string, std::string> coloured;                                               // place of a worn piece -> the coloured picture that lies there
};

enum class Page : int { Gear, Mercenaries, Inventory, Stats, Skills };
constexpr int Pages = 5;
enum class Ask : std::uint32_t { None, Wear, Save, Delete };
struct Choice {                                          // what the player has open. UI thread
	int                      picked = 0;
	Page                     page = Page::Gear;
	int                      set = 0;                    // the weapon set that is shown
	int                      merc = 0;                   // the portrait that is picked
	Ask                      ask = Ask::None;
	std::string              name;                       // of the build in question
	std::vector<std::string> question;
	std::string              warning;                    // above it, in red
	bool                     message = false;            // the answer to the last click is still new
	bool                     list = false;               // the list of the pages is open over the page bar (mouse only)
	int                      row = -1;                   // its row under the mouse
	std::array<std::string, KeyCount> keyNames {{"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8"}};   // what the player has on the game's skill keys, "" = nothing
	std::int32_t             mark = 0x3CDCFF;            // the colour of the frames and letters of the skills on the mouse buttons (setting [armory] mark_color)
	bool                     treeMarks = false;          // the keys and L / R also on the trees, not only in the row below (setting [armory] tree_marks)
	bool                     points = false;             // the page Skills shows the points, not the levels: Ctrl is held
	bool                     sockets = true;             // the sockets always show ("Always Show Sockets" of the UI Bundle), else only on the piece under the pointer, as in the game
	int                      socketSize = 65;            // percent, from there too
	std::int32_t             ring = 0xA4936E;            // the colour of the rings, from there too
	std::string              under;                      // the part under the pointer, or with the mark of the controller
	bool                     pad = false;                // the window for a controller: no large buttons (armory_pad.h says what it has instead)
};
void Draw(const Choice& look, const View& view, Screen& screen);
constexpr int MostBindings = KeyCount, BindingSize = 92;
struct Binding { std::int32_t skill = 0; std::string key; bool charges = false, tree = false; const char* mouse = ""; };   // tree = it is in the character's own trees, mouse = L, R or both, key "" = only there
auto Bindings(const Choice& look, const View& view) -> std::vector<Binding>;   // what the build has on the skill keys that have a name, in their order, before them what is only on a mouse button. At most 16, keys go first
auto BindingAt(int i, int count) -> Box;                   // where number i of so many lies in the row below the trees

// The text of the piece under the mouse, beside it: the game's own text with its colour codes, and one more line of ours.
struct Tip { std::string text, own; bool plain = false; Box at; bool under = false; };   // plain = our own text, from the top down; under = below its place, not beside it; text "" = no tip
auto DrawTip(const Tip& tip, Screen& screen) -> Box;       // where its box is, width 0 = no box
// A place of the window that stands for an item: any page, any owner. ItemSpots lists those of the open page, armory_tips.cpp does the rest: the game's own
// tooltip while the pointer is on it, and what Perfect Items does for a perfect one.
struct ItemSpot {
	std::string   part;            // its area in mod.js (a charm has none, it moves). The hover part of the same place has an H behind that name (hover() there)
	Box           at;              // where it is now; the hover part goes there
	std::uint64_t unit = 0;        // the item, 0 = not there: then only saved and place are shown, in our own box
	std::string   saved, place;    // its name; where it is
	bool          picture = false; // its picture is here (a line of a list is not one)
	bool          worn = false;    // the picture of worn gear: follows "Equipped items" of Perfect Items
	std::string   earlier, earlierPlace;   // the item's own text from before and what stands under it: for when the game has none now. Never a verdict of Perfect Items
};
auto ItemSpots(const Choice& look, const View& view, Screen& screen) -> std::vector<ItemSpot>;
// The text for the game's tooltip, in the game's order (the lowest line first): place, the item's own text, the line "Perfect".
auto GameTip(const std::string& text, const std::string& perfect, const std::string& place) -> std::string;
// What is there to show at this part of the window ("SkaCell4", "SkaRow0", "SkaWear")? nullptr = no piece.
auto SlotAt(const Choice& look, const View& view, const std::string& part) -> const Slot*;

// The page Inventory: its drawing, the check box with its text (width 0 = nothing to click), its charms for ItemSpots, its line in the note.
void DrawCharmPage(const View& view, bool there, Screen& screen);
auto IgnoreArea(const View& view, Screen& screen) -> Box;
auto CharmSpots(const View& view, Screen& screen, bool all = false) -> std::vector<ItemSpot>;   // all = also those that have no hover part any more
auto CharmBox(const CharmsView& charms, int box, int x, int y, int width, int height, Screen& screen) -> Box;   // where these cells are, width 0 = there is no such box
auto CharmNote(const View& view, char& colour) -> std::string;
auto CharmsMove(const CharmsView& charms, bool word) -> std::string;   // "3 come back, 2 go to the stash"; word = "3 charms come back ..."
auto CharmsWarn(const CharmsView& charms) -> std::string;              // "2 charms were not found", "" = nothing to say
auto WarningText(int pieces, const CharmsView& charms) -> std::string;       // the red line of the question: both together, "" = nothing is missing

// A text in any colour: every letter is a picture from the parts pool0, pool1 ... (from number used on, of most). Returns the next free number.
auto WriteLetters(Screen& screen, const std::string& pool, int used, int most, const std::string& text, int size, std::int32_t colour, const Box& at, bool middle) -> int;
auto SkillName(std::int32_t skill) -> std::string;             // "" = not one of the player's
constexpr auto IsEthereal(const ItemKey& key) -> bool { return (key.flags & 0x00400000U) != 0; }   // = ItemFlagEthereal: drawn see-through
auto PictureFile(const SavedItem& item) -> std::string;    // the game's sprite, "" = an item this bundle has no picture for
auto ColourOf(const ItemKey& key) -> char;                 // of its name, one of the letters in mod.js
// The game's option Large Font Mode (the mouse window only): the texts are drawn so much larger, percent. All sizes in the look are those of the normal one.
void LargeText(int percent);                               // 100 = the normal look
auto Drawn(int size) -> int;                               // the size that is really drawn (= SkLargeFont::Pt)
auto LargeRoom(int units) -> int;                          // the height of a line at that size
auto Wide(const std::string& text, int size) -> int;       // how wide the game draws it, at the size that is really drawn
auto WideAt(const std::string& text, int size) -> int;     // at exactly this size: for the lines that keep theirs (mod.js largeFont())
auto RowsAt(const std::string& text, int room, int size) -> std::vector<std::string>;   // the rows it takes, at exactly this size; a word never breaks
constexpr int NoteRoom = 610, NoteSize = 20, NotePadRoom = 1400, NotePadSize = 24;   // the text at the bottom: two rows, with a controller one (mod.js SkaNote, and room for the sign beside it)
auto Long(const std::vector<std::string>& stops, bool pad = false) -> bool;   // the reasons do not fit there: pointing at Equip (or going down to the line) shows them all
auto Fit(std::string text, int room, int size) -> std::string;   // cut when it is wider
auto FitAt(std::string text, int room, int size) -> std::string; // the same at exactly this size
// A name that may be long. It has three text boxes in mod.js long(): the usual one, partM = a line of smaller letters, partS = two lines of small ones, both
// always at their own size. The first one it fits into shows it. rooms = for each of the three; small = of each of the two lines.
struct LongSizes { int usual, middle, small; };
constexpr LongSizes GearSizes {23, 20, 17}, MercSizes {22, 20, 17}, StatSizes {26, 22, 17};   // = mod.js
void SayLong(Screen& screen, const std::string& part, int i, char colour, const std::string& text, const LongSizes& rooms, const LongSizes& sizes);

}  // namespace Armory
