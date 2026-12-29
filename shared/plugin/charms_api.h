// Skorbis QoL Bundle - "charms" service: the Charm Inventory for other plugins.
//
// Version 1: is its window open, open or close it, move the charm under the mouse. Version 2 adds the size and the
// rules of the page, and a call that moves one charm to or from it. The page handle belongs to the QoL Bundle, and so must the player and item handles of a
// transaction that uses it. So the caller hands over unit handles, which belong to nobody, and the QoL Bundle runs the transaction with its own.
// Ask for minimumVersion 1 with Version1Size, or for minimumVersion 2 with sizeof(Table). There is no service while the module Charm Inventory is off.
// Copied into each bundle by tools/sync_shared.py - change it only in shared/plugin.
#pragma once

#include <D2RLPlugin/context.h>
#include <D2RLPlugin/handles.h>
#include <D2RLPlugin/item.h>

#include <cstddef>
#include <cstdint>

namespace SkCharms {

inline constexpr const char*   ProviderId  = "skorbis-qol-bundle";
inline constexpr const char*   ServiceName = "charms";
inline constexpr std::uint32_t Version     = 2;

enum PageFlags : std::uint32_t {
	PageUsable      = 1,   // it is there and may be changed; without this the sizes are 0
	PageCounts      = 2,   // charms on the page work
	InventoryCounts = 4,   // charms in the character inventory work
	OneOfEach       = 8,   // the page takes only one of each unique charm
};
struct Page {
	std::uint32_t structSize;   // sizeof(Page), set by the caller
	std::uint32_t flags;        // PageFlags
	std::uint32_t width, height, freeCells;
	std::uint32_t reserved;
};

struct MoveResult {
	std::uint32_t structSize;   // sizeof(MoveResult), set by the caller
	std::uint32_t result;       // D2RL::Items::Result
	std::uint32_t started;      // 0 = refused before the loader was asked: for sure nothing has moved. 1 = result is the loader's answer
	std::uint32_t reserved;
};

struct Table {
	std::uint32_t serviceSize;
	std::uint32_t serviceVersion;
	bool(__cdecl* isCharmPageOpen)(const D2RL::PluginContext* caller) noexcept;    // UI thread
	bool(__cdecl* toggleCharmPage)(const D2RL::PluginContext* caller) noexcept;    // UI thread
	bool(__cdecl* moveHoveredCharm)(const D2RL::PluginContext* caller) noexcept;   // UI thread or input callback; queues the move, true = queued
	// ---- version 2: the host's game thread only ----
	bool(__cdecl* readPage)(D2RL::UnitHandle player, Page* page) noexcept;         // false = nothing could be read, page is not changed
	// Moves one item (one executeExistingItemTransaction). For CustomPage customPageHandle stays 0: the page is always the Charm Inventory, and only charms go
	// there. true = done; false = see result. As the header of that call says: after an error only a look at the items tells what happened.
	bool(__cdecl* moveItem)(D2RL::UnitHandle player, D2RL::UnitHandle item, const D2RL::Items::ItemPlace* place, MoveResult* result) noexcept;
};
inline constexpr std::uint32_t Version1Size = static_cast<std::uint32_t>(offsetof(Table, readPage));

}  // namespace SkCharms
