#pragma once
// Uber Portals: which place a portal gets (uber_portals.cpp). Only numbers in here, so tools/test_portal_place.cpp can try it on a made-up map.
//
// The one question the loader answers is "where would the game drop something at this point?" (WorldService::findFreeTile). Read in the game
// (0x43DE10, D2R 3.4.95032) and measured in it: the search does not begin at the point but at the point + (2, 3), goes on in rings, and
// only takes ground that has no wall, door, thing or pet on it (players and monsters do not count) and no wall or door between it and the point. So the
// question never gives its own point back. But every answer IS free ground: whoever wants to know about a spot asks (2, 3) before it.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace SkPlace {

struct Spot { std::int32_t x = 0, y = 0; };
inline auto Same(const Spot& a, const Spot& b) noexcept -> bool { return a.x == b.x && a.y == b.y; }
inline auto Far(const Spot& a, const Spot& b) noexcept -> int { return (std::max)(std::abs(a.x - b.x), std::abs(a.y - b.y)); }

constexpr Spot          Shift {2, 3};
constexpr int           Reaches[]  = {15, 24};   // steps from the player, as far as we look: the second only when the first has no place
constexpr std::uint32_t Size       = 3;    // a portal needs 3 x 3; who walks there needs less
constexpr int           FromPlayer = 4, FromThings = 5;

// Beside each other as the player sees them: x - y runs across the screen, x + y down, half as far per step. A portal is higher than wide.
struct Room { int across, down; };
constexpr std::array<Room, 2> Rooms {{{8, 20}, {6, 18}}};

// A grid first, the one the game has for the town portals of several players (0x435DD0 -> 0x363370, measured: 6 steps): the middle, then up right and up left of
// it. We go on beside them in a zigzag of two rows, so no portal covers another one, whatever kind it is. Something lies or stands on a place of the grid: the
// free spot next to it, up to Slack steps away.
constexpr int  Step = 6, Slack = 2, Farthest = 5, Detour = 8;   // Farthest = places to the left and to the right of the middle; Detour = steps more than the straight way
constexpr Room Grouped {6, 18};
// the place so many to the right (+) or left (-) of the middle, 0 = the middle itself: even ones in its row, odd ones in the row above
inline auto OnGrid(const Spot& middle, int right) noexcept -> Spot {
	const int up = right % 2 != 0 ? 1 : 0;
	return {middle.x + (right - up) / 2 * Step, middle.y - (right + up) / 2 * Step};
}
inline auto Beside(const Spot& a, const Spot& b, const Room& room) noexcept -> bool {
	const int x = a.x - b.x, y = a.y - b.y;
	return std::abs(x - y) >= room.across || std::abs(x + y) >= room.down;
}
inline auto BesideAll(const Spot& at, const std::vector<Spot>& portals, const Room& room) noexcept -> bool {
	return std::all_of(portals.begin(), portals.end(), [&](const Spot& one) { return Beside(at, one, room); });
}

struct Ground {
	Spot              from {};
	std::vector<Spot> spots;   // free, and he can walk there, the nearest to walk to first
	int               asked = 0, answered = 0, free = 0, error = 0;   // error = the last one that is not "nothing free there"
};

