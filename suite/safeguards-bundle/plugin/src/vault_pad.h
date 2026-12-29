// Skorbis Safeguards Bundle - the vault window with a controller: which button does what, and where the pointer goes. No game, no SDK in here, so
// tools/test_vault_pad.cpp can check it. All places are layout units of the vault panel.
//
//   left stick   moves the pointer          D-pad     jumps to the next item, tab, button, arrow, gold or page cell in that direction
//   A            what a click does          B         closes the window
//   LB / RB      tab before / after         LT / RT   page before / after
//   View         back to the stash it was opened from (pad_row.h)
// The window stands alone while a controller is used, so no other window of the game waits for these buttons. Menu closes it too: the game would open its
// tabs in the frame round this window. View stays the game's when there is no stash to go back to.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace VaultPad {

enum class Act : int { Game, Swallow, Press, Close, TabBack, TabOn, PageBack, PageOn, Up, Down, Left, Right, Window };

// the bits of D2RL::Input::ControllerButton (vault_window.cpp checks them)
constexpr std::uint32_t View = 0x0020;
inline auto ActOf(std::uint32_t button, bool row = false) -> Act {   // row = there is a stash to go back to
	switch (button) {
	case 0x0001: return Act::Up;
	case 0x0002: return Act::Down;
	case 0x0004: return Act::Left;
	case 0x0008: return Act::Right;
	case 0x0010: return Act::Close;               // Menu
	case View: return row ? Act::Window : Act::Game;
	case 0x0100: return Act::TabBack;
	case 0x0200: return Act::TabOn;
	case 0x0400: return Act::PageBack;
	case 0x0800: return Act::PageOn;
	case 0x1000: return Act::Press;
	case 0x2000: return Act::Close;
	default: return Act::Swallow;                 // or a skill would start behind the window
	}
}

struct Point { float x = 0, y = 0; };
struct Box { float left = 0, top = 0, right = 0, bottom = 0; };

constexpr float Speed = 1500, DeadZone = 0.2F;   // units per second with the stick at its end; below that share the stick rests

// the stick for `seconds`; up is positive on a stick, down is positive on the screen
inline auto Moved(Point at, float stickX, float stickY, float seconds, const Box& inside) -> Point {
	const float much = std::sqrt(stickX * stickX + stickY * stickY);
	if (much <= DeadZone || seconds <= 0) return at;
	const float share = (std::min(much, 1.0F) - DeadZone) / (1 - DeadZone), way = Speed * share * share * std::min(seconds, 0.1F) / much;
	return {std::clamp(at.x + stickX * way, inside.left, inside.right), std::clamp(at.y - stickY * way, inside.top, inside.bottom)};
}

// The nearest of the targets in that direction: far off the straight line counts more than far away. Nothing there = the pointer stays.
inline auto Jumped(Point at, Act way, const std::vector<Point>& targets) -> Point {
	Point best = at;
	float least = 1e9F;
	for (const Point& to : targets) {
		const float dx = to.x - at.x, dy = to.y - at.y;
		const float along = way == Act::Up ? -dy : way == Act::Down ? dy : way == Act::Left ? -dx : dx, aside = std::fabs(way == Act::Up || way == Act::Down ? dx : dy);
		if (along < 4) continue;
		const float cost = along + 2.5F * aside;
		if (cost < least) {
			least = cost;
			best  = to;
		}
	}
	return best;
}

// The page "Not sure": a box with two buttons beside each other and a line under them lies across the whole grid. Up and down never jump over them, also
// when the straight way misses them: to the buttons = always the first one. "right" = where the page cells at the side begin; up and down stay on this
// side of it.
inline auto JumpedAsk(Point at, Act way, const std::vector<Point>& targets, Point button, Point line, float right) -> Point {
	if ((way != Act::Up && way != Act::Down) || at.x >= right) return Jumped(at, way, targets);
	std::vector<Point> grid;
	for (const Point& one : targets) if (one.x < right) grid.push_back(one);
	const Point to   = Jumped(at, way, grid);
	const float side = way == Act::Down ? 1.0F : -1.0F;
	const auto  over = [&](Point row) { return (row.y - at.y) * side > 4 && (to.y - row.y) * side > -4; };
	if (way == Act::Down) return over(button) ? button : over(line) ? line : to;
	return over(line) ? line : over(button) ? button : to;
}

}  // namespace VaultPad
