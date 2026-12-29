// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// A small toml reader + one-line writer for any toml text (sk_toml.cpp), and the config copies the Plugin Settings Guard puts back
// after a D2RMM Install.
#pragma once

#include <filesystem>
#include <map>
#include <string>

#include <D2RLPlugin/api.h>

// [section] -> key -> value (quotes and comments removed). Top-level keys are in section "".
auto SkTomlRead(const std::string& text) noexcept -> std::map<std::string, std::map<std::string, std::string>>;
// One key of a toml text set to a value; every other line + comment stays (adds the key, or the whole section, when missing).
// quote: 1 = always "...", 0 = never, -1 = by the value (true / false / numbers bare, any other text quoted).
auto SkTomlSet(const std::string& text, const char* section, const char* key, const std::string& value, int quote) noexcept -> std::string;
// A settings file before one key of it is changed. Missing = a new file may be made. Unreadable = it is there but could not be read whole (another program
// has it open): then nobody may write, or the file and its copy would shrink to that one key.
enum class SkFile { Read, Missing, Unreadable };
auto SkTomlFile(const std::filesystem::path& path, std::string& text) noexcept -> SkFile;
// The toml copies kept outside D2RMM's reach: Saved Games\Diablo II Resurrected\mods\<mod>\Skorbis\config-copies\<file>.
// SkConfigCopyInit once at load (it reads the config folder + mod name from the context), then SkConfigCopy after every write.
// No folder mods\<mod> under Saved Games yet = no copy this time.
void SkConfigCopyInit(const D2RL::PluginContext* context) noexcept;
void SkConfigCopy(const std::wstring& fileName) noexcept;
auto SkConfigCopyPath(const std::wstring& fileName) noexcept -> std::filesystem::path;   // where the copy is or would be; empty = nobody can tell
// The other way, for a file that is missing in the config folder: 1 = its copy was put there, 0 = there is no copy, -1 = there is one but it could not
// be put back (or nobody can tell). Never touches a file that is there.
auto SkConfigBack(const std::wstring& fileName) noexcept -> int;
