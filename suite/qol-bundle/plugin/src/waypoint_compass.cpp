// Skorbis QoL Bundle - module "Waypoint Compass" ([waypoint_compass]).
//
// A small compass at the map: its golden point shows the way to the nearest waypoint of the area, also to one that is not found yet.
// With a small map (the game's own or the one of the Skorbis UI Bundle) it stands beside that map, toward the middle of the screen (compass_place.h), else (big map, only the text, no map) at
// the top right of the screen. The map text of the UI Bundle makes room for it there (MapTextRoom); without that bundle it stands left of the text.
//
// From "Waypoint Compass" 0.6.12 by adhdandy (github.com/adhdandy/d2rl-waypoint-compass, MIT, licenses/LICENSE-adhdandy-waypoint-compass.txt): the
// picture, and the way to find the waypoint: all rooms of the level and the objects the level has from the start (their places in the game's
// data are the ones of his plugin). OURS: everything else. The SDK gives the player, the object table and the drawing; it knows only the
// objects in the rooms near the player, so the list of the level is read from the game (no hook, one function called, byte-checked).
//
// Free screen: drawn above the map. A window, menu or dialog open: below the game's UI, so it covers the compass.
// Console "skcompass".

#include "qol.h"
#include "compass_place.h"
#include "game_call.h"
#include "overlay_draw.h"
#include "settings_model.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace {

const char* const Sect = "waypoint_compass";

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
const D2RL::UnitService*      Units   = nullptr;
const D2RL::DataTableService* Tables  = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;
D2RL::Overlay::ListenerHandle BelowCb = D2RL::Overlay::InvalidListenerHandle, AboveCb = D2RL::Overlay::InvalidListenerHandle;
bool        Ready  = false;
std::string Status = "not started";

// ---- settings (UI thread) ----------------------------------------------------------------------------------------------------
struct Settings {
	bool   enabled = true, always = false, dim = true, text = false;
	bool   bottom = false;   // level with the bottom of the small map, else with its top
	float  size = 64, x = 0, y = 0;
	SkModel::Colour textCol;
} Cfg;
const char* const TextDefault = "199,179,119";
std::uint32_t CfgGen = 0xFFFFFFFF;
void ReadSettings() {
	if (CfgGen == CfgGeneration()) return;
	CfgGen = CfgGeneration();
	Cfg.enabled = CfgBool(Sect, "enabled", true) && MarksOn();
	Cfg.always  = CfgText(Sect, "show", "map") == "always";
	Cfg.dim     = CfgText(Sect, "no_waypoint", "dim") != "hide";
	Cfg.text    = CfgBool(Sect, "text", false);
	Cfg.textCol = SkModel::RgbOr(CfgText(Sect, "text_color", TextDefault), TextDefault);
	const std::string c = CfgText(Sect, "corner", "top_right");
	Cfg.bottom  = c == "bottom_left" || c == "bottom_right";   // left or right: the side of the map decides
	Cfg.size    = std::clamp(CfgFloat(Sect, "size", 64), 32.0f, 256.0f);
	Cfg.x       = std::clamp(CfgFloat(Sect, "move_x", 0), -2000.0f, 2000.0f);
	Cfg.y       = std::clamp(CfgFloat(Sect, "move_y", 0), -2000.0f, 2000.0f);
}

// ---- the waypoints of the level (D2R 3.4.95032) --------------------------------------------------------------------------------
constexpr std::uint64_t UnitRoomRva = 0x34B440;   // (unit) -> its active room; only called
constexpr std::uint8_t  UnitRoomBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9, 0x75, 0x13, 0x88, 0x4C,
	0x24, 0x30, 0x48, 0x8D, 0x4C, 0x24, 0x30, 0xE8, 0x54, 0xA7, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01};
