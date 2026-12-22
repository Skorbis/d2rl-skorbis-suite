// Skorbis UI Bundle - Charm Inventory helper "drop line": "Ctrl + Left Click to Move" instead of "... to Drop" on charms while
// our Charm Inventory window is open. Only for D2RLoader 1.4.1: 1.4.2+ has an SDK way (charm_inventory.cpp, OnFooter) and this
// hook is not installed there.
//
// Why an own hook: the game picks the tooltip's action footer by string key (InventoryItemTooltipAppenderDrop / Move / MoveCube
// ...) from the stock windows that are open; it does not know our window, so with the inventory open it says "Drop" although
// Ctrl+click moves the charm into / out of our page. SDK 0.5.0 ItemTooltipEditListener can edit Body / Stat / Defense /
// WeaponDamage, and Body excludes the action footer -> no SDK way on that loader.
// Found in 3.4.95032 (game build 3.4.95032). Two footer builders use the Drop key; both have the shape
// builder(rcx = panel?, rdx = out string {char* p; u64 len; u64 cap | bit63 inline; char buf[16]}, r8 = item unit):
//   - D2R+0x2C4E00 (the one the inventory tooltip uses - test 2026-12-09), its ONLY caller: CALL at D2R+0x2C3E40.
//   - D2R+0x2276C0 (a second, smaller one), its ONLY caller: CALL at D2R+0x226B22. (Other references = unwind data.)
//   - D2R+0x3E2C184 = string lookup thunk (jmp [..] into D2RCore); the game's builders call it - WE must not (crashed in
//     a test). The texts come from the SDK LocalizationService (d2r:InventoryItemTooltipAppenderDrop / Move) instead.
//   - D2R+0x76210 = string reserve (str, n): keeps the content, grows the buffer.
// Hook: each CALL's rel32 -> a stub near the game (jmp [rip] -> Hook). Hook calls the original, then - charm, our window open,
// [charm_inventory] drop_line_fix - replaces the game's own Drop text in the result with its own Move text (both looked up
// through the game, so every language works). Guards: byte witnesses below; any mismatch = that site stays off.

#include "bundle.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

constexpr std::uintptr_t Lookup  = 0x3E2C184;  // string lookup thunk
constexpr std::uintptr_t Reserve = 0x76210;    // string reserve
constexpr std::uintptr_t DropKey = 0x1CE3568;  // "InventoryItemTooltipAppenderDrop"
constexpr std::uintptr_t MoveKey = 0x1CE3540;  // "InventoryItemTooltipAppenderMove"

struct Check { std::uintptr_t rva; const unsigned char* bytes; std::size_t size; };
constexpr unsigned char WReserve[] = {0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x08, 0x49, 0x89, 0x6B, 0x18, 0x49, 0x89, 0x73, 0x20, 0x49, 0x89, 0x53, 0x10, 0x57};
constexpr unsigned char WThunk[]   = {0xFF, 0x25};   // jmp [rip+x]
constexpr unsigned char WDropKey[] = "InventoryItemTooltipAppenderDrop";
constexpr unsigned char WMoveKey[] = "InventoryItemTooltipAppenderMove";
const Check Common[] = {{Reserve, WReserve, sizeof(WReserve)}, {Lookup, WThunk, sizeof(WThunk)}, {DropKey, WDropKey, sizeof(WDropKey)},
	{MoveKey, WMoveKey, sizeof(WMoveKey)}};

// site A: big builder 0x2C4E00, called at 0x2C3E40
constexpr unsigned char A1[] = {0x4C, 0x8B, 0xC3, 0x48, 0x8D, 0x55, 0xA0, 0x48, 0x8B, 0xCF, 0xE8, 0xBB, 0x0F, 0x00, 0x00};   // mov r8,rbx; lea rdx; mov rcx,rdi; call
constexpr unsigned char A2[] = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57};   // entry
constexpr unsigned char A3[] = {0x48, 0x8D, 0x05, 0x4E, 0xE0, 0xA1, 0x01, 0x48, 0xC7, 0x44, 0x24, 0x30, 0x20, 0x00, 0x00, 0x00};   // lea Drop key
// site B: small builder 0x2276C0, called at 0x226B22
constexpr unsigned char B1[] = {0x4C, 0x8B, 0xC3, 0x48, 0x8D, 0x55, 0xB8, 0x48, 0x8B, 0xCF, 0xE8, 0x99, 0x0B, 0x00, 0x00};
constexpr unsigned char B2[] = {0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x57, 0x49, 0x8D, 0x6B, 0xA1, 0x48, 0x81, 0xEC, 0x00, 0x01, 0x00, 0x00};
constexpr unsigned char B3[] = {0x48, 0x8D, 0x05, 0xBE, 0xBB, 0xAB, 0x01, 0x48, 0xC7, 0x44, 0x24, 0x28, 0x20, 0x00, 0x00, 0x00};

