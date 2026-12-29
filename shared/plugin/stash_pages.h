// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// The shared stash pages, up to 1,000: the way of a jump, how many there are, a scroll bar. No game, no SDK in here, so
// suite/ui-bundle/tools/test_stash_pages.cpp can check it. The Safeguards Bundle's vault only counts with it.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace StashPages {

constexpr int Most = 1000;       // what D2RLoader allows
constexpr int NearEnd = 64;      // so many pages before an end the way round is tried when nobody knows if it is there

// the direction of the next page turn from `here` to `target`: 1 right, -1 left, 0 there. round: 1 = the last page and the first are neighbours,
// 0 = they are not, -1 = not known yet
inline auto Way(int here, int target, int pages, int round) -> int {
	if (here == target) return 0;
	const int straight = target > here ? 1 : -1, far = std::abs(target - here);
	if (round == 0 || pages < 3 || here > pages || target > pages || far * 2 <= pages) return straight;
	const int toEnd = straight > 0 ? here - 1 : pages - here;   // the other way: turns to the end it goes over
	return round > 0 || toEnd <= NearEnd ? -straight : straight;
}
// is the turn `way` from `here` the one from the last page to the first or back
inline auto OverEnd(int here, int way, int pages) -> bool { return (way < 0 && here <= 1) || (way > 0 && here >= pages); }

// How many pages there are: there(n) = page number n (from 0) is there; every page before a page is there too. About 20 questions, because each one
// costs more the more pages there are. Never asks for a page the loader can not have (Most and above): its answer to that could be another one.
template <class There> auto Count(There there) -> int {
	if (!there(0)) return 0;
	int yes = 0, no = 1;
	while (no < Most && there(no)) {
		yes = no;
		no = (std::min)(no * 2, Most);
	}
	while (no - yes > 1) {
		const int mid = (yes + no) / 2;
		(there(mid) ? yes : no) = mid;
	}
	return no;
}

// a scroll bar: the groove y0..y1, a knob `high`, positions 0..most
struct Bar { int x0 = 0, x1 = 0, y0 = 0, y1 = 0, high = 0, most = 0; };
inline auto Knob(const Bar& b, int at) -> int { return b.most <= 0 ? b.y0 : b.y0 + static_cast<int>(static_cast<long long>(b.y1 - b.y0 - b.high) * std::clamp(at, 0, b.most) / b.most); }
// the position when the knob's upper edge is at y
inline auto PosAt(const Bar& b, float y) -> int {
	const int travel = b.y1 - b.y0 - b.high;
	if (b.most <= 0 || travel <= 0) return 0;
	return static_cast<int>(std::lround(std::clamp((y - static_cast<float>(b.y0)) / static_cast<float>(travel), 0.0f, 1.0f) * static_cast<float>(b.most)));
}

}  // namespace StashPages
