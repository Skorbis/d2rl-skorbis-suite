// Skorbis QoL Bundle - module "Perfect Items", the effects (perfect.cpp judges the items).
//
// - Perfect items in the grids (inventory, stash personal / shared page / cube grid, cube window) get the item effect;
//   equipped items only with [perfect] equipped_starlight = true.
// - The tooltip of a perfect item gets the tooltip effect around the REAL tooltip box (tip_box.cpp; without it
//   no tooltip effect is drawn). A side closer to the screen edge than the effect is drawn that far inside.
// [perfect] tooltip_effect = embers | orbit | static | off, item_effect = starlight | embers | orbit | static | off,
// colour = purple | orange | blue (effects + "Perfect" line), equipped_starlight = true, fx_scale = 1.0.
// CREDIT: Starlight and Embers are adapted from Unique OC's Stash Page Grid 0.5.39 (src/search_selection_styles.hpp +
// src/search_selection_glow.hpp: layers, noise, star placement and twinkle), redrawn with our own sparks, sizes and colours. Used with credit
// (see CREDITS.md). Orbit and Static are our own code.
// SDK otherwise: UI thread every 150 ms reads the open windows (findPanel + getWidgetScreenRect = overlay pixels) and the
// player's items (forEachInventoryItem); the overlay frame callback draws from that snapshot. The overlay sits ABOVE the game
// UI, so grid effects under a tooltip box, the open rows of the belt or a stash search box are skipped, and those on items
// the stash search darkens are drawn fainter. Console "skfx".

#include "qol.h"
#include "settings_model.h"
#include "overlay_draw.h"
#include "stash_light_api.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/overlay.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using SkDraw::Canvas;
using Clock = std::chrono::steady_clock;
using Col   = D2RL::Overlay::Color;

const char* const Sect = "perfect";

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
const D2RL::InventoryService* InvSvc  = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;

enum class Fx : int { Off = 0, Static, Starlight, Embers, Orbit };

struct Settings {
	bool  on       = true;
	Fx    tipFx    = Fx::Embers;
	Fx    itemFx   = Fx::Starlight;
	bool  equipped = false;
	bool  tipBox   = true;   // toml only (tip_real_box): false = the place of the tooltip is not used, so no tooltip effect
	SkModel::Colour colour {190, 100, 255};
	float scale    = 1.0f;
	std::uint32_t gen = 0xFFFFFFFF;
} Cfg;

auto ParseFx(const std::string& v, Fx def) -> Fx {
	if (v == "off") return Fx::Off;
	if (v == "static") return Fx::Static;
	if (v == "starlight") return Fx::Starlight;
	if (v == "embers") return Fx::Embers;
	if (v == "orbit") return Fx::Orbit;
	return def;
}

void ReadSettings() {
	if (Cfg.gen == CfgGeneration()) return;
	Settings s;
	s.gen      = CfgGeneration();
	s.on       = CfgBool(Sect, "enabled", true) && MarksOn();
	s.tipFx    = ParseFx(CfgText(Sect, "tooltip_effect", "embers"), Fx::Embers);
	s.itemFx   = ParseFx(CfgText(Sect, "item_effect", "starlight"), Fx::Starlight);
	s.equipped = CfgBool(Sect, "equipped_starlight", true);
	s.tipBox   = CfgBool(Sect, "tip_real_box", true);
	s.colour   = SkModel::RgbOr(CfgText(Sect, "colour", "190,100,255"), "190,100,255");
	s.scale    = std::clamp(CfgFloat(Sect, "fx_scale", 1.0f), 0.5f, 2.0f);
	Cfg = s;
}

// ---- snapshot (UI thread writes, overlay thread reads) ---------------------------------------------------------------
struct ItemRect {
	float l = 0, t = 0, r = 0, b = 0;
	std::uint32_t seed = 0;
	bool equipped = false;
	bool own = false;                // in a window of ours: the stash search is not about it
};
struct GridInfo { std::string name; D2RL::Widgets::ScreenRect rect {}; int items = 0; };
struct Snapshot {
	bool valid = false;
	std::vector<ItemRect> perfect;   // perfect items only
	std::vector<GridInfo> grids;
	D2RL::Widgets::ScreenRect belt {}, question {};   // over the windows: the open rows of the belt, the question of somebody in town (repair ...); width 0 = not there
	int  sharedPage = -1, pending = 0, judged = 0;
	bool more = false;               // no time was left for some items: the next poll comes soon
	float u = 1.0f;                  // layout unit -> pixels (HUDPanel width / 2952)
	Clock::time_point stamp {};
};
// what a window of ours shows (PerfectWindow)
struct OwnWindow { std::vector<ItemRect> perfect; bool tip = false, tipPerfect = false; PerfectSpot box; Clock::time_point stamp {}; };
std::mutex       Lock;
Snapshot         Snap;
OwnWindow        Own;
std::atomic_bool Queued {false}, More {false};
Clock::time_point LastPoll {};
D2RL::Overlay::Frame LastFrame {};

