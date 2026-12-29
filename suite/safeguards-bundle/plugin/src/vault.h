// Skorbis Safeguards Bundle - the vault: items the game could not keep, for every character of the mod. Take out only.
//
// vault.cpp         what is in the vault (the loader's shared plugin data, shared.d2rlp) and taking one out
// vault_button.cpp  the button on the stash or in the inventory that opens the window (vault_window.cpp)
// vault_rescue.cpp  the copy of every item when a character leaves, and the look at the next start: what is gone comes into the vault. Was the
//                   character played without this bundle in between, the vault can not know why an item is gone: then the player is asked
// vault_in.cpp      worn gear that the Armory puts in when everything is full, with a file of its own (vault_disk.cpp); vault_armory.cpp = its steps in the game
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <tuple>
#include <vector>

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/units.h>

#include "vault_all.h"
#include "vault_in.h"

namespace Vault {

// Where the item was and what it is. Goes into the files as it is: only add fields at the end, with a new Format in vault.cpp.
struct Facts {
	std::uint32_t code = 0, classId = 0, quality = 0, generationSeed = 0, quantity = 0, sockets = 0, filled = 0, width = 1, height = 1, graphic = 0, flags = 0;
	std::uint32_t container = 0;                          // D2RL::Items::ItemContainer
	std::int32_t  page = -1, tab = -1, body = 0, x = 0, y = 0;
	std::uint32_t merc = 0;                               // 1 = the mercenary had it
	std::uint32_t version = 0;                            // save version of the bytes
	std::uint32_t record = 0;                             // row of the unique / set table + 1, 0 = none (for the picture)
	std::uint64_t when = 0;                               // seconds since 1970: put into the vault
};
static_assert(sizeof(Facts) == 88);

struct Item {
	Facts       facts;
	std::string name, who, bytes;                         // name as the game shows it ("" = not known), who = the character
	std::string tip;                                      // the game's own tooltip of the item, colour codes and all, from the bottom line up ("" = not known)
};
constexpr std::uint32_t FromGolem = 100;                  // Facts::container: an Iron Golem was made of it (no container of the loader has this number)
constexpr std::uint32_t GoldCode = 0x20646C67;            // "gld ": quantity = the gold, no bytes

// Out: taken out by "to", who was not saved yet as far as we know. Waiting: it is not in the vault, the player is asked first ("Not sure"); "to" =
// the character who is asked, "" = every one (the shared stash). A version that does not know Waiting leaves such an entry as it is.
// Coming: only in the file of vault_in.h, never in the loader's data. Equip put it in, and "to" is not known to be saved without it.
enum class State : std::uint32_t { Here = 0, Out = 1, Waiting = 2, Coming = 3 };
// why a copy can not be trusted, see JudgeOwn. Equip = no copy at all: the Armory put it in, and the save after that is not sure (only in that file)
enum class Why : std::uint32_t { Sure = 0, Played = 1, NoTime = 2, OtherTime = 3, NotLooked = 4, Guest = 5, Equip = 6 };
// What belongs to a question. Goes into the files as it is: only add fields at the end.
struct Ask {
	std::uint64_t number = 0;                              // which copy the item was missing from ...
	std::uint64_t copied = 0;                              // ... when that one was made (100 ns since 1970), 0 = not known
	std::int64_t  before = 0;                              // gold only: what the character had in that copy
	std::uint32_t index = 0;                               // ... and the item's place in it
	Why           why = Why::Sure;
	std::uint32_t twins = 0;                               // items that can not be told from it and were there when the question came up
	// kinds that have a place on the stash's pages for gems, runes and materials: how many of that kind lay elsewhere then
	std::uint32_t stacks = 0;                              // 1 = it is such a kind, 2 = and "others" has the stash's page for them too
	std::uint32_t others = 0;                              // in the shared stash
	std::uint32_t mine = 0;                                // with the character of that game, whose name has the checksum "judge"
	std::uint32_t judge = 0;
	std::uint32_t equals = 0;                              // how many like it the copies had, itself too: so many can be lost, 0 = not counted (one)
};
static_assert(sizeof(Ask) == 56);
struct Entry {
	std::uint32_t id = 0;
	State         state = State::Here;
	std::string   to;
	Item          item;
	Ask           ask;                                    // Waiting only
	bool          back = false;                           // Coming only: he has it again, only his next start has to look at it. Not in the vault for anybody
};

// ---- the game thread's view of this game (vault_rescue.cpp) ---------------------------------------------------------------------------
struct Services {
	const D2RL::PluginContext*     context   = nullptr;
	const D2RL::PluginDataService* data      = nullptr;
	const D2RL::UnitService*       units     = nullptr;
	const D2RL::InventoryService*  inventory = nullptr;
	const D2RL::ItemService*       items     = nullptr;
	const D2RL::StatService*       stats     = nullptr;
	const D2RL::ThreadService*     threads   = nullptr;
};
extern Services Sv;

void Log(const std::string& text);
void Tell(const std::string& text);                       // log + a chat line for the player

auto Pack(const std::vector<Item>& list, bool tips = true) -> std::string;
auto Unpack(const std::string& value, std::vector<Item>& list) -> bool;
template <typename T> void Put(std::string& to, const T& value) { to.append(reinterpret_cast<const char*>(&value), sizeof(value)); }

// the loader's shared data of this plugin (any thread)
auto SharedRead(const std::string& key, std::string& value) -> bool;   // false = not there or not readable
auto SharedWrite(const std::string& key, const std::string& value) -> bool;
void SharedRemove(const std::string& key);

// ---- the vault (vault.cpp) --------------------------------------------------------------------------------------------------------------
// mode = "sc3" / "hc2" ...: softcore and hardcore apart, and each version of the game (1 Classic, 2 Lord of Destruction, 3 Reign of the Warlock).
void Open(const std::string& mode);                       // reads it once per mode
auto Mode() -> std::string;                               // "" = no game yet
auto List() -> std::vector<Entry>;                        // what can be taken out (state Here), a copy
auto Generation() noexcept -> std::uint32_t;              // changes with every change
auto Add(const Item& item) -> std::uint32_t;              // its number, 0 = could not be written
void Settle(const std::string& who, const std::vector<std::uint32_t>& saved);   // who comes back: what the save has is gone from the vault, the rest is there again
auto SameItem(const Item& a, const Item& b) -> bool;       // by the seed; a runeword has none, then by its bytes
auto HasItem(const Item& item) -> bool;                    // the same item can be taken out already
auto Find(std::uint32_t id, Entry& entry) -> bool;         // also one that is out
void Drop(std::uint32_t id, const std::string& why);      // the item turned out to be somewhere else: this one would be a second one
// "Not sure": missing, but nobody knows why. One value per item like the vault's own, so the answer "I lost it" is one single write: the item is
// either still waiting or in the vault, also when the game ends in that moment.
auto Wait(const Item& item, const std::string& who, const Ask& ask) -> std::uint32_t;   // its number, 0 = could not be written
auto Waits(const std::string& who) -> std::vector<Entry>;  // what this character is asked about, the shared stash with it
void Renamed(const std::string& from, const std::string& to);   // the character has another name now, his questions go with him
void NotBefore(std::uint32_t id);                         // numbers up to this one are used, also when the shared data does not know it (a crash)
auto Lost(std::uint32_t id) -> bool;                       // the answer "I lost it": from now on it can be taken out. false = could not be written
// What was made in this game, by its mark, for the vault and Equip together. Only for a game version whose list of item numbers can not be emptied
// (sk_item_bytes.h): there a second time would delete the item, so it is not tried.
void GameBegins();                                        // nothing yet
auto MadeInThisGame(const Item& item) -> bool;

// The one way the vault makes an item, for taking out and for Equip's way back (game thread). "bytes" say where it goes, and that place was free right before.
// What came is found there, not by its mark: a runeword without one of its runes is another one for us. Never less than what was stored: if something is missing in
// its sockets, all that came is destroyed again.
struct Spot { D2RL::Items::ItemContainer container = D2RL::Items::ItemContainer::Inventory; int x = 0, y = 0; };   // Equipment: x = the place on the body
enum class Outcome {
	Nothing,                                              // nothing came, or something else that is gone again
	Whole,
	Unwhole,                                              // without all that is in its sockets, and gone again
	Stuck,                                                // the same, but it could not be destroyed: it is there
};
auto MakeOne(void* game, void* player, D2RL::PlayerHandle who, D2RL::UnitHandle owner, const Item& item, const std::string& bytes, const Spot& spot, D2RL::UnitHandle& unit) -> Outcome;
auto PlaceUnit(D2RL::PlayerHandle who, D2RL::UnitHandle owner, D2RL::UnitHandle unit, const Spot& spot) -> D2RL::Items::Result;   // the loader's own step
auto SameInside(const Item& a, const Item& b) -> bool;     // the same things in the sockets
auto Numbered(const Item& item) -> bool;                  // can this one item be told from every other: by its seed or by the number in its bytes

// ---- worn gear that Equip puts in: vault_in.h has the rules, its file is written at once. Its entries are in the lists above like all others ------------------
void FileOpen();                                          // the place of the file; once, at the start of the program
auto FileGood() -> bool;                                  // false = it can not be read, so nothing is put in and nothing is written
auto Filed() -> std::vector<Entry>;                       // its entries of this mode, in every state
auto EntryOf(const VaultIn::Piece& piece, Entry& entry) -> bool;
auto PackAsk(const Ask& ask) -> std::string;
auto FileStart(VaultIn::Comer comer, VaultIn::Sight& sight) -> std::vector<VaultIn::Decision>;   // a character comes
auto FileComing(std::uint32_t id) -> bool;                 // an entry of any mode that waits for the character whose data has this number
auto FileOf(const std::string& who) -> std::vector<Entry>;   // what waits for him, "back" too, in every mode
void FileDoubt(std::uint32_t id);                         // a number could not be written into his data: the next start asks
void FileAlive();                                         // every ten seconds, and when he leaves
auto PutIn(const Item& item, const std::string& who, VaultIn::Steps& steps, std::uint32_t& id, std::string& why, std::uint32_t again) -> VaultIn::Went;   // again = BackOf
auto PutBack(std::uint32_t id, VaultIn::Steps& steps) -> bool;

void TakeOut(std::uint32_t id);                           // any thread; the item goes into the inventory of the local player, the answer is a chat line
// "Take all out": each of these the same way, the next one when the last one has its answer. The window asks for the next one, about ten times a second
void TakeAll(std::vector<VaultAll::One> list);            // the list = the order; nothing while the last one still runs
void TakeNext();
void TakeNoMore();                                        // the window closed: the rest stays
auto LastAnswer() -> std::string;
void SetAnswer(const std::string& text);                  // shown in the window

// ---- the rescue (vault_rescue.cpp) --------------------------------------------------------------------------------------------------------
auto Works() noexcept -> bool;                            // the loader and the game have what the vault needs
auto Running() noexcept -> bool;                          // the look at the start of this game is done
auto Who() -> std::string;                                // the local character
auto WaitsFor(const Entry& entry) -> std::string;         // the character who must come first (his last game did not end well), "" = nobody
void GuestLook() noexcept;                                 // UI thread, now and then: is the character a guest in somebody else's game
void Taken(std::uint32_t id);                             // game thread: goes into the character's own data, saved with the character
void Answered(const std::vector<std::uint32_t>& ids, bool lost);   // any thread: "I lost it" / "I sold or used it"; what came of it is a chat line
auto Status() -> std::string;
// for vault_armory.cpp, game thread
using ItemMark = std::tuple<int, std::uint32_t, std::uint32_t>;   // tells one item from every other: 1, code, seed or 2, code, checksum of its front; 0 = it can not be told
auto ReadOne(void* game, void* player, const D2RL::Items::ItemInfo& info, Item& item) -> bool;   // as the copies have it
struct Likes { int count = 0; bool unsure = false; D2RL::Items::ItemInfo info {}; };   // unsure = something that can be one is not readable; info = the last one
auto MarkFor(const Item& item) -> ItemMark;
auto LikesOf(void* game, void* player, const Item& item, bool golem = false) -> Likes;   // on him, in his stash and the shared one, on the cursor, his mercenaries, his corpse; golem = and what his Iron Golem is made of
auto BackOf(const Item& item) -> std::uint32_t;           // an entry with "back" that is this item of this character, 0 = none
auto KnownElsewhere(const Item& item) -> std::string;     // the vault, a hidden page or another character has one like it: which, "" = nobody
auto NoteIn(std::uint32_t id, bool on) -> bool;           // the number in his own data, saved with him
auto NotesKnown() -> bool;                                // his own data could be read when he came
auto OwnPlayer() -> D2RL::PlayerHandle;
auto PlaceText(const Facts& facts) -> std::string;        // "shared page 7", "worn by the mercenary" ...
auto PlaceFits(const Item& item) -> bool;                 // the bytes and the facts name the same place
struct Words { std::string name, base; };                 // the game's name in two parts, without the item level the loader can add
auto WordsOf(const Item& item) -> Words;

}  // namespace Vault

void VaultInit(const D2RL::PluginContext* context) noexcept;
void VaultWindowInit(const D2RL::PluginContext* context, bool inputOk) noexcept;   // vault_window.cpp
void VaultWindowToggle() noexcept;                                                 // any thread
void VaultWindowFromButton() noexcept;                                             // any thread: like the hotkey, and the stash closes for it
void VaultWindowUnload() noexcept;
void VaultArmoryInit(const D2RL::PluginContext* context) noexcept;                 // vault_armory.cpp, once every plugin is loaded
void VaultArmoryUnload() noexcept;
void VaultButtonInit(const D2RL::PluginContext* context) noexcept;                 // vault_button.cpp, after VaultWindowInit
void VaultButtonUnload() noexcept;
auto VaultButtonOnUiMessage(const D2RL::SharedEvents::UiMessageEvent* event) noexcept -> bool;   // true = ours
void VaultButtonWatch() noexcept;                                                  // about ten times a second in a game
auto VaultButtonStatus() -> std::string;
