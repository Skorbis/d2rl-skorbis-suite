// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// A small toml reader + one-line writer for any toml text (sk_toml.cpp), and the config copies the Plugin Settings Guard puts back
// after a D2RMM Install.
#pragma once

#include <map>
#include <string>

#include <D2RLPlugin/api.h>

// [section] -> key -> value (quotes and comments removed). Top-level keys are in section "".
auto SkTomlRead(const std::string& text) noexcept -> std::map<std::string, std::map<std::string, std::string>>;
// One key of a toml text set to a value; every other line + comment stays (adds the key, or the whole section, when missing).
// quote: 1 = always "...", 0 = never, -1 = by the value (true / false / numbers bare, any other text quoted).
auto SkTomlSet(const std::string& text, const char* section, const char* key, const std::string& value, int quote) noexcept -> std::string;
// The toml copies kept outside D2RMM's reach: Saved Games\Diablo II Resurrected\mods\<mod>\Skorbis\config-copies\<file>.
// SkConfigCopyInit once at load (it reads the config folder + mod name from the context), then SkConfigCopy after every write.
void SkConfigCopyInit(const D2RL::PluginContext* context) noexcept;
void SkConfigCopy(const std::wstring& fileName) noexcept;
