// Skorbis QoL Bundle - full colour signs (Label Signs + the exact signs of Map Signs): the ring of our sign with the picture of the item in it.
// The picture comes from the player's own game while it runs (SDK loadImage; mods that change it are respected), none is in the bundle.
// sign_pics.inc says which picture belongs to an item code and which part of it is visible.
// Also here: the signs of perfect items and of the ticked Loot Filter rules (SignMarked). They are drawn while the game runs, in the colours of the
// settings: the circle is as big and as thin as the one of the other signs. Render thread only.

#include "qol.h"
#include "overlay_draw.h"

#include <D2RLPlugin/overlay.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <mutex>
#include <vector>

namespace {

namespace Ov = D2RL::Overlay;
struct PicInfo { const char* code; const char* path; short x0, y0, x1, y1; float x, y, radius; int fill; };
const PicInfo Pics[] = {
#include "sign_pics.inc"
};
constexpr int PicCount = static_cast<int>(sizeof(Pics) / sizeof(Pics[0]));
const char* const Cells[] = {
#include "sign_cells.inc"
};
constexpr int CellCount = static_cast<int>(sizeof(Cells) / sizeof(Cells[0]));
constexpr int CellSize = 96, CellsARow = 12, Rows = (CellCount + CellsARow - 1) / CellsARow;
constexpr float RingInside = 31.0f / 96.0f, RingOutside = 47.0f / 96.0f, KeyHead[3] {38, 45, 27};   // of the cell; the circle itself ends at 38. KeyHead: middle and radius in the key picture
struct Loaded { Ov::ImageHandle image = Ov::InvalidImageHandle; bool tried = false; } Images[PicCount];
std::mutex Lock;
std::uint64_t LoadedAt = 0;

// ---- perfect items, ticked rules -------------------------------------------------------------------------------------------------------
// the circle of our signs in pixels of a cell, measured in signs.sprite; the picture in it ends well before the circle
constexpr float CircleFrom = 34.35f, CircleTo = 38.25f, PictureTo = 33.0f;
struct Marked { Ov::ImageHandle image = Ov::InvalidImageHandle; std::uint32_t ring = 0, star = 0; } MarkedImages[3];   // by SignMark - 1
std::uint64_t MarkedTry = 0;

struct Dye { float r, g, b; };
auto Shade(std::uint32_t rgb, float f) -> Dye {   // below 1 darker, above 1 towards white
	const auto one = [&](int shift) { const float v = static_cast<float>(rgb >> shift & 0xFF); return f <= 1 ? v * f : v + (255 - v) * (f - 1); };
	return {one(16), one(8), one(0)};
}
// a pentagram of five light bars with a dark edge, like the star of uniques. Its lines are worked out once; a pixel that is wholly inside or outside of
// everything is one look, only the edges are looked at in fine steps (all of it in one frame, so it has to be quick)
struct Bar { float x, y, dx, dy, over; };   // from, way, 1 / length squared
struct Layer { float half; Dye colour; Bar bars[5]; };
struct Pentagram {
	Layer layers[3];   // the top one first
	explicit Pentagram(std::uint32_t rgb) {
		constexpr float Unit = 96.0f / 320.0f, R = 100 * Unit;   // made in a square of 320
		static constexpr struct { float half, up, shade; } Of[3] = {{3 * Unit, 4 * Unit, 1.45f}, {8.5f * Unit, 0, 1.0f}, {13.5f * Unit, 0, 0.34f}};
		for (int l = 0; l < 3; ++l) {
			layers[l].half   = Of[l].half;
			layers[l].colour = Shade(rgb, Of[l].shade);
			for (int i = 0; i < 5; ++i) {
				const float a = 6.2831853f * static_cast<float>(i) / 5, b = 6.2831853f * static_cast<float>(i + 2) / 5;
				Bar& r = layers[l].bars[i];
				r.x = R * std::sin(a);
				r.y = 5 * Unit - R * std::cos(a) - Of[l].up;
				r.dx = R * std::sin(b) - r.x;
				r.dy = 5 * Unit - R * std::cos(b) - Of[l].up - r.y;
				r.over = 1 / (r.dx * r.dx + r.dy * r.dy);
			}
		}
	}
	// what is at this point (cell pixels from the middle), nullptr = nothing. sure: true = the same within a pixel around it
	[[nodiscard]] auto At(float x, float y, bool& sure) const -> const Dye* {
		constexpr float Near = 0.72f;   // half a pixel, cornerwise
		sure = true;
		for (const auto& l : layers) {
			float best = 1e9f;
			for (const auto& b : l.bars) {
				const float t = std::clamp(((x - b.x) * b.dx + (y - b.y) * b.dy) * b.over, 0.0f, 1.0f), ex = x - b.x - b.dx * t, ey = y - b.y - b.dy * t;
				best = std::min(best, ex * ex + ey * ey);
			}
			if (best <= (l.half + Near) * (l.half + Near) && (l.half <= Near || best >= (l.half - Near) * (l.half - Near))) sure = false;
			if (best <= l.half * l.half) return &l.colour;
		}
		return nullptr;
	}
};
auto MakeMarked(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay, std::uint32_t ring, std::uint32_t star, bool pentagram) -> Ov::ImageHandle {
	constexpr int Fine = 5;   // points a pixel and direction, on the edges
	constexpr float Middle = CellSize / 2.0f, Outside = CircleTo + 1;
	const Pentagram shape(star);
	const Dye       circle = Shade(ring, 1);
	const auto at = [&](float x, float y, bool& sure) -> const Dye* {
		const float r = std::sqrt(x * x + y * y);
		sure = std::fabs(r - CircleFrom) > 0.72f && std::fabs(r - CircleTo) > 0.72f;
		if (r > CircleTo) return nullptr;
		if (r >= CircleFrom) return &circle;
		if (!pentagram) return nullptr;
		bool own = false;
		const Dye* c = shape.At(x, y, own);
		sure = sure && own;
		return c;
	};
	std::vector<std::uint8_t> px(CellSize * CellSize * 4);
	for (int y = 0; y < CellSize; ++y)
		for (int x = 0; x < CellSize; ++x) {
			const float mx = static_cast<float>(x) + 0.5f - Middle, my = static_cast<float>(y) + 0.5f - Middle;
			if (mx * mx + my * my > Outside * Outside) continue;
			bool sure = false;
			const Dye* c = at(mx, my, sure);
			if (sure && c == nullptr) continue;
			Dye sum = sure ? *c : Dye {0, 0, 0};
			int hits = sure ? 1 : 0;
			for (int k = 0; !sure && k < Fine * Fine; ++k) {
				bool unused = false;
				c = at(mx - 0.5f + (static_cast<float>(k % Fine) + 0.5f) / Fine, my - 0.5f + (static_cast<float>(k / Fine) + 0.5f) / Fine, unused);
				if (c == nullptr) continue;
				sum = {sum.r + c->r, sum.g + c->g, sum.b + c->b};
				++hits;
			}
			if (hits == 0) continue;
			const float n = static_cast<float>(hits);
			auto* p = &px[static_cast<std::size_t>((y * CellSize + x) * 4)];
			p[0] = static_cast<std::uint8_t>(sum.r / n);
			p[1] = static_cast<std::uint8_t>(sum.g / n);
			p[2] = static_cast<std::uint8_t>(sum.b / n);
			p[3] = sure ? static_cast<std::uint8_t>(255) : static_cast<std::uint8_t>(255.0f * n / (Fine * Fine));
		}
	const Ov::ImageDescription d {Ov::ImageDescriptionSize, 0, CellSize, CellSize, px.data(), CellSize * 4, 0};
	Ov::ImageHandle image = Ov::InvalidImageHandle;
	return overlay->createImage(context, &d, &image) == Ov::Result::Success ? image : Ov::InvalidImageHandle;
}

}  // namespace

