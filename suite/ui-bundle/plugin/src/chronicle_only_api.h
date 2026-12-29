// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// "chronicle-only" service of the Skorbis UI Bundle: the stash window shows nothing but the Chronicle tab, and items only go in.
// The QoL Bundle's Stash Anywhere asks for it when its switch "Only the Chronicle tab" is on, and only for a stash it opened itself.
// No UI Bundle, or the tab can not be used = Stash Anywhere does not open: the full stash never stands in for it. Plain C data only.
#pragma once

#include <cstdint>

namespace SkChronicleOnly {

inline constexpr const char* ProviderId  = "skorbis-ui-bundle";
inline constexpr const char* ServiceName = "chronicle-only";
inline constexpr std::uint32_t Version   = 1;

enum State : std::int32_t {
	Usable    = 0,
	ModuleOff = 1,   // Chronicle Tab is switched off in the settings
	NoTab     = 2,   // the stash window has no such tab: the option of the data mod is off
	NoLoader  = 3,   // this D2RLoader lacks something the tab needs
	NotSeen   = 4,   // the game has not built the stash window yet, so nobody knows whether the tab is in there: open it, then ask with opened()
	OldMod    = 5,   // the tab is there, but parts of it are missing: the data mod and the plugin are not from the same version
};

struct Table {
	std::uint32_t size;                          // sizeof(Table) of the provider
	std::int32_t (__cdecl* state)() noexcept;    // UI thread
	void (__cdecl* only)(bool on) noexcept;      // any thread. true = the open stash shows only the Chronicle tab; false = everything again
	std::int32_t (__cdecl* opened)() noexcept;   // UI thread, right after the window was opened: goes to the tab at once, before anything is drawn. The answer is a State, now for certain
	bool (__cdecl* shown)() noexcept;            // UI thread: the stash is open on the Chronicle tab
	// for the host's check of a place in the stash:
	bool (__cdecl* hand)(std::uint32_t itemId, std::uint32_t cell) noexcept;   // any thread: the Chronicle tab itself sent this item from the hand to this cell (x low, y high 16 bits)
	bool (__cdecl* moving)() noexcept;           // game thread: a move of the Chronicle tab is being done right now, on this thread
};

}  // namespace SkChronicleOnly
