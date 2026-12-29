// Checks plugin/src/vault_pad.h without the game. Build and run: cl /std:c++20 /EHsc /I..\plugin\src test_vault_pad.cpp && test_vault_pad
#include "vault_pad.h"

#include <cstdio>
#include <set>

using namespace VaultPad;

static int Wrong = 0;
static void Check(bool ok, const char* what) {
	std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
	Wrong += ok ? 0 : 1;
}

int main() {
	const Box in {0, 0, 2200, 1700};
	Point at {1000, 800};
	Check(Moved(at, 0.1F, 0.1F, 0.016F, in).x == at.x, "a resting stick moves nothing");
	Check(Moved(at, 1, 0, 0.1F, in).x > 1140 && Moved(at, 1, 0, 0.1F, in).y == at.y, "right goes right, 150 units in a tenth of a second");
	Check(Moved(at, 0, 1, 0.1F, in).y < at.y, "stick up goes up");
	Check(Moved({2199, 5}, 1, 1, 0.1F, in).x == 2200 && Moved({2199, 5}, 1, 1, 0.1F, in).y == 0, "it stays inside the window");
	Check(Moved(at, 1, 0, 5, in).x <= 1151, "a long pause makes no jump");

	// tabs above, a few items, arrows, gold, page cells at the side - as in the window
	std::vector<Point> all;
	for (int t = 0; t < 4; ++t) all.push_back({95 + 390.0F * t + 195, 192});
	for (const auto& [x, y] : {std::pair {138, 278}, {334, 278}, {1608, 278}, {138, 1356}, {900, 800}, {1000, 1100}}) all.push_back({static_cast<float>(x), static_cast<float>(y)});
	all.push_back({585, 1462});
	all.push_back({1168, 1462});
	all.push_back({875, 1586});
	for (int i = 0; i < 7; ++i) all.push_back({1745 + 151.0F * (i % 3) + 75, 256 + 132.0F * (i / 3) + 65});
	const auto same = [](Point a, Point b) { return a.x == b.x && a.y == b.y; };
	const auto reach = [&](const std::vector<Point>& targets, auto jump) {   // every target from every other one with the D-pad alone
		bool ok = true;
		for (const Point& start : targets) {
			std::vector<Point> seen {start};
			for (std::size_t i = 0; i < seen.size(); ++i) for (const Act way : {Act::Up, Act::Down, Act::Left, Act::Right}) {
				const Point next = jump(seen[i], way, targets);
				if (std::none_of(seen.begin(), seen.end(), [&](Point p) { return same(p, next); })) seen.push_back(next);
			}
			ok = ok && seen.size() == targets.size();
		}
		return ok;
	};
	Check(reach(all, Jumped), "every target is reached from every other one");
	// "Not sure": five tabs, items in one half of the grid, the box with two buttons and a line in the other half
	for (const bool low : {false, true}) {
		std::vector<Point> ask;
		const float        box = low ? 239.0F : 875.0F, first = low ? 6.0F : 0.0F;
		for (int t = 0; t < 5; ++t) ask.push_back({95 + 312.0F * t + 156, 192});
		for (const auto& [x, y] : {std::pair {2.0F, 1.0F}, {5.0F, 1.0F}, {9.0F, 1.0F}, {0.0F, 5.0F}, {15.0F, 0.0F}}) ask.push_back({89 + 98 * x + 49, 229 + 98 * (y + first) + 49});
		ask.push_back({146 + 67 + 315, box + 225 + 46.5F});
		ask.push_back({146 + 67 + 690 + 315, box + 225 + 46.5F});
		ask.push_back({146 + 400 + 327.5F, box + 405 + 37.5F});
		ask.push_back({585, 1462});
		ask.push_back({1168, 1462});
		ask.push_back({875, 1586});
		for (int i = 0; i < 2; ++i) ask.push_back({1745 + 151.0F * i + 75, 256 + 65});
		const Point button = ask[10], other = ask[11], line = ask[12];
		const auto  jump   = [&](Point from, Act way, const std::vector<Point>& targets) { return JumpedAsk(from, way, targets, button, line, 1745); };
		Check(reach(ask, jump), low ? "Not sure, box above: every target is reached" : "Not sure, box below: every target is reached");
		bool down = true, up = true;
		for (int i = low ? 0 : 5; i < (low ? 5 : 10); ++i) {   // from what stands over the box, down until the box: the first button, never past it
			Point p = ask[static_cast<std::size_t>(i)];
			while (p.y < button.y - 4) p = jump(p, Act::Down, ask);
			down = down && same(p, button);
		}
		for (std::size_t i = low ? 5 : 13; i < (low ? 10U : 16U); ++i) {
			Point p = ask[i];
			while (p.y > line.y + 4) p = jump(p, Act::Up, ask);
			up = up && same(p, line);
		}
		Check(down, "... down stops at the buttons");
		Check(up && same(jump(line, Act::Up, ask), button) && same(jump(button, Act::Down, ask), line) && same(jump(button, Act::Right, ask), other), "... up stops at the line, then at the first button");
	}
	Check(same(Jumped({290, 192}, Act::Up, all), {290, 192}), "nothing above the tabs: the pointer stays");
	Check(same(Jumped(at, Act::Left, {}), at), "an empty vault: the pointer stays");

	std::set<int> acts;
	for (std::uint32_t bit = 1; bit <= 0x8000; bit <<= 1) acts.insert(static_cast<int>(ActOf(bit)));
	Check(acts.size() == 12, "every action has a button");
	Check(ActOf(0x10) == Act::Close && ActOf(0x20) == Act::Game, "Menu closes it, View stays the game's");
	Check(ActOf(0x20, true) == Act::Window && ActOf(0x10, true) == Act::Close, "View leads back to the stash it came from");
	Check(ActOf(0x4000) == Act::Swallow, "X starts no skill behind the window");
	std::printf("%d wrong\n", Wrong);
	return Wrong == 0 ? 0 : 1;
}
