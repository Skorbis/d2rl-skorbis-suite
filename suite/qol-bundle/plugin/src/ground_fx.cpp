// Skorbis QoL Bundle - module "Ground Effects" ([ground_effects]): a light on the ground for good drops.
// High runes: an orange pillar of light. Uniques: a gold one, sets: a green one, or any other colour. (Ring of fire on middle runes, sparkles on low runes: the data
// mod, effects of the game itself on the rune models, d2rmm/mod.js runeEffects.)
// Perfect uniques, sets and runewords: a purple one, also before they are identified (perfect.cpp, PerfectDrop). Drops that meet a ticked rule of the Loot
// Filter: a light blue one, with the switch and the colour of Loot Filter Marks (loot_marks.cpp). Perfect goes first, then the rule, then the kind.
// Every kind has its own switch, all of them work at once (no restart, no files: the pictures are made here at the first drop).
// No hook: the ground items, the projection and the drawing are all SDK. Drawn over the world and below the game's UI, so also over
// monsters and players that stand in front of the drop. Mockup of the look: packages/ui-ground-effects-mockup.
// Console "skfxground".

#include "qol.h"
#include "overlay_draw.h"
#include "settings_model.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

namespace Ov = D2RL::Overlay;
const char* const Sect = "ground_effects";
constexpr float Pi2 = 6.2831853f;

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
const D2RL::InventoryService* Inv     = nullptr;
Ov::ListenerHandle            DrawCb  = Ov::InvalidListenerHandle;
std::string Status = "not started";

// ---- settings (UI thread) ------------------------------------------------------------------------------------------------------
const char* const RuneNames[33] = {"El", "Eld", "Tir", "Nef", "Eth", "Ith", "Tal", "Ral", "Ort", "Thul", "Amn", "Sol", "Shael", "Dol", "Hel", "Io", "Lum",
	"Ko", "Fal", "Lem", "Pul", "Um", "Mal", "Ist", "Gul", "Vex", "Ohm", "Lo", "Sur", "Ber", "Jah", "Cham", "Zod"};
// the colour of each pillar; with these the pillar has its hand made shades, any other colour gets computed ones (RampOf)
constexpr int Kinds = 5, OwnKinds = 4, HandMade = 3;   // order: Fx::Orange, Gold, Green, Purple, Blue; the colour of the last one is a setting of Loot Filter Marks
const struct { const char* key; const char* def; } Cols[OwnKinds] = {{"high_color", "255,120,10"}, {"unique_color", "214,192,128"}, {"set_color", "0,248,0"}, {"perfect_color", "190,100,255"}};
struct Settings {
	std::array<SkModel::Colour, Kinds> colour {};
	bool  on = true, high = true, unique = true, set = true, perfect = true, rules = false;
	int   highFrom = 26;
	float size = 1, light = 1;
} Cfg;
std::uint32_t CfgGen = 0xFFFFFFFF;
auto RuneSetting(const char* key, int fallback) -> int {
	const std::string v = CfgText(Sect, key, RuneNames[fallback - 1]);
	for (int i = 0; i < 33; ++i) if (v == RuneNames[i]) return i + 1;
	return fallback;
}
void ReadSettings() {
	if (CfgGen == CfgGeneration()) return;
	CfgGen = CfgGeneration();
	Cfg.on         = CfgBool(Sect, "enabled", true) && MarksOn();
	Cfg.high       = CfgBool(Sect, "high_runes", true);
	Cfg.unique     = CfgBool(Sect, "uniques", true);
	Cfg.set        = CfgBool(Sect, "sets", true);
	Cfg.perfect    = CfgBool(Sect, "perfect", true);
	Cfg.rules      = LootMarksPillar();
	const std::uint32_t blue = LootMarksColour();
	Cfg.colour[OwnKinds] = {static_cast<int>(blue >> 16 & 0xFF), static_cast<int>(blue >> 8 & 0xFF), static_cast<int>(blue & 0xFF)};
	Cfg.highFrom   = RuneSetting("high_from", 26);
	for (std::size_t i = 0; i < OwnKinds; ++i) Cfg.colour[i] = SkModel::RgbOr(CfgText(Sect, Cols[i].key, Cols[i].def), Cols[i].def);
	Cfg.size       = std::clamp(CfgFloat(Sect, "size_percent", 100), 50.0f, 200.0f) / 100.0f;
	Cfg.light      = std::clamp(CfgFloat(Sect, "brightness_percent", 100), 20.0f, 100.0f) / 100.0f;
}

