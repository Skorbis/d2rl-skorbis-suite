// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// Where the buttons of the Skorbis bundles stand until the player picks another place (inventory_slots_api.h). One list for all bundles: each one
// registers its own button, and two with the same place would hide each other.
//
//   stash:     1 Vault          2 Armory            3 empty                         4 Deposit
//   inventory: 1 Charm Inventory   2 Identify All   3 Lock (only while it is on)    4 Stash Anywhere
#pragma once

#include "inventory_slots_api.h"

#include <string_view>

namespace SkFirst {

inline constexpr const char* Vault = "safeguards.vault", * Armory = "qol.armory", * Deposit = "qol.deposit", * Identify = "qol.identify", * Charms = "ui.charm", * Lock = "qol.lock",
	* Stash = "qol.stash";

// In the UI Bundle's settings file, [inventory_slots]: this line = its slots know these places (inventory_places.h, Settle). A profile without it is older.
inline constexpr const char* MarkSection = "inventory_slots", * MarkKey = "first_places", * Mark = "2";

struct Place { const char* id; std::uint32_t windows; std::uint32_t window; int slot; };   // windows = where it may stand, window + slot = its first place
inline constexpr std::uint32_t Both = SkInvSlots::Inventory | SkInvSlots::Stash;
inline constexpr Place All[] = {
	{Charms,   SkInvSlots::Inventory, SkInvSlots::Inventory, 1},
	{Stash,    SkInvSlots::Inventory, SkInvSlots::Inventory, 4},
	{Identify, Both,                  SkInvSlots::Inventory, 2},
	{Vault,    Both,                  SkInvSlots::Stash,     1},
	{Armory,   Both,                  SkInvSlots::Stash,     2},
	{Deposit,  Both,                  SkInvSlots::Stash,     4},
	{Lock,     Both,                  SkInvSlots::Inventory, 3},
};
constexpr auto Of(std::string_view id) noexcept -> Place {
	for (const auto& p : All) if (id == p.id) return p;
	return {"", 0, 0, 0};
}

inline auto Register(const SkInvSlots::Table* slots, const char* id, const char* name) noexcept -> bool {   // version 2 of the service
	const Place p = Of(id);
	return p.slot > 0 && slots->registerButtonFor(id, name, p.windows, p.window, p.slot);
}

}  // namespace SkFirst
