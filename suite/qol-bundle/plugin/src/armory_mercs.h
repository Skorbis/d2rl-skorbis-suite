// Skorbis QoL Bundle - Armory, the page "Mercenaries": a look at the mercenaries the player had when he saved a build. Only to look at: Equip never
// touches a mercenary, so armory_plan.* knows nothing of this file. No SDK in here (tests/armory_mercs_tests.cpp, tests/armory_draw.cpp).
//
// armory_mercs.cpp        what is kept, how it is stored and read, the page
// armory_sockets.cpp      colours and sockets of the worn gear, on this page and on the page Equipment
// armory_mercs_game.cpp   finds the mercenaries and what they wear
//
// They do not lie in the text of the build. Each has a value of his own beside it, with a short head in front:
//   armory.mercs.<build>       the head: which build it belongs to and the checksum of each part. No head = nothing is kept
//   armory.mercs.<build>.<n>   one mercenary
// So half a save can never show the wrong ones, and the window reads them only while this page is open.
#pragma once

#include "armory_view.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Armory {

constexpr int         MostMercs    = 5;      // = MERCS in mod.js armoryWindow()
constexpr std::size_t MostPieces   = 10;     // body locations 1 to 10: a mercenary has one weapon set
constexpr std::size_t MostWord     = 96;     // bytes: a name, a type, a portrait
constexpr std::size_t MostItemName = 160;    // bytes
constexpr std::size_t MostItemText = 2048;   // bytes, see CutText. 5 builds with 5 full mercenaries each stay under 600 KiB of the loader's 1 MiB for each character

struct MercPiece { SavedItem item; std::string text; };   // text = the game's own, with its colour codes, as it was at the save. "" = not known then
struct SavedMerc {
	std::string            name, type;             // "Razan", "Desert Mercenary"
	std::string            icon;                   // his portrait below HIREABLES, "" = none
	std::uint32_t          classId = 0, act = 0, level = 0;
	bool                   dead  = false;          // at the save
	bool                   known = true;           // false = what he wears could not be read
	std::vector<MercPiece> gear;
};

// ---- stored ------------------------------------------------------------------------------------------------------------------------------

enum class Kept : std::uint32_t {
	Never,        // nothing of it is stored: the build was saved before there was this page
	Good,         // also when there was none
	Unreadable,   // damaged or from a newer version
	Whose,        // not kept: nobody could say which mercenaries are the player's
	NoRoom,       // not kept: the loader did not take them
};
struct MercSet { Kept kept = Kept::Never; std::vector<SavedMerc> mercs; };

struct MercStore {   // the character's data of this plugin
	virtual ~MercStore() = default;
	virtual auto Get(const std::string& key, std::string& value) -> bool = 0;         // false = not there or not readable
	virtual auto Set(const std::string& key, const std::string& value) -> bool = 0;   // false = refused, the old value may still be there
	virtual auto Remove(const std::string& key) -> bool = 0;                          // true also when it was not there
};
// Puts them beside this build, in place of those from the last save. set.kept = Whose stores only that. The answer is what is kept now.
auto KeepMercs(MercStore& store, int index, const Build& build, const MercSet& set) -> Kept;
auto LoadMercs(MercStore& store, int index, const Build* build) -> MercSet;   // build = the one they must belong to, null = whatever is there
void DropMercs(MercStore& store, int index);
auto MercHeadText(MercStore& store, int index) -> std::string;   // changes with every save that keeps others

auto WriteMerc(const SavedMerc& merc) -> std::string;            // cuts what is too long
auto ReadMerc(const std::string& text, SavedMerc& merc) -> bool;
auto CutText(const std::string& text, std::size_t most) -> std::string;   // the lines that are read last go: the name of the item stays
auto CutName(std::string text, std::size_t most) -> std::string;          // never in the middle of a letter
auto FitName(const std::string& text, int room, int size) -> std::string;      // Fit, never in the middle of a letter
auto FitTwoAt(const std::string& text, int room, int size) -> std::string;   // for a text box of two lines

// ---- the page --------------------------------------------------------------------------------------------------------------------------------