// ---- which effect (UI thread) ----------------------------------------------------------------------------------------------------
enum class Fx : std::uint8_t { None, Orange, Gold, Green, Purple, Blue };
auto FxOf(const D2RL::Items::ItemInfo& it) -> Fx {   // by its kind
	if (!Cfg.on) return Fx::None;
	const char a = static_cast<char>(it.code), b = static_cast<char>(it.code >> 8), c = static_cast<char>(it.code >> 16), d = static_cast<char>(it.code >> 24);
	if (a == 'r' && b >= '0' && b <= '3' && c >= '0' && c <= '9' && (d == 0 || d == ' ')) {
		const int n = (b - '0') * 10 + c - '0';
		return Cfg.high && n >= Cfg.highFrom && n <= 33 ? Fx::Orange : Fx::None;
	}
	if (it.quality == D2RL::Items::Quality::Unique) return Cfg.unique ? Fx::Gold : Fx::None;
	if (it.quality == D2RL::Items::Quality::Set) return Cfg.set ? Fx::Green : Fx::None;
	return Fx::None;
}

// ---- the drops near the player + where they are on the screen (UI thread) ----------------------------------------------------------
struct Drop { float x = 0, y = 0; Fx fx = Fx::None; std::uint64_t since = 0; std::uint32_t seen = 0; };
std::unordered_map<std::uint32_t, Drop> Drops;   // by runtime id
struct Placed { Ov::Point at, right, down; Fx fx; std::uint32_t id; std::uint64_t since; };   // right / down: one step of the ground on the screen
struct Picture { std::vector<Placed> list; std::uint64_t at = 0; } Shown;
std::mutex Lock;
std::atomic<float> ScreenW {0}, ScreenH {0};
std::uint32_t Scan = 0, Seen = 0, Hidden = 0, ItemResult = 0, PlaceResult = 0;
std::uint64_t ScanAt = 0;
float StepW = 0, StepH = 0;

auto __cdecl OnItem(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void*) noexcept -> D2RL::Inventory::IterationAction {
	++Seen;
	Fx fx = FxOf(*item);
	const bool perfect = Cfg.on && Cfg.perfect && PerfectDrop(*item) == 1;   // not known yet: the next look, 100 ms later
	const bool rule    = Cfg.rules && LootMarked(*item);
	if (fx == Fx::None && !perfect && !rule) return D2RL::Inventory::IterationAction::Continue;
	if (!LootShown(item->runtimeId)) { ++Hidden; return D2RL::Inventory::IterationAction::Continue; }
	if (perfect) fx = Fx::Purple;
	else if (rule) fx = Fx::Blue;
	Drop& d = Drops[item->runtimeId];
	if (d.since == 0) d.since = NowMs();
	d.x = static_cast<float>(item->x);
	d.y = static_cast<float>(item->y);
	d.fx = fx;
	d.seen = Scan;
	return D2RL::Inventory::IterationAction::Continue;
}
void ScanDrops(const D2RL::PluginContext* c) {
	D2RL::PlayerHandle player {};
	++Scan;
	Seen = Hidden = 0;
	ItemResult = 0xFFFFFFFF;
	if (Inv->getLocalPlayer(c, &player) == D2RL::Inventory::Result::Success) {
		const D2RL::Inventory::ItemFilter filter {D2RL::Inventory::ItemFilterSize, 0, D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Ground), 0};
		ItemResult = static_cast<std::uint32_t>(Inv->forEachGroundItem(c, player, &filter, OnItem, nullptr));
	}
	std::erase_if(Drops, [](const auto& e) { return e.second.seen != Scan; });
}