auto Visible(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle h) -> bool {
	D2RL::Widgets::State st {};
	return h != D2RL::Widgets::InvalidHandle && Widgets->getWidgetState(context, h, &st) == D2RL::Widgets::Result::Success && st.visible;
}
auto Panel(const D2RL::PluginContext* context, const char* name) -> D2RL::Widgets::WidgetHandle {
	D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
	if (Widgets->findPanel(context, name, &h) != D2RL::Widgets::Result::Success) return D2RL::Widgets::InvalidHandle;
	return Visible(context, h) ? h : D2RL::Widgets::InvalidHandle;
}
auto Child(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle parent, const char* name) -> D2RL::Widgets::WidgetHandle {
	D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
	if (parent == D2RL::Widgets::InvalidHandle || Widgets->findWidget(context, parent, name, &h) != D2RL::Widgets::Result::Success) return D2RL::Widgets::InvalidHandle;
	return h;
}

// The game's boxes that come up over everything. Shown = visible and active: the game keeps some of them ready that are only one of the two.
const char* BoxUp = nullptr;   // the last look, for skfx
auto BoxOver(const D2RL::PluginContext* context) -> bool {
	for (const char* name : {"ControllerReconnectPanel", "DismissableModal", "ButtonBindingModal", "YouDiedModal", "AddFriendModal"}) {
		D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
		D2RL::Widgets::State        st {};
		if (Widgets->findPanel(context, name, &h) != D2RL::Widgets::Result::Success) continue;
		const bool shown = Widgets->getWidgetState(context, h, &st) == D2RL::Widgets::Result::Success && st.visible && st.enabled;
		if (shown) { BoxUp = name; return true; }
	}
	return false;
}

// The upper rows of the belt, open: the game opens them while the belt is what the pointer or the controller is on, over whatever lies there (with a controller
// the inventory). Its widget keeps the size of one row, the rows stand above it. Opened with the key "Show Belt" the SDK does not tell.
auto BeltRows(const D2RL::PluginContext* context, D2RL::Widgets::ScreenRect& rows) -> bool {
	if (!D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceGetUiFocusFieldEnd) || !D2RL::HasInventoryServiceField(InvSvc, D2RL::InventoryServicePlacesFieldEnd)) return false;
	D2RL::Widgets::UiFocus f {};
	f.structSize = D2RL::Widgets::UiFocusSize;
	if (Widgets->getUiFocus(context, &f) != D2RL::Widgets::Result::Success) return false;
	for (const auto* on : {&f.hovered, &f.focused}) {
		const std::string_view part = on->widgetName;
		if ((on->flags & D2RL::Widgets::FocusPresent) == 0 || (part != "Belt" && !part.ends_with("/Belt"))) continue;
		D2RL::Items::ItemPlace place {};
		place.structSize = D2RL::Items::ItemPlaceSize;
		place.owner      = 0;   // the local player
		place.container  = D2RL::Items::ItemContainer::Belt;
		D2RL::Inventory::ContainerInfo info {};
		info.structSize = D2RL::Inventory::ContainerInfoSize;
		D2RL::Widgets::ScreenRect r {};
		const auto belt = Child(context, Panel(context, on->panelName), "Belt");
		if (belt == D2RL::Widgets::InvalidHandle || Widgets->getWidgetScreenRect(context, belt, &r) != D2RL::Widgets::Result::Success || r.width <= 0 || r.height <= 0
			|| InvSvc->getContainerInfo(context, &place, &info) != D2RL::Inventory::Result::Success || info.slotCount <= 4) return false;
		const float up = r.height * (static_cast<float>((info.slotCount + 3) / 4 - 1) + 16.0f / 113.0f);   // a row is 113 units high, the edge on top of them 16
		rows = {r.x, r.y - up, r.width, r.height + up};
		return true;
	}
	return false;
}

// The small box of the people in town with "Yes" and "No", for example what a repair costs. The panel itself has no size, its border has.
// Its look at itself (3.4.95032, 0x2BBCB0) hides the border as soon as there is no talk any more, so an old box is never taken for an open one.
void Question(const D2RL::PluginContext* context, D2RL::Widgets::ScreenRect& box) {
	const auto                border = Child(context, Panel(context, "NpcDialogPanel"), "DialogBorder");
	D2RL::Widgets::ScreenRect r {};
	if (Visible(context, border) && Widgets->getWidgetScreenRect(context, border, &r) == D2RL::Widgets::Result::Success && r.width > 2 && r.height > 2) box = r;
}

struct GridJob { D2RL::Items::ItemContainer container; int page; D2RL::Widgets::ScreenRect rect; float cell; };
struct SlotJob { int bodyLoc; D2RL::Widgets::ScreenRect rect; };

