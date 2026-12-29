// Skorbis UI Bundle - module "Mini Views" ([mini_views]).
//
// See-through, not clickable copies of item grids at the screen edges:
//   far left:  Charm Inventory (its page size: 5x4 / 10x4 / 6x6 / 10x6 / 10x8 / 10x12) at the bottom, Belt (4 x belt rows) above it
//   far right: Character Inventory (10x6) at the bottom, Horadric Cube (6x6) above it
// "Belt side" Right moves the Belt to the top of the right stack (the Belt is always the top view of its side).
// The Charm Inventory view needs our Charm Inventory module (charm_inventory.cpp) active: else no view and no setting.
// Our Charm Inventory window counts as a left window (like the game's own left windows).
// Each view is Off, On or "While key held": then it shows only while the hotkey "Show Mini Views" (Options > Controls > Skorbis, no
// default key) is down. It takes up space only then: the views above it move up, and down again on release. SDK InputService (press + release), no hook.
// Each view = optional dark fill + gold frame with dark cell lines + a gold label above it (left side left-aligned, right side
// right-aligned). Items: their real inventory picture ("Pictures", optional 35 % dark veil and dark-blue item backgrounds) or a
// quality-coloured box ("Tiles"; the belt then shows the signs of the ground labels in the Belt Notches colours).
//
// Everything is a game widget. The data mod (option "Mini views") writes pools SkMv<v>Fill / Grid / Frame / Veil / Lbl, T## (item
// backgrounds) and P## (pictures) per view v = C charm, B belt, I inventory, X cube - into HUDPanel AND into our own loader panel
// skorbis-ui-bundle/MiniViews (priority -50: above the automap, below the windows and their side art). The plugin registers that
// panel, keeps it open in game and uses it as the parent while its screen rect equals the HUD's; then an open window simply draws
// over the views ([mini_views] behind_windows = true). Otherwise the HUD pools are used and a side hides while a window is open there.
// Sprites: PANEL\Skorbis\minigrid_* / minigrid_own_* + miniframe_* (frame in an own colour) / minifill_* / miniveil_* / minitint_* / minitile_* (tools/gen_miniview_sprites.py), item
// pictures ITEMS\... (item_art.inc, tools/gen_item_art.py).
// SDK only, except the picture variant of rings, amulets, charms and jewels: one byte of the item data (SkorbisItemGfx,
// advanced_stats.cpp, through the stat book's byte-checked unit route; checked on 3.4.95032).
// Console "skmini": geometry, own panel state, open windows, items (+ the variant byte).

#include "bundle.h"
#include "item_art.inc"
#include "mod_files.h"
#include "settings_model.h"
#include "widget_tint.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

const char* const Sect = "mini_views";

using Clock = std::chrono::steady_clock;
using WH = D2RL::Widgets::WidgetHandle;
constexpr WH None = D2RL::Widgets::InvalidHandle;
const D2RL::PluginContext*    Ctx      = nullptr;
const D2RL::OverlayService*   Overlay  = nullptr;
const D2RL::PluginContext* UiCtx = nullptr;
const D2RL::InventoryService* InvSvc   = nullptr;
const D2RL::ItemService*      ItemSvc  = nullptr;
const D2RL::PanelService*     PanelSvc = nullptr;
const D2RL::InputService*     InputSvc = nullptr;
D2RL::Input::ActionHandle     ShowKey  = D2RL::Input::InvalidHandle;
std::atomic<std::uint32_t>    HeldKey {0};   // the virtual key that holds "Show Mini Views" down, 0 = not held
D2RL::Panels::RegistrationHandle MvPanel {};
bool MvRegistered = false;
constexpr const char* MvPanelName = "skorbis-ui-bundle/MiniViews";
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;

// layout units (= sprite pixels), shared with tools/gen_miniview_sprites.py. One gap (18 units = 12 px at 2560x1440) for the
// screen side, the screen bottom and between the stacked views. The label text sits ~15 units below the top of its 44-unit box,
// so with labels on the upper view moves LabelSlackU less. No size setting: the game draws a sprite at its own size (no stretch).
constexpr float CellU = 45.0f, FrameU = 4.0f, GapU = 18.0f, LabelH = 44.0f, LabelGap = 2.0f, LabelSlackU = 15.0f;
// hudpanelhd stands at the anchor 0.5 / 1 with the rect -1454 / -412, with a controller -1473 / -417: read from the HUD, these are only the start values
constexpr float HudBottomU = 412.0f;     // the screen bottom in HUD units
constexpr float HudCentreU = 1454.0f;    // the screen centre in HUD units
// with a controller the two statues stand further out: the views that fit beside them stand in the corners, the wide ones above them, just over the wings
constexpr float PadFreeU = 345.0f, PadWingsU = 325.0f, PadGapU = 6.0f;   // PadGapU: between the label of the cube and the inventory above it

enum class Show : int { Off, On, Key };
struct Settings {
	Show  charm = Show::Off, belt = Show::On, inv = Show::On, cube = Show::On;
	bool  enabled = true, labels = true, tiles = false, dim = true, itemBg = false;
	bool  behind = true;
	bool  beltRight = false;   // "Belt side": the Belt view on top of the right stack instead of the left one
	float opacity = 0.0f, offX = 0.0f, offY = 0.0f;
	SkModel::Colour frame {};     // FrameDefault = the picture as it is drawn
	std::array<SkModel::Colour, 8> notch {};   // tiles belt: Belt Notches colours (healing .. identify)
	std::uint32_t gen = 0xFFFFFFFF;
} Cfg;

const char* const NotchKeys[8] = {"healing_color", "mana_color", "rejuv_color", "thawing_color", "antidote_color", "stamina_color",
	"townportal_color", "identify_color"};
const char* const NotchDefaults[8] = {"220,40,40", "50,90,240", "170,60,220", "240,210,60", "60,200,70", "240,240,240", "60,110,255", "230,50,50"};

const char* const FrameDefault = "144,127,83";

