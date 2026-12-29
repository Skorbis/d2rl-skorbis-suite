// Skorbis QoL Bundle - module "Map Reveal" ([map_reveal], on at first).
//
// When a set share of the current area is on the map, the rest of the area's map appears by itself. 0 % = at once, 100 % = never.
//
// How much is explored: our own count over all rooms of the level, by their size. A room near the player counts with the share of its tiles the game has
// drawn on the map; a room from an earlier game or visit counts whole when the character's map memory holds anything of it.
// The reveal: the game's own way to draw a room on the map (0xD6550) needs the room loaded. The SDK's revealLevelMap wants every room loaded
// already, so the missing ones are loaded one by one with the pair the game itself uses while you walk (0x328680 load, 0x328780 let go), drawn and let go in the
// same call. Only ever in the CLIENT's copy of the level (a mark in its data, checked every time): monsters, chests and drops belong to the
// host's copy, which is never touched. A few milliseconds per update, so nothing stutters.
// "things": the reveal also notes the objects the level has at fixed places (its presets); Map Signs draws the chests, shrines, wells and
// other things among them until the player comes near, then the real ones count (MapRevealThings). What the host places by chance is not known before that.
// No hook. Everything on the UI thread. Console "skreveal" (state), "skreveal count" (the host's rooms and units, for a before / after look).

#include "qol.h"
#include "game_call.h"
#include "settings_model.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace {

const char* const Sect = "map_reveal";

const D2RL::PluginContext*    Ctx    = nullptr;
const D2RL::UnitService*      Units  = nullptr;
const D2RL::DataTableService* Tables = nullptr;
D2RL::Threads::CallbackHandle UpdateCb = D2RL::Threads::InvalidCallbackHandle;
bool        Ready  = false;
std::string Status = "not started";

// ---- the game (D2R 3.4.95032) ----------------------------------------------------------------------------------------------------
constexpr std::uint64_t UnitRoomRva = 0x34B440, LoadRva = 0x328680, LetGoRva = 0x328780, DrawRva = 0xD6550, LayerCode = 0xD2288, LayerData = 0x2A2CF68;
constexpr std::uint8_t UnitRoomBytes[] {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9, 0x75, 0x13, 0x88, 0x4C,
	0x24, 0x30, 0x48, 0x8D, 0x4C, 0x24, 0x30, 0xE8, 0x54, 0xA7, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01};
constexpr std::uint8_t LoadBytes[]  {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57,
	0x48, 0x83, 0xEC, 0x30, 0x41, 0x8B, 0xE9, 0x41, 0x8B, 0xF8, 0x48, 0x8B, 0xF2, 0x0F, 0xB6, 0xD9};
constexpr std::uint8_t LetGoBytes[] {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57,
	0x48, 0x83, 0xEC, 0x30, 0x41, 0x8B, 0xE9, 0x41, 0x8B, 0xD8, 0x48, 0x8B, 0xF2, 0x0F, 0xB6, 0xF9};
constexpr std::uint8_t DrawBytes[]  {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57,
	0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x44, 0x0F, 0xB6, 0xF1};
constexpr std::uint8_t LayerBytes[] {0x48, 0x8B, 0x05, 0xD9, 0xAC, 0x95, 0x02, 0x48, 0x85, 0xC0, 0x74, 0x04, 0x8B, 0x18};   // mov rax, [LayerData]

using UnitRoomFn = void*(__fastcall*)(const void* unit);
using RoomFn     = void(__fastcall*)(std::uint8_t bank, void* drlg, std::uint32_t level, std::uint32_t x, std::uint32_t y, void* room);
using DrawFn     = void(__fastcall*)(std::uint8_t bank, void* active, std::uint32_t all, void* layer);
UnitRoomFn UnitRoom = nullptr;
RoomFn     LoadRoom = nullptr, LetGoRoom = nullptr;
DrawFn     DrawRoom = nullptr;