using UnitRoomFn = void*(__fastcall*)(const void* unit);
UnitRoomFn UnitRoom = nullptr;
// active room +0x18 -> room; room: +0x48 next, +0x60 x, y, width, height in tiles, +0x90 level, +0x98 first preset; level: +0x10 first room;
// preset: +0x04 class, +0x08 x, +0x10 next, +0x20 unit type (2 = object), +0x24 y, in subtiles from the room's corner
constexpr int MaxRooms = 1024, MaxPresets = 16384, MaxFound = 512, Subtiles = 5;
struct Preset { std::uint32_t cls; std::int32_t x, y; };
struct Presets { int rooms = 0, count = 0; std::array<Preset, MaxFound> all {}; const char* stop = "ok"; };
template <class T> auto At(std::uintptr_t p, std::uintptr_t off) noexcept -> T { return *reinterpret_cast<const T*>(p + off); }

// every object the level has from the start, each class only as far as "wanted" says; no C++ objects in here (__try)
auto ReadLevel(const void* unit, const std::uint8_t* wanted, std::uint32_t classes, Presets& out) noexcept -> bool {
	__try {
		const auto active = reinterpret_cast<std::uintptr_t>(UnitRoom(unit));
		if (active == 0) { out.stop = "no room"; return false; }
		const auto own = At<std::uintptr_t>(active, 0x18);
		const auto level = own != 0 ? At<std::uintptr_t>(own, 0x90) : 0;
		if (level == 0) { out.stop = "no level"; return false; }
		int presets = 0;
		for (auto room = At<std::uintptr_t>(level, 0x10); room != 0; room = At<std::uintptr_t>(room, 0x48)) {
			if (++out.rooms > MaxRooms || At<std::uintptr_t>(room, 0x90) != level) { out.stop = "rooms do not fit"; return false; }
			const int x = At<std::int32_t>(room, 0x60), y = At<std::int32_t>(room, 0x64), w = At<std::int32_t>(room, 0x68), h = At<std::int32_t>(room, 0x6C);
			if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > 13107 - w || y > 13107 - h) { out.stop = "room without a place"; return false; }
			for (auto p = At<std::uintptr_t>(room, 0x98); p != 0; p = At<std::uintptr_t>(p, 0x10)) {
				if (++presets > MaxPresets) { out.stop = "too many objects"; return false; }
				const auto cls = At<std::uint32_t>(p, 0x04);
				const int px = At<std::int32_t>(p, 0x08), py = At<std::int32_t>(p, 0x24);
				if (At<std::uint32_t>(p, 0x20) != 2 || cls >= classes || wanted[cls] == 0 || px < 0 || py < 0 || px >= w * Subtiles || py >= h * Subtiles) continue;
				if (out.count < MaxFound) out.all[static_cast<std::size_t>(out.count++)] = {cls, x * Subtiles + px, y * Subtiles + py};
			}
		}
		return out.rooms > 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		out.stop = "the game's data can not be read";
		return false;
	}
}

// Objects rows that are waypoints (OperateFn 23), asked for once per data bank
constexpr std::uint32_t Classes = 2048;
std::array<std::uint8_t, Classes> IsWaypoint {};
int WaypointKinds = 0;
D2RL::DataTables::Bank KindsOf {};
void FindKinds(D2RL::DataTables::Bank bank) {
	if (WaypointKinds > 0 && KindsOf == bank) return;
	KindsOf = bank;
	WaypointKinds = 0;
	IsWaypoint.fill(0);
	D2RL::DataTables::ColumnInfo column {};
	column.structSize = D2RL::DataTables::ColumnInfoSize;
	if (Tables->getColumnInfo(Ctx, D2RL::DataTables::TableId::Objects, "OperateFn", &column) != D2RL::DataTables::Result::Success) return;
	for (std::uint32_t id = 0; id < Classes; ++id) {
		D2RL::DataTables::RowView row {};
		row.structSize = D2RL::DataTables::RowViewSize;
		if (Tables->findRowById(Ctx, bank, D2RL::DataTables::TableId::Objects, id, &row) != D2RL::DataTables::Result::Success) break;
		D2RL::DataTables::ColumnValue value {};
		value.structSize = D2RL::DataTables::ColumnValueSize;
		value.type = column.type;
		if (Tables->readColumn(Ctx, &row, &column, &value) == D2RL::DataTables::Result::Success && value.integer == 23) { IsWaypoint[id] = 1; ++WaypointKinds; }
	}
}

