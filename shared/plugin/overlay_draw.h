// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// Small drawing helpers on the D2RLoader overlay service.
// Overlay thread only.
#pragma once
#include <D2RLPlugin/overlay.h>

#include <cmath>
#include <cstdint>
#include <cstring>

namespace SkDraw {

struct Canvas {
	const D2RL::PluginContext*  ctx = nullptr;
	const D2RL::OverlayService* ov  = nullptr;
	D2RL::Overlay::CanvasHandle c   = D2RL::Overlay::InvalidCanvasHandle;
};

inline void Line(const Canvas& k, float x0, float y0, float x1, float y1, D2RL::Overlay::Color col, float thick = 1.0f) {
	const D2RL::Overlay::LineRequest q {D2RL::Overlay::LineRequestSize, 0, k.c, {x0, y0}, {x1, y1}, col, thick, 0};
	k.ov->drawLine(k.ctx, &q);
}
inline void Fill(const Canvas& k, float l, float t, float r, float b, D2RL::Overlay::Color col) {
	const D2RL::Overlay::FilledRectangleRequest q {D2RL::Overlay::FilledRectangleRequestSize, 0, k.c, {l, t, r, b}, col, 0.0f, 0};
	k.ov->drawFilledRectangle(k.ctx, &q);
}
inline void Frame(const Canvas& k, float l, float t, float r, float b, D2RL::Overlay::Color col, float thick = 1.0f) {
	const D2RL::Overlay::RectangleRequest q {D2RL::Overlay::RectangleRequestSize, 0, k.c, {l, t, r, b}, col, 0.0f, thick};
	k.ov->drawRectangle(k.ctx, &q);
}

inline auto Rgb(std::uint32_t rgb, float a = 1.0f) -> D2RL::Overlay::Color {
	return {static_cast<float>((rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
		static_cast<float>(rgb & 0xFF) / 255.0f, a};
}
inline auto Rgba(int r, int g, int b, float a = 1.0f) -> D2RL::Overlay::Color {
	return {static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f, a};
}
inline auto Measure(const Canvas& k, const char* text, float size, float& w, float& h) -> bool {
	const D2RL::Overlay::MeasureTextRequest q {D2RL::Overlay::MeasureTextRequestSize, 0, k.c, size, 0, text, static_cast<std::uint32_t>(std::strlen(text)), 0};
	D2RL::Overlay::TextMetrics m {D2RL::Overlay::TextMetricsSize, 0, 0.0f, 0.0f};
	if (k.ov->measureText(k.ctx, &q, &m) != D2RL::Overlay::Result::Success) return false;
	w = m.width; h = m.height;
	return true;
}
inline void Text(const Canvas& k, float x, float y, const char* text, float size, D2RL::Overlay::Color col) {
	const D2RL::Overlay::TextRequest q {D2RL::Overlay::TextRequestSize, 0, k.c, {x, y}, col, size, 0, text, static_cast<std::uint32_t>(std::strlen(text)), 0};
	k.ov->drawText(k.ctx, &q);
}
// Text with a soft dark shadow (one pixel offsets).
inline void ShadowText(const Canvas& k, float x, float y, const char* text, float size, D2RL::Overlay::Color col, float px = 1.0f) {
	Text(k, x + px, y + px, text, size, Rgba(0, 0, 0, col.alpha * 0.85f));
	Text(k, x + px * 1.6f, y + px * 1.6f, text, size, Rgba(0, 0, 0, col.alpha * 0.45f));
	Text(k, x, y, text, size, col);
}

// Point on a rectangle's perimeter, p in [0, 1) clockwise from the top-left corner.
inline void Perimeter(float l, float t, float r, float b, float p, float& x, float& y) {
	const float w = r - l, h = b - t;
	float d = (p - std::floor(p)) * 2 * (w + h);
	if (d < w) { x = l + d; y = t; return; }
	d -= w;
	if (d < h) { x = r; y = t + d; return; }
	d -= h;
	if (d < w) { x = r - d; y = b; return; }
	d -= w;
	x = l; y = b - d;
}

}  // namespace SkDraw
