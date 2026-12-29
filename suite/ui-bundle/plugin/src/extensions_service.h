// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// Hands the settings pages of a bundle (SkModel sections, settings_model.h) to Options > Extensions of the Skorbis Safeguards Bundle.
#pragma once

#include <D2RLPlugin/api.h>

struct SkExtBundle {
	const char* name;              // the group's header
	const char* version;
	void (*reload)() noexcept;     // read the toml again (the tab wrote it); then the section's own apply is called
};
// Publishes the service "extensions-settings" (extensions_api.h). Call after every SkModel::RegisterSection. true = published
auto SkExtPublish(const D2RL::PluginContext* context, const SkExtBundle& bundle) noexcept -> bool;