// active room: +0x08 its tiles (+0x00 list, +0x08 count, +0x20 list, +0x28 count), +0x18 room. tile (0x48 bytes): +0x18 flags: 8 = never on the map, 0x40000 = is on it
// room: +0x2A how often the client holds it (0 = the host sends nothing for it), +0x48 next, +0x58 active room, +0x60 x y w h in tiles, +0x90 level, +0x98 first preset
// preset: +0x04 class, +0x08 x, +0x10 next, +0x20 unit type (2 = object), +0x24 y, in subtiles from the corner of the room
// level: +0x10 first room, +0x1C8 the act's levels (+0x110 bit 0 = the client's copy), +0x1F8 id
// map layer: +0x00 number, +0x08 and +0x30 trees of drawn tiles: root; node +0x08 left, +0x10 right, +0x24 x, +0x28 y (map units)
constexpr int MaxRooms = 1024, MaxCells = 200000, MaxPresets = 512;
template <class T> auto At(std::uintptr_t p, std::uintptr_t off) noexcept -> T { return *reinterpret_cast<const T*>(p + off); }

struct RoomLook { std::int32_t x, y, w, h; bool active; float drawn; bool held; };   // drawn: -1 = has no tile for the map
struct LevelLook {
	const char*   stop = "ok";
	std::uint32_t level = 0;
	bool          client = false;
	int           count = 0, active = 0;
	RoomLook      rooms[MaxRooms];
};
auto TileShare(std::uintptr_t active) noexcept -> float {   // inside a __try
	const auto grid = At<std::uintptr_t>(active, 0x08);
	if (grid == 0) return -1;
	std::uint32_t all = 0, on = 0;
	for (const std::uintptr_t list : {std::uintptr_t{0x00}, std::uintptr_t{0x20}}) {
		const auto tiles = At<std::uintptr_t>(grid, list);
		const auto count = At<std::uint64_t>(grid, list + 8);
		if (tiles == 0 || count > 100000) continue;
		for (std::uint64_t i = 0; i < count; ++i) {
			const auto flags = At<std::uint32_t>(tiles + i * 0x48, 0x18);
			if ((flags & 8) != 0) continue;
			++all;
			if ((flags & 0x40000) != 0) ++on;
		}
	}
	return all == 0 ? -1.0f : static_cast<float>(on) / static_cast<float>(all);
}
auto LevelOf(const void* unit) noexcept -> std::uintptr_t {   // inside a __try
	const auto active = reinterpret_cast<std::uintptr_t>(UnitRoom(unit));
	const auto own = active != 0 ? At<std::uintptr_t>(active, 0x18) : 0;
	return own != 0 ? At<std::uintptr_t>(own, 0x90) : 0;
}
auto IsClient(std::uintptr_t level) noexcept -> bool {   // inside a __try
	const auto act = At<std::uintptr_t>(level, 0x1C8);
	return act != 0 && (At<std::uint32_t>(act, 0x110) & 1) != 0;
}
auto LookAtLevel(const void* unit, LevelLook& out, bool tiles) noexcept -> bool {
	__try {
		const auto level = LevelOf(unit);
		if (level == 0) { out.stop = "no level"; return false; }
		out.level  = At<std::uint32_t>(level, 0x1F8);
		out.client = IsClient(level);
		for (auto room = At<std::uintptr_t>(level, 0x10); room != 0; room = At<std::uintptr_t>(room, 0x48)) {
			if (out.count >= MaxRooms || At<std::uintptr_t>(room, 0x90) != level) { out.stop = "rooms do not fit"; return false; }
			RoomLook& r = out.rooms[out.count++];
			r = {At<std::int32_t>(room, 0x60), At<std::int32_t>(room, 0x64), At<std::int32_t>(room, 0x68), At<std::int32_t>(room, 0x6C), false, -1, At<std::int16_t>(room, 0x2A) != 0};
			if (r.x < 0 || r.y < 0 || r.w <= 0 || r.h <= 0 || r.x > 13107 - r.w || r.y > 13107 - r.h) { out.stop = "room without a place"; return false; }
			const auto active = At<std::uintptr_t>(room, 0x58);
			if (active == 0) continue;
			r.active = true;
			++out.active;
			if (tiles) r.drawn = TileShare(active);
		}
		if (out.count == 0) out.stop = "no rooms";
		return out.count > 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		out.stop = "the game's data can not be read";
		return false;
	}
}
// the layer of the map that is on now, when it is the one of this level
auto Layer(std::int32_t number) noexcept -> void* {
	__try {
		const auto layer = At<std::uintptr_t>(Ctx->exeBase, LayerData);
		return layer != 0 && At<std::int32_t>(layer, 0) == number ? reinterpret_cast<void*>(layer) : nullptr;
	} __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
// the rooms the character's map already holds something of
auto MarkKnown(const void* layer, const LevelLook& level, bool* known) noexcept -> int {
	__try {
		int cells = 0;
		for (const std::uintptr_t tree : {std::uintptr_t{0x08}, std::uintptr_t{0x30}}) {
			std::uintptr_t stack[128];
			int depth = 0;
			for (auto node = At<std::uintptr_t>(reinterpret_cast<std::uintptr_t>(layer), tree); node != 0 || depth > 0;) {
				if (node != 0) {
					if (depth == 128) return -1;
					stack[depth++] = node;
					node = At<std::uintptr_t>(node, 0x08);
					continue;
				}
				node = stack[--depth];
				if (++cells > MaxCells) return -1;
				const int a = At<std::int32_t>(node, 0x24) / 8, b = At<std::int32_t>(node, 0x28) / 4, x = (a + b) / 2, y = (b - a) / 2;   // back from the map's slanted grid to tiles
				for (int i = 0; i < level.count; ++i) {
					const RoomLook& r = level.rooms[i];
					if (x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h) { known[i] = true; break; }
				}
				node = At<std::uintptr_t>(node, 0x10);
			}
		}
		return cells;
	} __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
enum class Step { Drawn, Loaded, Empty, Busy, Failed };
struct Preset { std::uint32_t cls; std::int32_t x, y; };
struct PresetList { int count = 0; Preset all[MaxPresets]; };
void ReadPresets(std::uintptr_t room, const RoomLook& at, PresetList& out) noexcept {   // inside a __try
	int left = 4096;
	for (auto p = At<std::uintptr_t>(room, 0x98); p != 0 && left-- > 0 && out.count < MaxPresets; p = At<std::uintptr_t>(p, 0x10))
		if (At<std::uint32_t>(p, 0x20) == 2) out.all[out.count++] = {At<std::uint32_t>(p, 0x04), at.x * 5 + At<std::int32_t>(p, 0x08), at.y * 5 + At<std::int32_t>(p, 0x24)};
}
// one room onto the map; room number "index" of the level the unit stands in, which must be the one we looked at
auto RevealRoom(const void* unit, std::uint32_t levelId, std::uint8_t bank, void* layer, int index, const RoomLook& look, PresetList& presets) noexcept -> Step {
	__try {
		const auto level = LevelOf(unit);
		if (level == 0 || At<std::uint32_t>(level, 0x1F8) != levelId || !IsClient(level)) return Step::Failed;
		auto room = At<std::uintptr_t>(level, 0x10);
		for (int i = 0; i < index && room != 0; ++i) room = At<std::uintptr_t>(room, 0x48);
		if (room == 0 || At<std::int32_t>(room, 0x60) != look.x || At<std::int32_t>(room, 0x64) != look.y) return Step::Failed;
		if (const auto active = At<std::uintptr_t>(room, 0x58); active != 0) {
			DrawRoom(bank, reinterpret_cast<void*>(active), 1, layer);
			ReadPresets(room, look, presets);
			return Step::Drawn;
		}
		if (At<std::int16_t>(room, 0x2A) != 0) return Step::Busy;   // the game is loading it
		void* const act = reinterpret_cast<void*>(At<std::uintptr_t>(level, 0x1C8));
		void* const own = reinterpret_cast<void*>(room);
		LoadRoom(bank, act, levelId, static_cast<std::uint32_t>(look.x), static_cast<std::uint32_t>(look.y), own);
		const auto active = At<std::uintptr_t>(room, 0x58);
		if (active != 0) DrawRoom(bank, reinterpret_cast<void*>(active), 1, layer);
		ReadPresets(room, look, presets);
		LetGoRoom(bank, act, levelId, static_cast<std::uint32_t>(look.x), static_cast<std::uint32_t>(look.y), own);
		return active != 0 ? Step::Loaded : Step::Empty;
	} __except (EXCEPTION_EXECUTE_HANDLER) { return Step::Failed; }
}

// ---- state (UI thread) -----------------------------------------------------------------------------------------------------------
struct RoomKnown { std::int32_t x, y; float size, seen; bool held; };   // held: the player was near, so the game told about everything in it
struct Fixed { std::uint32_t cls; float x, y; std::size_t room; };
struct Area { std::vector<RoomKnown> rooms; std::vector<Fixed> things; bool started = false, done = false; int next = 0; float percent = 0, at = -1; };
std::map<std::uint32_t, Area> Areas;   // of this game
std::uint64_t Game = 0, LookedAt = 0;
std::uint32_t Here = 0;
bool          Broken = false;          // a call failed: no more until Diablo II starts again
LevelLook     Look;                    // big
PresetList    Presets;
struct { int drawn = 0, loaded = 0, empty = 0, busy = 0, updates = 0; double worst = 0, all = 0; } Last;
std::string   LastWhy = "nothing yet";

auto LayerNumber(D2RL::DataTables::Bank bank, std::uint32_t level) -> std::int32_t {
	D2RL::DataTables::ColumnInfo column {};
	column.structSize = D2RL::DataTables::ColumnInfoSize;
	D2RL::DataTables::RowView row {};
	row.structSize = D2RL::DataTables::RowViewSize;
	if (Tables->getColumnInfo(Ctx, D2RL::DataTables::TableId::LevelDefs, "Layer", &column) != D2RL::DataTables::Result::Success
		|| Tables->getRow(Ctx, bank, D2RL::DataTables::TableId::LevelDefs, level, &row) != D2RL::DataTables::Result::Success) return -1;   // its rows are the levels in order
	D2RL::DataTables::ColumnValue value {};
	value.structSize = D2RL::DataTables::ColumnValueSize;
	value.type = column.type;
	return Tables->readColumn(Ctx, &row, &column, &value) == D2RL::DataTables::Result::Success ? static_cast<std::int32_t>(value.integer) : -1;
}
auto Ms() noexcept -> double {
	LARGE_INTEGER now, per;
	QueryPerformanceCounter(&now);
	QueryPerformanceFrequency(&per);
	return static_cast<double>(now.QuadPart) * 1000.0 / static_cast<double>(per.QuadPart);
}

struct Visit { std::uint8_t bank; std::uint32_t level; void* layer; float limit; bool look; };
void __cdecl OnUnit(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept {
	const auto& v = *static_cast<const Visit*>(user);
	try {
		Area& area = Areas[v.level];
		if (v.look) {
			Look.count = Look.active = 0;
			Look.stop = "ok";
			if (!LookAtLevel(unit, Look, true) || Look.level != v.level) { LastWhy = Look.stop; return; }
			if (!Look.client) { LastWhy = "not the client's copy"; return; }
			if (static_cast<int>(area.rooms.size()) != Look.count) {   // the first look in this game: what the map memory knows
				bool known[MaxRooms] {};
				const int cells = MarkKnown(v.layer, Look, known);
				if (cells < 0) { LastWhy = "the map memory can not be read"; return; }
				area = {};
				for (int i = 0; i < Look.count; ++i) {
					const RoomLook& r = Look.rooms[i];
					area.rooms.push_back({r.x, r.y, static_cast<float>(r.w) * static_cast<float>(r.h), known[i] && !r.active ? 1.0f : 0.0f, false});
				}
			}
			float all = 0, seen = 0;
			for (int i = 0; i < Look.count; ++i) {
				RoomKnown& k = area.rooms[static_cast<std::size_t>(i)];
				k.held = k.held || Look.rooms[i].held;
				if (Look.rooms[i].active) k.seen = std::max(k.seen, Look.rooms[i].drawn < 0 ? 1.0f : Look.rooms[i].drawn);
				all += k.size;
				seen += k.size * k.seen;
			}
			LastWhy = "counting";
			area.percent = all > 0 ? seen / all * 100.0f : 0.0f;
			if (!area.started && !area.done && v.limit < 100 && area.percent >= v.limit) {
				area.started = true;
				area.next = 0;
				area.things.clear();
				area.at = area.percent;
				Last = {};
			}
		}
		if (!area.started || area.done) return;
		const double from = Ms();
		double used = 0;
		int tried = 0;
		while (area.next < static_cast<int>(area.rooms.size()) && (tried == 0 || used < 2.0)) {
			const RoomKnown& k = area.rooms[static_cast<std::size_t>(area.next)];
			Presets.count = 0;
			const Step step = RevealRoom(unit, v.level, v.bank, v.layer, area.next, {k.x, k.y, 0, 0, false, 0, false}, Presets);
			if (step == Step::Failed) {
				Broken = true;
				LastWhy = "a room could not be drawn - off until Diablo II starts again";
				Ctx->LogInfo("Map Reveal: a room could not be drawn. Off until Diablo II starts again.");
				return;
			}
			++(step == Step::Drawn ? Last.drawn : step == Step::Loaded ? Last.loaded : step == Step::Empty ? Last.empty : Last.busy);
			for (int i = 0; i < Presets.count; ++i) area.things.push_back({Presets.all[i].cls, static_cast<float>(Presets.all[i].x), static_cast<float>(Presets.all[i].y), static_cast<std::size_t>(area.next)});
			++area.next;
			++tried;
			used = Ms() - from;
		}
		++Last.updates;
		Last.all += used;
		Last.worst = std::max(Last.worst, used);
		if (area.next >= static_cast<int>(area.rooms.size())) {
			area.done = true;
			area.percent = 100;
			for (auto& k : area.rooms) k.seen = 1;
			LastWhy = "revealed level " + std::to_string(v.level);
			char line[240];
			std::snprintf(line, sizeof(line), "Map Reveal: level %u at %.0f%%: %d rooms were there, %d loaded, drawn and let go, %d without tiles, %d skipped; %d updates, %.1f ms, longest %.1f ms",
				v.level, area.at, Last.drawn, Last.loaded, Last.empty, Last.busy, Last.updates, Last.all, Last.worst);
			Ctx->LogInfo(line);
		}
	} catch (...) {}
}

void __cdecl OnUpdate(const D2RL::PluginContext* c, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	if (!Ready || Broken || (event->flags & D2RL::Threads::ClientUpdateLocalPlayerReady) == 0 || !CfgBool(Sect, "enabled", true) || !MarksOn()) return;
	const std::uint64_t now = NowMs();
	if (Game != event->generation) { Game = event->generation; Areas.clear(); LookedAt = 0; Here = 0; }
	const bool look = now - LookedAt >= 500;
	const auto it = Areas.find(Here);
	if (!look && (it == Areas.end() || !it->second.started || it->second.done)) return;
	if (!GameRunning()) return;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo me {};
	me.structSize = D2RL::Units::UnitInfoSize;
	if (Units->getLocalPlayer(c, &player) != D2RL::Units::Result::Success || Units->getUnitInfo(c, player, &me) != D2RL::Units::Result::Success || me.levelId == 0) return;
	if (look) LookedAt = now;
	Here = me.levelId;
	void* const layer = Layer(LayerNumber(me.bank, me.levelId));
	if (layer == nullptr) { LastWhy = "the map of this area is not on yet (layer " + std::to_string(LayerNumber(me.bank, me.levelId)) + ")"; return; }
	Visit v {static_cast<std::uint8_t>(me.bank), me.levelId, layer, std::clamp(CfgFloat(Sect, "percent", 85), 0.0f, 100.0f), look};
	(void)Units->withNativeUnit(c, player, OnUnit, &v);
}

// ---- console, Options > Extensions -------------------------------------------------------------------------------------------------
void Say(const char* line) noexcept {
	Ctx->LogInfo(line);
	Ctx->WriteConsoleMessage(line);
}
void __cdecl LogNow(const D2RL::PluginContext*, void*) noexcept {
	char line[420];
	const auto it = Areas.find(Here);
	const Area* a = it != Areas.end() ? &it->second : nullptr;
	int whole = 0, part = 0;
	if (a != nullptr) for (const auto& r : a->rooms) { if (r.seen >= 0.999f) ++whole; else if (r.seen > 0) ++part; }
	std::snprintf(line, sizeof(line), "skreveal: %s, %s at %.0f%%; level %u explored %.1f%% (%zu rooms: %d whole, %d in part, %d loaded now), %s, %zu fixed objects; last: %s",
		Status.c_str(), CfgBool(Sect, "enabled", true) ? "on" : "off", CfgFloat(Sect, "percent", 85), Here, a != nullptr ? a->percent : 0.0f, a != nullptr ? a->rooms.size() : 0, whole, part,
		Look.active, a == nullptr ? "not looked at" : a->done ? "revealed" : a->started ? "being revealed" : "not revealed", a != nullptr ? a->things.size() : 0, LastWhy.c_str());
	Say(line);
}
void __cdecl LogThings(const D2RL::PluginContext*, void*) noexcept {   // the fixed objects of the area by class, and how many of them are in rooms not visited yet
	try {
		const auto it = Areas.find(Here);
		std::map<std::uint32_t, std::pair<int, int>> by;
		if (it != Areas.end()) for (const auto& t : it->second.things) { auto& n = by[t.cls]; ++n.first; if (!it->second.rooms[t.room].held) ++n.second; }
		std::string line = "skreveal things: level " + std::to_string(Here) + ", class: count (not visited)";
		for (const auto& [cls, n] : by) line += "; " + std::to_string(cls) + ": " + std::to_string(n.first) + " (" + std::to_string(n.second) + ")";
		Say(line.c_str());
	} catch (...) {}
}
// the host's side: rooms and units, to see that a reveal changes nothing there
struct Host { int rooms = 0, active = 0, kinds[6] {}; std::uint64_t sum = 0; bool client = true; const char* stop = "ok"; };
void __cdecl OnHost(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept {
	static LevelLook look;
	look.count = look.active = 0;
	look.stop = "ok";
	(void)LookAtLevel(unit, look, false);
	auto& h = *static_cast<Host*>(user);
	h.rooms = look.count;
	h.active = look.active;
	h.client = look.client;
	h.stop = look.stop;
}
auto __cdecl OnHostUnit(const D2RL::PluginContext*, const D2RL::Units::UnitInfo* info, void* user) noexcept -> D2RL::Units::Visit {
	auto& h = *static_cast<Host*>(user);
	const auto kind = static_cast<std::uint32_t>(info->identity.type);
	if (kind < 6) ++h.kinds[kind];
	if (kind == 1 || kind == 2 || kind == 4) h.sum += (static_cast<std::uint64_t>(kind) << 60 ^ static_cast<std::uint64_t>(info->identity.id) << 24 ^ info->identity.classId) * 0x9E3779B97F4A7C15ull;
	return D2RL::Units::Visit::Continue;
}
void __cdecl CountHost(const D2RL::PluginContext* c, void*) noexcept {
	Host h;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	if (Units->getLocalPlayer(c, &player) == D2RL::Units::Result::Success) (void)Units->withNativeUnit(c, player, OnHost, &h);
	D2RL::Units::UnitQuery query {};
	query.structSize = D2RL::Units::UnitQuerySize;
	query.classId = D2RL::Units::InvalidUnitId;
	query.owner = query.center = D2RL::InvalidUnitHandle;
	(void)Units->forEachUnit(c, &query, OnHostUnit, &h, nullptr);
	char line[320];
	std::snprintf(line, sizeof(line), "skreveal count (host%s): level has %d rooms, %d loaded (%s); units: %d monsters, %d objects, %d missiles, %d items, %d tiles; sum of monsters, objects and items %016llX",
		h.client ? ", BUT THE CLIENT'S COPY" : "", h.rooms, h.active, h.stop, h.kinds[1], h.kinds[2], h.kinds[3], h.kinds[4], h.kinds[5], static_cast<unsigned long long>(h.sum));
	Say(line);
}
auto SkrevealCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr || !Ready) return D2RL::ConsoleCommandResult::Failed;
	bool ok = false;
	try {
		const std::string args = command->args != nullptr ? std::string(command->args, command->argsLength) : std::string();
		if (args.find("count") != std::string::npos) ok = Threads->runOnGameThread(command->plugin, CountHost, nullptr) == D2RL::Threads::Result::Success;
		else if (args.find("things") != std::string::npos) ok = Threads->runOnUiThread(command->plugin, LogThings, nullptr) == D2RL::Threads::Result::Success;
		else ok = Threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success;
	} catch (...) {}
	return ok ? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("Explore this much of an area and the rest of it appears."),
		N("Explored", Sect, "percent", "85", 0, 100, 5, U::Pct100),
		X("0% = the whole area as soon as you enter it. 100% = never."),
		X("Only the map changes: no monsters or chests come earlier."),
		B("Also show chests, shrines and wells", Sect, "things", "true"),
		X("With the signs and the choices of Map Signs, the whole area."),
		X("What stands there by chance comes when you are nearer."),
	};
}
auto Note() -> const char* { return MarksNote() != nullptr ? MarksNote() : Ready ? nullptr : "Not available with this game or D2RLoader version"; }

}  // namespace

