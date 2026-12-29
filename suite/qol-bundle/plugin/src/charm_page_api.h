// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// How the UI Bundle and the QoL Bundle speak about the Charm Inventory. Who has the page: charm_page_rule.h.
//
// 1. Exports of the two DLLs, asked while the plugins load. No service of the loader: QoL uses services of UI already, and the loader refuses two plugins
//    that depend on each other. That an export is there says something too: a UI Bundle without them is an older one with a Charm Inventory of its own.
// 2. The service "charm-page" of the UI Bundle: the QoL Bundle leaves its functions there, and Mini Views, Floating Numbers and the stat tooltips
//    ask them. No functions = the Charm Inventory is off or not there.
#pragma once

#include "charm_page_rule.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/plugin_communication.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace SkCharmPage {

inline constexpr const char*    UiId   = "skorbis-ui-bundle";
inline constexpr const char*    QolId  = "skorbis-qol-bundle";
inline constexpr const char*    HisId  = "charm-inv";   // Dimentio's Charm Inventory
inline constexpr const wchar_t* HisDll = L"d2rl-charm-inv.dll";

using AskFn = int(__cdecl*)() noexcept;
inline constexpr const char* QolHeldExport = "SkorbisQolCharmPageHeld";    // 1 = the QoL Bundle has the page, and the loader says so too
inline constexpr const char* UiHeldExport  = "SkorbisUiCharmPageHeld";     // the same for the UI Bundle
inline constexpr const char* UiLetGoExport = "SkorbisUiCharmPageLetGo";    // LetGo in charm_page_rule.h: 0 it had none, 1 given back now, 2 refused
inline constexpr const char* UiTakeExport  = "SkorbisUiCharmPageTake";     // 1 = the UI Bundle has the page now

// The export of a loaded plugin, by its id. A second copy of the plugin (mod folder and global folder) can be in memory without running, so all are given.
inline auto Exports(const char* pluginId, const char* name) -> std::vector<AskFn> {
	std::vector<AskFn> found;
	using EnumFn         = BOOL(WINAPI*)(HANDLE, HMODULE*, DWORD, LPDWORD);
	const auto enumerate = reinterpret_cast<EnumFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32EnumProcessModules")));
	if (enumerate == nullptr) return found;
	std::vector<HMODULE> modules(1024);
	DWORD                need = 0;
	for (int turn = 0; turn < 3; ++turn) {
		if (!enumerate(GetCurrentProcess(), modules.data(), static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &need)) return found;
		if (need / sizeof(HMODULE) <= modules.size()) break;
		modules.resize(need / sizeof(HMODULE) + 64);
	}
	if (need / sizeof(HMODULE) < modules.size()) modules.resize(need / sizeof(HMODULE));
	using InfoFn = const D2RL::PluginInfo*(__cdecl*)() noexcept;
	for (HMODULE m : modules) {
		const auto ask = reinterpret_cast<AskFn>(reinterpret_cast<void*>(GetProcAddress(m, name)));
		const auto get = ask != nullptr ? reinterpret_cast<InfoFn>(reinterpret_cast<void*>(GetProcAddress(m, D2RL_PLUGIN_GET_INFO_EXPORT))) : nullptr;
		const D2RL::PluginInfo* info = get != nullptr ? get() : nullptr;
		if (info != nullptr && info->id != nullptr && std::strcmp(info->id, pluginId) == 0) found.push_back(ask);
	}
	return found;
}
// the biggest answer of all copies; none there = -1
inline auto Ask(const char* pluginId, const char* name) -> int {
	int most = -1;
	for (const AskFn ask : Exports(pluginId, name)) if (const int now = ask(); now > most) most = now;
	return most;
}

// Which plugins run, by the loader's list. A plugin that failed or was refused does not count, whatever its DLL or its file says.
// Without the list (an older loader): whose DLL is in the game.
struct Around { bool his = false, ui = false, qol = false, listed = false; };   // ui, qol: also older ones without the exports, if there is a list
inline auto LookAround(const D2RL::PluginContext* context, const D2RL::PluginCommunicationService* comm) -> Around {
	namespace Pc = D2RL::PluginCommunication;
	Around     seen;
	const auto visit = [](const Pc::PluginListEntry* entry, void* user) noexcept -> bool {
		auto&      out    = *static_cast<Around*>(user);
		const bool active = entry->state == Pc::PluginState::Active;
		if (active && std::strcmp(entry->id, UiId) == 0) out.ui = true;
		if (active && std::strcmp(entry->id, QolId) == 0) out.qol = true;
		if ((active || entry->state == Pc::PluginState::Loading) && std::strcmp(entry->id, HisId) == 0) out.his = true;
		return true;
	};
	seen.listed = D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceForEachPluginFieldEnd) && comm->forEachPlugin(context, visit, &seen, nullptr) == Pc::Result::Success;
	if (!seen.listed) seen = {GetModuleHandleW(HisDll) != nullptr, Ask(UiId, UiHeldExport) >= 0, Ask(QolId, QolHeldExport) >= 0, false};
	return seen;
}

// ---- the service -------------------------------------------------------------------------------------------------------------------------------
inline constexpr const char*   ServiceName = "charm-page";   // provider: UiId
inline constexpr std::uint32_t Version     = 1;

// The QoL Bundle's answers. Any thread, but isOpen on the UI thread. Never from inside setFunctions.
struct Functions {
	std::uint32_t size;                                         // sizeof(Functions)
	bool(__cdecl* isActive)() noexcept;                         // the module is on: button, Mini Views
	bool(__cdecl* pageCounts)() noexcept;                       // charms on the page work
	bool(__cdecl* inventoryCounts)() noexcept;                  // charms in the inventory work
	bool(__cdecl* isOpen)() noexcept;                           // its window
	void(__cdecl* cells)(std::int32_t* w, std::int32_t* h) noexcept;
};
struct Table {
	std::uint32_t size;   // sizeof(Table) of the provider
	// The functions stay valid until the call with nullptr. When that one returns, none of them runs any more: call it before the plugin unloads.
	void(__cdecl* setFunctions)(const Functions* functions) noexcept;
};

// Functions of a plugin that may unload. A call never waits, so it is safe on every thread and inside another call; only taking them away waits, 2 seconds
// at the most: a call that faulted never comes back to count itself out, and the game must end all the same.
class Guest {
public:
	void Set(const Functions* functions) noexcept {
		(void)now_.exchange(functions != nullptr && functions->size >= sizeof(Functions) ? functions : nullptr);
		if (functions != nullptr) return;
		for (const ULONGLONG from = GetTickCount64(); inside_.load() != 0 && GetTickCount64() - from < 2000;) SwitchToThread();
	}
	template <class Call, class Result>
	auto Ask(Call&& call, Result without) noexcept -> Result {
		inside_.fetch_add(1);
		const Functions* functions = now_.load();
		const Result     answer    = functions != nullptr ? static_cast<Result>(call(*functions)) : without;
		inside_.fetch_sub(1);
		return answer;
	}
	[[nodiscard]] auto There() const noexcept -> bool { return now_.load() != nullptr; }

private:
	std::atomic<const Functions*> now_ {nullptr};
	std::atomic<int>              inside_ {0};
};

}  // namespace SkCharmPage
