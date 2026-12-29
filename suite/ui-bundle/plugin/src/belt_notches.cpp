// Skorbis UI Bundle - module "Belt Notches" ([belt_notches]).
//
// Small marks on the four HUD belt slots: one per belt ROW (only as many as the worn belt has, 1-4), next potion first.
// Filled = potion, coloured by type; scrolls = hollow (Town Portal, Identify); an empty row = dark.
// The data mod (option "Belt notches") adds 16 image widgets SkNotch00-15 to HUDPanel; the plugin places them and points
// them at our notch sprites (PANEL\Skorbis\Notch_<dot|barh|barv>_<fill|ring> / _other / _empty; fill and ring are red and get the
// colour of the setting, any "r, g, b", through setImageColor). The game draws
// them in the HUD layer, so windows, menus and tooltips cover them like any HUD part.
// SDK only (no hooks): UI thread ~10 times a second - equipped belt (body location 8), Belt container items
// (ItemInfo.x = slot 0..15: column x % 4, row x / 4).
// Geometry from hudpanelhd.json: Belt at (1704, 278) in the 2952-wide HUD panel, cellOffsetInRow (12, 6), cell 98, step 125.
// Console "skbelt": settings, belt rows, every belt slot.

#include "bundle.h"
#include "settings_model.h"
#include "widget_tint.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/overlay.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>

