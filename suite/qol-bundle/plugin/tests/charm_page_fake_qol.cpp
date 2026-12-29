// A pretend QoL Bundle for charm_page_dll_tests.cpp: only what the UI Bundle asks it. FAKE_OLD = one without a Charm Inventory.
#include <D2RLPlugin/api.h>

static constexpr D2RL::PluginInfo Info {
	.infoSize = D2RL::PluginInfoSize, .abiVersion = D2RL_PLUGIN_ABI_VERSION, .id = "skorbis-qol-bundle", .name = "Skorbis QoL Bundle", .version = "0.0.0", .author = "Skorbis", .description = "",
	.flags = D2RL::PluginFlags::Shared,
};
D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* { return &Info; }
#ifndef FAKE_OLD
static int Held = 0;
D2RL_PLUGIN_EXPORT void SetHeld(int held) noexcept { Held = held; }
D2RL_PLUGIN_EXPORT auto SkorbisQolCharmPageHeld() noexcept -> int { return Held; }
#endif