auto ReadShow(const char* key) -> Show {   // "true" / "false" / "key"
	const std::string v = SkorbisCfg(Sect, key, "true");
	return v == "key" ? Show::Key : (v == "false" || v == "0" || v == "off" || v == "no" ? Show::Off : Show::On);
}
void ReadSettings() {
	Settings s;
	s.enabled = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	s.charm   = ReadShow("charm");
	s.belt    = ReadShow("belt");
	s.inv     = ReadShow("inventory");
	s.cube    = ReadShow("cube");
	s.labels  = SkorbisCfgBool(Sect, "show_labels", true);
	s.tiles   = SkorbisCfg(Sect, "style", "pictures") == "tiles";
	s.dim     = SkorbisCfgBool(Sect, "picture_dim", true);
	s.itemBg  = SkorbisCfgBool(Sect, "item_background", false);
	s.opacity = std::clamp(SkorbisCfgFloat(Sect, "opacity", 0.0f), 0.0f, 1.0f);   // 0 = no dark box
	s.offX    = SkorbisCfgFloat(Sect, "offset_x", 0.0f);
	s.offY    = SkorbisCfgFloat(Sect, "offset_y", 0.0f);
	s.behind  = SkorbisCfgBool(Sect, "behind_windows", true);
	s.beltRight = SkorbisCfg(Sect, "belt_side", "left") == "right";
	s.frame   = SkModel::RgbOr(SkorbisCfg(Sect, "frame_color", FrameDefault), FrameDefault);
	for (int k = 0; k < 8; ++k) s.notch[static_cast<std::size_t>(k)] = SkModel::RgbOr(SkorbisCfg("belt_notches", NotchKeys[k], NotchDefaults[k]), NotchDefaults[k]);
	s.gen = SkorbisCfgGeneration();
	Cfg = s;
}

enum View : int { VCharm = 0, VBelt, VInv, VCube, VCount };
constexpr char   ViewChar[4] = {'C', 'B', 'I', 'X'};
constexpr int    PoolSize[4] = {120, 16, 60, 36};   // charm: 10x12 = 120 small charms
constexpr bool   HasTint[4]  = {true, false, true, true};
constexpr const char* Labels[4] = {"Charm Inventory", "Belt", "Character Inventory", "Cube"};

auto Code3(std::uint32_t code) -> std::string {
	std::string s;
	for (int i = 0; i < 4; ++i) {
		const char c = static_cast<char>((code >> (8 * i)) & 0xFF);
		if (c != ' ' && c != 0) s += c;
	}
	return s;
}
auto BeltRowsByCode(std::uint32_t code) -> int {   // same table as belt_notches.cpp
	const std::string c = Code3(code);
	if (c == "lbl" || c == "vbl") return 2;
	if (c == "mbl" || c == "tbl") return 3;
	return 4;
}
// tiles belt: the drawn sign of the item, the one of the ground labels (tools/gen_belt_signs.py; red, tint = the colour of its kind in Belt Notches)
auto BeltSign(std::uint32_t code, SkModel::Colour& tint) -> std::string {
	const std::string c = Code3(code);
	int k = -1;
	if (c == "tsc") k = 6;
	else if (c == "isc") k = 7;
	else if (c == "rvs" || c == "rvl") k = 2;
	else if (c == "wms") k = 3;
	else if (c == "yps") k = 4;
	else if (c == "vps") k = 5;
	else if (c.size() == 3 && c[0] == 'h' && c[1] == 'p') k = 0;
	else if (c.size() == 3 && c[0] == 'm' && c[1] == 'p') k = 1;
	if (k < 0) return "PANEL\\Skorbis\\Notch_dot_other";
	tint = Cfg.notch[static_cast<std::size_t>(k)];
	return "PANEL\\Skorbis\\belt_sign_" + c;
}
auto QualityName(D2RL::Items::Quality q) -> const char* {
	switch (q) {
	case D2RL::Items::Quality::Unique:  return "unique";
	case D2RL::Items::Quality::Set:     return "set";
	case D2RL::Items::Quality::Rare:    return "rare";
	case D2RL::Items::Quality::Magic:   return "magic";
	case D2RL::Items::Quality::Crafted: return "crafted";
	default:                            return "normal";
	}
}

auto FindBase(const std::string& code) -> const SkArtBase* {
	for (const auto& b : SkArtBases)
		if (code == b.code) return &b;
	return nullptr;
}
template <std::size_t N>
auto FindOwn(const SkArtOwn (&table)[N], int id) -> const char* {
	for (const auto& o : table)
		if (o.id == id) return o.sprite;
	return nullptr;
}

// picture variant 0..n-1 (rings 5, amulets 3, charms 3, jewels 6); the first picture when the byte can't be read
auto VariantIndex(const D2RL::Items::ItemInfo& it, int n) -> int {
	if (n <= 1) return 0;
	const int g = SkorbisItemGfx(it.runtimeId);
	return g < 0 ? 0 : g % n;
}

// the three keys share one picture in the game; a data mod can give each its own (then it is used)
auto KeyPicture(const std::string& code) -> const char* {
	static const char* const Own[3] {"ITEMS\\misc\\key\\sk_key_terror", "ITEMS\\misc\\key\\sk_key_hate", "ITEMS\\misc\\key\\sk_key_destruction"};
	if (code != "pk1" && code != "pk2" && code != "pk3") return nullptr;
	static const bool there = [] {
		if (Overlay == nullptr || UiCtx == nullptr || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceLoadImageFieldEnd)) return false;
		D2RL::Overlay::ImageHandle image = D2RL::Overlay::InvalidImageHandle;
		if (Overlay->loadImage(UiCtx, "data/hd/global/ui/items/misc/key/sk_key_terror.sprite", 0, &image, nullptr) != D2RL::Overlay::Result::Success) return false;
		(void)Overlay->releaseImage(UiCtx, image);
		return true;
	}();
	return there ? Own[code[2] - '1'] : nullptr;
}

auto PictureOf(const D2RL::Items::ItemInfo& it) -> std::string {
	const std::string code = Code3(it.code);
	const SkArtBase* base = FindBase(code);
	const char* own = nullptr;
	if (it.qualityRecordId >= 0 && (it.stateFlags & D2RL::Items::ItemStateIdentified) != 0) {   // an unidentified one shows the plain picture, like in the inventory
		if (it.quality == D2RL::Items::Quality::Unique) own = FindOwn(SkArtUniques, it.qualityRecordId);
		else if (it.quality == D2RL::Items::Quality::Set) own = FindOwn(SkArtSets, it.qualityRecordId);
	}
	if (own != nullptr) return own;
	if (const char* key = KeyPicture(code); key != nullptr) return key;
	if (base == nullptr) return {};
	if (base->variants > 0) return std::string(base->sprite) + std::to_string(VariantIndex(it, base->variants) + 1);
	return base->sprite;
}

struct Item { int view, x, y, w, h; std::string picture, tile; int gfx = -2; std::string code; SkModel::Colour tint = SkModel::AsDrawn; };

