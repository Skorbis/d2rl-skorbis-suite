// Skorbis UI Bundle - helper for the Floating Numbers: hits on EVERY monster + world-to-screen (float_native.cpp).
//
// Based on PyreFly's Floating Damage (github.com/Pyre-Flies, D2R-Mods plugins/floating-damage 1.3.1+rev.13), used and changed
// with PyreFly's written permission for this bundle (licenses/NOTICE-PyreFly-FloatingDamage.txt). From his plugin: the
// server-side monster life snapshot (unit hash buckets, stat list layout, alignment filter, life floor = no overkill), the
// critical-strike marker of the combat packet and the projection through the game's own screen->world pick function, with
// their addresses and expected bytes. Ours: the single guard set for 3.4.95032, the per-monster hit sink.
//
//   Snapshot (game thread, every ~30 ms): game global -> monster buckets (+0x2630, 128 x chain via unit+0x158); per unit type 1,
//     owner game (+0xD8), stats (+0x88 -> list +0x1C selector, composed +0xA8 / base +0x30; 16-byte entries layer/id/value):
//     life 6 / max 7 (8.8 fixed point), alignment 172 must be 0 (merc / summons left out), path (+0x38) 16.16 world x/y.
//     Life that went down since the last sample = one hit (gains ignored, killing blow = what was left).
//   Crit mark (game thread): the next life drop of that monster within 250 ms carries the crit flag. Two sources:
//     D2RLoader 1.4.2+ = the SDK 0.6.0 hit result listener (HitCritical), no hook;
//     older loaders = inline hook on the damage apply, the packet's uint16 +4 & 0x2000 = critical / deadly strike.
//   Projection (overlay thread, once per frame): 4 screen points -> world through the pick function; affine map (the 4th point
//     must agree, the centre must lie near the player) -> world -> screen for every number. Clip push / pop around our drawing.
//
// The SDK's hit events are not the whole life loss (burn and poison ticks are separate events); overlay.h has no
// world-to-screen. So the snapshot and the pick projection stay. Every address below: D2R 3.4.95032, byte-checked.
// Guards: a base witness that differs = F2Ready() false -> Floating Numbers switch themselves off, nothing else changes.
// A combat / crit witness that differs = numbers without the crit colour.

#include "bundle.h"
#include "float_clip.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/units.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

// ---- addresses + byte witnesses (D2R 3.4.95032) ---------------------------------------------------------------------------
constexpr std::uintptr_t GameGlobal = 0x2A9E020;   // written by the game writer below (mov [rip+..], rax)

constexpr std::uintptr_t GameWriterRva = 0x4057AE;
constexpr unsigned char  GameWriterBytes[] {0x48,0x89,0x05,0x6b,0x88,0x69,0x02,0x48,0x83,0xc4,0x28,0xc3};
constexpr std::uintptr_t RendererRva = 0x7E65A0;
constexpr unsigned char  RendererBytes[] {0x40,0x53,0x48,0x83,0xec,0x20,0x65,0x48,0x8b,0x04,0x25,0x58,0x00,0x00,0x00,0x8b,0x0d,0x13,0xdf,
	0xdc,0x02,0xba,0x6c,0x12,0x00,0x00,0x48,0x8b,0x0c,0xc8,0x8b,0x04};
constexpr std::uintptr_t PickRva = 0x7E7CE0;
constexpr unsigned char  PickBytes[] {0x40,0x53,0x57,0x48,0x81,0xec,0x98,0x00,0x00,0x00,0x48,0x8b,0x05,0xd7,0x35,0x1e,0x02,0x48,0x33,0xc4,
	0x48,0x89,0x84,0x24,0x80,0x00,0x00,0x00,0x48,0x8b,0x81,0x28,0x01,0x00,0x00,0x49,0x8b,0xf8,0x48,0x8b,0xda,0x48,0x89,0x44,0x24,0x30,
	0x4c,0x8d,0x44,0x24,0x30,0xc6,0x44,0x24,0x20,0x01,0x48,0x8d,0x54,0x24,0x40,0xe8,0x2e,0x01,0x00,0x00,0x84,0xc0,0x74,0x28,0x0f,0x28,
	0x54,0x24,0x40,0xb0,0x01,0x0f,0x28,0xc2,0x0f,0xc6,0xd2,0xaa,0xf3,0x0f,0x59,0x05,0xc4,0x2b,0x4d,0x01,0xf3,0x0f,0x59,0x15,0xbc,0x2b,
	0x4d,0x01,0xf3,0x0f,0x11,0x03,0xf3,0x0f,0x11,0x17,0xeb,0x02,0x32,0xc0,0x48,0x8b,0x8c,0x24,0x80,0x00,0x00,0x00,0x48,0x33,0xcc,0xe8,
	0xf0,0x93,0xae,0x00,0x48,0x81,0xc4,0x98,0x00,0x00,0x00,0x5f,0x5b,0xc3};
