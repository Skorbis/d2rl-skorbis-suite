// Plugin Settings Guard (aaa-plugin-settings-guard.dll) - part of the Skorbis Safeguards Bundle.
//
// A D2RMM Install rebuilds the mod folder and wipes mods\<mod>\d2rloader\config - every plugin's settings (ours, Dimentio's
// charm-inv.toml, ...) go back to their defaults. This tiny plugin keeps a copy of every config file in
//   Saved Games\Diablo II Resurrected\mods\<mod>\Skorbis\config-copies\
// and, when it loads, puts back each copy whose file is MISSING (= wiped by an Install). A file that is there stays as it is
// (hand edits win) and becomes the new copy. Options > Extensions (the bundle's other DLL, d2rl-skorbis-safeguards-bundle.dll) and
// the Skorbis UI Bundle refresh a copy whenever they write a file (same folder, no code link between them).
// The loader loads plugins A-Z by file name: "aaa-" makes this one load before the others read their configs (same trick as
// Wild Healer's I Hate TOMLs). To reset a plugin to its defaults: delete its file AND its copy.
// No game hooks, no services - plain file copies at load.

#include <D2RLPlugin/api.h>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#endif

#include <cstddef>
#include <filesystem>
#include <string>

#define SKORBIS_CONFIGS_VERSION "0.3.0"   // = the Skorbis Safeguards Bundle version (safeguards.h SKORBIS_SAFEGUARDS_VERSION)

namespace {

constexpr D2RL::PluginInfo Info {
	.infoSize    = D2RL::PluginInfoSize,
	.abiVersion  = D2RL_PLUGIN_ABI_VERSION,
	.id          = "aaa-plugin-settings-guard",
	.name        = "Plugin Settings Guard",
	.version     = SKORBIS_CONFIGS_VERSION,
	.author      = "Skorbis",
	.description = "Keeps copies of the plugin settings and puts them back after a D2RMM Install (part of the Skorbis Safeguards Bundle).",
	.flags       = D2RL::PluginFlags::Client,
};

auto Keep(const std::filesystem::path& p) -> bool {
	const auto e = p.extension().wstring();
	return (e == L".toml" || e == L".txt") && p.filename().wstring() != L"aaa-plugin-settings-guard.toml";
}

}  // namespace

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* { return &Info; }

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
	if (context == nullptr) return false;
	try {
		if (context->contextSize < offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) || context->pluginConfigPath == nullptr) {
			context->LogInfo("Plugin Settings Guard: no config path from the loader - nothing done.");
			return true;
		}
		const std::filesystem::path cfg = std::filesystem::path(context->pluginConfigPath).parent_path();
		std::filesystem::path base;
#ifdef _WIN32
		PWSTR saved = nullptr;
		if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_SavedGames, 0, nullptr, &saved)) && saved != nullptr) base = saved;
		if (saved != nullptr) CoTaskMemFree(saved);
#endif
		if (base.empty()) { context->LogInfo("Plugin Settings Guard: no Saved Games folder - nothing done."); return true; }
		std::string mod = "Skorbis";
		if (context->contextSize >= offsetof(D2RL::PluginContext, activeMod) + sizeof(void*) && context->activeMod != nullptr && context->activeMod[0] != 0) mod = context->activeMod;
		const std::filesystem::path copies = base / L"Diablo II Resurrected" / L"mods" / std::wstring(mod.begin(), mod.end()) / L"Skorbis" / L"config-copies";
		std::error_code ec;
		std::filesystem::create_directories(cfg, ec);
		std::filesystem::create_directories(copies, ec);
		int restored = 0, kept = 0;
		std::string names;
		for (const auto& e : std::filesystem::directory_iterator(copies, ec)) {   // 1. wiped files come back
			if (!e.is_regular_file(ec) || !Keep(e.path())) continue;
			const auto dst = cfg / e.path().filename();
			if (std::filesystem::exists(dst, ec)) continue;
			std::filesystem::copy_file(e.path(), dst, std::filesystem::copy_options::skip_existing, ec);
			if (!ec) { ++restored; names += " " + e.path().filename().string(); }
		}
		for (const auto& e : std::filesystem::directory_iterator(cfg, ec)) {      // 2. the files now there become the copies
			if (!e.is_regular_file(ec) || !Keep(e.path())) continue;
			std::filesystem::copy_file(e.path(), copies / e.path().filename(), std::filesystem::copy_options::overwrite_existing, ec);
			if (!ec) ++kept;
		}
		const std::string line = "Plugin Settings Guard " SKORBIS_CONFIGS_VERSION ": " + std::to_string(restored) + " config(s) put back after a wipe" + (names.empty() ? "" : ":" + names)
			+ "; " + std::to_string(kept) + " copied to " + copies.string();
		context->LogInfo(line.c_str());
	} catch (...) {
		context->LogInfo("Plugin Settings Guard: a file error - nothing more done.");
	}
	return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {}
