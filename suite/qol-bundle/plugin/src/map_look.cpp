// Skorbis QoL Bundle - how the game draws its map right now, so that our marks look like a part of it: as strong as the map (the game's
// option Automap Opacity) and as much bigger on the big map as the game's own marks. And the second map of the Skorbis UI Bundle (its
// module Automap can show the small and the big map together): asked through the service "automap" (automap_api.h); without it there is one map.
//
// No hook, nothing is written. The SDK tells the map's place and mode; the opacity numbers stand in the game's map panel (D2R 3.4.95032):
//   0x846170 (name) -> panel, only used when its vtable is AutoMapPanel's (0x1FDC8A8); +0x15A8 tileScale, +0x15B4 four opacities
//   0xD3480 () -> 1 = the small map in a corner, 0 = the big one (the SDK's mode also changes when a window pushes the big map aside)
//   0xD3450 reads the fade mode 0x2A2CF8C; 0xE04B0 -> the setting AutoMapFadeAllCustomOpacity, 0xD2E490 (setting) -> its number
// A check that fails: the marks are drawn in full strength and in one size. UI thread only.

#include "qol.h"
#include "automap_api.h"
#include "game_call.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace {

constexpr std::uint64_t FindPanelRva = 0x846170, FadeRva = 0xD3450, CustomRva = 0xE04B0, SettingRva = 0xD2E490, FadeData = 0x2A2CF8C, PanelVtable = 0x1FDC8A8;
constexpr std::uint64_t IsMiniRva = 0xD3480;
constexpr std::uint8_t IsMiniBytes[]    {0x8B, 0x05, 0x4A, 0x79, 0x95, 0x02, 0xC3};
constexpr std::uint8_t FindPanelBytes[] {0x48, 0x8B, 0xD1, 0x48, 0x8B, 0x0D, 0xF6, 0x9F, 0xBF, 0x02, 0x48, 0x85, 0xC9, 0x0F, 0x85, 0xDD, 0x95, 0x05, 0x00, 0x33};
constexpr std::uint8_t FadeBytes[]      {0x83, 0x3D, 0x79, 0x79, 0x95, 0x02, 0x01, 0x8B, 0x05, 0x2F, 0x9B, 0x95, 0x02};
constexpr std::uint8_t CustomBytes[]    {0x48, 0x83, 0xEC, 0x58, 0x65, 0x48, 0x8B, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00, 0x8B, 0x0D, 0x05, 0x40, 0x4D, 0x03};
constexpr std::uint8_t SettingBytes[]   {0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x79, 0x08, 0x00, 0x48, 0x8B, 0xF1, 0x74, 0x14};
constexpr std::uintptr_t BigTileScale = 0x15A8;   // float, layout field tileScale
constexpr std::uintptr_t Opacity      = 0x15B4;   // 4 floats: maxOpacity, highOpacity, lowOpacity, minOpacity
constexpr float          GameTileScale = 0.5f;    // tileScale in automaphd.json

using FindPanelFn = void*(__fastcall*)(const char* name);
using CustomFn    = void*(__fastcall*)();
using SettingFn   = int(__fastcall*)(void* setting);
using IsMiniFn    = std::uint32_t(__fastcall*)();
IsMiniFn    IsMini    = nullptr;
FindPanelFn FindPanel = nullptr;
CustomFn    Custom    = nullptr;
SettingFn   Setting   = nullptr;

const D2RL::PluginContext*  Ctx     = nullptr;
const SkAutomap::Table*     Second  = nullptr;   // nullptr = no UI Bundle with this service

auto Panel() -> const std::uint8_t* {
	if (FindPanel == nullptr) return nullptr;
	const auto* p = static_cast<const std::uint8_t*>(FindPanel("AutoMap"));
	return p != nullptr && *reinterpret_cast<const std::uint64_t*>(p) == Ctx->exeBase + PanelVtable ? p : nullptr;
}

}  // namespace

auto MapOpacity(std::uint32_t act, bool big, float distance, bool second) noexcept -> float {
	const auto* const panel = Panel();
	if (panel == nullptr) return 1.0f;
	const auto* o = reinterpret_cast<const float*>(panel + Opacity);
	float own[4] {};
	if (second && Second != nullptr && Second->secondOpacity(own)) o = own;
	switch (*reinterpret_cast<const std::int32_t*>(Ctx->exeBase + FadeData)) {   // the setting AutoMapFade: 0 none, 1 centre, 2 all, 3 auto
	case 1: {
		if (!big) return o[0];
		const float d = distance * distance;
		return d < 1226 ? o[3] : d < 4901 ? o[2] : d < 11026 ? o[1] : o[0];
	}
	case 2: return std::clamp(static_cast<float>(Setting(Custom())) / 100.0f, 0.0f, 1.0f);
	case 3: return act == 0 || act == 2 ? (big ? o[1] : o[2]) : o[0];   // auto: weaker in the green acts 1 and 3
	default: return o[0];
	}
}

auto MapIsBig() noexcept -> bool { return IsMini != nullptr && IsMini() == 0; }
auto MapBigScale() noexcept -> float {
	const auto* const panel = Panel();
	return panel != nullptr ? std::clamp(*reinterpret_cast<const float*>(panel + BigTileScale) / GameTileScale, 1.0f, 3.0f) : 1.0f;
}

auto MapSecond(float& x, float& y, float& ratio) noexcept -> bool { return Second != nullptr && Second->second(&x, &y, &ratio); }

auto MapTextRoom(float pixels) noexcept -> bool {
	return Second != nullptr && Second->size >= offsetof(SkAutomap::Table, roomAboveText) + sizeof(Second->roomAboveText) && Second->roomAboveText(pixels);
}

void MapLookFindSecond() noexcept {
	const D2RL::PluginCommunicationService* comm = nullptr;
	if (Second != nullptr || Ctx == nullptr || Ctx->QueryService(&comm) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)) return;
	D2RL::PluginCommunication::AcquireServiceRequest rq {};
	rq.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	rq.providerPluginId = SkAutomap::ProviderId;
	rq.name             = SkAutomap::ServiceName;
	rq.minimumVersion   = SkAutomap::Version;
	rq.minimumTableSize = offsetof(SkAutomap::Table, roomAboveText);   // the rest is newer
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (comm->acquireService(Ctx, &rq, &got) == D2RL::PluginCommunication::Result::Success && got.table != nullptr) Second = static_cast<const SkAutomap::Table*>(got.table);
	Ctx->LogInfo(Second != nullptr ? "Map: the Skorbis UI Bundle tells where its second map stands." : "Map: no second map (no Skorbis UI Bundle with its Automap).");
}

void MapLookInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	const auto may = [&](std::uint64_t rva, const auto& bytes) { return SkCall::May(context, rva, bytes); };   // only called
	if (may(IsMiniRva, IsMiniBytes)) IsMini = reinterpret_cast<IsMiniFn>(context->exeBase + IsMiniRva);
	if (!context->CheckExpectedBytes(FadeRva, FadeBytes, sizeof(FadeBytes)) || !may(FindPanelRva, FindPanelBytes) || !may(CustomRva, CustomBytes) || !may(SettingRva, SettingBytes)) {
		context->LogInfo("Map: the game code is different - marks in full strength, whatever Automap Opacity says.");
		return;
	}
	FindPanel = reinterpret_cast<FindPanelFn>(context->exeBase + FindPanelRva);
	Custom    = reinterpret_cast<CustomFn>(context->exeBase + CustomRva);
	Setting   = reinterpret_cast<SettingFn>(context->exeBase + SettingRva);
}