using SkClip::DrawListRva, SkClip::DrawListBytes;
constexpr std::uintptr_t PushClipRva = 0xD03A30;
constexpr unsigned char  PushClipBytes[] {0x48,0x8b,0xc4,0x48,0x89,0x58,0x20,0x57,0x48,0x83,0xec,0x40,0x48,0x89,0x54,0x24,0x50,0x48,0x8b,
	0xf9,0xf3,0x0f,0x10,0x4c,0x24,0x50,0xf3,0x0f,0x10,0x44,0x24,0x54,0x4c,0x89,0x44,0x24,0x20,0xf3,0x0f,0x10,0x5c,0x24,0x20,0xf3,0x0f,
	0x10,0x54,0x24,0x24,0xf3,0x0f,0x11,0x48,0xe8,0xf3,0x0f,0x11,0x40,0xec,0xf3,0x0f,0x11,0x58,0xf0,0xf3,0x0f,0x11,0x50,0xf4};
constexpr std::uintptr_t PopClipRva = 0xD03760;
constexpr unsigned char  PopClipBytes[] {0x8b,0x41,0x60,0x83,0xe8,0x01,0x89,0x41,0x60,0x75,0x17,0x48,0x8b,0x41,0x38,0x48,0x83,0xc0,0x1c,
	0x0f,0x10,0x00,0x0f,0x11,0x81,0x90,0x00,0x00,0x00,0xe9,0xde,0x3b};
// combat: damage apply (hooked) + its life consumer
constexpr std::uintptr_t ApplyRva = 0x44CE80;
constexpr unsigned char  ApplyBytes[] {0x40,0x55,0x53,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0xe8,0xfe,0xff,0xff,0x48,0x81,0xec,
	0x18,0x02,0x00,0x00,0x48,0x8b,0x05,0x29,0xe4,0x57,0x02,0x48,0x33,0xc4,0x48,0x89,0x85,0x00,0x01,0x00,0x00,0x48,0x8b,0xbd,0x70,0x01,
	0x00,0x00};
constexpr std::uintptr_t HpSiteRva = 0x44D062;
constexpr unsigned char  HpSiteBytes[] {0x8b,0x9f,0x34,0x01,0x00,0x00,0x85,0xdb,0x7e,0x2c,0x45,0x33,0xc0,0x48,0x8b,0xce,0x41,0x8d,0x50,0x06,
	0xe8,0xa5,0x7f,0xea,0xff,0x2b,0xc3,0x45,0x33,0xc9,0x45,0x33,0xc0,0x48,0x8b,0xce,0x3d,0x00,0x01,0x00,0x00,0x44,0x0f,0x4d,0xc0,0x41,
	0x8d,0x51,0x06,0xe8,0x78,0xac,0xea,0xff};
// crit: the packet builder, crit / deadly strike stat reads and the 0x2000 flag writer
constexpr std::uintptr_t CritBuilderRva = 0x44C030;
constexpr unsigned char  CritBuilderBytes[] {0x40,0x56,0x57,0x41,0x54,0x48,0x81,0xec,0x10,0x05,0x00,0x00,0x48,0x8b,0x05,0x85,0xf2,0x57,
	0x02,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,0xd0,0x04,0x00,0x00,0x48,0x89,0x4c,0x24,0x68,0x49,0x8b,0xf9,0x4d,0x8b,0xe0,0x48,0x8b,0xf2};