struct GameString { char* p; std::uint64_t len; std::uint64_t cap; };
using BuilderFn = void (*)(void*, GameString*, void*) noexcept;
using ReserveFn = void (*)(GameString*, std::uint64_t) noexcept;

struct Site {
	const char*    name;
	std::uintptr_t call, builder;
	Check          checks[3];
	BuilderFn      original = nullptr;
	unsigned char* stub = nullptr;
	std::int32_t   oldRel = 0;
	bool           on = false;
	std::atomic<std::uint64_t> calls {0};
};
Site Sites[2] = {
	{"A 0x2C4E00", 0x2C3E40, 0x2C4E00, {{0x2C3E40 - 10, A1, sizeof(A1)}, {0x2C4E00, A2, sizeof(A2)}, {0x2C5513, A3, sizeof(A3)}}},
	{"B 0x2276C0", 0x226B22, 0x2276C0, {{0x226B22 - 10, B1, sizeof(B1)}, {0x2276C0, B2, sizeof(B2)}, {0x2279A3, B3, sizeof(B3)}}},
};

std::uintptr_t     Base = 0;
ReserveFn          ReserveText = nullptr;
unsigned char*     StubPage = nullptr;
std::atomic<bool>  Active {false};
std::atomic<std::uint64_t> Swaps {0};
std::string        State = "not started";
CharmDropDecide    Decide = nullptr;

auto Readable(std::uintptr_t a, std::size_t n) noexcept -> bool {
	MEMORY_BASIC_INFORMATION i {};
	if (VirtualQuery(reinterpret_cast<const void*>(a), &i, sizeof(i)) != sizeof(i) || i.State != MEM_COMMIT || (i.Protect & PAGE_GUARD) != 0) return false;
	return a + n <= reinterpret_cast<std::uintptr_t>(i.BaseAddress) + i.RegionSize;
}
auto Same(const Check& c) noexcept -> bool {
	return Readable(Base + c.rva, c.size) && std::memcmp(reinterpret_cast<const void*>(Base + c.rva), c.bytes, c.size) == 0;
}

