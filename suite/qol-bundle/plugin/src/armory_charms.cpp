// Skorbis QoL Bundle - Armory: the charms of a build (see armory_charms.h). No SDK in here.

#include "armory_charms.h"

namespace Armory {

namespace {

constexpr std::uint32_t Unique = 7;   // D2RL::Items::Quality; armory.cpp compares it

auto WhereOf(Bag bag) -> Where { return bag == Bag::Page ? Where::Page : Where::Inventory; }
auto InventoryGrid(const State& now) -> Grid {
	for (const auto& grid : now.grids) if (grid.where == Where::Inventory) return grid;
	return {Where::Inventory, 0, 0, 0};
}
auto Usable(const Grid& grid) -> bool { return grid.width > 0 && grid.height > 0 && grid.width <= MostSide && grid.height <= MostSide; }
auto Overlap(const Spot& a, const Spot& b, int w, int h) -> bool { return a.where == b.where && a.page == b.page && a.x < b.x + w && b.x < a.x + w && a.y < b.y + h && b.y < a.y + h; }

}  // namespace

CharmMover::CharmMover(const State& now, const Build& build, const std::array<int, BodyLast + 1>& gear, const std::vector<Item>& rest) : now_(now), saved_(build.charms), end_(now.items) {
	for (std::size_t i = 0; i < now.items.size(); ++i) if (now.items[i].charm) charms_.push_back(i);
	box_     = {InventoryGrid(now), now.pageThere ? now.page : Grid {Where::Page, 0, 0, 0}};
	for (const auto& grid : now.grids) if (grid.where == Where::Personal || grid.where == Where::Shared) stash_.push_back(grid);
	for (std::size_t b = 0; b < 2; ++b) handled_[b] = saved_.known && saved_.width[b] > 0 && Usable(box_[b]) && !(b == 0 && saved_.ignore);
	base_ = Cells(Grids(), rest);
	role_.assign(now.items.size(), Role::None);
	fixed_.assign(now.items.size(), false);
	wants_.resize(saved_.list.size());
	for (const int i : gear) if (i >= 0) role_[static_cast<std::size_t>(i)] = Role::Worn;
	if (!saved_.known) return;

	// Which item is which saved charm: first those that lie right already, so two alike never change places for nothing, then those in the right box. The
	// charms of a box that is left alone come last: they only say "this one belongs to the build". Of two alike the one in the other box goes before the one in
	// the stash: it would have to leave its box, and the next look would choose the other way round.
	const auto handled = [&](const SavedCharm& c) { return handled_[static_cast<std::size_t>(c.bag)]; };
	for (const bool theirs : {true, false}) for (int near = 0; near < 3; ++near) for (std::size_t w = 0; w < wants_.size(); ++w) {
		const SavedCharm& c = saved_.list[w];
		if (handled(c) != theirs || wants_[w].item >= 0) continue;
		wants_[w].to = {WhereOf(c.bag), 0, c.x, c.y};
		int best = -1, bestRank = 99;
		for (std::size_t i = 0; i < now.items.size(); ++i) {
			const Item& item = now.items[i];
			if (!item.charm || role_[i] != Role::None || item.spot.where == Where::Body || item.spot.where == Where::Else || !SameItem(item.key, c.item.key)) continue;
			if (near == 0 ? item.spot != wants_[w].to : near == 1 && item.spot.where != wants_[w].to.where) continue;
			const int rank = !CanUse(item.spot) ? 50 : InBox(item.spot) >= 0 ? 0 : static_cast<int>(item.spot.where);
			if (rank < bestRank) { best = static_cast<int>(i); bestRank = rank; }
		}
		if (best < 0) continue;
		wants_[w].item = best;
		role_[static_cast<std::size_t>(best)] = theirs && bestRank < 50 ? Role::Comes : Role::Stays;
	}
	for (std::size_t i = 0; i < now.items.size(); ++i) if (role_[i] == Role::None) role_[i] = now.items[i].charm && InBox(now.items[i].spot) >= 0 ? Role::Out : Role::Stays;
	if (!Any()) return;

	// The end of it, in thought: the gear is worn already.
	std::vector<Item> items = now.items;
	for (int body = BodyFirst; body <= BodyLast; ++body) if (const int i = gear[static_cast<std::size_t>(body)]; i >= 0) items[static_cast<std::size_t>(i)].spot = {Where::Body, 0, body, 0};
	for (bool again = true; again;) {
		Begin();
		end_ = items;
		Cells             cells = Taken(end_);
		std::vector<Move> moves;
		for (int guard = 0; guard < 1000; ++guard) {
			const std::size_t before = moves.size();
			Go(end_, cells, moves);
			if (moves.size() == before && !Untangle(end_, cells, moves)) break;
		}
		again = false;
		for (auto& want : wants_) if (!want.stays && Orphans(now.items, want)) want.stays = again = true;   // one more round for each, so it ends
	}
	for (std::size_t i = 0; i < end_.size(); ++i) if (role_[i] == Role::Out) end_[i].spot = {};   // also when there is no room for it: that is a reason of its own
}

auto CharmMover::Grids() const -> std::vector<Grid> {
	auto grids = now_.grids;
	if (Usable(box_[1])) grids.push_back(box_[1]);
	return grids;
}

auto CharmMover::InBox(const Spot& spot) const -> int {
	const int box = spot.where == Where::Inventory ? 0 : spot.where == Where::Page ? 1 : -1;
	return box >= 0 && handled_[static_cast<std::size_t>(box)] ? box : -1;
}
auto CharmMover::CanUse(const Spot& spot) const -> bool { return spot.where == Where::Personal || spot.where == Where::Shared || spot.where == Where::Cube || InBox(spot) >= 0; }

// ---- strength ------------------------------------------------------------------------------------------------------------------------------

// What is really there beside points and worn gear can be less than the charms say: then the same is missing afterwards too.
auto CharmMover::Now(const std::vector<Item>& items) const -> Gives {
	Gives change;
	for (const std::size_t i : charms_) {   // asked for every piece that could go on: the other items are not looked at
		const Item& item = items[i];
		const auto works = [&](const Spot& spot) {
			return item.identified && item.needLevel <= static_cast<int>(now_.level) && ((spot.where == Where::Inventory && now_.inventoryCounts) || (spot.where == Where::Page && now_.pageCounts));
		};
		const Spot& before = now_.items[i].spot;
		const bool  had = works(before), has = works(item.spot) && (now_.countsKnown || (had && before.where == item.spot.where));
		if (had == has) continue;
		change.strength += has ? item.givesStrength : -item.givesStrength;
		change.dexterity += has ? item.givesDexterity : -item.givesDexterity;
	}
	if (change.strength == 0 && change.dexterity == 0) return {now_.charmStrength, now_.charmDexterity};
	return {(std::max)(0, now_.charmStrength + change.strength), (std::max)(0, now_.charmDexterity + change.dexterity)};
}
auto CharmMover::AtTheEnd() -> Gives { return Now(end_); }

// ---- where things stand ------------------------------------------------------------------------------------------------------------------------

void CharmMover::Look(const std::vector<Item>& items) {
	for (auto& box : owner_) box.fill(-1);
	for (std::size_t i = 0; i < items.size(); ++i) {
		const int box = InBox(items[i].spot);
		if (box < 0) continue;
		const Spot& at = items[i].spot;
		for (int y = (std::max)(0, at.y); y < (std::min)(MostSide, at.y + items[i].height); ++y)
			for (int x = (std::max)(0, at.x); x < (std::min)(MostSide, at.x + items[i].width); ++x) owner_[static_cast<std::size_t>(box)][static_cast<std::size_t>(y * MostSide + x)] = static_cast<int>(i);
	}
}
template <typename F> void CharmMover::Covering(const Want& want, const Item& item, F use) const {
	const auto& box = owner_[want.to.where == Where::Page ? 1 : 0];
	for (int y = want.to.y; y < want.to.y + item.height; ++y) for (int x = want.to.x; x < want.to.x + item.width; ++x)
		if (const int who = x < MostSide && y < MostSide ? box[static_cast<std::size_t>(y * MostSide + x)] : -1; who >= 0) use(who);
}

// Would there be two of a kind? The page takes one of each unique charm, and of some the game lets a character carry only one: a second one can be deleted when
// the character is loaded. D2RLoader asks only the places whose charms work: where they work only on the page, the inventory has no limit. onlyFixed = counts only those that stay there.
auto CharmMover::Twin(const std::vector<Item>& items, int item, const Spot& to, bool onlyFixed) const -> bool {
	const Item& me = items[static_cast<std::size_t>(item)];
	if (me.key.quality != Unique) return false;
	for (std::size_t i = 0; i < items.size(); ++i) {
		const Item& other = items[i];
		if (static_cast<int>(i) == item || other.key.quality != Unique || (onlyFixed && !fixed_[i] && role_[i] != Role::Stays)) continue;
		if (now_.oneOfEach && other.charm && to.where == Where::Page && other.spot.where == Where::Page && other.key.record == me.key.record) return true;
		const auto carried = [&](const Spot& spot) { return (spot.where == Where::Inventory && now_.inventoryCounts) || spot.where == Where::Page || spot.where == Where::Cube || spot.where == Where::Body; };
		if (me.carry != 0 && other.carry == me.carry && carried(to) && carried(other.spot)) return true;
	}
	return false;
}

// Two of a kind in the build, one on the page and one in the inventory, where it does nothing. The one that is on the page now goes to the inventory only when
// the other one comes: else she would have none that works. sure = the other one is there; not sure = it still can come.
auto CharmMover::Keeps(const std::vector<Item>& items, const Want& want, bool sure) const -> bool {
	if (want.item < 0 || want.to.where != Where::Inventory || !now_.pageCounts || now_.inventoryCounts) return false;
	const Item& me = items[static_cast<std::size_t>(want.item)];
	if (me.key.quality != Unique || me.spot.where != Where::Page) return false;
	if (want.stays) return true;
	bool heir = false;
	for (std::size_t w = 0; w < wants_.size(); ++w) {
		const Want&    other = wants_[w];
		const ItemKey& key   = saved_.list[w].item.key;
		if (saved_.list[w].bag != Bag::Page || key.quality != Unique || key.record != me.key.record) continue;
		heir = true;
		if (other.item >= 0 && (items[static_cast<std::size_t>(other.item)].spot.where == Where::Page || (!sure && role_[static_cast<std::size_t>(other.item)] == Role::Comes && !other.blocked))) return false;
	}
	return heir;
}

// In thought it went from the page to the inventory because the other one could still come, and at the end that one did not: nobody could know before. Then it stays.
auto CharmMover::Orphans(const std::vector<Item>& before, const Want& want) const -> bool {
	if (want.item < 0 || !now_.pageCounts || now_.inventoryCounts || end_[static_cast<std::size_t>(want.item)].spot.where != Where::Inventory) return false;
	const Item& was = before[static_cast<std::size_t>(want.item)];
	const auto  alike = [&](const ItemKey& key) { return key.quality == Unique && key.record == was.key.record; };
	return was.key.quality == Unique && was.spot.where == Where::Page
		&& std::any_of(saved_.list.begin(), saved_.list.end(), [&](const SavedCharm& c) { return c.bag == Bag::Page && alike(c.item.key); })
		&& std::none_of(end_.begin(), end_.end(), [&](const Item& o) { return o.spot.where == Where::Page && alike(o.key); });
}

void CharmMover::Judge(const std::vector<Item>& items, bool homelessStay, const Cells& cells) {
	Look(items);
	for (std::size_t i = 0; i < items.size(); ++i) fixed_[i] = role_[i] == Role::Stays;
	for (auto& want : wants_) {
		want.blocked = false;
		if (want.item >= 0 && role_[static_cast<std::size_t>(want.item)] == Role::Comes && items[static_cast<std::size_t>(want.item)].spot == want.to) fixed_[static_cast<std::size_t>(want.item)] = true;
	}
	for (bool more = true; more;) {
		more = false;
		for (auto& want : wants_) {
			if (want.item < 0 || role_[static_cast<std::size_t>(want.item)] != Role::Comes || fixed_[static_cast<std::size_t>(want.item)]) continue;
			const Item& item = items[static_cast<std::size_t>(want.item)];
			if (!want.blocked) {
				const Grid& box = box_[want.to.where == Where::Page ? 1 : 0];
				bool        no  = want.to.x + item.width > box.width || want.to.y + item.height > box.height || Twin(items, want.item, want.to, true) || Keeps(items, want, false);
				Covering(want, item, [&](int who) { no = no || (who != want.item && fixed_[static_cast<std::size_t>(who)]); });
				if (!no) continue;
				want.blocked = more = true;
			}
			// in its box: it stays where it is there. Not in its box, but in the other one: that too, when there is no other place for it
			Spot spot;
			if (item.spot.where == want.to.where || Keeps(items, want, false) || (homelessStay && InBox(item.spot) >= 0 && !cells.Room({box_[want.to.where == Where::Page ? 1 : 0]}, item.width, item.height, spot)))
				fixed_[static_cast<std::size_t>(want.item)] = more = true;
		}
	}
}

void CharmMover::Do(int item, const Spot& to, std::vector<Item>& items, Cells& cells, std::vector<Move>& moves) {
	Item& it = items[static_cast<std::size_t>(item)];
	moves.push_back({it.id, it.spot, to});
	cells.Set(it.spot, it.width, it.height, false);
	cells.Set(to, it.width, it.height, true);
	it.spot = to;
}

void CharmMover::Hold(const std::vector<Item>& items, Cells& cells) {
	if (!Any()) return;
	Judge(items, false, cells);
	for (const auto& want : wants_) if (want.item >= 0 && role_[static_cast<std::size_t>(want.item)] == Role::Comes && !fixed_[static_cast<std::size_t>(want.item)] && !want.blocked)
		cells.Hold(want.to, items[static_cast<std::size_t>(want.item)].width, items[static_cast<std::size_t>(want.item)].height);
}

// ---- moving -------------------------------------------------------------------------------------------------------------------------------------

void CharmMover::Go(std::vector<Item>& items, Cells& cells, std::vector<Move>& moves) {
	if (!Any()) return;
	const auto at = [&](int i) -> Item& { return items[static_cast<std::size_t>(i)]; };
	bool more = true;
	for (int guard = 0; more && guard < 1000; ++guard) {   // the plan is made on the game's own thread: it must always end
		more = false;
		cells.HoldNothing();
		Judge(items, false, cells);
		// home: the places that are free
		for (const auto& want : wants_) {
			if (want.item < 0 || role_[static_cast<std::size_t>(want.item)] != Role::Comes || fixed_[static_cast<std::size_t>(want.item)] || want.blocked) continue;
			// (a place that is half its own is not free: whether the game takes such a move is not known, so it goes by the stash, see Untangle)
			if (!cells.Fits(want.to, at(want.item).width, at(want.item).height) || Twin(items, want.item, want.to, false)) continue;
			Do(want.item, want.to, items, cells, moves);
			std::erase(lifted_, want.item);
			more = true;
		}
		// out, the large ones first
		for (int size = Full(items).empty() ? 0 : 24; size > 0; --size) for (std::size_t i = 0; i < items.size(); ++i) {
			Spot spot;
			if (role_[i] != Role::Out || InBox(items[i].spot) < 0 || items[i].width * items[i].height != size || !cells.Room(stash_, items[i].width, items[i].height, spot)) continue;
			Do(static_cast<int>(i), spot, items, cells, moves);
			more = true;
		}
		if (more) continue;
		// its own place is taken for good: the first free one in the same box, but none that another charm still needs
		Hold(items, cells);
		for (const auto& want : wants_) {
			Spot spot;
			if (want.item < 0 || role_[static_cast<std::size_t>(want.item)] != Role::Comes || !want.blocked || at(want.item).spot.where == want.to.where || Keeps(items, want, false) || Twin(items, want.item, want.to, false)
				|| !cells.Room({box_[want.to.where == Where::Page ? 1 : 0]}, at(want.item).width, at(want.item).height, spot)) continue;
			Do(want.item, spot, items, cells, moves);
			std::erase(lifted_, want.item);
			more = true;
		}
		cells.HoldNothing();
	}
}

// One charm off the place that want number "first" (or a later one) waits for: into the stash, else beside it. It goes home later.
auto CharmMover::Lift(std::size_t first, std::vector<Item>& items, Cells& cells, std::vector<Move>& moves) -> bool {
	Judge(items, true, cells);
	const auto waits = [&](const Want& want) { return want.item >= 0 && role_[static_cast<std::size_t>(want.item)] == Role::Comes && !fixed_[static_cast<std::size_t>(want.item)] && !want.blocked; };
	cells.HoldNothing();
	for (const auto& want : wants_) if (waits(want)) cells.Hold(want.to, items[static_cast<std::size_t>(want.item)].width, items[static_cast<std::size_t>(want.item)].height);
	int  who = -1;
	Spot spot;
	for (std::size_t w = first; w < wants_.size() && who < 0; ++w) {
		if (!waits(wants_[w])) continue;
		Covering(wants_[w], items[static_cast<std::size_t>(wants_[w].item)], [&](int one) { who = one; });
		if (who < 0) continue;
		const Item& item = items[static_cast<std::size_t>(who)];
		if (role_[static_cast<std::size_t>(who)] != Role::Comes || (!cells.Room(stash_, item.width, item.height, spot) && !cells.Room({box_[item.spot.where == Where::Page ? 1 : 0]}, item.width, item.height, spot))) who = -1;
	}
	cells.HoldNothing();
	if (who < 0) return false;
	Do(who, spot, items, cells, moves);
	lifted_.push_back(who);
	return true;
}

// Nothing goes on, but charms still wait: they stand in each other's way. Lifts one after the other, and it only counts when all of them come home.
auto CharmMover::Untangle(std::vector<Item>& items, Cells& cells, std::vector<Move>& moves) -> bool {
	if (!Any()) return false;
	if (!Full(items).empty()) return Aside(items, cells, moves, false);   // no room in the stash: a charm of the build that lies there goes on first
	const std::size_t before = moves.size();
	for (std::size_t n = 0; n < wants_.size() && lifts_ < MostLifts; ++n) {
		const std::size_t first = (next_ + n) % wants_.size();
		const auto&       want  = wants_[first];
		if (want.item < 0 || role_[static_cast<std::size_t>(want.item)] != Role::Comes || items[static_cast<std::size_t>(want.item)].spot == want.to) continue;
		lifted_.clear();
		for (int guard = 0; lifts_ < MostLifts && Lift(guard == 0 ? first : 0, items, cells, moves); ++guard) {
			++lifts_;
			Go(items, cells, moves);
			if (lifted_.empty()) { next_ = first; return true; }
		}
		while (moves.size() > before) {   // no: all of it back, in thought
			const Move last = moves.back();
			const auto who  = std::find_if(items.begin(), items.end(), [&](const Item& item) { return item.id == last.item; });
			Do(static_cast<int>(who - items.begin()), last.from, items, cells, moves);
			moves.resize(moves.size() - 2);
		}
	}
	lifted_.clear();
	// they stay as they are: then the cells that were kept free for them are free for a charm without a place
	Judge(items, true, cells);
	for (const auto& want : wants_) {
		Spot spot;
		if (want.item < 0 || role_[static_cast<std::size_t>(want.item)] != Role::Comes) continue;
		const Item& item = items[static_cast<std::size_t>(want.item)];
		if (item.spot.where == want.to.where || Keeps(items, want, true) || Twin(items, want.item, want.to, false) || !cells.Room({box_[want.to.where == Where::Page ? 1 : 0]}, item.width, item.height, spot)) continue;
		Do(want.item, spot, items, cells, moves);
		return true;
	}
	return false;
}

auto CharmMover::Hurry(std::vector<Item>& items, Cells& cells, std::vector<Move>& moves) -> bool {
	return Any() && (Aside(items, cells, moves, true) || (!Full(items).empty() && Aside(items, cells, moves, false)));
}
auto CharmMover::Aside(std::vector<Item>& items, Cells& cells, std::vector<Move>& moves, bool strong) -> bool {
	Hold(items, cells);
	bool done = false;
	for (const auto& want : wants_) {
		Spot spot;
		if (done || want.item < 0 || role_[static_cast<std::size_t>(want.item)] != Role::Comes) continue;
		const Item& item = items[static_cast<std::size_t>(want.item)];
		if (strong ? item.givesStrength <= 0 && item.givesDexterity <= 0 : item.spot.where != Where::Personal && item.spot.where != Where::Shared) continue;
		if (item.spot.where == want.to.where || Keeps(items, want, true) || Twin(items, want.item, want.to, false)
			|| !cells.Room({box_[want.to.where == Where::Page ? 1 : 0]}, item.width, item.height, spot)) continue;
		Do(want.item, spot, items, cells, moves);
		done = true;
	}
	cells.HoldNothing();
	return done;
}

auto CharmMover::GearAside(std::vector<Item>& items, Cells& cells, std::vector<Move>& moves) -> bool {
	if (!Any()) return false;
	Judge(items, false, cells);
	for (const auto& want : wants_) {
		if (want.item < 0 || role_[static_cast<std::size_t>(want.item)] != Role::Comes || want.blocked || items[static_cast<std::size_t>(want.item)].spot == want.to) continue;
		int  who = -1;
		Spot spot;
		Covering(want, items[static_cast<std::size_t>(want.item)], [&](int one) { if (role_[static_cast<std::size_t>(one)] == Role::Worn) who = one; });
		if (who < 0 || !cells.Room(stash_, items[static_cast<std::size_t>(who)].width, items[static_cast<std::size_t>(who)].height, spot)) continue;
		Do(who, spot, items, cells, moves);
		return true;
	}
	return false;
}

auto CharmMover::Full(const std::vector<Item>& items) const -> std::string {
	for (std::size_t i = 0; i < items.size(); ++i) if (role_[i] == Role::Out && InBox(items[i].spot) >= 0) return items[i].name.empty() ? "a charm" : items[i].name;
	return "";
}

// ---- what comes of it ----------------------------------------------------------------------------------------------------------------------------

void CharmMover::Result(const State& now, Plan& plan) const {
	CharmPlan& out = plan.charms;
	out = {};
	if (!saved_.known) return;
	auto items = end_;   // the end in thought, or that of the moves
	if (plan.Ok()) {
		std::map<std::uint64_t, Spot> goal;
		for (const auto& move : plan.moves) goal[move.item] = move.to;
		for (std::size_t i = 0; i < items.size(); ++i) {
			const auto it = goal.find(items[i].id);
			items[i].spot = it != goal.end() ? it->second : now.items[i].spot;
		}
	}
	for (std::size_t w = 0; w < wants_.size(); ++w) {
		const Want& want = wants_[w];
		FoundCharm  found {want.item, CharmIs::Left};
		const Where place = want.item >= 0 ? now.items[static_cast<std::size_t>(want.item)].spot.where : Where::Else;
		out.carried.push_back(place == Where::Page || place == Where::Inventory);
		if (handled_[static_cast<std::size_t>(saved_.list[w].bag)]) {
			if (want.item < 0) found.is = CharmIs::Missing;
			else if (role_[static_cast<std::size_t>(want.item)] == Role::Comes) {
				const Spot &from = now.items[static_cast<std::size_t>(want.item)].spot, &to = items[static_cast<std::size_t>(want.item)].spot;
				found.is = to.where != want.to.where ? (Twin(items, want.item, want.to, false) || Keeps(items, want, true) ? CharmIs::Twin : CharmIs::NoRoom) : from.where != to.where ? CharmIs::Comes : from == to ? CharmIs::Right : CharmIs::Shifts;
			}
		}
		out.comes += found.is == CharmIs::Comes;
		out.shifts += found.is == CharmIs::Shifts;
		out.missing += found.is == CharmIs::Missing;
		out.noRoom += found.is == CharmIs::NoRoom;
		out.twins += found.is == CharmIs::Twin;
		out.found.push_back(found);
	}
	for (std::size_t i = 0; i < role_.size(); ++i) if (role_[i] == Role::Out) out.out.push_back(static_cast<int>(i));
}

void BoxesNow(const State& now, std::array<int, 2>& width, std::array<int, 2>& height) {
	const std::array<Grid, 2> box {InventoryGrid(now), now.pageThere ? now.page : Grid {}};
	for (std::size_t b = 0; b < 2; ++b) {
		width[b]  = Usable(box[b]) ? box[b].width : 0;
		height[b] = Usable(box[b]) ? box[b].height : 0;
	}
}

auto CharmsNow(const State& now, bool ignore) -> SavedCharms {
	SavedCharms out;
	out.known  = true;
	out.ignore = ignore;
	BoxesNow(now, out.width, out.height);
	constexpr std::size_t MostName = 40;   // bytes. 180 charms must fit into the 64 KiB one value may have
	for (const auto& item : now.items) {
		const std::size_t b = item.spot.where == Where::Page ? 1 : 0;
		if ((item.spot.where != Where::Inventory && item.spot.where != Where::Page) || out.width[b] == 0 || (b == 1 && !item.charm)) continue;
		SavedCharm one {b == 1 ? Bag::Page : Bag::Inventory, item.spot.x, item.spot.y, {0, item.key, item.name, item.graphic, item.width, item.height}};
		if (!item.charm) { one.item.name.clear(); out.others.push_back(std::move(one)); continue; }
		auto& name = one.item.name;
		if (name.size() > MostName) {
			name.resize(MostName);
			while (!name.empty() && (static_cast<unsigned char>(name.back()) & 0xC0) == 0x80) name.pop_back();   // no half letters
			if (!name.empty() && static_cast<unsigned char>(name.back()) >= 0xC0) name.pop_back();
		}
		out.list.push_back(std::move(one));
	}
	return out;
}

auto Charms(int count) -> std::string { return std::to_string(count) + (count == 1 ? " charm" : " charms"); }
auto CharmsDone(const CharmPlan& plan) -> std::string {
	return plan.comes > 0 ? Charms(plan.comes) + " came back" : plan.shifts > 0 ? "charms at their saved places" : "";
}
auto CharmsShown(const SavedCharms& saved, const CharmPlan& plan) -> std::vector<CharmIs> {
	const std::size_t    count = (std::min)({saved.list.size(), plan.found.size(), plan.carried.size()});
	std::vector<CharmIs> out;
	for (std::size_t i = 0; i < count; ++i) out.push_back(plan.found[i].is);
	for (std::size_t lost = 0; lost < count; ++lost) {
		if (plan.found[lost].is != CharmIs::Missing) continue;
		const auto& b = saved.list[lost].item.key;
		for (std::size_t i = 0; i < count; ++i) {
			const auto& a = saved.list[i].item.key;
			if (out[i] != CharmIs::Twin || !plan.carried[i] || a.code != b.code || a.quality != b.quality || a.record != b.record) continue;   // not carried: it lies in the stash and does not come back, and that is said
			out[i] = CharmIs::Left;
			break;
		}
	}
	return out;
}
auto CharmsNotDone(const SavedCharms& saved, const CharmPlan& plan) -> std::vector<std::pair<std::string, std::vector<std::string>>> {
	std::vector<std::pair<std::string, std::vector<std::string>>> out;
	const std::pair<CharmIs, const char*> kinds[] = {{CharmIs::Missing, "Charms not found: "}, {CharmIs::NoRoom, "No room, so they stay where they are: "}, {CharmIs::Twin, "You already carry one of these, so yours stays where it is: "}};
	const auto shown = CharmsShown(saved, plan);
	for (const auto& [kind, text] : kinds) {
		std::vector<std::string> names;
		for (std::size_t i = 0; i < shown.size(); ++i) if (shown[i] == kind) names.push_back(saved.list[i].item.name.empty() ? "a charm" : saved.list[i].item.name);
		if (!names.empty()) out.emplace_back(text, std::move(names));
	}
	return out;
}

}  // namespace Armory
