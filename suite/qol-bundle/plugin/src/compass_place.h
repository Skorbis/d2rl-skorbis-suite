// Skorbis QoL Bundle - where the Waypoint Compass stands at a small map (waypoint_compass.cpp). No game in here: tools/test_compass_place.cpp tries it.
// Beside the map, on the side of the middle of the screen, level with its top or bottom: the map text has the room above and below the map, the edge of the
// screen is on the other side. A text that stands there too (the Terror Zone text "Left of the map" of the UI Bundle) is gone round.
#pragma once

#include <algorithm>
#include <vector>

namespace SkCompass {

struct Rect { float left, top, right, bottom; };   // window pixels
struct Spot { float left, top; bool rightOfMap; };  // rightOfMap: its name goes on the right too, else it would lie on the map

inline auto Over(const Rect& a, const Rect& b) -> bool { return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom; }

inline auto BesideMap(const Rect& map, bool bottom, float size, float gap, float screenH, float screenW, const std::vector<Rect>& texts) -> Spot {
	const bool  right = map.left + map.right <= screenW;   // the map stands on the left
	const float home  = std::clamp(bottom ? map.bottom - size : map.top, 0.0F, (std::max)(0.0F, screenH - size));   // a large compass can be higher than the map
	Spot        at {right ? map.right + gap : map.left - gap - size, home, right};
	const auto  hit = [&]() -> const Rect* {
		for (const auto& text : texts) if (Over({at.left, at.top, at.left + size, at.top + size}, text)) return &text;
		return nullptr;
	};
	for (std::size_t i = 0; i <= texts.size(); ++i) {   // from the bottom up, from the top down, as long as it is still beside the map
		const Rect* text = hit();
		if (text == nullptr) return at;
		at.top = bottom ? text->top - gap - size : text->bottom + gap;
		if (at.top < map.top || at.top + size > (std::min)(map.bottom, screenH)) break;
	}
	if (hit() == nullptr && at.top >= 0 && at.top + size <= screenH) return at;
	at.top = home;                                          // no room between them: on the far side of the text
	for (std::size_t i = 0; i <= texts.size(); ++i) {
		const Rect* text = hit();
		if (text == nullptr) break;
		at.left = right ? text->right + gap : text->left - gap - size;
	}
	return at;
}

}  // namespace SkCompass