struct Snapshot {
	bool valid = false;
	D2RL::Widgets::ScreenRect hud {};
	float bottom = HudBottomU, centre = HudCentreU;
	bool pad = false;                                 // the HUD of the controller
	int beltRows = 1;
	bool charm = false;   // the charm view is wanted and our Charm Inventory module is active
	int charmW = 10, charmH = 4;
	bool leftCovered = false, rightCovered = false;   // a window is open on that side
	bool held = false;                                // the "Show Mini Views" key is down
	bool behind = false;                              // parent = own panel under the windows + behind_windows on
	std::vector<Item> items;
};

// Every $LeftPanelAnchor / $RightPanelAnchor window of 3.4.95032 (AdvancedStatsPanel only opens with CharacterStatsPanel).
// Some only exist after their first open -> a missing one is looked up again every ~1.5 s.
constexpr const char* LeftPanels[] = {"BankExpansionLayout", "BankOriginalLayout", "CharacterStatsPanel", "HirelingInventoryPanel",
	"HoradricCubeLayout", "VendorPanelLayout", "QuestLogPanelExpansion", "QuestLogPanelOriginal", "WaypointsPanelExpansion",
	"WaypointsPanelOriginal", "PartyPanel", "TradeLayout", "HireMenuPanel", "ImbueItemsPanel", "ScrollOfInifuss",
	"skorbis-safeguards-bundle/VaultPanel", "skorbis-safeguards-bundle/VaultPad"};
constexpr const char* RightPanels[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout", "SkillsTreePanel"};
constexpr int NumLeft = static_cast<int>(std::size(LeftPanels)), NumRight = static_cast<int>(std::size(RightPanels)), NumCover = NumLeft + NumRight;
auto CoverName(int i) -> const char* { return i < NumLeft ? LeftPanels[i] : RightPanels[i - NumLeft]; }
std::array<WH, NumCover> CoverHandles = [] { std::array<WH, NumCover> a {}; a.fill(None); return a; }();
bool CoverLooked = false;
int  CoverRetry = 0;
auto AnyOpen(const D2RL::PluginContext* context, int from, int to) -> bool {
	for (int i = from; i < to; ++i) {
		D2RL::Widgets::State st {};
		if (CoverHandles[static_cast<std::size_t>(i)] != None
			&& widgets->getWidgetState(context, CoverHandles[static_cast<std::size_t>(i)], &st) == D2RL::Widgets::Result::Success && st.visible) return true;
	}
	return false;
}

struct Collect { std::vector<D2RL::Items::ItemInfo> list; };
auto CollectAll(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	if (item != nullptr) static_cast<Collect*>(user)->list.push_back(*item);
	return D2RL::Inventory::IterationAction::Continue;
}

auto ReadSnapshot(const D2RL::PluginContext* context, WH hud, Snapshot& s) -> bool {
	s = {};
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (InvSvc->getLocalPlayer(context, &player) != D2RL::Inventory::Result::Success) return false;
	if (widgets->getWidgetScreenRect(context, hud, &s.hud) != D2RL::Widgets::Result::Success || s.hud.width <= 0) return false;
	D2RL::Widgets::Rect place {};
	if (widgets->getWidgetRect(context, hud, &place) == D2RL::Widgets::Result::Success && place.x < 0 && place.y < 0) {
		s.centre = static_cast<float>(-place.x);
		s.bottom = static_cast<float>(-place.y);
		s.pad    = place.y < -static_cast<int>(HudBottomU);
	}
	D2RL::ItemHandle belt = D2RL::InvalidItemHandle;
	if (InvSvc->getEquippedItem(context, player, 8, &belt) == D2RL::Inventory::Result::Success && belt != D2RL::InvalidItemHandle) {
		D2RL::Items::ItemInfo info {};
		info.structSize = D2RL::Items::ItemInfoSize;
		if (ItemSvc->getItemInfo(context, belt, &info) == D2RL::Items::Result::Success) s.beltRows = BeltRowsByCode(info.code);
	}
	if (++CoverRetry >= 10 || !CoverLooked) {
		CoverRetry = 0;
		CoverLooked = true;
		for (int i = 0; i < NumCover; ++i) {
			auto& h = CoverHandles[static_cast<std::size_t>(i)];
			if (h == None && widgets->findPanel(context, CoverName(i), &h) != D2RL::Widgets::Result::Success) h = None;
		}
	}
	s.charm = Cfg.charm != Show::Off && CharmInventoryActive();
	CharmInventorySize(s.charmW, s.charmH);
	s.leftCovered  = AnyOpen(context, 0, NumLeft) || CharmInventoryOpen();   // our window is a loader panel: ask its module
	s.rightCovered = AnyOpen(context, NumLeft, NumCover);
	Collect all;
	D2RL::Inventory::ItemFilter filter {};
	filter.structSize    = D2RL::Inventory::ItemFilterSize;
	filter.containerMask = D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Inventory) | D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Cube)
		| D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Belt) | (s.charm ? D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::CustomPage) : 0u);
	InvSvc->forEachInventoryItem(context, player, &filter, CollectAll, &all);
	for (const auto& it : all.list) {
		Item m {};
		m.w = m.h = 1;
		switch (it.container) {
		case D2RL::Items::ItemContainer::Belt:
			if (it.x < 0 || it.x >= 16) continue;
			m.view = VBelt; m.x = it.x % 4; m.y = it.x / 4;   // row 0 = the HUD row = BOTTOM of the view (flipped in Apply)
			m.tile = BeltSign(it.code, m.tint);
			break;
		case D2RL::Items::ItemContainer::Inventory:  m.view = VInv; break;
		case D2RL::Items::ItemContainer::Cube:       m.view = VCube; break;
		case D2RL::Items::ItemContainer::CustomPage: m.view = VCharm; break;
		default: continue;
		}
		if (m.view != VBelt) {
			if (it.x < 0 || it.y < 0) continue;
			SkorbisItemSize(it.code, m.w, m.h);
			m.x = it.x; m.y = it.y;
			m.tile = std::string("PANEL\\Skorbis\\minitile_") + QualityName(it.quality) + "_" + std::to_string(std::clamp(m.w, 1, 2))
				+ "x" + std::to_string(std::clamp(m.h, 1, 4));
		}
		m.picture = PictureOf(it);
		m.code = Code3(it.code);
		const SkArtBase* b = FindBase(m.code);
		if (b != nullptr && b->variants > 0) m.gfx = SkorbisItemGfx(it.runtimeId);
		s.items.push_back(std::move(m));
	}
	s.valid = true;
	return true;
}