auto SignMarked(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay, Ov::CanvasHandle canvas, Ov::ImageHandle atlas, int cell, SignMark mark, std::uint32_t perfect, std::uint32_t filter, float x, float y, float size, float alpha) noexcept -> bool {
	if (mark == SignMark::None || !D2RL::HasOverlayServiceField(overlay, D2RL::OverlayServiceDrawTrianglesFieldEnd)) return false;
	const std::uint32_t ring = mark == SignMark::Filter ? filter : perfect, star = mark == SignMark::Perfect ? 0 : filter;
	const Ov::Color white {1, 1, 1, alpha};
	const std::lock_guard<std::mutex> hold(Lock);
	Marked& m = MarkedImages[static_cast<std::size_t>(mark) - 1];
	if (m.image != Ov::InvalidImageHandle && (m.ring != ring || m.star != star)) {   // another colour in the settings
		(void)overlay->releaseImage(context, m.image);
		m.image = Ov::InvalidImageHandle;
		MarkedTry = 0;
	}
	if (m.image == Ov::InvalidImageHandle) {
		const std::uint64_t now = NowMs();
		if (MarkedTry != 0 && now - MarkedTry < 5000) return false;
		try {
			m = {MakeMarked(context, overlay, ring, star, mark != SignMark::Perfect), ring, star};
		} catch (...) {
		}
		MarkedTry = m.image == Ov::InvalidImageHandle ? now : 0;
		if (m.image == Ov::InvalidImageHandle) return false;
	}
	if (mark == SignMark::Perfect) {   // what stands inside the circle of the normal sign, without its circle
		if (cell < 0 || cell >= CellCount) return false;
		constexpr int Steps = 32;
		Ov::Vertex v[Steps + 1] {};
		std::uint16_t index[3 * Steps];
		const float u0 = (static_cast<float>(cell % CellsARow) + 0.5f) / CellsARow, v0 = (static_cast<float>(cell / CellsARow) + 0.5f) / Rows, r = PictureTo / CellSize;
		v[Steps] = {{x, y}, {u0, v0}, white};
		for (int i = 0; i < Steps; ++i) {
			const float a = 6.2831853f * static_cast<float>(i) / Steps, c = std::cos(a) * r, s = std::sin(a) * r;
			v[i] = {{x + c * size, y + s * size}, {u0 + c / CellsARow, v0 + s / Rows}, white};
			index[3 * i]     = Steps;
			index[3 * i + 1] = static_cast<std::uint16_t>(i);
			index[3 * i + 2] = static_cast<std::uint16_t>((i + 1) % Steps);
		}
		if (overlay->drawTriangles(context, canvas, atlas, v, Steps + 1, index, 3 * Steps) != Ov::Result::Success) return false;
	}
	const Ov::Rect to {x - size / 2, y - size / 2, x + size / 2, y + size / 2};
	return overlay->drawImage(context, canvas, m.image, &to, nullptr, &white) == Ov::Result::Success;
}

