// Skorbis QoL Bundle - module "Label Borders" ([label_borders], off at first): a line in the colour of the kind around the names of drops
// (hold Alt, or the one name under the mouse, whose box tip_box.cpp hands over).
// Perfect items have the colour of Perfect Items, drops that meet a ticked rule of the Loot Filter the colour of Loot Filter Marks; perfect goes
// first, then the rule, then the kind, as for the pillars. Label Signs shows only the sign of an item = there is no name, so no border.
// The circle of the sign before such a name has the look and the colour of the border too (LabelBorderRing, called by label_signs.cpp).
// No hook: the SDK's ground label listener tells which names are built, the place comes from the game's list (ground_native.cpp, read only).
// Console "skborder".

#include "qol.h"
#include "settings_model.h"

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/shared_events.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

namespace Ov = D2RL::Overlay;
const char* const Sect = "label_borders";

const D2RL::PluginContext*      Ctx     = nullptr;
const D2RL::OverlayService*     Overlay = nullptr;
const D2RL::ItemService*        ItemSvc = nullptr;
const D2RL::SharedEventService* Events  = nullptr;
D2RL::SharedEvents::ListenerHandle LabelCb = D2RL::SharedEvents::InvalidHandle;
Ov::ListenerHandle                 DrawCb  = Ov::InvalidListenerHandle;
std::string Status = "not started";

// ---- settings (UI thread, like all of this) --------------------------------------------------------------------------------------------
enum Kind : int { Uniques, Sets, HighRunes, Runes, Rares, Magics, Crafted, KindCount, Perfect = KindCount, Rule, ColourCount };
struct KindInfo { const char* key; const char* label; const char* on; const char* colourKey; const char* colour; };   // on = at first; colours = those of the names
const KindInfo Kinds[KindCount] {
	{"uniques", "Uniques", "true", "unique_color", "199,179,119"},
	{"sets", "Sets", "true", "set_color", "0,255,0"},
	{"high_runes", "High runes", "true", "high_rune_color", "255,168,0"},
	{"runes", "Other runes", "false", "rune_color", "255,168,0"},
	{"rares", "Rare items", "false", "rare_color", "255,255,100"},
	{"magic", "Magic items", "false", "magic_color", "110,110,255"},
	{"crafted", "Crafted items", "false", "crafted_color", "255,168,0"},
};
const char* const RuneNames[33] = {"El", "Eld", "Tir", "Nef", "Eth", "Ith", "Tal", "Ral", "Ort", "Thul", "Amn", "Sol", "Shael", "Dol", "Hel", "Io", "Lum",
	"Ko", "Fal", "Lem", "Pul", "Um", "Mal", "Ist", "Gul", "Vex", "Ohm", "Lo", "Sur", "Ber", "Jah", "Cham", "Zod"};
enum class Look { Line, Glow, Dark };
struct Settings {
	bool on = false, show[KindCount] {};
	Look look = Look::Line;
	int  highFrom = 26;
	std::array<Ov::Color, ColourCount> colour {};
} Cfg;
std::uint32_t CfgGen = 0xFFFFFFFF;
auto ColourOf(const SkModel::Colour& c) -> Ov::Color { return {static_cast<float>(c.r) / 255, static_cast<float>(c.g) / 255, static_cast<float>(c.b) / 255, 1}; }
void ReadSettings() {
	if (CfgGen == CfgGeneration()) return;
	CfgGen = CfgGeneration();
	Cfg.on = CfgBool(Sect, "enabled", false) && MarksOn();
	for (std::size_t i = 0; i < KindCount; ++i) {
		Cfg.show[i]   = CfgBool(Sect, Kinds[i].key, Kinds[i].on[0] == 't');
		Cfg.colour[i] = ColourOf(SkModel::RgbOr(CfgText(Sect, Kinds[i].colourKey, Kinds[i].colour), Kinds[i].colour));
	}
	Cfg.colour[Perfect] = ColourOf(SkModel::RgbOr(CfgText("perfect", "colour", "190,100,255"), "190,100,255"));
	const std::uint32_t rule = LootMarksColour();
	Cfg.colour[Rule] = ColourOf({static_cast<int>(rule >> 16 & 0xFF), static_cast<int>(rule >> 8 & 0xFF), static_cast<int>(rule & 0xFF)});
	const std::string look = CfgText(Sect, "look", "line"), from = CfgText(Sect, "high_from", "Vex");
	Cfg.look = look == "glow" ? Look::Glow : look == "dark" ? Look::Dark : Look::Line;
	const auto rune = std::find(std::begin(RuneNames), std::end(RuneNames), from);
	Cfg.highFrom = rune == std::end(RuneNames) ? 26 : static_cast<int>(rune - std::begin(RuneNames)) + 1;
}

