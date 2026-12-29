// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// "Ctrl + Click: 5 points" and "Shift + Click: all points" at the bottom of a tooltip that is one text, with the look of the clicks of an item: grey, under a thin
// line. The text has an empty line there, the thin line is drawn over it on the loader's overlay. The skill tree (QoL Bundle), the plus buttons (UI Bundle).
#pragma once
#include "overlay_draw.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace SkFooter {

inline constexpr std::string_view Code = "\xEE\x81\xBE";   // + one character = a colour, until the next one: "0" white, "5" grey

// The tooltip of a skill keeps its lines from the bottom up, so ours stand in front of its text there. That of a widget has them from the top down.
enum class Order { TopDown, BottomUp };
inline auto WithClicks(std::string_view old, int points, Order order) -> std::string {
	const std::string grey  = std::string(Code) + "5", white = std::string(Code) + "0";
	const std::string ctrl  = "Ctrl + Click: " + std::to_string(points) + (points == 1 ? " point" : " points"), shift = "Shift + Click: all points";
	return order == Order::BottomUp ? (grey + shift + "\n" + ctrl + "\n \n" + white).append(old) : std::string(old) + "\n \n" + grey + ctrl + "\n" + shift;
}
inline auto Lines(std::string_view text) noexcept -> int { return 1 + static_cast<int>(std::count(text.begin(), text.end(), '\n')); }

// overlay thread: the box of the tooltip and how many lines it has
inline void Line(const SkDraw::Canvas& canvas, float l, float t, float r, float b, int lines, float screenHeight) {
	const float high = (b - t) / (static_cast<float>(lines) + 0.42f);   // the box has a little room above and below its lines
	const float y    = std::round(b - 2.71f * high);                     // the middle of the third line from below
	SkDraw::Line(canvas, l, y, r, y, SkDraw::Rgba(90, 90, 90, 0.8f), (std::max)(1.0f, screenHeight / 1440.0f));
}

}  // namespace SkFooter
