// Skorbis QoL Bundle - Secret Cow Level Waypoint ([cow_waypoint], on at first; the data mod's option of the same name must be on too).
//
// A real waypoint stands in the Secret Cow Level, on a stone plate before the gate of the Cow King's camp, and the portal comes out right there. Clicked once (per
// difficulty) it is yours, and the row "The Secret Cow Level" in Act I of the Waypoint window brings you there from then on.
//
// The number: levels.txt has no waypoint for the Secret Cow Level. The data mod gives it number 39, the first free one (the game uses 0 to 38). The game keeps 112 per
// difficulty in the save, so the save has its usual size, and without this mod no area asks for number 39.
// The place: every part of the Secret Cow Level stands somewhere else in each game, the camp of the Cow King too. When the game has laid out the level and nobody is
// in it yet, our waypoint is written into the list of things that belong to the camp (0x360BF0, the game's own function for it) and that part of the map gets
// the mark "has a waypoint" (0x30000), both as if the map file of the camp had one. The game does the rest: it makes the object when somebody comes near,
// and portals and travels to the Secret Cow Level come out at a waypoint when there is one, else in the middle of the level. The plate is only scenery: one more
// model in the player's own bivouac.json, put there by the data mod. It is there with this module off too, without a use.
// Second way, when the level was there before the module was switched on or the first way did not work: the waypoint is made beside the portal (0x490410,
// the function the game makes portals with), without a plate, the first time a player is in the Secret Cow Level.
// Either way the waypoint is the game's from then on: it sends it to every player, a click sets the bit and opens the window, and it sleeps and wakes with
// its part of the map. When a waypoint is there already (ours, or one of another mod) nothing is made.
// The row: the game's list has nine places per act and Act I is full, so ours is a layout of its own in the place under them. It needs the taller window
// ("Waypoint window" of the data mod). No hook.
//
// Multiplayer: the host makes the waypoint, guests see it at the same place and can click it and get the bit too; the plate they see only with the option of
// the data mod in their own game. The row is only for single player and the host: the SDK reads the bit
// and moves a player only there. Not in the windows for a controller.
#include "qol.h"
#include "game_call.h"
#include "screen_notice.h"
#include "settings_model.h"
#include "timed_states.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/world.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace {

namespace Tab = D2RL::DataTables;
namespace Unt = D2RL::Units;
namespace Wid = D2RL::Widgets;
namespace Wor = D2RL::World;

constexpr const char*   Sect       = "cow_waypoint";
constexpr std::uint32_t Farm       = 39;    // Moo Moo Farm, row of levels.txt
constexpr int           OurNumber  = 39;    // its waypoint number (data mod)
constexpr int           NoNumber   = 255;   // levels.txt: this area has no waypoint (the loader reads the byte as -1)
constexpr int           Unread     = -2;    // not looked at yet, or the table could not be read
constexpr int           CampPreset = 50;    // lvlprest.txt Def: Act 1 - Bivouac, the camp of the Cow King, 16 x 16 tiles
constexpr Wor::Point    CampSpot {42, 4};   // the waypoint in the camp, in steps; the plate in mod.js stands under it. The Cow King is at 41 / 41
constexpr std::uint32_t Stone      = 119;   // objects.txt: WaypointOutsideAct1
constexpr std::uint32_t CowPortal  = 60;    // objects.txt: the permanent red portal
constexpr std::uint32_t OperateFn  = 23;    // what makes an object a waypoint
constexpr std::uint32_t EveryFrames = 10;   // 25 = 1 second
constexpr int           Asleep     = 25;    // subtiles: a player this near = that part of the map is awake

const D2RL::PluginContext*      Ctx    = nullptr;
const D2RL::WorldService*       World  = nullptr;
const D2RL::DataTableService*   Tables = nullptr;
const D2RL::SharedEventService* Events = nullptr;

std::string            NotReady = "Not started";    // empty = the loader and the game code are fine
std::string            NoRow;                       // why there is no row, empty = there is
std::atomic_bool       Failed {false};              // the game did not make the object: nothing more until Diablo II starts again
std::atomic_int        Number {Unread};             // the number in the loaded table
D2RL::Threads::CallbackHandle Frames = D2RL::Threads::InvalidCallbackHandle, Updates = D2RL::Threads::InvalidCallbackHandle;

auto On() noexcept -> bool { return NotReady.empty() && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }
auto Works() noexcept -> bool { return On() && !Failed.load() && Number.load() == OurNumber; }
void Log(const std::string& text) noexcept { Ctx->LogInfo(("Secret Cow Level Waypoint: " + text).c_str()); }

// ---- the game (D2R 3.4.95032), all three only called ----------------------------------------------------------------------------------------
constexpr std::uint64_t MakeUnitRva = 0x490410, UnitRoomRva = 0x34B440, AddPresetRva = 0x360BF0;
constexpr std::uint8_t MakeUnitBytes[] {0x40, 0x55, 0x53, 0x57, 0x48, 0x8D, 0xAC, 0x24, 0x70, 0xFC, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x90,
	0x04, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x9E, 0xAE, 0x53, 0x02, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x85,
	0x80, 0x03, 0x00, 0x00, 0x48, 0x8B, 0x85, 0xD8, 0x03, 0x00, 0x00, 0x45, 0x8B, 0xD0, 0x4C, 0x8B};
constexpr std::uint8_t UnitRoomBytes[] {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9, 0x75, 0x13, 0x88, 0x4C,
	0x24, 0x30, 0x48, 0x8D, 0x4C, 0x24, 0x30, 0xE8, 0x54, 0xA7, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01,
	0xCC, 0x8B, 0x0B, 0x83, 0xE9, 0x02, 0x74, 0x25, 0x83, 0xE9, 0x02, 0x74, 0x20, 0x83, 0xF9, 0x01};
constexpr std::uint8_t AddPresetBytes[] {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41,
	0x8B, 0xF9, 0x41, 0x8B, 0xD8, 0x48, 0x8B, 0xF2, 0xE8, 0xD3, 0xA6, 0x07, 0x00, 0x8B, 0x4C, 0x24,
	0x50, 0x4C, 0x8B, 0xC0, 0x0F, 0x57, 0xC0, 0x0F, 0x11, 0x00, 0x0F, 0x11, 0x40, 0x10, 0x0F, 0x11};
