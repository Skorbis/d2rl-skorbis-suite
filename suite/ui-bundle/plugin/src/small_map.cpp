// Skorbis UI Bundle - module "Automap" ([small_map]).
//
// The map key (Tab) goes round: no map -> only the text -> small map in a corner -> big map -> both -> no map.
// The place in the round is remembered (key "last"), a new game starts with it.
// Or, by setting, the small map is always there and the key switches between it and the big one.
// The small map is the game's own map in its "mini" mode: we choose the place, the size and the zoom, and draw a dark background and a
// frame under it. Both: the panel draws the small one, we call the game's own map drawing a second time for the big one.
// The look follows "Minimap Overhaul" by AnwjrzlffjBasco (CREDITS.md): a wide small map with full strength lines, a dark
// ground behind the big one. We draw the ground ourselves; the frame is the one of the Mini Views. A key (Shift+Tab) changes dark ground / see-through,
// for the big map alone and for both maps each on its own.
// Only the text: the map is open, its rectangle is outside the screen. In the top right corner the map text (HUDWarnings) makes room: the panel stacks its children by their
// height, so the data mod (option "Automap") adds two empty widgets and one text box:
//   SkMapSpaceTop   above the text          (text = "below")
//   SkMapInfo       area name, clock and timer above the map (text = "around")
//   SkMapSpaceMid   below SkMapInfo
//   SkMapBelow      the rest of the text (difficulty, mod name)
//   SkMapSide       the terror zone lines and the warnings (hostile player, worn gear, low ammo), each in a holder of its own. The game
//                   stacks only the panel's own children, so we place these: under the text (the terror zone lines left of the map, by
//                   setting).
// Game Info ([game_info] labels) writes "Area:", "Clock:", "Timer:", "Mod:" before the lines. For both we read the finished text of
// the game's box (InfoText, with the loader's mod name) and write it into our own boxes. The game shows its box again in every frame
// just before it draws, so the data mod puts it into a plain widget (SkMapGameText) and we hide that one.
// Panel rectangle, open / closed and drawing from the SDK; big / mini = the game's own switch (a plain call).
// One function wrap, for "NPC names" off: 0xD78F0 (unit, out mark, out name) says what the map shows for a unit; name 4 = the name of someone
// to talk to, -1 = none. The mark stays.
// Service "automap" (automap_api.h): where the second map stands, for plugins that draw marks on the map.
// Console "skmap".

#include "automap_api.h"
#include "bundle.h"
#include "overlay_draw.h"
#include "settings_model.h"

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/mutations.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/widgets.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>

