// Skorbis Safeguards Bundle - the vault: items the game could not keep, for every character of the mod. Take out only.
//
// vault.cpp         what is in the vault (the loader's shared plugin data, shared.d2rlp) and taking one out
// vault_rescue.cpp  the copy of every item when a character leaves, and the look at the next start: what is gone comes into the vault
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/units.h>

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
constexpr std::uint32_t GoldCode = 0x20646C67;            // "gld ": quantity = the gold, no bytes

enum class State : std::uint32_t { Here = 0, Out = 1 };   // Out: taken out by "to", who was not saved yet as far as we know
struct Entry {
	std::uint32_t id = 0;
	State         state = State::Here;
	std::string   to;
	Item          item;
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
auto HasSeed(std::uint32_t code, std::uint32_t seed) -> bool;

void TakeOut(std::uint32_t id);                           // any thread; the item goes into the inventory of the local player, the answer is a chat line
auto LastAnswer() -> std::string;

// ---- the rescue (vault_rescue.cpp) --------------------------------------------------------------------------------------------------------
auto Running() noexcept -> bool;                          // the look at the start of this game is done
auto Who() -> std::string;                                // the local character
void Taken(std::uint32_t id);                             // game thread: goes into the character's own data, saved with the character
auto Status() -> std::string;
auto PlaceText(const Facts& facts) -> std::string;        // "shared page 7", "worn by the mercenary" ...
auto PlaceFits(const Item& item) -> bool;                 // the bytes and the facts name the same place
struct Words { std::string name, base; };                 // the game's name in two parts, without the item level the loader can add
auto WordsOf(const Item& item) -> Words;

}  // namespace Vault

void VaultInit(const D2RL::PluginContext* context) noexcept;
void VaultWindowInit(const D2RL::PluginContext* context, bool inputOk) noexcept;   // vault_window.cpp
void VaultWindowToggle() noexcept;                                                 // any thread
void VaultWindowUnload() noexcept;