constexpr std::uintptr_t CritPassiveRva = 0x44C320;
constexpr unsigned char  CritPassiveBytes[] {0x45,0x33,0xc0,0xba,0x51,0x01,0x00,0x00,0x48,0x8b,0xce,0xe8,0xf0,0x8c,0xea,0xff,0x8b,0xd8,0x85,0xc0};
constexpr std::uintptr_t CritDeadlyRva = 0x44C374;
constexpr unsigned char  CritDeadlyBytes[] {0x45,0x33,0xc0,0xba,0x8d,0x00,0x00,0x00,0x48,0x8b,0xce,0xe8,0xdc,0x98,0xea,0xff,0x8b,0xd8,0x85,0xc0};
constexpr std::uintptr_t CritWriterRva = 0x44C3C8;
constexpr unsigned char  CritWriterBytes[] {0x8b,0x47,0x18,0x03,0xc0,0x89,0x47,0x18,0xb8,0x00,0x20,0x00,0x00,0x66,0x09,0x47,0x04};

struct Guard { std::uintptr_t rva; const unsigned char* bytes; std::uint32_t size; const char* name; };
#define G(n, nm) Guard {n##Rva, n##Bytes, static_cast<std::uint32_t>(sizeof(n##Bytes)), nm}
const Guard ReadGuards[] = {G(GameWriter, "game writer")};   // an address is read out of it: the exact bytes
const Guard CallGuards[] = {G(Renderer, "renderer"), G(Pick, "pick"), G(DrawList, "draw list"),
	G(PushClip, "clip push"), G(PopClip, "clip pop")};
const Guard CritGuards[] = {G(Apply, "damage apply"), G(HpSite, "life consumer"), G(CritBuilder, "crit builder"),
	G(CritPassive, "crit passive"), G(CritDeadly, "deadly strike"), G(CritWriter, "crit writer")};
#undef G

const D2RL::PluginContext* Ctx = nullptr;
std::atomic<bool>          Ready {false}, CritReady {false};
std::string                Status = "not checked";

// ---- memory reads (bounded, own process) ---------------------------------------------------------------------------------
bool Bytes(std::uintptr_t a, void* out, std::size_t n) noexcept {
	if (a < 65536 || n > 65536 || a > 0x7fffffffffffULL - n) return false;
	SIZE_T got = 0;
	return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(a), out, n, &got) && got == n;
}
template <class T> bool Field(std::uintptr_t a, T& v) noexcept { return Bytes(a, &v, sizeof(v)); }

struct StatEntry { std::uint32_t layer, id; std::int64_t value; };
static_assert(sizeof(StatEntry) == 16);
struct StatArray { std::uintptr_t first; std::uint64_t count, capacity; };

bool ReadHp(std::uintptr_t unit, std::int64_t& hp, std::int64_t& maxHp, std::int64_t& align) noexcept {
	static thread_local std::array<StatEntry, 2048> e;
	std::uintptr_t list = 0;
	std::int32_t   flags = 0;
	StatArray      arr {};
	if (!Field(unit + 0x88, list) || !Field(list + 0x1C, flags) || !Field(list + (flags < 0 ? 0xA8 : 0x30), arr)) return false;
	if (arr.first == 0 || arr.count == 0 || arr.count > 2048 || arr.capacity < arr.count) return false;
	if (!Bytes(arr.first, e.data(), static_cast<std::size_t>(arr.count) * sizeof(StatEntry))) return false;
	bool h = false, m = false;
	align = 0;
	for (std::uint64_t i = 0; i < arr.count; ++i) {
		const auto& s = e[static_cast<std::size_t>(i)];
		if (s.layer != 0) continue;
		if (s.id == 6) { hp = s.value; h = true; }
		else if (s.id == 7) { maxHp = s.value; m = true; }
		else if (s.id == 172) align = s.value;
	}
	hp = (std::max<std::int64_t>)(0, hp);   // floor at zero = no overkill
	return h && m && maxHp > 0 && maxHp < (1LL << 50) && hp <= maxHp;
}
bool UnitPos(std::uintptr_t unit, float& x, float& y) noexcept {
	std::uintptr_t path = 0;
	std::uint32_t  xy[2] {};
	if (!Field(unit + 0x38, path) || !Bytes(path, xy, sizeof(xy))) return false;
	x = static_cast<float>(xy[0]) / 65536.0f;
	y = static_cast<float>(xy[1]) / 65536.0f;
	return std::isfinite(x) && std::isfinite(y) && x >= 1 && y >= 1 && x < 65535 && y < 65535;
}