struct Point { float x = 0, y = 0; };
// what a look at the level found (game thread, with a joined game the UI thread) -> UI thread
struct Found { bool ok = false; std::uint32_t level = 0; std::uint64_t game = 0; std::vector<Point> points; std::string how; int rooms = 0; };
std::mutex FoundLock;
Found      Last;
std::atomic_bool Looking {false};
std::atomic<std::uint32_t> AskLevel {0};
std::atomic<std::uint64_t> AskGame {0};
std::uint32_t Looks = 0;

struct Visit { Found* found; const char* side; };
void __cdecl OnUnit(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept {
	auto& v = *static_cast<Visit*>(user);
	static Presets list;   // big; one look at a time (Looking)
	list.rooms = list.count = 0;
	list.stop = "ok";
	v.found->ok = ReadLevel(unit, IsWaypoint.data(), Classes, list);
	v.found->rooms = list.rooms;
	try {
		v.found->how = std::string(v.side) + ": " + list.stop;
		for (int i = 0; i < list.count; ++i) v.found->points.push_back({static_cast<float>(list.all[static_cast<std::size_t>(i)].x), static_cast<float>(list.all[static_cast<std::size_t>(i)].y)});
	} catch (...) { v.found->ok = false; }
}
void Look(const char* side) noexcept {
	try {
		Found f;
		f.level = AskLevel.load();
		f.game  = AskGame.load();
		f.how   = std::string(side) + ": no player";
		D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
		D2RL::Units::UnitInfo me {};
		me.structSize = D2RL::Units::UnitInfoSize;
		if (Units->getLocalPlayer(Ctx, &player) == D2RL::Units::Result::Success && Units->getUnitInfo(Ctx, player, &me) == D2RL::Units::Result::Success && me.levelId == f.level) {
			Visit v {&f, side};
			if (Units->withNativeUnit(Ctx, player, OnUnit, &v) != D2RL::Units::Result::Success) f.ok = false;
		}
		const std::lock_guard<std::mutex> hold(FoundLock);
		Last = std::move(f);
	} catch (...) {}
	Looking.store(false);
}
void __cdecl LookGame(const D2RL::PluginContext*, void*) noexcept { Look("host"); }

// ---- state (UI thread) -> the two drawings (render thread) ---------------------------------------------------------------------
struct Show { std::uint64_t at = 0; bool above = false, text = false; float l = 0, t = 0, size = 0, angle = 0, px = 1; bool dim = false; SkModel::Colour textCol; bool textRight = false; } Shown;
std::mutex Lock;
std::atomic<float> ScreenW {0}, ScreenH {0};
float Room = 0;
std::atomic_bool   Queued {false};
std::uint64_t LookedAt = 0, TurnedAt = 0, CoveredAt = 0;
std::uint32_t DoneLevel = 0;
std::uint64_t DoneGame = 0;
float Angle = 0;
bool  Covered = false, HasPoint = false;
std::string CoverWhy = "free";
float Distance = -1;

auto __cdecl OnPanel(const D2RL::PluginContext* c, const D2RL::Widgets::WidgetInfo* info, void* user) noexcept -> D2RL::Widgets::Visit {
	// the HUD and what is always there; every other panel on the screen counts as a window (the same lists as Map Signs of the QoL Bundle)
	static const char* const Free[] = {"HUDPanel", "HUDWarnings", "HUDMonsterHealth", "HUDLevelNames", "HUDMessagePanel", "HireablesPanel", "MiniMenuPanel",
		"skorbis-ui-bundle/MiniViews", "skorbis-ui-bundle/BuffHud", "AutoMap", "PanelBordersPanel", "FocusManager", "TooltipsPanel", "InGameMoviePlayerPanel", "ConsolePanel",
		"ShowItemsPanel", "CandidateListPanel"};
	const std::string_view name = info->name;
	if (std::any_of(std::begin(Free), std::end(Free), [&](const char* f) { return name == f; })) return D2RL::Widgets::Visit::Continue;
	D2RL::Widgets::State st {};
	if (info->widget == D2RL::Widgets::InvalidHandle || Widgets->getWidgetState(c, info->widget, &st) != D2RL::Widgets::Result::Success || !st.visible) return D2RL::Widgets::Visit::Continue;
	try { *static_cast<std::string*>(user) = "panel " + std::string(name); } catch (...) {}
	return D2RL::Widgets::Visit::Stop;
}
auto LookAtScreen(const D2RL::PluginContext* c, const D2RL::Panels::UiState& ui, std::uint64_t now) -> bool {
	if ((ui.flags & ~D2RL::Panels::UiControllerInput) != 0) { CoverWhy = "menu, talk or chat"; CoveredAt = 0; return true; }
	if ((ui.openStockPanels & ~(1ull << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Automap))) != 0) { CoverWhy = "window"; CoveredAt = 0; return true; }
	if (CoveredAt != 0 && now - CoveredAt < 60) return Covered;   // the panels of plugins and dialogs
	CoveredAt = now;
	std::string why;
	std::uint32_t count = 0;
	(void)Widgets->forEachChildWidget(c, D2RL::Widgets::InvalidHandle, OnPanel, &why, &count);
	CoverWhy = why.empty() ? "free" : why;
	return !why.empty();
}