auto CollectAll(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	if (item != nullptr) static_cast<std::vector<D2RL::Items::ItemInfo>*>(user)->push_back(*item);
	return D2RL::Inventory::IterationAction::Continue;
}

auto ReadSnapshot(const D2RL::PluginContext* context, Snapshot& s, bool logIt) -> bool {
	s = {};
	BoxUp = nullptr;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (InvSvc->getLocalPlayer(context, &player) != D2RL::Inventory::Result::Success) return false;
	for (const char* cover : {"PauseLayout", "PauseLayoutGarden", "SettingsPanel", "LoadScreenPanel", "DropGoldModal", "ConfirmationModal", "TextInputModal"})
		if (Panel(context, cover) != D2RL::Widgets::InvalidHandle) return false;
	if (BoxOver(context)) return false;
	{
		D2RL::Widgets::WidgetHandle hud = D2RL::Widgets::InvalidHandle;
		D2RL::Widgets::ScreenRect   hr {};
		if (Widgets->findPanel(context, "HUDPanel", &hud) == D2RL::Widgets::Result::Success
			&& Widgets->getWidgetScreenRect(context, hud, &hr) == D2RL::Widgets::Result::Success && hr.width > 0) s.u = hr.width / 2952.0f;
	}
	std::vector<GridJob> grids;
	std::vector<SlotJob> slots;
	auto addGrid = [&](D2RL::Widgets::WidgetHandle g, const char* name, D2RL::Items::ItemContainer c, int cols, int page) {
		if (g == D2RL::Widgets::InvalidHandle || !Visible(context, g)) return;
		D2RL::Widgets::ScreenRect r {};
		if (Widgets->getWidgetScreenRect(context, g, &r) != D2RL::Widgets::Result::Success || r.width <= 0) return;
		grids.push_back({c, page, r, r.width / static_cast<float>(cols)});
		s.grids.push_back({name, r, 0});
	};
	D2RL::Widgets::WidgetHandle inv = Panel(context, "PlayerInventoryExpansionLayout");
	// with a controller (only its inventory has this sign) the Advanced Stats of the mercenary lie over the inventory
	if (inv != D2RL::Widgets::InvalidHandle && Child(context, inv, "WeaponSwapRightLegend") != D2RL::Widgets::InvalidHandle
		&& Panel(context, "AdvancedStatsPanel") != D2RL::Widgets::InvalidHandle) return false;
	if (inv == D2RL::Widgets::InvalidHandle) inv = Panel(context, "PlayerInventoryOriginalLayout");
	if (inv != D2RL::Widgets::InvalidHandle) {
		addGrid(Child(context, inv, "grid"), "inventory", D2RL::Items::ItemContainer::Inventory, 10, -1);
		static const char* const SlotNames[] = {nullptr, "slot_head", "slot_neck", "slot_torso", "slot_right_arm", "slot_left_arm",
			"slot_right_hand", "slot_left_hand", "slot_belt", "slot_feet", "slot_gloves"};
		for (int loc = 1; loc <= 10; ++loc) {
			const auto h = Child(context, inv, SlotNames[loc]);
			D2RL::Widgets::ScreenRect r {};
			if (h != D2RL::Widgets::InvalidHandle && Widgets->getWidgetScreenRect(context, h, &r) == D2RL::Widgets::Result::Success && r.width > 0)
				slots.push_back({loc, r});
		}
	}
	if (const auto bank = Panel(context, "BankExpansionLayout"); bank != D2RL::Widgets::InvalidHandle) {
		const bool shared = Visible(context, Child(context, bank, "SharedStashTabContainer"));
		if (shared) {
			char buf[128] {};
			std::uint32_t need = 0;
			const auto txt = Child(context, bank, "CurrentSharedStashText");
			if (txt != D2RL::Widgets::InvalidHandle && Widgets->getText(context, txt, buf, sizeof(buf), &need) == D2RL::Widgets::Result::Success)
				for (const char* p = buf; *p != 0; ++p) if (*p >= '0' && *p <= '9') { s.sharedPage = std::atoi(p); break; }
		}
		// the grids keep their own visible flag on every tab - the game hides their PARENT container instead
		const auto basicBox = Child(context, bank, "basicstash_container");
		const auto cubeBox  = Child(context, bank, "advancedstash_horadriccube");
		if ((basicBox == D2RL::Widgets::InvalidHandle || Visible(context, basicBox)) && (!shared || s.sharedPage > 0))
			addGrid(Child(context, bank, "grid"), shared ? "shared stash" : "personal stash",
				shared ? D2RL::Items::ItemContainer::SharedStash : D2RL::Items::ItemContainer::PersonalStash, 16, shared ? s.sharedPage - 1 : -1);
		if (cubeBox == D2RL::Widgets::InvalidHandle || Visible(context, cubeBox))
			addGrid(Child(context, bank, "horadriccube_grid"), "stash cube", D2RL::Items::ItemContainer::Cube, 6, -1);
	}
	addGrid(Child(context, Panel(context, "HoradricCubeLayout"), "grid"), "cube", D2RL::Items::ItemContainer::Cube, 6, -1);
	if (grids.empty() && slots.empty()) { s.valid = true; return true; }

	(void)BeltRows(context, s.belt);
	Question(context, s.question);
	std::vector<D2RL::Items::ItemInfo> all;
	std::uint32_t mask = D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Equipment);
	for (const auto& g : grids) mask |= D2RL::Items::ContainerBit(g.container);   // only what is shown: the shared stash can have thousands of items
	const D2RL::Inventory::ItemFilter filter {
		.structSize    = sizeof(D2RL::Inventory::ItemFilter),
		.flags         = 0,
		.containerMask = mask,
		.reserved      = 0,
	};
	InvSvc->forEachInventoryItem(context, player, &filter, CollectAll, &all);
	Clock::duration spent {};   // on new verdicts, four texts of the loader each: a full page is spread over some polls, or it is one long frame
	char line[220];
	for (const auto& it : all) {
		ItemRect ir;
		ir.seed = it.runtimeId * 2654435761U ^ it.itemSeed;
		bool placed = false;
		if (it.container == D2RL::Items::ItemContainer::Equipment) {
			for (const auto& sl : slots) {
				if (sl.bodyLoc != it.bodyLocation) continue;
				ir.l = sl.rect.x; ir.t = sl.rect.y; ir.r = sl.rect.x + sl.rect.width; ir.b = sl.rect.y + sl.rect.height;
				ir.equipped = placed = true;
			}
		} else {
			for (std::size_t gi = 0; gi < grids.size(); ++gi) {
				const auto& g = grids[gi];
				if (g.container != it.container || (g.page >= 0 && static_cast<int>(it.sharedStashPage) != g.page)) continue;
				const std::uint32_t w = (std::max)(it.width, 1u), h = (std::max)(it.height, 1u);
				ir.l = g.rect.x + it.x * g.cell; ir.t = g.rect.y + it.y * g.cell;
				ir.r = ir.l + static_cast<float>(w) * g.cell; ir.b = ir.t + static_cast<float>(h) * g.cell;
				placed = true;
				++s.grids[gi].items;
				break;
			}
		}
		if (!placed) continue;
		int st = PerfectItemState(context, it.handle, false);
		if (st < 0 && spent < std::chrono::milliseconds(4)) {
			const auto from = Clock::now();
			st = PerfectItemState(context, it.handle, true);
			spent += Clock::now() - from;
		} else if (st < 0) s.more = true;
		if (st < 0) { ++s.pending; continue; }
		++s.judged;
		if (st != 1) continue;
		if (logIt) {
			std::snprintf(line, sizeof(line), "  perfect %.3s container %u page %u at %d,%d -> %.0f,%.0f-%.0f,%.0f", reinterpret_cast<const char*>(&it.code),
				static_cast<unsigned>(it.container), it.sharedStashPage, it.x, it.y, ir.l, ir.t, ir.r, ir.b);
			context->LogInfo(line);
		}
		s.perfect.push_back(ir);
	}
	s.valid = true;
	return true;
}

