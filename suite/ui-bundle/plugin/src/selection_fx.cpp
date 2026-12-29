// Skorbis UI Bundle - the "found item" effects of Stash Navigation: Orbit, Starlight, Embers, each in orange, blue or purple.
//
// CREDIT: ported 1:1 from Unique OC's Stash Page Grid 0.5.39 (src/search_selection_styles.hpp = the orbits + starlight,
// src/search_selection_glow.hpp = gold embers). Same shapes, counts, noise and timing; only the drawing calls are
// mapped from Dear ImGui to the D2RLoader OverlayService. His four colour versions are Gold Orbit, Ice Orbit, Ice Starlight
// and Gold Embers, with his exact colours. Used with credit to Unique OC
// (see CREDITS.md). Everything else in Stash Navigation is our own code.
// + his faint still frame on the OTHER matching items (plugin.cpp DrawSearchMatchFrame ->
// SelFxMatchFrame, ported 1:1 with credit). OUR CHANGES on top of the port: the other colour versions
// (orange Starlight, blue Embers, everything in purple); the orbit track has the big rounded turn in all
// four corners (MakeOrbitTrack: small = large; his track has small turns top-right + bottom-left).
//
// Mapping (OverlayService 0.5.0 has lines, rectangles, fills and clips only):
//   AddLine            -> drawLine (same thickness; segments overlap at the joints exactly like ImGui's separate AddLine calls)
//   AddCircleFilled    -> a true disc from 1 px horizontal slices (a rounded fill is only a smoothed square in the SDK)
//   AddRect (rounded)  -> four edge bars + quarter arcs from drawLine pieces (drawRectangle always has sharp corners)
//   AddRectFilled (r)  -> drawFilledRectangle with that rounding
//   PushClipRect(grid) -> pushClip on the stash grid

#include "selection_fx.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace {

using namespace D2RL::Overlay;

constexpr float Pi  = 3.14159265358979f;
constexpr float Tau = 2.f * Pi;

struct V2 { float x, y; };
struct V4 { float x, y, z, w; };   // left, top, right, bottom (ImVec4 box as in the original)

const D2RL::PluginContext*    Ctx = nullptr;
const D2RL::OverlayService*   Ov  = nullptr;
CanvasHandle                  Cv  = InvalidCanvasHandle;

auto Col(int r, int g, int b, float a) -> Color {
	return {static_cast<float>(r) / 255.f, static_cast<float>(g) / 255.f, static_cast<float>(b) / 255.f,
		static_cast<float>(static_cast<int>(std::clamp(a, 0.f, 1.f) * 255.f + .5f)) / 255.f};
}
auto ColF(float r, float g, float b, float a) -> Color { return {r, g, b, std::clamp(a, 0.f, 1.f)}; }