namespace {

const char* const Sect = "small_map";

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
const D2RL::PanelService*     Panels  = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;
D2RL::Overlay::ListenerHandle BackCb  = D2RL::Overlay::InvalidListenerHandle;
bool Ready = false;
std::string Status = "not started";

enum class Corner { TopRight, TopLeft, BottomRight, BottomLeft };
struct Settings {
	bool   labels = false;   // [game_info]
	bool   enabled = true, round = true, tabBig = false, around = false, frame = true, zoneLeft = false;
	bool   clear = true, bigClear = true, bothClear = false;   // clear = the lines of the map in full strength
	Corner corner = Corner::TopRight;
	float  size = 512, high = 288, x = 0, y = 0, zoom = 1, dark = 0, ground = 0;
	SkModel::Colour groundCol, backCol, frameCol;
} Cfg;
const char* const GroundDefault = "0,0,0";
const char* const BackDefault   = "6,6,8";
const char* const FrameDefault  = "144,127,83";   // = the gold of the Mini Views
std::uint32_t CfgGen = 0xFFFFFFFF;
std::atomic_bool HideNpcNames {false};

void ReadSettings() {   // UI thread
	if (CfgGen == SkorbisCfgGeneration()) return;
	CfgGen = SkorbisCfgGeneration();
	Cfg.enabled = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	Cfg.labels  = SkorbisCfgBool("game_info", "labels", false) && SkorbisBundleOn();
	const std::string key = SkorbisCfg(Sect, "map_key", "round");
	Cfg.round   = key != "big" && key != "off";
	Cfg.tabBig  = key == "big";
	Cfg.around  = SkorbisCfg(Sect, "text", "below") == "around";
	Cfg.zoneLeft = SkorbisCfg(Sect, "zone_text", "below") == "left";
	Cfg.frame   = SkorbisCfgBool(Sect, "frame", true);
	Cfg.clear   = SkorbisCfgBool(Sect, "clear_lines", true);
	HideNpcNames.store(Cfg.enabled && !SkorbisCfgBool(Sect, "npc_names", true));
	Cfg.bigClear = SkorbisCfg(Sect, "big_look", "original") != "see_through";
	Cfg.bothClear = SkorbisCfg(Sect, "both_look", "see_through") == "original";
	Cfg.ground  = std::clamp(SkorbisCfgFloat(Sect, "ground_percent", 50), 0.0f, 100.0f) / 100.0f;
	Cfg.groundCol = SkModel::RgbOr(SkorbisCfg(Sect, "ground_color", GroundDefault), GroundDefault);
	Cfg.backCol   = SkModel::RgbOr(SkorbisCfg(Sect, "background_color", BackDefault), BackDefault);
	Cfg.frameCol  = SkModel::RgbOr(SkorbisCfg(Sect, "frame_color", FrameDefault), FrameDefault);
	const std::string c = SkorbisCfg(Sect, "corner", "top_right");
	Cfg.corner  = c == "top_left" ? Corner::TopLeft : c == "bottom_right" ? Corner::BottomRight : c == "bottom_left" ? Corner::BottomLeft : Corner::TopRight;
	Cfg.size    = std::clamp(SkorbisCfgFloat(Sect, "size", 512), 200.0f, 1000.0f);
	Cfg.high    = SkorbisCfg(Sect, "shape", "wide") == "square" ? Cfg.size : Cfg.size * 9.0f / 16.0f;
	Cfg.x       = std::clamp(SkorbisCfgFloat(Sect, "move_x", 0), -1000.0f, 1000.0f);
	Cfg.y       = std::clamp(SkorbisCfgFloat(Sect, "move_y", 0), -1000.0f, 1000.0f);
	Cfg.zoom    = std::clamp(SkorbisCfgFloat(Sect, "zoom_percent", 100), 50.0f, 200.0f) / 100.0f;
	Cfg.dark    = std::clamp(SkorbisCfgFloat(Sect, "background_percent", 5), 0.0f, 100.0f) / 100.0f;
}

// ---- the game (D2R 3.4.95032), only called or written, no hook --------------------------------------------------------------
constexpr std::uint64_t IsMiniRva    = 0xD3480;     // () -> 1 = mini map, 0 = big map
constexpr std::uint64_t IsLeftRva    = 0xD34B0;     // () -> the mini map stands on the left
constexpr std::uint64_t SetModeRva   = 0xD3D80;     // (0 big, 1 mini left, 2 mini right) = what the AutoMapMode setting calls
constexpr std::uint64_t PlaceRva     = 0x14E48E0;   // (AutoMapPanel, true): the game's own place and size of the mini map
constexpr std::uint64_t FindPanelRva = 0x846170;    // (name) -> top level panel
constexpr std::uint64_t DrawMapRva   = 0xD2600;     // (rectangle {x, y, w, h}, centre {x, y}, {scale, opacity max, high, low, min, custom})
constexpr std::uint64_t ProjectRva   = 0xD1940;     // (out, rectangle, centre, scale): out +0x30 = pixels per map tile
constexpr std::uint64_t SideRva      = 0xB9B80;     // () -> 1 / 2: a window on the right / left half moves the big map a quarter of the screen
constexpr std::uint64_t FadeRva      = 0xD3450;     // () -> the fade mode, reads the two numbers below
constexpr std::uint64_t CustomRva    = 0xE04B0;     // () -> the setting AutoMapFadeAllCustomOpacity
constexpr std::uint64_t SettingRva   = 0xD2E490;    // (setting) -> its number
constexpr std::uint64_t ModeData     = 0x2A2ADD0;   // int: 0 big, 1 mini
constexpr std::uint64_t FadeData     = 0x2A2CF8C;   // int: 0 none, 1 centre, 2 all, 3 auto (setting AutoMapFade)
constexpr std::uint64_t PanelVtable  = 0x1FDC8A8;   // AutoMapPanel
constexpr std::uintptr_t BigTileScale  = 0x15A8;    // float, layout field tileScale
constexpr std::uintptr_t Opacity       = 0x15B4;    // 4 floats: maxOpacity, highOpacity, lowOpacity, minOpacity
constexpr std::uintptr_t MiniTileScale = 0x15AC;    // float, layout field miniTileScale
constexpr float          GameTileScale = 0.5f;      // its value in automaphd.json

struct Witness { std::uint64_t rva; std::uint8_t bytes[20]; std::uint32_t count; };
const Witness Witnesses[] = {
	{IsMiniRva,    {0x8B, 0x05, 0x4A, 0x79, 0x95, 0x02, 0xC3}, 7},
	{IsLeftRva,    {0x0F, 0xB6, 0x05, 0x1E, 0x79, 0x95, 0x02, 0xC3}, 8},
	{SetModeRva,   {0x48, 0x83, 0xEC, 0x28, 0x83, 0xF9, 0x01, 0x0F, 0x94, 0x05, 0x47, 0x70, 0x95, 0x02, 0x3B, 0x0D, 0x3C, 0x70, 0x95, 0x02}, 20},
	{PlaceRva,     {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x0F, 0xB6, 0xF2, 0x48, 0x8B}, 20},
	{DrawMapRva,   {0x40, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x8D, 0xAC, 0x24, 0x28, 0xFF, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0xD8, 0x01, 0x00}, 20},
	{ProjectRva,   {0x4C, 0x89, 0x44, 0x24, 0x18, 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57}, 15},
	{SideRva,      {0x8B, 0x05, 0x2A, 0xD0, 0x96, 0x02, 0xC3}, 7},
	{FadeRva,      {0x83, 0x3D, 0x79, 0x79, 0x95, 0x02, 0x01, 0x8B, 0x05, 0x2F, 0x9B, 0x95, 0x02}, 13},
	{CustomRva,    {0x48, 0x83, 0xEC, 0x58, 0x65, 0x48, 0x8B, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00, 0x8B, 0x0D, 0x05, 0x40, 0x4D, 0x03}, 19},
	{SettingRva,   {0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x79, 0x08, 0x00, 0x48, 0x8B, 0xF1, 0x74, 0x14}, 17},
	{FindPanelRva, {0x48, 0x8B, 0xD1, 0x48, 0x8B, 0x0D, 0xF6, 0x9F, 0xBF, 0x02, 0x48, 0x85, 0xC9, 0x0F, 0x85, 0xDD, 0x95, 0x05, 0x00, 0x33}, 20},
};
using IsMiniFn    = std::uint32_t(__fastcall*)();
using IsLeftFn    = std::uint8_t(__fastcall*)();
using SetModeFn   = void(__fastcall*)(std::uint32_t mode);
using PlaceFn     = void(__fastcall*)(void* panel, bool always);
using FindPanelFn = void*(__fastcall*)(const char* name);
using DrawMapFn   = void(__fastcall*)(const int* rectangle, const int* centre, const float* params);
using ProjectFn   = void*(__fastcall*)(void* out, const int* rectangle, std::uint64_t centre, float scale);
using SideFn      = int(__fastcall*)();
using CustomFn    = void*(__fastcall*)();
using SettingFn   = int(__fastcall*)(void* setting);
DrawMapFn   DrawMap   = nullptr;
ProjectFn   Project   = nullptr;
SideFn      Side      = nullptr;
CustomFn    Custom    = nullptr;
SettingFn   Setting   = nullptr;
IsMiniFn    IsMini    = nullptr;
IsLeftFn    IsLeft    = nullptr;
SetModeFn   SetMode   = nullptr;
PlaceFn     Place     = nullptr;
FindPanelFn FindPanel = nullptr;

auto MapPanel() -> std::uint8_t* {
	auto* p = static_cast<std::uint8_t*>(FindPanel("AutoMap"));
	return p != nullptr && *reinterpret_cast<std::uint64_t*>(p) == Ctx->exeBase + PanelVtable ? p : nullptr;
}
void SetZoom(float zoom) {
	auto* const p = MapPanel();
	if (p == nullptr) return;
	auto* const scale = reinterpret_cast<float*>(p + MiniTileScale);
	const float want = GameTileScale * zoom;
	if (std::fabs(*scale - want) > 0.001f) *scale = want;
}
// The four opacities of the map panel: 1 = lines in full strength. The player's own fade setting "all" still wins, the game reads it first.
float OwnOpacity[4] {1, 1, 1, 1};   // what the layout says
bool  OpacityWritten = false;
void SetClear(bool clear) {
	auto* const p = MapPanel();
	if (p == nullptr) return;
	auto* const o = reinterpret_cast<float*>(p + Opacity);
	if (!OpacityWritten || std::any_of(o, o + 4, [](float v) { return v != 1.0f; })) {   // the layout's numbers, also after the game made the panel anew
		std::copy(o, o + 4, OwnOpacity);
		OpacityWritten = false;
	}
	if (clear == OpacityWritten) return;
	if (clear) std::fill(o, o + 4, 1.0f);
	else std::copy(OwnOpacity, OwnOpacity + 4, o);
	OpacityWritten = clear;
}

// ---- NPC names (function wrap, D2R 3.4.95032) ---------------------------------------------------------------------------------
constexpr std::uint64_t UnitMarkRva = 0xD78F0;   // (unit, int* mark, int* name) -> low byte: the unit is on the map; one caller, 0xD76FA
constexpr std::uint8_t  UnitMarkBytes[] = {0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x60, 0x49, 0x8B, 0xD8, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xF1, 0x48, 0x85, 0xD2};
using UnitMarkFn = std::uint64_t(__fastcall*)(void* unit, std::int32_t* mark, std::int32_t* name);
UnitMarkFn NextUnitMark = nullptr;
const D2RL::MutationService* Mut = nullptr;
D2RL::Mutations::TransactionHandle Transaction = D2RL::Mutations::InvalidTransactionHandle;
std::string NamesStatus = "not started";

auto __fastcall UnitMarkHook(void* unit, std::int32_t* mark, std::int32_t* name) noexcept -> std::uint64_t {
	const std::uint64_t shown = NextUnitMark(unit, mark, name);
	if ((shown & 0xFF) != 0 && name != nullptr && *name == 4 && HideNpcNames.load(std::memory_order_relaxed)) *name = -1;
	return shown;
}
void InstallNames() {
	using namespace D2RL::Mutations;
	if (Ctx->QueryService(&Mut) != D2RL::ServiceQueryResult::Success || !D2RL::HasMutationServiceField(Mut, D2RL::MutationServiceRevertTransactionFieldEnd)) { NamesStatus = "off: no mutation service"; return; }
	if (!Ctx->CheckExpectedBytes(UnitMarkRva, UnitMarkBytes, sizeof(UnitMarkBytes))) { NamesStatus = "off: the game code is different"; return; }
	if (Mut->beginTransaction(Ctx, &Transaction) != Result::Success) { NamesStatus = "off: no transaction"; return; }
	OperationHandle op = 0;
	const FunctionWrapRequest req {.structSize = FunctionWrapRequestSize, .flags = 0, .priority = 0, .reserved = 0, .functionRva = UnitMarkRva,
		.expectedRevision = 0, .reserved2 = 0, .wrapper = reinterpret_cast<void*>(UnitMarkHook)};
	CommitResult done {};
	done.structSize = CommitResultSize;
	Result r = Mut->stageFunctionWrap(Ctx, Transaction, &req, &op);
	if (r == Result::Success) r = Mut->commit(Ctx, Transaction, &done);
	if (r != Result::Success) {
		NamesStatus = "off: wrap refused (" + std::to_string(static_cast<unsigned>(r)) + ")";
		(void)Mut->cancelTransaction(Ctx, Transaction);
		Transaction = InvalidTransactionHandle;
		return;
	}
	if (Mut->getFunctionWrapNext(Ctx, Transaction, op, reinterpret_cast<void**>(&NextUnitMark)) != Result::Success || NextUnitMark == nullptr) {
		(void)Mut->revertTransaction(Ctx, Transaction);
		Transaction = InvalidTransactionHandle;
		NamesStatus = "off: no way back to the game's function";
		return;
	}
	NamesStatus = "installed";
}

// ---- keys: Space (clear screen) and Esc close the map too, they must not count as the map key ---------------------------------
std::atomic<std::uint64_t> ClearKeyAt {0}, SpaceAt {0};
std::atomic_int  LookOf {0};      // the big map on the screen: 0 none, 1 alone, 2 together with the small one
std::atomic_int  OtherLook {0};   // the key was pressed: change the look of 1 or 2
std::atomic_bool KeyOn {false};   // the module is on
// Options > Controls > Skorbis "Big map: dark ground", at first Shift+Tab. The game never gets this press,
// so it does not change the step of the map key; without a big map it does nothing.
const D2RL::InputService* Keys = nullptr;
D2RL::Input::ActionHandle LookKey = D2RL::Input::InvalidHandle;
auto __cdecl OnLookKey(const D2RL::PluginContext*, const D2RL::Input::ActionEvent* event, void*) noexcept -> D2RL::Input::ActionResult {
	if (event == nullptr || event->kind != D2RL::Input::ActionEventKind::Pressed || !KeyOn.load()) return D2RL::Input::ActionResult::Ignored;
	if (const int of = LookOf.load(); of != 0) OtherLook.store(of);
	return D2RL::Input::ActionResult::Handled;
}
auto OnInput(const SkInput& in) noexcept -> bool {
	if (in.kind == SkIn::KeyDown && (in.arg == 0x20 || in.arg == 0x1B)) ClearKeyAt.store(SkorbisNowMs());
	if (in.kind == SkIn::KeyDown && in.arg == 0x20) SpaceAt.store(SkorbisNowMs());
	return false;
}
auto NoTyping() noexcept -> bool { return false; }

// ---- what the overlay draws below the map (UI thread -> render thread) ------------------------------------------------------
struct Back { float l = 0, t = 0, r = 0, b = 0, dark = 0, ground = 0; bool frame = false; std::uint64_t at = 0; SkModel::Colour groundCol, backCol, frameCol; } Shown;   // ground: behind the big map
std::mutex Lock;

// ---- state (UI thread) -------------------------------------------------------------------------------------------------------
enum class Step { Off, Text, Small, Big, Both };
const char* const StepNames[] = {"off", "text", "small", "big", "both"};   // where the map key is in its round
Step  Now = Step::Off;
std::uint64_t ChangedAt = 0;  // the step is written into the settings a moment after the last key press, or when the game ends
bool  Settled = false;        // the map is open or closed as the step wants it
// the second, big map ("both")
struct Second { bool on = false; float scale = 0, ratio = 1; int centre[2] {}; int rect[4] {}; std::uint64_t at = 0; } BigToo;
std::uint32_t UiThread = 0, SecondDrawn = 0;
bool Active = false;          // we changed something of the game's map
bool Big = false;             // the map key switched to the big map
bool WasOpen = false;
bool SmallNow = false;        // the small map is on the screen
struct Spot { bool on = false; float l = 0, t = 0, r = 0, b = 0; } Place0;   // window pixels: the small map
bool BackNow = false;         // Shown was written in this round
bool SplitNow = false;        // text "around" is in use
bool SpaceFound = false;
std::uint32_t OwnMode = 0;    // the player's own AutoMapMode
std::uint64_t Game = 0, OpenTry = 0, RunningSince = 0;
std::uint32_t Tick = 0, PlacedAt = 0, Switches = 0, Refused = 0, Moves = 0;
bool OwnText = false;         // our boxes show the text, the game's box is hidden
std::string   LastText;       // what the game wrote (skmap)
std::atomic<float> ScreenW {0}, ScreenH {0};

using Handle = D2RL::Widgets::WidgetHandle;
constexpr auto Ok = D2RL::Widgets::Result::Success;

auto Find(const D2RL::PluginContext* c, Handle panel, const char* name) -> Handle {
	Handle h = D2RL::Widgets::InvalidHandle;
	return widgets->findWidget(c, panel, name, &h) == Ok ? h : D2RL::Widgets::InvalidHandle;
}
void Show(const D2RL::PluginContext* c, Handle h, bool on) {
	D2RL::Widgets::State st {};
	if (h != D2RL::Widgets::InvalidHandle && widgets->getWidgetState(c, h, &st) == Ok && st.visible != on) (void)widgets->setWidgetVisible(c, h, on);
}
auto Layout(const D2RL::PluginContext* c, Handle h, D2RL::Widgets::LayoutRect& r) -> bool {
	r = {};
	r.structSize = D2RL::Widgets::LayoutRectSize;
	return h != D2RL::Widgets::InvalidHandle && widgets->getWidgetLayoutRect(c, h, &r) == Ok && r.scale > 0.01f;
}
// window pixels = origin + UI units * k
auto UiScale(const D2RL::PluginContext* c, D2RL::Widgets::Point& origin, float& k) -> bool {
	const D2RL::Widgets::Point a {0, 0}, b {1000, 1000};
	D2RL::Widgets::Point pa {}, pb {};
	if (widgets->uiToOverlayPoint(c, &a, &pa) != Ok || widgets->uiToOverlayPoint(c, &b, &pb) != Ok) return false;
	origin = pa;
	k = (pb.y - pa.y) / 1000.0f;
	return k > 0.01f;
}

struct TextPanel { Handle panel = D2RL::Widgets::InvalidHandle, top = panel, mid = panel, info = panel, infoRow = panel, below = panel, belowRow = panel, game = panel, gameRow = panel; };
auto FindText(const D2RL::PluginContext* c) -> TextPanel {
	TextPanel t;
	if (widgets->findPanel(c, "HUDWarnings", &t.panel) != Ok) { t.panel = D2RL::Widgets::InvalidHandle; return t; }
	t.top  = Find(c, t.panel, "SkMapSpaceTop");
	t.mid  = Find(c, t.panel, "SkMapSpaceMid");
	t.info = Find(c, t.panel, "SkMapInfo");
	t.infoRow = Find(c, t.panel, "SkMapInfoWrapper");
	t.below = Find(c, t.panel, "SkMapBelow");
	t.belowRow = Find(c, t.panel, "SkMapBelowWrapper");
	t.game = Find(c, t.panel, "InfoText");
	t.gameRow = Find(c, t.panel, "SkMapGameText");
	return t;
}
float         RoomAsked = 0;
std::uint64_t RoomAskedAt = 0;
void HideText(const D2RL::PluginContext* c, const TextPanel& t) {   // no room for a map, but for what asked for it (service "automap", roomAboveText: the Waypoint Compass of the QoL Bundle)
	Show(c, t.mid, false);
	const float compass = SkorbisNowMs() - RoomAskedAt < 500 ? RoomAsked : 0.0f, px = ScreenH.load() / 1440.0f;
	D2RL::Widgets::Point origin {};
	D2RL::Widgets::LayoutRect room;
	D2RL::Widgets::Rect gap {};
	float k = 1;
	const bool on = compass > 0 && px > 0.1f && UiScale(c, origin, k) && Layout(c, t.top, room) && widgets->getWidgetRect(c, t.top, &gap) == Ok;
	if (on) {
		const auto want = static_cast<std::int32_t>(std::lround((compass - 3) * px / k / room.scale)) - 42;   // the row below has its own margin
		if (gap.height != std::max(1, want)) {
			gap.height = std::max(1, want);
			(void)widgets->setWidgetRect(c, t.top, &gap);
		}
	}
	Show(c, t.top, on);
	SplitNow = false;
}

auto TileSize(const int* rect, const int* centre, float scale) -> float {   // pixels per map tile: the game rounds the scale
	alignas(16) std::uint8_t out[128] {};
	Project(out, rect, static_cast<std::uint32_t>(centre[0]) | static_cast<std::uint64_t>(static_cast<std::uint32_t>(centre[1])) << 32, scale);
	return *reinterpret_cast<const float*>(out + 0x30);
}
void PlanSecond(const D2RL::PluginContext* c, Handle map, float k) {
	BigToo.on = false;
	const auto* const panel = MapPanel();
	D2RL::Widgets::LayoutRect now;
	if (Now != Step::Both || !Cfg.round || panel == nullptr || !Layout(c, map, now)) return;
	const int w = static_cast<int>(ScreenW.load()), h = static_cast<int>(ScreenH.load()), side = Side();
	const float px = now.scale * k;
	Second s;
	s.rect[2] = w;
	s.rect[3] = h;
	s.centre[0] = w / 2 + (side == 1 ? -(w / 4) : side == 2 ? w / 4 : 0);
	s.centre[1] = h / 2;
	s.scale = px * *reinterpret_cast<const float*>(panel + BigTileScale);
	const float small = TileSize(s.rect, s.centre, px * *reinterpret_cast<const float*>(panel + MiniTileScale)), big = TileSize(s.rect, s.centre, s.scale);
	if (!(small > 0.01f) || !(big > 0.01f)) return;
	s.ratio = big / small;
	s.at = SkorbisNowMs();
	s.on = true;
	BigToo = s;
}
void DrawSecond() {   // UI thread, below the game's UI
	const auto* const panel = MapPanel();
	if (!BigToo.on || SkorbisNowMs() - BigToo.at > 200 || panel == nullptr || GetCurrentThreadId() != UiThread) return;
	constexpr float Full[4] {1, 1, 1, 1};
	const float* const o = Cfg.bothClear ? Full : OwnOpacity;
	const float params[6] {BigToo.scale, o[0], o[1], o[2], o[3], std::clamp(static_cast<float>(Setting(Custom())) / 100.0f, 0.0f, 1.0f)};
	auto* const mode = reinterpret_cast<std::int32_t*>(Ctx->exeBase + ModeData);
	const std::int32_t was = *mode;
	*mode = 0;   // the opacity rules of the big map
	DrawMap(BigToo.rect, BigToo.centre, params);
	*mode = was;
	++SecondDrawn;
}

// the place in window pixels -> the panel's rectangle. The panel's anchor changes with the game's side, so we move it by the
// difference between where it is and where it should be.
void PlaceMap(const D2RL::PluginContext* c, Handle map, float l, float t, float width, float height, const D2RL::Widgets::Point& origin, float k) {
	D2RL::Widgets::LayoutRect now;
	D2RL::Widgets::Rect rect {};
	if (!Layout(c, map, now) || widgets->getWidgetRect(c, map, &rect) != Ok) return;
	const float x = (l - origin.x) / k, y = (t - origin.y) / k;
	const auto  w = static_cast<std::int32_t>(std::lround(width / k / now.scale)), h = static_cast<std::int32_t>(std::lround(height / k / now.scale));
	const float dx = (x - now.x) / now.scale, dy = (y - now.y) / now.scale;
	const bool  same = std::abs(rect.width - w) <= 1 && std::abs(rect.height - h) <= 1;
	if ((same && std::fabs(x - now.x) * k < 1.6f && std::fabs(y - now.y) * k < 1.6f) || Tick - PlacedAt < 3) return;
	const D2RL::Widgets::Rect next {rect.x + static_cast<std::int32_t>(std::lround(dx)), rect.y + static_cast<std::int32_t>(std::lround(dy)), w, h};
	if (widgets->setWidgetRect(c, map, &next) == Ok) ++Moves;
	PlacedAt = Tick;
}

// ---- the text (UI thread, after Update) ------------------------------------------------------------------------------------------
void Write(const D2RL::PluginContext* c, Handle row, Handle box, const std::string& text) {
	Show(c, box, !text.empty());
	Show(c, row, !text.empty());   // the row takes room in the panel, the box draws
	if (text.empty()) return;
	char now[1024] {};
	std::uint32_t need = 0;
	if (widgets->getText(c, box, now, sizeof(now), &need) != Ok || text != now) (void)widgets->setText(c, box, text.c_str());
}
auto IsClock(const std::string& s) -> bool {   // "23:50", "11:50 PM"; Traditional Chinese has a full-width colon (3 bytes in UTF-8)
	const std::size_t hour = s.find_first_not_of("0123456789");
	if (hour == std::string::npos || hour < 1 || hour > 2) return false;
	const std::size_t colon = s[hour] == ':' ? 1 : s.compare(hour, 3, "\xEF\xBC\x9A") == 0 ? 3 : 0;
	return colon != 0 && s.size() <= hour + colon + 5;
}
void UpdateText(const D2RL::PluginContext* c, bool inGame) {
	const TextPanel t = FindText(c);
	if (t.panel == D2RL::Widgets::InvalidHandle || t.below == D2RL::Widgets::InvalidHandle || t.game == D2RL::Widgets::InvalidHandle || t.gameRow == D2RL::Widgets::InvalidHandle) {
		OwnText = SplitNow = false;
		return;
	}
	OwnText = inGame;
	if (!OwnText) return;
	char raw[1024] {};
	std::uint32_t need = 0;
	D2RL::Widgets::State st {};
	const bool shown = widgets->getWidgetState(c, t.game, &st) == Ok && st.visible && widgets->getText(c, t.game, raw, sizeof(raw), &need) == Ok;
	LastText = shown ? raw : "";
	Show(c, t.gameRow, false);

	std::vector<std::string> lines;
	for (std::size_t at = 0; at < LastText.size();) {
		const std::size_t end = std::min(LastText.find('\n', at), LastText.size());
		if (end > at) lines.push_back(LastText.substr(at, end - at));
		at = end + 1;
	}
	const auto label = [](const char* name) { return Cfg.labels ? std::string(name) + ": " : std::string {}; };
	std::string clock, area, timer, above, below;
	if (!lines.empty() && IsClock(lines.front())) { clock = label("Clock") + lines.front(); lines.erase(lines.begin()); }
	if (!lines.empty() && Ctx->activeMod != nullptr && Ctx->activeMod[0] != '\0' && lines.back() == Ctx->activeMod) lines.back() = label("Mod") + lines.back();
	std::string name;
	if (SkorbisAreaName(name)) {
		const auto at = std::find_if(lines.begin(), lines.end(), [&](const std::string& l) { return l == name || l.rfind(name + " (", 0) == 0; });
		if (at != lines.end()) {
			*at = label("Area") + *at;
			if (SplitNow) { area = *at; lines.erase(at); }
		}
	}
	if (SplitNow) {
		if (SkorbisGameTimerText(timer)) clock += (clock.empty() ? "" : "     ") + label("Timer") + timer;
		above = area;
		if (!clock.empty()) above += (above.empty() ? "" : "\n") + clock;
	} else if (!clock.empty()) lines.insert(lines.begin(), clock);
	for (const auto& l : lines) below += l + "\n";   // like the game's text: one empty line at the end, the timer stands in it
	Write(c, t.infoRow, t.info, above);
	Write(c, t.belowRow, t.below, below);
}

// ---- terror zone lines + warnings (UI thread, after UpdateText) --------------------------------------------------------------------
struct SideItem { const char* holder; const char* inside; float above; };   // above: free UI units over it
constexpr SideItem SideItems[] = {{"SkMapSideZone", "TerrorZoneInfoText", 0}, {"SkMapSideHostile", "HostileWarning", 24}, {"SkMapSideGear", "DurabilityWarning", 24},
	{"SkMapSideAmmo", "QuantityWarning", 24}};
constexpr int SideCount = 4;
std::uint32_t SideMovedAt[SideCount] {}, SideMoves = 0;
// We only know where a thing stands after the game has placed it, so we move its holder by the difference. The game rounds to whole pixels:
// one pixel off has to count as right, or the thing jumps up and down for ever.
void PlaceSide(const D2RL::PluginContext* c) {
	const TextPanel text = FindText(c);
	const Handle side = Find(c, text.panel, "SkMapSide");
	D2RL::Widgets::LayoutRect own;
	D2RL::Widgets::Point origin {};
	float k = 1;
	if (!Layout(c, side, own) || !UiScale(c, origin, k)) return;
	const bool left = SmallNow && Cfg.zoneLeft && Cfg.corner == Corner::TopRight;
	const float unit = own.scale;
	const float right = own.x + own.width - 12 * unit;       // the right edge of the map text
	float belowY = own.y, leftY = 0, leftRight = 0;
	if (left) {
		leftRight = (Place0.l - origin.x) / k - 24 * unit;
		leftY = (Place0.t - origin.y) / k;
	}
	for (int i = 0; i < SideCount; ++i) {
		const Handle holder = Find(c, side, SideItems[i].holder);
		const Handle inside = Find(c, holder, SideItems[i].inside);
		D2RL::Widgets::State st {};
		D2RL::Widgets::LayoutRect now;
		if (inside == D2RL::Widgets::InvalidHandle || widgets->getWidgetState(c, inside, &st) != Ok || !Layout(c, inside, now) || now.height < 1) continue;
		bool shown = st.visible;   // a hidden one waits at its place, so it does not jump when it appears
		if (i == 0) {
			char some[8] {};
			std::uint32_t need = 0;
			if (widgets->getText(c, inside, some, sizeof(some), &need) == Ok && some[0] == '\0') shown = false;   // no terror zone now
		}
		const bool beside = left && i == 0;
		float& y = beside ? leftY : belowY;
		const float top = y + SideItems[i].above * unit;
		const float dx = ((beside ? leftRight : right) - (now.x + now.width)) / unit, dy = (top - now.y) / unit;
		if (shown) y = top + now.height;
		D2RL::Widgets::Rect rect {};
		if ((std::fabs(dx) * unit * k < 1.6f && std::fabs(dy) * unit * k < 1.6f) || Tick - SideMovedAt[i] < 3 || widgets->getWidgetRect(c, holder, &rect) != Ok) continue;
		rect.x += static_cast<std::int32_t>(std::lround(dx));
		rect.y += static_cast<std::int32_t>(std::lround(dy));
		if (widgets->setWidgetRect(c, holder, &rect) == Ok) ++SideMoves;
		SideMovedAt[i] = Tick;
	}
}

void Restore(const D2RL::PluginContext* c) {   // everything as the game has it
	Big = WasOpen = SmallNow = BigToo.on = Place0.on = false;
	const TextPanel t = FindText(c);
	if (t.panel != D2RL::Widgets::InvalidHandle) HideText(c, t);
	if (!Active || !SkorbisInWorld()) return;   // no map yet: see SetMode in Update
	Active = false;
	SetZoom(1.0f);
	SetClear(false);
	SetMode(OwnMode);
	if (auto* const p = MapPanel(); p != nullptr) Place(p, true);
}

auto LastStep() -> Step {
	if (SkorbisCfg(Sect, "start", "last") == "off") return Step::Off;
	const std::string last = SkorbisCfg(Sect, "last", "off");
	for (int i = 0; i < 5; ++i) if (last == StepNames[i]) return static_cast<Step>(i);
	return Step::Off;
}
void SaveStep() {
	ChangedAt = 0;
	const char* const name = StepNames[static_cast<int>(Now)];
	if (SkorbisCfg(Sect, "last", "off") != name) (void)SkorbisCfgSet(Sect, "last", name);
}

void Update(const D2RL::PluginContext* c) {
	++Tick;
	if (const int of = OtherLook.exchange(0); of != 0) (void)SkorbisCfgSet(Sect, of == 2 ? "both_look" : "big_look", (of == 2 ? Cfg.bothClear : Cfg.bigClear) ? "see_through" : "original");
	ReadSettings();
	SmallNow = BigToo.on = Place0.on = BackNow = false;
	LookOf.store(0);
	KeyOn.store(Cfg.enabled);
	std::uint64_t game = 0, counted = 0;
	D2RL::Panels::UiState ui {};
	ui.structSize = D2RL::Panels::UiStateSize;
	const std::uint64_t ms = SkorbisNowMs();
	if (!SkorbisGameClock(game, counted) || Panels->getUiState(c, &ui) != D2RL::Panels::Result::Success || ui.mode != D2RL::Panels::UiMode::Game) {
		Big = WasOpen = SplitNow = Settled = false;
		RunningSince = 0;
		if (ChangedAt != 0) SaveStep();
		return;
	}
	if (!Cfg.enabled) { Restore(c); return; }
	if (game != Game) { Game = game; Big = WasOpen = Settled = false; Now = LastStep(); }
	if (!SkorbisGameRunning()) RunningSince = 0;
	else if (RunningSince == 0) RunningSince = ms;
	const bool running = RunningSince != 0 && ms - RunningSince > 300;

	// open / closed and big / small
	const bool open = (ui.openStockPanels >> static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Automap) & 1) != 0;
	if (Cfg.round) {
		if (ChangedAt != 0 && ms - ChangedAt > 2000) SaveStep();
		if (!running) Settled = false;
		else if (Settled && open != (Now != Step::Off)) {   // the player opened or closed it just now
			Settled = false;
			if (open) Now = Step::Text;
			else if (ms - SpaceAt.load() < 400) Now = Step::Off;   // "clear screen"
			else if (ms - ClearKeyAt.load() >= 400) Now = Now == Step::Text ? Step::Small : Now == Step::Small ? Step::Big : Now == Step::Big ? Step::Both : Step::Off;
			++Switches;
			OpenTry = 0;
			ChangedAt = ms;
		}
		if (running && !Settled) {
			const bool want = Now != Step::Off;
			if (open == want) Settled = true;
			else if (ms - OpenTry > 250) {
				OpenTry = ms;
				if ((want ? Panels->openStockPanel : Panels->closeStockPanel)(c, D2RL::Panels::StockPanel::Automap) != D2RL::Panels::Result::Success) ++Refused;
			}
		}
	}
	if (Cfg.tabBig && running && !open) {
		if (WasOpen) {   // the player closed it just now
			Big = ms - ClearKeyAt.load() < 400 ? false : !Big;
			++Switches;
		}
		if (WasOpen || ms - OpenTry > 250) {
			OpenTry = ms;
			if (Panels->openStockPanel(c, D2RL::Panels::StockPanel::Automap) != D2RL::Panels::Result::Success) ++Refused;
		}
	}
	if (Cfg.round) Big = Now == Step::Big;
	else if (!Cfg.tabBig) Big = false;
	WasOpen = open && running;
	const bool mini = IsMini() != 0;
	if (!Active) OwnMode = mini ? (IsLeft() != 0 ? 1u : 2u) : 0u;
	// Only with a player in an area: when the game refuses a character ("Unable to enter game") it is in game mode for a moment,
	// but it has no map yet, and SetMode crashes there.
	if (mini == Big && SkorbisInWorld()) SetMode(Big ? 0u : 2u);
	Active = true;