// ---- tracking (game thread writes, overlay thread reads positions) ---------------------------------------------------------
struct Track { std::int64_t hp = 0, maxHp = 0; float x = 0, y = 0; std::uint64_t seen = 0, critAt = 0; std::uintptr_t addr = 0; std::uint64_t crushAt = 0; std::int64_t crush = 0; };   // crush: life a Crushing Blow is about to take (1/256)
std::mutex                               Lock;
std::unordered_map<std::uint32_t, Track> Tracks;   // monster id -> last sample
std::uintptr_t                           TrackGame = 0;
std::atomic<std::uint32_t>               PlayerId {0};
float                                    PlayerX = 0, PlayerY = 0;
bool                                     PlayerOk = false;
std::uint64_t                            Snapshots = 0, SnapFails = 0, SnapLost = 0, HitCount = 0, CritCount = 0, CrushCount = 0, LastCount = 0;
SkF2HitFn                                Sink = nullptr;
std::atomic<bool>                        Queued {false}, Active {false};
std::atomic<std::uint64_t>               QueuedAt {0};

std::vector<SkF2Hit> Pending;   // filled under Lock, delivered after it is released (the sink takes its own lock)
void Emit(std::uint32_t id, Track& t, std::int64_t drop, bool crit, bool kill) {
	// a Crushing Blow and the hit it came with are one life drop: two numbers
	const std::int64_t crush = t.crushAt != 0 && SkorbisNowMs() - t.crushAt < 250 ? std::min(t.crush, drop) : 0;
	t.crushAt = 0;
	t.crush = 0;
	if (crush >= 256) {
		++CrushCount;
		drop -= crush;
		if (Pending.size() < 512) Pending.push_back(SkF2Hit {id, crush >> 8, t.maxHp >> 8, false, kill && drop < 256, t.x, t.y, true});
		if (drop < 256) return;
	}
	++HitCount;
	if (crit) ++CritCount;
	if (Pending.size() < 512) Pending.push_back(SkF2Hit {id, drop >> 8, t.maxHp >> 8, crit, kill, t.x, t.y});
}
void Deliver() noexcept {   // WITHOUT Lock held
	std::vector<SkF2Hit> out;
	SkF2HitFn fn = nullptr;
	{
		std::lock_guard<std::mutex> g(Lock);
		out.swap(Pending);
		fn = Sink;
	}
	if (fn != nullptr) for (const auto& h : out) fn(h);
}

void SnapshotNow() noexcept {
	std::uintptr_t game = 0;
	if (!Field(Ctx->exeBase + GameGlobal, game) || game < 65536) { ++SnapFails; return; }
	std::array<std::uintptr_t, 128> buckets {};
	if (!Bytes(game + 0x2630, buckets.data(), sizeof(buckets))) { ++SnapFails; return; }
	const std::uint64_t now = SkorbisNowMs();
	std::lock_guard<std::mutex> g(Lock);
	if (game != TrackGame) { Tracks.clear(); TrackGame = game; }
	std::size_t units = 0, count = 0;
	for (unsigned b = 0; b < 128; ++b) {
		std::uintptr_t unit = buckets[b];
		for (unsigned chain = 0; unit != 0 && chain < 128 && units < 2048; ++chain, ++units) {
			struct Header { std::uint32_t type, cls, id, mode; } h {};
			std::uintptr_t owner = 0, next = 0;
			if (!Field(unit, h) || !Field(unit + 0xD8, owner) || !Field(unit + 0x158, next) || h.type != 1 || (h.id & 127) != b || owner != game) {
				++SnapFails;
				return;   // layout refused: keep the old samples, try again next time
			}
			std::int64_t hp = 0, mx = 0, al = 0;
			float x = 0, y = 0;
			if (ReadHp(unit, hp, mx, al) && al == 0 && UnitPos(unit, x, y)) {
				++count;
				auto it = Tracks.find(h.id);
				if (it == Tracks.end() || it->second.addr != unit) {
					Tracks[h.id] = Track {hp, mx, x, y, now, 0, unit};
				} else {
					Track& t = it->second;
					const std::int64_t drop = t.hp - hp;
					t.x = x; t.y = y; t.maxHp = mx; t.seen = now;
					if (drop >= 256) {   // at least 1 life
						const bool crit = t.critAt != 0 && now - t.critAt < 250;
						t.critAt = 0;
						t.hp = hp;
						Emit(h.id, t, drop, crit, hp == 0);
					} else if (drop < 0) t.hp = hp;   // healed / regenerated: new base
				}
			}
			unit = next;
		}
	}
	for (auto it = Tracks.begin(); it != Tracks.end();) it = now - it->second.seen > 3000 ? Tracks.erase(it) : std::next(it);
	// the player's position (projection check)
	PlayerOk = false;
	const std::uint32_t pid = PlayerId.load();
	std::uintptr_t pl = 0;
	if (pid != 0 && Field(game + 0x2230 + (pid & 127) * 8, pl)) {
		for (unsigned i = 0; pl != 0 && i < 128; ++i) {
			std::uint32_t type = 0, id = 0;
			std::uintptr_t owner = 0;
			if (!Field(pl, type) || !Field(pl + 8, id) || !Field(pl + 0xD8, owner)) break;
			if (type == 0 && id == pid && owner == game) { PlayerOk = UnitPos(pl, PlayerX, PlayerY); break; }
			if (!Field(pl + 0x158, pl)) break;
		}
	}
	LastCount = count;
	++Snapshots;
}