void Line(V2 a, V2 b, Color c, float th) {
	if (c.alpha <= 0.f) return;
	const LineRequest q {LineRequestSize, 0, Cv, {a.x, a.y}, {b.x, b.y}, c, (std::max)(th, 0.01f), 0};
	(void)Ov->drawLine(Ctx, &q);
}
void Fill(float l, float t, float r, float b, Color c, float round = 0.f) {
	if (c.alpha <= 0.f || r <= l || b <= t) return;
	const FilledRectangleRequest q {FilledRectangleRequestSize, 0, Cv, {l, t, r, b}, c, (std::max)(round, 0.f), 0};
	(void)Ov->drawFilledRectangle(Ctx, &q);
}
void Disc(V2 p, float rad, Color c) {
	if (c.alpha <= 0.f || rad <= 0.f) return;
	if (rad < 1.f) { Fill(p.x - rad, p.y - rad, p.x + rad, p.y + rad, c); return; }
	for (float dy = -rad + .5f; dy < rad; dy += 1.f) {
		const float h = std::sqrt((std::max)(0.f, rad * rad - dy * dy));
		Fill(p.x - h, p.y + dy - .5f, p.x + h, p.y + dy + .5f, c);
	}
}
// rounded rectangle outline centred on the given edges (ImGui AddRect: the stroke straddles the path)
void RoundRect(V2 lo, V2 hi, Color c, float rad, float th) {
	if (c.alpha <= 0.f || hi.x <= lo.x || hi.y <= lo.y) return;
	rad = (std::min)({rad, (hi.x - lo.x) * .5f, (hi.y - lo.y) * .5f});
	const float h = th * .5f;
	Fill(lo.x + rad, lo.y - h, hi.x - rad, lo.y + h, c);
	Fill(lo.x + rad, hi.y - h, hi.x - rad, hi.y + h, c);
	Fill(lo.x - h, lo.y + rad, lo.x + h, hi.y - rad, c);
	Fill(hi.x - h, lo.y + rad, hi.x + h, hi.y - rad, c);
	if (rad <= .5f) return;
	const V2 cs[] {{hi.x - rad, lo.y + rad}, {hi.x - rad, hi.y - rad}, {lo.x + rad, hi.y - rad}, {lo.x + rad, lo.y + rad}};
	const float a0[] {-Pi / 2, 0.f, Pi / 2, Pi};
	constexpr int Seg = 4;
	for (int k = 0; k < 4; ++k)
		for (int i = 0; i < Seg; ++i) {
			const float u = a0[k] + (Pi / 2) * i / Seg, v = a0[k] + (Pi / 2) * (i + 1) / Seg;
			Line({cs[k].x + rad * std::cos(u), cs[k].y + rad * std::sin(u)}, {cs[k].x + rad * std::cos(v), cs[k].y + rad * std::sin(v)}, c, th);
		}
}

// ---- colours: orange, blue, purple (SkorbisColour) ---------------------------------------------------------------------------
struct Rgb { int r, g, b; };
auto Col(Rgb c, float a) -> Color { return Col(c.r, c.g, c.b, a); }
struct StarPal  { Rgb glow, middle, core; float glowA, middleA; };
struct OrbitPal { Rgb centre, ribbon, core; };
struct LightPal { Rgb outer, inner, frame, hot; };
struct RgbF { float r, g, b; };
auto ColF(RgbF c, float a) -> Color { return ColF(c.r, c.g, c.b, a); }
struct EmberPal { RgbF fill, halo, glowIn, frame, item, in1, in2, sweep, sparkHalo, streak, core; };
constexpr StarPal StarPals[ColourCount] {
	{{255, 169, 42}, {255, 201, 97}, {255, 232, 176}, .17f, .4f},       // his gold
	{{42, 221, 255}, {107, 234, 255}, {212, 251, 255}, .18f, .35f},     // his ice
	{{128, 26, 255}, {190, 110, 255}, {238, 212, 255}, .22f, .4f}};
constexpr OrbitPal OrbitPals[ColourCount] {
	{{241, 137, 32}, {255, 174, 64}, {255, 242, 193}},                  // his gold
	{{15, 167, 245}, {56, 219, 251}, {207, 251, 255}},                  // his ice
	{{128, 13, 255}, {173, 60, 255}, {240, 215, 255}}};
constexpr LightPal LightPals[ColourCount] {
	{{245, 122, 18}, {255, 161, 41}, {255, 204, 97}, {255, 242, 193}},
	{{15, 167, 245}, {56, 219, 251}, {111, 238, 255}, {207, 251, 255}},  // his ice
	{{128, 13, 255}, {173, 60, 255}, {205, 130, 255}, {240, 215, 255}}};