	// the place
	const TextPanel text = FindText(c);
	SpaceFound = text.top != D2RL::Widgets::InvalidHandle && text.mid != D2RL::Widgets::InvalidHandle && text.info != D2RL::Widgets::InvalidHandle;
	Handle map = D2RL::Widgets::InvalidHandle;
	D2RL::Widgets::Point origin {};
	float k = 1;
	const float sw = ScreenW.load(), sh = ScreenH.load();
	SetClear(Big ? Cfg.bigClear : Cfg.clear);
	if (Big && open) LookOf.store(1);
	const bool ground = Big && open && Cfg.bigClear && Cfg.ground > 0;
	const auto onlyGround = [&] {
		if (!ground) return;
		const std::lock_guard<std::mutex> hold(Lock);
		Shown = {.ground = Cfg.ground, .at = ms, .groundCol = Cfg.groundCol};
		BackNow = true;
	};
	if (Big || !open || sh < 100 || widgets->findPanel(c, "AutoMap", &map) != Ok || !UiScale(c, origin, k)) { HideText(c, text); onlyGround(); return; }
	if (Cfg.round && Now == Step::Text) {   // only the text: the map stands outside the screen
		HideText(c, text);
		PlaceMap(c, map, -64, -64, 8, 8, origin, k);
		return;
	}
	const float px = sh / 1440.0f, size = std::floor(Cfg.size * px), high = std::floor(Cfg.high * px), mx = Cfg.x * px, my = Cfg.y * px;
	float l = 0, t = 0;
	bool placed = false;
	if (Cfg.corner == Corner::TopRight) {
		l = sw - size - 16 * px;   // the frame ends 13 from the edge of the window, like the Mini Views; the data mod puts the text there too
		t = 16 * px;
		const Handle use = Cfg.around ? text.mid : text.top;
		D2RL::Widgets::LayoutRect panel;   // of the empty widget: the text panel has no size of its own, so no bounds either
		if (SpaceFound && Layout(c, use, panel)) {
			SplitNow = Cfg.around;
			const auto side = static_cast<std::int32_t>(std::lround(size / k / panel.scale));
			const auto room = static_cast<std::int32_t>(std::lround((high + std::max(0.0f, my)) / k / panel.scale)) + (Cfg.around ? 30 : -42);   // the rows below have their own margins
			D2RL::Widgets::Rect gap {};
			if (widgets->getWidgetRect(c, use, &gap) == Ok && (gap.width != side || gap.height != room)) {
				gap.width = side;
				gap.height = room;
				(void)widgets->setWidgetRect(c, use, &gap);
			}
			Show(c, text.top, !Cfg.around);
			Show(c, text.mid, Cfg.around);
			D2RL::Widgets::LayoutRect space;
			if (Layout(c, use, space) && space.height > 1) t = origin.y + space.y * k + 8 * px;
		} else {
			HideText(c, text);
		}
		placed = true;
	}
	if (!placed) {
		HideText(c, text);
		const bool left = Cfg.corner != Corner::BottomRight, top = Cfg.corner == Corner::TopLeft;
		// below the mercenary portraits (there can be several beside each other); above the Mini Views
		l = left ? 16 * px : sw - size - 16 * px;
		t = top ? 156 * px : sh - high - (left ? 330 : 450) * px;
	}
	l = std::clamp(std::floor(l + mx), 0.0f, std::max(0.0f, sw - size));
	t = std::clamp(std::floor(t + my), 0.0f, std::max(0.0f, sh - high));
	Place0 = {true, l, t, l + size, t + high};
	SetZoom(Cfg.zoom);
	PlaceMap(c, map, l, t, size, high, origin, k);
	SmallNow = true;
	PlanSecond(c, map, k);
	if (BigToo.on) LookOf.store(2);
	const std::lock_guard<std::mutex> hold(Lock);
	Shown = {l, t, l + size, t + high, Cfg.dark, BigToo.on && Cfg.bothClear ? Cfg.ground : 0.0f, Cfg.frame, ms, Cfg.groundCol, Cfg.backCol, Cfg.frameCol};
	BackNow = true;
}