// ---- geometry (HUD layout units) ----------------------------------------------------------------------------
struct Box { bool on = false; float l = 0, t = 0; int cols = 0, rows = 0; float cell = 0, frame = 0; bool right = false; };

void Layout(const Snapshot& s, std::array<Box, 4>& box) {
	const float u  = s.hud.width / 2952.0f;               // screen px per HUD unit
	const float sl = -s.hud.x / u;                        // screen left edge in HUD units
	const float sr = s.hud.x / u + 2.0f * s.centre;       // screen right edge (the HUD is anchored at the screen centre)
	const float c = CellU, f = FrameU;
	const float ox = Cfg.offX / u, oy = Cfg.offY / u;
	const float gap = GapU;
	const float label = Cfg.labels ? (LabelH - LabelSlackU) + LabelGap : 0.0f;   // space a label takes between the views
	box[VCharm] = {s.charm, 0, 0, s.charmW, s.charmH, c, f, false};
	box[VBelt]  = {Cfg.belt != Show::Off, 0, 0, 4, s.beltRows, c, f, Cfg.beltRight};
	box[VInv]   = {Cfg.inv != Show::Off, 0, 0, 10, 6, c, f, true};
	box[VCube]  = {Cfg.cube != Show::Off, 0, 0, 6, 6, c, f, true};
	// a key view takes up space only while the key is down: the views above it sit lower without it
	const Show show[4] = {Cfg.charm, Cfg.belt, Cfg.inv, Cfg.cube};   // = View order
	for (std::size_t v = 0; v < 4; ++v) if (show[v] == Show::Key && !s.held) box[v].on = false;
	// a covered side keeps its geometry (nothing jumps) but is drawn off - unless the views sit in the own panel under the windows
	const bool hideLeft = s.leftCovered && !s.behind, hideRight = s.rightCovered && !s.behind;
	// bottom-up per side; the Belt is always the top view of its side ("Belt side" Left / Right), but not with a controller (see above)
	const std::array<View, 3> leftStack {VCharm, Cfg.beltRight ? VCount : VBelt, VCount};
	const std::array<View, 3> rightStack {VInv, VCube, Cfg.beltRight ? VBelt : VCount};
	for (const auto& stack : {leftStack, rightStack}) {
		float y = s.bottom - gap + oy;
		const auto wide = [&](View v) { return s.pad && static_cast<float>(box[v].cols) * c + 2 * f + gap > PadFreeU; };
		std::array<View, 3> order = stack;
		std::stable_partition(order.begin(), order.end(), [&](View v) { return v != VCount && !wide(v); });   // with a controller the small ones first
		for (View v : order) {
			if (v == VCount) continue;
			Box& b = box[v];
			if (!b.on) continue;
			if (wide(v)) y = std::min(y + (b.right && y < s.bottom - gap + oy ? gap - PadGapU : 0.0f), s.bottom - gap + oy - PadWingsU);
			const float w = b.cols * c + 2 * f, h = b.rows * c + 2 * f;
			b.t = y - h;
			b.l = b.right ? sr - gap - ox - w : sl + gap + ox;
			y = b.t - label - gap;
		}
	}
	for (auto& b : box) if (b.right ? hideRight : hideLeft) b.on = false;
}

// ---- widgets ------------------------------------------------------------------------------------------------
// Handles are looked up lazily (only for widgets actually shown) and kept; a fresh lookup only after the parent changes or a
// setter fails (UI rebuild).
constexpr int MaxHandles = 600;
struct WState { std::string name; WH h = None; bool tried = false; std::string file; D2RL::Widgets::Rect box {}; bool shown = false; std::string text; SkModel::Colour tint = SkModel::AsDrawn; };
struct Pool {
	WH hud = None;
	std::array<WState, 4> fill, grid, frame, label, veil;   // frame: only for a frame in an own colour
	WState beltLabelR;   // right-aligned copy of the Belt label for "Belt side" Right
	std::array<std::vector<WState>, 4> tint, pic;
	bool ok = false, broken = false;
	int  handles = 0;
} P;
std::atomic_bool WidgetsFound {false};
std::atomic<int> HandleCount {0};
std::atomic_bool PollQueued {false};
Clock::time_point LastPoll {};
std::mutex LogLock;
Snapshot   LastSnap;

auto Rect(float l, float t, float w, float h) -> D2RL::Widgets::Rect {
	return {static_cast<int32_t>(std::lround(l)), static_cast<int32_t>(std::lround(t)), static_cast<int32_t>(std::lround(w)), static_cast<int32_t>(std::lround(h))};
}
bool SameRect(const D2RL::Widgets::Rect& a, const D2RL::Widgets::Rect& b) { return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height; }

auto Ensure(WState& w) -> bool {
	if (w.h != None) return true;
	if (w.tried || P.handles >= MaxHandles) return false;
	w.tried = true;
	if (widgets->findWidget(UiCtx, P.hud, w.name.c_str(), &w.h) != D2RL::Widgets::Result::Success) { w.h = None; return false; }
	++P.handles;
	HandleCount.store(P.handles);
	w.shown = false;   // unknown state -> the first Show sets visible explicitly
	(void)widgets->setWidgetVisible(UiCtx, w.h, false);
	return true;
}
void Check(D2RL::Widgets::Result r) { if (r != D2RL::Widgets::Result::Success) P.broken = true; }

void Hide(const D2RL::PluginContext* context, WState& w) {
	if (w.h == None || !w.shown) return;
	Check(widgets->setWidgetVisible(context, w.h, false));
	w.shown = false;
}
void ShowImage(const D2RL::PluginContext* context, WState& w, const std::string& file, const D2RL::Widgets::Rect& box, const SkModel::Colour& tint = SkModel::AsDrawn) {
	if (!Ensure(w)) return;
	if (file != w.file || !SameRect(box, w.box)) {
		Check(widgets->setWidgetRect(context, w.h, &box));
		Check(widgets->setImageSprite(context, w.h, file.c_str(), &box));
		w.file = file; w.box = box;
	}
	if (!(tint == w.tint)) { (void)SkTint(context, widgets, w.h, tint.r, tint.g, tint.b); w.tint = tint; }
	if (!w.shown) { Check(widgets->setWidgetVisible(context, w.h, true)); w.shown = true; }
}
void ShowText(const D2RL::PluginContext* context, WState& w, const char* text, const D2RL::Widgets::Rect& box) {
	if (!Ensure(w)) return;
	if (!SameRect(box, w.box)) { Check(widgets->setWidgetRect(context, w.h, &box)); w.box = box; }
	if (w.text != text) { Check(widgets->setText(context, w.h, text)); w.text = text; }
	if (!w.shown) { Check(widgets->setWidgetVisible(context, w.h, true)); w.shown = true; }
}