constexpr EmberPal EmberPals[ColourCount] {
	{{1.f, .52f, .08f}, {1.f, .48f, .07f}, {1.f, .60f, .15f}, {1.f, .65f, .20f}, {1.f, .79f, .36f}, {1.f, .70f, .24f}, {1.f, .55f, .12f},
		{1.f, .84f, .42f}, {1.f, .51f, .11f}, {1.f, .74f, .27f}, {1.f, .87f, .46f}},   // his gold
	{{.08f, .66f, 1.f}, {.07f, .62f, .98f}, {.18f, .75f, 1.f}, {.25f, .80f, 1.f}, {.45f, .90f, 1.f}, {.30f, .82f, 1.f}, {.14f, .68f, 1.f},
		{.60f, .95f, 1.f}, {.10f, .66f, 1.f}, {.38f, .86f, 1.f}, {.72f, .97f, 1.f}},
	{{.55f, .10f, 1.f}, {.50f, .05f, 1.f}, {.60f, .18f, 1.f}, {.68f, .24f, 1.f}, {.80f, .48f, 1.f}, {.72f, .32f, 1.f}, {.56f, .12f, 1.f},
		{.86f, .60f, 1.f}, {.55f, .08f, 1.f}, {.78f, .42f, 1.f}, {.93f, .78f, 1.f}}};

// an own colour: the same steps from deep to nearly white, worked out from it (set before each drawing)
SkModel::Colour Own;
auto Of(float white) -> Rgb { const auto c = SkModel::Shade(Own, 1, white); return {c.r, c.g, c.b}; }
auto OfF(float white) -> RgbF { const Rgb c = Of(white); return {static_cast<float>(c.r) / 255.f, static_cast<float>(c.g) / 255.f, static_cast<float>(c.b) / 255.f}; }
auto StarOf(SkorbisColour c) -> StarPal { return c == ColourOwn ? StarPal {Of(0), Of(.36f), Of(.8f), .19f, .4f} : StarPals[c]; }
auto OrbitOf(SkorbisColour c) -> OrbitPal { return c == ColourOwn ? OrbitPal {Of(0), Of(.18f), Of(.8f)} : OrbitPals[c]; }
auto LightOf(SkorbisColour c) -> LightPal { return c == ColourOwn ? LightPal {Of(0), Of(.18f), Of(.42f), Of(.8f)} : LightPals[c]; }
auto EmberOf(SkorbisColour c) -> EmberPal {
	return c == ColourOwn ? EmberPal {OfF(0), OfF(0), OfF(.08f), OfF(.14f), OfF(.38f), OfF(.22f), OfF(.03f), OfF(.5f), OfF(0), OfF(.32f), OfF(.66f)} : EmberPals[c];
}

// ---- search_selection_styles.hpp (orbits + starlight) ----------------------------------------------------------------------
float Fract(float x) { return x - std::floor(x); }
float Noise(int index, float salt) { return Fract(std::sin(static_cast<float>(index + 1) * 91.719f + salt) * 17917.271f); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }

void Star(V2 pos, float size, float light, SkorbisColour colour, bool glint) {
	const auto pal = StarOf(colour);
	const auto glow   = Col(pal.glow, light * pal.glowA);
	const auto middle = Col(pal.middle, light * pal.middleA);
	const auto core   = Col(pal.core, light);
	Disc(pos, size * 2.8f, glow);
	Disc(pos, size * 1.65f, middle);
	Disc(pos, size, core);
	if (glint) {
		Line({pos.x - size * 3.2f, pos.y}, {pos.x + size * 3.2f, pos.y}, middle, 1.f);
		Line({pos.x, pos.y - size * 3.2f}, {pos.x, pos.y + size * 3.2f}, middle, 1.f);
	}
}

struct OrbitTrack {
	static constexpr int samplesPerSection = 12;
	static constexpr int pointCount = 8 * samplesPerSection + 1;
	std::array<V2, pointCount> points {};
	std::array<float, pointCount> distances {};
	std::size_t count {};
	void Add(V2 p) {
		if (count) {
			const auto before = points[count - 1];
			distances[count] = distances[count - 1] + std::hypot(p.x - before.x, p.y - before.y);
		}
		points[count++] = p;
	}
	[[nodiscard]] auto At(float fraction) const -> V2 {
		const float distance = Fract(fraction) * distances.back();
		const auto end = std::upper_bound(distances.begin() + 1, distances.end(), distance);
		const auto right = (std::min)(static_cast<std::size_t>(end - distances.begin()), points.size() - 1);
		const auto left = right - 1;
		const float step = distances[right] - distances[left];
		const float t = step > 0.f ? (distance - distances[left]) / step : 0.f;
		return {Lerp(points[left].x, points[right].x, t), Lerp(points[left].y, points[right].y, t)};
	}
};

