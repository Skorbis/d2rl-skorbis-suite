// Skorbis Safeguards Bundle - shared declarations of the d2rl-skorbis-safeguards-bundle plugin (Options > Extensions).
// (The Plugin Settings Guard, aaa-plugin-settings-guard.dll, is its own small DLL: configs_plugin.cpp.)
#pragma once

#include <cstdint>
#include <string>

#include <D2RLPlugin/api.h>

#include "sk_input.h"   // shared: mouse, wheel and typing (SDK input listener only - no window hook in this bundle)
#include "sk_toml.h"    // shared: toml reader / writer + the config copies

#define SKORBIS_SAFEGUARDS_VERSION "0.4.0"   // both DLLs + the data mod share it

// Loader services (main.cpp queries them once).
extern const D2RL::WidgetService*      widgets;
extern const D2RL::ThreadService*      threads;
extern const D2RL::SharedEventService* events;

// ---- the bundles that hand their settings to the tab (ext_link.cpp) -----------------------------------------------------
// The service "extensions-settings" (extensions_api.h) of the Skorbis UI Bundle: its sections become group 0 of the tab, its toml
// (skorbis-ui-bundle.toml) is the "main" file of the tab (keys top level in profile files, as before).
#ifdef SKORBIS_TEST
void TestInit(const D2RL::PluginContext* context);   // test builds only: a console command from a source outside the repo
#endif
void ExtLinkInit(const D2RL::PluginContext* context) noexcept;
// Once, when the tab is first needed (every plugin is loaded by then): looks for the service. Returns the tab's mode.
enum class TabMode : int { Full, NoInput, OldUi };
auto ExtLinkDecide(bool inputOk) noexcept -> TabMode;
auto ExtLinkConnected() noexcept -> bool;      // the service bundle's sections are registered (group 0)
auto ExtLinkOtherBundle(const char* id, int group) noexcept -> bool;   // another bundle with the same service: its sections into this group; false = it has none
auto ExtLinkStatus() noexcept -> std::string;
// the service bundle's toml (cached; HostCfgReload re-reads the file)
void HostCfgReload() noexcept;
auto HostCfg(const char* section, const char* key, const char* fallback) noexcept -> std::string;
auto HostCfgNames(const std::string& value) noexcept -> bool;   // some key of the file has this value
auto HostCfgSet(const char* section, const char* key, const std::string& value, int quote = -1) noexcept -> bool;
auto HostCfgText() noexcept -> std::string;            // the file as it is ("" = missing)
auto HostCfgExists() noexcept -> bool;
// our own toml, skorbis-safeguards-bundle.toml: [extensions] profile = the profile in use
auto OwnCfg(const char* section, const char* key, const char* fallback) noexcept -> std::string;
auto OwnCfgSet(const char* section, const char* key, const std::string& value) noexcept -> bool;

// ---- other plugins in Options > Extensions (other_plugins.cpp) ----------------------------------------------------------
// Finds the loaded D2RLoader plugins (module walk + their D2RLoaderGetPluginInfo export) and registers one Extensions section
// per plugin (group 1 "Other plugins"), its rows built from <config>\<id>.toml (+ the hint table for plugins we know).
void OtherPluginsInit(const D2RL::PluginContext* context) noexcept;
auto OtherPluginsScan() noexcept -> bool;   // first call registers the sections (true = something new); later calls re-read the files
auto OtherCfg(const char* file, const char* section, const char* key, const char* fallback) noexcept -> std::string;
auto OtherCfgSet(const char* file, const char* section, const char* key, const std::string& value, bool quoted) noexcept -> bool;
auto OtherCfgDir() noexcept -> std::wstring;   // <game>\mods\<mod>\d2rloader\config
auto LoadedPluginVersion(const char* id) noexcept -> std::string;   // "" = not loaded; "?" = loaded without a version

// ---- the number of shared stash pages in D2RLoader's settings file (shared_pages.cpp) -----------------------------------
// One section of the tab (group "Other plugins"); its item has the file SharedPagesFile. OtherCfg asks here for its value,
// OtherCfgSet refuses that file: only SharedPagesSet writes it.
inline constexpr const char* SharedPagesFile = "d2rloader.toml";
void SharedPagesInit(const D2RL::PluginContext* context) noexcept;
void SharedPagesRegister();
void SharedPagesReload() noexcept;   // reads the file again
auto SharedPagesIs(const char* file) noexcept -> bool;
auto SharedPagesValue(const char* fallback) noexcept -> std::string;         // the pages in total
auto SharedPagesSet(const std::string& value) noexcept -> std::string;       // "" = written, else why not
auto SharedPagesStatus() noexcept -> std::string;

// ---- Options > Extensions tab (options_tab.cpp) ------------------------------------------------------------------------
auto OptionsTabInit(const D2RL::PluginContext* context, bool inputOk) noexcept -> bool;
auto OptionsTabOnUiMessage(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event) noexcept -> bool;
void OptionsTabUnload() noexcept;