auto MapRevealThings(std::uint32_t level, std::vector<RevealedThing>& out) noexcept -> bool {
	if (!Ready || !CfgBool(Sect, "enabled", true) || !CfgBool(Sect, "things", true)) return false;
	const auto it = Areas.find(level);
	std::uint64_t game = 0;
	if (it == Areas.end() || !it->second.done || !GameNumber(game) || game != Game) return false;
	try {
		for (const auto& t : it->second.things) if (!it->second.rooms[t.room].held) out.push_back({t.cls, t.x, t.y});
	} catch (...) { return false; }
	return true;
}

void MapRevealSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Map Reveal",
		.desc = "Fills in the map of explored areas",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto MapRevealInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (!context->RegisterConsoleCommand("skreveal", SkrevealCommand, "Skorbis: Map Reveal state (how much of the area is explored); skreveal count = rooms and units of the host."))
		context->LogInfo("Map Reveal: console command skreveal could not be registered.");
	if (Threads == nullptr || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceUnregisterCallbackFieldEnd)
		|| context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativeUnitFieldEnd)
		|| context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success) Status = "off: needs D2RLoader 1.4.2 or newer";
	else if (!SkCall::May(context, UnitRoomRva, UnitRoomBytes) || !SkCall::May(context, LoadRva, LoadBytes) || !SkCall::May(context, LetGoRva, LetGoBytes)
		|| !SkCall::May(context, DrawRva, DrawBytes) || !SkCall::LookAt(context, LayerCode, LayerBytes, sizeof(LayerBytes)).same) Status = "off: the game code is different";
	else {
		UnitRoom  = reinterpret_cast<UnitRoomFn>(context->exeBase + UnitRoomRva);
		LoadRoom  = reinterpret_cast<RoomFn>(context->exeBase + LoadRva);
		LetGoRoom = reinterpret_cast<RoomFn>(context->exeBase + LetGoRva);
		DrawRoom  = reinterpret_cast<DrawFn>(context->exeBase + DrawRva);
		D2RL::Threads::ClientUpdateCallbackRegistration reg {};
		reg.structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
		reg.callback   = OnUpdate;
		Status = Threads->registerClientUpdateCallback(context, &reg, &UpdateCb) == D2RL::Threads::Result::Success ? "ready" : "off: update callback refused";
	}
	Ready = Status == "ready";
	context->LogInfo(("Map Reveal: " + Status + " (console skreveal).").c_str());
	return Ready;
}

void MapRevealUnload() noexcept {
	Ready = false;
	if (UpdateCb != D2RL::Threads::InvalidCallbackHandle) (void)Threads->unregisterCallback(Ctx, UpdateCb);
	UpdateCb = D2RL::Threads::InvalidCallbackHandle;
}