void __cdecl PollUi(const D2RL::PluginContext* context, void*) noexcept {
	Queued.store(false);
	Snapshot s;
	if (Cfg.on) ReadSnapshot(context, s, false);
	s.stamp = Clock::now();
	More.store(s.more);
	std::lock_guard<std::mutex> g(Lock);
	Snap = std::move(s);
}

// ---- effects -----------------------------------------------------------------------------------------------------------
// deep = outer halo, mid = frame, hot = bright edge / sweep, core = spark cores
struct Palette { Col deep, mid, hot, core; };
const Palette Palettes[3] {   // hand made: orange (mid = crafted orange), blue, purple
	{{1.00f, 0.48f, 0.07f, 1.0f}, {1.00f, 0.63f, 0.16f, 1.0f}, {1.00f, 0.80f, 0.38f, 1.0f}, {1.00f, 0.90f, 0.62f, 1.0f}},
	{{0.06f, 0.62f, 0.96f, 1.0f}, {0.22f, 0.84f, 0.98f, 1.0f}, {0.46f, 0.93f, 1.00f, 1.0f}, {0.83f, 0.98f, 1.00f, 1.0f}},
	{{0.50f, 0.05f, 1.00f, 1.0f}, {0.68f, 0.22f, 1.00f, 1.0f}, {0.82f, 0.52f, 1.00f, 1.0f}, {0.94f, 0.82f, 1.00f, 1.0f}},
};
Palette OwnPalette = Palettes[2];
const Palette* Pal = &Palettes[2];   // set at the start of every frame (overlay thread only)
void PickPalette(const SkModel::Colour& c) {
	const char* const names[3] {"orange", "blue", "purple"};
	for (int i = 0; i < 3; ++i) if (SkModel::RgbText(c) == SkModel::OldName(names[i])) { Pal = &Palettes[i]; return; }
	const auto step = [&](float white) { const auto s = SkModel::Shade(c, 1, white); return SkDraw::Rgba(s.r, s.g, s.b); };   // any other: the same steps up to nearly white
	OwnPalette = {step(0), step(0.18f), step(0.5f), step(0.8f)};
	Pal = &OwnPalette;
}