auto MakeOrbitTrack(V4 box, float unit) -> OrbitTrack {
	const float inset = unit * 2.5f;
	const float left = box.x + inset, top = box.y + inset;
	const float right = box.z - inset, bottom = box.w - inset;
	const float span = (std::min)(right - left, bottom - top);
	// original: the upper-left and lower-right turns sweep farther along the edge (small = span * .105f).
	// OUR CHANGE (Skorbis 2026-12-08): all four corners get the big rounded turn -> small = large.
	const float large = span * .24f, small = large;
	const float bow = (std::min)(span * .023f, unit * 1.6f);
	constexpr float turn = .552285f;   // cubic control distance for a quarter circle
	OrbitTrack track;
	track.Add({left + large, top});
	const auto curve = [&](V2 b, V2 c, V2 d) {
		const auto a = track.points[track.count - 1];
		for (int i = 1; i <= OrbitTrack::samplesPerSection; ++i) {
			const float t = static_cast<float>(i) / OrbitTrack::samplesPerSection;
			const float u = 1.f - t;
			track.Add({u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x,
				u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y});
		}
	};
	curve({left + (right - left) * .43f, top - bow}, {right - (right - left) * .24f, top - bow}, {right - small, top});
	curve({right - small * (1.f - turn), top}, {right, top + small * (1.f - turn)}, {right, top + small});
	curve({right + bow, top + (bottom - top) * .34f}, {right + bow, bottom - (bottom - top) * .39f}, {right, bottom - large});
	curve({right, bottom - large * (1.f - turn)}, {right - large * (1.f - turn), bottom}, {right - large, bottom});
	curve({left + (right - left) * .53f, bottom + bow}, {left + (right - left) * .24f, bottom + bow}, {left + small, bottom});
	curve({left + small * (1.f - turn), bottom}, {left, bottom - small * (1.f - turn)}, {left, bottom - small});
	curve({left - bow, bottom - (bottom - top) * .27f}, {left - bow, top + (bottom - top) * .39f}, {left, top + large});
	curve({left, top + large * (1.f - turn)}, {left + large * (1.f - turn), top}, {left + large, top});
	return track;
}