// ---- service "automap" (UI thread) ---------------------------------------------------------------------------------------------
auto __cdecl SecondMap(float* x, float* y, float* ratio) noexcept -> bool {
	if (!Ready || !BigToo.on || x == nullptr || y == nullptr || ratio == nullptr) return false;
	*x = static_cast<float>(BigToo.centre[0]);
	*y = static_cast<float>(BigToo.centre[1]);
	*ratio = BigToo.ratio;
	return true;
}
auto __cdecl SecondOpacity(float* four) noexcept -> bool {
	if (!Ready || !BigToo.on || four == nullptr) return false;
	if (Cfg.bothClear) std::fill(four, four + 4, 1.0f);
	else std::copy(OwnOpacity, OwnOpacity + 4, four);
	return true;
}
auto __cdecl RoomAboveText(float pixels) noexcept -> bool {
	if (!Ready || Ctx == nullptr || FindText(Ctx).top == D2RL::Widgets::InvalidHandle) return false;
	RoomAsked   = std::clamp(pixels, 0.0f, 600.0f);
	RoomAskedAt = SkorbisNowMs();
	return true;
}
const SkAutomap::Table Api {sizeof(SkAutomap::Table), SecondMap, SecondOpacity, RoomAboveText};
void Publish(const D2RL::PluginContext* context) {
	const D2RL::PluginCommunicationService* comm = nullptr;
	D2RL::PluginCommunication::PublishServiceRequest rq {};
	rq.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
	rq.name           = SkAutomap::ServiceName;
	rq.serviceVersion = SkAutomap::Version;
	rq.tableSize      = sizeof(SkAutomap::Table);
	rq.table          = &Api;
	if (context->QueryService(&comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)
		|| comm->publishService(context, &rq) != D2RL::PluginCommunication::Result::Success) context->LogInfo("Automap: service automap NOT published - marks of other plugins only on the small map.");
}