namespace {

const char* const Sect = "belt_notches";

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
const D2RL::InventoryService* InvSvc  = nullptr;
const D2RL::ItemService*      ItemSvc = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;

enum Kind : std::uint8_t { Empty = 0, Healing, Mana, Rejuv, Thawing, Antidote, Stamina, TownPortal, Identify, Other };
const char* const ColourKeys[8] = {"healing_color", "mana_color", "rejuv_color", "thawing_color", "antidote_color", "stamina_color",
	"townportal_color", "identify_color"};
const char* const ColourDefaults[8] = {"220,40,40", "50,90,240", "170,60,220", "240,210,60", "60,200,70", "240,240,240", "60,110,255", "230,50,50"};

struct Settings {
	bool  enabled = true;
	bool  bars    = false;   // false = dots
	enum Pos { Right, Bottom, Top } pos = Right;   // right edge (bottom-up) / under the slot / above the slot
	float scale   = 1.0f;
	float offX    = 0.0f;
	float offY    = 0.0f;
	SkModel::Colour colour[8] {};   // per kind Healing..Identify
} Cfg;
std::uint32_t CfgGen = 0xFFFFFFFF;

void ReadSettings() {
	if (CfgGen == SkorbisCfgGeneration()) return;
	CfgGen = SkorbisCfgGeneration();
	Settings s;
	s.enabled = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	s.bars    = SkorbisCfg(Sect, "style", "dots") == "bars";
	const std::string p = SkorbisCfg(Sect, "position", "right");
	s.pos     = p == "bottom" ? Settings::Bottom : p == "top" ? Settings::Top : Settings::Right;
	s.scale   = SkorbisCfgFloat(Sect, "scale", 1.0f);
	if (s.scale < 0.1f) s.scale = 1.0f;
	s.offX    = SkorbisCfgFloat(Sect, "offset_x", 0.0f);
	s.offY    = SkorbisCfgFloat(Sect, "offset_y", 0.0f);
	for (int k = 0; k < 8; ++k) s.colour[k] = SkModel::RgbOr(SkorbisCfg(Sect, ColourKeys[k], ColourDefaults[k]), ColourDefaults[k]);
	Cfg = s;
}

auto Code3(std::uint32_t code) -> std::string {
	std::string s;
	for (int i = 0; i < 4; ++i) {
		const char c = static_cast<char>((code >> (8 * i)) & 0xFF);
		if (c != ' ' && c != 0) s += c;
	}
	return s;
}

auto KindOf(std::uint32_t code) -> Kind {
	const std::string c = Code3(code);
	if (c == "tsc") return TownPortal;
	if (c == "isc") return Identify;
	if (c == "rvs" || c == "rvl") return Rejuv;
	if (c == "wms") return Thawing;
	if (c == "yps") return Antidote;
	if (c == "vps") return Stamina;
	if (c.size() == 3 && c[0] == 'h' && c[1] == 'p') return Healing;
	if (c.size() == 3 && c[0] == 'm' && c[1] == 'p') return Mana;
	return Other;
}

// armor.txt belt column -> belts.txt numboxes / 4 (vanilla; unknown modded belts count as 4 rows)
auto BeltRows(std::uint32_t code) -> int {
	const std::string c = Code3(code);
	if (c == "lbl" || c == "vbl") return 2;   // Sash, Light Belt
	if (c == "mbl" || c == "tbl") return 3;   // Belt, Heavy Belt
	return 4;                                 // Plated Belt, exceptional / elite, unknown
}

// ---- snapshot (UI thread) -----------------------------------------------------------------------------------------
struct Snapshot {
	bool                 valid = false;
	int                  rows  = 1;
	float                unitsPerPx = 1.0f;   // HUD layout units per screen pixel (2952 / HUDPanel width)
	bool                 pad = false;         // the HUD of the game's controller layout
	std::array<Kind, 16> slot {};
};

// the first slot of the belt in HUD layout units and the way to the next one: hudpanelhd.json and controller/hudpanelhd.json
struct BeltPlace { int widgetX; float x, y, step; };
constexpr BeltPlace MouseBelt {1704, 1704 + 12, 278 + 6, 125}, PadBelt {1591, 1591 + 12, 263 + 6, 130};

auto CollectBelt(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto* s = static_cast<Snapshot*>(user);
	if (item != nullptr && item->container == D2RL::Items::ItemContainer::Belt && item->x >= 0 && item->x < 16)
		s->slot[static_cast<std::size_t>(item->x)] = KindOf(item->code);
	return D2RL::Inventory::IterationAction::Continue;
}

auto ReadSnapshot(const D2RL::PluginContext* context, Snapshot& s) -> bool {
	s = {};
	if (InvSvc == nullptr || ItemSvc == nullptr) return false;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (InvSvc->getLocalPlayer(context, &player) != D2RL::Inventory::Result::Success) return false;
	D2RL::Widgets::WidgetHandle panel = D2RL::Widgets::InvalidHandle;
	if (widgets->findPanel(context, "HUDPanel", &panel) != D2RL::Widgets::Result::Success) return false;
	D2RL::Widgets::State st {};
	if (widgets->getWidgetState(context, panel, &st) == D2RL::Widgets::Result::Success && !st.visible) return false;
	D2RL::Widgets::ScreenRect sr {};
	if (widgets->getWidgetScreenRect(context, panel, &sr) == D2RL::Widgets::Result::Success && sr.width > 0) s.unitsPerPx = 2952.0f / sr.width;
	D2RL::Widgets::WidgetHandle bar = D2RL::Widgets::InvalidHandle;
	D2RL::Widgets::Rect         at {};
	s.pad = widgets->findWidget(context, panel, "Belt", &bar) == D2RL::Widgets::Result::Success
		&& widgets->getWidgetRect(context, bar, &at) == D2RL::Widgets::Result::Success && at.x == PadBelt.widgetX;
	D2RL::ItemHandle belt = D2RL::InvalidItemHandle;
	if (InvSvc->getEquippedItem(context, player, 8, &belt) == D2RL::Inventory::Result::Success && belt != D2RL::InvalidItemHandle) {
		D2RL::Items::ItemInfo info {};
		info.structSize = D2RL::Items::ItemInfoSize;
		if (ItemSvc->getItemInfo(context, belt, &info) == D2RL::Items::Result::Success) s.rows = BeltRows(info.code);
	}
	const D2RL::Inventory::ItemFilter filter {
		.structSize    = sizeof(D2RL::Inventory::ItemFilter),
		.flags         = 0,
		.containerMask = D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Belt),
		.reserved      = 0,
	};
	InvSvc->forEachInventoryItem(context, player, &filter, CollectBelt, &s);
	s.valid = true;
	return true;
}

// ---- the 16 widgets -------------------------------------------------------------------------------------------------
struct NotchState { std::string file; D2RL::Widgets::Rect box {}; bool shown = false; SkModel::Colour tint = SkModel::AsDrawn; };
std::array<NotchState, 16> Cache {};
int  Rebuilds = 0;
bool TintOk = true;
D2RL::Widgets::Rect LastSeen {}, LastSet {};   // skbelt: the rects of the last rebuild seen
bool MissingLogged = false;
Snapshot Last {};

auto SpriteFor(Kind kind, const char* shape) -> std::string {
	std::string file = std::string("PANEL\\Skorbis\\Notch_") + shape + "_";
	if (kind >= Healing && kind <= Identify) return file + (kind == TownPortal || kind == Identify ? "ring" : "fill");
	return file + (kind == Other ? "other" : "empty");
}