void Orbit(V4 box, float phase, float unit, SkorbisColour colour) {
	const auto pal = OrbitOf(colour);
	const V2 center {(box.x + box.z) * .5f, (box.y + box.w) * .5f};
	const float rx = (box.z - box.x) * .5f;
	const float ry = (box.w - box.y) * .5f;
	const auto track = MakeOrbitTrack(box, unit);
	const auto point = [&](float progress, float offset = 0.f) {
		const auto p = track.At(progress);
		const float drift = offset + unit * .45f * std::sin((progress * 3.f - phase) * Tau);
		return V2 {p.x + drift * (p.x - center.x) / rx, p.y + drift * (p.y - center.y) / ry};
	};
	// a soft center and two tapered ribbons orbit on a bowed path
	for (int layer = 5; layer >= 1; --layer) {
		const float radius = .38f + .115f * layer;
		Fill(center.x - rx * radius, center.y - ry * radius, center.x + rx * radius, center.y + ry * radius,
			Col(pal.centre, .024f), (std::min)(rx, ry) * radius * .85f);
	}
	constexpr int Segments = 96;
	std::array<V2, Segments + 1> path {};
	for (int i = 0; i <= Segments; ++i) path[static_cast<std::size_t>(i)] = point(static_cast<float>(i) / Segments);
	constexpr float thickness[] {8.f, 4.2f, 2.35f, 1.15f};
	constexpr float intensity[] {.10f, .21f, .67f, .90f};
	for (int layer = 0; layer < 4; ++layer) {
		for (int i = 0; i < Segments; ++i) {
			const float tail = Fract(2.f * ((i + .5f) / Segments - phase) + 2.f);
			const float ribbon = std::pow(tail, 3.4f) * std::clamp((1.f - tail) * 11.f, 0.f, 1.f);
			const float alpha = intensity[layer] * (.12f + .88f * ribbon);
			const auto color = Col(layer == 3 ? pal.core : pal.ribbon, alpha);
			Line(path[static_cast<std::size_t>(i)], path[static_cast<std::size_t>(i) + 1], color, unit * thickness[layer] * (.65f + .55f * ribbon));
		}
	}
	for (int i = 0; i < 18; ++i) {
		const float life = Fract(phase + Noise(i, 4.f));
		const float head = phase + static_cast<float>(i % 2) * .5f;
		const auto pos = point(head - .035f - life * (.05f + Noise(i, 9.f) * .19f), unit * ((Noise(i, 15.f) - .5f) * 5.f + life * 4.f));
		Star(pos, unit * (.45f + .55f * Noise(i, 23.f)), .8f * std::sin(life * Pi), colour, false);
	}
}

void Starlight(V4 box, float phase, float unit, SkorbisColour colour) {
	const auto pal = LightOf(colour);
	const float breath = .5f + .5f * std::sin(phase * Tau);
	const float radius = unit * (3.f + breath * 2.f);
	const auto roundedLayer = [&](float inset, float alpha, Rgb c, float thickness) {
		const V2 low {box.x + inset, box.y + inset}, high {box.z - inset, box.w - inset};
		if (high.x > low.x && high.y > low.y) RoundRect(low, high, Col(c, alpha), radius, thickness);
	};
	// overlapping translucent widths bloom across both sides of the edge
	for (int layer = 9; layer >= 1; --layer) {
		const float spread = unit * layer * (.95f + .19f * breath);
		const float strength = (.023f + .011f * (9 - layer)) * (.72f + .45f * breath);
		roundedLayer(-.30f * spread, strength, pal.outer, spread);
		roundedLayer(.55f * spread, strength * .84f, pal.inner, spread);
	}
	roundedLayer(1.2f * unit, .44f + .30f * breath, pal.frame, unit * 1.55f);
	roundedLayer(2.2f * unit, .24f + .19f * breath, pal.hot, unit * .95f);
	for (int i = 0; i < 23; ++i) {
		const float life = Fract(phase + Noise(i, 38.f));
		const float x = Noise(i, 47.f), y = Noise(i, 56.f);
		const float drift = std::sin(life * Tau + x * Tau) * 3.f * unit;
		V2 pos {Lerp(box.x, box.z, .08f + .84f * x) + drift, Lerp(box.y, box.w, .09f + .82f * y) + unit * (5.f - life * 10.f)};
		// a few stars emerge just outside the frame; none track its perimeter
		if (i % 5 == 0) pos.x = (i % 2 == 0 ? box.x - 2.f * unit : box.z + 2.f * unit) + drift;
		const float fade = std::sin(life * Pi);
		const float twinkle = .42f + .58f * std::pow(.5f + .5f * std::sin(life * Tau * 2.f), 3.f);
		Star(pos, unit * (.55f + .85f * Noise(i, 70.f)), fade * twinkle, colour, i % 4 == 0);
	}
}

// ---- search_selection_glow.hpp (gold embers, integer pixels) ------------------------------------------------------------
struct IR { int x, y, width, height; };