// (type, class, x, y, game, active room, flags, mode, 0, 0) -> unit; x and y in subtiles of the world
using MakeUnitFn = void*(__fastcall*)(std::uint32_t type, std::uint32_t cls, std::int32_t x, std::int32_t y, void* game, void* room, std::uint16_t flags, std::uint32_t mode, std::uint32_t, void*);
using UnitRoomFn = void*(__fastcall*)(const void* unit);
// (table bank, room, type, class, mode, x, y) -> the entry; x and y in steps of the room. It takes the entry from the game's own store and puts it at the front
// of the room's list, nothing else. The game gives it back when it takes the room apart (0x360D66), as every other entry.
using AddPresetFn = void*(__fastcall*)(std::uint32_t bank, void* room, std::uint32_t type, std::uint32_t cls, std::uint32_t mode, std::int32_t x, std::int32_t y);
MakeUnitFn  MakeUnit  = nullptr;
UnitRoomFn  UnitRoom  = nullptr;
AddPresetFn AddPreset = nullptr;
std::string NoCamp;                        // why the waypoint can not stand in the camp, empty = it can

// active room: +0x18 room, +0x80 x y w h in subtiles; room: +0x90 level; level: +0x1C8 the act's levels (+0x110 bit 0 = the client's copy), +0x1F8 id
template <class T> auto At(std::uintptr_t p, std::uintptr_t off) noexcept -> T { return *reinterpret_cast<const T*>(p + off); }

struct Make { Wor::RoomInfo room; std::int32_t x = 0, y = 0; bool called = false, made = false; const char* stop = "the loader did not give the player"; };   // called = the game's function ran
void MakeStone(void* game, const void* unit, Make& job) noexcept {   // no C++ objects in here (__try)
	__try {
		const auto active = reinterpret_cast<std::uintptr_t>(UnitRoom(unit));
		const auto own    = active != 0 ? At<std::uintptr_t>(active, 0x18) : 0;
		const auto level  = own != 0 ? At<std::uintptr_t>(own, 0x90) : 0;
		const auto act    = level != 0 ? At<std::uintptr_t>(level, 0x1C8) : 0;
		if (act == 0) { job.stop = "no room"; return; }
		// everything must be what the loader says, and the host's copy
		if (At<std::uint32_t>(level, 0x1F8) != Farm || (At<std::uint32_t>(act, 0x110) & 1) != 0 || At<std::int32_t>(active, 0x80) != job.room.id.origin.x
			|| At<std::int32_t>(active, 0x84) != job.room.id.origin.y || At<std::uint32_t>(active, 0x88) != job.room.width || At<std::uint32_t>(active, 0x8C) != job.room.height) {
			job.stop = "the room is not the one the loader knows";
			return;
		}
		job.called = true;
		job.made = MakeUnit(2, Stone, job.x, job.y, game, reinterpret_cast<void*>(active), 1, 0, 0, nullptr) != nullptr;
		job.stop = job.made ? "ok" : "the game made none";
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		job.stop = "the game's data can not be read";
	}
}
void __cdecl OnNative(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* unit, void* user) noexcept {
	if (game != nullptr && unit != nullptr) MakeStone(game, unit, *static_cast<Make*>(user));
}

// ---- the place in the camp --------------------------------------------------------------------------------------------------------------------
// game: +0x106 table bank, +0x190 its acts, +0x198 how many; act +0x70 the act's levels. Levels: +0x868 the first; level: +0x00 kind (3 = outdoors), +0x10 its
// first room, +0x1B8 the next level. Room (not the active one): +0x40 what it was made from, +0x48 the next, +0x50 marks, +0x58 its active room, +0x60 x y w h
// in tiles, +0x74 kind (2 = of a map file). Made from: +0x08 map; map: +0x08 row of lvlprest (+0x00 Def), +0x18 x y w h in tiles. 1 tile = 5 steps.
constexpr std::uint32_t HasWaypoint = 0x30000, HandedOut = 0x4000000;   // marks of a room: a waypoint is in its list; its list was made into units already