// ---- which colour -----------------------------------------------------------------------------------------------------------------------
auto KindOf(const D2RL::Items::ItemInfo& it) -> int {   // -1 = no border
	if (PerfectDrop(it) == 1) return Perfect;
	if (LootMarked(it) && LootShown(it.runtimeId)) return Rule;
	const auto shown = [](Kind k) { return Cfg.show[k] ? static_cast<int>(k) : -1; };
	const char a = static_cast<char>(it.code), b = static_cast<char>(it.code >> 8), c = static_cast<char>(it.code >> 16), d = static_cast<char>(it.code >> 24);
	if (a == 'r' && b >= '0' && b <= '3' && c >= '0' && c <= '9' && (d == 0 || d == ' ')) return shown((b - '0') * 10 + c - '0' >= Cfg.highFrom ? HighRunes : Runes);
	using Q = D2RL::Items::Quality;
	switch (it.quality) {
	case Q::Unique:  return shown(Uniques);
	case Q::Set:     return shown(Sets);
	case Q::Rare:    return shown(Rares);
	case Q::Magic:   return shown(Magics);
	case Q::Crafted: return shown(Crafted);
	default:         return -1;
	}
}

// ---- the names on the screen --------------------------------------------------------------------------------------------------------------
struct Seen { int colour; std::uint64_t at; };
std::unordered_map<std::uint32_t, Seen> Labels;   // by runtime id: names the game built just now
struct Hover { bool pending = false; int colour = 0; GroundLabel box {}; std::uint64_t at = 0; } Mouse;   // the name under the mouse
std::uint32_t Calls = 0, Found = 0, Drawn = 0, DrawResult = 0;

void __cdecl OnLabel(const D2RL::PluginContext* context, D2RL::SharedEvents::GroundItemLabelEvent* e, void*) noexcept {
	ReadSettings();
	if (!Cfg.on || e == nullptr || e->item == D2RL::InvalidItemHandle || !GroundLabelsReady()) return;
	++Calls;
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	if (static_cast<std::uint32_t>(ItemSvc->getItemInfo(context, e->item, &info)) != 0) return;
	const int colour = KindOf(info);
	if (colour < 0) { Labels.erase(info.runtimeId); return; }
	++Found;
	if (TipBoxDrawing()) { Mouse.pending = true; Mouse.colour = colour; Mouse.box.unit = info.runtimeId; }
	else Labels[info.runtimeId] = {colour, NowMs()};
}

// ---- drawing: every border of a frame in one call ---------------------------------------------------------------------------------------------
std::vector<Ov::Vertex>    Vx;
std::vector<std::uint16_t> Ix;
struct Box { float l, t, r, b; [[nodiscard]] auto Out(float by) const -> Box { return {l - by, t - by, r + by, b + by}; } };
auto Faint(Ov::Color c, float a) -> Ov::Color { c.alpha = a; return c; }
void Quad(const Ov::Point (&p)[4], const Ov::Color& first, const Ov::Color& last) {   // points 0 and 1 have the first colour, 2 and 3 the last one
	const auto n = static_cast<std::uint16_t>(Vx.size());
	for (int i = 0; i < 4; ++i) Vx.push_back({p[i], {0, 0}, i < 2 ? first : last});
	for (const int i : {0, 1, 2, 0, 2, 3}) Ix.push_back(static_cast<std::uint16_t>(n + i));
}
void Ring(const Box& a, const Box& b, const Ov::Color& at, const Ov::Color& bt) {   // the room between two boxes, from the colour of a to the colour of b
	const Ov::Point p[4] {{a.l, a.t}, {a.r, a.t}, {a.r, a.b}, {a.l, a.b}}, q[4] {{b.l, b.t}, {b.r, b.t}, {b.r, b.b}, {b.l, b.b}};
	for (int i = 0; i < 4; ++i) {
		const int k = (i + 1) % 4;
		const Ov::Point side[4] {p[i], p[k], q[k], q[i]};
		Quad(side, at, bt);
	}
}
void Border(const GroundLabel& label, bool mouse, int colour) {
	GroundLabel n {};
	if (!LabelSignName(label, mouse, n) || n.w < 4 || n.h < 4) return;   // only the sign: no name, no border
	const Ov::Color& c = Cfg.colour[static_cast<std::size_t>(colour)];
	const float one = std::max(1.0f, std::round(n.h / 36)), thick = Cfg.look == Look::Glow ? 3 * one : 2 * one;   // a name is 36 pixels high at 1440 lines
	const Box   name {std::round(n.x), std::round(n.y), std::round(n.x + n.w), std::round(n.y + n.h)}, in = name.Out(one - thick), out = name.Out(one);
	if (Cfg.look == Look::Dark) {   // a thin coat of the colour: the box of the name is dark, and the name has the colour already
		const Ov::Point all[4] {{in.l, in.t}, {in.r, in.t}, {in.r, in.b}, {in.l, in.b}};
		Quad(all, Faint(c, 0.2f), Faint(c, 0.2f));
	}
	if (Cfg.look == Look::Glow) {
		Ring(out, out.Out(7 * one), Faint(c, 0.5f), Faint(c, 0));
		Ring(in, in.Out(-6 * one), Faint(c, 0.4f), Faint(c, 0));
	}
	Ring(in, out, c, c);
	++Drawn;
}

