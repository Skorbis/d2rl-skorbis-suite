// Offline test of the place for the Uber Portals (plugin/src/portal_place.h) on made-up maps; no game needed.
//   cl /std:c++20 /EHsc /W4 /I ..\plugin\src test_portal_place.cpp && test_portal_place.exe
// The made-up game answers like the real one (0x43DE10 -> 0x364E90): begins at the point + (2, 3), rings of growing size, the nearest free spot of
// the first ring that has one, nothing on it that counts, no wall between it and the point.
#include "portal_place.h"

#include <cstdio>
#include <map>
#include <set>

using namespace SkPlace;
namespace {
int Bad = 0;
void Check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "BAD ", what); if (!ok) ++Bad; }

struct Game {
	std::set<std::pair<int, int>> walls, things;   // things: objects, items, pets
	void Box(std::set<std::pair<int, int>>& to, int x0, int y0, int x1, int y1) { for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) to.insert({x, y}); }
	void Portal(const Spot& at) { Box(things, at.x - 1, at.y - 1, at.x + 1, at.y + 1); }
	auto Free(const Spot& at) const -> bool {
		for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) if (walls.count({at.x + x, at.y + y}) || things.count({at.x + x, at.y + y})) return false;
		return true;
	}
	auto Straight(Spot at, const Spot& to) const -> bool {
		while (!Same(at, to)) {
			if (walls.count({at.x, at.y})) return false;
			at.x += (to.x > at.x) - (to.x < at.x);
			at.y += (to.y > at.y) - (to.y < at.y);
		}
		return walls.count({at.x, at.y}) == 0;
	}
	auto operator()(const Spot& point, std::uint32_t, Spot& answer) const -> int {
		const Spot start {point.x + 2, point.y + 3};
		for (int ring = 0; ring < 50; ++ring) {
			int best = -1;
			for (int y = -ring; y <= ring; ++y) for (int x = -ring; x <= ring; ++x) {
				if ((std::max)(std::abs(x), std::abs(y)) != ring) continue;
				const Spot at {start.x + x, start.y + y};
				const int  way = std::abs(x) + std::abs(y);
				if ((best >= 0 && way >= best) || !Free(at) || !Straight(at, point)) continue;
				best   = way;
				answer = at;
			}
			if (best >= 0) return 0;
		}
		return -1;
	}
};
auto SelfAnswers(const Game& game) -> int {
	int n = 0;
	for (int y = 0; y < 20; ++y) for (int x = 0; x < 20; ++x) { Spot a {}; if (game({x, y}, 3, a) == 0 && Same(a, {x, y})) ++n; }
	return n;
}
// the player stands still and opens one portal after the other; the first one is put beside him by the game
// Each place is also looked for in the whole square: the short search has to find one about as near (one place of the grid more), with fewer questions.
int Asked = 0, AskedAll = 0, Further = 0;
auto Five(Game& game, const Spot& me, const std::vector<Spot>& things) -> std::vector<Spot> {
	std::vector<Spot> portals {{me.x - 1, me.y + 1}};
	game.Portal(portals.front());
	while (portals.size() < 5) {
		Ground ground;
		Spot   place {}, best {};
		bool   found = false, all = false;
		for (const int reach : Reaches) if (!found) { ground = Search(me, reach, game, portals.front(), portals, things, place, found); Asked += ground.asked; }
		for (const int reach : Reaches) if (!all) { const Ground whole = Look(me, reach, game); all = ChooseGrouped(whole, me, portals.front(), portals, things, 4 * reach, best) > 0 || Choose(whole, me, portals, things, best); AskedAll += whole.asked; }
		if (found != all || (found && (Far(place, me) > Far(best, me) + Step || !game.Free(place)))) { ++Further; std::printf("     the whole square: %s %d, %d\n", all ? "place" : "none", best.x - me.x, best.y - me.y); }
		std::printf("     %s -> %s %d, %d\n", Numbers(ground).c_str(), found ? "place" : "none", place.x - me.x, place.y - me.y);
		if (!found) break;
		portals.push_back(place);
		game.Portal(place);
	}
	return portals;
}
auto Apart(const std::vector<Spot>& all) -> bool {
	for (std::size_t i = 0; i < all.size(); ++i) for (std::size_t k = i + 1; k < all.size(); ++k) if (!Beside(all[i], all[k], Grouped)) return false;
	return true;
}
}  // namespace

