// The stash search with a controller: where the D-pad goes. No game, no SDK in here, so tools/test_stash_pad.cpp can check it.
#pragma once

#include <cmath>
#include <vector>

namespace StashPad {

enum Way : int { Up = 1, Down = 2, Left = 4, Right = 8 };   // = the bits of the D-pad in D2RL::Input::ControllerButton
constexpr int Letter = 10;                                  // Spot::kind; the other kinds are rows and page cells (Hit in stash_search.cpp)

struct Spot { int x0, y0, x1, y1, kind, arg; };

inline auto MidX(const Spot& s) -> float { return static_cast<float>(s.x0 + s.x1) / 2; }
inline auto MidY(const Spot& s) -> float { return static_cast<float>(s.y0 + s.y1) / 2; }

// the spot under a point, nullptr = none
inline auto At(const std::vector<Spot>& all, float x, float y) -> const Spot* {
	for (const auto& s : all) if (x >= s.x0 && x < s.x1 && y >= s.y0 && y < s.y1) return &s;
	return nullptr;
}

inline auto Closest(const std::vector<Spot>& all, float x, float y) -> const Spot* {
	const Spot* best = nullptr;
	float least = 1e9F;
	for (const auto& s : all) {
		const float away = std::fabs(MidX(s) - x) + std::fabs(MidY(s) - y);
		if (away < least) { least = away; best = &s; }
	}
	return best;
}

// The next spot that way, nullptr = there is none. Between results and letters the distance to the side hardly counts (a row is as wide as all the
// letters); left and right never lead from one to the other.
inline auto Next(const std::vector<Spot>& all, const Spot& now, int way) -> const Spot* {
	const bool upDown = way == Up || way == Down;
	const Spot* best = nullptr;
	float least = 1e9F;
	for (const auto& s : all) {
		const float dx = MidX(s) - MidX(now), dy = MidY(s) - MidY(now);
		const float along = way == Up ? -dy : way == Down ? dy : way == Left ? -dx : dx, aside = std::fabs(upDown ? dx : dy);
		const bool over = (s.kind == Letter) != (now.kind == Letter);
		if (along < 4 || (over && !upDown) || (!upDown && aside > 4)) continue;
		const float cost = along + (over ? 0.1F : 2.5F) * aside;
		if (cost < least) { least = cost; best = &s; }
	}
	return best;
}

}  // namespace StashPad