void Collect(const D2RL::PluginContext* c) {
	ReadSettings();
	Picture p;
	p.at = NowMs();
	if ((Cfg.on || (Cfg.rules && LootMarksInUse())) && GameRunning()) {
		if (p.at - ScanAt > 100) { ScanAt = p.at; ScanDrops(c); }
		const float w = ScreenW.load(), h = ScreenH.load();
		for (const auto& [id, d] : Drops) {
			const Ov::WorldPosition at {d.x, d.y}, r {d.x + 1, d.y - 1}, l {d.x + 1, d.y + 1};
			Placed q {{}, {}, {}, d.fx, id, d.since};
			bool in = false, any = false;
			PlaceResult = static_cast<std::uint32_t>(Overlay->worldToScreen(c, &at, &q.at, &in));
			if (PlaceResult != 0 || q.at.x < -200 || q.at.x > w + 200 || q.at.y < -100 || q.at.y > h + 1200 * Cfg.size) continue;
			if (Overlay->worldToScreen(c, &r, &q.right, &any) != Ov::Result::Success || Overlay->worldToScreen(c, &l, &q.down, &any) != Ov::Result::Success) continue;
			q.right = {q.right.x - q.at.x, q.right.y - q.at.y};
			q.down  = {q.down.x - q.at.x, q.down.y - q.at.y};
			StepW = q.right.x;
			StepH = q.down.y;
			if (StepW < 4 || StepW > 600) continue;   // no usable projection (a drop outside the view)
			p.list.push_back(q);
		}
		std::sort(p.list.begin(), p.list.end(), [](const Placed& a, const Placed& b) { return a.at.y < b.at.y; });
		if (p.list.size() > 60) p.list.resize(60);
	} else if (!Drops.empty()) Drops.clear();
	const std::lock_guard<std::mutex> hold(Lock);
	Shown = std::move(p);
}
// Frame listeners run on the UI thread: we look and draw in the same call, so an effect stays on its spot while the camera moves (one frame
// earlier = 8 to 15 pixels beside it when running). Should a loader call us on another thread, the look goes through the UI queue.
bool Direct = true;
std::atomic_bool Queued {false};
void __cdecl Poll(const D2RL::PluginContext* context, void*) noexcept {
	Queued.store(false);
	Collect(context);
}

