// Skorbis QoL Bundle - Remove a Name: what the window part (unpersonalize.cpp) and the item part (unpersonalize_item.cpp) share.
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/native_types.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace SkUnname {

// ---- the game's code, build 3.4.95032 -------------------------------------------------------------------------------------------
constexpr std::uint64_t MayNameRva = 0x36B1D0;    // may this item be personalized? int (item)               wrapped
constexpr std::uint64_t OpenRva    = 0x10DD30;    // what "Personalize" in Anya's menu does                  called, UI thread
constexpr std::uint64_t AnswerRva  = 0x1E3C00;    // the window gets the host's answer, void (message)       called, UI thread
constexpr std::uint64_t FlagRva    = 0x36D8F0;    // void (item, flags, on)                                  called, host
constexpr std::uint64_t NameRva    = 0x36DFA0;    // void (item, text)                                       called, host
constexpr std::uint64_t StateRva   = 0x2A96964;   // the window: 0 closed, 1 empty, 2 item inside, 3 waits for the host   read
constexpr std::uint64_t InsideRva  = 0x2A9696C;   // the item in the window (unit id)                         read

// "" = every place is the one of our build; else the first one that is not: what, address, the bytes that are there, who changed them
auto CheckCode(const D2RL::PluginContext* context) -> std::string;
// every place, one line each, for the console
auto CodeLines(const D2RL::PluginContext* context) -> std::vector<std::string>;
auto CodePlaces() noexcept -> int;

// ---- an item ----------------------------------------------------------------------------------------------------------------------
// has it a name of a player? length = its bytes, -1 = no end found
auto Named(const void* item, int* length = nullptr) noexcept -> bool;

enum class Result { Done, Refused, Wrong };   // Refused: nothing was changed. Wrong: the name is off, but more changed than it should (see the log)
struct Host {
	const D2RL::PluginContext* context;
	void*                      game;
	void*                      player;
};
// Host's game thread. Takes the flag and the name off this item, compares its bytes before and after. why = one short sentence
auto TakeNameOff(const Host& host, void* item, const D2RL::Items::ItemInfo& info, std::string& why) -> Result;
// Host's game thread, for the Armory (item = the native item of editNativeItem). The game marks a worn piece with ItemFlagNoEquip while the character is too weak
// for it, and takes the mark off when the player picks the piece up. A piece that the loader takes off keeps it, also in the save. false = the mark is still there.
auto ClearNoEquip(const D2RL::PluginContext* context, void* item) noexcept -> bool;
// one line for the console: seed, flag, name length and a checksum that stays the same without the name, in another place, after a load
auto Describe(const Host& host, void* item, const D2RL::Items::ItemInfo& info) -> std::string;

}  // namespace SkUnname
