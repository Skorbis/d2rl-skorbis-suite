// Skorbis Merc Bundle - "mercenaries" service: which mercenary is an extra one (part of "several mercenaries").
//
// The game saves one mercenary itself; the Merc Bundle keeps every other one, with all he wears, in its own data file. A plugin that looks
// after the player's items asks here, so it leaves those alone. No Merc Bundle loaded = no service = there is only the game's own one.
// Copied into each bundle by tools/sync_shared.py - change it only in shared/plugin.
#pragma once

#include <cstdint>

namespace SkMercs {

inline constexpr const char*   ProviderId  = "skorbis-merc-bundle";
inline constexpr const char*   ServiceName = "mercenaries";
inline constexpr std::uint32_t Version     = 1;

struct Table {
	std::uint32_t size;   // sizeof(Table) of the provider
	// true = the Merc Bundle saves this one (the game's unit id). Game thread only.
	bool (__cdecl* isExtra)(std::uint32_t unitId) noexcept;
};

}  // namespace SkMercs
