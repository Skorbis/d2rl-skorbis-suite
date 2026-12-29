// Skorbis QoL Bundle - "iron-golem" service: does the player want the item of his Iron Golem in the vault?
//
// The QoL Bundle has the switch, the vault of the Safeguards Bundle does the work. The vault asks here, never the other way round: the Safeguards
// Bundle already uses the QoL Bundle's settings service, and the loader refuses two plugins that depend on each other.
// Copied into each bundle by tools/sync_shared.py - change it only in shared/plugin.
#pragma once

#include <cstdint>

namespace SkGolem {

inline constexpr const char*   ProviderId  = "skorbis-qol-bundle";
inline constexpr const char*   ServiceName = "iron-golem";
inline constexpr std::uint32_t Version     = 1;

struct Table {
	std::uint32_t size;   // sizeof(Table) of the provider
	// true = switched on. Any thread, often.
	bool (__cdecl* wanted)() noexcept;
	// The vault says once that it is there, and whether it works with this game and this loader. Any thread.
	void (__cdecl* vaultHere)(bool works) noexcept;
};

}  // namespace SkGolem