// New pool (first poll, a new parent, or a failed setter = the UI was rebuilt). Only the names are set here.
auto Reset(const D2RL::PluginContext* context, WH parent) -> bool {
	P = Pool {};
	P.hud = parent;
	UiCtx = context;
	char name[32];
	for (int v = 0; v < 4; ++v) {
		const std::size_t vi = static_cast<std::size_t>(v);
		std::snprintf(name, sizeof(name), "SkMv%cFill", ViewChar[v]); P.fill[vi].name = name;
		std::snprintf(name, sizeof(name), "SkMv%cGrid", ViewChar[v]); P.grid[vi].name = name;
		std::snprintf(name, sizeof(name), "SkMv%cFrame", ViewChar[v]); P.frame[vi].name = name;
		std::snprintf(name, sizeof(name), "SkMv%cLbl", ViewChar[v]);  P.label[vi].name = name;
		if (v == VBelt) P.beltLabelR.name = "SkMvBLblR";
		std::snprintf(name, sizeof(name), "SkMv%cVeil", ViewChar[v]); P.veil[vi].name = name;
		P.pic[vi].resize(static_cast<std::size_t>(PoolSize[v]));
		P.tint[vi].resize(HasTint[v] ? static_cast<std::size_t>(PoolSize[v]) : 0);
		for (int i = 0; i < PoolSize[v]; ++i) {
			std::snprintf(name, sizeof(name), "SkMv%cP%02d", ViewChar[v], i); P.pic[vi][static_cast<std::size_t>(i)].name = name;
			if (HasTint[v]) { std::snprintf(name, sizeof(name), "SkMv%cT%02d", ViewChar[v], i); P.tint[vi][static_cast<std::size_t>(i)].name = name; }
		}
	}
	P.ok = Ensure(P.grid[VInv]) || Ensure(P.grid[VBelt]);   // the data mod's widgets are there
	return P.ok;
}

void HideAll(const D2RL::PluginContext* context) {
	for (std::size_t v = 0; v < 4; ++v) {
		Hide(context, P.fill[v]); Hide(context, P.grid[v]); Hide(context, P.frame[v]); Hide(context, P.label[v]); Hide(context, P.veil[v]); Hide(context, P.beltLabelR);
		for (auto& w : P.pic[v]) Hide(context, w);
		for (auto& w : P.tint[v]) Hide(context, w);
	}
}

void Apply(const D2RL::PluginContext* context, const Snapshot& s) {
	if (!Cfg.enabled || !s.valid) { HideAll(context); return; }
	std::array<Box, 4> box;
	Layout(s, box);
	// fill sprites exist for alpha 40 / 60 / 70 / 80 / 90 / 100 %
	int alpha = std::clamp(static_cast<int>(std::lround((Cfg.opacity + 0.30f) * 10.0f)), 4, 10);
	if (alpha == 5) alpha = 6;
	std::array<int, 4> used {}, tintUsed {};
	for (int v = 0; v < 4; ++v) {
		const Box& b = box[static_cast<std::size_t>(v)];
		const std::size_t vi = static_cast<std::size_t>(v);
		if (!b.on) { Hide(context, P.fill[vi]); Hide(context, P.grid[vi]); Hide(context, P.frame[vi]); Hide(context, P.label[vi]); Hide(context, P.veil[vi]); continue; }
		const std::string vname = v == VCharm ? "charm_" + std::to_string(b.cols) + "x" + std::to_string(b.rows) : v == VInv ? "inv" : v == VCube ? "cube" : "belt" + std::to_string(b.rows);
		const float w = b.cols * b.cell + 2 * b.frame, h = b.rows * b.cell + 2 * b.frame;
		const auto cells = Rect(b.l + b.frame, b.t + b.frame, b.cols * b.cell, b.rows * b.cell);
		if (Cfg.opacity < 0.05f) Hide(context, P.fill[vi]);   // "Dark box" 0 = only the grid and the items on the world
		else ShowImage(context, P.fill[vi], "PANEL\\Skorbis\\minifill_" + vname + "_" + std::to_string(alpha), cells);
		// a frame in an own colour: the grid with a black frame, over it a red one with the colour (its rim is see-through = the dark shade)
		const bool own = !(Cfg.frame == SkModel::RgbOr("", FrameDefault)) && Ensure(P.frame[vi]);
		ShowImage(context, P.grid[vi], (own ? "PANEL\\Skorbis\\minigrid_own_" : "PANEL\\Skorbis\\minigrid_") + vname, Rect(b.l, b.t, w, h));
		if (own) ShowImage(context, P.frame[vi], "PANEL\\Skorbis\\miniframe_" + vname, Rect(b.l, b.t, w, h), Cfg.frame);
		else Hide(context, P.frame[vi]);
		if (Cfg.dim && !Cfg.tiles) ShowImage(context, P.veil[vi], "PANEL\\Skorbis\\miniveil_" + vname, cells);
		else Hide(context, P.veil[vi]);
		// the Belt label widget is left-aligned; on the right side its right-aligned copy is used
		WState& lbl = v == VBelt && b.right ? P.beltLabelR : P.label[vi];
		if (v == VBelt) Hide(context, b.right ? P.label[vi] : P.beltLabelR);
		if (Cfg.labels) {
			const float lh = LabelH, lw = 700.0f;
			ShowText(context, lbl, Labels[v], Rect(b.right ? b.l + w - lw : b.l, b.t - LabelGap - lh, lw, lh));
		} else {
			Hide(context, lbl);
		}
	}
	if (!box[VBelt].on) Hide(context, P.beltLabelR);
	for (const auto& m : s.items) {
		const std::size_t vi = static_cast<std::size_t>(m.view);
		const Box& b = box[vi];
		if (!b.on || m.x + m.w > b.cols || m.y + m.h > b.rows || used[vi] >= PoolSize[m.view]) continue;
		const int vy = m.view == VBelt ? b.rows - 1 - m.y : m.y;   // the belt fills bottom-up like the game's belt pop-up
		const float l = b.l + b.frame + m.x * b.cell, t = b.t + b.frame + vy * b.cell;
		const float cw = m.w * b.cell, ch = m.h * b.cell;
		if (Cfg.tiles) {
			if (m.view == VBelt) {
				const float d = m.tint == SkModel::AsDrawn ? b.cell * 0.42f : 41.0f;   // the dot of anything else, a sign
				ShowImage(context, P.pic[vi][static_cast<std::size_t>(used[vi]++)], m.tile, Rect(l + (cw - d) / 2, t + (ch - d) / 2, d, d), m.tint);
			} else {
				const float in = 2.0f;
				ShowImage(context, P.pic[vi][static_cast<std::size_t>(used[vi]++)], m.tile, Rect(l + in, t + in, cw - 2 * in, ch - 2 * in));
			}
			continue;
		}
		if (m.picture.empty()) continue;
		const float in = 1.0f;
		ShowImage(context, P.pic[vi][static_cast<std::size_t>(used[vi]++)], m.picture, Rect(l + in, t + in, cw - 2 * in, ch - 2 * in));
	}
	// dark blue item backgrounds (drawn under the pictures - layout order)
	if (!Cfg.tiles && Cfg.itemBg) {
		for (const auto& m : s.items) {
			const std::size_t vi = static_cast<std::size_t>(m.view);
			const Box& b = box[vi];
			if (!HasTint[m.view] || !b.on || m.x + m.w > b.cols || m.y + m.h > b.rows || tintUsed[vi] >= PoolSize[m.view]) continue;
			const float in = 2.0f;
			ShowImage(context, P.tint[vi][static_cast<std::size_t>(tintUsed[vi]++)],
				"PANEL\\Skorbis\\minitint_" + std::to_string(std::clamp(m.w, 1, 2)) + "x" + std::to_string(std::clamp(m.h, 1, 4)),
				Rect(b.l + b.frame + m.x * b.cell + in, b.t + b.frame + m.y * b.cell + in, m.w * b.cell - 2 * in, m.h * b.cell - 2 * in));
		}
	}
	for (std::size_t v = 0; v < 4; ++v) {
		for (std::size_t i = static_cast<std::size_t>(used[v]); i < P.pic[v].size(); ++i) Hide(context, P.pic[v][i]);
		for (std::size_t i = static_cast<std::size_t>(tintUsed[v]); i < P.tint[v].size(); ++i) Hide(context, P.tint[v][i]);
	}
}

