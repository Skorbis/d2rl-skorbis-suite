// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// "stash-light" service of the Skorbis UI Bundle: how bright an effect over the stash may be while its Stash Navigation is open.
// A plugin that draws on items asks here, so nothing is drawn over the search's lists and darkened items stay dark.
// No UI Bundle = everything at full brightness. Plain C data only. Any thread.
#pragma once

#include <cstdint>

namespace SkStashLight {

inline constexpr const char* ProviderId  = "skorbis-ui-bundle";
inline constexpr const char* ServiceName = "stash-light";
inline constexpr std::uint32_t Version   = 1;

struct Table {
	std::uint32_t size;   // sizeof(Table) of the provider
	// a rectangle on the screen (overlay pixels): 0 = a box of the search lies over it, less than 1 = the search darkens this item, 1 = normal
	float (__cdecl* light)(float l, float t, float r, float b) noexcept;
};

}  // namespace SkStashLight