void Draw(const D2RL::PluginContext* context, Ov::CanvasHandle canvas) {
	if (!Ix.empty()) DrawResult = static_cast<std::uint32_t>(Overlay->drawTriangles(context, canvas, Ov::InvalidImageHandle, Vx.data(), static_cast<std::uint32_t>(Vx.size()), Ix.data(), static_cast<std::uint32_t>(Ix.size())));
	Vx.clear();
	Ix.clear();
}
void Halo(float x, float y, float from, float to, const Ov::Color& at, const Ov::Color& bt) {   // a ring of light, from one radius to another
	constexpr int Steps = 48;
	const auto on = [&](int i, float r) { const float a = 6.2831853f * static_cast<float>(i) / Steps; return Ov::Point {x + r * std::cos(a), y + r * std::sin(a)}; };
	for (int i = 0; i < Steps; ++i) {
		const Ov::Point part[4] {on(i, from), on(i + 1, from), on(i + 1, to), on(i, to)};
		Quad(part, at, bt);
	}
}

auto __cdecl OnDraw(const D2RL::PluginContext* context, const Ov::Frame* frame, void*) noexcept -> Ov::FrameResult {
	const std::uint64_t now = NowMs();
	Drawn = 0;
	Vx.clear();
	Ix.clear();
	std::erase_if(Labels, [&](const auto& l) { return now - l.second.at > 80; });
	const bool mouse = Mouse.at != 0 && now - Mouse.at <= 80;
	if (!Cfg.on || (Labels.empty() && !mouse)) return Ov::FrameResult::Nothing;
	if (!Labels.empty()) {
		GroundLabel list[64];
		const int n = GroundLabels(list, 64);
		for (int i = 0; i < n; ++i)
			if (const auto at = Labels.find(list[i].unit); at != Labels.end()) Border(list[i], false, at->second.colour);
	}
	if (mouse) Border(Mouse.box, true, Mouse.colour);
	if (Ix.empty()) return Ov::FrameResult::Nothing;
	Draw(context, frame->canvas);
	return DrawResult == 0 ? Ov::FrameResult::Drawn : Ov::FrameResult::Nothing;
}

// ---- console, Options > Extensions ---------------------------------------------------------------------------------------------------------
auto Command(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	char line[240];
	std::snprintf(line, sizeof(line), "skborder: %s; %s; names asked %u, with a border %u; %u borders in the last picture (result %u)", Status.c_str(), Cfg.on ? "on" : "off", Calls, Found, Drawn, DrawResult);
	command->plugin->LogInfo(line);
	command->plugin->WriteConsoleMessage(line);
	return D2RL::ConsoleCommandResult::Handled;
}
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Opt> runes;
	for (const char* n : RuneNames) runes.push_back({n, n});
	std::vector<Item> v {E("Look", Sect, "look", "line", {{"line", "Thin line"}, {"glow", "Line that glows"}, {"dark", "Line + dark colour"}}), H("Border around")};
	for (const auto& k : Kinds) {
		v.push_back(B(k.label, Sect, k.key, k.on));
		if (&k == &Kinds[HighRunes]) v.push_back(E("High runes from", Sect, "high_from", "Vex", runes));
	}
	v.push_back(X("Perfect items and drops for a ticked Loot Filter rule"));
	v.push_back(X("always have one. The colours are those of Perfect Items"));
	v.push_back(X("and Loot Filter Marks. The circle of the sign follows"));
	v.push_back(X("the border. Only the sign, no name = no border."));
	v.push_back(H("Colours"));
	for (const auto& k : Kinds) v.push_back(C(k.label, Sect, k.colourKey, k.colour));
	return v;
}

}  // namespace