std::atomic_bool Queued {false};

void __cdecl Poll(const D2RL::PluginContext* context, void*) noexcept {
	Queued.store(false);
	UiThread = GetCurrentThreadId();
	Update(context);
	std::uint64_t game = 0, counted = 0;
	const bool inGame = SkorbisGameClock(game, counted);
	UpdateText(context, inGame);
	if (inGame) PlaceSide(context);
	if (!BackNow) {
		const std::lock_guard<std::mutex> hold(Lock);
		Shown.at = 0;
	}
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept {
	ScreenW.store(frame->screenWidth);
	ScreenH.store(frame->screenHeight);
	if (Queued.exchange(true)) return;
	if (threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

// below the game's UI: the map lines and every window draw over it
auto __cdecl OnBack(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept -> D2RL::Overlay::FrameResult {
	Back b;
	{
		const std::lock_guard<std::mutex> hold(Lock);
		b = Shown;
	}
	const bool fresh = b.at != 0 && SkorbisNowMs() - b.at <= 200;
	const SkDraw::Canvas k {context, Overlay, frame->canvas};
	if (fresh && b.ground > 0) SkDraw::Fill(k, 0, 0, frame->screenWidth, frame->screenHeight, SkDraw::Rgba(b.groundCol.r, b.groundCol.g, b.groundCol.b, b.ground));
	DrawSecond();   // on the ground, below the small map
	if (!fresh || (b.dark <= 0 && !b.frame)) return fresh && b.ground > 0 ? D2RL::Overlay::FrameResult::Drawn : D2RL::Overlay::FrameResult::Nothing;
	if (b.dark > 0) SkDraw::Fill(k, b.l, b.t, b.r, b.b, SkDraw::Rgba(b.backCol.r, b.backCol.g, b.backCol.b, b.dark));
	if (b.frame) {
		// like the Mini Views (gen_miniview_sprites.py): dark rim, gold body, dark rim = 1 + 2 + 1 at 2160 high
		const float body = std::max(1.0f, std::round(2.0f * frame->screenHeight / 2160.0f));
		const auto ring = [&](float in, float out, D2RL::Overlay::Color col) {   // in / out = distance from the map's edge
			SkDraw::Fill(k, b.l - out, b.t - out, b.r + out, b.t - in, col);
			SkDraw::Fill(k, b.l - out, b.b + in, b.r + out, b.b + out, col);
			SkDraw::Fill(k, b.l - out, b.t - in, b.l - in, b.b + in, col);
			SkDraw::Fill(k, b.r + in, b.t - in, b.r + out, b.b + in, col);
		};
		const SkModel::Colour rim = b.frameCol == SkModel::RgbOr("", FrameDefault) ? SkModel::Colour {83, 71, 48} : SkModel::Shade(b.frameCol, 0.576f, 0.0f);
		ring(0, 1, SkDraw::Rgba(rim.r, rim.g, rim.b));
		ring(1, 1 + body, SkDraw::Rgba(b.frameCol.r, b.frameCol.g, b.frameCol.b));
		ring(1 + body, 2 + body, SkDraw::Rgba(rim.r, rim.g, rim.b));
	}
	return D2RL::Overlay::FrameResult::Drawn;
}

// ---- console, Options > Extensions -----------------------------------------------------------------------------------------
void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	char line[420];
	if (!Ready) std::snprintf(line, sizeof(line), "skmap: %s", Status.c_str());
	else std::snprintf(line, sizeof(line), "skmap: %s; %s map (step %d, second map %s, drawn %u, %.2fx), fade mode %d, place %.0f,%.0f - %.0f,%.0f, screen %.0fx%.0f; game mode %u (own %u), text room %s, %s; %u switches, %u opens refused, %u moves",
		Cfg.enabled ? "on" : "off", SmallNow ? "small" : Big ? "big" : "no", static_cast<int>(Now), BigToo.on ? "on" : "off", SecondDrawn, BigToo.ratio,
		*reinterpret_cast<const std::int32_t*>(Ctx->exeBase + FadeData), Shown.l, Shown.t, Shown.r, Shown.b, ScreenW.load(), ScreenH.load(), IsMini(), OwnMode,
		SpaceFound ? "found" : "NOT found (data mod)", SplitNow ? "text around" : "text together", Switches, Refused, Moves);
	context->LogInfo(line);
	context->WriteConsoleMessage(line);
	if (!Ready) return;
	std::string shown = LastText;
	for (char& ch : shown) if (ch == '\n') ch = '|';
	context->LogInfo(("skmap: labels " + std::string(Cfg.labels ? "on" : "off") + ", own text " + (OwnText ? "on" : "off") + ", the game's text: " + shown).c_str());
	Handle map = D2RL::Widgets::InvalidHandle;
	(void)widgets->findPanel(context, "AutoMap", &map);
	const TextPanel text = FindText(context);
	D2RL::Widgets::Point origin {};
	float k = 0;
	(void)UiScale(context, origin, k);
	const struct { const char* name; Handle h; } all[] = {{"map", map}, {"text panel", text.panel}, {"room top", text.top}, {"room mid", text.mid}, {"info", text.info}, {"below", text.below}, {"game row", text.gameRow},
		{"side", Find(context, text.panel, "SkMapSide")}, {"zone holder", Find(context, text.panel, "SkMapSideZone")}, {"zone", Find(context, text.panel, "TerrorZoneInfoText")},
		{"hostile", Find(context, text.panel, "HostileWarning")}, {"gear holder", Find(context, text.panel, "SkMapSideGear")}, {"gear", Find(context, text.panel, "DurabilityWarning")},
		{"ammo", Find(context, text.panel, "QuantityWarning")}};
	for (const auto& a : all) {
		D2RL::Widgets::Rect r {};
		D2RL::Widgets::LayoutRect l;
		D2RL::Widgets::State st {};
		if (a.h != D2RL::Widgets::InvalidHandle) { (void)widgets->getWidgetRect(context, a.h, &r); (void)widgets->getWidgetState(context, a.h, &st); }
		const bool ok = Layout(context, a.h, l);
		std::snprintf(line, sizeof(line), "skmap: %s: rect %d,%d %dx%d, %s; bounds%s %.1f,%.1f %.1fx%.1f scale %.4f; pixels = %.1f,%.1f + units x %.4f", a.name, r.x, r.y, r.width, r.height,
			st.visible ? "visible" : "hidden", ok ? "" : " (none)", l.x, l.y, l.width, l.height, l.scale, origin.x, origin.y, k);
		context->LogInfo(line);
	}
}

auto SkmapCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		E("Map key (Tab)", Sect, "map_key", "round", {{"round", "The full round"}, {"big", "Small / big map"}, {"off", "Small map on / off"}}),
		X("Full round: no map, only the text, small map, big map, both."), X("Small / big map: one of the two is always there."),
		E("A new game starts", Sect, "start", "last", {{"last", "As you left it"}, {"off", "Without a map"}}),
		B("NPC names", Sect, "npc_names", "true"),
		H("Big map"),
		E("Look", Sect, "big_look", "original", {{"original", "Dark ground, clear lines"}, {"see_through", "See-through"}}),
		N("Dark ground", Sect, "ground_percent", "50", 0, 100, 5, U::Pct100, true),
		C("Ground colour", Sect, "ground_color", GroundDefault),
		E("Look with both maps", Sect, "both_look", "see_through", {{"original", "Dark ground, clear lines"}, {"see_through", "See-through"}}),
		X("A key changes the look too, at first Shift+Tab."),
		H("Small map"),
		E("Shape", Sect, "shape", "wide", {{"wide", "Wide"}, {"square", "Square"}}),
		N("Width", Sect, "size", "512", 200, 1000, 8, U::Px),
		N("Zoom", Sect, "zoom_percent", "100", 50, 200, 10, U::Pct100),
		B("Clear lines", Sect, "clear_lines", "true"),
		N("Dark background", Sect, "background_percent", "5", 0, 100, 5, U::Pct100),
		C("Background colour", Sect, "background_color", BackDefault),
		B("Frame", Sect, "frame", "true"),
		C("Frame colour", Sect, "frame_color", FrameDefault),
		E("Corner", Sect, "corner", "top_right", {{"top_right", "Top right"}, {"top_left", "Top left"}, {"bottom_right", "Bottom right"}, {"bottom_left", "Bottom left"}}),
		N("Move left / right", Sect, "move_x", "0", -1000, 1000, 10, U::Px),
		N("Move up / down", Sect, "move_y", "0", -1000, 1000, 10, U::Px),
		E("Map text", Sect, "text", "below", {{"below", "All below the map"}, {"around", "Above and below the map"}}),
		E("Terror Zone text", Sect, "zone_text", "below", {{"below", "Below the map"}, {"left", "Left of the map"}}),
		X("The map text makes room only in the top right corner."), X("Pixels are for a window 1440 high and grow with it."),
	};
}

auto InfoItems() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {X("Off:  Blood Moor (36)"), X("On:  Area: Blood Moor (36),  Clock: 20:35,"), X("Timer: 00:12:34,  Mod: your mod.")};
}

}  // namespace