constexpr auto EveryPlace() -> std::array<bool, MostPieces + 1> { std::array<bool, MostPieces + 1> all {}; all.fill(true); return all; }
struct MercLook {                                                         // made on the game thread
	std::shared_ptr<const MercSet>                                 set;
	std::array<std::array<std::uint64_t, MostPieces + 1>, MostMercs> unit {};   // by body location: this very item, while it is still there
	std::map<int, Sockets> sockets;                                        // SocketPlace(mercenary, body location) -> what is in them
	std::array<bool, MostPieces + 1> has = EveryPlace();                  // by body location: the places a mercenary has in this game (the mod decides)
};
auto MercHas(const MercLook& look, std::size_t merc, int body) -> bool;    // also a place where this one wore something when it was saved
auto MercPlaces(const MercLook& look, std::size_t merc) -> std::vector<int>;   // the lines of the list beside the doll, by body location
void DrawMercs(const Choice& look, const View& view, Screen& screen);
auto MercNote(const View& view) -> std::string;                           // for the frame at the bottom
auto NoUse(const State& now) -> std::vector<std::string>;                  // the names of worn pieces that can not be used now: red or broken. They are saved all the same
auto SavedText(const std::string& build, Kept kept, const std::vector<std::string>& noUse = {}) -> std::string;   // the answer to Save, at most two lines there
auto NoUseText(Kept kept, const std::vector<std::string>& noUse) -> std::string;   // a second chat line with all the names, "" = the answer has said it
auto MercCount(const View& view) -> int;                                                 // so many portraits
auto MercPicked(const Choice& look, const View& view) -> int;                            // -1 = none is shown
auto MercItem(const View& view, int merc, int body) -> const SavedItem*;
// EVERY text and effect of a mercenary's piece comes from here (ItemSpots in armory_look.cpp takes them for this page): the pieces of the picked one, each in
// its place of the doll and in the list. The item itself while it is there, else the text from the save.
auto MercSpots(const Choice& look, const View& view, Screen& screen) -> std::vector<ItemSpot>;

// ---- pictures as in the inventory: armory_sockets.cpp ---------------------------------------------------------------------------------------------------

constexpr std::size_t MostSockets = 6;                                   // So and Ge in mod.js
constexpr auto SocketPlace(int merc, int body) -> int { return (merc + 1) * 100 + body; }   // merc -1 = the character's own gear, body 1 to 12
using SocketNote = std::map<int, Sockets>;                               // by SocketPlace
auto BuildMark(const Build& build) -> std::uint32_t;                     // changes with every save of other gear or points, not with name or colour
auto WriteSockets(std::uint32_t build, const SocketNote& note) -> std::string;
auto ReadSockets(const std::string& text, std::uint32_t build, SocketNote& note) -> bool;   // false = damaged, newer or of another build: nothing is taken
void KeepSockets(MercStore& store, int index, const Build& build, const SocketNote& note);
auto LoadSockets(MercStore& store, int index, const Build& build) -> SocketNote;   // empty = nothing is known
void DropSockets(MercStore& store, int index);
auto WithPictures(Sockets now, const Sockets& saved) -> Sockets;         // what is there now; which picture a jewel has can only be known from the save
// Which of its six pictures a jewel in a socket has, by the bytes of the piece it is in (SkItemBytes::WriteOneItem). -1 = not found there
auto JewelPicture(const std::string& piece, std::uint32_t seed, std::uint32_t quality) -> int;
auto SocketAt(int count, int width, int height, int i) -> std::pair<int, int>;   // the middle of socket i in half cells of the piece, 0, 0 = no place
auto PieceColour(const ItemKey& key) -> std::string;                     // the end of the name of its coloured picture in mod.js, "" = the game does not colour it
void DrawPiece(Screen& screen, const std::string& id, int place, const SavedItem* item);   // id = Ska or Skm; null = none
void DrawSockets(const Choice& look, const View& view, Screen& screen);   // of all pieces on the open page. Also alone, when only the pointer has moved

// ---- the game's side: armory_mercs_game.cpp ----------------------------------------------------------------------------------------------------------

struct MercWords { std::uint64_t unit = 0; std::uint32_t code = 0, quality = 0, graphic = 0; std::string name, text; Sockets sockets; };   // of one worn item
using MercWordList = std::vector<MercWords>;

}  // namespace Armory