struct Camp { Wor::RoomInfo room; bool roomed = false, look = false, player = false, called = false, made = false, there = false; std::int32_t x = 0, y = 0; const char* stop = "the loader did not give the player"; };   // look = only the check
bool PlacesKnown = false;                  // the check below was right once; the places are the same as long as Diablo II runs. Host's game thread
// the player's own room must be what the loader says, and must lead to the same acts as the game: then the places above are right
auto SameAsLoader(std::uintptr_t acts, std::uint64_t count, const void* unit, const Wor::RoomInfo& room) noexcept -> bool {
	const auto active = reinterpret_cast<std::uintptr_t>(UnitRoom(unit));
	const auto own    = active != 0 ? At<std::uintptr_t>(active, 0x18) : 0;
	const auto level  = own != 0 ? At<std::uintptr_t>(own, 0x90) : 0;
	if (level == 0 || At<std::uintptr_t>(own, 0x58) != active || At<std::uint32_t>(level, 0x1F8) != room.id.levelId || At<std::int32_t>(own, 0x60) * 5 != room.id.origin.x
		|| At<std::int32_t>(own, 0x64) * 5 != room.id.origin.y || At<std::uint32_t>(own, 0x68) * 5 != room.width || At<std::uint32_t>(own, 0x6C) * 5 != room.height) return false;
	for (std::uint64_t i = 0; i < count; ++i) {
		const auto act = At<std::uintptr_t>(acts, i * 8);
		if (act != 0 && At<std::uintptr_t>(act, 0x70) == At<std::uintptr_t>(level, 0x1C8)) return true;
	}
	return false;
}
void PutInCamp(void* native, const void* unit, Camp& job) noexcept {   // no C++ objects in here (__try)
	__try {
		const auto game  = reinterpret_cast<std::uintptr_t>(native);
		const auto acts  = At<std::uintptr_t>(game, 0x190);
		const auto count = At<std::uint64_t>(game, 0x198);
		if (acts == 0 || count == 0 || count > 16) { job.stop = "no acts"; return; }
		if (job.roomed) {
			job.player  = true;
			PlacesKnown = SameAsLoader(acts, count, unit, job.room);
		}
		if (!PlacesKnown) { job.stop = job.roomed ? "the player's room is not the one the loader knows" : "no player with a room"; return; }   // on the way from another act he has none
		if (job.look) return;
		const auto act    = At<std::uintptr_t>(acts, 0);   // Act I
		const auto levels = act != 0 ? At<std::uintptr_t>(act, 0x70) : 0;
		if (levels == 0 || (At<std::uint32_t>(levels, 0x110) & 1) != 0) { job.stop = "Act I is not there"; return; }   // bit 0 = the client's copy
		auto level = At<std::uintptr_t>(levels, 0x868);
		for (int i = 0; level != 0 && At<std::uint32_t>(level, 0x1F8) != Farm; level = At<std::uintptr_t>(level, 0x1B8)) if (++i > 500) { level = 0; break; }
		if (level == 0 || At<std::uintptr_t>(level, 0x1C8) != levels || At<std::int32_t>(level, 0) != 3) { job.stop = "the Secret Cow Level is not there"; return; }
		std::uintptr_t target = 0;
		std::int32_t   tileX = 0, tileY = 0;
		int            rooms = 0;
		// first look for the camp, and for a waypoint that is there already
		for (auto room = At<std::uintptr_t>(level, 0x10); room != 0; room = At<std::uintptr_t>(room, 0x48)) {
			if (++rooms > 2000 || At<std::uintptr_t>(room, 0x90) != level) { job.stop = "its rooms are not as expected"; return; }
			if ((At<std::uint32_t>(room, 0x50) & HasWaypoint) != 0) { job.there = true; job.stop = "the map has a waypoint already"; return; }
			if (target != 0 || At<std::int32_t>(room, 0x74) != 2) continue;
			const auto from = At<std::uintptr_t>(room, 0x40);
			const auto map  = from != 0 ? At<std::uintptr_t>(from, 0x08) : 0;
			const auto row  = map != 0 ? At<std::uintptr_t>(map, 0x08) : 0;
			if (row == 0 || At<std::int32_t>(row, 0) != CampPreset || At<std::int32_t>(map, 0x20) != 16 || At<std::int32_t>(map, 0x24) != 16) continue;
			tileX = At<std::int32_t>(map, 0x18);
			tileY = At<std::int32_t>(map, 0x1C);
			const auto x = tileX + CampSpot.x / 5 - At<std::int32_t>(room, 0x60), y = tileY + CampSpot.y / 5 - At<std::int32_t>(room, 0x64);
			if (x >= 0 && y >= 0 && x < At<std::int32_t>(room, 0x68) && y < At<std::int32_t>(room, 0x6C)) target = room;
		}
		if (target == 0) { job.stop = "no camp of the Cow King in this map"; return; }
		if (At<std::uintptr_t>(target, 0x58) != 0 || (At<std::uint32_t>(target, 0x50) & HandedOut) != 0) { job.stop = "somebody was in the camp already"; return; }
		job.x = tileX * 5 + CampSpot.x;
		job.y = tileY * 5 + CampSpot.y;
		job.called = true;
		job.made = AddPreset(At<std::uint8_t>(game, 0x106), reinterpret_cast<void*>(target), 2, Stone, 0, job.x - At<std::int32_t>(target, 0x60) * 5, job.y - At<std::int32_t>(target, 0x64) * 5) != nullptr;
		if (!job.made) { job.stop = "the game made no entry"; return; }
		*reinterpret_cast<std::uint32_t*>(target + 0x50) |= HasWaypoint;
		job.stop = "ok";
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		job.stop = "the game's data can not be read";
	}
}
void __cdecl OnNativeCamp(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* unit, void* user) noexcept {
	if (game != nullptr && unit != nullptr) PutInCamp(game, unit, *static_cast<Camp*>(user));
}

// ---- the waypoint of this game: host's game thread; Place is read by the other threads -------------------------------------------------------
struct Spot { std::uint64_t game = 0; std::int32_t x = 0, y = 0; bool ours = false; int made = 0; bool camp = false; };   // camp = the game makes it there by itself
std::mutex PlaceLock;
Spot       Place;                          // game 0 = none yet
// entry = where the first player came in. wait = someone was in the Secret Cow Level before we looked: nobody saw where he came in, so only the portal counts until it is empty
struct { std::uint64_t game = 0; bool entered = false, wait = false; Wor::Point entry {}; int missing = 0, tries = 0, refused = 0; } Host;
std::atomic_bool Fresh {true};             // switched on just now

auto PlaceNow() noexcept -> Spot {
	const std::lock_guard<std::mutex> guard(PlaceLock);
	return Place;
}

auto ReadNumber(Tab::Bank bank) noexcept -> int {
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	if (Tables->getColumnInfo(Ctx, Tab::TableId::Levels, "Waypoint", &column) != Tab::Result::Success
		|| Tables->findRowById(Ctx, bank, Tab::TableId::Levels, Farm, &row) != Tab::Result::Success) return Unread;
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	return Tables->readColumn(Ctx, &row, &column, &value) == Tab::Result::Success ? static_cast<int>(value.integer & 0xFF) : Unread;
}

auto __cdecl OnObject(const D2RL::PluginContext*, const Unt::UnitInfo* info, void* user) noexcept -> Unt::Visit {
	try {
		if (info->levelId == Farm) static_cast<std::vector<Unt::UnitInfo>*>(user)->push_back(*info);
	} catch (...) {
	}
	return Unt::Visit::Continue;
}
auto FarmObjects(std::vector<Unt::UnitInfo>& all) noexcept -> bool {   // of the parts of the map that are awake
	Unt::UnitQuery query {};
	query.structSize = Unt::UnitQuerySize;
	query.kindMask   = Unt::KindObject;
	query.classId    = Unt::InvalidUnitId;
	query.owner      = query.center = D2RL::InvalidUnitHandle;
	return SkStates::Units->forEachUnit(Ctx, &query, OnObject, &all, nullptr) == Unt::Result::Success;
}
// any kind of waypoint, another mod may use another one than we do
auto IsStone(const D2RL::Lifecycle::UnitIdentity& who) noexcept -> bool {
	Wor::ObjectInfo object {};
	object.structSize = Wor::ObjectInfoSize;
	return who.classId == Stone || (World->getObjectInfo(Ctx, SkStates::HandleOf(who), &object) == Wor::Result::Success && object.operateFunction == OperateFn);
}
struct Found { bool stone = false, portal = false; std::int32_t x = 0, y = 0, px = 0, py = 0; };
auto Objects(Found& found) -> bool {
	std::vector<Unt::UnitInfo> all;
	if (!FarmObjects(all)) return false;
	for (const auto& one : all) {
		const auto x = static_cast<std::int32_t>(one.x), y = static_cast<std::int32_t>(one.y);
		if (one.identity.classId == CowPortal) { found.portal = true; found.px = x; found.py = y; }
		else if (IsStone(one.identity)) { found.stone = true; found.x = x; found.y = y; }
	}
	return true;
}
auto __cdecl OnPlayer(const D2RL::PluginContext*, const Unt::PlayerInfo* info, void* user) noexcept -> Unt::Visit {
	try {
		if ((info->flags & Unt::PlayerHasUnit) != 0) static_cast<std::vector<D2RL::UnitHandle>*>(user)->push_back(info->unit);
	} catch (...) {
	}
	return Unt::Visit::Continue;
}

