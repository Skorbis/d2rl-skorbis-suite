// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// "automap" service of the Skorbis UI Bundle: where its second, big map stands when both maps are on the screen (module Automap).
//
// Everything else about the map comes from the SDK (Overlay getAutomapInfo, worldToAutomap): they know the map of the game's own panel,
// which is the small one then. A plugin that draws marks on the map asks here for the big one too. No UI Bundle, the module off or one map only = false.
// Plain C data only. All calls on the game's UI thread.
#pragma once

#include <cstdint>

namespace SkAutomap {

inline constexpr const char* ProviderId  = "skorbis-ui-bundle";
inline constexpr const char* ServiceName = "automap";
inline constexpr std::uint32_t Version   = 1;

struct Table {
	std::uint32_t size;   // sizeof(Table) of the provider
	// The second map: its middle in window pixels and its size against the small one (a mark dx pixels from the middle of the small map
	// stands dx * ratio pixels from the middle of the big one). false = there is no second map now, nothing is written.
	bool (__cdecl* second)(float* x, float* y, float* ratio) noexcept;
	// How strong the lines of the second map are: maxOpacity, highOpacity, lowOpacity, minOpacity as in automaphd.json. The numbers in the
	// game's panel belong to the small map then. false = as above.
	bool (__cdecl* secondOpacity)(float* four) noexcept;
	// Look at "size" first, an older table ends before it. Something stands above the map text at the top right and needs this much room there (pixels at 1440
	// high). Ask again at least every half second, or the text moves up again. false = the text makes no room (the data mod's option Automap is off).
	bool (__cdecl* roomAboveText)(float pixels) noexcept;
};

}  // namespace SkAutomap