// A UI rebuild (e.g. Large Font Mode + Apply) recreates our widgets at their LAYOUT rects with the same panel handle, so the cache
// would keep every setter from running. Every poll compares the real rect of each shown grid with the one we set.
auto PoolIsStale(const D2RL::PluginContext* context) -> bool {
	for (const auto& w : P.grid) {
		if (w.h == None || !w.shown) continue;
		D2RL::Widgets::Rect r {};
		if (widgets->getWidgetRect(context, w.h, &r) != D2RL::Widgets::Result::Success) return true;
		if (!SameRect(r, w.box)) return true;
	}
	return false;
}
std::atomic<int> Rebuilds {0};
int  PollNo = 0, StaleWindowStart = 0, StaleInWindow = 0;
bool StaleCheckOff = false;   // safety: 6 hits within 40 polls = the rects never match here -> stop checking (logged)

// The own panel: opened while in game (the game may close it, e.g. on a new game -> opened again, at most every ~1.5 s). Usable
// only while its screen rect equals HUDPanel's (the pools' rects are HUD units). A missing layout or a rect mismatch = given up
// for this run (logged once) -> the HUD pools.
int  MvTry = 0, MvAway = 0;   // MvAway: polls in a row with another place than the HUD (while the game changes between mouse and controller)
bool MvBad = false, MvInUse = false;
std::string MvState = "not registered";
void MvGiveUp(const D2RL::PluginContext* context, const char* why) {
	MvBad = true;
	MvState = why;
	char line[240];
	std::snprintf(line, sizeof(line), "Mini Views: own panel %s - %s; the views stay in the HUD (hidden under windows).", MvPanelName, why);
	context->LogWarn(line);
	if (PanelSvc != nullptr) (void)PanelSvc->closePanel(context, MvPanel);
}
auto OwnPanel(const D2RL::PluginContext* context, WH hud, WH& out) -> bool {
	if (!MvRegistered || MvBad) return false;
	D2RL::Panels::PanelInfo info {};
	info.structSize = D2RL::Panels::PanelInfoSize;
	if (PanelSvc->getPanelInfo(context, MvPanel, &info) != D2RL::Panels::Result::Success) { MvState = "no panel info"; return false; }
	if (info.presentationState != D2RL::Panels::PresentationState::Open) {
		if (MvTry++ % 10 != 0) return false;
		const auto r = PanelSvc->openPanel(context, MvPanel);
		if (r == D2RL::Panels::Result::NotFound) { MvGiveUp(context, "layout missing or invalid (data mod)"); return false; }
		if (r != D2RL::Panels::Result::Success) {
			MvState = "open failed " + std::to_string(static_cast<unsigned>(r));
			return false;
		}
	}
	MvTry = 0;
	WH h = None;
	if (widgets->findPanel(context, MvPanelName, &h) != D2RL::Widgets::Result::Success) { MvState = "open, findPanel failed"; return false; }
	D2RL::Widgets::ScreenRect a {}, b {};
	if (widgets->getWidgetScreenRect(context, hud, &a) != D2RL::Widgets::Result::Success
		|| widgets->getWidgetScreenRect(context, h, &b) != D2RL::Widgets::Result::Success) { MvState = "open, no screen rect"; return false; }
	if (std::fabs(a.x - b.x) > 2 || std::fabs(a.y - b.y) > 2 || std::fabs(a.width - b.width) > 2 || std::fabs(a.height - b.height) > 2) {
		if (++MvAway < 20) { MvState = "open, not at the HUD's place yet"; return false; }
		char why[160];
		std::snprintf(why, sizeof(why), "screen rect %.0f,%.0f %.0fx%.0f differs from the HUD's %.0f,%.0f %.0fx%.0f", b.x, b.y, b.width, b.height, a.x, a.y, a.width, a.height);
		MvGiveUp(context, why);
		return false;
	}
	MvAway = 0;
	MvState = "open, in use";
	out = h;
	return true;
}