auto Inside(const Wor::RoomInfo& room, const Wor::Point& at, int edge) noexcept -> bool {
	return at.x >= room.id.origin.x + edge && at.y >= room.id.origin.y + edge && at.x < room.id.origin.x + static_cast<std::int32_t>(room.width) - edge
		&& at.y < room.id.origin.y + static_cast<std::int32_t>(room.height) - edge;
}
// The bigger of the two distances
auto Far(const Wor::Point& a, const Wor::Point& b) noexcept -> int { return (std::max)(std::abs(a.x - b.x), std::abs(a.y - b.y)); }

// free ground a few steps beside "from", in the same room: far enough that portal and waypoint can both be clicked
auto FreeSpot(const Wor::RoomInfo& room, const Wor::Point& from, Wor::Point& at) noexcept -> bool {   // never nearer than 5 steps
	static constexpr Wor::Point Sides[] {{-1, 0}, {0, -1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 0}, {0, 1}, {1, 1}};
	for (const int steps : {8, 11, 6}) for (const auto& side : Sides) {
		const Wor::Point want {from.x + side.x * steps, from.y + side.y * steps};
		Wor::Point free {};
		if (!Inside(room, want, 3) || World->findFreeTile(Ctx, Farm, &want, 3, &free) != Wor::Result::Success) continue;
		if (!Inside(room, free, 3) || Far(free, want) > 4 || Far(free, from) < 5) continue;
		at = free;
		return true;
	}
	return false;
}

// Players are there and no waypoint is. The place: beside the portal, else beside the spot where the first one came in; somebody must be in that part of
// the map. Nothing made (nobody there, no free ground, the loader or our own check said no) = the next look tries again.
void MakeOne(const std::vector<D2RL::UnitHandle>& players, const Found& found) {
	const Wor::Point portal {found.px, found.py};
	for (const auto player : players) {
		Make job {};
		job.room.structSize = Wor::RoomInfoSize;
		if (World->getUnitRoom(Ctx, player, &job.room) != Wor::Result::Success || job.room.id.levelId != Farm) continue;
		const bool beside = found.portal && Inside(job.room, portal, 0);
		if (!beside && (Host.wait || !Host.entered || !Inside(job.room, Host.entry, 0))) continue;
		Wor::Point at {};
		if (!FreeSpot(job.room, beside ? portal : Host.entry, at)) {
			if (++Host.tries == 5) Log("no free place beside the portal yet, looking again while someone is there.");
			continue;
		}
		job.x = at.x;
		job.y = at.y;
		const auto asked = SkStates::Units->withNativeUnit(Ctx, player, OnNative, &job);
		if (!job.called) {   // the game's function did not run, so nothing can be there
			if (++Host.refused == 1) Log(std::string("not made yet, trying again: ") + job.stop + " (" + std::to_string(static_cast<unsigned>(asked)) + ").");
			continue;
		}
		Found now {};
		if (!job.made || !Objects(now) || !now.stone) {   // it ran and went wrong: never a second time, it could be a second waypoint
			Failed.store(true);
			Log(std::string("OFF until Diablo II starts again: ") + (!job.made ? job.stop : "the object is not in the game's list") + ".");
			return;
		}
		{
			const std::lock_guard<std::mutex> guard(PlaceLock);
			Place = {Host.game, now.x, now.y, true, Place.game == Host.game ? Place.made + 1 : 1};
		}
		Host.missing = Host.tries = Host.refused = 0;
		Log("made at " + std::to_string(now.x) + ", " + std::to_string(now.y) + (beside ? ", beside the portal at " + std::to_string(found.px) + ", " + std::to_string(found.py)
			: ", beside the way in at " + std::to_string(Host.entry.x) + ", " + std::to_string(Host.entry.y)) + ".");
		return;
	}
}

auto AskCamp(const std::vector<D2RL::UnitHandle>& players, bool look) noexcept -> Camp {
	Camp job {};
	for (const auto player : players) {
		job      = {};
		job.look = look;
		job.room.structSize = Wor::RoomInfoSize;
		job.roomed = World->getUnitRoom(Ctx, player, &job.room) == Wor::Result::Success;
		(void)SkStates::Units->withNativeUnit(Ctx, player, OnNativeCamp, &job);
		if (job.player || job.called || job.there) break;   // this one could tell, the others would say the same
	}
	return job;
}

// The game has laid out a level; portals and players come right after this. Nothing happens for a level that has a waypoint, so also not a second time.
void __cdecl OnLevelMade(const D2RL::PluginContext*, const Wor::LevelGeneratedEvent* event, void*) noexcept {
	try {
		Unt::SessionInfo session {};
		if (event == nullptr || event->structSize < Wor::LevelGeneratedEventSize || event->levelId != Farm || AddPreset == nullptr || Failed.load() || !On()
			|| !SkStates::Hosted(session) || ReadNumber(session.bank) != OurNumber) return;
		std::vector<D2RL::UnitHandle> players;
		(void)SkStates::Units->forEachPlayer(Ctx, OnPlayer, &players, nullptr);
		const Camp job = AskCamp(players, false);
		if (job.called && !job.made) {   // it ran and went wrong: nothing more in this game, it could be a second waypoint
			Failed.store(true);
			Log(std::string("OFF until Diablo II starts again: ") + job.stop + ".");
			return;
		}
		if (!job.made) { Log(std::string("not in the camp of the Cow King: ") + job.stop + (job.there ? "." : ". It will stand beside the portal.")); return; }
		{
			const std::lock_guard<std::mutex> guard(PlaceLock);
			Place = {session.generation, job.x, job.y, true, 1, true};
		}
		Log("stands before the camp of the Cow King, at " + std::to_string(job.x) + ", " + std::to_string(job.y) + ".");
	} catch (...) {
	}
}

