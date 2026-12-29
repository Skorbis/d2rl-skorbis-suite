// Skorbis shared plugin code - may we call this game function? For functions we only CALL (never for a function we hook ourselves, nor
// for a place where we read addresses or offsets out of the code: those need the exact bytes).
//
// The bytes at the address must be the ones of our game build. When another plugin hooked the function through D2RLoader and its hook
// can call the original, a call still does what it did: that is fine too, with one log line that names the plugin. A change the loader
// does not know (a DLL that writes the code by itself), a byte patch or a hook that can not call on: no.
// Copied into each bundle by tools/sync_shared.py - change it only in shared/plugin.

#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/diagnostics.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_set>

namespace SkCall {

struct Look {
	bool        same = false;      // the bytes of our game build
	bool        callable = false;  // changed, but every change is a loader-managed hook that can call the original
	std::string owner;             // who changed it: a plugin id, "d2rloader", or "" = the loader does not know
};

// Asks the loader's diagnostics directly: PluginContext::CheckExpectedBytes writes a red error line for every difference, also for one that is fine.
inline auto LookAt(const D2RL::PluginContext* context, std::uint64_t rva, const void* bytes, std::uint32_t size) noexcept -> Look {
	Look out;
	if (context == nullptr) return out;
	try {
		const D2RL::DiagnosticsService* service = nullptr;
		if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success || service->enumerateModificationRanges == nullptr
			|| !D2RL::HasDiagnosticsServiceField(service, D2RL::DiagnosticsServiceEnumerateModificationRangesFieldEnd)) {
			out.same = context->CheckExpectedBytes(rva, bytes, size);
			return out;
		}
		D2RL::Diagnostics::HookQuery query {};
		query.structSize   = D2RL::Diagnostics::HookQuerySize;
		query.rva          = rva;
		query.expected     = bytes;
		query.expectedSize = size;
		std::array<D2RL::Diagnostics::ModificationRange, D2RL::Diagnostics::CallThroughCheckCapacity> ranges {};
		std::uint32_t count = 0;
		if (service->enumerateModificationRanges(context, &query, ranges.data(), static_cast<std::uint32_t>(ranges.size()), &count) != D2RL::Diagnostics::Result::Success) return out;
		out.same     = count == 0;
		out.callable = count > 0 && count <= ranges.size();
		for (std::uint32_t i = 0; i < count && i < ranges.size(); ++i) {
			const auto& range = ranges[i];
			const bool  fine  = D2RL::Diagnostics::IsCallThroughHook(range);
			if (!fine) out.callable = false;
			if (out.owner.empty() || !fine) out.owner.assign(range.ownerPluginId, strnlen(range.ownerPluginId, sizeof(range.ownerPluginId)));   // the one in the way wins
			if (!fine) break;
		}
	} catch (...) {
		out = {};
	}
	return out;
}

// true = call it. Says once per address when the way goes through another plugin's hook.
inline auto May(const D2RL::PluginContext* context, std::uint64_t rva, const void* bytes, std::size_t size) noexcept -> bool {
	const Look look = LookAt(context, rva, bytes, static_cast<std::uint32_t>(size));
	if (look.same || !look.callable) return look.same;
	try {
		static std::mutex                        lock;
		static std::unordered_set<std::uint64_t> said;
		const std::lock_guard<std::mutex> guard(lock);
		if (said.insert(rva).second)
			D2RL::LogInfoF(context, "Game function 0x%llX is hooked by the plugin %s; its hook calls the original, so we use the function as usual.",
				static_cast<unsigned long long>(rva), look.owner.c_str());
	} catch (...) {
	}
	return true;
}
template <std::size_t Size>
auto May(const D2RL::PluginContext* context, std::uint64_t rva, const std::uint8_t (&bytes)[Size]) noexcept -> bool { return May(context, rva, bytes, Size); }

// Why a module is off after a failed check, short enough for a row of Options > Extensions.
inline auto Reason(const D2RL::PluginContext* context, std::uint64_t rva, const void* bytes, std::size_t size) -> std::string {
	const Look look = LookAt(context, rva, bytes, static_cast<std::uint32_t>(size));
	if (look.owner == D2RL::Diagnostics::LoaderOwnerId) return "Off: not made for this D2RLoader version";
	if (!look.owner.empty()) return "Off: clashes with " + look.owner;
	const char* const build = D2RL::GetBuildName(context);
	if (build != nullptr && std::strstr(build, "95032") == nullptr) return "Off: not made for this game version";
	return "Off: another DLL changed the game code";
}

}  // namespace SkCall