auto SkorbisMapTextSplit() noexcept -> bool { return OwnText && SplitNow; }
auto SkorbisMapLabels() noexcept -> bool { return Ready && Cfg.labels; }

auto SmallMapInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Automap",
		.desc = "Small map, big map, both or only the text",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.dataPanel = "HUDWarnings",
		.dataWidget = "SkMapSpaceMid",
	});
	SkModel::RegisterSection({
		.name = "Game Info",
		.desc = "Names before the map text: \"Area:\", \"Clock:\"",
		.enSection = "game_info",
		.enKey = "labels",
		.enDefault = "false",
		.items = InfoItems,
		.dataPanel = "HUDWarnings",
		.dataWidget = "SkMapBelow",
	});
	ReadSettings();
	if (!context->RegisterConsoleCommand("skmap", SkmapCommand, "Skorbis: Automap state (place, size, big or small)."))
		context->LogInfo("Automap: console command skmap could not be registered.");
	if (context->QueryService(&Panels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceCloseStockPanelFieldEnd)
		|| context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceUnregisterListenerFieldEnd)
		|| !D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceUiToOverlayPointFieldEnd)) {
		Status = "off: needs D2RLoader 1.4.2 or newer";
	} else {
		Status = "on";
		for (const auto& w : Witnesses)   // two of them also prove the addresses we read and write: the exact bytes; the others are only called
			if (w.rva == IsMiniRva || w.rva == FadeRva ? !context->CheckExpectedBytes(w.rva, w.bytes, w.count) : !SkCall::May(context, w.rva, w.bytes, w.count)) Status = "off: the game code is different";
	}
	if (Status != "on") { context->LogInfo(("Automap: " + Status).c_str()); return false; }
	DrawMap   = reinterpret_cast<DrawMapFn>(context->exeBase + DrawMapRva);
	Project   = reinterpret_cast<ProjectFn>(context->exeBase + ProjectRva);
	Side      = reinterpret_cast<SideFn>(context->exeBase + SideRva);
	Custom    = reinterpret_cast<CustomFn>(context->exeBase + CustomRva);
	Setting   = reinterpret_cast<SettingFn>(context->exeBase + SettingRva);
	IsMini    = reinterpret_cast<IsMiniFn>(context->exeBase + IsMiniRva);
	IsLeft    = reinterpret_cast<IsLeftFn>(context->exeBase + IsLeftRva);
	SetMode   = reinterpret_cast<SetModeFn>(context->exeBase + SetModeRva);
	Place     = reinterpret_cast<PlaceFn>(context->exeBase + PlaceRva);
	FindPanel = reinterpret_cast<FindPanelFn>(context->exeBase + FindPanelRva);
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, 0, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		Status = "off: overlay callback refused";
		context->LogInfo(("Automap: " + Status).c_str());
		return false;
	}
	const D2RL::Overlay::FrameListenerRegistration back {.structSize = D2RL::Overlay::FrameListenerRegistrationSize, .flags = 0, .priority = 0, .reserved = 0,
		.phase = D2RL::Overlay::Phase::BeforeGameUi, .minIntervalMs = 0, .callback = OnBack, .userData = nullptr};
	if (Overlay->registerFrameListener(context, &back, &BackCb) != D2RL::Overlay::Result::Success)
		context->LogInfo("Automap: no drawing below the game's UI - no background and frame.");
	(void)SkInputAdd(OnInput, NoTyping);
	InstallNames();
	const D2RL::Input::ActionRegistration action {.structSize = D2RL::Input::ActionRegistrationSize, .flags = 0, .logicalId = "automap_look", .displayName = "Big map: dark ground",
		.category = "Skorbis", .defaultPrimary = {D2RL::Input::Key::Tab, D2RL::Input::Modifier::Shift}, .defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None},
		.callback = OnLookKey, .userData = nullptr};
	if (context->QueryService(&Keys) != D2RL::ServiceQueryResult::Success || Keys->registerAction(context, &action, &LookKey) != D2RL::Input::Result::Success)
		context->LogInfo("Automap: the key for the look of the big map could not be registered.");
	context->LogInfo(("Automap: NPC names " + NamesStatus + ".").c_str());
	Ready = true;
	Publish(context);
	context->LogInfo("Automap on (console skmap).");
	return true;
}

void SmallMapUnload() noexcept {
	if (Mut != nullptr && Ctx != nullptr && Transaction != D2RL::Mutations::InvalidTransactionHandle) (void)Mut->revertTransaction(Ctx, Transaction);
	Transaction = D2RL::Mutations::InvalidTransactionHandle;
	if (Keys != nullptr && LookKey != D2RL::Input::InvalidHandle) (void)Keys->unregisterAction(Ctx, LookKey);
	LookKey = D2RL::Input::InvalidHandle;
	if (Overlay == nullptr || Ctx == nullptr) return;
	if (FrameCb != D2RL::Overlay::InvalidCallbackHandle) (void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
	if (BackCb != D2RL::Overlay::InvalidListenerHandle) (void)Overlay->unregisterListener(Ctx, BackCb);
	FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	BackCb  = D2RL::Overlay::InvalidListenerHandle;
}
