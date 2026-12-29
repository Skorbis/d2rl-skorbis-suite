// The game's option Large Font Mode for the plugins: how much larger the texts of our windows are.
// The data mods write two styles into the game's layout profiles (shared/d2rmm/large_font.js, finish()): SkorbisLfTextPercent and
// SkorbisLfTextBase. Both are equal in the normal profile; in the large one their relation is the percent. No such styles (an older data
// mod), a controller, or the option off = 100 = everything as before.
// The SDK can not measure a text, so the modules add up font tables: they ask here for the size that is really drawn.
#pragma once
#include <D2RLPlugin/overlay.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace SkLargeFont {
inline std::atomic<int> TextPercent {100};   // our windows (they are scaled as well, the panel units stay the same)
inline std::atomic<int> FreePercent {100};   // boxes that are not scaled, texts the plugins draw themselves
inline std::atomic<int> PagePercent {100};   // Options > Extensions
constexpr int Enough = 32;                   // = ENOUGH in large_font.js

inline auto ReadSize(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay, const char* name) -> float {
	D2RL::Overlay::TextStyle style {};
	style.structSize = D2RL::Overlay::TextStyleSize;
	std::uint32_t fields = 0;
	if (overlay->getProfileTextStyle(context, name, nullptr, &style, &fields) != D2RL::Overlay::Result::Success) return 0;
	return style.size;
}
// UI thread: when one of our windows opens (the option is changed in the menu, never with a window open)
inline void Refresh(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay) {
	int text = 100, free = 100, page = 100;
	if (context != nullptr && overlay != nullptr && D2RL::HasOverlayServiceField(overlay, D2RL::OverlayServiceGetProfileTextStyleFieldEnd)) {
		const float base = ReadSize(context, overlay, "SkorbisLfTextBase");
		const auto percent = [&](const char* name) {
			const float size = base > 0 ? ReadSize(context, overlay, name) : 0;
			return size > 0 ? std::clamp(static_cast<int>(std::lround(100.0f * size / base)), 100, 150) : 100;
		};
		text = percent("SkorbisLfTextPercent");
		free = percent("SkorbisLfFreePercent");
		page = percent("SkorbisLfPagePercent");
	}
	TextPercent.store(text);
	FreePercent.store(free);
	PagePercent.store(page);
}
// a text size of the normal look -> the size drawn now (= grow() in large_font.js)
inline auto Pt(int size, int percent) -> int { return (std::min)((size * percent + 50) / 100, (std::max)(size, Enough)); }
inline auto Pt(int size) -> int { return Pt(size, TextPercent.load()); }
// room that grows with the text: line heights, the line under a match
inline auto Room(int units, int percent) -> int { return (units * percent + 50) / 100; }
inline auto Room(int units) -> int { return Room(units, TextPercent.load()); }
}   // namespace SkLargeFont