// the left edge of the game's own map text at the top right, 0 = there is none
auto TextLeft(const D2RL::PluginContext* c) -> float {
	namespace W = D2RL::Widgets;
	W::WidgetHandle panel = W::InvalidHandle, text = W::InvalidHandle;
	W::State st {};
	W::LayoutRect box {};
	box.structSize = W::LayoutRectSize;
	W::Point at {}, out {};
	if (Widgets->findPanel(c, "HUDWarnings", &panel) != W::Result::Success || Widgets->findWidget(c, panel, "InfoText", &text) != W::Result::Success
		|| Widgets->getWidgetState(c, text, &st) != W::Result::Success || !st.visible || Widgets->getWidgetLayoutRect(c, text, &box) != W::Result::Success || box.width < 2) return 0;
	at = {box.x, box.y};
	return Widgets->uiToOverlayPoint(c, &at, &out) == W::Result::Success ? out.x : 0.0f;
}

// the map text that is on the screen now, in window pixels: the game's own box, the two of the UI Bundle, the Terror Zone lines (they can stand beside the map)
auto MapTexts(const D2RL::PluginContext* c) -> std::vector<SkCompass::Rect> {
	namespace W = D2RL::Widgets;
	std::vector<SkCompass::Rect> out;
	W::WidgetHandle panel = W::InvalidHandle;
	if (Widgets->findPanel(c, "HUDWarnings", &panel) != W::Result::Success) return out;
	const auto seen = [&](const char* name, W::WidgetHandle& handle) {
		W::State st {};
		return Widgets->findWidget(c, panel, name, &handle) == W::Result::Success && Widgets->getWidgetState(c, handle, &st) == W::Result::Success && st.visible;
	};
	constexpr const char* Boxes[][2] = {{"InfoText", "SkMapGameText"}, {"SkMapInfo", "SkMapInfoWrapper"}, {"SkMapBelow", "SkMapBelowWrapper"}, {"TerrorZoneInfoText", "SkMapSideZone"}};
	for (const auto& [name, row] : Boxes) {
		W::WidgetHandle text = W::InvalidHandle, around = W::InvalidHandle;
		if (!seen(name, text) || (!seen(row, around) && around != W::InvalidHandle)) continue;   // no such row = the game's own layout
		char          some[8] {};
		std::uint32_t need = 0;
		if (Widgets->getText(c, text, some, sizeof(some), &need) == W::Result::Success && some[0] == 0) continue;
		W::LayoutRect box {};
		box.structSize = W::LayoutRectSize;
		if (Widgets->getWidgetLayoutRect(c, text, &box) != W::Result::Success || box.width < 2 || box.height < 2) continue;
		const W::Point a {box.x, box.y}, b {box.x + box.width, box.y + box.height};
		W::Point from {}, to {};
		if (Widgets->uiToOverlayPoint(c, &a, &from) == W::Result::Success && Widgets->uiToOverlayPoint(c, &b, &to) == W::Result::Success) out.push_back({from.x, from.y, to.x, to.y});
	}
	return out;
}