auto SignFull(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay, Ov::CanvasHandle canvas, Ov::ImageHandle atlas, int cell, bool full, bool stones, float x, float y, float size, float alpha) noexcept -> bool {
	if (cell < 0 || cell >= CellCount || (Cells[cell][0] == 'r' && Cells[cell][1] >= '0' && Cells[cell][1] <= '3' ? !stones : !full)) return false;
	int n = 0;
	while (n < PicCount && std::strcmp(Pics[n].code, Cells[cell]) != 0) ++n;
	if (n == PicCount) return false;
	const std::lock_guard<std::mutex> hold(Lock);
	if (Images[n].image == Ov::InvalidImageHandle) {
		const std::uint64_t now = NowMs();
		if (Images[n].tried || now - LoadedAt < 15) return false;   // one picture a frame, until then the drawn sign
		LoadedAt = now;
		Images[n].tried = true;
		if (overlay->loadImage(context, ("data/hd/global/ui/" + std::string(Pics[n].path) + ".sprite").c_str(), 0, &Images[n].image, nullptr) != Ov::Result::Success) {
			Images[n].image = Ov::InvalidImageHandle;
			context->LogInfo(("Full colour signs: no picture for " + std::string(Pics[n].code)).c_str());
			return false;
		}
	}
	// the ring: only the outer part of the sign's cell, so nothing of the drawn sign shines through when the map is weak
	constexpr int Steps = 32;
	Ov::Vertex v[2 * (Steps + 1)] {};
	std::uint16_t index[6 * Steps];
	const Ov::Color white {1, 1, 1, alpha};
	const float u0 = (static_cast<float>(cell % CellsARow) + 0.5f) / CellsARow, v0 = (static_cast<float>(cell / CellsARow) + 0.5f) / Rows;
	for (int i = 0; i <= Steps; ++i)
		for (int k = 0; k < 2; ++k) {
			const float a = 6.2831853f * static_cast<float>(i) / Steps, r = k == 0 ? RingInside : RingOutside, c = std::cos(a) * r, s = std::sin(a) * r;
			Ov::Vertex& p = v[2 * i + k];
			p.position = {x + c * size, y + s * size};
			p.uv = {u0 + c / CellsARow, v0 + s / Rows};
			p.color = white;
		}
	for (std::uint16_t i = 0; i < Steps; ++i) {
		const std::uint16_t a = static_cast<std::uint16_t>(2 * i), q[6] {a, static_cast<std::uint16_t>(a + 1), static_cast<std::uint16_t>(a + 2), static_cast<std::uint16_t>(a + 2), static_cast<std::uint16_t>(a + 1), static_cast<std::uint16_t>(a + 3)};
		std::memcpy(index + 6 * i, q, sizeof(q));
	}
	const Ov::Point middle {x, y};
	const Ov::Color dark = SkDraw::Rgba(18, 16, 14, alpha);
	(void)overlay->drawFilledCircle(context, canvas, &middle, RingInside * size, &dark);
	if (overlay->drawTriangles(context, canvas, atlas, v, 2 * (Steps + 1), index, 6 * Steps) != Ov::Result::Success) return false;
	const PicInfo& p = Pics[n];
	const float k = RingInside * size * 0.95f * static_cast<float>(p.fill) / 100.0f / p.radius;
	const auto at = [&](float px, float py) { return Ov::Point {x + (px - p.x) * k, y + (py - p.y) * k}; };
	if (p.code[0] == 'p' && p.code[1] == 'k') {   // the three keys share one grey picture: coloured glass behind the star of the handle
		const Ov::Point head = at(KeyHead[0], KeyHead[1]);
		const Ov::Color glass = p.code[2] == '1' ? SkDraw::Rgba(226, 34, 30, alpha) : p.code[2] == '2' ? SkDraw::Rgba(44, 96, 255, alpha) : SkDraw::Rgba(255, 150, 28, alpha);
		(void)overlay->drawFilledCircle(context, canvas, &head, KeyHead[2] * k, &glass);
	}
	const Ov::Point lt = at(p.x0, p.y0), rb = at(p.x1, p.y1);
	const Ov::Rect to {lt.x, lt.y, rb.x, rb.y};
	const Ov::ImageRect from {static_cast<std::uint32_t>(p.x0), static_cast<std::uint32_t>(p.y0), static_cast<std::uint32_t>(p.x1 - p.x0), static_cast<std::uint32_t>(p.y1 - p.y0)};
	(void)overlay->drawImage(context, canvas, Images[n].image, &to, &from, &white);
	return true;
}

void SignFullUnload(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay) noexcept {
	const std::lock_guard<std::mutex> hold(Lock);
	for (auto& i : Images) {
		if (i.image != Ov::InvalidImageHandle && overlay != nullptr && context != nullptr) (void)overlay->releaseImage(context, i.image);
		i = {};
	}
	for (auto& m : MarkedImages) {
		if (m.image != Ov::InvalidImageHandle && overlay != nullptr && context != nullptr) (void)overlay->releaseImage(context, m.image);
		m = {};
	}
}