void __cdecl SnapshotTask(const D2RL::PluginContext*, void*) noexcept {
	if (Active.load()) { SnapshotNow(); Deliver(); }
	Queued.store(false);
}

// ---- crit mark ------------------------------------------------------------------------------------------------------------
void MarkCrit(std::uint32_t id) noexcept {
	std::lock_guard<std::mutex> g(Lock);
	auto it = Tracks.find(id);
	if (it != Tracks.end()) it->second.critAt = SkorbisNowMs();
}

// a Crushing Blow, just before it takes the life (host's game thread; last in the row, so with the final number)
std::atomic<std::uint64_t> SdkCrushes {0};
void __cdecl OnCrushingBlow(const D2RL::PluginContext*, D2RL::Combat::CrushingBlowEvent* e, void*) noexcept {
	if (e == nullptr || e->structSize < D2RL::Combat::CrushingBlowEventSize || !Active.load() || e->damage <= 0
		|| e->target.type != D2RL::Lifecycle::UnitType::Monster) return;
	SdkCrushes.fetch_add(1, std::memory_order_relaxed);
	std::lock_guard<std::mutex> g(Lock);
	const auto it = Tracks.find(e->target.id);
	if (it == Tracks.end()) return;
	Track& t = it->second;
	const std::uint64_t now = SkorbisNowMs();
	if (t.crushAt == 0 || now - t.crushAt >= 250) t.crush = 0;
	t.crush += std::min(e->damage, e->life);
	t.crushAt = now;
}

// the SDK way (D2RLoader 1.4.2+): the result of each hit, with its final flags
const D2RL::UnitService*   UnitSvc   = nullptr;
const D2RL::CombatService* CombatSvc = nullptr;
std::atomic<std::uint64_t> SdkHits {0}, SdkCrits {0}, SdkLost {0};

void __cdecl OnHitResult(const D2RL::PluginContext* context, const D2RL::Combat::HitResultEvent* e, void*) noexcept {
	if (e == nullptr || e->structSize < D2RL::Combat::HitResultEventSize || !Active.load()) return;
	SdkHits.fetch_add(1, std::memory_order_relaxed);
	if ((e->hit.flags & D2RL::Combat::HitCritical) == 0 || (e->result & D2RL::Combat::HitResultCancelled) != 0) return;
	D2RL::Units::UnitInfo info {};
	info.structSize = D2RL::Units::UnitInfoSize;
	if (UnitSvc->getUnitInfo(context, e->hit.target, &info) != D2RL::Units::Result::Success) { SdkLost.fetch_add(1, std::memory_order_relaxed); return; }
	if (info.identity.type != D2RL::Lifecycle::UnitType::Monster) return;
	SdkCrits.fetch_add(1, std::memory_order_relaxed);
	MarkCrit(info.identity.id);
}