void Hide() {
	Room = 0;
	const std::lock_guard<std::mutex> hold(Lock);
	Shown.at = 0;
}
void Update(const D2RL::PluginContext* c) {
	ReadSettings();
	std::uint64_t game = 0;
	D2RL::Panels::UiState ui {};
	ui.structSize = D2RL::Panels::UiStateSize;
	const float sw = ScreenW.load(), sh = ScreenH.load();
	if (!Cfg.enabled || sh < 100 || !GameNumber(game) || Panels->getUiState(c, &ui) != D2RL::Panels::Result::Success || ui.mode != D2RL::Panels::UiMode::Game) { HasPoint = false; Hide(); return; }
	const bool open = (ui.openStockPanels >> static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Automap) & 1) != 0;
	if (!open && !Cfg.always) { Hide(); return; }
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo me {};
	me.structSize = D2RL::Units::UnitInfoSize;
	if (Units->getLocalPlayer(c, &player) != D2RL::Units::Result::Success || Units->getUnitInfo(c, player, &me) != D2RL::Units::Result::Success) { Hide(); return; }
	const std::uint64_t now = NowMs();

	// a new level: look at its list, again every second until it worked
	std::vector<Point> points;
	{
		const std::lock_guard<std::mutex> hold(FoundLock);
		if (Last.ok && Last.level == me.levelId && Last.game == game) { points = Last.points; DoneLevel = me.levelId; DoneGame = game; }
	}
	if (AskGame.load() != game) Looking.store(false);   // the loader throws a look away when its game ends
	if ((DoneLevel != me.levelId || DoneGame != game) && now - LookedAt > 1000 && !Looking.exchange(true)) {
		LookedAt = now;
		++Looks;
		FindKinds(me.bank);
		AskLevel.store(me.levelId);
		AskGame.store(game);
		D2RL::Units::SessionInfo session {};
		session.structSize = D2RL::Units::SessionInfoSize;
		const bool guest = Units->getSessionInfo(c, &session) == D2RL::Units::Result::Success && session.role == D2RL::Units::SessionRole::MultiplayerClient;
		if (guest) Look("guest");
		else if (Threads->runOnGameThread(c, LookGame, nullptr) != D2RL::Threads::Result::Success) Looking.store(false);
	}

	// the one of Cow Level Waypoint is not in the level's list
	if (Point cow; CowWaypointPlace(me.levelId, cow.x, cow.y)) points.push_back(cow);

	// the nearest one, as the map shows it: the world's x goes down right, y down left
	float best = 0, dx = 0, dy = 0;
	HasPoint = false;
	for (const auto& p : points) {
		const float x = p.x - static_cast<float>(me.x), y = p.y - static_cast<float>(me.y), d = x * x + y * y;
		if (!HasPoint || d < best) { HasPoint = true; best = d; dx = x; dy = y; }
	}
	Distance = HasPoint ? std::sqrt(best) : -1.0f;
	if (!HasPoint && !Cfg.dim) { Hide(); return; }
	constexpr float Pi = 3.14159265f;
	float want = 0;
	if (HasPoint) want = best < 4 ? Angle : std::atan2(dx - dy, -(dx + dy) * 0.5f);   // 0 = up, clockwise; beside it the point stays
	const float since = TurnedAt == 0 || now - TurnedAt > 500 ? 1000.0f : static_cast<float>(now - TurnedAt);
	TurnedAt = now;
	Angle = std::remainder(Angle + std::remainder(want - Angle, 2 * Pi) * (1.0f - std::exp(-since / 90.0f)), 2 * Pi);

	// the place
	const float px = sh / 1440.0f, size = std::floor(Cfg.size * px), gap = std::floor(5 * px);
	float l = std::floor(sw - 13 * px) - size, t = std::floor(13 * px);
	float room = 0;
	bool  textRight = false;
	D2RL::Overlay::AutomapInfo map {};
	map.structSize = D2RL::Overlay::AutomapInfoSize;
	const auto& m = map.rectangle;
	// "only the text" = the small map stands outside the screen
	if (open && !MapIsBig() && Overlay->getAutomapInfo(c, &map) == D2RL::Overlay::Result::Success && map.shown != 0 && m.right > 100 && m.bottom > 100 && m.right - m.left > 100 && m.bottom - m.top > 100) {
		const auto at = SkCompass::BesideMap({m.left, m.top, m.right, m.bottom}, Cfg.bottom, size, gap, sh, sw, MapTexts(c));
		l = std::floor(at.left);
		t = std::floor(at.top);
		textRight = at.rightOfMap;
	} else if (Cfg.x == 0 && Cfg.y == 0) {
		room = Cfg.size;
		if (!MapTextRoom(room)) {
			room = 0;
			if (const float text = TextLeft(c); text > 0 && text < l + size) l = text - 14 * px - size;
		}
	}
	l = std::clamp(l + std::round(Cfg.x * px), 0.0f, std::max(0.0f, sw - size));
	t = std::clamp(t + std::round(Cfg.y * px), 0.0f, std::max(0.0f, sh - size));
	Room = room;
	Covered = LookAtScreen(c, ui, now);
	const std::lock_guard<std::mutex> hold(Lock);
	Shown = {now, !Covered, Cfg.text, l, t, size, Angle, px, !HasPoint, Cfg.textCol, textRight};
}
void __cdecl Poll(const D2RL::PluginContext* context, void*) noexcept {
	Queued.store(false);
	Update(context);
}
void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept {
	ScreenW.store(frame->screenWidth);
	ScreenH.store(frame->screenHeight);
	if (Queued.exchange(true)) return;
	if (Threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

// ---- drawing (render thread) ---------------------------------------------------------------------------------------------------
struct Art { int size; D2RL::Overlay::ImageHandle image = D2RL::Overlay::InvalidImageHandle; std::uint64_t tried = 0; };
Art Pictures[] = {{48}, {64}, {96}, {128}, {192}, {256}};
D2RL::Overlay::FontHandle Font = D2RL::Overlay::InvalidFontHandle;
bool FontTried = false;
auto PictureFor(const D2RL::PluginContext* context, float size, std::uint64_t now) -> D2RL::Overlay::ImageHandle {   // the smallest that is large enough
	Art* use = &Pictures[std::size(Pictures) - 1];
	for (auto& a : Pictures) if (static_cast<float>(a.size) >= size) { use = &a; break; }
	if (use->image == D2RL::Overlay::InvalidImageHandle && (use->tried == 0 || now - use->tried > 5000)) {
		use->tried = now;
		char path[96];
		std::snprintf(path, sizeof(path), "data/hd/global/ui/panel/skorbisqol/compass_%d.sprite", use->size);
		if (Overlay->loadImage(context, path, 0, &use->image, nullptr) != D2RL::Overlay::Result::Success) use->image = D2RL::Overlay::InvalidImageHandle;
	}
	return use->image;
}
auto Draw(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, bool above) -> D2RL::Overlay::FrameResult {
	Show s;
	{
		const std::lock_guard<std::mutex> hold(Lock);
		s = Shown;
	}
	const std::uint64_t now = NowMs();
	if (s.at == 0 || now - s.at > 200 || s.above != above) return D2RL::Overlay::FrameResult::Nothing;
	const auto image = PictureFor(context, s.size, now);
	if (image == D2RL::Overlay::InvalidImageHandle) return D2RL::Overlay::FrameResult::Nothing;
	const float half = s.size / 2, cx = s.l + half, cy = s.t + half, co = std::cos(s.angle), si = std::sin(s.angle);
	const D2RL::Overlay::Color tint = s.dim ? SkDraw::Rgba(140, 140, 150, 0.45f) : SkDraw::Rgba(255, 255, 255, 1.0f);
	const auto corner = [&](float x, float y) -> D2RL::Overlay::Vertex { return {{cx + (x * co - y * si) * half, cy + (x * si + y * co) * half}, {(x + 1) / 2, (y + 1) / 2}, tint}; };
	const D2RL::Overlay::Vertex four[4] = {corner(-1, -1), corner(1, -1), corner(1, 1), corner(-1, 1)};
	static constexpr std::uint16_t order[6] = {0, 1, 2, 0, 2, 3};
	(void)Overlay->drawTriangles(context, frame->canvas, image, four, 4, order, 6);
	if (s.text) {
		if (!FontTried) {
			FontTried = true;
			const D2RL::Overlay::FontDescription f {D2RL::Overlay::FontDescriptionSize, D2RL::Overlay::FontFlags::None, D2RL::Overlay::FontSource::ResourceFile, 0,
				"data/hd/ui/fonts/exocetblizzardot-medium.otf"};
			if (Overlay->createFont(context, &f, &Font) != D2RL::Overlay::Result::Success) Font = D2RL::Overlay::InvalidFontHandle;
		}
		if (Font != D2RL::Overlay::InvalidFontHandle) {
			static constexpr char Text[] = "Waypoint Compass";
			D2RL::Overlay::TextStyle st {};
			st.structSize   = D2RL::Overlay::TextStyleSize;
			st.size         = std::round(19 * s.px);
			st.color        = SkDraw::Rgba(s.textCol.r, s.textCol.g, s.textCol.b, s.dim ? 0.55f : 1.0f);
			st.outlineColor = SkDraw::Rgba(0, 0, 0, s.dim ? 0.5f : 0.9f);
			st.outlineWidth = std::max(1.0f, 1.4f * s.px);
			D2RL::Overlay::Rect box {};
			const bool known = Overlay->measureStyledText(context, Font, Text, sizeof(Text) - 1, &st, &box) == D2RL::Overlay::Result::Success;
			const float wide = known ? box.right - box.left : 190 * s.px, high = known ? box.bottom - box.top : 19 * s.px;
			const bool right = s.textRight || s.l - 8 * s.px - wide < 0;   // the map or no room on the left
			st.alignment = right ? D2RL::Overlay::TextAlignment::Left : D2RL::Overlay::TextAlignment::Right;
			const D2RL::Overlay::Point at {right ? s.l + s.size + 8 * s.px : s.l - 8 * s.px, std::round(cy - high / 2 - (known ? box.top : 0))};
			(void)Overlay->drawStyledText(context, frame->canvas, Font, Text, sizeof(Text) - 1, &at, &st);
		}
	}
	return D2RL::Overlay::FrameResult::Drawn;
}
auto __cdecl OnBelow(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept -> D2RL::Overlay::FrameResult { return Draw(context, frame, false); }
auto __cdecl OnAbove(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept -> D2RL::Overlay::FrameResult { return Draw(context, frame, true); }

// ---- console, Options > Extensions -----------------------------------------------------------------------------------------------
void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	char line[420];
	const std::lock_guard<std::mutex> hold(FoundLock);
	std::snprintf(line, sizeof(line), "skcompass: %s, %s; level %u, %zu waypoints, %d rooms (%s), %u looks, %d kinds of waypoints; distance %.0f, angle %.0f; screen %s; room for the text %.0f",
		Status.c_str(), Cfg.enabled ? "on" : "off", Last.level, Last.points.size(), Last.rooms, Last.how.c_str(), Looks, WaypointKinds, Distance, Angle * 57.29578f, CoverWhy.c_str(), Room);
	context->LogInfo(line);
	context->WriteConsoleMessage(line);
}
auto SkcompassCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return Threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success ? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	const std::string set = CfgText(Sect, "corner", "top_right");   // four values, two places: the one in the file stays a choice
	return {
		X("Points to the nearest waypoint of the area."),
		E("Show", Sect, "show", "map", {{"map", "With the Automap"}, {"always", "Always"}}),
		N("Size", Sect, "size", "64", 32, 256, 8, U::Px),
		E("Area without a waypoint", Sect, "no_waypoint", "dim", {{"dim", "Dim"}, {"hide", "Hidden"}}),
		B("Text \"Waypoint Compass\"", Sect, "text", "false"),
		C("Text colour", Sect, "text_color", TextDefault),
		H("Place"),
		E("Beside the small map", Sect, "corner", "top_right", {{set == "top_left" ? "top_left" : "top_right", "Top"}, {set == "bottom_left" ? "bottom_left" : "bottom_right", "Bottom"}}),
		X("Without a small map: top right of the screen."),
		N("Move left / right", Sect, "move_x", "0", -2000, 2000, 10, U::Px),
		N("Move up / down", Sect, "move_y", "0", -2000, 2000, 10, U::Px),
		X("Based on Waypoint Compass by adhdandy."),
	};
}
auto Note() -> const char* { return MarksNote() != nullptr ? MarksNote() : Ready ? nullptr : "Not available with this game or D2RLoader version"; }

}  // namespace

void WaypointCompassSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Waypoint Compass",
		.desc = "Shows the way to the nearest waypoint",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.note = Note,
	});
}

