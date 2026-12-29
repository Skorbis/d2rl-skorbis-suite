// Is the Skorbis UI Bundle that is loaded an old one, which has the marks (Map Signs, Perfect Items and so on) itself?
//
// Its version number can not answer that: the numbers of the bundles were counted anew once, so UI 0.11.0 is newer than UI 0.15.1.
// A UI Bundle without the marks says so with an extra export of its DLL. It can be read as soon as the DLL is loaded, before or after its start and
// with every module of it switched off. A DLL without that export is from the old count, and there the marks left with 0.17.2.
// Header only: tools/test_old_ui.cpp checks it without the game, on real DLLs too.
#pragma once

#include <D2RLPlugin/api.h>

#include <windows.h>

#include <cstdio>

namespace SkOldUi {

inline constexpr const wchar_t* DllName = L"d2rl-skorbis-ui-bundle.dll";
inline constexpr const char*    Mark    = "SkorbisUiMarksAreInQol";   // plugin/src/main.cpp of the UI Bundle

// marksGone = the DLL has the export
inline auto IsOld(bool marksGone, const char* version) noexcept -> bool {
	if (marksGone) return false;
	int major = 0, minor = 0, patch = 0;
	if (version == nullptr || sscanf_s(version, "%d.%d.%d", &major, &minor, &patch) != 3) return true;   // every build without the marks can be read
	return major == 0 && (minor < 17 || (minor == 17 && patch < 2));
}

inline auto IsOld(HMODULE ui) noexcept -> bool {
	using InfoFn = const D2RL::PluginInfo*(__cdecl*)() noexcept;
	const auto get = reinterpret_cast<InfoFn>(reinterpret_cast<void*>(GetProcAddress(ui, D2RL_PLUGIN_GET_INFO_EXPORT)));
	const D2RL::PluginInfo* info = get != nullptr ? get() : nullptr;
	return IsOld(GetProcAddress(ui, Mark) != nullptr, info != nullptr ? info->version : nullptr);
}

// What is known now: -1 = no UI Bundle yet (it may load after us), 0 = a new one, 1 = an old one. Once decided it stays.
inline auto Look(int known, HMODULE ui) noexcept -> int { return known >= 0 || ui == nullptr ? known : IsOld(ui) ? 1 : 0; }

}  // namespace SkOldUi