int main() {
	const Spot me {5098, 5023};
	{
		Game open;
		Check(SelfAnswers(open) == 0, "open ground: no point ever gives itself back");
		const auto all = Five(open, me, {});
		Check(all.size() == 5 && Apart(all), "open ground: five portals beside each other");
		int left = 0, right = 0, up = 0, down = 0;
		for (const Spot& at : all) {
			const int across = at.x - at.y - (all[0].x - all[0].y), deep = at.x + at.y - (all[0].x + all[0].y);
			left = (std::min)(left, across), right = (std::max)(right, across), up = (std::min)(up, deep), down = (std::max)(down, deep);
		}
		Check(right - left <= 24 && down - up == Step, "and in a group: a zigzag of two rows");
	}
	{
		Game crowd;   // five mercenaries round him and a stash
		for (const Spot& at : {Spot {2, 0}, Spot {-2, 0}, Spot {0, 2}, Spot {0, -2}, Spot {3, 3}}) crowd.things.insert({me.x + at.x, me.y + at.y});
		crowd.Box(crowd.things, me.x + 4, me.y - 1, me.x + 6, me.y + 1);
		const Spot stash {me.x + 5, me.y};
		const auto all = Five(crowd, me, {stash});
		Check(all.size() == 5 && Apart(all), "mercenaries and a stash round him: five portals beside each other");
		Check(std::all_of(all.begin() + 1, all.end(), [&](const Spot& at) { return Far(at, stash) >= FromThings; }), "none on the stash");
	}
	{
		const Spot middle {me.x, me.y};   // the first place is kept for a town portal
		Game open;
		std::vector<Spot> portals;
		portals.push_back(middle);
		Check(Same(OnGrid(middle, 1), {me.x, me.y - 6}) && Same(OnGrid(middle, -1), {me.x - 6, me.y}), "the places of the game's own second and third town portal");
		for (int i = 0; i < 5; ++i) {
			Spot place {}; bool found = false;
			(void)Search(me, Reaches[0], open, middle, portals, {}, place, found);
			std::printf("     %d, %d\n", place.x - me.x, place.y - me.y);
			if (!found) break;
			portals.push_back(place);
			open.Portal(place);
		}
		Check(portals.size() == 6 && Apart(portals) && Far(portals.back(), middle) <= 12, "the middle kept free: five right beside it");
	}
	{
		Game litter;   // items on the ground round him, also on places of the grid
		for (const Spot& at : {Spot {5, 1}, Spot {-1, 7}, Spot {-1, -5}, Spot {-7, 1}, Spot {2, 2}, Spot {-3, 4}}) litter.things.insert({me.x + at.x, me.y + at.y});
		const auto all = Five(litter, me, {});
		Check(all.size() == 5 && Apart(all), "items on the ground: five portals beside each other");
		Check(std::all_of(all.begin(), all.end(), [&](const Spot& at) { return Far(at, all[0]) <= 3 * Step; }), "and still in a group");
	}
	{
		Game street;   // a street 13 wide between two houses, the ground behind them is free
		street.Box(street.walls, me.x - 9, me.y - 40, me.x - 7, me.y + 40);
		street.Box(street.walls, me.x + 7, me.y - 40, me.x + 9, me.y + 40);
		const auto all = Five(street, me, {});
		Check(all.size() >= 4 && Apart(all), "a street: four or more beside each other");
		Check(std::all_of(all.begin(), all.end(), [&](const Spot& at) { return std::abs(at.x - me.x) < 7; }), "none behind a wall");
	}
	{
		Game cell;   // a room of 7 x 7: no place for a second one
		cell.Box(cell.walls, me.x - 5, me.y - 5, me.x + 5, me.y - 4);
		cell.Box(cell.walls, me.x - 5, me.y + 4, me.x + 5, me.y + 5);
		cell.Box(cell.walls, me.x - 5, me.y - 5, me.x - 4, me.y + 5);
		cell.Box(cell.walls, me.x + 4, me.y - 5, me.x + 5, me.y + 5);
		Check(Five(cell, me, {}).size() == 1, "a small closed room: the game's own place");
	}
	Check(Further == 0, "the short search finds a place about as near as the whole square does");
	{
		Game corner;   // a wall with a gate far to the side: the ground behind it is near, the way there is long
		corner.Box(corner.walls, me.x - 6, me.y + 4, me.x + 12, me.y + 5);
		corner.Box(corner.walls, me.x - 6, me.y - 12, me.x - 5, me.y + 5);
		const auto all = Five(corner, me, {});
		Check(all.size() >= 3 && Apart(all), "a corner with a way round: three or more beside each other");
		Check(all.size() >= 3 && all[2].y < me.y + 4, "the place on his side of the wall comes before the nearer one behind it");
	}
	std::printf("     %d questions, %d with whole squares\n", Asked, AskedAll);
	Check(Asked < AskedAll, "and asks less");
	{
		int  calls = 0;
		const Ground ground = Look(me, Reaches[0], [&](const Spot&, std::uint32_t, Spot&) { ++calls; return 5; });
		Check(calls == 1 && ground.error == 5 && ground.spots.empty(), "the loader does not answer: asked once, the error is kept");
	}
	std::printf(Bad == 0 ? "all fine\n" : "%d BAD\n", Bad);
	return Bad == 0 ? 0 : 1;
}
