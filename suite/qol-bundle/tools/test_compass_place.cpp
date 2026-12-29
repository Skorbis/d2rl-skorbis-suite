// Offline test of the place of the Waypoint Compass at a small map (plugin/src/compass_place.h); no game needed.
//   cl /std:c++20 /EHsc /W4 /I ..\plugin\src test_compass_place.cpp && test_compass_place.exe
#include "compass_place.h"

#include <cstdio>
#include <random>

using namespace SkCompass;
namespace {
int Bad = 0;
void Check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "BAD ", what); if (!ok) ++Bad; }
auto Box(const Spot& s, float size) -> Rect { return {s.left, s.top, s.left + size, s.top + size}; }
}  // namespace

int main() {
	constexpr float W = 2560, H = 1440, S = 64, G = 5;
	const Rect map {2040, 13, 2546, 300};                          // top right, as the UI Bundle has it at first
	const std::vector<Rect> below {{2330, 304, 2546, 410}, {2300, 440, 2546, 500}};   // clock, area, mod, timer; the Terror Zone text under them
	auto at = BesideMap(map, true, S, G, H, W, below);
	Check(at.left == 2040 - G - S && at.top == 300 - S && !at.rightOfMap, "first values: left of the map, level with its bottom");
	at = BesideMap(map, false, S, G, H, W, below);
	Check(at.left == 2040 - G - S && at.top == 13, "top: level with its top");
	const Rect zone {1700, 13, 2016, 70};                          // the Terror Zone text left of the map
	at = BesideMap(map, false, S, G, H, W, {zone});
	Check(at.top == 70 + G && at.left == 2040 - G - S, "top, a text stands there: under the text, still beside the map");
	at = BesideMap(map, true, S, G, H, W, {zone});
	Check(at.top == 300 - S, "bottom, the same text: not in the way");
	at = BesideMap(map, true, 256, G, H, W, {zone});
	Check(!Over(Box(at, 256), zone) && !Over(Box(at, 256), map) && at.left < 1700, "the largest compass: no room between them, so beyond the text");
	at = BesideMap({14, 13, 520, 300}, true, S, G, H, W, below);
	Check(at.left == 520 + G && at.top == 300 - S && at.rightOfMap, "map on the left: right of it");
	at = BesideMap({2040, 1000, 2546, 1287}, false, S, G, H, W, {{2330, 900, 2546, 998}});
	Check(at.left == 2040 - G - S && at.top == 1000, "map at the bottom right");

	std::mt19937 dice(11);
	const auto   number = [&](int a, int b) { return static_cast<float>(a + static_cast<int>(dice() % static_cast<unsigned>(b - a + 1))); };
	int          onMap = 0, onText = 0, outside = 0;
	for (int i = 0; i < 200000; ++i) {   // every size of map and compass, in all four corners, with the text above, below and beside
		const float w = number(200, 900), h = number(150, 600), size = number(32, 256);
		const bool  right = dice() % 2 != 0, low = dice() % 2 != 0;
		const float l = right ? W - 14 - w : 14, t = low ? H - 200 - h : number(13, 160);
		const Rect  m {l, t, l + w, t + h};
		std::vector<Rect> texts {{W - 14 - number(100, 1000), m.bottom + 2, W - 14, m.bottom + 90}, {W - 14 - number(100, 1000), m.top - 90, W - 14, m.top - 2}};
		if (dice() % 2 != 0) texts.push_back(right ? Rect {l - 24 - number(80, 500), t, l - 24, t + number(20, 140)} : Rect {l + w + 24, t, l + w + 24 + number(80, 500), t + number(20, 140)});
		const Rect  box = Box(BesideMap(m, dice() % 2 != 0, size, G, H, W, texts), size);
		onMap += Over(box, m);
		for (const auto& text : texts) onText += Over(box, text) && size <= h;   // one that is higher than the map can reach into the text above or below it
		outside += box.left < 0 || box.right > W || box.top < 0 || box.bottom > H;
	}
	std::printf("200000 maps: %d times on the map, %d times on a text, %d times outside\n", onMap, onText, outside);
	Check(onMap == 0 && onText == 0 && outside == 0, "never on the map, never on a text, always on the screen");
	std::printf(Bad == 0 ? "all fine\n" : "%d BAD\n", Bad);
	return Bad == 0 ? 0 : 1;
}