// "Show Mini Views": the loader reports press and release. A release can get lost (Alt + Tab while it is down), so the key itself is
// checked too on every poll.
auto KeyHeld() -> bool {
	const std::uint32_t k = HeldKey.load();
	if (k == 0) return false;
	if ((GetAsyncKeyState(static_cast<int>(k)) & 0x8000) != 0) return true;
	HeldKey.store(0);
	return false;
}
// the first 6 presses / releases in the log: which views the game shows now (for bug reports)
void LogKey(const D2RL::PluginContext* context, bool held) {
	static bool last = false;
	static int  lines = 0;
	if (held == last) return;
	last = held;
	if (lines >= 6) return;
	++lines;
	std::string t = held ? "Mini Views: key down, shown:" : "Mini Views: key up, shown:";
	for (std::size_t v = 0; v < 4; ++v) {
		D2RL::Widgets::State st {};
		if (P.grid[v].h != None && widgets->getWidgetState(context, P.grid[v].h, &st) == D2RL::Widgets::Result::Success && st.visible) t += std::string(" ") + Labels[v] + ",";
	}
	if (t.back() == ',') t.pop_back(); else t += " none";
	context->LogInfo(t.c_str());
}
void __cdecl PollUi(const D2RL::PluginContext* context, void*) noexcept {
	PollQueued.store(false);
	if (Cfg.gen != SkorbisCfgGeneration()) ReadSettings();
	WH hud = None;
	if (widgets->findPanel(context, "HUDPanel", &hud) != D2RL::Widgets::Result::Success) return;
	++PollNo;
	WH parent = hud;
	const bool inPanel = Cfg.enabled && OwnPanel(context, hud, parent);
	if (P.ok && !P.broken && parent != P.hud) HideAll(context);   // switching parents: the old pool must not stay on screen
	if (P.ok && !P.broken && !StaleCheckOff && PoolIsStale(context)) {
		if (PollNo - StaleWindowStart > 40) { StaleWindowStart = PollNo; StaleInWindow = 0; }
		if (++StaleInWindow >= 6) { StaleCheckOff = true; context->LogWarn("Mini Views: the rebuild check fired 6 times in a few seconds - switched off (rects never match)."); }
		P.broken = true;
	}
	if (!P.ok || parent != P.hud || P.broken) {
		const bool again = P.ok && parent == P.hud;
		if (!Reset(context, parent)) {
			if (!inPanel) { WidgetsFound.store(false); return; }
			MvGiveUp(context, "no SkMv widgets in the panel layout");
			parent = hud;
			if (!Reset(context, hud)) { WidgetsFound.store(false); return; }
		}
		WidgetsFound.store(true);
		if (again) {
			char line[96];
			std::snprintf(line, sizeof(line), "Mini Views: the game rebuilt its UI (%d) - widgets looked up again.", Rebuilds.fetch_add(1) + 1);
			context->LogInfo(line);
		}
	}
	MvInUse = parent != hud;
	Snapshot s;
	ReadSnapshot(context, hud, s);
	s.behind = MvInUse && Cfg.behind;
	s.held = KeyHeld();
	Apply(context, s);
	LogKey(context, s.held);
	std::lock_guard<std::mutex> g(LogLock);
	LastSnap = std::move(s);
}

auto __cdecl ShowKeyEvent(const D2RL::PluginContext* context, const D2RL::Input::ActionEvent* e, void*) noexcept -> D2RL::Input::ActionResult {
	if (e == nullptr || !D2RL::Input::HasActionEventField(e, D2RL::Input::ActionEventRequiredSize) || !Cfg.enabled) return D2RL::Input::ActionResult::Ignored;
	HeldKey.store(e->kind == D2RL::Input::ActionEventKind::Pressed ? static_cast<std::uint32_t>(e->binding.key) : 0u);
	if (!PollQueued.exchange(true) && threads->runOnUiThread(context, PollUi, nullptr) != D2RL::Threads::Result::Success) PollQueued.store(false);   // at once
	return D2RL::Input::ActionResult::Handled;
}
auto KeyIsSet() -> bool {
	if (InputSvc == nullptr || ShowKey == D2RL::Input::InvalidHandle) return false;
	for (const auto slot : {D2RL::Input::BindingSlot::Primary, D2RL::Input::BindingSlot::Secondary}) {
		D2RL::Input::Binding b {};
		if (InputSvc->getBinding(Ctx, ShowKey, slot, &b) == D2RL::Input::Result::Success && b.key != D2RL::Input::Key::None) return true;
	}
	return false;
}

// The overlay frame callback only ticks the UI-thread poll (nothing is drawn by the overlay).
void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept {
	if (frame == nullptr) return;
	const auto now = Clock::now();
	if (now - LastPoll > std::chrono::milliseconds(150) && !PollQueued.exchange(true)) {
		LastPoll = now;
		if (threads->runOnUiThread(context, PollUi, nullptr) != D2RL::Threads::Result::Success) PollQueued.store(false);
	}
}

// ---- console ------------------------------------------------------------------------------------------------
void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	Snapshot s;
	{
		std::lock_guard<std::mutex> g(LogLock);
		s = LastSnap;
	}
	char line[320];
	if (!s.valid) { context->LogInfo(WidgetsFound.load() ? "skmini: no local player yet" : "skmini: the SkMv widgets are missing (D2RMM data mod option \"Mini views\" off?)"); return; }
	std::array<Box, 4> box;
	Layout(s, box);
	std::snprintf(line, sizeof(line), "skmini: %s, style %s, dark box %.2f, nudge %.0f/%.0f, belt rows %d, items %zu, handles %d, UI rebuilds %d",
		Cfg.enabled ? "on" : "off", Cfg.tiles ? "tiles" : "pictures", Cfg.opacity, Cfg.offX, Cfg.offY, s.beltRows, s.items.size(), HandleCount.load(), Rebuilds.load());
	context->LogInfo(line);
	std::snprintf(line, sizeof(line), "  own panel: %s (parent %s), behind_windows %d -> under windows %d; covered left %d right %d",
		MvState.c_str(), MvInUse ? "MiniViews panel" : "HUDPanel", Cfg.behind ? 1 : 0, s.behind ? 1 : 0, s.leftCovered ? 1 : 0, s.rightCovered ? 1 : 0);
	context->LogInfo(line);
	for (int i = 0; i < NumCover; ++i) {
		D2RL::Widgets::State st {};
		const WH h = CoverHandles[static_cast<std::size_t>(i)];
		if (h != None && widgets->getWidgetState(context, h, &st) == D2RL::Widgets::Result::Success && st.visible) {
			std::snprintf(line, sizeof(line), "  open window: %s", CoverName(i));
			context->LogInfo(line);
		}
	}
	for (int v = 0; v < 4; ++v) {
		const Box& b = box[static_cast<std::size_t>(v)];
		std::snprintf(line, sizeof(line), "  %s: %s at %.0f,%.0f (%dx%d) HUD units", Labels[v], b.on ? "on" : "off", b.l, b.t, b.cols, b.rows);
		context->LogInfo(line);
	}
	for (const auto& m : s.items) {
		if (m.gfx == -2) std::snprintf(line, sizeof(line), "  %c %d,%d %dx%d %s %s", ViewChar[m.view], m.x, m.y, m.w, m.h, m.code.c_str(), m.picture.c_str());
		else std::snprintf(line, sizeof(line), "  %c %d,%d %dx%d %s %s (variant byte %d)", ViewChar[m.view], m.x, m.y, m.w, m.h, m.code.c_str(), m.picture.c_str(), m.gfx);
		context->LogInfo(line);
	}
}