// ask(point, size, answer) -> 0 = there is an answer, -1 = nothing free there, else the number of an error.
// We walk over the ground step by step and only ask about spots beside those he can reach: what lies behind a wall is never asked for, and those questions are the
// dear ones. The first step may go over what lies or stands beside him (a portal, a mercenary): the game's own answer for his point has no wall between.
// done(ground, steps) -> true = enough, no more questions; everything he reaches with so many steps is known then.
template <typename Ask, typename Done>
auto Look(const Spot& from, int Reach, Ask&& ask, Done&& done) -> Ground {
	const int         Side = 2 * Reach + 1;
	const auto        cell = [&](const Spot& at) { return static_cast<std::size_t>(at.y - from.y + Reach) * Side + static_cast<std::size_t>(at.x - from.x + Reach); };
	enum : char { Unknown, Free, Been, Taken };
	std::vector<char> map(static_cast<std::size_t>(Side) * Side, Unknown);
	std::vector<Spot> now, next;
	Ground            ground;
	ground.from = from;
	constexpr std::array<Spot, 4> Steps {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
	const auto beside = [&](const Spot& at) { return std::any_of(Steps.begin(), Steps.end(), [&](const Spot& s) { const Spot to {at.x + s.x, at.y + s.y}; return Far(to, from) <= Reach && map[cell(to)] == Been; }); };
	const auto go = [&](const Spot& at) {
		if (Far(at, from) > Reach || map[cell(at)] != Free) return;
		map[cell(at)] = Been;
		ground.spots.push_back(at);
		next.push_back(at);
	};
	// asks about one spot; the answer may be another one, that is free then
	const auto question = [&](const Spot& at) {
		Spot answer {};
		++ground.asked;
		const int said = ask(Spot {at.x - Shift.x, at.y - Shift.y}, Size, answer);
		if (said > 0) ground.error = said;
		if (map[cell(at)] == Unknown) map[cell(at)] = Taken;
		if (said != 0) return false;
		++ground.answered;
		if (Far(answer, from) > Reach) return true;
		char& there = map[cell(answer)];
		if (there == Unknown || there == Taken) {
			there = Free;
			++ground.free;
			if (!Same(answer, at) && beside(answer)) go(answer);
		}
		return true;
	};
	Spot start {};
	++ground.asked;
	if (const int said = ask(from, Size, start); said != 0) {   // nothing free round the player, or the loader does not answer: no use in asking a thousand times
		if (said > 0) ground.error = said;
		return ground;
	}
	++ground.answered;
	for (const Spot& at : {start, from}) if (Far(at, from) <= Reach && map[cell(at)] == Unknown) (void)question(at);
	if (Far(start, from) <= Reach && map[cell(start)] != Been) { map[cell(start)] = Free; go(start); }
	go(from);
	for (const Spot& s : Steps) for (int far = 1; far <= 2; ++far) {   // round the feet: what stands there shall not shut him in
		const Spot at {from.x + s.x * far, from.y + s.y * far};
		if (Far(at, from) <= Reach && map[cell(at)] == Unknown) (void)question(at);
		go(at);
	}
	for (int steps = 0; !next.empty() && !done(ground, steps); ++steps) {
		now.swap(next);
		next.clear();
		for (const Spot& here : now) for (const Spot& s : Steps) {
			const Spot at {here.x + s.x, here.y + s.y};
			if (Far(at, from) > Reach) continue;
			if (map[cell(at)] == Unknown) (void)question(at);
			go(at);
		}
	}
	return ground;
}
template <typename Ask>
auto Look(const Spot& from, int Reach, Ask&& ask) -> Ground { return Look(from, Reach, ask, [](const Ground&, int) { return false; }); }   // the whole square

// the nearest good spot to walk to; rooms = 1: only one with much room
inline auto Choose(const Ground& ground, const Spot& player, const std::vector<Spot>& portals, const std::vector<Spot>& things, Spot& place, std::size_t rooms = Rooms.size()) -> bool {
	for (std::size_t i = 0; i < rooms; ++i) {
		for (const auto& at : ground.spots) {
			if (Far(at, player) < FromPlayer || !BesideAll(at, portals, Rooms[i]) || std::any_of(things.begin(), things.end(), [&](const Spot& one) { return Far(at, one) < FromThings; })) continue;
			place = at;
			return true;
		}
	}
	return false;
}

// The first good place of the grid, the nearest to its middle first. 1 = place, 0 = no place of the grid is good, -1 = the ground is not known that far yet.
// known = steps walked so far. A place he would have to go a long way round to counts as not good.
inline auto ChooseGrouped(const Ground& ground, const Spot& player, const Spot& middle, const std::vector<Spot>& portals, const std::vector<Spot>& things, int known, Spot& place) -> int {
	for (int n = 0; n <= 2 * Farthest; ++n) {
		const Spot at = OnGrid(middle, n % 2 != 0 ? (n + 1) / 2 : -n / 2);
		if (!BesideAll(at, portals, Room {Step - Slack, Grouped.down - Slack}) && std::any_of(portals.begin(), portals.end(), [&](const Spot& one) { return Far(one, at) <= Slack; })) continue;   // somebody has it
		int best = -1;
		for (const Spot& one : ground.spots) {
			const int off = Far(one, at) * 10 + std::abs(one.x - at.x) + std::abs(one.y - at.y);
			if (Far(one, at) > Slack || (best >= 0 && off >= best) || Far(one, player) < FromPlayer || !BesideAll(one, portals, Grouped)
				|| std::any_of(things.begin(), things.end(), [&](const Spot& thing) { return Far(one, thing) < FromThings; })) continue;
			best  = off;
			place = one;
		}
		if (best == 0) return 1;   // the very spot
		if (std::abs(at.x - player.x) + std::abs(at.y - player.y) + Detour > known) return -1;
		if (best > 0) return 1;
	}
	return 0;
}

// Look and choose in one, no question more than it takes: a place on the grid, else the nearest good spot to walk to.
template <typename Ask>
auto Search(const Spot& player, int reach, Ask&& ask, const Spot& middle, const std::vector<Spot>& portals, const std::vector<Spot>& things, Spot& place, bool& found) -> Ground {
	Ground ground = Look(player, reach, ask, [&](const Ground& now, int steps) {
		if (steps < FromPlayer) return false;
		const int grouped = ChooseGrouped(now, player, middle, portals, things, steps, place);
		return grouped > 0 || (grouped == 0 && Choose(now, player, portals, things, place, 1));
	});
	found = ChooseGrouped(ground, player, middle, portals, things, 4 * reach, place) > 0 || Choose(ground, player, portals, things, place);
	return ground;
}

inline auto Numbers(const Ground& ground) -> std::string {
	return std::to_string(ground.asked) + " asked, " + std::to_string(ground.answered) + " answered, " + std::to_string(ground.free) + " free, "
		+ std::to_string(ground.spots.size()) + " he can walk to" + (ground.error != 0 ? ", the loader's error " + std::to_string(ground.error) : std::string());
}

}  // namespace SkPlace