void Apply(const D2RL::PluginContext* context, const Snapshot& s) {
	D2RL::Widgets::WidgetHandle hud = D2RL::Widgets::InvalidHandle;
	if (widgets->findPanel(context, "HUDPanel", &hud) != D2RL::Widgets::Result::Success) return;
	char name[16];
	// A UI rebuild recreates the notches at their layout rects under the same handles: a shown notch whose rect is not the one
	// we set = rebuilt -> forget the cache and hide all 16 once; the loop below sets them again.
	for (int i = 0; i < 16; ++i) {
		const auto& c = Cache[static_cast<std::size_t>(i)];
		if (!c.shown) continue;
		std::snprintf(name, sizeof(name), "SkNotch%02d", i);
		D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
		D2RL::Widgets::Rect real {};
		if (widgets->findWidget(context, hud, name, &h) != D2RL::Widgets::Result::Success
			|| widgets->getWidgetRect(context, h, &real) != D2RL::Widgets::Result::Success) break;
		if (real.x != c.box.x || real.y != c.box.y) {   // x/y only: the game may size an image widget to its sprite
			LastSeen = real;
			LastSet = c.box;
			Cache = {};
			for (int j = 0; j < 16; ++j) {
				std::snprintf(name, sizeof(name), "SkNotch%02d", j);
				if (widgets->findWidget(context, hud, name, &h) == D2RL::Widgets::Result::Success) widgets->setWidgetVisible(context, h, false);
			}
			++Rebuilds;
		}
		break;
	}
	const float sc = Cfg.scale;
	for (int i = 0; i < 16; ++i) {
		std::snprintf(name, sizeof(name), "SkNotch%02d", i);
		D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
		if (widgets->findWidget(context, hud, name, &h) != D2RL::Widgets::Result::Success) {
			if (i == 0 && !MissingLogged) {
				MissingLogged = true;
				context->LogInfo("Belt Notches: SkNotch widgets not in the HUD - switch on \"Belt notches\" in the D2RMM data mod.");
			}
			return;
		}
		const int col = i % 4, row = i / 4;
		auto& c = Cache[static_cast<std::size_t>(i)];
		if (!(Cfg.enabled && s.valid && row < s.rows)) {
			if (c.shown) { widgets->setWidgetVisible(context, h, false); c.shown = false; }
			continue;
		}
		// HUD layout units; the nudge is in screen pixels
		const BeltPlace& belt = s.pad ? PadBelt : MouseBelt;
		const float cellL = belt.x + col * belt.step + Cfg.offX * s.unitsPerPx;
		const float cellT = belt.y + Cfg.offY * s.unitsPerPx;
		float cx, cy, w, hh;
		const char* shape;
		if (Cfg.pos == Settings::Right) {   // bottom-up on the slot's right edge
			w = (Cfg.bars ? 9.0f : 15.0f) * sc; hh = (Cfg.bars ? 20.0f : 15.0f) * sc;
			cx = cellL + 98 - 7.0f * sc; cy = cellT + 98 - 12.0f * sc - row * 23.0f * sc;
			shape = Cfg.bars ? "barv" : "dot";
		} else {           // left to right under (Bottom) or above (Top) the slot - console players have hotkey numbers at the bottom
			w = (Cfg.bars ? 20.0f : 15.0f) * sc; hh = (Cfg.bars ? 9.0f : 15.0f) * sc;
			const float step = 23.0f * sc;
			cx = cellL + 49 - (s.rows - 1) * step / 2 + row * step; cy = Cfg.pos == Settings::Top ? cellT - 9.0f * sc : cellT + 98 + 9.0f * sc;
			shape = Cfg.bars ? "barh" : "dot";
		}
		const Kind kind = s.slot[static_cast<std::size_t>(i)];
		const std::string file = SpriteFor(kind, shape);
		const SkModel::Colour tint = kind >= Healing && kind <= Identify ? Cfg.colour[kind - Healing] : SkModel::AsDrawn;
		const D2RL::Widgets::Rect box {static_cast<int32_t>(cx - w / 2), static_cast<int32_t>(cy - hh / 2), static_cast<int32_t>(w + 0.5f), static_cast<int32_t>(hh + 0.5f)};
		if (file != c.file || box.x != c.box.x || box.y != c.box.y || box.width != c.box.width || box.height != c.box.height) {
			widgets->setWidgetRect(context, h, &box);
			widgets->setImageSprite(context, h, file.c_str(), &box);
			c.file = file; c.box = box;
		}
		if (!(tint == c.tint)) { TintOk = SkTint(context, widgets, h, tint.r, tint.g, tint.b); c.tint = tint; }
		if (!c.shown) { widgets->setWidgetVisible(context, h, true); c.shown = true; }
	}
}

