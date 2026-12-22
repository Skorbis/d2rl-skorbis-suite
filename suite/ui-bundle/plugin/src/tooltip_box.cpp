// Skorbis UI Bundle - helper "tooltip box": the REAL screen box of the item tooltip, for the Perfect Items tooltip effect.
//
// The SDK has no tooltip-rect service (checked: SDK 0.5.0), so this is an own engine hook. The game calls
// TooltipsPanel::Draw only through its vtable entry; we swap that entry for a hook that calls the original and then reads
// the box the game has just drawn - after the game placed it inside the window. Method and offsets as found by Wild Healer
// (Perfect Frame 1.0.3, github.com/wild-healer/D2R-Tools, plugins/perfect-frame); our own code. Checked on 3.4.95032
// (game build 3.4.95032, checked 2026-12-08):
//   - vtable entry D2R+0x1D76B00 -> D2R+0x880550 (TooltipsPanel::Draw(panel)).
//   - boxes: vector of 0x2E8-byte entries at panel+0x168, count at +0x170; Draw empties it (memory stays).
//   - a box's rect {x, y, w, h} (int32, screen pixels) at +0x60; a header box ("Currently Equipped") at +0x70 when the size
//     at +0x30 > 0. Box 0 = the hovered thing; 1/2 = Shift comparison boxes.
// Guards: four byte witnesses of the Draw / box-draw code, and the entry must point at the stock Draw (or at another
// plugin's hook - then we chain it). Any mismatch = the helper stays off and the tooltip effect is not drawn.
// toml [perfect] tip_real_box = false (toml only) switches the hook off.

#include "bundle.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

namespace {

constexpr std::uintptr_t DrawSlot = 0x1D76B00;   // TooltipsPanel vtable: its Draw entry
constexpr std::uintptr_t DrawFunc = 0x880550;    // TooltipsPanel::Draw(panel)
constexpr std::ptrdiff_t Boxes = 0x168, BoxCount = 0x170, BoxRect = 0x60, HeaderSize = 0x30, HeaderRect = 0x70;

struct Check { std::uintptr_t rva; const unsigned char* bytes; std::size_t size; };
// Draw: cmp [r15+0x170], r14 (box count) ... cmp byte [r15+0xA39], 0
constexpr unsigned char C1[] = {0x4D, 0x39, 0xB7, 0x70, 0x01, 0x00, 0x00, 0x0F, 0x86, 0xBE, 0x00, 0x00, 0x00, 0x33, 0xF6, 0x41, 0x80, 0xBF, 0x39, 0x0A, 0x00, 0x00, 0x00};
// Draw: lea rdi, [r15+0x168] (boxes)
constexpr unsigned char C2[] = {0x49, 0x8D, 0xBF, 0x68, 0x01, 0x00, 0x00};
// Draw: imul rcx, [rsp+0x40], 0x2E8 / add rcx, [rdi] / call box draw
constexpr unsigned char C3[] = {0x48, 0x69, 0x4C, 0x24, 0x40, 0xE8, 0x02, 0x00, 0x00, 0x48, 0x03, 0x0F, 0xE8, 0x14, 0x9C, 0x05, 0x00};
// box draw: rect at +0x60..+0x6C, x+w / y+h, background fill
constexpr unsigned char C4[] = {0x44, 0x8B, 0x4E, 0x6C, 0x44, 0x8B, 0x46, 0x68, 0x8B, 0x56, 0x64, 0x44, 0x03, 0xCA, 0x8B, 0x4E, 0x60, 0x44, 0x03, 0xC1, 0xC7, 0x44,
	0x24, 0x28, 0x01, 0x00, 0x00, 0x00, 0x4C, 0x89, 0x74, 0x24, 0x20, 0xE8, 0x98, 0xD1, 0xD7, 0xFF};
constexpr Check Checks[] = {{0x880B14, C1, sizeof(C1)}, {0x880B4A, C2, sizeof(C2)}, {0x880BBB, C3, sizeof(C3)}, {0x8DA9D2, C4, sizeof(C4)}};

using DrawFn = void (*)(void* panel) noexcept;

std::uintptr_t             Base = 0;
DrawFn                     Original = nullptr;
std::atomic<bool>          Active {false};
std::atomic<std::uint64_t> Draws {0}, BoxDraws {0};
std::string                State = "not started";

std::mutex Lock;
struct Shot { int x = 0, y = 0, w = 0, h = 0; std::uint64_t count = 0, ms = 0; } Last;

auto Readable(std::uintptr_t address, std::size_t size) noexcept -> bool {
	MEMORY_BASIC_INFORMATION info {};
	if (VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) != sizeof(info) || info.State != MEM_COMMIT) return false;
	constexpr DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
	if ((info.Protect & readable) == 0 || (info.Protect & PAGE_GUARD) != 0) return false;
	return address + size <= reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
}

auto ImageSize(std::uintptr_t base) noexcept -> std::uintptr_t {
	const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
	if (!Readable(base, sizeof(*dos)) || dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
	const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + static_cast<std::uintptr_t>(dos->e_lfanew));
	if (!Readable(reinterpret_cast<std::uintptr_t>(nt), sizeof(*nt))) return 0;
	return nt->OptionalHeader.SizeOfImage;
}

template <typename T> auto Get(const unsigned char* p, std::ptrdiff_t off) noexcept -> T { T v {}; std::memcpy(&v, p + off, sizeof(v)); return v; }

