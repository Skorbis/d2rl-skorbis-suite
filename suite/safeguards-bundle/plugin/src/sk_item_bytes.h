// Skorbis shared plugin code - items as bytes, in the game's own save format, written and read by the game's own code.
//
// Used by the Merc Bundle (extra mercenaries' gear in <name>.d2rlp) and the Safeguards Bundle (the vault). One owner of the byte
// witnesses: every call checks that the game's code is the one of build 3.4.95032 (Check) before anybody uses it.
// We never take an item apart: the bytes are the game's own list ("JM", count, items) and go back through the game's own reader.
// Copied into each bundle by tools/sync_shared.py - change it only in shared/plugin.

#pragma once

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace SkItemBytes {

// what build 3.4.95032 writes into a save (byte 4); the game's reader takes 0x48 to 0x69
constexpr std::uint32_t SaveVersion = 0x69;

// The game's code for the two calls, build 3.4.95032 (Skorbis-notes-ghidra.md, "Saving mercenaries"): its address and first 16 bytes.
struct GameCode { std::uint64_t rva; unsigned char bytes[16]; };
// int (game, unit, char** at, char* end, int 0, int mode, int spare): 0 = fine; writes "JM", count, items and moves *at. mode 1 = as for a
// mercenary (the only one proven).
constexpr GameCode WriteItems {0x534EA0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83}};
// int (game, unit, bytes, save version, size, 0, int* used): 0 = fine; puts the items on the unit where the bytes say.
// It does not check for room: an item whose spot is taken is deleted without a word (result 0).
constexpr GameCode ReadItems  {0x41F0B0, {0x48, 0x83, 0xEC, 0x48, 0x41, 0x83, 0xF9, 0x47, 0x75, 0x09, 0x48, 0x83, 0xC4, 0x48, 0xE9, 0xED}};
// int (game, owner, item, buffer, size, 0, mode, object*): how many bytes it wrote (below 1 = refused); one item with what is in its sockets,
// the same bytes as in the list.
constexpr GameCode WriteItem  {0x41FFC0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x49, 0x8B, 0xF9, 0x49, 0x8B, 0xD8}};

// true = the game's code at the address is the expected one
auto GameHas(const D2RL::PluginContext* context, const GameCode& code) -> bool;

// empty = all calls are the ones of build 3.4.95032; else why not (for a log line or a message)
auto Check(const D2RL::PluginContext* context) -> std::string;

// The unit's item list as bytes. Game thread only (inside a native-unit callback). false = the game refused or the list is larger
// than most; out is then empty.
auto WriteUnitItems(const D2RL::PluginContext* context, void* game, void* unit, int mode, std::size_t most, std::string& out) -> bool;

// The game's reader puts the list on the unit. Returns the reader's result (0 = fine); used = how many bytes it took.
auto ReadUnitItems(const D2RL::PluginContext* context, void* game, void* unit, const std::string& bytes, int* used, std::uint32_t version = SaveVersion) -> int;

// One item (and what is in its sockets) as bytes, without the list head. Game thread only. false = the game refused.
auto WriteOneItem(const D2RL::PluginContext* context, void* game, void* owner, void* item, std::string& out) -> bool;
// A list with this one item, for ReadUnitItems.
auto ListOfOne(const std::string& item) -> std::string;

// Where an item lies, as its own bytes say: the 18 bits after its first 44. The only part of an item we ever read or change; stats, sockets
// and rolls stay the game's own bytes. page: 1 inventory, 4 cube, 5 stash, 7 a plugin's page; x and y go to 15.
// For an item on a plugin's page the loader writes 32 bytes more after the first 5 (whose page it is). WithoutOwner takes them out: then it is
// the same item as anywhere else. ReadPlace, WritePlace and Comparable want it that way (Comparable does it by itself).
auto WithoutOwner(std::string item) -> std::string;
struct Place { int mode = 0, body = 0, x = 0, y = 0, page = 0; };
constexpr int ModeStored = 0, ModeWorn = 1, ModeBelt = 2, PageInventory = 1, PagePlugin = 7;
auto ReadPlace(const std::string& item, Place& place) -> bool;
auto WritePlace(std::string& item, const Place& place) -> bool;
// The bytes without the place and without the marks the game sets and clears by itself (new, just saved, from a shop, broken ...): the same item
// before and after a load gives the same text.
auto Comparable(std::string item) -> std::string;

// how many items the list says it holds (bytes 2-3 after "JM"); -1 = not a list
auto ListCount(const std::string& bytes) -> int;

// helpers for the stores
auto Crc32(const char* data, std::size_t size) -> std::uint32_t;
auto Hex(const std::string& bytes) -> std::string;

}  // namespace SkItemBytes