void Embers(IR item, IR grid, std::uint64_t elapsedMs, int cycleMs, SkorbisColour colour) {
	const auto pal = EmberOf(colour);
	if (item.width <= 0 || item.height <= 0 || grid.width <= 0 || grid.height <= 0) return;
	const auto paint = [&](IR rect, Color color) {
		const int x = (std::max)(rect.x, grid.x);
		const int y = (std::max)(rect.y, grid.y);
		const int right = (std::min)(rect.x + rect.width, grid.x + grid.width);
		const int bottom = (std::min)(rect.y + rect.height, grid.y + grid.height);
		if (right > x && bottom > y && color.alpha > 0.f) Fill(static_cast<float>(x), static_cast<float>(y), static_cast<float>(right), static_cast<float>(bottom), color);
	};
	const auto border = [&](IR rect, Color color) {
		paint({rect.x, rect.y, rect.width, 1}, color);
		paint({rect.x, rect.y + rect.height - 1, rect.width, 1}, color);
		paint({rect.x, rect.y + 1, 1, rect.height - 2}, color);
		paint({rect.x + rect.width - 1, rect.y + 1, 1, rect.height - 2}, color);
	};
	const auto period = static_cast<std::uint64_t>((std::max)(cycleMs, 1));
	const float phase = static_cast<float>(elapsedMs % period) / static_cast<float>(period);
	const int size = (std::min)(item.width, item.height);
	const int halo = std::clamp(size / 6, 6, 16);
	const IR frame {item.x - 1, item.y - 1, item.width + 2, item.height + 2};

	paint(item, ColF(pal.fill, .07f));
	for (int i = halo; i >= 1; --i) {
		const float strength = 1.f - static_cast<float>(i) / static_cast<float>(halo + 1);
		border({frame.x - i, frame.y - i, frame.width + i * 2, frame.height + i * 2}, ColF(pal.halo, .28f * strength * strength));
		if (i * 2 < size) border({frame.x + i, frame.y + i, frame.width - i * 2, frame.height - i * 2}, ColF(pal.glowIn, .18f * strength * strength));
	}
	border(frame, ColF(pal.frame, .94f));
	border(item, ColF(pal.item, .98f));
	if (size > 6) {
		border({item.x + 1, item.y + 1, item.width - 2, item.height - 2}, ColF(pal.in1, .88f));
		border({item.x + 2, item.y + 2, item.width - 4, item.height - 4}, ColF(pal.in2, .62f));
	}

	const int perimeter = 2 * (frame.width + frame.height);
	const int lengths[] {frame.width, frame.height, frame.width, frame.height};
	const int stride = (std::max)(4, perimeter / 72);
	int walked = 0;
	for (int side = 0; side < 4; ++side) {
		const int length = lengths[side];
		for (int offset = 0; offset < length; offset += stride) {
			const int span = (std::min)(stride, length - offset);
			const float point = (static_cast<float>(walked + offset) + static_cast<float>(span) * .5f) / static_cast<float>(perimeter);
			const float delta = std::abs(point - phase);
			const float distance = (std::min)(delta, 1.f - delta);
			const float lead = (std::max)(0.f, 1.f - distance / .17f);
			const float trail = (std::max)(0.f, 1.f - std::abs(distance - .5f) / .10f);
			const float strength = (std::max)(lead * lead, .55f * trail * trail);
			if (strength < .012f) continue;
			const IR segments[] {
				{frame.x + offset, frame.y, span, 4},
				{frame.x + frame.width - 4, frame.y + offset, 4, span},
				{frame.x + frame.width - offset - span, frame.y + frame.height - 4, span, 4},
				{frame.x, frame.y + frame.height - offset - span, 4, span}};
			paint(segments[side], ColF(pal.sweep, .96f * strength));
		}
		walked += length;
	}

	const int room[] {frame.y - grid.y, grid.x + grid.width - frame.x - frame.width, grid.y + grid.height - frame.y - frame.height, frame.x - grid.x};
	int sides[4] {};
	int sideCount = 0;
	for (int side = 0; side < 4; ++side) if (room[side] >= 6) sides[sideCount++] = side;
	if (!sideCount) return;

	// each ember is seeded once so its drift survives redraws; particles of blocked edges move to the open sides
	constexpr float emberScale = .70f;
	const int count = static_cast<int>(std::lround(std::clamp(perimeter / 8, 24, 44) * emberScale));
	std::uint32_t seed = static_cast<std::uint32_t>(item.x) * 313u + static_cast<std::uint32_t>(item.y) * 587u + 11u;
	for (int i = 0; i < count; ++i) {
		seed = seed * 1664525u + 1013904223u;
		const int side = sides[i % sideCount];
		const float age = phase + static_cast<float>(seed & 1023u) / 1024.f;
		const float life = age - std::floor(age);
		const float fade = std::sin(Pi * life);
		const float opacity = fade * (.82f + static_cast<float>((seed >> 20) & 7u) / 40.f);
		if (opacity < .12f) continue;
		const float alpha = opacity * emberScale;
		const int drift = static_cast<int>(std::lround(static_cast<float>(static_cast<int>((seed >> 24) & 15u) - 7) * life));
		const int along = static_cast<int>((seed >> 10) % static_cast<std::uint32_t>(lengths[side])) + drift;
		const int maxAway = (std::min)(room[side] - 3, halo + 12 + static_cast<int>(seed >> 28));
		const int away = 3 + static_cast<int>(std::lround(static_cast<float>(maxAway - 3) * life));
		const int right = frame.x + frame.width - 1;
		const int bottom = frame.y + frame.height - 1;
		const int x[] {frame.x + along, right + away, right - along, frame.x - away};
		const int y[] {frame.y - away, frame.y + along, bottom + away, bottom - along};
		const int px = x[side], py = y[side];
		const bool large = (seed & 3u) == 0;
		const int haloSize = static_cast<int>(std::lround((large ? 7 : 5) * emberScale));
		const int haloStart = haloSize / 2;
		paint({px - haloStart, py - haloStart, haloSize, haloSize}, ColF(pal.sparkHalo, alpha * .38f));
		if (large) {
			const int streak = static_cast<int>(std::lround(5 * emberScale));
			paint({px - streak / 2, py, streak, 1}, ColF(pal.streak, alpha * .74f));
			paint({px, py - streak / 2, 1, streak}, ColF(pal.streak, alpha * .74f));
		}
		const int coreSize = static_cast<int>(std::lround(2 * emberScale));
		paint({px, py, coreSize, coreSize}, ColF(pal.core, alpha));
	}
}