void Hook(void* panel) noexcept {
	auto* const    self  = static_cast<unsigned char*>(panel);
	unsigned char* boxes = panel != nullptr ? Get<unsigned char*>(self, Boxes) : nullptr;
	const std::uint64_t count = panel != nullptr ? Get<std::uint64_t>(self, BoxCount) : 0;
	Original(panel);
	Draws.fetch_add(1, std::memory_order_relaxed);
	if (boxes == nullptr || count == 0 || count > 16) return;
	// box 0 = the hovered thing (item, skill, button ...): its rect as the game drew it, header box folded in
	int x = Get<std::int32_t>(boxes, BoxRect), y = Get<std::int32_t>(boxes, BoxRect + 4);
	int w = Get<std::int32_t>(boxes, BoxRect + 8), h = Get<std::int32_t>(boxes, BoxRect + 12);
	if (w <= 0 || h <= 0) return;
	if (Get<std::uint64_t>(boxes, HeaderSize) > 0) {
		const int hx = Get<std::int32_t>(boxes, HeaderRect), hy = Get<std::int32_t>(boxes, HeaderRect + 4);
		const int hw = Get<std::int32_t>(boxes, HeaderRect + 8), hh = Get<std::int32_t>(boxes, HeaderRect + 12);
		if (hw > 0 && hh > 0) {
			const int x1 = (std::min)(x, hx), y1 = (std::min)(y, hy), x2 = (std::max)(x + w, hx + hw), y2 = (std::max)(y + h, hy + hh);
			x = x1; y = y1; w = x2 - x1; h = y2 - y1;
		}
	}
	BoxDraws.fetch_add(1, std::memory_order_relaxed);
	std::lock_guard<std::mutex> g(Lock);
	Last = Shot {x, y, w, h, count, SkorbisNowMs()};
}

}  // namespace

auto TipBoxInit(const D2RL::PluginContext* context) noexcept -> bool {
	if (Active.load()) return true;
	if (!SkorbisCfgBool("perfect", "tip_real_box", true)) { State = "off ([perfect] tip_real_box = false)"; return false; }
	Base = context->exeBase;
	const std::uintptr_t size = Base != 0 ? ImageSize(Base) : 0;
	if (size == 0 || size < DrawSlot + 8) { State = "game image not readable"; return false; }
	for (const auto& c : Checks)
		if (!Readable(Base + c.rva, c.size) || std::memcmp(reinterpret_cast<const void*>(Base + c.rva), c.bytes, c.size) != 0) {
			char s[120];
			std::snprintf(s, sizeof(s), "tooltip code differs at D2R+0x%llX (game patched?)", static_cast<unsigned long long>(c.rva));
			State = s;
			return false;
		}
	auto* slot = reinterpret_cast<std::uintptr_t*>(Base + DrawSlot);
	if (!Readable(reinterpret_cast<std::uintptr_t>(slot), sizeof(*slot))) { State = "vtable entry not readable"; return false; }
	const std::uintptr_t current = *slot;
	if (current == 0) { State = "vtable entry empty"; return false; }
	const bool stock = current == Base + DrawFunc;
	DWORD old = 0;
	if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) { State = "vtable entry not writable"; return false; }
	Original = reinterpret_cast<DrawFn>(current);
	*slot = reinterpret_cast<std::uintptr_t>(&Hook);
	VirtualProtect(slot, sizeof(*slot), old, &old);
	Active.store(true);
	State = stock ? "on (TooltipsPanel::Draw hooked)" : "on (TooltipsPanel::Draw already hooked by another plugin - chained)";
	return true;
}

void TipBoxUnload() noexcept {
	if (!Active.exchange(false) || Base == 0) return;
	auto* slot = reinterpret_cast<std::uintptr_t*>(Base + DrawSlot);
	if (*slot != reinterpret_cast<std::uintptr_t>(&Hook)) return;   // someone hooked after us: leave the chain alone
	DWORD old = 0;
	if (VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) {
		*slot = reinterpret_cast<std::uintptr_t>(Original);
		VirtualProtect(slot, sizeof(*slot), old, &old);
	}
}

auto TipBoxReal(float& l, float& t, float& r, float& b, std::uint64_t maxAgeMs) noexcept -> bool {
	if (!Active.load()) return false;
	std::lock_guard<std::mutex> g(Lock);
	if (Last.ms == 0 || SkorbisNowMs() - Last.ms > maxAgeMs) return false;
	l = static_cast<float>(Last.x); t = static_cast<float>(Last.y);
	r = static_cast<float>(Last.x + Last.w); b = static_cast<float>(Last.y + Last.h);
	return true;
}

auto TipBoxStatus() noexcept -> std::string {
	Shot last;
	{ std::lock_guard<std::mutex> g(Lock); last = Last; }
	char s[300];
	std::snprintf(s, sizeof(s), "tooltip box: %s; draws %llu, box draws %llu; last box %d,%d %dx%d (%llu boxes, %llu ms ago)", State.c_str(),
		static_cast<unsigned long long>(Draws.load()), static_cast<unsigned long long>(BoxDraws.load()), last.x, last.y, last.w, last.h,
		static_cast<unsigned long long>(last.count), static_cast<unsigned long long>(last.ms != 0 ? SkorbisNowMs() - last.ms : 0));
	return s;
}
