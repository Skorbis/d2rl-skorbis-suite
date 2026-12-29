// Skorbis UI Bundle - "item-lock" service: may a charm be moved now?
//
// The Charm Inventory of the UI Bundle moves charms on the host, by its hotkey and through its service "charms". No command of the player says so,
// and the Lock of the QoL Bundle can not see it. So the Charm Inventory asks at the moment of the move.
// The UI Bundle has the service and the QoL Bundle leaves its two functions there, not the other way round: the QoL Bundle already uses the UI Bundle's
// services, and the loader refuses two plugins that depend on each other.
// No QoL Bundle, an older one or its Lock switched off = nothing is locked.
// Copied into each bundle by tools/sync_shared.py - change it only in shared/plugin.
#pragma once

#include <cstdint>

namespace SkItemLock {

inline constexpr const char*   ProviderId  = "skorbis-ui-bundle";
inline constexpr const char*   ServiceName = "item-lock";
inline constexpr std::uint32_t Version     = 1;

// true = a charm in this container (the number of D2RL::Items::ItemContainer) stays where it is. UI thread or the host's game thread.
using CharmLockedFn = bool(__cdecl*)(std::uint32_t container) noexcept;
// The move was refused because of it: the player gets his line. Any thread.
using RefusedFn = void(__cdecl*)() noexcept;

struct Table {
	std::uint32_t size;   // sizeof(Table) of the provider
	// Both functions, or nullptr twice before the plugin unloads: after that call neither runs any more. Any thread, but not from inside one of the two.
	void (__cdecl* setLock)(CharmLockedFn locked, RefusedFn refused) noexcept;
};

}  // namespace SkItemLock