auto RegisterSdkCrit(const D2RL::PluginContext* context) noexcept -> bool {   // false = an older loader, or refused
	if (context->QueryService(&CombatSvc) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasCombatServiceField(CombatSvc, D2RL::CombatServiceRegisterHitResultListenerFieldEnd)) return false;
	if (context->QueryService(&UnitSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(UnitSvc, D2RL::UnitServiceGetUnitInfoFieldEnd)) return false;
	D2RL::Combat::HitResultListener l {};
	l.structSize = D2RL::Combat::HitResultListenerSize;
	l.callback   = OnHitResult;
	D2RL::Combat::ListenerHandle h {};
	D2RL::Combat::CrushingBlowListener crush {};
	crush.structSize = D2RL::Combat::CrushingBlowListenerSize;
	crush.priority   = -1000;
	crush.callback   = OnCrushingBlow;
	if (CombatSvc->registerCrushingBlowListener(context, &crush, &h) != D2RL::Combat::Result::Success) context->LogInfo("Floating Numbers: Crushing Blow listener refused - no gold numbers.");
	return CombatSvc->registerHitResultListener(context, &l, &h) == D2RL::Combat::Result::Success;
}

// the old way (D2RLoader 1.4.1): hook on the damage apply
using ApplyFn = std::uintptr_t(__fastcall*)(void*, void*, void*, std::uint32_t, void*);
void* ApplyOriginal = nullptr;

std::uintptr_t __fastcall ApplyHook(void* game, void* attacker, void* defender, std::uint32_t missile, void* damage) noexcept {
	const std::uintptr_t result = reinterpret_cast<ApplyFn>(ApplyOriginal)(game, attacker, defender, missile, damage);   // once, unchanged
	if (CritReady.load() && Active.load() && defender != nullptr && damage != nullptr) {
		std::uint32_t type = 99, id = 0;
		std::uint16_t result4 = 0;
		const auto d = reinterpret_cast<std::uintptr_t>(defender);
		if (Field(d, type) && type == 1 && Field(d + 8, id) && Field(reinterpret_cast<std::uintptr_t>(damage) + 4, result4) && (result4 & 0x2000) != 0)
			MarkCrit(id);
	}
	return result;
}

// ---- projection (overlay thread) -------------------------------------------------------------------------------------------
using RendererFn = void*(__fastcall*)();
using PickFn     = bool(__fastcall*)(void*, float*, float*, std::uint64_t);
using DrawListFn = void*(__fastcall*)();
using PushClipFn = void(__fastcall*)(void*, std::uint64_t, std::uint64_t, bool);
using PopClipFn  = void(__fastcall*)(void*);

bool PickAll(std::uintptr_t base, const float* sx, const float* sy, float* wx, float* wy) noexcept {
	__try {
		void* r = reinterpret_cast<RendererFn>(base + RendererRva)();
		if (r == nullptr) return false;
		for (int i = 0; i < 4; ++i) {
			std::uint64_t packed = 0;
			float xy[2] = {sx[i], sy[i]};
			std::memcpy(&packed, xy, sizeof(packed));
			if (!reinterpret_cast<PickFn>(base + PickRva)(r, &wx[i], &wy[i], packed)) return false;
		}
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}
std::uint64_t ClipSet = 0, ClipLeftOut = 0;
void* ClipPush(std::uintptr_t base, float w, float h) noexcept {
	if (!SkClip::Ready(base, [](std::uintptr_t at, std::uintptr_t& value) noexcept { return Field(at, value); })) { ++ClipLeftOut; return nullptr; }
	__try {
		void* list = reinterpret_cast<DrawListFn>(base + DrawListRva)();
		if (list == nullptr) return nullptr;
		float ext[2] = {w, h};
		std::uint64_t packed = 0;
		std::memcpy(&packed, ext, sizeof(packed));
		reinterpret_cast<PushClipFn>(base + PushClipRva)(list, 0, packed, false);
		++ClipSet;
		return list;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return nullptr;
	}
}
void ClipPop(std::uintptr_t base, void* list) noexcept {
	if (list == nullptr) return;
	__try {
		reinterpret_cast<PopClipFn>(base + PopClipRva)(list);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
	}
}

struct Proj { bool ok = false; float ox = 0, oy = 0, wx = 0, wy = 0, ax = 0, ay = 0, bx = 0, by = 0, step = 0; } FrameProj;
std::uint64_t ProjOk = 0, ProjFail = 0;

bool Validw(float x, float y) { return std::isfinite(x) && std::isfinite(y) && x >= 1 && y >= 1 && x < 65535 && y < 65535; }

}  // namespace

// ---- API (bundle.h) --------------------------------------------------------------------------------------------------------
auto F2NativeInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	std::string bad;
	const auto wrong = [&](const Guard& gd) { if (!bad.empty()) bad += ", "; bad += gd.name; };
	for (const Guard& gd : ReadGuards) if (!context->CheckExpectedBytes(gd.rva, gd.bytes, gd.size)) wrong(gd);
	for (const Guard& gd : CallGuards) if (!SkCall::May(context, gd.rva, gd.bytes, gd.size)) wrong(gd);
	if (!bad.empty()) {
		Status = "witnesses differ: " + bad;
		context->LogInfo(("Floating numbers native: OFF - " + Status + " (made for D2R 3.4.95032).").c_str());
		return false;
	}
	if (RegisterSdkCrit(context)) {
		CritReady.store(true);
		Ready.store(true);
		Status = "ready, crit mark on (loader hit events)";
		context->LogInfo(("Floating numbers native: " + Status + ".").c_str());
		return true;
	}
	std::string critBad;
	for (const Guard& gd : CritGuards)
		if (!context->CheckExpectedBytes(gd.rva, gd.bytes, gd.size)) { if (!critBad.empty()) critBad += ", "; critBad += gd.name; }
	if (critBad.empty() && context->InstallInlineHook(ApplyRva, ApplyBytes, sizeof(ApplyBytes), reinterpret_cast<void*>(&ApplyHook), &ApplyOriginal)
		&& ApplyOriginal != nullptr) CritReady.store(true);
	Ready.store(true);
	Status = CritReady.load() ? "ready, crit mark on (own hook)" : (critBad.empty() ? "ready, crit hook refused" : "ready, crit witnesses differ: " + critBad);
	context->LogInfo(("Floating numbers native: " + Status + ".").c_str());
	return true;
}