// Looks for players in the Secret Cow Level instead of waiting for a way in: portal, waypoint, a cheat and a guest are all the same then.
void __cdecl OnFrame(const D2RL::PluginContext*, const D2RL::Threads::HostFrameEvent*, void*) noexcept {
	try {
		Unt::SessionInfo session {};
		if (Failed.load() || !On() || !SkStates::Hosted(session)) return;
		const bool begin = Fresh.exchange(false) || Host.game != session.generation;
		if (begin) {
			Host      = {};
			Host.game = session.generation;
			Number.store(ReadNumber(session.bank));
		}
		if (Number.load() != OurNumber) return;   // the data mod's option is off, or another mod gave the area a number
		std::vector<D2RL::UnitHandle> everyone;
		(void)SkStates::Units->forEachPlayer(Ctx, OnPlayer, &everyone, nullptr);
		std::vector<D2RL::UnitHandle> players = everyone;
		std::erase_if(players, [](D2RL::UnitHandle one) { Unt::UnitInfo info {}; return !SkStates::Info(one, info) || info.levelId != Farm; });
		if (AddPreset != nullptr && !PlacesKnown) (void)AskCamp(everyone, true);   // so that it is known when somebody comes from another act
		if (players.empty()) {   // the next one who comes shows the way in again
			Host.missing = 0;
			Host.entered = Host.wait = false;
			return;
		}
		if (begin) Host.wait = true;
		if (!Host.entered && !Host.wait) {
			Unt::UnitInfo first {};
			if (!SkStates::Info(players.front(), first)) return;
			Host.entered = true;
			Host.entry   = {static_cast<std::int32_t>(first.x), static_cast<std::int32_t>(first.y)};
		}
		Found found {};
		if (!Objects(found)) return;
		const Spot place = PlaceNow();
		if (found.stone) {
			Host.missing = 0;
			if (place.game == Host.game && place.x == found.x && place.y == found.y) return;
			const std::lock_guard<std::mutex> guard(PlaceLock);
			if (place.game == Host.game && place.camp && Far({found.x, found.y}, {place.x, place.y}) <= 5) { Place.x = found.x; Place.y = found.y; return; }   // the game moved it a step
			Place = {Host.game, found.x, found.y, false, 0};
			Log("there is one already at " + std::to_string(found.x) + ", " + std::to_string(found.y) + ", nothing made.");
			return;
		}
		if (place.game != Host.game) { MakeOne(players, found); return; }
		// Made earlier in this game, or by the game itself in the camp, and not in sight. Asleep because nobody is near: that is fine. Someone stands there and
		// it stays away: the map is a new one
		for (const auto one : players) {
			Unt::UnitInfo info {};
			if (!SkStates::Info(one, info) || Far({static_cast<std::int32_t>(info.x), static_cast<std::int32_t>(info.y)}, {place.x, place.y}) > Asleep) continue;
			if (++Host.missing < 5) return;
			if (Host.missing == 5) Log("it is gone from its place, so it is made again.");
			Host.wait    = false;
			Host.entered = true;
			Host.entry   = {place.x, place.y};
			MakeOne(players, found);
			return;
		}
		Host.missing = 0;
	} catch (...) {
	}
}

// ---- the row in the Waypoint window -----------------------------------------------------------------------------------------------------------
constexpr const char*   Panel[]  = {"WaypointsPanelExpansion", "WaypointsPanelOriginal"};   // 5 acts, 4 acts
constexpr const char*   LocalId  = "CowWaypointRow";
constexpr const char*   Root     = "skorbis-qol-bundle/CowWaypointRow";
// grey, to be clicked, here; each with both names of the level: the game's own, and what it says in orange when terror strikes there ("a non-existent
// level", MooMooFarmGroup). The second one in orange only where it can be clicked: grey and blue say something.
constexpr const char*   Pictures[2][3] = {{"CowRowOff", "CowRowOn", "CowRowHere"}, {"CowRowOffJoke", "CowRowOnJoke", "CowRowHereJoke"}};
constexpr const char*   Target   = "SkorbisQolCowWaypoint";
constexpr const char*   Command  = "Travel";
constexpr Wid::Rect     TenthRow {152, 264 + 9 * 131, 858, 137};   // mod.js waypointWindow: rows 131 apart
constexpr Wid::Rect     Away {-5000, 264 + 9 * 131, 858, 137};       // as in its layout
constexpr std::int32_t  TallHeight = 1713;
enum Row { RowOff, RowOn, RowHere, RowNone };

std::atomic_int            Unlocked {-1};        // of the local player in this game and difficulty; -1 = not known
std::atomic<std::uint64_t> UnlockedGame {0};
std::atomic_bool           Asking {false};
std::atomic<std::uint64_t> AskedAt {0};
bool                       WasOpen = false;      // UI thread, as the next one
std::uint64_t              ClickedAt = 0;
std::mutex                 LastLock;
std::string                LastTravel = "none";

void SetLast(const std::string& text) {
	Log(text + ".");
	const std::lock_guard<std::mutex> guard(LastLock);
	LastTravel = text;
}

void __cdecl AskHost(const D2RL::PluginContext*, void*) noexcept {
	Unt::SessionInfo session {};
	D2RL::UnitHandle me = D2RL::InvalidUnitHandle;
	bool             active = false;
	const bool known = SkStates::Hosted(session) && ReadNumber(session.bank) == OurNumber && SkStates::Units->getLocalPlayer(Ctx, &me) == Unt::Result::Success
		&& World->isWaypointActive(Ctx, me, Farm, &active) == Wor::Result::Success;
	Unlocked.store(known ? (active ? 1 : 0) : -1);
	UnlockedGame.store(known ? session.generation : 0);
	Asking.store(false);
}
void Ask() noexcept {
	const std::uint64_t now = NowMs();
	if (Asking.load() && now - AskedAt.load() < 3000) return;   // the loader throws a call away when its game ends
	Asking.store(true);
	AskedAt.store(now);
	if (Threads->runOnGameThread(Ctx, AskHost, nullptr) != D2RL::Threads::Result::Success) Asking.store(false);
}

struct Widget {   // gives itself back
	Wid::WidgetHandle h = Wid::InvalidHandle;
	Widget() = default;
	Widget(const Widget&) = delete;
	auto operator=(const Widget&) -> Widget& = delete;
	~Widget() { if (h != Wid::InvalidHandle) (void)Widgets->releaseHandle(Ctx, h); }
	auto Find(Wid::WidgetHandle parent, const char* name) noexcept -> bool { return Widgets->findWidget(Ctx, parent, name, &h) == Wid::Result::Success; }
	auto Visible() const noexcept -> bool { Wid::State state {}; return Widgets->getWidgetState(Ctx, h, &state) == Wid::Result::Success && state.visible; }
	void Show(bool shown) const noexcept {
		if (Visible() == shown) return;
		(void)Widgets->setWidgetVisible(Ctx, h, shown);
		(void)Widgets->setWidgetEnabled(Ctx, h, shown);
	}
};