float Light = 1.0f;             // brightness of the effect being drawn (StashLight)
auto A(Col c, float a) -> Col { c.alpha = std::clamp(a, 0.0f, 1.0f) * Light; return c; }
auto Noise(int i, float salt) -> float { const float v = std::sin(static_cast<float>(i + 1) * 91.719f + salt) * 17917.271f; return v - std::floor(v); }

// one spark: soft square halo, optional cross glint, bright core
void Spark(const Canvas& k, float x, float y, float size, float alpha, bool glint) {
	if (alpha < 0.03f) return;
	size *= 1.6f;
	SkDraw::Fill(k, x - size * 2.4f, y - size * 2.4f, x + size * 2.4f, y + size * 2.4f, A(Pal->deep, alpha * 0.30f));
	SkDraw::Fill(k, x - size * 1.3f, y - size * 1.3f, x + size * 1.3f, y + size * 1.3f, A(Pal->mid, alpha * 0.70f));
	if (glint) {
		SkDraw::Line(k, x - size * 3.6f, y, x + size * 3.6f, y, A(Pal->hot, alpha * 0.8f), 1.0f);
		SkDraw::Line(k, x, y - size * 3.6f, x, y + size * 3.6f, A(Pal->hot, alpha * 0.8f), 1.0f);
	}
	SkDraw::Fill(k, x - size * 0.55f, y - size * 0.55f, x + size * 0.55f, y + size * 0.55f, A(Pal->core, alpha));
}

// Embers: layered frame, outer halo, a bright sweep running round the edge, embers drifting outward.
// inside = false keeps everything outside the rect (tooltip).
void Embers(const Canvas& k, float l, float t, float r, float b, std::uint32_t seed, float time, float unit, bool inside) {
	const float phase = std::fmod(time / 2.2f, 1.0f);
	const int halo = static_cast<int>(std::clamp((std::min)(r - l, b - t) / 6.0f, 6.0f, 16.0f));
	for (int i = halo; i >= 1; --i) {
		const float s = 1.0f - static_cast<float>(i) / static_cast<float>(halo + 1);
		const float fi = static_cast<float>(i);
		SkDraw::Frame(k, l - 1 - fi, t - 1 - fi, r + 1 + fi, b + 1 + fi, A(Pal->deep, 0.30f * s * s), 1.0f);
		if (inside && fi * 2 < (std::min)(r - l, b - t)) SkDraw::Frame(k, l + fi, t + fi, r - fi, b - fi, A(Pal->mid, 0.16f * s * s), 1.0f);
	}
	SkDraw::Frame(k, l - 1, t - 1, r + 1, b + 1, A(Pal->mid, 0.96f), 1.0f);
	SkDraw::Frame(k, l - 2.5f, t - 2.5f, r + 2.5f, b + 2.5f, A(Pal->hot, 0.85f), 1.5f);
	if (inside) SkDraw::Frame(k, l + 1, t + 1, r - 1, b - 1, A(Pal->mid, 0.6f), 1.0f);
	// sweep: a bright band running round the frame, a weaker one opposite
	const int steps = 96;
	for (int i = 0; i < steps; ++i) {
		const float p = (static_cast<float>(i) + 0.5f) / steps;
		const float d = std::abs(p - phase), dist = (std::min)(d, 1.0f - d);
		const float lead = (std::max)(0.0f, 1.0f - dist / 0.16f), trail = (std::max)(0.0f, 1.0f - std::abs(dist - 0.5f) / 0.10f);
		const float st = (std::max)(lead * lead, 0.5f * trail * trail);
		if (st < 0.02f) continue;
		float x0, y0, x1, y1;
		SkDraw::Perimeter(l - 3, t - 3, r + 3, b + 3, static_cast<float>(i) / steps, x0, y0);
		SkDraw::Perimeter(l - 3, t - 3, r + 3, b + 3, static_cast<float>(i + 1) / steps, x1, y1);
		if (std::abs(x0 - x1) > 0.5f && std::abs(y0 - y1) > 0.5f) continue;   // corner step
		SkDraw::Line(k, x0, y0, x1, y1, A(Pal->hot, 0.95f * st), 4.0f * unit);
		SkDraw::Line(k, x0, y0, x1, y1, A(Pal->core, 0.9f * st * st), 1.5f * unit);
	}
	// embers: born on the edge, drifting outward
	const float w = r - l + 6, h = b - t + 6;
	const int count = static_cast<int>(std::clamp(2 * (w + h) / 10.0f, 30.0f, 80.0f));
	for (int i = 0; i < count; ++i) {
		const float life = std::fmod(time * (1.3f / 2.2f) + Noise(i, static_cast<float>(seed % 97)), 1.0f);
		const float fade = std::sin(3.14159f * life);
		const float along = Noise(i, 5.0f + static_cast<float>(seed % 13)) + (Noise(i, 9.f) - 0.5f) * 0.05f * life;
		const float away = (4.0f + (14.0f + 34.0f * Noise(i, 17.f)) * life) * unit;
		float x, y;
		switch (i % 4) {
		case 0:  x = l + (r - l) * along; y = t - 3 - away; break;
		case 1:  x = r + 3 + away; y = t + (b - t) * along - 6.0f * unit * life; break;
		case 2:  x = l + (r - l) * along; y = b + 3 + away * 0.6f; break;
		default: x = l - 3 - away; y = t + (b - t) * along - 6.0f * unit * life; break;
		}
		const bool large = (i % 3) == 0;
		Spark(k, x, y, (large ? 1.7f : 1.15f) * unit, fade * (0.85f + 0.15f * Noise(i, 31.f)), large);
	}
}