// ---- the pictures (drawing thread, made once) ----------------------------------------------------------------------------------------
struct Rgb { float r, g, b; };
using Ramp = std::array<std::pair<float, Rgb>, 5>;
const Ramp OrangeRamp{{{0.0f, {214, 62, 0}}, {0.3f, {246, 86, 4}}, {0.55f, {255, 124, 12}}, {0.8f, {255, 184, 34}}, {1.0f, {255, 236, 96}}}};
const Ramp GoldRamp  {{{0.0f, {150, 124, 62}}, {0.25f, {178, 154, 90}}, {0.5f, {206, 184, 120}}, {0.8f, {240, 222, 164}}, {1.0f, {255, 250, 226}}}};
const Ramp GreenRamp {{{0.0f, {0, 170, 0}}, {0.25f, {0, 210, 0}}, {0.5f, {0, 248, 0}}, {0.8f, {96, 255, 84}}, {1.0f, {204, 255, 190}}}};
const Ramp WhiteRamp {{{0.0f, {255, 255, 255}}, {0.25f, {255, 255, 255}}, {0.5f, {255, 255, 255}}, {0.75f, {255, 255, 255}}, {1.0f, {255, 255, 255}}}};
auto Mix(const Ramp& ramp, float i) -> Rgb {
	i = std::clamp(i, 0.0f, 1.0f);
	for (std::size_t k = 1; k < ramp.size(); ++k)
		if (i <= ramp[k].first) {
			const float f = (i - ramp[k - 1].first) / (ramp[k].first - ramp[k - 1].first);
			const Rgb &a = ramp[k - 1].second, &b = ramp[k].second;
			return {a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f};
		}
	return ramp.back().second;
}
// the shades of a pillar in any colour, built like the three hand made ones: deep at the edge, the colour itself, nearly white in the middle
auto RampOf(std::size_t kind, const SkModel::Colour& c) -> Ramp {
	if (kind < HandMade && c == SkModel::RgbOr("", Cols[kind].def)) return kind == 0 ? OrangeRamp : kind == 1 ? GoldRamp : GreenRamp;
	const auto shade = [&](float dark, float white) {
		const auto one = [&](int v) { const float a = static_cast<float>(v) * dark; return a + (255 - a) * white; };
		return Rgb {one(c.r), one(c.g), one(c.b)};
	};
	return {{{0.0f, shade(0.72f, 0)}, {0.25f, shade(0.86f, 0)}, {0.5f, shade(1, 0)}, {0.8f, shade(1, 0.36f)}, {1.0f, shade(1, 0.8f)}}};
}
auto Hash(int x, int y, int seed) -> float {
	std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393U + static_cast<std::uint32_t>(y) * 668265263U + static_cast<std::uint32_t>(seed) * 2246822519U;
	h = (h ^ (h >> 13)) * 1274126177U;
	return static_cast<float>((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}
// smooth noise, repeats after cx cells in x and cy cells in y
auto Noise(float u, float v, int cx, int cy, int seed) -> float {
	float sum = 0, all = 0, amp = 1;
	for (int o = 0; o < 4; ++o, amp *= 0.55f, cx *= 2, cy *= 2) {
		const float x = u * static_cast<float>(cx), y = v * static_cast<float>(cy);
		const int   xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
		float fx = x - std::floor(x), fy = y - std::floor(y);
		fx = fx * fx * (3 - 2 * fx);
		fy = fy * fy * (3 - 2 * fy);
		const auto at = [&](int a, int b) { return Hash(((a % cx) + cx) % cx, ((b % cy) + cy) % cy, seed + o); };
		sum += amp * ((at(xi, yi) * (1 - fx) + at(xi + 1, yi) * fx) * (1 - fy) + (at(xi, yi + 1) * (1 - fx) + at(xi + 1, yi + 1) * fx) * fy);
		all += amp;
	}
	return sum / all;
}
enum Tex : int { TexStar, TexPool, TexLick, TexPillar, TexCount = TexPillar + Kinds };   // TexPillar + kind
Ov::ImageHandle Images[TexCount] {};
std::array<SkModel::Colour, Kinds> Painted {};   // the colours the pillars were made in
std::uint32_t   ImageResult = 0;
std::uint64_t   ImageTry = 0;
bool            ImagesReady = false;

template <class F> auto Make(int w, int h, const Ramp& ramp, float gain, float power, F&& light) -> Ov::ImageHandle {
	std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) {
			const float i = std::clamp(light((static_cast<float>(x) + 0.5f) / static_cast<float>(w), (static_cast<float>(y) + 0.5f) / static_cast<float>(h)), 0.0f, 1.0f);
			const Rgb   c = Mix(ramp, i);
			auto* p = &px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4];
			p[0] = static_cast<std::uint8_t>(c.r);
			p[1] = static_cast<std::uint8_t>(c.g);
			p[2] = static_cast<std::uint8_t>(c.b);
			p[3] = static_cast<std::uint8_t>(std::pow(std::clamp(i * gain, 0.0f, 1.0f), power) * 255.0f + 0.5f);
		}
	const Ov::ImageDescription d {Ov::ImageDescriptionSize, 0, static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), px.data(), static_cast<std::uint32_t>(w * 4), 0};
	Ov::ImageHandle image = Ov::InvalidImageHandle;
	const auto r = Overlay->createImage(Ctx, &d, &image);
	if (r != Ov::Result::Success) ImageResult = static_cast<std::uint32_t>(r);
	return image;
}
// The pillar: as high as four and a half characters, widest and brightest at the foot, thin and faint at the top.
constexpr float PillarHigh = 977, PillarBelow = 24, PillarHalf = 78;   // in mockup pixels (a character = 217)
auto PillarLight(float u, float v) -> float {   // u across, v from the top (0) to a little below the ground (1)
	const float up = PillarHigh - v * (PillarHigh + PillarBelow), h = std::clamp(up / PillarHigh, 0.0f, 1.0f), x = (u - 0.5f) * 2 * PillarHalf;
	const float fall = up < 0 ? std::exp(-(up / 11) * (up / 11)) : std::pow(1 - h, 1.35f), w = 12.6f - 6.5f * h;
	const auto  bell = [&](float s) { return std::exp(-(x / (w * s)) * (x / (w * s))); };
	return (bell(1) * 0.62f * fall + bell(0.45f) * 0.55f * fall * fall + bell(2.6f) * 0.20f * fall) * std::clamp(std::min(u, 1 - u) / 0.06f, 0.0f, 1.0f);
}
auto MakeImages() -> bool {
	for (std::size_t i = 0; i < Kinds; ++i) {   // another colour in the settings: that pillar is made again
		auto& image = Images[TexPillar + i];
		if (image == Ov::InvalidImageHandle || Painted[i] == Cfg.colour[i]) continue;
		(void)Overlay->releaseImage(Ctx, image);
		image = Ov::InvalidImageHandle;
		ImagesReady = false;
		ImageTry = 0;
	}
	if (ImagesReady) return true;
	const auto now = NowMs();
	if (ImageTry != 0 && now - ImageTry < 5000) return false;
	ImageTry = now;
	ImageResult = 0;
	const auto radius = [](float u, float v) { return std::hypot(u - 0.5f, v - 0.5f) * 2; };
	const auto make = [&](int t, auto&& f) { if (Images[t] == Ov::InvalidImageHandle) Images[t] = f(); };
	make(TexStar, [&] { return Make(128, 128, WhiteRamp, 1, 1, [&](float u, float v) {
		const float x = std::fabs(u - 0.5f) * 2, y = std::fabs(v - 0.5f) * 2, r = radius(u, v);
		const auto ray = [](float a, float b) { return std::exp(-b / 0.032f) * std::pow(std::clamp(1 - a, 0.0f, 1.0f), 2.0f); };
		return std::max(ray(x, y), ray(y, x)) + std::exp(-(r / 0.14f) * (r / 0.14f)) * 1.1f + std::exp(-(r / 0.34f) * (r / 0.34f)) * 0.28f; }); });
	make(TexPool, [&] { return Make(256, 256, WhiteRamp, 1, 1, [&](float u, float v) {
		const float r = radius(u, v) * 170, rough = 0.35f + 1.3f * Noise(u, v, 9, 9, 71);   // light on uneven ground
		return (std::exp(-(r / 46) * (r / 46)) * 0.78f + std::exp(-(r / 92) * (r / 92)) * 0.40f * rough) * std::clamp((170 - r) / 40, 0.0f, 1.0f); }); });
	make(TexLick, [&] { return Make(32, 128, WhiteRamp, 1, 1, [](float u, float v) { const float x = (u - 0.5f) * 5;   // one tongue of light
		return std::exp(-x * x) * std::pow(v, 1.4f) * std::clamp((1 - v) / 0.12f, 0.0f, 1.0f); }); });
	for (std::size_t i = 0; i < Kinds; ++i)
		make(TexPillar + static_cast<int>(i), [&] { Painted[i] = Cfg.colour[i]; return Make(128, 512, RampOf(i, Painted[i]), 1.15f, 1, PillarLight); });
	ImagesReady = std::all_of(std::begin(Images), std::end(Images), [](auto i) { return i != Ov::InvalidImageHandle; });
	return ImagesReady;
}