auto LabelBordersHoverPending() noexcept -> bool { return std::exchange(Mouse.pending, false); }
void LabelBordersHoverBox(int x, int y, int w, int h) noexcept {
	if (w <= 0 || h <= 0) return;
	Mouse.box = {Mouse.box.unit, static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)};
	Mouse.at = NowMs();
}

void LabelBorderRing(const D2RL::PluginContext* context, Ov::CanvasHandle canvas, std::uint32_t unit, bool mouse, float x, float y, float d, bool over) noexcept {
	if (!Cfg.on || Overlay == nullptr) return;
	int colour = -1;
	if (mouse) { if (Mouse.at != 0 && Mouse.box.unit == unit && NowMs() - Mouse.at <= 80) colour = Mouse.colour; }
	else if (const auto at = Labels.find(unit); at != Labels.end()) colour = at->second.colour;
	if (colour < 0) return;
	const Ov::Color& c = Cfg.colour[static_cast<std::size_t>(colour)];
	const float one = std::max(1.0f, std::round(d / 47)), line = d * 4 / 76;   // the sign's own circle: a line of 4 in 76
	const Ov::Point middle {x, y};
	if (!over) {
		if (Cfg.look == Look::Glow) Halo(x, y, d / 2, d / 2 + 7 * one, Faint(c, 0.5f), Faint(c, 0));
		return Draw(context, canvas);
	}
	if (Cfg.look == Look::Glow) {
		Halo(x, y, d / 2 - line, d / 2 - line - 6 * one, Faint(c, 0.4f), Faint(c, 0));
		Draw(context, canvas);
	}
	if (Cfg.look == Look::Dark) { const Ov::Color coat = Faint(c, 0.2f); (void)Overlay->drawFilledCircle(context, canvas, &middle, d / 2 - line, &coat); }
	(void)Overlay->drawCircle(context, canvas, &middle, d / 2 - line / 2, &c, std::max(line + 0.5f, (Cfg.look == Look::Glow ? 3 : 2) * one));
}

void LabelBordersSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Label Borders",
		.desc = "A border around the names of good drops",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "false",
		.items = Items,
		.note = MarksNote,
	});
}

auto LabelBordersInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	ReadSettings();
	if (!context->RegisterConsoleCommand("skborder", Command, "Skorbis: Label Borders state (names, borders)."))
		context->LogInfo("Label Borders: console command skborder could not be registered.");
	const auto off = [&](const char* why) { Status = why; context->LogInfo(("Label Borders: " + Status).c_str()); return false; };
	if (!GroundLabelsReady()) return off("off: other game build");
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceDrawFilledCircleFieldEnd)
		|| context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)
		|| context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceGroundItemLabelFieldEnd))
		return off("off: needs D2RLoader 1.4.2 or newer");
	// before Label Signs (priority 0): the sign lies over the left end of the line
	const Ov::FrameListenerRegistration draw {.structSize = Ov::FrameListenerRegistrationSize, .flags = 0, .priority = 1, .reserved = 0,
		.phase = Ov::Phase::AfterGameUi, .minIntervalMs = 0, .callback = OnDraw, .userData = nullptr};
	if (Overlay->registerFrameListener(context, &draw, &DrawCb) != Ov::Result::Success) return off("off: overlay callback refused");
	const D2RL::SharedEvents::GroundItemLabelListener label {D2RL::SharedEvents::GroundItemLabelListenerSize, 0, -50, 0, OnLabel, nullptr};
	if (Events->registerGroundItemLabelListener(context, &label, &LabelCb) != D2RL::SharedEvents::Result::Success) return off("off: label listener refused");
	Status = "ready";
	context->LogInfo("Label Borders ready (console skborder).");
	return true;
}

void LabelBordersUnload() noexcept {
	if (Ctx == nullptr) return;
	if (Events != nullptr && LabelCb != D2RL::SharedEvents::InvalidHandle) (void)Events->unregisterGroundItemLabelListener(Ctx, LabelCb);
	if (Overlay != nullptr && DrawCb != Ov::InvalidListenerHandle) (void)Overlay->unregisterListener(Ctx, DrawCb);
	LabelCb = D2RL::SharedEvents::InvalidHandle;
	DrawCb  = Ov::InvalidListenerHandle;
}
