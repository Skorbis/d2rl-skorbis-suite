// Skorbis QoL Bundle - Armory: the charms of a build (see armory_plan.h). No SDK in here, tests/armory_tests.cpp runs all of it.
//
// A build remembers which charms lay where, in the character inventory and in the Charm Inventory page. Equip brings them back to that place; a charm that is
// not in the build goes to the stash. Only charms move, and only in the boxes that may be changed: the build knows the box, the box is there now, and "Ignore
// character inventory" is not ticked for it. A charm in a box that is left alone is never touched, also when the build wants it somewhere else.
#pragma once

#include "armory_cells.h"
#include "armory_plan.h"

namespace Armory {

struct Gives { int strength = 0, dexterity = 0; };

class CharmMover {   // one plan: which charm goes where. The moves are worked out in thought, on a copy of the items
public:
	// gear = the items that will be worn: they leave their cells. rest = what lies in the stash and is not in "now": it only takes cells
	CharmMover(const State& now, const Build& build, const std::array<int, BodyLast + 1>& gear, const std::vector<Item>& rest = {});

	auto Any() const -> bool { return handled_[0] || handled_[1]; }
	auto Grids() const -> std::vector<Grid>;                                                     // those of the State, and the page
	auto Taken(const std::vector<Item>& items) const -> Cells { return {base_, items}; }         // the cells of all pages, with these items and the rest
	auto Now(const std::vector<Item>& items) const -> Gives;                                     // what the charms give while they lie like this
	auto AtTheEnd() -> Gives;                                                                   // ... and after the switch

	auto Lifts() const -> int { return lifts_; }                                                 // so much work was the last try
	void Begin() { lifts_ = 0; next_ = 0; lifted_.clear(); }                                     // a new try with the items as they are now
	void Go(std::vector<Item>& items, Cells& cells, std::vector<Move>& moves);                   // everything that can be done now
	auto Untangle(std::vector<Item>& items, Cells& cells, std::vector<Move>& moves) -> bool;     // when nothing goes on: charms out of each other's way
	auto Hurry(std::vector<Item>& items, Cells& cells, std::vector<Move>& moves) -> bool;        // the gear waits for the strength of a charm: any place in its box
	auto GearAside(std::vector<Item>& items, Cells& cells, std::vector<Move>& moves) -> bool;    // ... and lies on its place itself: into the stash first
	void Hold(const std::vector<Item>& items, Cells& cells);                                     // no old gear on the places of the charms that still come
	auto Full(const std::vector<Item>& items) const -> std::string;                              // the name of a charm that finds no room in the stash, "" = none
	void Result(const State& now, Plan& plan) const;                                             // plan.charms

private:
	struct Want { int item = -1; Spot to; bool blocked = false, stays = false; };               // one of the build's charms; blocked = its place will not get free, stays = Orphans
	enum class Role : unsigned char { None, Stays, Out, Comes, Worn };
	auto InBox(const Spot& spot) const -> int;                                                   // 0, 1 = a box that is handled, else -1
	auto CanUse(const Spot& spot) const -> bool;
	void Look(const std::vector<Item>& items);                                                   // owner_
	void Judge(const std::vector<Item>& items, bool homelessStay, const Cells& cells);           // blocked and fixed_
	auto Twin(const std::vector<Item>& items, int item, const Spot& to, bool onlyFixed) const -> bool;
	auto Keeps(const std::vector<Item>& items, const Want& want, bool sure) const -> bool;       // this one works on the page and must not leave it: the build's own of its kind is not there
	auto Orphans(const std::vector<Item>& before, const Want& want) const -> bool;              // it left the page, and none of its kind works at the end
	auto Lift(std::size_t first, std::vector<Item>& items, Cells& cells, std::vector<Move>& moves) -> bool;
	auto Aside(std::vector<Item>& items, Cells& cells, std::vector<Move>& moves, bool strong) -> bool;   // one charm to any free place in its box, it goes home later
	void Do(int item, const Spot& to, std::vector<Item>& items, Cells& cells, std::vector<Move>& moves);
	template <typename F> void Covering(const Want& want, const Item& item, F use) const;        // every item on the place it wants, itself too

	const State&                                       now_;
	const SavedCharms&                                 saved_;
	std::array<bool, 2>                                handled_ {};
	std::array<Grid, 2>                                box_ {};
	std::vector<Grid>                                  stash_;
	Cells                                              base_ {{}, {}};
	std::vector<std::size_t>                           charms_;    // which of the items are charms
	std::vector<Want>                                  wants_;     // one for each of the build's list
	std::vector<Role>                                  role_;      // of each item
	std::vector<bool>                                  fixed_;     // it stays where it is for good
	std::array<std::array<int, MostSide * MostSide>, 2> owner_ {};  // whose cell is it, -1 = free
	std::vector<Item>                                  end_;       // the items after the switch, in thought
	std::vector<int>                                   lifted_;    // these wait in the stash or beside their place
	// Two full boxes with everything somewhere else and no room in the stash: nearly every knot is tried in vain, and that took seconds. So one try of the plan
	// lifts only so many charms. A number and no clock, because the same character must always get the same plan.
	static constexpr int                               MostLifts = 150;
	int                                                lifts_ = 0;
	std::size_t                                        next_ = 0;  // Untangle begins with this one of wants_: those before it were in vain a moment ago
};

// The sizes of the two boxes that can be read now, 0 = can not.
void BoxesNow(const State& now, std::array<int, 2>& width, std::array<int, 2>& height);
// What Save keeps: all charms of the boxes that can be read now, and what else lies in the inventory.
auto CharmsNow(const State& now, bool ignore) -> SavedCharms;
// For the chat: "3 charms came back", "" = none did; and what stands in front of which names when something is missing.
auto CharmsDone(const CharmPlan& plan) -> std::string;
// Two of a kind were saved, one is lost and the other one is carried: that one is where it works, only the lost one is worth a line. So it is Left here, not Twin
auto CharmsShown(const SavedCharms& saved, const CharmPlan& plan) -> std::vector<CharmIs>;
auto CharmsNotDone(const SavedCharms& saved, const CharmPlan& plan) -> std::vector<std::pair<std::string, std::vector<std::string>>>;
auto Charms(int count) -> std::string;   // "1 charm", "2 charms"

}  // namespace Armory