auto ToIR(float l, float t, float r, float b) -> IR {
	const int x = static_cast<int>(std::lround(l)), y = static_cast<int>(std::lround(t));
	return {x, y, static_cast<int>(std::lround(r)) - x, static_cast<int>(std::lround(b)) - y};
}

// ---- plugin.cpp DrawSearchMatchFrame + native.cpp DrawRectBorder (the other matches: faint still frame + grain) ------------
void RectBorder(IR r, Color c, int thickness) {
	if (thickness < 1 || r.width <= 0 || r.height <= 0) return;
	const int line = (std::min)({r.width, r.height, thickness});
	const IR sides[] {{r.x, r.y, r.width, line}, {r.x, r.y + r.height - line, r.width, line}, {r.x, r.y, line, r.height}, {r.x + r.width - line, r.y, line, r.height}};
	for (const auto& s : sides) Fill(static_cast<float>(s.x), static_cast<float>(s.y), static_cast<float>(s.x + s.width), static_cast<float>(s.y + s.height), c);
}

void MatchFrame(IR item) {
	const int inset = std::clamp((std::min)(item.width, item.height) / 24, 1, 4);
	const IR frame {item.x + inset, item.y + inset, item.width - 2 * inset, item.height - 2 * inset};
	if (frame.width <= 0 || frame.height <= 0) return;
	const int depth = std::clamp((std::min)(frame.width, frame.height) / 7, 3, 13);
	RectBorder(item, ColF(.02f, .018f, .015f, .86f), inset);
	for (int layer = 0; layer < depth; ++layer) {
		const float falloff = 1.f - static_cast<float>(layer) / static_cast<float>(depth);
		RectBorder({frame.x + layer, frame.y + layer, frame.width - 2 * layer, frame.height - 2 * layer}, ColF(.84f, .90f, 1.f, .34f * falloff * falloff), 1);
	}
	// keep the grain stable as the pointer moves; its density follows edge length
	std::uint32_t salt = static_cast<std::uint32_t>(frame.width * 313 + frame.height * 587 + 11);
	const int count = std::clamp((frame.width + frame.height) / 6, 12, 78);
	for (int i = 0; i < count; ++i) {
		salt = salt * 1664525u + 1013904223u;
		const int side = i % 4;
		const int length = side % 2 == 0 ? frame.width : frame.height;
		const int along = static_cast<int>((salt >> 8) % static_cast<std::uint32_t>(length));
		const int distance = static_cast<int>((salt >> 21) % static_cast<std::uint32_t>(depth));
		const int x = side % 2 == 0 ? frame.x + along : (side == 1 ? frame.x + frame.width - 1 - distance : frame.x + distance);
		const int y = side % 2 != 0 ? frame.y + along : (side == 0 ? frame.y + distance : frame.y + frame.height - 1 - distance);
		const float a = .42f * (1.f - static_cast<float>(distance) / static_cast<float>(depth)) * (.45f + static_cast<float>(salt & 15u) / 27.f);
		Fill(static_cast<float>(x), static_cast<float>(y), static_cast<float>(x + 1), static_cast<float>(y + 1), ColF(.84f, .90f, 1.f, a));
	}
}

}  // namespace