// Starlight: a breathing bloom of layered frames and stars that rise and twinkle over the item (a few just outside it).
void Starlight(const Canvas& k, float l, float t, float r, float b, std::uint32_t seed, float time, float unit) {
	const float phase = std::fmod(time / 2.6f + Noise(static_cast<int>(seed % 1000), 3.f), 1.0f);
	const float breath = 0.5f + 0.5f * std::sin(phase * 6.2832f);
	for (int layer = 7; layer >= 1; --layer) {
		const float spread = unit * static_cast<float>(layer) * (0.95f + 0.2f * breath);
		const float st = (0.03f + 0.014f * static_cast<float>(7 - layer)) * (0.75f + 0.45f * breath);
		const float o = 0.3f * spread;
		SkDraw::Frame(k, l - o, t - o, r + o, b + o, A(Pal->deep, st), spread);
	}
	SkDraw::Frame(k, l + 1.2f * unit, t + 1.2f * unit, r - 1.2f * unit, b - 1.2f * unit, A(Pal->mid, 0.45f + 0.3f * breath), 1.5f * unit);
	SkDraw::Frame(k, l + 2.4f * unit, t + 2.4f * unit, r - 2.4f * unit, b - 2.4f * unit, A(Pal->hot, 0.22f + 0.18f * breath), 1.0f * unit);
	const int n = static_cast<int>(std::clamp((r - l) * (b - t) / (40.0f * 40.0f * unit * unit) * 2.0f + 8.0f, 9.0f, 24.0f));
	for (int i = 0; i < n; ++i) {
		const float life = std::fmod(phase + Noise(i, 38.f + static_cast<float>(seed % 29)), 1.0f);
		const float nx = Noise(i, 47.f + static_cast<float>(seed % 7)), ny = Noise(i, 56.f);
		const float drift = std::sin(life * 6.2832f + nx * 6.2832f) * 3.0f * unit;
		float x = l + (r - l) * (0.08f + 0.84f * nx) + drift;
		const float y = t + (b - t) * (0.09f + 0.82f * ny) + unit * (5.0f - life * 10.0f);
		if (i % 5 == 0) x = (i % 2 == 0 ? l - 2.5f * unit : r + 2.5f * unit) + drift;
		const float fade = std::sin(life * 3.14159f);
		const float twinkle = 0.45f + 0.55f * std::pow(0.5f + 0.5f * std::sin(life * 12.566f), 3.0f);
		Spark(k, x, y, (0.6f + 0.8f * Noise(i, 70.f)) * unit, fade * twinkle, i % 4 == 0);
	}
}

void Orbit(const Canvas& k, float l, float t, float r, float b, std::uint32_t seed, float time, float unit) {
	SkDraw::Frame(k, l - 1, t - 1, r + 1, b + 1, A(Pal->mid, 0.8f), 1.0f);
	for (int s = 0; s < 2; ++s) {
		const float head = std::fmod(time * 0.25f + static_cast<float>(s) * 0.5f + Noise(static_cast<int>(seed % 100), 1.f), 1.0f);
		for (int j = 0; j < 14; ++j) {
			float x, y;
			SkDraw::Perimeter(l - 2, t - 2, r + 2, b + 2, head - static_cast<float>(j) * 0.005f, x, y);
			Spark(k, x, y, (1.5f - static_cast<float>(j) * 0.07f) * unit, 1.0f - static_cast<float>(j) / 14.0f, j == 0);
		}
	}
}