// the row as it must look now; act = the open tab
auto RowNow(std::uint32_t act, std::int32_t height) noexcept -> Row {
	std::uint64_t game = 0;
	if (act != 0 || height < TallHeight - 2 || !Works() || Unlocked.load() < 0 || !GameNumber(game) || UnlockedGame.load() != game) return RowNone;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	Unt::UnitInfo    me {};
	if (SkStates::Units->getLocalPlayer(Ctx, &player) == Unt::Result::Success && SkStates::Info(player, me) && me.levelId == Farm) return RowHere;
	return Unlocked.load() == 1 ? RowOn : RowOff;
}
auto JokeName() noexcept -> bool {
	try {
		return CfgText(Sect, "name", "secret") == "non_existent";
	} catch (...) {
		return false;
	}
}
void SetRow(const char* panelName) noexcept {
	Widget panel, tabs, root;
	if (Widgets->findPanel(Ctx, panelName, &panel.h) != Wid::Result::Success || !panel.Visible() || !root.Find(panel.h, Root)) return;
	std::uint32_t act = 0;
	Wid::Rect     size {}, rect {};
	const bool read = tabs.Find(panel.h, "Tabs") && Widgets->getTabSelection(Ctx, tabs.h, &act) == Wid::Result::Success && Widgets->getWidgetRect(Ctx, panel.h, &size) == Wid::Result::Success;
	const Row  row  = read ? RowNow(act, size.height) : RowNone;
	bool there = false;
	const int name = JokeName() ? 1 : 0;
	for (int n = 0; n < 2; ++n) for (int i = 0; i < RowNone; ++i) {
		Widget one;
		if (!one.Find(root.h, Pictures[n][i])) continue;
		const bool now = i == row && n == name;
		one.Show(now);
		there = there || now;
		// the layout does not know our click target, so it is set here
		if (i == RowOn && now) (void)Widgets->setWidgetEventMessage(Ctx, one.h, Wid::EventKind::Click, Target, Command);
	}
	const Wid::Rect& place = there ? TenthRow : Away;
	if (Widgets->getWidgetRect(Ctx, root.h, &rect) != Wid::Result::Success || rect.x != place.x || rect.y != place.y) (void)Widgets->setWidgetRect(Ctx, root.h, &place);
	root.Show(there);
}
void PutAway(const char* name) noexcept {   // the game shows everything again when it opens the window: for one frame it could be there in every act
	Widget panel, root;
	if (Widgets->findPanel(Ctx, name, &panel.h) == Wid::Result::Success && root.Find(panel.h, Root)) {
		(void)Widgets->setWidgetRect(Ctx, root.h, &Away);
		root.Show(false);
	}
}
void __cdecl PutAllAway(const D2RL::PluginContext*, void*) noexcept {   // switched off, also with the window open
	if (On()) return;
	for (const char* name : Panel) PutAway(name);
	WasOpen = false;
}
void __cdecl OnUpdate(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	D2RL::Panels::UiState ui {};
	ui.structSize = D2RL::Panels::UiStateSize;
	const bool open = event != nullptr && (event->flags & D2RL::Threads::ClientUpdateLocalPlayerReady) != 0 && Panels->getUiState(Ctx, &ui) == D2RL::Panels::Result::Success
		&& (ui.openStockPanels >> static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Waypoints) & 1) != 0;
	if (open && (!WasOpen || NowMs() - AskedAt.load() > 400)) Ask();   // a click on a waypoint opens the window and sets the bit
	if (!open && WasOpen) for (const char* name : Panel) PutAway(name);
	WasOpen = open;
	if (open) for (const char* name : Panel) SetRow(name);
}

// ---- the way there -------------------------------------------------------------------------------------------------------------------------------
std::mutex  SayLock;
std::string Said;
void __cdecl SayOnUi(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::string text;
		{
			const std::lock_guard<std::mutex> guard(SayLock);
			text.swap(Said);
		}
		if (text.empty()) return;
		if (SkNotice::Show(text)) {
			const std::lock_guard<std::mutex> guard(SkNotice::Lock);
			SkNotice::Shown.anchored = false;   // at the top, not at the Identify button
		} else Ctx->WriteConsoleMessage(text.c_str());
	} catch (...) {
	}
}
void Refuse(const char* player, const std::string& log) {
	SetLast("no travel: " + log);
	{
		const std::lock_guard<std::mutex> guard(SayLock);
		Said = player;
	}
	(void)Threads->runOnUiThread(Ctx, SayOnUi, nullptr);
}

auto __cdecl OnNear(const D2RL::PluginContext*, const Unt::UnitInfo* info, void* user) noexcept -> Unt::Visit {
	try {
		static_cast<std::vector<D2RL::Lifecycle::UnitIdentity>*>(user)->push_back(info->identity);
	} catch (...) {
	}
	return Unt::Visit::Continue;
}
// as the game asks for its own rows: a waypoint in reach
auto AtWaypoint(D2RL::UnitHandle me) -> bool {
	std::vector<D2RL::Lifecycle::UnitIdentity> near_;
	Unt::UnitQuery query {};
	query.structSize = Unt::UnitQuerySize;
	query.kindMask   = Unt::KindObject;
	query.classId    = Unt::InvalidUnitId;
	query.owner      = D2RL::InvalidUnitHandle;
	query.center     = me;
	query.radius     = 50;
	(void)SkStates::Units->forEachUnit(Ctx, &query, OnNear, &near_, nullptr);
	return std::any_of(near_.begin(), near_.end(), [](const auto& who) {
		return IsStone(who);
	});
}
// The cow portal stands over the waypoint: somebody who comes out inside it can not click it, his own character is in front. So a few steps aside.
void StepAside(D2RL::UnitHandle me) {
	Unt::UnitInfo info {};
	Found         found {};
	Wor::RoomInfo room {};
	Wor::Point    at {};
	room.structSize = Wor::RoomInfoSize;
	if (!SkStates::Info(me, info) || info.levelId != Farm || !Objects(found) || !found.portal) return;
	const Wor::Point portal {found.px, found.py};
	if (Far({static_cast<std::int32_t>(info.x), static_cast<std::int32_t>(info.y)}, portal) >= 5) return;
	if (World->getUnitRoom(Ctx, me, &room) != Wor::Result::Success || !FreeSpot(room, portal, at)) return;
	(void)World->movePlayerToLevel(Ctx, me, Farm, &at);   // did not work = he stands where the game put him
}
void __cdecl Travel(const D2RL::PluginContext*, void*) noexcept {
	try {
		Unt::SessionInfo session {};
		Unt::UnitInfo    info {};
		D2RL::UnitHandle me = D2RL::InvalidUnitHandle;
		bool             active = false;
		if (!Works() || !SkStates::Hosted(session) || SkStates::Units->getLocalPlayer(Ctx, &me) != Unt::Result::Success || !SkStates::Info(me, info)) return;
		if (info.levelId == Farm) return;
		if (World->isWaypointActive(Ctx, me, Farm, &active) != Wor::Result::Success || !active) { Refuse("You have not found the waypoint of the Secret Cow Level yet.", "the bit is not set"); return; }
		if (!AtWaypoint(me)) { Refuse("Stand closer to a waypoint.", "no waypoint within reach"); return; }
		const auto done = World->movePlayerToLevel(Ctx, me, Farm, nullptr);
		if (done != Wor::Result::Success) { Refuse("The way to the Secret Cow Level did not work.", "movePlayerToLevel says " + std::to_string(static_cast<unsigned>(done))); return; }
		const auto from = info.levelId;
		StepAside(me);
		SetLast("travelled from area " + std::to_string(from) + (SkStates::Info(me, info) ? " to area " + std::to_string(info.levelId) + ", " + std::to_string(info.x) + ", " + std::to_string(info.y) : std::string()));
	} catch (...) {
	}
}
auto __cdecl OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr || std::strcmp(event->target, Target) != 0)
		return D2RL::SharedEvents::UiMessageAction::Continue;
	const std::uint64_t now = NowMs();
	if (std::strcmp(event->command, Command) == 0 && Works() && now - ClickedAt > 1000) {   // a double click is one way
		ClickedAt = now;
		(void)Panels->closeStockPanel(Ctx, D2RL::Panels::StockPanel::Waypoints);
		(void)Threads->runOnGameThread(Ctx, Travel, nullptr);
	}
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