void SelFxMatchFrame(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay, CanvasHandle canvas, float l, float t, float r, float b) noexcept {
	if (context == nullptr || overlay == nullptr || canvas == InvalidCanvasHandle) return;
	Ctx = context; Ov = overlay; Cv = canvas;
	MatchFrame(ToIR(l, t, r, b));
}

void SelFxPaint(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay, CanvasHandle canvas, const SelFxBox& s) noexcept {
	Own = s.own;
	if (context == nullptr || overlay == nullptr || canvas == InvalidCanvasHandle) return;
	Ctx = context; Ov = overlay; Cv = canvas;
	// cycles as in the original toml defaults: glow 1800 ms, orbits at 80 % speed = 2250 ms; our "Effect speed" divides them
	const float speed = std::clamp(s.speed, .1f, 4.f);
	const int glowMs = static_cast<int>(1800.f / speed), orbitMs = static_cast<int>(2250.f / speed);
	if (s.style == SelFxStyle::Embers) {
		Embers(ToIR(s.l, s.t, s.r, s.b), ToIR(s.gl, s.gt, s.gr, s.gb), s.elapsedMs, glowMs, s.colour);
		return;
	}
	const ClipRequest clip {ClipRequestSize, 0, canvas, {s.gl, s.gt, s.gr, s.gb}};
	const bool clipped = overlay->pushClip(context, &clip) == Result::Success;
	const V4 item {s.l, s.t, s.r, s.b};
	const float shortSide = (std::min)(item.z - item.x, item.w - item.y);
	if (shortSide >= 12.f) {
		const float unit = std::clamp(shortSide / 62.f, .75f, 1.75f);
		const bool orbit = s.style == SelFxStyle::Orbit;
		const int cycle = orbit ? orbitMs : glowMs;
		const float phase = static_cast<float>(s.elapsedMs % static_cast<std::uint64_t>((std::max)(cycle, 1))) / static_cast<float>(cycle);
		if (orbit) Orbit(item, phase, unit, s.colour);
		else Starlight(item, phase, unit, s.colour);
	}
	if (clipped) (void)overlay->popClip(context, canvas);
}