auto F2Ready() noexcept -> bool { return Ready.load(); }
auto F2CritReady() noexcept -> bool { return CritReady.load(); }
void F2SetSink(SkF2HitFn fn) noexcept { std::lock_guard<std::mutex> g(Lock); Sink = fn; }
void F2SetPlayer(std::uint32_t playerId, bool inGame) noexcept {
	PlayerId.store(playerId);
	Active.store(inGame && Ready.load());
	// the loader discards queued game-thread work on a session change: un-stick the queue, or no numbers until a restart
	Queued.store(false);
	std::lock_guard<std::mutex> g(Lock);
	Tracks.clear();
	TrackGame = 0;
	PlayerOk = false;
}

void F2Pump() noexcept {   // overlay thread: queue a snapshot every ~30 ms
	static std::uint64_t last = 0;
	if (!Active.load()) return;
	const std::uint64_t now = SkorbisNowMs();
	if (now - last < 30) return;
	if (Queued.exchange(true)) {
		// watchdog: a queued snapshot that never ran must not block the pump for good (5 s: the game thread pauses in menus)
		if (now - QueuedAt.load() < 5000) return;
		++SnapLost;
	}
	QueuedAt.store(now);
	last = now;
	if (threads->runOnGameThread(Ctx, SnapshotTask, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

// Killing blow when the monster vanished between two samples: from the death listener.
void F2OnDeath(std::uint32_t id) noexcept {
	{
		std::lock_guard<std::mutex> g(Lock);
		auto it = Tracks.find(id);
		if (it == Tracks.end()) return;
		if (it->second.hp >= 256 && SkorbisNowMs() - it->second.seen < 2000) {
			const bool crit = it->second.critAt != 0 && SkorbisNowMs() - it->second.critAt < 250;
			Emit(id, it->second, it->second.hp, crit, true);
		}
		Tracks.erase(it);
	}
	Deliver();
}

auto F2BeginFrame(float w, float h) noexcept -> void* {   // projection for this frame + clip push; returns the clip token
	FrameProj.ok = false;
	if (!Ready.load() || !Active.load() || w < 640 || h < 360) return nullptr;
	float px = 0, py = 0;
	bool pok = false;
	{
		std::lock_guard<std::mutex> g(Lock);
		px = PlayerX; py = PlayerY; pok = PlayerOk;
	}
	const float step = (std::min)(w, h) * 0.15f, ox = w * 0.5f, oy = h * 0.5f;
	const float sx[4] = {ox, ox + step, ox, ox + step}, sy[4] = {oy, oy, oy + step, oy + step};
	float wx[4] {}, wy[4] {};
	if (pok && PickAll(Ctx->exeBase, sx, sy, wx, wy)) {
		bool ok = true;
		for (int i = 0; i < 4; ++i) ok = ok && Validw(wx[i], wy[i]);
		auto d2 = [](float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); };
		const float predX = wx[1] + wx[2] - wx[0], predY = wy[1] + wy[2] - wy[0];
		if (ok && d2(predX, predY, wx[3], wy[3]) <= 0.25f && d2(wx[0], wy[0], px, py) <= 400 && d2(wx[0], wy[0], wx[1], wy[1]) >= 1
			&& d2(wx[0], wy[0], wx[1], wy[1]) <= 2500) {
			FrameProj = Proj {true, ox, oy, wx[0], wy[0], wx[1] - wx[0], wy[1] - wy[0], wx[2] - wx[0], wy[2] - wy[0], step};
		}
	}
	FrameProj.ok ? ++ProjOk : ++ProjFail;
	return FrameProj.ok ? ClipPush(Ctx->exeBase, w, h) : nullptr;
}
void F2EndFrame(void* token) noexcept { if (token != nullptr) ClipPop(Ctx->exeBase, token); }

auto F2Project(float worldX, float worldY, float& sx, float& sy) noexcept -> bool {
	const Proj& p = FrameProj;
	if (!p.ok || !Validw(worldX, worldY)) return false;
	const float det = p.ax * p.by - p.ay * p.bx;
	if (!std::isfinite(det) || std::fabs(det) < 0.01f) return false;
	const float dx = worldX - p.wx, dy = worldY - p.wy;
	sx = p.ox + p.step * (dx * p.by - dy * p.bx) / det;
	sy = p.oy + p.step * (p.ax * dy - p.ay * dx) / det;
	return std::isfinite(sx) && std::isfinite(sy);
}

auto F2Position(std::uint32_t id, float& worldX, float& worldY) noexcept -> bool {   // latest position of a tracked monster
	std::lock_guard<std::mutex> g(Lock);
	auto it = Tracks.find(id);
	if (it == Tracks.end()) return false;
	worldX = it->second.x; worldY = it->second.y;
	return true;
}

auto F2Player(float& worldX, float& worldY) noexcept -> bool {
	std::lock_guard<std::mutex> g(Lock);
	worldX = PlayerX; worldY = PlayerY;
	return PlayerOk;
}

auto F2StatusLine() noexcept -> std::string {
	char line[560];
	std::lock_guard<std::mutex> g(Lock);
	std::snprintf(line, sizeof(line), "native: %s; monsters %llu, snapshots %llu (fails %llu, lost %llu, %s), hits %llu, crits %llu, projection ok %llu / failed %llu, clip set %llu / left out %llu, player %s; loader hits %llu, crits %llu, lost %llu; Crushing Blows %llu, shown %llu",
		Status.c_str(), static_cast<unsigned long long>(LastCount), static_cast<unsigned long long>(Snapshots),
		static_cast<unsigned long long>(SnapFails), static_cast<unsigned long long>(SnapLost), Active.load() ? "active" : "idle",
		static_cast<unsigned long long>(HitCount), static_cast<unsigned long long>(CritCount),
		static_cast<unsigned long long>(ProjOk), static_cast<unsigned long long>(ProjFail), static_cast<unsigned long long>(ClipSet), static_cast<unsigned long long>(ClipLeftOut), PlayerOk ? "found" : "not found",
		static_cast<unsigned long long>(SdkHits.load()), static_cast<unsigned long long>(SdkCrits.load()), static_cast<unsigned long long>(SdkLost.load()),
		static_cast<unsigned long long>(SdkCrushes.load()), static_cast<unsigned long long>(CrushCount));
	return line;
}