auto WaypointCompassInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (!context->RegisterConsoleCommand("skcompass", SkcompassCommand, "Skorbis: Waypoint Compass state (level, waypoints, direction)."))
		context->LogInfo("Waypoint Compass: console command skcompass could not be registered.");
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceDrawTrianglesFieldEnd)
		|| Widgets == nullptr || Threads == nullptr || Panels == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd)
		|| context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativeUnitFieldEnd)
		|| context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success) Status = "off: needs D2RLoader 1.4.2 or newer";
	else if (!SkCall::May(context, UnitRoomRva, UnitRoomBytes)) Status = "off: the game code is different";
	else {
		UnitRoom = reinterpret_cast<UnitRoomFn>(context->exeBase + UnitRoomRva);
		const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, 0, OnFrame, nullptr};
		D2RL::Overlay::FrameListenerRegistration draw {.structSize = D2RL::Overlay::FrameListenerRegistrationSize, .flags = 0, .priority = 1, .reserved = 0,
			.phase = D2RL::Overlay::Phase::BeforeGameUi, .minIntervalMs = 0, .callback = OnBelow, .userData = nullptr};
		const bool below = Overlay->registerFrameListener(context, &draw, &BelowCb) == D2RL::Overlay::Result::Success;
		draw.phase    = D2RL::Overlay::Phase::AfterGameUi;
		draw.callback = OnAbove;
		const bool above = Overlay->registerFrameListener(context, &draw, &AboveCb) == D2RL::Overlay::Result::Success;
		Status = below && above && Overlay->registerFrameCallback(context, &reg, &FrameCb) == D2RL::Overlay::Result::Success ? "ready" : "off: overlay callback refused";
	}
	Ready = Status == "ready";
	context->LogInfo(("Waypoint Compass: " + Status + " (console skcompass).").c_str());
	return Ready;
}

void WaypointCompassUnload() noexcept {
	Ready = false;
	if (Overlay == nullptr || Ctx == nullptr) return;
	if (FrameCb != D2RL::Overlay::InvalidCallbackHandle) (void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
	if (BelowCb != D2RL::Overlay::InvalidListenerHandle) (void)Overlay->unregisterListener(Ctx, BelowCb);
	if (AboveCb != D2RL::Overlay::InvalidListenerHandle) (void)Overlay->unregisterListener(Ctx, AboveCb);
	for (auto& a : Pictures) if (a.image != D2RL::Overlay::InvalidImageHandle) (void)Overlay->releaseImage(Ctx, a.image);
	if (Font != D2RL::Overlay::InvalidFontHandle) (void)Overlay->releaseFont(Ctx, Font);
	FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	BelowCb = AboveCb = D2RL::Overlay::InvalidListenerHandle;
}