std::atomic_bool Queued {false};
std::chrono::steady_clock::time_point LastPoll {};

void __cdecl Poll(const D2RL::PluginContext* context, void*) noexcept {
	Queued.store(false);
	ReadSettings();
	Snapshot s;
	ReadSnapshot(context, s);
	Apply(context, s);
	Last = s;
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame*, void*) noexcept {
	const auto now = std::chrono::steady_clock::now();
	if (now - LastPoll < std::chrono::milliseconds(100) || Queued.exchange(true)) return;
	LastPoll = now;
	if (threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	char line[200];
	std::snprintf(line, sizeof(line), "skbelt: %s, style %s, position %s, scale %.2f, nudge %.0f/%.0f; belt rows %d (%s); UI rebuilds %d; colours %s",
		Cfg.enabled ? "on" : "off", Cfg.bars ? "bars" : "dots", Cfg.pos == Settings::Right ? "right" : Cfg.pos == Settings::Top ? "top" : "bottom", Cfg.scale, Cfg.offX, Cfg.offY,
		Last.rows, Last.valid ? "in game" : "no player / HUD", Rebuilds, TintOk ? "ok" : "REFUSED by the loader");
	context->LogInfo(line);
	if (Rebuilds > 0) {
		std::snprintf(line, sizeof(line), "  last rebuild: set %d,%d %dx%d, found %d,%d %dx%d", LastSet.x, LastSet.y, LastSet.width, LastSet.height,
			LastSeen.x, LastSeen.y, LastSeen.width, LastSeen.height);
		context->LogInfo(line);
	}
	static const char* Names[] = {"-", "healing", "mana", "rejuv", "thawing", "antidote", "stamina", "TP scroll", "ID scroll", "other"};
	for (int r = 0; r < 4; ++r) {
		std::string row = "  row " + std::to_string(r + 1) + ":";
		for (int c = 0; c < 4; ++c) row += std::string(" ") + Names[Last.slot[static_cast<std::size_t>(r * 4 + c)]];
		context->LogInfo(row.c_str());
	}
}

auto SkbeltCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		E("Style", Sect, "style", "dots", {{"dots", "Dots"}, {"bars", "Bars"}}),
		E("Position", Sect, "position", "right", {{"right", "Right edge"}, {"bottom", "Bottom"}, {"top", "Top"}}),
		N("Size", Sect, "scale", "1.0", 0.5f, 2.0f, 0.1f, U::Percent),
		H("Colours"),
		C("Healing", Sect, "healing_color", ColourDefaults[0]), C("Mana", Sect, "mana_color", ColourDefaults[1]),
		C("Rejuvenation", Sect, "rejuv_color", ColourDefaults[2]), C("Thawing", Sect, "thawing_color", ColourDefaults[3]),
		C("Antidote", Sect, "antidote_color", ColourDefaults[4]), C("Stamina", Sect, "stamina_color", ColourDefaults[5]),
		C("Town Portal (hollow)", Sect, "townportal_color", ColourDefaults[6]),
		C("Identify (hollow)", Sect, "identify_color", ColourDefaults[7]),
		H("Position nudge"),
		N("Left / right", Sect, "offset_x", "0", -50, 50, 1, U::Px, true), N("Up / down", Sect, "offset_y", "0", -50, 50, 1, U::Px, true),
	};
}

}  // namespace

auto BeltNotchesInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Belt Notches",
		.desc = "Potion marks on the belt",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.dataPanel = "HUDPanel",
		.dataWidget = "SkNotch00",
	});
	ReadSettings();
	if (context->QueryService(&InvSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(InvSvc, D2RL::InventoryServiceRequiredSize)) InvSvc = nullptr;
	if (context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)) ItemSvc = nullptr;
	if (InvSvc == nullptr || ItemSvc == nullptr || !D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceSetImageSpriteFieldEnd)) {
		context->LogInfo("Belt Notches: needs the inventory/item services and setImageSprite - off.");
		return false;
	}
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		context->LogInfo("Belt Notches: no overlay service (used as the update clock) - off.");
		return false;
	}
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, 0, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		context->LogInfo("Belt Notches: overlay callback refused - off.");
		return false;
	}
	if (!context->RegisterConsoleCommand("skbelt", SkbeltCommand, "Skorbis: Belt Notches state (settings, belt rows, every belt slot)."))
		context->LogInfo("Belt Notches: console command skbelt could not be registered.");
	context->LogInfo("Belt Notches on (console skbelt).");
	return true;
}

void BeltNotchesUnload() noexcept {
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