auto SkminiCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	SkorbisCfgReload();
	ReadSettings();
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<SkModel::Item> v;
	const auto view = [](const char* label, const char* key) { return E(label, Sect, key, "true", {{"false", "Off"}, {"true", "On"}, {"key", "While key held"}}); };
	bool wantsKey = false;   // red note: a view waits for the key but none is set
	for (const char* key : {"charm", "belt", "inventory", "cube"}) wantsKey = wantsKey || ReadShow(key) == Show::Key;
	if (CharmInventoryActive()) v.push_back(view("Charm Inventory", "charm"));
	for (const SkModel::Item& i : {view("Belt", "belt"), view("Inventory", "inventory"), view("Horadric Cube", "cube"),
		X(wantsKey && !KeyIsSet() ? "\x01No key set: Options > Controls > Skorbis > Show Mini Views" : "Key: Options > Controls > Skorbis > Show Mini Views"),
		E("Belt side", Sect, "belt_side", "left", {{"left", "Left"}, {"right", "Right (above the cube)"}}),
		E("Items shown as", Sect, "style", "pictures", {{"pictures", "Pictures"}, {"tiles", "Tiles"}}),
		B("Dim pictures", Sect, "picture_dim", "true"), B("Item backgrounds", Sect, "item_background", "false"),
		B("Labels", Sect, "show_labels", "true"),
		C("Frame colour", Sect, "frame_color", FrameDefault, false),
		N("Dark box", Sect, "opacity", "0.0", 0.0f, 1.0f, 0.05f, U::Percent),
		H("Position nudge"),
		N("Left / right", Sect, "offset_x", "0", -200, 200, 5, U::Px, true), N("Up / down", Sect, "offset_y", "0", -200, 200, 5, U::Px, true)})
		v.push_back(i);
	return v;
}

}  // namespace

auto MiniViewsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Mini Views",
		.desc = "Belt, inventory + cube at the edges",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.dataPanel = "HUDPanel",
		.dataWidget = "SkMvBFill",
	});
	ReadSettings();
	if (context->QueryService(&InvSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(InvSvc, D2RL::InventoryServiceRequiredSize)) InvSvc = nullptr;
	if (context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)) ItemSvc = nullptr;
	if (InvSvc == nullptr || ItemSvc == nullptr || !D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceSetImageSpriteFieldEnd)) {
		context->LogInfo("Mini Views: needs the inventory/item services and setImageSprite - off.");
		return false;
	}
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		context->LogInfo("Mini Views: no overlay service (used as the poll clock) - off.");
		return false;
	}
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, -10, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		context->LogInfo("Mini Views: overlay callback refused - off.");
		return false;
	}
	// own panel under the window art (load time only - the loader takes panel registrations from D2RLoaderLoadPlugin)
	if (SkMod::HasLayout(L"skorbis-ui-bundle\\miniviewshd.json") == SkMod::Tri::No) {
		PanelSvc = nullptr;
		MvState = "not installed (D2RMM option Mini views)";
	} else if (context->QueryService(&PanelSvc) == D2RL::ServiceQueryResult::Success && D2RL::HasPanelServiceField(PanelSvc, D2RL::PanelServiceClosePanelFieldEnd)) {
		D2RL::Panels::PanelRegistration pr {};
		pr.structSize = D2RL::Panels::PanelRegistrationSize;
		pr.flags      = D2RL::Panels::PanelFlags::None;
		pr.localId    = "MiniViews";
		const auto r = PanelSvc->registerPanel(context, &pr, &MvPanel);
		MvRegistered = r == D2RL::Panels::Result::Success;
		MvState = MvRegistered ? "registered" : "register failed " + std::to_string(static_cast<unsigned>(r));
	} else {
		PanelSvc = nullptr;
		MvState = "no panel service";
	}
	if (context->QueryService(&InputSvc) == D2RL::ServiceQueryResult::Success && D2RL::HasInputServiceField(InputSvc, D2RL::InputServiceRequiredSize)) {
		const D2RL::Input::ActionRegistration a {
			.structSize       = D2RL::Input::ActionRegistrationSize,
			.flags            = 0,
			.logicalId        = "show_mini_views",
			.displayName      = "Show Mini Views (hold)",
			.category         = "Skorbis",
			.defaultPrimary   = {D2RL::Input::Key::None, D2RL::Input::Modifier::None},
			.defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None},
			.callback         = ShowKeyEvent,
			.userData         = nullptr,
		};
		if (InputSvc->registerAction(context, &a, &ShowKey) != D2RL::Input::Result::Success) {
			ShowKey = D2RL::Input::InvalidHandle;
			context->LogInfo("Mini Views: the hotkey \"Show Mini Views\" could not be registered.");
		}
	} else {
		InputSvc = nullptr;
	}
	if (!context->RegisterConsoleCommand("skmini", SkminiCommand, "Skorbis: Mini Views state (re-reads the toml): geometry, own panel, items + picture variant byte."))
		context->LogInfo("Mini Views: console command skmini could not be registered.");
	context->LogInfo(("Mini Views on (console skmini); own panel " + std::string(MvPanelName) + " " + MvState + ".").c_str());
	return true;
}

void MiniViewsUnload() noexcept {
	if (InputSvc != nullptr && ShowKey != D2RL::Input::InvalidHandle && Ctx != nullptr) {
		(void)InputSvc->unregisterAction(Ctx, ShowKey);
		ShowKey = D2RL::Input::InvalidHandle;
	}
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