// ---- console skcow ---------------------------------------------------------------------------------------------------------------------------------
void Say(const std::string& line) noexcept {
	Ctx->LogInfo(line.c_str());
	Ctx->WriteConsoleMessage(line.c_str());
}
void __cdecl Tell(const D2RL::PluginContext*, void*) noexcept {
	try {
		Unt::SessionInfo session {};
		D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
		Unt::UnitInfo    me {};
		bool             active = false;
		if (!SkStates::Hosted(session) || SkStates::Units->getLocalPlayer(Ctx, &player) != Unt::Result::Success || !SkStates::Info(player, me)) { Say("skcow: not the host of a game"); return; }
		const auto asked = World->isWaypointActive(Ctx, player, Farm, &active);
		Say("skcow: levels.txt number " + std::to_string(ReadNumber(session.bank)) + ", yours in difficulty " + std::to_string(session.difficulty) + ": "
			+ (asked == Wor::Result::Success ? active ? "yes" : "no" : "not known (" + std::to_string(static_cast<unsigned>(asked)) + ")") + "; you: area " + std::to_string(me.levelId) + ", "
			+ std::to_string(me.x) + ", " + std::to_string(me.y));
		std::vector<Unt::UnitInfo> all;
		(void)FarmObjects(all);
		int stones = 0;
		for (const auto& one : all) {
			const bool stone = IsStone(one.identity);
			if (!stone && one.identity.classId != CowPortal) continue;
			if (stone) ++stones;
			Say(std::string("skcow: ") + (stone ? "waypoint (class " + std::to_string(one.identity.classId) + ")" : std::string("portal")) + " #" + std::to_string(one.identity.id) + " at " + std::to_string(one.x) + ", " + std::to_string(one.y) + ", mode " + std::to_string(one.mode));
		}
		Say("skcow: " + std::to_string(stones) + " waypoints of the Secret Cow Level are awake" + (stones > 1 ? " - TOO MANY" : ""));
	} catch (...) {
	}
}
auto SkcowCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	try {
		Say(CowWaypointStatus());
		const std::lock_guard<std::mutex> guard(LastLock);
		Say("skcow: last travel: " + LastTravel);
	} catch (...) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	if (NotReady.empty() && Threads->runOnGameThread(Ctx, Tell, nullptr) != D2RL::Threads::Result::Success) Say("skcow: not the host of a game");
	return D2RL::ConsoleCommandResult::Handled;
}

// ---- on and off ------------------------------------------------------------------------------------------------------------------------------------
void Listen(bool on, bool unload = false) noexcept {
	if (on && Frames == D2RL::Threads::InvalidCallbackHandle) {
		Fresh.store(true);
		D2RL::Threads::HostFrameCallbackRegistration frame {};
		frame.structSize  = D2RL::Threads::HostFrameCallbackRegistrationSize;
		frame.everyFrames = EveryFrames;
		frame.callback    = OnFrame;
		if (Threads->registerHostFrameCallback(Ctx, &frame, &Frames) != D2RL::Threads::Result::Success) { Frames = D2RL::Threads::InvalidCallbackHandle; Log("off, the loader did not take its host callback."); }
	}
	if (on && NoRow.empty() && Updates == D2RL::Threads::InvalidCallbackHandle) {
		D2RL::Threads::ClientUpdateCallbackRegistration update {};
		update.structSize    = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
		update.minIntervalMs = 30;
		update.callback      = OnUpdate;
		if (Threads->registerClientUpdateCallback(Ctx, &update, &Updates) != D2RL::Threads::Result::Success) { Updates = D2RL::Threads::InvalidCallbackHandle; Log("no row, the loader did not take its screen callback."); }
	}
	if (on) return;
	if (Frames != D2RL::Threads::InvalidCallbackHandle) (void)Threads->unregisterCallback(Ctx, Frames);
	if (Updates != D2RL::Threads::InvalidCallbackHandle) (void)Threads->unregisterCallback(Ctx, Updates);
	if (Updates != D2RL::Threads::InvalidCallbackHandle && !unload) (void)Threads->runOnUiThread(Ctx, PutAllAway, nullptr);
	Frames = Updates = D2RL::Threads::InvalidCallbackHandle;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("A waypoint in the Secret Cow Level, where the portal ends."),
		X("Click it once per difficulty, then \"The Secret Cow Level\" in"),
		X("Act I of the Waypoint window brings you there. More than"),
		X("comfort: it makes the game easier. Careful: it stands"),
		X("at the gate of the Cow King's camp."),
		E("Name of the row", Sect, "name", "secret", {{"secret", "The Secret Cow Level"}, {"non_existent", "A Non-existent Level"}}),
		X("Needs \"Secret Cow Level Waypoint\" + \"Waypoint window\" of"),
		X("this bundle in D2RMM too, then Install Mods. In multiplayer"),
		X("the host needs it; the row is only for the host."),
		X("Off counts from the next game on."),
	};
}
auto Note() -> const char* {
	if (!NotReady.empty()) return NotReady.c_str();
	if (Failed.load()) return "Off: the game did not make the waypoint";
	if (!On()) return nullptr;
	if (Number.load() == Unread) Number.store(ReadNumber(Tab::Bank::Rotw));   // before the first game
	const int number = Number.load();
	return number == NoNumber ? "Off: its option in D2RMM is off" : number != Unread && number != OurNumber ? "Off: another mod changed the Secret Cow Level" : nullptr;
}