auto UnitIds(void* unit, std::uint32_t& id, std::uint32_t& cls) noexcept -> bool {   // item unit: +0x04 class id, +0x08 unit id
	__try {
		cls = *reinterpret_cast<const std::uint32_t*>(static_cast<const char*>(unit) + 4);
		id  = *reinterpret_cast<const std::uint32_t*>(static_cast<const char*>(unit) + 8);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// the two texts, looked up once on the UI thread through the SDK (CharmDropLineSetTexts). Calling the game's own
// lookup thunk (D2R+0x3E2C184 -> D2RCore) from the hook crashed (unit lookup with a bad context) - never call it from here.
std::atomic<bool> TextsReady {false};
std::string DropText, MoveText;

void Swap(GameString* out) noexcept {
	if (!TextsReady.load(std::memory_order_acquire) || out->p == nullptr || out->len == 0) return;
	try {
		std::string text(out->p, static_cast<std::size_t>(out->len));
		const std::size_t at = text.find(DropText);
		if (at == std::string::npos) return;
		text.replace(at, DropText.size(), MoveText);
		ReserveText(out, text.size());
		std::memcpy(out->p, text.data(), text.size());
		out->p[text.size()] = '\0';
		out->len = text.size();
		Swaps.fetch_add(1, std::memory_order_relaxed);
	} catch (...) {}
}

void After(GameString* out, void* item) noexcept {
	if (!Active.load(std::memory_order_relaxed) || out == nullptr || item == nullptr || Decide == nullptr) return;
	std::uint32_t id = 0, cls = 0;
	if (UnitIds(item, id, cls) && Decide(id, cls)) Swap(out);
}

template <int N> void Hook(void* a, GameString* out, void* item) noexcept {
	Sites[N].original(a, out, item);
	Sites[N].calls.fetch_add(1, std::memory_order_relaxed);
	After(out, item);
}
constexpr BuilderFn Hooks[2] = {&Hook<0>, &Hook<1>};

// one page within +-2 GB of the game for both jmp stubs
auto NearPage(std::uintptr_t target) noexcept -> unsigned char* {
	SYSTEM_INFO si {};
	GetSystemInfo(&si);
	const std::uintptr_t gran = si.dwAllocationGranularity;
	const std::uintptr_t lo = target > 0x7FF00000 ? target - 0x7FF00000 : gran;
	for (std::uintptr_t a = (target & ~(gran - 1)) - gran; a > lo; a -= gran)
		if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return static_cast<unsigned char*>(p);
	return nullptr;
}

auto Patch(std::uintptr_t at, std::int32_t rel) noexcept -> bool {
	auto* p = reinterpret_cast<unsigned char*>(at);
	DWORD old = 0;
	if (!VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
	std::memcpy(p, &rel, 4);
	VirtualProtect(p, 4, old, &old);
	FlushInstructionCache(GetCurrentProcess(), p, 4);
	return true;
}

}  // namespace

auto CharmDropLineInit(const D2RL::PluginContext* context, CharmDropDecide decide) noexcept -> bool {
	if (Active.load()) return true;
	Decide = decide;
	Base = context->exeBase;
	if (Base == 0) { State = "no game base"; return false; }
	for (const auto& c : Common)
		if (!Same(c)) {
			char s[120];
			std::snprintf(s, sizeof(s), "code differs at D2R+0x%llX (game patched?) - off", static_cast<unsigned long long>(c.rva));
			State = s;
			return false;
		}
	ReserveText = reinterpret_cast<ReserveFn>(Base + Reserve);
	StubPage = NearPage(Base + 0x200000);
	if (StubPage == nullptr) { State = "no stub page near the game - off"; return false; }
	for (int i = 0; i < 2; ++i) {   // jmp qword [rip+0] ; dq Hook<i>   (16 bytes each)
		const std::uintptr_t h = reinterpret_cast<std::uintptr_t>(Hooks[i]);
		unsigned char* s = StubPage + 16 * i;
		s[0] = 0xFF; s[1] = 0x25; std::memset(s + 2, 0, 4); std::memcpy(s + 6, &h, 8);
	}
	DWORD old = 0;
	if (!VirtualProtect(StubPage, 4096, PAGE_EXECUTE_READ, &old)) { State = "stub page not executable - off"; return false; }
	std::string done;
	for (int i = 0; i < 2; ++i) {
		Site& s = Sites[i];
		bool ok = true;
		for (const auto& c : s.checks) ok = ok && Same(c);
		const std::uintptr_t next = Base + s.call + 5;
		const std::int64_t rel = static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(StubPage + 16 * i)) - static_cast<std::int64_t>(next);
		if (!ok || rel < INT32_MIN || rel > INT32_MAX) { done += std::string(done.empty() ? "" : ", ") + s.name + " OFF (bytes differ)"; continue; }
		s.original = reinterpret_cast<BuilderFn>(Base + s.builder);
		s.stub = StubPage + 16 * i;
		std::memcpy(&s.oldRel, reinterpret_cast<const void*>(Base + s.call + 1), 4);
		s.on = Patch(Base + s.call + 1, static_cast<std::int32_t>(rel));
		done += std::string(done.empty() ? "" : ", ") + s.name + (s.on ? " hooked" : " OFF (not writable)");
	}
	const bool any = Sites[0].on || Sites[1].on;
	Active.store(any);
	State = (any ? "on (" : "off (") + done + ")";
	return any;
}

void CharmDropLineUnload() noexcept {
	if (!Active.exchange(false) || Base == 0) return;
	for (Site& s : Sites) {
		if (!s.on) continue;
		const std::int64_t rel = static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(s.stub)) - static_cast<std::int64_t>(Base + s.call + 5);
		std::int32_t now = 0;
		std::memcpy(&now, reinterpret_cast<const void*>(Base + s.call + 1), 4);
		if (now == static_cast<std::int32_t>(rel)) (void)Patch(Base + s.call + 1, s.oldRel);   // else someone patched after us: leave it
		s.on = false;
	}
}

auto CharmDropLineOn() noexcept -> bool { return Active.load(); }

void CharmDropLineSetTexts(const std::string& drop, const std::string& move) noexcept {
	if (TextsReady.load() || drop.empty() || move.empty()) return;
	try { DropText = drop; MoveText = move; } catch (...) { return; }
	TextsReady.store(true, std::memory_order_release);
}
auto CharmDropLineHasTexts() noexcept -> bool { return TextsReady.load(); }

auto CharmDropLineStatus() noexcept -> std::string {
	return "drop line: " + State + "; footer builds A " + std::to_string(Sites[0].calls.load()) + " / B " + std::to_string(Sites[1].calls.load())
		+ ", Drop->Move " + std::to_string(Swaps.load());
}
