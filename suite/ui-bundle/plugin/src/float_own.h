// Skorbis UI Bundle - Floating Numbers: how far beside the middle of the screen the player's own character stands (floating_numbers.cpp).
// No game, no loader: tests/float_clip_test.cpp.
//
// With a window open at one side the game moves the character into the free part. His place comes from the same projection as the monsters'. It is up to
// 30 ms old, so while he walks it trembles a little: near the middle it counts as the middle (as without a window), and further out it is followed softly.
#pragma once

#include <cmath>

namespace SkOwn {

class Side {
public:
	// each picture: seen = the projection knows him, x = where, unit = one layout unit in pixels, now = seconds. Returns pixels, left is negative
	auto Follow(bool seen, float x, float width, float unit, double now) noexcept -> float {
		const double passed = now - last_;
		last_ = now;
		if (seen && std::isfinite(x) && x > 0 && x < width) {
			seen_ = now;
			const float off = x - width / 2;
			goal_ = std::fabs(off) < Middle * unit ? 0.0f : off;
		} else if (now - seen_ > 1.0) goal_ = 0;   // not known for a second: the middle
		if (passed < 0 || passed > 0.5) at_ = goal_;   // nothing was drawn for a while
		else at_ += (goal_ - at_) * static_cast<float>(1.0 - std::exp(-passed / 0.08));
		return at_;
	}
	static constexpr float Middle = 100;

private:
	double last_ = -10, seen_ = -10;
	float  goal_ = 0, at_ = 0;
};

}  // namespace SkOwn