// The camp needs one function and one notice more than the rest: without them the waypoint stands beside the portal.
auto WhyNoCamp() -> std::string {
	if (!D2RL::HasWorldServiceField(World, D2RL::WorldServiceRegisterLevelGeneratedListenerFieldEnd)) return "this D2RLoader does not tell when a level is made";
	if (!SkCall::May(Ctx, AddPresetRva, AddPresetBytes)) return SkCall::Reason(Ctx, AddPresetRva, AddPresetBytes, sizeof(AddPresetBytes));
	Wor::LevelGeneratedListenerRegistration made {};
	made.structSize = Wor::LevelGeneratedListenerRegistrationSize;
	made.callback   = OnLevelMade;
	Wor::ListenerHandle handle {};
	if (World->registerLevelGeneratedListener(Ctx, &made, &handle) != Wor::Result::Success) return "the loader did not take its notice";
	AddPreset = reinterpret_cast<AddPresetFn>(Ctx->exeBase + AddPresetRva);
	return {};
}

auto WhyNoRow() -> const char* {
	if (Widgets == nullptr || !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceGetTabSelectionFieldEnd) || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceCloseStockPanelFieldEnd)
		|| Ctx->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)) return "this D2RLoader lacks a service it needs";
	D2RL::Panels::ChildLayoutRegistration child {};
	child.structSize = D2RL::Panels::ChildLayoutRegistrationSize;
	child.flags      = D2RL::Panels::ChildLayoutFlags::KeyboardMouseOnly;
	child.stockPanel = D2RL::Panels::StockPanel::Waypoints;
	child.localId    = LocalId;
	D2RL::Panels::ChildLayoutHandle handle = D2RL::Panels::InvalidChildLayoutHandle;
	if (Panels->registerChildLayout(Ctx, &child, &handle) != D2RL::Panels::Result::Success) return "the loader did not take its layout";
	D2RL::SharedEvents::UiMessageListener clicks {};
	clicks.structSize = D2RL::SharedEvents::UiMessageListenerSize;
	clicks.callback   = OnUiMessage;
	D2RL::SharedEvents::ListenerHandle clickHandle = D2RL::SharedEvents::InvalidHandle;
	return Events->registerUiMessageListener(Ctx, &clicks, &clickHandle) == D2RL::SharedEvents::Result::Success ? "" : "the loader did not take its listener";
}

}  // namespace

void CowWaypointSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Secret Cow Level",
		.desc = "A waypoint in the Secret Cow Level",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto CowWaypointInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	try {
		if (!SkStates::Init(context) || !D2RL::HasUnitServiceField(SkStates::Units, D2RL::UnitServiceWithNativeUnitFieldEnd) || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceUnregisterCallbackFieldEnd)
			|| context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
			|| context->QueryService(&World) != D2RL::ServiceQueryResult::Success || !D2RL::HasWorldServiceField(World, D2RL::WorldServiceActivateWaypointFieldEnd)) NotReady = "Needs D2RLoader 1.4.2 or newer";
		else if (!SkCall::May(context, MakeUnitRva, MakeUnitBytes)) NotReady = SkCall::Reason(context, MakeUnitRva, MakeUnitBytes, sizeof(MakeUnitBytes));
		else if (!SkCall::May(context, UnitRoomRva, UnitRoomBytes)) NotReady = SkCall::Reason(context, UnitRoomRva, UnitRoomBytes, sizeof(UnitRoomBytes));
		else NotReady.clear();
		if (!context->RegisterConsoleCommand("skcow", SkcowCommand, "Skorbis: Secret Cow Level Waypoint: the object, your bit in this difficulty, the last travel.")) Log("console command skcow could not be registered.");
		if (!NotReady.empty()) return false;
		MakeUnit = reinterpret_cast<MakeUnitFn>(context->exeBase + MakeUnitRva);
		UnitRoom = reinterpret_cast<UnitRoomFn>(context->exeBase + UnitRoomRva);
		NoCamp   = WhyNoCamp();
		if (!NoCamp.empty()) Log("stands beside the portal, not in the camp of the Cow King: " + NoCamp + ".");
		NoRow    = WhyNoRow();   // layouts can only be registered now, so also while it is off; the data mod always has this one
	} catch (...) {
		return false;
	}
	CowWaypointRefresh();
	return true;
}

void CowWaypointRefresh() noexcept {
	if (NotReady.empty()) Listen(On());
}

void CowWaypointUnload() noexcept {
	if (!NotReady.empty()) return;
	Listen(false, true);
	try { NotReady = "Not started"; } catch (...) {}
}

auto CowWaypointStatus() -> std::string {
	const std::string name = "Secret Cow Level Waypoint: ";
	if (!NotReady.empty()) return name + "off - " + NotReady;
	if (!On()) return name + "off";
	if (Failed.load()) return name + "off - the game did not make the waypoint (see the log)";
	const int number = Number.load();
	if (number == NoNumber) return name + "off - the option \"Secret Cow Level Waypoint\" of the data mod is off (D2RMM, then Install Mods)";
	if (number != Unread && number != OurNumber) return name + "off - another mod gave the Secret Cow Level the waypoint number " + std::to_string(number);
	std::string text = name + "on";
	std::uint64_t game = 0;
	if (const Spot place = PlaceNow(); place.game != 0 && GameNumber(game) && place.game == game)
		text += std::string(place.camp ? ", before the camp of the Cow King" : place.ours ? ", made " + std::to_string(place.made) + " time(s) in this game" : ", there already") + " at " + std::to_string(place.x) + ", " + std::to_string(place.y);
	else text += ", none in this game yet";
	if (!NoCamp.empty()) text += "; only beside the portal: " + NoCamp;
	return text + (NoRow.empty() ? "" : "; no row in the window: " + NoRow);
}

auto CowWaypointPlace(std::uint32_t level, float& x, float& y) noexcept -> bool {
	std::uint64_t game = 0;
	if (level != Farm || !GameNumber(game)) return false;
	const Spot place = PlaceNow();
	if (place.game != game) return false;
	x = static_cast<float>(place.x);
	y = static_cast<float>(place.y);
	return true;
}