void DrawStatic(const Canvas& k, float l, float t, float r, float b, float unit) {
	SkDraw::Frame(k, l - 1, t - 1, r + 1, b + 1, A(Pal->mid, 0.95f), 1.0f);
	SkDraw::Frame(k, l - 2.5f, t - 2.5f, r + 2.5f, b + 2.5f, A(Pal->hot, 0.8f), 1.5f * unit);
}

void DrawFx(const Canvas& k, Fx fx, float l, float t, float r, float b, std::uint32_t seed, float time, float unit, bool tooltip) {
	switch (fx) {
	case Fx::Static:    DrawStatic(k, l, t, r, b, unit); break;
	case Fx::Starlight: if (tooltip) Embers(k, l, t, r, b, seed, time, unit, false); else Starlight(k, l, t, r, b, seed, time, unit); break;
	case Fx::Embers:    Embers(k, l, t, r, b, seed, time, unit, !tooltip); break;
	case Fx::Orbit:     Orbit(k, l, t, r, b, seed, time, unit); break;
	default: break;
	}
}

// the Skorbis UI Bundle's stash search: nothing over its lists, darkened items stay dark (1 without it)
std::atomic<const SkStashLight::Table*> Search {nullptr};
auto StashLight(float l, float t, float r, float b) noexcept -> float {
	const auto* const s = Search.load();
	return s != nullptr ? s->light(l, t, r, b) : 1.0f;
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept {
	if (frame == nullptr) return;
	LastFrame = *frame;
	ReadSettings();
	const auto now = Clock::now();
	if (now - LastPoll > std::chrono::milliseconds(More.load() ? 30 : 150) && !Queued.exchange(true)) {
		LastPoll = now;
		if (Threads->runOnUiThread(context, PollUi, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
	}
	if (!Cfg.on) return;
	PickPalette(Cfg.colour);
	Snapshot s;
	bool ownTip = false, ownPerfect = false;
	PerfectSpot ownBox;
	{
		std::lock_guard<std::mutex> g(Lock);
		s = Snap;
		if (now - Own.stamp < std::chrono::milliseconds(500)) {
			s.perfect.insert(s.perfect.end(), Own.perfect.begin(), Own.perfect.end());
			ownTip     = Own.tip;
			ownPerfect = Own.tipPerfect;
			ownBox     = Own.box;
		}
	}
	if (!s.valid || now - s.stamp > std::chrono::milliseconds(500)) return;
	const Canvas k {context, Overlay, frame->canvas};
	const float time = static_cast<float>(static_cast<double>(NowMs() % 3600000ULL) / 1000.0);
	// any tooltip box the game drew (item, skill, button): grid effects under it are skipped
	float tl = 0, tt = 0, tr = 0, tb = 0;
	bool box = Cfg.tipBox && TipBoxReal(tl, tt, tr, tb, 150);
	if (ownTip && ownBox.r > ownBox.l) {
		box = true;
		tl = ownBox.l; tt = ownBox.t; tr = ownBox.r; tb = ownBox.b;
	}
	D2RL::ItemHandle tipItem = D2RL::InvalidItemHandle;
	bool tipPerfect = false;
	const bool itemTip = PerfectTooltip(tipItem, tipPerfect) || ownTip;
	if (ownTip) tipPerfect = ownPerfect;   // the pointer is on our window, so the last tooltip of the game's own windows is gone
	const float m = 24.0f * s.u;   // room for the embers around a tooltip
	for (const auto& it : s.perfect) {
		if (Cfg.itemFx == Fx::Off || (it.equipped && !Cfg.equipped)) continue;
		if (box ? !(it.r < tl - m || it.l > tr + m || it.b < tt - m || it.t > tb + m) : itemTip) continue;   // no box known: keep the grid quiet under any item tooltip
		if (const auto under = [&it](const D2RL::Widgets::ScreenRect& r) { return r.width > 0 && it.r > r.x && it.l < r.x + r.width && it.b > r.y && it.t < r.y + r.height; }; under(s.belt) || under(s.question)) continue;
		Light = it.own ? 1.0f : StashLight(it.l, it.t, it.r, it.b);
		if (Light <= 0.0f) continue;
		const float unit = std::clamp((std::min)(it.r - it.l, it.b - it.t) / 62.0f, 0.75f, 1.75f) * Cfg.scale;
		DrawFx(k, Cfg.itemFx, it.l, it.t, it.r, it.b, it.seed, time, unit, false);
	}
	Light = 1.0f;
	if (box && itemTip && tipPerfect && Cfg.tipFx != Fx::Off) {
		const float unit = (std::max)(1.0f, s.u * 1.6f) * Cfg.scale;
		const float edge = 3.5f + 2.0f * unit;   // the frame reaches this far outside the box: keep it on screen
		const float l = (std::max)(tl, edge), t = (std::max)(tt, edge);
		const float r = (std::min)(tr, frame->screenWidth - edge), b = (std::min)(tb, frame->screenHeight - edge);
		if (r - l > 20.0f && b - t > 20.0f) DrawFx(k, Cfg.tipFx, l, t, r, b, 0x5EEDU, time, unit, true);
	}
}

// ---- console ----------------------------------------------------------------------------------------------------------
void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	Snapshot s;
	if (!ReadSnapshot(context, s, true)) { context->LogInfo((std::string("skfx: no local player (in a game?) or a menu covers the screen") + (BoxUp != nullptr ? std::string(": ") + BoxUp : "")).c_str()); return; }
	char line[300];
	std::snprintf(line, sizeof(line), "skfx: %s, overlay %.0fx%.0f, unit %.3f, tooltip fx %d, item fx %d, equipped %d, colour %s, size %.1f; perfect %zu, judged %d, pending %d, shared page %d",
		Cfg.on ? "on" : "off", LastFrame.screenWidth, LastFrame.screenHeight, s.u, static_cast<int>(Cfg.tipFx), static_cast<int>(Cfg.itemFx), Cfg.equipped ? 1 : 0, SkModel::RgbText(Cfg.colour).c_str(),
		Cfg.scale, s.perfect.size(), s.judged, s.pending, s.sharedPage);
	context->LogInfo(line);
	context->WriteConsoleMessage(line);
	for (const auto& g : s.grids) {
		std::snprintf(line, sizeof(line), "  grid %s: %.1f,%.1f %.1fx%.1f items %d", g.name.c_str(), g.rect.x, g.rect.y, g.rect.width, g.rect.height, g.items);
		context->LogInfo(line);
	}
	for (const auto& [what, r] : {std::pair {"open rows of the belt", s.belt}, std::pair {"a question of the people in town", s.question}}) {
		if (r.width <= 0) continue;
		std::snprintf(line, sizeof(line), "  %s: %.1f,%.1f %.1fx%.1f", what, r.x, r.y, r.width, r.height);
		context->LogInfo(line);
	}
	const std::string st = "skfx: tooltip box " + TipBoxStatus();
	context->LogInfo(st.c_str());
	context->WriteConsoleMessage(st.c_str());
}

auto SkfxCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return Threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

}  // namespace

void PerfectWindow(const std::vector<PerfectSpot>& spots) noexcept {
	try {
		std::vector<ItemRect> perfect;
		for (const auto& s : spots) perfect.push_back({s.l, s.t, s.r, s.b, s.seed, s.worn, true});
		const std::lock_guard<std::mutex> g(Lock);
		Own.perfect = std::move(perfect);
		Own.stamp   = Clock::now();
	} catch (...) {
	}
}
void PerfectWindowTip(bool up, bool perfect, const PerfectSpot& box) noexcept {
	const std::lock_guard<std::mutex> g(Lock);
	Own.tip        = up;
	Own.tipPerfect = perfect;
	Own.box        = box;
}

auto PerfectFxInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	ReadSettings();
	if (!D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceGetWidgetScreenRectFieldEnd)) {
		context->LogInfo("Perfect Items effects: this D2RLoader lacks getWidgetScreenRect - off.");
		return false;
	}
	if (context->QueryService(&InvSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(InvSvc, D2RL::InventoryServiceRequiredSize)) {
		context->LogInfo("Perfect Items effects: no inventory service - off.");
		return false;
	}
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		context->LogInfo("Perfect Items effects: no overlay service - off.");
		return false;
	}
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, 10, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		context->LogInfo("Perfect Items effects: overlay callback refused - off.");
		return false;
	}
	if (!context->RegisterConsoleCommand("skfx", SkfxCommand, "Skorbis: Perfect Items effects (open grids, perfect items, tooltip box)."))
		context->LogInfo("Perfect Items effects: console command skfx could not be registered.");
	return true;
}

void PerfectFindSearch() noexcept {
	const D2RL::PluginCommunicationService* comm = nullptr;
	if (Search.load() != nullptr || Ctx == nullptr || Ctx->QueryService(&comm) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)) return;
	D2RL::PluginCommunication::AcquireServiceRequest rq {};
	rq.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	rq.providerPluginId = SkStashLight::ProviderId;
	rq.name             = SkStashLight::ServiceName;
	rq.minimumVersion   = SkStashLight::Version;
	rq.minimumTableSize = sizeof(SkStashLight::Table);
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (comm->acquireService(Ctx, &rq, &got) == D2RL::PluginCommunication::Result::Success && got.table != nullptr) Search.store(static_cast<const SkStashLight::Table*>(got.table));
}

void PerfectFxUnload() noexcept {
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