// ---- drawing (drawing thread) -----------------------------------------------------------------------------------------------------------
std::vector<Ov::Vertex>    Vx;
std::vector<std::uint16_t> Ix;
std::uint32_t Drawn = 0, DrawResult = 0, Effects = 0;

void Flush(const D2RL::PluginContext* c, Ov::CanvasHandle canvas, int tex) {
	if (Ix.empty()) return;
	const auto r = Overlay->drawTriangles(c, canvas, Images[tex], Vx.data(), static_cast<std::uint32_t>(Vx.size()), Ix.data(), static_cast<std::uint32_t>(Ix.size()));
	if (r == Ov::Result::Success) ++Drawn; else DrawResult = static_cast<std::uint32_t>(r);
	Vx.clear();
	Ix.clear();
}
auto White(float a) -> Ov::Color { return {1, 1, 1, std::clamp(a, 0.0f, 1.0f)}; }
void Quad(const Ov::Point (&p)[4], const Ov::Color& col) {   // top left, top right, bottom right, bottom left
	static constexpr Ov::Point uv[4] {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
	const auto n = static_cast<std::uint16_t>(Vx.size());
	for (int i = 0; i < 4; ++i) Vx.push_back({p[i], uv[i], col});
	for (const int i : {0, 1, 2, 0, 2, 3}) Ix.push_back(static_cast<std::uint16_t>(n + i));
}
struct Spot {   // one drop: the ground around it on the screen
	Placed p;
	float  px, light;   // pixels per mockup pixel (one ground step = 77 of them), brightness 0..1
	[[nodiscard]] auto Ground(float x, float y) const -> Ov::Point {   // x to the right, y to the viewer, in mockup pixels on the flat ground
		const float a = x / 77, b = y / 77;
		return {p.at.x + p.right.x * a + p.down.x * b, p.at.y + p.right.y * a + p.down.y * b};
	}
};
void Flat(const Spot& s, float radius, const Ov::Color& col) {   // a square lying on the ground
	const Ov::Point q[4] {s.Ground(-radius, -radius), s.Ground(radius, -radius), s.Ground(radius, radius), s.Ground(-radius, radius)};
	Quad(q, col);
}
void Star(float x, float y, float size, const Ov::Color& col, bool turned) {
	Ov::Point q[4] {{x - size, y - size}, {x + size, y - size}, {x + size, y + size}, {x - size, y + size}};
	if (turned) { q[0] = {x, y - size * 1.414f}; q[1] = {x + size * 1.414f, y}; q[2] = {x, y + size * 1.414f}; q[3] = {x - size * 1.414f, y}; }
	Quad(q, col);
	const float k = 0.45f;   // a white heart
	Ov::Point w[4];
	for (int i = 0; i < 4; ++i) w[i] = {x + (q[i].x - x) * k, y + (q[i].y - y) * k};
	Quad(w, White(col.alpha * 0.8f));
}
auto Frac(float v) -> float { return v - std::floor(v); }

void DrawPillar(const D2RL::PluginContext* c, Ov::CanvasHandle cv, const Spot& s, float t, Fx kind) {
	const float k = Cfg.size * s.px, x = s.p.at.x, y = s.p.at.y;
	const int   id = static_cast<int>(s.p.id) & 0xFFFF;
	const int   which = static_cast<int>(kind) - static_cast<int>(Fx::Orange);
	const auto& own = Painted[static_cast<std::size_t>(which)];
	const auto  col = [&](float a) { return SkDraw::Rgba(own.r, own.g, own.b, a); };
	const auto  calm = [&](float at, int seed) {   // slow noise, 0..1
		const int n = static_cast<int>(std::floor(at));
		float f = at - std::floor(at);
		f = f * f * (3 - 2 * f);
		return Hash(n, id, seed) * (1 - f) + Hash(n + 1, id, seed) * f;
	};
	Flat(s, 170 * Cfg.size, col((0.82f + 0.18f * calm(t * 1.6f, 1)) * s.light));
	Flush(c, cv, TexPool);
	for (int j = 0; j < 13; ++j) {   // tongues of light around the foot, each with its own rhythm
		const float at = (static_cast<float>(j) - 6) * 6.5f + 5 * (Hash(j, id, 2) - 0.5f), side = std::exp(-(at / 30) * (at / 30));
		const float live = calm(t * (0.9f + 0.5f * Hash(j, id, 3)) + 31.0f * static_cast<float>(j), 4 + j), high = (28 + 78 * live) * side * k, w = 7 * k;
		const Ov::Point q[4] {{x + at * k - w, y - high}, {x + at * k + w, y - high}, {x + at * k + w, y + 9 * k}, {x + at * k - w, y + 9 * k}};
		Quad(q, col(0.75f * live * side * s.light));
	}
	Flush(c, cv, TexLick);
	constexpr int N = 40;   // the beam: light runs slowly up through it
	const auto n = static_cast<std::uint16_t>(Vx.size());
	for (int i = 0; i <= N; ++i) {
		const float v = static_cast<float>(i) / N, up = PillarHigh - v * (PillarHigh + PillarBelow);
		const auto  white = White((0.70f + 0.42f * calm(up / 150 - t * 0.9f + 4096, 40)) * s.light);
		Vx.push_back({{x - PillarHalf * k, y - up * k}, {0, v}, white});
		Vx.push_back({{x + PillarHalf * k, y - up * k}, {1, v}, white});
	}
	for (int i = 0; i < N; ++i)
		for (const int o : {0, 1, 3, 0, 3, 2}) Ix.push_back(static_cast<std::uint16_t>(n + i * 2 + o));
	Flush(c, cv, TexPillar + which);
	for (int j = 0; j < 4; ++j) {   // a few small sparks that rise
		const float u = Frac(t / 5.0f + static_cast<float>(j) / 4 + Hash(id, 1, 1));
		Star(x + std::sin(static_cast<float>(j) * 2.4f + u * 4) * (14 + 7 * static_cast<float>(j % 3)) * k, y - u * 260 * k, 6 * k, col(std::sin(u * Pi2 / 2) * 0.8f * s.light), false);
	}
	Flush(c, cv, TexStar);
}

auto __cdecl OnDraw(const D2RL::PluginContext* context, const Ov::Frame* frame, void*) noexcept -> Ov::FrameResult {
	ScreenW.store(frame->screenWidth);
	ScreenH.store(frame->screenHeight);
	if (Direct) {
		Collect(context);
		if (PlaceResult == static_cast<std::uint32_t>(Ov::Result::WrongThread) || ItemResult == static_cast<std::uint32_t>(D2RL::Inventory::Result::WrongThread)) Direct = false;
	} else if (!Queued.exchange(true) && Threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
	Picture p;
	{
		const std::lock_guard<std::mutex> hold(Lock);
		p = Shown;
	}
	const std::uint64_t now = NowMs();
	Effects = 0;
	if (p.at == 0 || now - p.at > 200 || p.list.empty() || !MakeImages()) return Ov::FrameResult::Nothing;
	Drawn = 0;
	const float t = static_cast<float>(now % 3600000) / 1000.0f;
	for (const auto& q : p.list) {
		const Spot s {q, q.right.x / 77, Cfg.light * std::clamp(static_cast<float>(now - q.since) / 400.0f, 0.0f, 1.0f)};
		switch (q.fx) {
		case Fx::Orange:
		case Fx::Gold:
		case Fx::Green:
		case Fx::Purple:
		case Fx::Blue:    DrawPillar(context, frame->canvas, s, t, q.fx); break;
		default: break;
		}
		++Effects;
	}
	return Drawn != 0 ? Ov::FrameResult::Drawn : Ov::FrameResult::Nothing;
}

// ---- console, Options > Extensions ---------------------------------------------------------------------------------------------------------
void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	char line[420];
	std::snprintf(line, sizeof(line), "skfxground: %s; %s; %u ground items near (result %u), %zu with an effect, %u hidden by the Loot Filter, %u drawn in %u calls (place %u, draw %u); pictures %s (result %u); one ground step = %.1f x %.1f pixels; %s",
		Status.c_str(), Cfg.on ? "on" : Cfg.rules ? "off, but for the ticked rules of the Loot Filter" : "off", Seen, ItemResult, Drops.size(), Hidden, Effects, Drawn, PlaceResult, DrawResult, ImagesReady ? "made" : "NOT made", ImageResult, StepW, StepH, Direct ? "same frame" : "one frame behind");
	context->LogInfo(line);
	context->WriteConsoleMessage(line);
	context->WriteConsoleMessage(("skfxground: runes: " + RuneFxState()).c_str());
}
auto Command(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return Threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Opt> runes;
	for (const char* n : RuneNames) runes.push_back({n, n});
	return {
		B("Pillar on high runes", Sect, "high_runes", "true"),
		E("High runes from", Sect, "high_from", "Vex", runes),
		B("Pillar on uniques", Sect, "uniques", "true"),
		B("Pillar on sets", Sect, "sets", "true"),
		B("Pillar on perfect items", Sect, "perfect", "true"),
		X("Perfect: every roll is at its best, the defense too when it can"), X("roll. Also before you identify the item (in a game of"), X("somebody else only after that)."),
		H("Colours"),
		C("High runes", Sect, Cols[0].key, Cols[0].def), C("Uniques", Sect, Cols[1].key, Cols[1].def), C("Sets", Sect, Cols[2].key, Cols[2].def),
		C("Perfect items", Sect, Cols[3].key, Cols[3].def),
		H("Look"),
		N("Size", Sect, "size_percent", "100", 50, 200, 10, U::Pct100),
		N("Brightness", Sect, "brightness_percent", "100", 20, 100, 10, U::Pct100),
		X("Drawn over monsters and players in front of it."),
		H("Middle and low runes"),
		R(N("Ring of fire: speed", Sect, "ring_speed_percent", "20", 5, 100, 5, U::Pct100)),
		R(N("Sparkles: speed", Sect, "sparkle_speed_percent", "30", 10, 100, 5, U::Pct100)),
		X("100% = as fast as in the game. On and off: D2RMM."),
	};
}

}  // namespace

void GroundFxSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Ground Effects",
		.desc = "Light pillars on good drops",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.note = MarksNote,
	});
}

auto GroundFxInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	ReadSettings();
	RuneFxInit(context);
	if (!context->RegisterConsoleCommand("skfxground", Command, "Skorbis: Ground Effects state (drops, pictures, drawing)."))
		context->LogInfo("Ground Effects: console command skfxground could not be registered.");
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceWorldToScreenFieldEnd)
		|| context->QueryService(&Inv) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(Inv, D2RL::InventoryServiceGroundItemsFieldEnd)) {
		Status = "off: needs D2RLoader 1.4.2 or newer";
		context->LogInfo(("Ground Effects: " + Status).c_str());
		return false;
	}
	// before Map Signs (priority -1), so the map lies over the effects
	const Ov::FrameListenerRegistration draw {.structSize = Ov::FrameListenerRegistrationSize, .flags = 0, .priority = 5, .reserved = 0,
		.phase = Ov::Phase::BeforeGameUi, .minIntervalMs = 0, .callback = OnDraw, .userData = nullptr};
	if (Overlay->registerFrameListener(context, &draw, &DrawCb) != Ov::Result::Success) {
		Status = "off: overlay callback refused";
		context->LogInfo(("Ground Effects: " + Status).c_str());
		return false;
	}
	Status = "ready";
	context->LogInfo("Ground Effects ready (console skfxground).");
	return true;
}

void GroundFxUnload() noexcept {
	RuneFxUnload(Ctx);
	if (Overlay == nullptr || Ctx == nullptr) return;
	if (DrawCb != Ov::InvalidListenerHandle) (void)Overlay->unregisterListener(Ctx, DrawCb);
	DrawCb = Ov::InvalidListenerHandle;
	for (auto& i : Images) {
		if (i != Ov::InvalidImageHandle) (void)Overlay->releaseImage(Ctx, i);
		i = Ov::InvalidImageHandle;
	}
	ImagesReady = false;
}
