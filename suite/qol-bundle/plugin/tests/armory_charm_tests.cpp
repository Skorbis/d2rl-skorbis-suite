// Offline tests of the charms in armory_charms.cpp, in the same program as armory_tests.cpp. The pretend world here knows the rules of the two boxes for
// charms: only charms on the page, only one of each unique one there, only one of some in all that the character carries, one item for each cell. It is
// stricter than the game may be: it also refuses a move onto the item's own cells. And at the end it looks at every item, not at the plan. A step can also
// fail in the middle: then its item lies anywhere or is gone, and what the step answers is worth nothing.
#include "../src/armory_charms.h"
#include "../src/armory_loader.h"
#include "../src/armory_view.h"
#include "armory_game.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <random>
#include <set>

using namespace Armory;

namespace {

int Failed = 0, Checked = 0;
#define CHECK(what) do { ++Checked; if (!(what)) { ++Failed; std::printf("FAILED charms line %d: %s\n", __LINE__, #what); } } while (false)

constexpr std::uint32_t Unique = 7, Magic = 4;

// Where the limit "only one of these" holds: the loader asks only the places whose charms work, so the inventory is free when only the Charm Inventory does (seen in the game: one in
// each, saved and loaded, both are there). The cube is not known: it counts.
auto IsCarried(const State& st, const Spot& s) -> bool { return (s.where == Where::Inventory && st.inventoryCounts) || s.where == Where::Page || s.where == Where::Cube || s.where == Where::Body; }
auto Overlap(const Spot& a, int aw, int ah, const Spot& b, int bw, int bh) -> bool {
	return a.where == b.where && a.page == b.page && a.x < b.x + bw && b.x < a.x + aw && a.y < b.y + bh && b.y < a.y + ah;
}

struct World final : Hands {
	State s;
	Grid  cube {Where::Cube, 0, 3, 4};
	int   lack = 0;                                // the charms promise so much strength more than there is
	int   failAt = -1, failFor = 1, calls = 0;
	bool  lies = false, whole = true, paid = false;
	bool  unsure = false;                          // the "no" of a refused step is not a sure one
	std::mt19937* chaos = nullptr;                 // a refused step is "applied, not restored"
	bool  loses = false, doubles = false;          // its item can be gone, there can be one more afterwards
	std::vector<std::uint64_t> gone;               // these
	std::set<std::uint64_t>    nowhere;            // still in the list, but in no place
	int   steps = 0, after = 0, looks = 0;         // after = steps taken after something was gone
	std::vector<Item> vault;                       // old gear that is in there. What comes out again is a new item for the game
	std::map<std::uint64_t, Item>          first;  // as it was before the first step
	std::map<std::uint64_t, std::uint64_t> again;  // the new number -> the one from before
	int   vaultSteps = 0, vaultBad = 0;            // bad = one of so many answers of the vault is odd
	bool  ghosts = false;                          // what the vault destroyed is still in the list, in no place
	std::vector<Seen> ghost;
	std::mt19937 dice {1};
	bool  spoils = false;                          // now and then a rune is missing in what comes back out of the vault ...
	int   spoiled = 0;                             // ... and that was so
	Pretend::Idle idle;                            // back out of the vault and worn, but it does not count yet
	std::vector<std::string>   notes;
	std::string why;                               // the last refusal
	std::uint64_t stubborn = 0;                    // this piece is never taken onto the body

	static auto Works(const State& st, const Item& i, const Spot& at) -> bool {
		return i.charm && i.identified && i.needLevel <= static_cast<int>(st.level) && ((at.where == Where::Inventory && st.inventoryCounts) || (at.where == Where::Page && st.pageCounts));
	}
	static auto Promise(const State& st) -> int { int sum = 0; for (const auto& i : st.items) if (Works(st, i, i.spot)) sum += i.givesStrength; return sum; }
	auto FromCharms(const State& st) const -> Pretend::Sum { return {(std::max)(0, Promise(st) - lack), 0}; }
	void Start(const State& from) {
		s = from;
		lack = Promise(s) - s.charmStrength;
		calls = 0; paid = false;
		for (const auto& i : s.items) first[i.id] = i;
	}
	auto Refuse() -> bool { const int n = calls++; return failAt >= 0 && n >= failAt && n < failAt + failFor; }
	auto Box(const State& st, const Spot& at) const -> Grid {
		if (at.where == Where::Cube) return cube;
		if (at.where == Where::Page) return st.pageThere ? st.page : Grid {Where::Page, 0, 0, 0};
		for (const auto& g : st.grids) if (g.where == at.where && g.page == at.page) return g;
		return {at.where, at.page, 0, 0};
	}
	auto May(const State& st, const Item& item, const Spot& to) const -> const char* {   // nullptr = yes
		if (to.where == Where::Body) {
			if (item.id == stubborn) return "stubborn";
			if (item.spot.where == Where::Body && item.red) return "still marked";
			for (const auto& o : st.items) if (o.id != item.id && o.spot.where == Where::Body && o.spot.x == to.x) return "something is worn there";
			return Pretend::Meets(st, item, Pretend::Strong(st, FromCharms(st), item.id)) ? nullptr : "too weak";
		}
		const Grid g = Box(st, to);
		if (to.x < 0 || to.y < 0 || to.x + item.width > g.width || to.y + item.height > g.height) return "outside";
		if (to.where == Where::Page && !item.charm) return "no charm";
		if (Overlap(item.spot, item.width, item.height, to, item.width, item.height)) return "onto itself";
		for (const auto& o : st.items) {
			if (o.id == item.id) continue;
			if (o.spot.where != Where::Body && Overlap(o.spot, o.width, o.height, to, item.width, item.height)) return "taken";
			if (item.key.quality != Unique || o.key.quality != Unique) continue;
			if (st.oneOfEach && to.where == Where::Page && o.spot.where == Where::Page && o.key.record == item.key.record) return "one of each";
			if (item.carry != 0 && item.carry == o.carry && IsCarried(st, to) && IsCarried(st, o.spot)) return "carries one";
		}
		return nullptr;
	}
	void Chaos(const std::vector<Move>& moves, Token token) {   // what the loader calls "could not restore every moved item"
		const auto roll = [&](unsigned n) { return (*chaos)() % n; };
		for (const auto& m : moves) {
			const auto it = std::find_if(s.items.begin(), s.items.end(), [&](const Item& i) { return i.id == m.item; });
			if (it == s.items.end()) continue;
			if (doubles) { Item more = *it; more.id += 500000000; more.spot = m.to; s.items.push_back(more); return; }
			if (const auto what = roll(loses ? 4 : 2); what == 1) it->spot = m.to;
			else if (what >= 2) {
				gone.push_back(m.item);
				if (what == 2) s.items.erase(it); else { nowhere.insert(m.item); it->spot = {}; }
			}
		}
		if (token == Token::None || roll(2) == 0) return;
		paid = true;
		--s.materials;
	}
	auto MoveAll(const std::vector<Move>& moves, Token token, std::uint64_t) -> Answer override {
		++steps;
		if (!gone.empty() || spoiled > 0) ++after;
		if (moves.size() > 1) for (const auto& m : moves) CHECK(m.from.where != Where::Page && m.to.where != Where::Page && (m.from.where == Where::Body || m.to.where == Where::Body));   // a charm is always alone
		CHECK(token == Token::None || moves.empty());   // and so is the token
		const bool no = Refuse();
		if (no && chaos != nullptr) { Chaos(moves, token); const auto say = static_cast<Answer>((*chaos)() % 3); return say == Answer::Done && token != Token::None && !paid ? Answer::NotSure : say; }
		if (no && !lies) return unsure ? Answer::NotSure : Answer::Refused;
		if (!whole && moves.size() > 1) return Answer::Refused;
		CHECK(std::none_of(s.items.begin(), s.items.end(), [](const Item& i) { return i.spot.where == Where::Else; }) || again.empty());   // the cursor is free
		State next = idle.empty() ? s : Pretend::AsCounted(s, idle);
		std::set<std::uint64_t> seen;
		bool worns = false;
		for (const auto& m : moves) {
			CHECK(seen.insert(m.item).second);
			const auto it = std::find_if(next.items.begin(), next.items.end(), [&](const Item& i) { return i.id == m.item; });
			if (it == next.items.end() || it->spot != m.from) { why = "not there"; return Answer::Refused; }
			if (const char* text = May(next, *it, m.to); text != nullptr) { why = text; return Answer::Refused; }
			it->spot = m.to;
			worns = worns || m.from.where == Where::Body || m.to.where == Where::Body;
			if (m.to.where == Where::Body) it->red = false;
		}
		if (worns) idle.clear();
		else for (auto& i : next.items) if (idle.count(i.id) != 0) i.red = false;
		if (worns) Pretend::LookAgain(next, FromCharms(next));   // the step of a charm alone may do it too, but that is not sure
		if (token == Token::Materials) { if (--next.materials < 0) return Answer::Refused; CHECK(!paid); paid = true; }
		s = next;
		return no ? Answer::NotSure : Answer::Done;
	}
	void LookAgain() { idle.clear(); Pretend::LookAgain(s, FromCharms(s)); }
	auto Odd() -> bool { return vaultBad > 0 && dice() % static_cast<unsigned>(vaultBad) == 0; }
	void Other(std::uint64_t but) {   // something that had nothing to do with it is gone: a charm as well
		if (chaos == nullptr || !loses || s.items.empty() || (*chaos)() % 4 != 0) return;
		const auto it = s.items.begin() + static_cast<std::ptrdiff_t>((*chaos)() % s.items.size());
		if (it->id != but && nowhere.count(it->id) == 0) { gone.push_back(again.count(it->id) != 0 ? again[it->id] : it->id); s.items.erase(it); }
	}
	auto ToVault(std::uint64_t item) -> Answer override {
		++vaultSteps;
		if (!gone.empty() || spoiled > 0) ++after;
		const auto at = [&] { return std::find_if(s.items.begin(), s.items.end(), [&](const Item& i) { return i.id == item; }); };
		CHECK(s.vault && at() != s.items.end() && !at()->charm && at()->spot.where == Where::Body && at()->vaultTakes);
		if (at() == s.items.end()) return Answer::Refused;
		const auto away = [&] {
			if (ghosts) ghost.push_back({at()->id, at()->key.code, at()->key.seed, {}, false});
			vault.push_back(*at());
			s.items.erase(at());
			LookAgain();
		};
		if (!Refuse() && !Odd()) { away(); return Answer::Done; }
		const auto what = dice() % 5;
		if (what == 1) away();                                                        // it is in, and nobody can say so
		if (what == 2) { at()->spot = {}; LookAgain(); }                              // on the cursor
		Other(item);
		return what == 0 ? Answer::Refused : what == 4 ? Answer::Done : Answer::NotSure;   // 3, 4 = it is still worn
	}
	auto FromVault(std::uint64_t item) -> Return override {
		++vaultSteps;
		if (!gone.empty() || spoiled > 0) ++after;
		const Spot home = first.at(item).spot;
		const bool free = std::none_of(s.items.begin(), s.items.end(), [&](const Item& i) { return i.id != item && i.spot == home; });
		if (const auto it = std::find_if(s.items.begin(), s.items.end(), [&](const Item& i) { return i.id == item || (again.count(i.id) != 0 && again[i.id] == item); }); it != s.items.end()) {   // it never left, or it did not get to its place
			if (Odd()) return Return::NotYet;
			if (it->spot == home) return Return::Worn;
			if (!free || !Pretend::LoaderPuts(s, *it, FromCharms(s), idle)) return Return::NotYet;   // still on the cursor
			it->spot = home;
			LookAgain();
			return Return::Worn;
		}
		const auto it = std::find_if(vault.begin(), vault.end(), [&](const Item& i) { return i.id == item; });
		CHECK(it != vault.end());
		if (it == vault.end()) return Return::Never;
		if (!free) return Return::NotYet;
		const bool later = Refuse();
		const auto what  = later || Odd() ? dice() % 3 : 3;
		if (what != 3) Other(item);
		if (what == 0) return later ? Return::NotYet : Return::Never;                                                  // could not be made
		Item back = *it;
		vault.erase(it);
		back.id = item + (1ULL << 50);
		again[back.id] = item;
		if (what == 1) back.spot = {};                                                // made, but not at its place
		s.items.push_back(back);
		if (what != 1) Pretend::MadeAgain(s, back.id, FromCharms(s), dice() % 2 == 0, idle);
		if (what == 3 && spoils && dice() % 4 == 0) { ++spoiled; return Return::Unwhole; }
		return what == 3 ? Return::Worn : what == 1 ? Return::NotYet : Return::Never;                                                             // 2 = worn, and nobody can say so
	}
	auto Look(std::vector<Seen>& items, int& tokens) -> bool override {   // every item, also those of a page that can not be changed
		++looks;
		items.insert(items.end(), ghost.begin(), ghost.end());
		for (const auto& i : s.items) items.push_back({i.id, i.key.code, i.key.seed, i.spot, nowhere.count(i.id) == 0, false, i.red && !i.broken && Pretend::IsOn(s, i)});
		tokens = s.materials;
		return true;
	}
	void Note(const std::string& text) override { notes.push_back(text); }
	auto SetStats(const Points& to, std::int32_t free) -> bool override { if (Refuse()) return false; s.points = to; s.freeStats = free; return true; }
	auto ChangeSkill(std::uint32_t, std::int32_t, bool) -> bool override { return true; }
	auto ReadPoints(Points& p, std::int32_t& a, std::int32_t& b) -> bool override { p = s.points; a = s.freeStats; b = s.freeSkills; return true; }
	void HandsOffSkills() override {}
	void HandsOnSkills(std::int32_t, std::int32_t) override {}
	auto SkillsNow() -> std::set<std::uint32_t> override { return {}; }
	auto SetKeys(const std::vector<KeyChange>&) -> bool override { return true; }
};

std::uint64_t NextId = 1000000;
auto Thing(Spot at, int w, int h) -> Item {
	Item i;
	i.id = NextId++;
	i.key.code = static_cast<std::uint32_t>(i.id * 7); i.key.quality = Magic; i.key.seed = static_cast<std::uint32_t>(i.id * 1000003);
	i.spot = at; i.width = w; i.height = h; i.name = "thing " + std::to_string(i.id);
	return i;
}
auto Charm(Spot at, int h, int gives = 0) -> Item {
	Item i = Thing(at, 1, h);
	i.charm = true;
	i.key.code = 0x20000000U + static_cast<std::uint32_t>(h);
	i.name = "charm " + std::to_string(i.id);
	i.givesStrength = gives;
	i.key.sum = static_cast<std::uint32_t>(gives);   // its rolls: two alike give the same
	return i;
}
auto Only(Item i, std::uint32_t record, std::uint32_t carry = 0) -> Item { i.key.quality = Unique; i.key.record = record; i.carry = carry; return i; }
auto Inv(int x, int y) -> Spot { return {Where::Inventory, 0, x, y}; }
auto Pag(int x, int y) -> Spot { return {Where::Page, 0, x, y}; }
auto Own(int x, int y) -> Spot { return {Where::Personal, 0, x, y}; }
auto Bod(int b) -> Spot { return {Where::Body, 0, b, 0}; }

auto Base(int pageWidth = 10, int pageHeight = 4) -> State {
	State s;
	s.classId = 1; s.level = 90;
	s.points = {100, 35, 25, 200, {{40, 20}}};
	s.least  = {10, 35, 25, 10};
	s.grids  = {{Where::Inventory, 0, 10, 4}, {Where::Personal, 0, 10, 10}, {Where::Shared, 0, 10, 10}};
	s.pageThere = pageWidth > 0;
	s.page   = {Where::Page, 0, pageWidth, pageHeight};
	s.oneOfEach = true;
	s.pageCounts = pageWidth > 0; s.inventoryCounts = pageWidth == 0;
	s.materials = 1;
	return s;
}
auto Saved(const State& s, bool ignore = false) -> Build {   // like the plugin saves it
	Build b;
	b.name = "b"; b.classId = s.classId; b.level = s.level; b.points = s.points;
	for (const auto& i : s.items) if (i.spot.where == Where::Body) b.gear.push_back({i.spot.x, i.key, i.name, 0, i.width, i.height});
	b.charms = CharmsNow(s, ignore);
	return b;
}
void Set(State& s, std::uint64_t id, Spot to) { for (auto& i : s.items) if (i.id == id) i.spot = to; }
auto At(const State& s, std::uint64_t id) -> Spot { for (const auto& i : s.items) if (i.id == id) return i.spot; return {Where::Else, 9, 9, 9}; }
auto Has(const Plan& p, const char* text) -> bool { return std::any_of(p.problems.begin(), p.problems.end(), [&](const std::string& t) { return t.find(text) != std::string::npos; }); }
auto Same(const State& a, const State& b) -> bool {
	if (a.items.size() != b.items.size() || a.materials != b.materials || !(a.points == b.points)) return false;
	for (std::size_t i = 0; i < a.items.size(); ++i) if (a.items[i].id != b.items[i].id || a.items[i].spot != b.items[i].spot) return false;
	return true;
}

// It works on the page, in the inventory it would not, and the build has one of its kind on the page that is not there.
auto MustStay(const State& now, const Build& b, const Item& charm, const Spot& to) -> bool {
	const auto kind = [&](const ItemKey& key) { return key.quality == Unique && key.record == charm.key.record; };
	return charm.key.quality == Unique && charm.spot.where == Where::Page && to.where == Where::Inventory && now.pageCounts && !now.inventoryCounts
		&& std::any_of(b.charms.list.begin(), b.charms.list.end(), [&](const SavedCharm& c) { return c.bag == Bag::Page && kind(c.item.key); })
		&& std::none_of(now.items.begin(), now.items.end(), [&](const Item& o) { return o.id != charm.id && o.spot.where == Where::Page && kind(o.key); });
}

// Everything that must be true after "Done", looked up in the world itself.
auto Wrong(const State& before, const State& after, const Build& b, const Plan& plan) -> std::string {
	if (before.items.size() != after.items.size()) return "number of items";
	const auto handled = [&](int box) {
		const auto k = static_cast<std::size_t>(box);
		return b.charms.known && b.charms.width[k] > 0 && (box == 0 ? !b.charms.ignore : after.pageThere);
	};
	const auto boxOf = [](const Spot& s) { return s.where == Where::Inventory ? 0 : s.where == Where::Page ? 1 : -1; };
	const auto wanted = [&](std::size_t n) {   // it is one of the build's, or as many alike as the build has are found
		if (std::any_of(plan.charms.found.begin(), plan.charms.found.end(), [&](const FoundCharm& f) { return f.index == static_cast<int>(n); })) return true;
		for (std::size_t k = 0; k < plan.charms.found.size(); ++k) if (plan.charms.found[k].index < 0 && SameItem(b.charms.list[k].item.key, after.items[n].key)) return true;
		return false;
	};
	for (std::size_t n = 0; n < after.items.size(); ++n) {
		const Item &was = before.items[n], &is = after.items[n];
		if (was.id != is.id) return "another item";
		const int from = boxOf(was.spot), to = boxOf(is.spot);
		if (is.spot.where == Where::Vault && (is.charm || was.spot.where != Where::Body || plan.toVault.count(is.id) == 0)) return "that is nothing for the vault";
		if (was.spot != is.spot) {
			if (!is.charm && was.spot.where != Where::Body && is.spot.where != Where::Body) return "a thing that is no charm moved";
			if (is.charm && from >= 0 && !handled(from)) return "a charm of a box that is left alone moved";
			if (is.charm && to >= 0 && !handled(to)) return "a charm went into a box that is left alone";
			if (is.charm && to < 0 && wanted(n)) return "a charm of the build went to the stash";
			if (is.charm && to < 0 && is.spot.where != Where::Personal && is.spot.where != Where::Shared) return "an old charm is not in the stash";
		}
		if (is.charm && to >= 0 && handled(to) && !wanted(n)) return "an old charm is still there";
		if (is.charm && is.key.quality == Unique && from == 1 && to == 0 && after.pageCounts && !after.inventoryCounts) {   // it worked, and in the inventory it does not: then the one the build has on the page must be there
			Item then = is;
			then.spot = was.spot;
			if (MustStay(after, b, then, is.spot)) return "the one that worked left the page, and none came";
		}
		for (std::size_t m = 0; m < n; ++m) {
			const Item& other = after.items[m];
			if (is.spot.where != Where::Body && is.spot.where != Where::Vault && Overlap(is.spot, is.width, is.height, other.spot, other.width, other.height)) return "two on one cell";
			if (is.key.quality != Unique || other.key.quality != Unique) continue;
			const Item& otherWas = before.items[m];
			if (after.oneOfEach && to == 1 && boxOf(other.spot) == 1 && is.key.record == other.key.record && !(from == 1 && boxOf(otherWas.spot) == 1)) return "two alike on the page";
			if (is.carry != 0 && is.carry == other.carry && IsCarried(after, is.spot) && IsCarried(after, other.spot) && !(IsCarried(before, was.spot) && IsCarried(before, otherWas.spot))) return "carries two";
		}
	}
	// every charm of the build
	World w;
	w.s = after;
	std::erase_if(w.s.items, [](const Item& i) { return i.spot.where == Where::Vault; });
	if (plan.charms.found.size() != b.charms.list.size() && b.charms.known) return "the list of what was found";
	std::set<int> used;
	for (std::size_t k = 0; k < plan.charms.found.size(); ++k) {
		const SavedCharm& c = b.charms.list[k];
		const auto [index, is] = plan.charms.found[k];
		const int  box  = c.bag == Bag::Page ? 1 : 0;
		const Spot goal {box == 1 ? Where::Page : Where::Inventory, 0, c.x, c.y};
		if (index >= 0 && !used.insert(index).second) return "one item for two charms";
		if (index >= 0 && !SameItem(after.items[static_cast<std::size_t>(index)].key, c.item.key)) return "the wrong charm";
		if (!handled(box)) { if (is != CharmIs::Left) return "not left alone"; continue; }
		if (is == CharmIs::Missing) {
			int free = 0;
			for (std::size_t n = 0; n < after.items.size(); ++n) free += after.items[n].charm && SameItem(after.items[n].key, c.item.key) && (after.items[n].spot.where == Where::Inventory || IsCarried(after, after.items[n].spot)) + (after.items[n].spot.where == Where::Personal || after.items[n].spot.where == Where::Shared) > 0;
			int asked = 0;
			for (const auto& other : b.charms.list) asked += SameItem(other.item.key, c.item.key);
			if (free >= asked) return "not missing at all";
			continue;
		}
		if (index < 0) return "found nothing";
		const Item& item = after.items[static_cast<std::size_t>(index)];
		if (is == CharmIs::Left) { if (boxOf(item.spot) < 0 || handled(boxOf(item.spot))) return "why left alone?"; continue; }
		const bool right = boxOf(item.spot) == box;
		if ((is == CharmIs::NoRoom || is == CharmIs::Twin) == right) return "right box?";
		if (right && item.spot == goal) continue;
		if (right) {   // not at its place: something must be there that stays, or it is half its own
			if (w.May(w.s, item, goal) == nullptr) return "its place is free";
			continue;
		}
		if (item.spot != before.items[static_cast<std::size_t>(index)].spot) return "no room, and moved";
		if (MustStay(after, b, item, goal)) continue;
		const Grid g = w.Box(after, goal);
		for (int y = 0; y < g.height; ++y) for (int x = 0; x < g.width; ++x) if (w.May(w.s, item, {goal.where, 0, x, y}) == nullptr) return "there was room";
	}
	State then = after;   // as the plugin reads it the next time
	std::erase_if(then.items, [](const Item& i) { return i.spot.where == Where::Vault; });
	then.charmStrength = (std::max)(0, World::Promise(after) - (World::Promise(before) - before.charmStrength));
	const Plan second = MakePlan(then, b);
	if (!second.Ok()) return "a second plan is refused: " + second.problems.front();
	if (second.Nothing()) return "";
	// two charms alike to the last roll and without a number of their own: which is which can come out another way the second time. Then the third is empty
	const auto& list = b.charms.list;
	for (std::size_t i = 0; i < list.size(); ++i) for (std::size_t k = 0; k < i; ++k) if (list[i].item.key.seed == 0 && list[i].item.key == list[k].item.key) {
		State next = then;
		for (int more = 0; more < 3; ++more) for (const auto& move : MakePlan(next, b).moves) Set(next, move.item, move.to);
		return MakePlan(next, b).Nothing() ? "" : "it never ends";
	}
	return "a second plan is not empty";
}
void Dump(const State& s, const Build& b, const Plan& p) {   // for a round that went wrong
	const auto at = [](const Spot& o) { return std::to_string(static_cast<int>(o.where)) + "/" + std::to_string(o.page) + " " + std::to_string(o.x) + "," + std::to_string(o.y); };
	for (const auto& g : s.grids) std::printf("   grid %d/%d %dx%d\n", static_cast<int>(g.where), g.page, g.width, g.height);
	std::printf("   page %d %dx%d ignore %d counts %d %d %d charm strength %d\n", s.pageThere, s.page.width, s.page.height, b.charms.ignore, s.pageCounts, s.inventoryCounts, s.countsKnown, s.charmStrength);
	const auto name = [&](std::uint64_t id) { for (std::size_t i = 0; i < s.items.size(); ++i) if (s.items[i].id == id) return "#" + std::to_string(i); return std::string("?"); };
	for (std::size_t i = 0; i < s.items.size(); ++i) {
		const Item& o = s.items[i];
		std::string want;
		for (std::size_t k = 0; k < p.charms.found.size(); ++k) if (p.charms.found[k].index == static_cast<int>(i)) want = " wants " + std::to_string(static_cast<int>(b.charms.list[k].bag)) + " " + std::to_string(b.charms.list[k].x) + "," + std::to_string(b.charms.list[k].y) + " is " + std::to_string(static_cast<int>(p.charms.found[k].is));
		for (const auto& g : p.gear) if (g.index == static_cast<int>(i)) want = " body " + std::to_string(g.body);
		std::printf("   #%zu %s %dx%d at %s need %d %d gives %d %d%s%s q%u r%u c%u%s\n", i, o.charm ? "charm" : "thing", o.width, o.height, at(o.spot).c_str(), o.needStrength, o.needDexterity, o.givesStrength, o.givesDexterity, o.red ? " RED" : "", o.broken ? " BROKEN" : "", o.key.quality, o.key.record, o.carry, want.c_str());
	}
	for (const auto& m : p.moves) std::printf("   move %s %s -> %s\n", name(m.item).c_str(), at(m.from).c_str(), at(m.to).c_str());
}
auto Good(const State& before, const World& w, const Build& b, const Plan& p) -> bool {
	const auto text = Wrong(before, w.s, b, p);
	if (!text.empty()) std::printf("  %s\n", text.c_str());
	return text.empty();
}
auto Wear(const State& s, const Build& b, World& w, bool whole = true) -> Plan {   // must end well
	const Plan p = MakePlan(s, b);
	w = World {};
	w.Start(s);
	w.whole = whole;
	const auto end = p.Nothing() && p.Ok() ? Outcome {End::Done} : Run(p, w);
	if (end.end != End::Done) std::printf("  %s (%s)\n", end.text.c_str(), w.why.c_str());
	CHECK(end.end == End::Done && Good(s, w, b, p));
	return p;
}

// ---- the saved text ------------------------------------------------------------------------------------------------------------------------------

auto Sealed(std::string text) -> std::string {
	std::uint32_t sum = 2166136261U;
	for (const unsigned char c : text) sum = (sum ^ c) * 16777619U;
	return text + "end " + std::to_string(sum) + "\n";
}
const std::string Head = "armory 1\nname x78\ncolour -1\nwho 1 90\nstats 100 35 25 200\nhands -1 -1\nskill 40 20\n";

void Text() {
	State s = Base();
	s.items = {Charm(Inv(9, 0), 1), Charm(Pag(0, 0), 3), Only(Charm(Pag(1, 0), 2), 401, 1003), Thing(Inv(0, 0), 2, 2), Thing(Own(0, 0), 2, 2), Charm(Own(5, 5), 1)};
	s.items[1].name = "Lapis Grand Charm of Vita";
	s.items[1].graphic = 2;
	const Build b = Saved(s, true);
	CHECK(b.charms.known && b.charms.ignore && b.charms.list.size() == 3 && b.charms.others.size() == 1 && b.charms.width == (std::array<int, 2> {10, 10}) && b.charms.height == (std::array<int, 2> {4, 4}));
	Build r;
	const auto text = Write(b);
	CHECK(Read(text, r) && Write(r) == text && r.charms.known && r.charms.ignore && r.charms.list.size() == 3 && r.charms.others.size() == 1);
	CHECK(r.charms.list[1].item.name == "Lapis Grand Charm of Vita" && r.charms.list[1].item.graphic == 2 && r.charms.list[1].item.key == s.items[1].key && r.charms.list[1].bag == Bag::Page && r.charms.list[2].x == 1);
	int taken = 0;
	for (std::size_t i = 0; i < text.size(); ++i) {   // one changed or missing byte is never accepted
		std::string bad = text;
		bad[i] = static_cast<char>(bad[i] == '1' ? '2' : '1');
		if (bad != text && Read(bad, r)) ++taken;
		if (Read(text.substr(0, i), r)) ++taken;
	}
	CHECK(taken == 0);
	// the page was not there when it was saved
	State none = Base(0);
	none.items = {Charm(Inv(0, 0), 1)};
	const Build n = Saved(none);
	CHECK(n.charms.width[1] == 0 && Read(Write(n), r) && r.charms.known && r.charms.width[1] == 0 && r.charms.width[0] == 10);
	// from before the charms: loads, and says so
	CHECK(Read(Sealed(Head), r) && !r.charms.known && r.charms.list.empty() && Write(r) == Sealed(Head));
	const std::string box = "charms 0 10 4 10 8\n", key = " 1 4 0 90 0 0 5 6 0 0 0 0 0 0 0 1 3 x61\n";
	CHECK(Read(Sealed(Head + box + "charm 1 0 5" + key), r) && r.charms.list.size() == 1);
	for (const std::string& bad : {"charm 1 0 5" + key, box + box, std::string("charms 2 10 4 10 8\n"), std::string("charms 0 17 4 0 0\n"), std::string("charms 0 10 0 0 0\n"), std::string("charms 0 -1 4 0 0\n"),
			 std::string("charms 0 10 4\n"), box + "charm 2 0 5" + key, box + "charm -1 0 5" + key, box + "charm 1 10 5" + key, box + "charm 1 0 6" + key, box + "charm 1 -1 5" + key, box + "charm 0 0 2" + key,
			 box + "charm 1 4294967295 5" + key, box + "charm 1 2147483647 5" + key, box + "charm 1 0 5" + key + "charm 1 0 3" + key, box + "charm 1 0 5 1 4 0 90 0 0 5 6 0 0 0 0 0 0 0 0 3 x61\n",
			 box + "charm 1 0 1 1 4 0 90 0 0 5 6 0 0 0 0 0 0 0 1 7 x61\n", box + "charm 1 0 5 1 4 0 90\n", box + "other 0 0 1 4 0 0 5 1\n", box + "other 9 0 1 4 0 0 2 2\n",
			 box + "charm 0 0 0" + key + "other 0 2 1 4 0 0 1 1\n", std::string("charms 0 0 0 10 8\nother 0 0 1 4 0 0 1 1\n"), std::string("other 0 0 1 4 0 0 1 1\n")}) CHECK(!Read(Sealed(Head + bad), r));
}

void Large() {   // as many as there can be: 60 in the inventory and 120 on the page, long names, full numbers
	State s = Base(10, 12);
	s.grids[0].height = 6;
	for (int i = 0; i < 180; ++i) {
		Item c = Charm(i < 60 ? Inv(i % 10, i / 10) : Pag((i - 60) % 10, (i - 60) / 10), 1);
		c.key = {0x20316D63, 4, 1000, 99, 0x04400000, 0, 4000000000U + static_cast<std::uint32_t>(i), 4100000000U, {1999, 0, 0, 1998, 0, 0}};
		c.name = "\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C\xD0\x9C";
		s.items.push_back(c);
	}
	for (int body = 1; body <= 12; ++body) { Item g = Thing(Bod(body), 1, 1); g.name = std::string(60, 'M'); g.key.affixes = {2000, 2000, 2000, 2000, 2000, 2000}; s.items.push_back(g); }
	Build b = Saved(s);
	for (std::uint32_t k = 0; k < 30; ++k) b.points.skills[370 + k] = 20;
	const auto text = Write(b);
	Build r;
	std::printf("180 charms: %zu bytes\n", text.size());
	CHECK(text.size() < 65536 && Read(text, r) && r.charms.list.size() == 180 && Write(r) == text);
	CHECK(r.charms.list[0].item.name.size() <= 40);
	// nothing to do, and quick
	State now = s;
	const auto start = std::chrono::steady_clock::now();
	b = Saved(s);
	CHECK(MakePlan(now, b).Nothing() && MakePlan(now, b).Ok());
	// all of them somewhere else: in the stash
	now.grids[1] = {Where::Personal, 0, 16, 13};
	for (int i = 0; i < 180; ++i) now.items[static_cast<std::size_t>(i)].spot = Own(i % 16, i / 16);
	World w;
	const Plan p = Wear(now, b, w);
	CHECK(p.moves.size() == 180 && p.charms.comes == 180);
	// and all the other way round: 180 new ones for 180 old ones
	State both = s;
	both.grids[1] = {Where::Personal, 0, 16, 13};
	both.grids.push_back({Where::Shared, 1, 16, 13});
	for (int i = 0; i < 180; ++i) { Item c = Charm(Own(i % 16, i / 16), 1); both.items.push_back(c); }
	State want = both;
	for (std::size_t i = 0; i < 180; ++i) std::swap(want.items[i].spot, want.items[192 + i].spot);
	const Plan q = Wear(both, Saved(want), w);
	CHECK(q.moves.size() == 360 && q.charms.comes == 180 && q.charms.out.size() == 180);
	std::printf("180 charms: all plans and moves in %d ms\n", static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
}

// ---- the rules, one by one ----------------------------------------------------------------------------------------------------------------------------

void Rules() {
	World w;
	State s = Base();
	s.items = {Charm(Pag(0, 0), 3), Charm(Own(3, 3), 1), Charm(Pag(5, 0), 1), Thing(Inv(0, 0), 2, 2), Charm({Where::Cube, 0, 0, 0}, 1), Charm({Where::Shared, 0, 4, 4}, 2), Charm(Inv(4, 0), 1)};
	State t = s;
	Set(t, s.items[1].id, Pag(3, 1)); Set(t, s.items[2].id, Own(9, 9)); Set(t, s.items[4].id, Inv(9, 3)); Set(t, s.items[5].id, Pag(9, 2)); Set(t, s.items[6].id, Own(8, 9));
	Build b = Saved(t);
	for (const bool whole : {true, false}) {
		const Plan p = Wear(s, b, w, whole);
		CHECK(p.moves.size() == 5 && p.charms.comes == 3 && p.charms.out.size() == 2 && !p.charms.Warns() && p.charms.shifts == 0);
		CHECK(At(w.s, s.items[1].id) == Pag(3, 1) && At(w.s, s.items[4].id) == Inv(9, 3) && At(w.s, s.items[5].id) == Pag(9, 2) && At(w.s, s.items[2].id) == Own(0, 0));
	}
	{   // what the chat says
		State named = s;
		named.items[2].name = "Fine Small Charm"; named.items[6].name = "Small Charm of Life";
		State wants = t;
		wants.items.push_back(Charm(Pag(6, 0), 1)); wants.items.back().name = "Annihilus";
		const Build  with = Saved(wants);
		const Plan   plan = MakePlan(named, with);
		World v; v.Start(named);
		CHECK(Report(named, with, plan, Run(plan, v)) == (std::vector<std::string> {"\"b\" is on: 3 charms came back.", "Now in your stash: Fine Small Charm, Small Charm of Life.", "Charms not found: Annihilus."}));
	}
	// the build from before the charms: they are all left alone
	Build old = b;
	old.charms = {};
	CHECK(MakePlan(s, old).Nothing() && MakePlan(s, old).charms.found.empty() && MakePlan(s, old).charms.out.empty());
	// "Ignore character inventory": nothing in there moves, nothing goes in; the page has its own rules
	b.charms.ignore = true;
	Plan p = Wear(s, b, w);
	CHECK(p.moves.size() == 3 && At(w.s, s.items[6].id) == Inv(4, 0) && At(w.s, s.items[4].id).where == Where::Cube && p.charms.missing == 0);
	{   // a charm of the page lies in the ignored inventory: it stays there and is not missing
		State lies = s;
		Set(lies, s.items[1].id, Inv(5, 0));
		p = Wear(lies, b, w);
		CHECK(At(w.s, s.items[1].id) == Inv(5, 0) && p.charms.missing == 0 && std::any_of(p.charms.found.begin(), p.charms.found.end(), [](const FoundCharm& f) { return f.is == CharmIs::Left && f.index == 1; }));
	}
	b.charms.ignore = false;
	// the page is not there now: its charms are left alone, the inventory is not
	State off = s;
	off.pageThere = false;
	p = Wear(off, b, w);
	CHECK(At(w.s, s.items[0].id) == Pag(0, 0) && At(w.s, s.items[2].id) == Pag(5, 0) && At(w.s, s.items[4].id) == Inv(9, 3) && At(w.s, s.items[1].id) == Own(3, 3) && p.charms.missing == 0);
	// it was not there when the build was saved
	b.charms.width[1] = b.charms.height[1] = 0;
	std::erase_if(b.charms.list, [](const SavedCharm& c) { return c.bag == Bag::Page; });
	p = Wear(s, b, w);
	CHECK(At(w.s, s.items[2].id) == Pag(5, 0));
}

// Room: one after the other, in both orders, and a stop when neither works.
void RoomRules() {
	World w;
	// the stash is full to the last cell, and the new charm lies in it: it goes on first, then the old one takes its cell
	State s = Base();
	s.grids = {{Where::Inventory, 0, 10, 4}, {Where::Personal, 0, 1, 1}};
	s.items = {Charm(Pag(0, 0), 1), Charm(Own(0, 0), 1)};
	State t = s;
	t.items[0].spot = Own(0, 0); t.items[1].spot = Pag(1, 0);
	Plan p = Wear(s, Saved(t), w);
	CHECK(p.moves.size() == 2 && p.moves[0].item == s.items[1].id);
	// ... also when the old one lies on its place: it waits beside it
	t.items[1].spot = Pag(0, 0);
	p = Wear(s, Saved(t), w);
	CHECK(p.moves.size() == 3 && At(w.s, s.items[1].id) == Pag(0, 0) && At(w.s, s.items[0].id) == Own(0, 0));
	t.items[1].spot = Pag(1, 0);
	// no room for the old one: nothing changes. The free cells of the inventory and the cube are not for it
	State full = s;
	full.items.push_back(Thing({Where::Shared, 0, 0, 0}, 1, 1));
	full.items[1].spot = {Where::Cube, 0, 0, 0};
	full.items[2].spot = Own(0, 0);
	p = MakePlan(full, Saved(t));
	CHECK(!p.Ok() && p.moves.empty() && Has(p, "There is no room for charm") && Has(p, "in your stash") && p.charms.found.size() == 1);
	// gear first: only the piece that goes on frees the cell for the old charm
	State g = Base();
	g.grids = {{Where::Inventory, 0, 1, 1}, {Where::Personal, 0, 2, 2}};
	g.items = {Charm(Pag(0, 0), 1), Thing(Own(0, 0), 2, 2)};
	t = g; t.items[0].spot = Own(0, 0); t.items[1].spot = Bod(1);
	p = Wear(g, Saved(t), w);
	CHECK(p.moves.size() == 2 && At(w.s, g.items[0].id).where == Where::Personal);
	// charms first: only the charm that comes back frees the cell for the old piece
	g = Base();
	g.grids = {{Where::Inventory, 0, 1, 1}, {Where::Personal, 0, 1, 1}};
	g.items = {Charm(Own(0, 0), 1), Thing(Bod(2), 1, 1), Thing(Inv(0, 0), 1, 1)};
	t = g; t.items[0].spot = Pag(0, 0); t.items[1].spot = {Where::Shared, 0, 5, 5};
	p = Wear(g, Saved(t), w);
	CHECK(p.moves.size() == 2 && At(w.s, g.items[1].id) == Own(0, 0));
	// the old piece leaves the saved place of a charm alone, although the inventory is where it goes first
	g = Base(0);
	g.items = {Charm(Own(9, 9), 1), Thing(Bod(2), 1, 1), Thing(Inv(0, 0), 1, 1)};
	t = g; t.items[0].spot = Inv(1, 0); t.items[1].spot = Own(5, 5);
	p = Wear(g, Saved(t), w);
	CHECK(At(w.s, g.items[0].id) == Inv(1, 0) && At(w.s, g.items[1].id) == Inv(2, 0));
	// a saved piece lies on the place of a charm: it goes on, then the charm comes, and the old piece does not take the place in between
	g = Base(0);
	g.items = {Charm(Own(9, 9), 1), Thing(Bod(2), 1, 1), Thing(Inv(0, 0), 1, 1)};
	t = g; t.items[0].spot = Inv(0, 0); t.items[1].spot = Own(5, 5); t.items[2].spot = Bod(2);
	p = Wear(g, Saved(t), w);
	CHECK(At(w.s, g.items[0].id) == Inv(0, 0) && At(w.s, g.items[2].id) == Bod(2) && p.moves.size() == 3);
	g = Base(0);   // ... nor when it gets free before the old piece comes off
	g.items = {Charm(Own(9, 9), 1), Thing(Bod(2), 1, 1), Thing(Inv(0, 0), 1, 1)};
	t = g; t.items[0].spot = Inv(0, 0); t.items[1].spot = Own(5, 5); t.items[2].spot = Bod(3);
	p = Wear(g, Saved(t), w);
	CHECK(At(w.s, g.items[0].id) == Inv(0, 0) && At(w.s, g.items[1].id) == Inv(1, 0) && p.moves.size() == 3);
	// the belt goes first, before the charms too, and the old one leaves the place of a charm free
	g = Base(0);
	g.items = {Charm(Own(9, 9), 1), Thing(Bod(8), 2, 1), Thing(Own(0, 0), 2, 1), Charm(Own(8, 9), 1), Thing(Bod(1), 2, 2), Thing(Own(4, 4), 2, 2)};
	t = g; t.items[0].spot = Inv(1, 0); t.items[1].spot = Own(5, 5); t.items[2].spot = Bod(8); t.items[3].spot = Inv(0, 0); t.items[4].spot = Own(6, 6); t.items[5].spot = Bod(1);
	p = Wear(g, Saved(t), w);
	CHECK(p.moves.size() == 6 && p.moves[0].item == g.items[1].id && p.moves[1].item == g.items[2].id && At(w.s, g.items[0].id) == Inv(1, 0) && At(w.s, g.items[3].id) == Inv(0, 0) && At(w.s, g.items[1].id) == Inv(2, 0));
	// the page is smaller now: the first free places, and what does not fit stays where it is
	State small = Base(2, 1);
	small.items = {Charm(Own(0, 0), 1), Charm(Own(1, 0), 1), Charm(Own(2, 0), 1), Charm(Own(3, 0), 2)};
	t = Base(10, 8); t.items = small.items;
	t.items[0].spot = Pag(9, 7); t.items[1].spot = Pag(8, 7); t.items[2].spot = Pag(0, 0); t.items[3].spot = Pag(1, 1);
	p = Wear(small, Saved(t), w);
	CHECK(p.Ok() && p.charms.comes == 2 && p.charms.noRoom == 2 && At(w.s, small.items[2].id) == Pag(0, 0) && At(w.s, small.items[3].id) == Own(3, 0));
	// something else lies on its place: the next free one; it is there already = it stays
	State blocked = Base(0);
	blocked.items = {Thing(Inv(0, 0), 2, 2), Charm(Own(0, 0), 1), Charm(Inv(7, 0), 1)};
	t = blocked; t.items[0].spot = Own(5, 5); t.items[1].spot = Inv(0, 0); t.items[2].spot = Inv(1, 0);
	p = Wear(blocked, Saved(t), w);
	CHECK(p.moves.size() == 1 && At(w.s, blocked.items[1].id) == Inv(2, 0) && p.charms.found[1].is == CharmIs::Right);
}

void Circles() {
	World w;
	for (const int count : {2, 3, 7}) for (const int room : {1, 0}) for (const bool whole : {true, false}) {
		State s = Base(count, 1);
		s.grids = {{Where::Personal, 0, 1, 1}};
		for (int i = 0; i < count; ++i) s.items.push_back(Charm(Pag(i, 0), 1));
		if (room == 0) s.items.push_back(Thing(Own(0, 0), 1, 1));
		State t = s;
		for (int i = 0; i < count; ++i) t.items[static_cast<std::size_t>(i)].spot = Pag((i + 1) % count, 0);
		const Plan p = Wear(s, Saved(t), w, whole);
		CHECK(p.Ok() && static_cast<int>(p.moves.size()) == (room == 1 ? count + 1 : 0) && p.charms.shifts == (room == 1 ? count : 0));   // one of them twice, no room = they stay
	}
	// half on its own place: by the stash, and without room it stays
	for (const bool room : {true, false}) {
		State s = Base(1, 4);
		s.grids = {{Where::Personal, 0, 1, 3}};
		s.items = {Charm(Pag(0, 0), 3)};
		if (!room) s.items.push_back(Thing(Own(0, 0), 1, 1));
		State t = s; t.items[0].spot = Pag(0, 1);
		const Plan p = Wear(s, Saved(t), w);
		CHECK(p.moves.size() == (room ? 2U : 0U) && At(w.s, s.items[0].id) == (room ? Pag(0, 1) : Pag(0, 0)));
	}
	// between the two boxes
	State s = Base();
	s.items = {Charm(Pag(0, 0), 1), Charm(Inv(0, 0), 1)};
	State t = s;
	std::swap(t.items[0].spot, t.items[1].spot);
	const Plan p = Wear(s, Saved(t), w);
	CHECK(p.moves.size() == 3 && p.charms.comes == 2);
}

void Strength() {
	World w;
	State s = Base();
	s.items = {Charm(Pag(0, 0), 1, 30), Charm(Own(0, 0), 1, 30), Thing(Own(5, 5), 2, 3)};
	s.items[2].needStrength = 120;
	s.charmStrength = 30;
	// only the old charm gives the strength: no
	State t = s;
	t.items[0].spot = Own(9, 9); t.items[2].spot = Bod(3);
	CHECK(Has(MakePlan(s, Saved(t)), "needs 120 strength, you would have 100"));
	// the new one gives it: yes, and it is there before the piece goes on
	t.items[1].spot = Pag(1, 0);
	Plan p = Wear(s, Saved(t), w);
	CHECK(p.moves.size() == 3 && p.moves.back().item == s.items[2].id);
	// the loader says no although it should not: all goes back, the piece has its name in the answer, and the next look warns
	{
		Build build = Saved(t);
		World no; no.Start(s); no.stubborn = s.items[2].id;
		const Plan    plan = MakePlan(s, build);
		const Outcome end  = Run(plan, no);
		CHECK(end.end == End::Undone && end.refused == s.items[2].id && end.text.rfind("The game refused ", 0) == 0 && end.lines.size() == 2 && MakePlan(no.s, build).Same(plan));
		CHECK(MakeView(s, build, plan).warning.empty());
		State again = s; again.refused = end.refused;
		CHECK(MakeView(again, build, MakePlan(again, build)).warning.rfind("The game refused ", 0) == 0);
		Plan longest = plan; longest.names[s.items[2].id] = std::string(60, 'M');
		CHECK(Wide(std::string("The game refused Ogre Gauntlets before."), AskSize) <= AskWide);
		longest.names[s.items[2].id] = "Grandmaster's Wyrmhide of the Mammoth";
		World stubborn; stubborn.Start(s); stubborn.stubborn = no.stubborn;
		const std::string note = Run(longest, stubborn).text;   // two lines of 620 at size 20, with some room for the end of a line
		CHECK(note.rfind("The game refused ", 0) == 0 && Wide(note, 20) <= 1150);
		longest.names[s.items[2].id] = std::string(60, 'M');
		CHECK(Wide(MakeView(again, build, longest).warning, AskSize) <= AskWide);
	}
	// ... also when the piece lies on its place
	State on = Base(0);
	on.grids = {{Where::Inventory, 0, 3, 3}, {Where::Personal, 0, 1, 1}};
	on.items = {Thing(Inv(0, 0), 2, 3), Charm(Own(0, 0), 1, 30)};
	on.items[0].needStrength = 120;
	t = on; t.items[0].spot = Bod(3); t.items[1].spot = Inv(0, 0);
	p = Wear(on, Saved(t), w);
	CHECK(p.moves.size() == 3 && At(w.s, on.items[1].id) == Inv(0, 0));
	// not enough level, or a box that does not count
	State low = s;
	low.items[1].needLevel = 91;
	t = s; t.items[0].spot = Own(9, 9); t.items[1].spot = Pag(1, 0); t.items[2].spot = Bod(3);
	const Build b = Saved(t);
	CHECK(Has(MakePlan(low, b), "needs 120"));
	low = s; low.items[1].identified = false;
	CHECK(Has(MakePlan(low, b), "needs 120"));
	low = s; low.pageCounts = false; low.charmStrength = 0;
	CHECK(Has(MakePlan(low, b), "needs 120"));
	// what counts is a guess: a charm that comes in gives nothing, one that stays does
	low = s; low.countsKnown = false;
	CHECK(Has(MakePlan(low, b), "needs 120"));
	// less is there now than the charms say: the same is missing afterwards
	low = s; low.charmStrength = 5;
	CHECK(Has(MakePlan(low, b), "you would have 105"));
	// left alone, but still there: it counts
	State keep = s;
	keep.items.erase(keep.items.begin() + 1);
	keep.pageThere = false;
	t = keep; t.items[1].spot = Bod(3);
	CHECK(MakePlan(keep, Saved(t)).Ok());
}

// The points go down, a piece goes on, so the gloves turn red, and only then the charm comes: its place was taken by that piece. For the game the gloves are red until
// worn gear changes once more, so nothing may count on what they give before that.
void RedUntilTheNextLook() {
	World w;
	State s = Base(0);
	s.grids = {{Where::Inventory, 0, 4, 2}, {Where::Personal, 0, 6, 4}};
	s.items = {Thing(Bod(10), 2, 2), Thing(Inv(0, 0), 1, 1), Charm(Own(0, 0), 1, 40), Thing(Own(2, 0), 2, 3)};
	Item &gloves = s.items[0], &ring = s.items[1], &helm = s.items[3];
	gloves.needStrength = 90; gloves.givesStrength = 20; helm.needStrength = 120;
	State t = s;
	t.points.strength = 60; t.points.vitality = 240;
	t.items[1].spot = Bod(6); t.items[2].spot = Inv(0, 0); t.items[3].spot = Bod(1);
	const auto wakes = [](const Plan& p) { return std::count_if(p.moves.begin(), p.moves.end(), [](const Move& m) { return m.wake; }); };
	Plan p = Wear(s, Saved(t), w);
	CHECK(p.moves.size() == 5 && wakes(p) == 2 && p.moves[2].item == gloves.id && p.moves.back().item == helm.id && Pretend::Reds(w.s).empty());
	// nothing needs them: they do not stay red either
	State last = s, then = t;
	last.items[3].needStrength = 0; then.items[3].needStrength = 0;
	Wear(last, Saved(then), w);
	CHECK(Pretend::Reds(w.s).empty());
	last.items.pop_back(); then.items.pop_back();
	p = Wear(last, Saved(then), w);
	CHECK(wakes(p) == 2 && Pretend::Reds(w.s).empty());
	// other gear changes after the charm: that is a look as well, and nothing goes off and on
	last = s; then = t;
	last.items.push_back(Thing(Own(5, 3), 1, 1)); then.items.push_back(last.items.back()); then.items.back().spot = Bod(7); last.items.back().needStrength = then.items.back().needStrength = 95;
	p = Wear(last, Saved(then), w);
	CHECK(wakes(p) == 0 && Pretend::Reds(w.s).empty());
	// the same points as before: the gloves never turn red
	then = t; then.points = s.points;
	CHECK(wakes(Wear(s, Saved(then), w)) == 0);
	// no cell for the gloves: the smallest other piece goes off and on, that is a look for all of them
	last = s;
	for (const auto& [x, y] : {std::pair {0, 1}, {1, 1}, {2, 0}, {3, 0}, {2, 1}, {3, 1}}) last.items.push_back(Thing(Inv(x, y), 1, 1));
	for (const auto& [x, y] : {std::pair {4, 0}, {4, 1}, {4, 2}, {4, 3}, {0, 1}, {0, 2}, {0, 3}, {1, 1}, {1, 2}, {1, 3}, {2, 3}, {3, 3}, {5, 0}, {5, 1}, {5, 2}, {5, 3}}) last.items.push_back(Thing(Own(x, y), 1, 1));
	p = Wear(last, Saved(t), w);
	CHECK(wakes(p) == 2 && p.moves[2].item == ring.id && Pretend::Reds(w.s).empty());
	// no cell at all: whether a charm is a look for the game is not known, so it is tried, as it is with pieces that are red already
	State full = last;
	full.items.push_back(Thing(Inv(1, 0), 1, 1)); full.items.push_back(Thing(Own(1, 0), 1, 1));
	p = MakePlan(full, Saved(t));
	CHECK(p.Ok());
	World no; no.Start(full);
	const auto end = Run(p, no).end;
	CHECK(end == End::Done || (end == End::Undone && Same(no.s, full)));
}

void Uniques() {
	World w;
	// another Annihilus on the page: the old one goes first
	State s = Base();
	s.items = {Only(Charm(Pag(5, 0), 1), 382, 1002), Only(Charm(Own(0, 0), 1), 382, 1002)};
	State t = s;
	t.items[0].spot = Own(5, 5); t.items[1].spot = Pag(0, 0);
	Plan p = Wear(s, Saved(t), w);
	CHECK(p.moves.size() == 2 && p.moves[0].item == s.items[0].id && p.charms.twins == 0);
	// one stays in the ignored inventory: the build's stays in the stash, and that is a warning
	State twin = s;
	twin.items[0].spot = Inv(3, 3);
	CHECK(Wear(twin, Saved(t, true), w).charms.comes == 1);   // charms work only on the page: the inventory has no limit
	twin.inventoryCounts = true;
	p = Wear(twin, Saved(t, true), w);
	CHECK(p.Ok() && p.Nothing() && p.charms.twins == 1 && p.charms.missing == 0);
	twin.items[0].carry = twin.items[1].carry = 0;      // no limit in the game's table, and the inventory is not the page
	CHECK(Wear(twin, Saved(t, true), w).charms.comes == 1);
	// in the cube it is carried too
	twin = s; twin.items[0].spot = {Where::Cube, 0, 1, 1};
	CHECK(Wear(twin, Saved(t), w).charms.twins == 1);
	// two of the six sunder charms: other records, the same number
	twin = s; twin.inventoryCounts = true; twin.items[0].key.record = 428; twin.items[0].spot = Inv(1, 0); twin.items[0].carry = twin.items[1].carry = 1004;
	CHECK(Wear(twin, Saved(t, true), w).charms.twins == 1);
	// a build made by hand with two alike on the page
	State two = Base();
	two.items = {Only(Charm(Own(0, 0), 1), 402), Only(Charm(Own(1, 0), 1), 402)};
	t = two; t.items[0].spot = Pag(0, 0); t.items[1].spot = Pag(1, 0);
	p = Wear(two, Saved(t), w);
	CHECK(p.charms.comes == 1 && p.charms.twins == 1);
	two.oneOfEach = false;
	CHECK(Wear(two, Saved(t), w).charms.comes == 2);

	// saved with one Annihilus on the page and another in the inventory, where charms do not work
	State both = Base();
	both.items = {Only(Charm(Pag(5, 0), 1), 382, 1002), Only(Charm(Inv(8, 1), 1), 382, 1002)};
	const auto a = both.items[0].id, b = both.items[1].id;
	const Build saved = Saved(both);
	const auto home = [&](const State& from) { const Plan q = Wear(from, saved, w); return q.charms.twins == 0 && At(w.s, a) == Pag(5, 0) && At(w.s, b) == Inv(8, 1); };
	State now = both; now.items[0].spot = Own(0, 0); now.items[1].spot = Pag(5, 0);
	CHECK(home(now));                                             // the first in the stash, the second in its place
	now.items[1].spot = Pag(0, 0);
	CHECK(home(now));                                             // ... beside it
	now = both; std::swap(now.items[0].spot, now.items[1].spot);
	CHECK(home(now));                                             // the two changed by hand
	State full = now; full.grids = {{Where::Inventory, 0, 10, 4}};   // no stash: over a free cell of the page's box
	CHECK(home(full));
	// refused at any step: both are where they were
	const Plan change = MakePlan(now, saved);
	for (int at = 0; at < 6; ++at) { World x; x.Start(now); x.failAt = at; const auto end = Run(change, x).end; CHECK(end == End::Done || (end == End::Undone && Same(x.s, now))); }
	// the first is nowhere, or its place is no more: the one that works stays where it is
	now = both; now.items.erase(now.items.begin()); now.items[0].spot = Pag(5, 0);
	p = Wear(now, saved, w);
	CHECK(p.Nothing() && p.charms.missing == 1 && p.charms.twins == 1 && At(w.s, b) == Pag(5, 0));
	auto look = MakeCharmsView(now, &saved, &p);                  // one line for the lost one, the other one works
	CHECK(look.missing == 1 && look.twins == 0 && CharmsWarn(look) == "1 charm was not found");
	{                                                             // the chat after Equip the same: one line
		const auto said = CharmsNotDone(saved.charms, p.charms);
		CHECK(said.size() == 1 && said[0].first == "Charms not found: " && said[0].second.size() == 1);
		State one = both; one.items.erase(one.items.begin()); one.items[0].spot = Inv(3, 0);   // the one that is left lies in the inventory, on another place
		const Plan q = MakePlan(one, saved);
		CHECK(q.charms.missing == 1 && CharmsNotDone(saved.charms, q.charms).size() == 1);
		State three = both;                                       // nothing is lost: a second one that can not go in is still said
		three.items[0].spot = Pag(5, 0); three.items[1].spot = Pag(0, 0); three.page.width = 6;
		State want = both; want.items[1].spot = Pag(4, 0);
		const Plan r = MakePlan(three, Saved(want));
		CHECK(CharmsNotDone(Saved(want).charms, r.charms).size() == static_cast<std::size_t>((r.charms.missing > 0) + (r.charms.noRoom > 0) + (r.charms.twins > 0)));
	}
	{
		State away = now;
		away.items[0].spot = Own(0, 0);                       // the other one lies in the stash: whatever is said, it is not hidden while it does not come back
		const Plan q = MakePlan(away, saved);
		look = MakeCharmsView(away, &saved, &q);
		CHECK(look.missing == q.charms.missing && look.twins == q.charms.twins);
		CHECK(CharmsNotDone(saved.charms, q.charms).size() == static_cast<std::size_t>((q.charms.missing > 0) + (q.charms.noRoom > 0) + (q.charms.twins > 0)));
	}
	now = both; now.page.width = 4; now.items[0].spot = Own(0, 0); now.items[1].spot = Pag(0, 0);
	p = Wear(now, saved, w);
	CHECK(At(w.s, b) == Pag(0, 0) || At(w.s, a).where == Where::Page);
	{   // the first is there, but in the end its place on the page does not get free: a charm that lies on it wants into the inventory, and the second took the last cell in there
		State tight = Base(2, 2);
		tight.grids = {{Where::Inventory, 0, 2, 1}, {Where::Personal, 0, 4, 4}};
		tight.items = {Only(Charm(Pag(1, 0), 1), 382), Only(Charm(Own(0, 0), 2), 382), Charm(Pag(0, 0), 1), Charm(Pag(1, 1), 1), Thing(Inv(0, 0), 1, 1)};
		State want = tight;
		want.items.pop_back();
		want.items[0].spot = Inv(1, 0); want.items[1].spot = Pag(0, 0); want.items[2].spot = Inv(0, 0);
		p = Wear(tight, Saved(want), w);
		CHECK(At(w.s, tight.items[0].id) == Pag(1, 0) && At(w.s, tight.items[1].id) == Own(0, 0) && p.charms.twins == 2);   // the one that works goes on working
		tight.items.pop_back();                                   // that place is free: both come home
		p = Wear(tight, Saved(want), w);
		CHECK(At(w.s, tight.items[0].id) == Inv(1, 0) && At(w.s, tight.items[1].id) == Pag(0, 0) && p.charms.twins == 0 && p.charms.noRoom == 0);
	}
	// charms work in the inventory too: then only one may be carried, and it goes on working
	now = both; now.inventoryCounts = true; now.items[0].spot = Own(0, 0); now.items[1].spot = Pag(5, 0);
	p = Wear(now, saved, w);
	CHECK(p.charms.twins == 1 && At(w.s, a) == Own(0, 0) && At(w.s, b).where != Where::Personal);
}

// ---- many random characters ---------------------------------------------------------------------------------------------------------------------------

auto Character(std::mt19937& rng, State& from, Build& read) -> bool {   // false = its saved text is not readable
	const auto roll = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
	constexpr std::pair<int, int> Sizes[] = {{0, 0}, {5, 4}, {10, 4}, {6, 6}, {10, 6}, {10, 8}, {10, 12}};
	{
		const auto [pw, ph] = Sizes[roll(7)];
		from = Base(pw, ph);
		from.grids = {{Where::Inventory, 0, roll(3) == 0 ? 4 : 10, 4 + 2 * roll(3)}, {Where::Personal, 0, 3 + roll(8), 3 + roll(8)}, {Where::Shared, 0, 2 + roll(9), 2 + roll(9)}};
		if (roll(5) == 0) from.grids.pop_back();
		from.oneOfEach = roll(4) != 0;
		from.pageCounts = pw > 0 && roll(4) != 0;
		from.inventoryCounts = !from.pageCounts || roll(2) == 0;
		State target = from;
		World rules;   // only its rules
		const auto anywhere = [&](const State& st, const Item& item, std::initializer_list<Where> where, Spot& to) {
			for (int k = 0; k < 60; ++k) {
				const Where at = *(where.begin() + roll(static_cast<int>(where.size())));
				const Grid  g  = rules.Box(st, {at, 0, 0, 0});
				if (g.width == 0) continue;
				const Spot spot {at, 0, roll(g.width), roll(g.height)};
				Item one = item; one.spot = {};
				if (rules.May(st, one, spot) == nullptr) { to = spot; return true; }
			}
			return false;
		};
		const auto put = [&](Item item, bool here, std::initializer_list<Where> now, bool wanted, std::initializer_list<Where> then) {
			Spot a, b;
			if (here && !anywhere(from, item, now, a)) return;
			if (wanted && anywhere(target, item, then, b)) { item.spot = b; target.items.push_back(item); }
			if (here) { item.spot = a; from.items.push_back(item); }
		};
		using enum Where;
		for (int i = roll(8); i > 0; --i) {   // no charms: they lie where they lie, and may have come after the saving
			Item thing = Thing({}, 1 + roll(2), 1 + roll(3));
			put(thing, true, {Inventory, Personal, Shared}, false, {});
		}
		for (int body = 1; body <= 9; ++body) {   // worn now, worn then, one of the two or the same
			const int kind = roll(5);
			Item a = Thing(Bod(body), 1 + roll(2), 1 + roll(3)), b = Thing(Bod(body), 1 + roll(2), 1 + roll(3));
			if (kind >= 3) { from.items.push_back(a); if (kind == 4) { target.items.push_back(a); continue; } }
			if (kind == 0) continue;
			if (roll(6) == 0) b.needStrength = 100 + roll(60);
			if (roll(6) == 0) b.givesStrength = roll(20);
			Spot at;
			if (!anywhere(from, b, {Personal, Shared, Inventory}, at)) continue;
			target.items.push_back(b);
			b.spot = at;
			from.items.push_back(b);
		}
		std::vector<Item> all;
		for (int i = roll(roll(4) == 0 ? 120 : 24); i > 0; --i) {
			Item c = Charm({}, 1 + roll(3), roll(5) == 0 ? roll(30) : 0);
			if (roll(8) == 0) { const auto n = static_cast<std::uint32_t>(roll(4)); c = Only(c, 382 + n, n < 2 ? 1002 + n / 2 : 0); }
			if (roll(12) == 0) { c.needLevel = 95; c.key.sum += 1000; }
			if (roll(12) == 0) c.key.seed = 0;
			if (!all.empty() && roll(10) == 0) { const auto id = c.id; c = all[static_cast<std::size_t>(roll(static_cast<int>(all.size())))]; if (c.key.quality != Unique && c.key.seed == 0) c.id = id; else continue; }   // two alike to the last roll
			all.push_back(c);
			const int kind = roll(10);
			if (kind < 6) put(c, true, {Inventory, Page, Page, Personal, Shared, Cube}, true, {Inventory, Page, Page});
			else if (kind < 9) put(c, true, {Inventory, Page, Page, Personal, Shared, Cube}, false, {});
			else put(c, false, {}, true, {Inventory, Page});
		}
		if (roll(3) == 0) {   // the same places, only mixed up: circles
			std::vector<std::size_t> ones;
			for (std::size_t i = 0; i < from.items.size(); ++i) if (from.items[i].charm && from.items[i].height == 1 && (from.items[i].spot.where == Inventory || from.items[i].spot.where == Page) && from.items[i].key.quality != Unique) ones.push_back(i);
			target.items = from.items;
			std::vector<Spot> spots;
			for (const auto i : ones) spots.push_back(from.items[i].spot);
			std::shuffle(spots.begin(), spots.end(), rng);
			for (std::size_t i = 0; i < ones.size(); ++i) target.items[ones[i]].spot = spots[i];
		}
		from.charmStrength = (std::max)(0, World::Promise(from) - (roll(4) == 0 ? roll(20) : 0));
		if (roll(6) == 0) { target.points.strength += 10; target.points.vitality -= 10; from.materials = target.materials = 1; }
		Build b = Saved(target, roll(5) == 0);
		if (roll(20) == 0) b.charms = {};
		if (pw > 0 && roll(15) == 0) from.pageThere = false;
		else if (pw > 0 && roll(10) == 0) {   // another size since the saving
			const auto [w2, h2] = Sizes[1 + roll(6)];
			if (std::none_of(from.items.begin(), from.items.end(), [&](const Item& i) { return i.spot.where == Page && (i.spot.x + i.width > w2 || i.spot.y + i.height > h2); })) from.page = {Page, 0, w2, h2};
		}
		if (roll(8) == 0) { from.charmStrength = (std::min)(from.charmStrength, World::Promise(from)); from.countsKnown = false; }
		World now;
		now.Start(from);
		Pretend::LookAgain(from, now.FromCharms(from));
		return Read(Write(b), read);
	}
}

void Random() {
	std::mt19937 rng(20261227);
	const auto   roll = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
	int done = 0, undone = 0, broken = 0, refused = 0, nothing = 0, bad = 0, tight = 0, twins = 0, noRoom = 0, lifted = 0, warm = 0, stuck = 0;
	std::size_t moves = 0, steps = 0;
	for (int round = 0; round < 12000 && bad < 5; ++round) {
		State from;
		Build read;
		if (!Character(rng, from, read)) { ++bad; std::printf("round %d: the text\n", round); continue; }
		const Plan p = MakePlan(from, read);
		if (!p.Ok()) {
			++refused;
			tight += Has(p, "There is no room for");
			stuck += Has(p, "any order");   // needs the strength of a charm whose place it lies on, and no cell is free anywhere: a stop is right
			if (!p.moves.empty() || Has(p, "No order")) { ++bad; std::printf("round %d: %s\n", round, p.problems.front().c_str()); Dump(from, read, p); }
			continue;
		}
		World w;
		w.Start(from);
		w.whole = roll(3) != 0;
		if (roll(2) == 0) { w.failAt = roll(w.whole ? 4 : 30); w.failFor = 1 + roll(3); w.lies = roll(3) == 0; }
		std::set<std::uint64_t> once;
		for (const auto& move : p.moves) lifted += !once.insert(move.item).second;
		twins += p.charms.twins; noRoom += p.charms.noRoom;
		const auto out = Run(p, w);
		std::string wrong;
		if (out.lost) wrong = "nothing is lost";
		else if (out.end == End::Done) { ++done; moves += p.moves.size(); steps += static_cast<std::size_t>(w.steps); wrong = Wrong(from, w.s, read, p); }
		else if (out.end == End::Undone) { ++undone; if (!Same(w.s, from)) wrong = "undone but different"; }
		else if (out.end == End::Nothing) { ++nothing; wrong = p.Nothing() ? Wrong(from, w.s, read, p) : "nothing?"; }
		else {
			++broken;
			// going back can be refused too; nothing may be lost. (An old piece can have been worn with strength it does not get back at once.)
			std::set<std::uint64_t> ids;
			for (const auto& i : w.s.items) ids.insert(i.id);
			if (ids.size() != from.items.size() || w.failAt < 0) wrong = "broken";
		}
		if (w.failAt < 0 && out.end != End::Done && out.end != End::Nothing) wrong = "refused: " + w.why;
		if (p.charms.comes > 0) ++warm;
		if (!wrong.empty()) { ++bad; std::printf("round %d: %s (%s)\n", round, wrong.c_str(), out.text.c_str()); Dump(from, read, p); std::puts("   then:"); if (out.end == End::Done) Dump(w.s, read, MakePlan(w.s, read)); }
	}
	std::printf("random charms: %d done (%d with charms that come back), %d undone, %d broken, %d nothing to do, %d refused before (%d no room); %d lifted, %d without room, %d twins\n", done, warm, undone, broken, nothing, refused, tight, lifted,
		noRoom, twins);
	std::printf("random charms: %.1f moves in %.1f steps\n", static_cast<double>(moves) / done, static_cast<double>(steps) / done);
	CHECK(bad == 0);
	CHECK(stuck < 4);
	CHECK(refused <= 3621 && noRoom <= 447);   // with fewer orders of the moves it is more: no plan that works may get lost
	CHECK(done > 3000 && undone > 300 && lifted > 100 && twins > 50 && noRoom > 50 && tight > 100);
}

// Gear that needs a lot of strength. With the last four numbers a charm that gives it finds no room in the end, though the first thought had one: that is a stop,
// or another order, but never a red piece after "Done".
void Needy() {
	int bad = 0, done = 0;
	for (unsigned round = 1; round <= 2004; ++round) {
		constexpr unsigned Known[] = {70108, 71934, 130924, 148011};
		std::mt19937 rng(round <= 2000 ? round : Known[round - 2001]);
		State from;
		Build b;
		if (!Character(rng, from, b)) continue;
		for (auto& i : from.items) if (!i.charm && i.width < 3 && rng() % 3 == 0) i.needStrength = 100 + static_cast<int>(rng() % 40);
		const Plan p = MakePlan(from, b);
		if (!p.Ok() || p.Nothing()) continue;
		World w; w.Start(from);
		++done;
		const auto end  = Run(p, w).end;
		const auto text = end == End::Done ? Wrong(from, w.s, b, p) : "refused: " + w.why;
		if (!text.empty()) { ++bad; std::printf("needy gear, round %u: %s\n", round, text.c_str()); }
	}
	CHECK(bad == 0 && done > 200);
}

// Both boxes nearly full, everything somewhere else, ten free cells in the whole stash. Seconds without a limit of the lifts; the same plan every time.
void Crowded() {
	std::mt19937 rng(5);
	double worst = 0;
	int    plans = 0, bad = 0;
	std::size_t comes = 0;
	for (int round = 0; round < 12; ++round) {
		State s = Base(10, 12);
		s.grids = {{Where::Inventory, 0, 10, 8}, {Where::Personal, 0, 10, 1}};
		State t = s;
		const auto fill = [&](std::vector<Item>& items) {   // columns of charms, the high ones first
			std::shuffle(items.begin(), items.end(), rng);
			std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.height > b.height; });
			std::array<int, 20> high {};
			for (auto& i : items) {
				const auto first = static_cast<std::size_t>(rng() % 20);
				for (std::size_t k = 0; k < 20; ++k) {
					const std::size_t c = (first + k) % 20;
					if (high[c] + i.height > (c < 10 ? 12 : 8)) continue;
					i.spot = c < 10 ? Pag(static_cast<int>(c), high[c]) : Inv(static_cast<int>(c) - 10, high[c]);
					high[c] += i.height;
					break;
				}
			}
			return std::none_of(items.begin(), items.end(), [](const Item& i) { return i.spot.where == Where::Else; });
		};
		for (int cells = 0; cells < 196;) { const int h = 1 + static_cast<int>(rng() % 3); s.items.push_back(Charm({}, h)); cells += h; }
		t.items = s.items;
		if (!fill(s.items) || !fill(t.items)) continue;
		const Build b     = Saved(t);
		const auto  start = std::chrono::steady_clock::now();
		const Plan  p     = MakePlan(s, b);
		worst = (std::max)(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
		++plans;
		comes += static_cast<std::size_t>(p.charms.comes);
		bad += !p.Ok() || !p.Same(MakePlan(s, b));
		if (p.Nothing()) continue;
		World w; w.Start(s);
		bad += Run(p, w).end != End::Done;
		for (std::size_t i = 0; i < p.charms.found.size(); ++i) {   // what is left stays in the box where it was
			const auto  [index, is] = p.charms.found[i];
			const Spot& was = s.items[static_cast<std::size_t>(index)].spot, &now = w.s.items[static_cast<std::size_t>(index)].spot;
			bad += is == CharmIs::NoRoom && !(was == now);
			bad += now.where != Where::Page && now.where != Where::Inventory;
		}
	}
	std::printf("crowded: %d plans, the slowest %.0f ms, %zu charms come\n", plans, worst, comes);
	CHECK(plans > 5 && bad == 0 && comes > 0 && worst < 500);   // about 20 ms; the rest is for a busy PC
}

// Two alike to the last roll, one in the other box and one in the stash: the one in the box is taken, else it would have to go to the stash for nothing.
void Alike() {
	World w;
	State a = Base();
	a.items = {Charm(Pag(0, 0), 1), Charm(Own(0, 0), 1)};
	a.items[0].key.seed = 0;
	a.items[1].key = a.items[0].key;
	State b = a;
	b.items[0].spot = Inv(3, 3); b.items.pop_back();
	CHECK(Wear(a, Saved(b), w).moves.size() == 1 && At(w.s, a.items[0].id) == Inv(3, 3) && At(w.s, a.items[1].id) == Own(0, 0));
}

// The page Inventory: the right item under each cell, in the right box, with the right words.
void PageCells() {
	State s = Base();
	s.items = {Charm(Pag(0, 0), 3), Charm(Own(1, 1), 1), Charm(Inv(2, 0), 2), Charm({Where::Shared, 0, 4, 4}, 1), Thing(Inv(0, 0), 2, 2)};
	State t = s;
	t.items[1].spot = Pag(5, 1); t.items[3].spot = Inv(9, 3);
	Build b = Saved(t);
	b.charms.list.push_back(b.charms.list.front()); b.charms.list.back().item.key.seed = 77; b.charms.list.back().x = 8; b.charms.list.back().y = 0;   // nowhere
	const auto view = [&](const State& now) { const Plan p = MakePlan(now, b); return MakeCharmsView(now, &b, &p); };
	const auto cell = [](const CharmsView& v, int box, int x, int y) -> CharmCell { for (const auto& c : v.cells) if (c.box == box && c.x == x && c.y == y) return c; CharmCell none; none.box = -1; return none; };
	CharmsView v = view(s);
	CHECK(v.known && v.cells.size() == 6 && v.count == (std::array<int, 2> {2, 3}) && !v.alone[0] && !v.alone[1] && v.comes == 2 && v.missing == 1);
	const auto is = [&](int box, int x, int y, std::size_t item, Piece state, const char* where) {
		const CharmCell c = cell(v, box, x, y);
		return c.box == box && !c.other && c.slot.unit == s.items[item].id && c.slot.item.key == s.items[item].key && c.slot.state == state && c.slot.where == where;
	};
	CHECK(is(1, 0, 0, 0, Piece::Stays, "Charm Inventory") && is(1, 5, 1, 1, Piece::Comes, "Stash") && is(0, 2, 0, 2, Piece::Stays, "Inventory") && is(0, 9, 3, 3, Piece::Comes, "Shared 1"));
	const CharmCell gone = cell(v, 1, 8, 0), box = cell(v, 0, 0, 0);
	CHECK(gone.slot.unit == 0 && gone.slot.state == Piece::Missing && gone.slot.where == "Not found" && box.other && box.slot.unit == 0);
	b.charms.ignore = true;   // the inventory is left alone, the page is not
	v = view(s);
	CHECK(v.alone[0] && !v.alone[1] && is(0, 2, 0, 2, Piece::Stays, "Inventory, left alone") && is(0, 9, 3, 3, Piece::Stays, "Shared 1, left alone") && is(1, 5, 1, 1, Piece::Comes, "Stash"));
	b.charms.ignore = false;
	State off = s;
	off.pageThere = false;
	v = view(off);
	CHECK(!v.alone[0] && v.alone[1] && is(1, 0, 0, 0, Piece::Stays, "Charm Inventory, left alone") && is(1, 5, 1, 1, Piece::Stays, "Stash, left alone") && is(0, 9, 3, 3, Piece::Comes, "Shared 1"));
}

// A step that fails in the middle: noticed every time, whatever it answered, nothing is moved after a loss, and the charm is named.
void Loss() {
	std::mt19937 rng(42);
	int lost = 0, page = 0, back = 0, half = 0, done = 0, bad = 0, more = 0, left = 0;
	for (int round = 0; round < 12000 && bad < 5; ++round) {
		State from;
		Build b;
		if (!Character(rng, from, b)) continue;
		int number = 0;
		for (auto& i : from.items) i.name = "Item " + std::to_string(++number) + ".";   // the dot: 1 is not a part of 12
		const Plan p = MakePlan(from, b);
		if (!p.Ok() || p.moves.empty()) continue;
		World w; w.Start(from);
		w.chaos   = &rng;
		w.doubles = round % 11 == 0;
		w.loses   = round % 3 != 0;
		w.failAt  = static_cast<int>(rng() % (p.moves.size() + 2));
		const auto  out  = Run(p, w);
		std::string all  = out.text;
		for (const auto& line : Report(from, b, p, out)) all += "\n" + line;
		const auto wrong = [&](const char* what) { ++bad; std::printf("loss, round %d: %s\n%s\n", round, what, all.c_str()); };
		const auto has   = [&](const std::string& text) { return all.find(text) != std::string::npos; };
		if (out.text.size() > 125) wrong("too long for the window");
		if (w.doubles && w.s.items.size() > from.items.size()) {
			++more;
			if (!out.lost || !has("not there before") || w.s.items.size() != from.items.size() + 1) wrong("one more was not noticed");
		} else if (!w.gone.empty()) {
			++lost;
			const Spot was = At(from, w.gone.front());
			page += was.where == Where::Page || std::any_of(p.moves.begin(), p.moves.end(), [&](const Move& m) { return m.item == w.gone.front() && m.to.where == Where::Page; });
			if (out.end != End::Broken || !out.lost) wrong("the loss was not noticed");
			if (w.after != 0) wrong("something was moved after the loss");
			if (has("Everything is as before") || has("Nothing is lost") || has("Done.") || !has("missing: ") || !has("D2RLoader Backups")) wrong("not the truth");
			for (const auto id : w.gone) for (const auto& i : from.items) if (i.id == id && !has(i.name)) wrong("not named");
		} else if (out.lost) wrong("nothing is lost");
		else if (out.end == End::Done) {
			++done;
			// one in 30 000: the page is so full that the build's own of that kind finds no room after all. No item is lost, but no charm of that kind works then
			if (const auto text = Wrong(from, w.s, b, p); text == "the one that worked left the page, and none came") ++left;
			else if (!text.empty()) wrong(text.c_str());
		}
		else if (out.end == End::Undone) { ++back; if (!Same(w.s, from)) wrong("undone but different"); }
		else ++half;
	}
	std::printf("loss of charms: %d with something gone (%d of the page), %d with one more, nothing gone: %d back as before, %d not all back, %d done\n", lost, page, more, back, half, done);
	CHECK(bad == 0 && left <= 2);
	CHECK(lost > 500 && page > 200 && more > 100 && back > 200 && done > 200);

	// the second of three page steps loses its charm, and the loader says "no, for sure": nothing more is moved, and the charm has the name of the build
	State s = Base();
	s.items = {Charm(Own(0, 0), 1), Charm(Own(1, 0), 1), Charm(Own(2, 0), 1)};
	State t = s;
	for (int i = 0; i < 3; ++i) { t.items[static_cast<std::size_t>(i)].spot = Pag(i, 0); t.items[static_cast<std::size_t>(i)].name = "Charm " + std::string(1, static_cast<char>('A' + i)); s.items[static_cast<std::size_t>(i)].name.clear(); }
	const Build b = Saved(t);
	const Plan  p = MakePlan(s, b);
	struct Second final : Hands {
		World  w;
		Answer say = Answer::Refused;
		auto SetStats(const Points& a, std::int32_t c) -> bool override { return w.SetStats(a, c); }
		auto ChangeSkill(std::uint32_t a, std::int32_t c, bool d) -> bool override { return w.ChangeSkill(a, c, d); }
		auto ReadPoints(Points& a, std::int32_t& c, std::int32_t& d) -> bool override { return w.ReadPoints(a, c, d); }
		void HandsOffSkills() override {}
		void HandsOnSkills(std::int32_t, std::int32_t) override {}
		auto SkillsNow() -> std::set<std::uint32_t> override { return {}; }
		auto SetKeys(const std::vector<KeyChange>&) -> bool override { return true; }
		auto Look(std::vector<Seen>& i, int& c) -> bool override { return w.Look(i, c); }
		auto ToVault(std::uint64_t i) -> Answer override { return w.ToVault(i); }
		auto FromVault(std::uint64_t i) -> Return override { return w.FromVault(i); }
		void Note(const std::string& n) override { w.Note(n); }
		auto MoveAll(const std::vector<Move>& m, Token k, std::uint64_t n) -> Answer override {
			if (w.steps != 1) return w.MoveAll(m, k, n);
			++w.steps;
			std::erase_if(w.s.items, [&](const Item& i) { return i.id == m[0].item; });
			return say;
		}
	};
	for (const auto say : {Answer::Refused, Answer::NotSure, Answer::Done}) {
		Second one;
		one.say = say;
		one.w.Start(s);
		const auto end = Run(p, one);
		CHECK(p.moves.size() == 3 && end.end == End::Broken && end.lost && one.w.steps == 2 && one.w.s.items.size() == 2 && At(one.w.s, s.items[0].id) == Pag(0, 0) && At(one.w.s, s.items[2].id) == Own(2, 0));
		CHECK(end.text == "CAREFUL, missing: Charm B. Equip stopped. Read the chat." && end.lines.front() == "CAREFUL: 1 item is missing after a step of Equip: Charm B.");
	}
	// a "no" that is not a sure one, on the page: not a second try, all of it back
	World w; w.Start(s); w.failAt = 1; w.unsure = true;
	CHECK(Run(p, w).end == End::Undone && w.steps == 3 && Same(w.s, s));
}

// The look after each step: charms count wherever they lie, also on a page that can not be changed now (other plugin, module off).
void Looks() {
	namespace It = D2RL::Items;
	const auto info = [](It::ItemContainer where) { It::ItemInfo i {}; i.unit = 77; i.code = 5; i.generationSeed = 6; i.container = where; i.x = 3; i.y = 2; i.sharedStashPage = 1; return i; };
	Seen seen;
	CHECK(SeenOf(info(It::ItemContainer::CustomPage), 0, seen) && seen.placed && seen.spot == Pag(3, 2) && seen.id == 77 && seen.code == 5 && seen.seed == 6);
	CHECK(SeenOf(info(It::ItemContainer::Inventory), 0, seen) && seen.placed && seen.spot == Inv(3, 2));
	CHECK(!seen.upper && SeenOf(info(It::ItemContainer::Belt), 0, seen) && seen.placed && seen.upper);   // a potion in an upper row: the belt never goes into the vault then
	CHECK(SeenOf(info(It::ItemContainer::SharedStash), 0, seen) && seen.spot == (Spot {Where::Shared, 1, 3, 2}));
	CHECK(SeenOf(info(It::ItemContainer::Unknown), 0, seen) && !seen.placed);
	CHECK(!SeenOf(info(It::ItemContainer::Socket), 0, seen));
	CHECK(AnswerOf(It::Result::Success) == Answer::Done && AnswerOf(It::Result::NoSpace) == Answer::Refused && AnswerOf(It::Result::Unavailable) == Answer::NotSure
		&& AnswerOf(It::Result::Busy) == Answer::NotSure && AnswerOf(It::Result::CallbackFault) == Answer::NotSure && AnswerOf(static_cast<It::Result>(999)) == Answer::NotSure);
	// charms on a page that is out of reach, while other things move: nothing is lost
	State s = Base(); s.pageThere = false;
	s.items = {Charm(Pag(0, 0), 3), Charm(Pag(4, 0), 1), Thing(Own(0, 0), 2, 2), Charm(Own(5, 5), 1)};
	State t = s; t.items[2].spot = Bod(3); t.items[3].spot = Inv(0, 0);
	World w;
	const Plan p = Wear(s, Saved(t), w);
	CHECK(p.moves.size() == 2 && w.looks > 2 && At(w.s, s.items[0].id) == Pag(0, 0));
	// ... and one of them going away in between is noticed
	w = World {}; w.Start(s);
	struct Thief final : Hands {
		World& w;
		explicit Thief(World& world) : w(world) {}
		auto SetStats(const Points&, std::int32_t) -> bool override { return false; }
		auto ChangeSkill(std::uint32_t, std::int32_t, bool) -> bool override { return false; }
		auto ReadPoints(Points&, std::int32_t&, std::int32_t&) -> bool override { return false; }
		void HandsOffSkills() override {}
		void HandsOnSkills(std::int32_t, std::int32_t) override {}
		auto SkillsNow() -> std::set<std::uint32_t> override { return {}; }
		auto SetKeys(const std::vector<KeyChange>&) -> bool override { return true; }
		auto Look(std::vector<Seen>& i, int& c) -> bool override { return w.Look(i, c); }
		auto ToVault(std::uint64_t i) -> Answer override { return w.ToVault(i); }
		auto FromVault(std::uint64_t i) -> Return override { return w.FromVault(i); }
		void Note(const std::string&) override {}
		auto MoveAll(const std::vector<Move>& m, Token k, std::uint64_t n) -> Answer override { const auto a = w.MoveAll(m, k, n); std::erase_if(w.s.items, [](const Item& i) { return i.spot == Pag(4, 0); }); return a; }
	} thief(w);
	const auto end = Run(p, thief);
	CHECK(end.lost && w.steps == 1 && end.text.find(s.items[1].name) != std::string::npos);
}

// ---- charms and the vault in one Equip -------------------------------------------------------------------------------------------------------------------

// The world and the vault as one list again, in the old order and with the old numbers. An item that is in both or in neither makes the list too long or too short.
auto Whole(const State& from, const World& w) -> State {
	State out = w.s;
	out.items.clear();
	auto rest = w.s.items;
	for (auto& i : rest) if (const auto it = w.again.find(i.id); it != w.again.end()) i.id = it->second;
	for (auto i : w.vault) { i.spot = {Where::Vault, 0, 0, 0}; rest.push_back(i); }
	for (const auto& i : from.items) if (const auto it = std::find_if(rest.begin(), rest.end(), [&](const Item& o) { return o.id == i.id; }); it != rest.end()) { out.items.push_back(*it); rest.erase(it); }
	out.items.insert(out.items.end(), rest.begin(), rest.end());
	return out;
}
void Takes(State& s, bool yes = true) { s.vault = true; for (auto& i : s.items) { i.vaultTakes = yes && !i.charm && i.spot.where == Where::Body; i.vaultNot = "no"; } }
auto Moves(const Plan& p, Where to) -> int { return static_cast<int>(std::count_if(p.moves.begin(), p.moves.end(), [&](const Move& m) { return m.to.where == to; })); }

void Both() {
	World w;
	const auto run = [&](const State& s, const Build& b) {
		const Plan p = MakePlan(s, b);
		w = World {}; w.Start(s);
		const auto end = Run(p, w);
		if (end.end != End::Done) std::printf("  %s (%s)\n", end.text.c_str(), w.why.c_str());
		const auto text = Wrong(s, Whole(s, w), b, p);
		if (!text.empty()) std::printf("  %s\n", text.c_str());
		CHECK(end.end == End::Done && text.empty() && w.vault.size() == p.toVault.size());
		return p;
	};
	{   // one free cell for an old charm and an old ring: the charm gets it, the ring goes into the vault. Without a vault nothing happens
		State s = Base();
		s.grids = {{Where::Inventory, 0, 1, 1}, {Where::Personal, 0, 1, 1}};
		s.items = {Charm(Inv(0, 0), 1), Thing(Bod(6), 1, 1)};
		State t = s; t.items.clear();
		const Build b = Saved(t);
		const Plan  one = MakePlan(s, b);
		CHECK(one.Ok() && one.moves.size() == 2 && one.toVault.empty());   // the charm leaves the inventory, the ring goes in there
		s.grids[0] = {Where::Inventory, 0, 10, 4};
		for (int x = 0; x < 10; ++x) for (int y = 0; y < 4; ++y) if (x + y > 0) s.items.push_back(Thing(Inv(x, y), 1, 1));
		s.items.push_back(Charm(Inv(0, 0), 1)); s.items[0].spot = Pag(0, 0);   // two old charms, their cells and one more
		t = s; t.items.clear();
		const Build empty = Saved(t);
		CHECK(!MakePlan(s, empty).Ok());
		Takes(s);
		const Plan no = MakePlan(s, empty);   // no room for the second charm, and that is nothing for the vault
		CHECK(!no.Ok() && no.moves.empty() && no.toVault.empty() && Has(no, "There is no room for charm ") && Has(no, "make some in your stash."));
		w = World {}; w.Start(s);
		CHECK(Run(no, w).end == End::Nothing && w.calls == 0 && Same(w.s, s));
		s.items.pop_back();
		s.items.push_back(Thing(Inv(0, 0), 1, 1));
		State bare = s; bare.vault = false;
		CHECK(!MakePlan(bare, empty).Ok() && MakePlan(bare, empty).noRoom);
		const Plan p = run(s, empty);
		CHECK(p.toVault.size() == 1 && p.toVault.count(s.items[1].id) == 1 && p.moves.size() == 2 && w.vault[0].id == s.items[1].id && At(w.s, s.items[0].id) == Own(0, 0));
		CHECK(MakeView(s, empty, p).old == "1 old piece: vault. Charms: stash.");
		const auto said = Report(s, empty, p, {End::Done});
		CHECK(said.size() == 3 && said[1] == "Now in your stash: " + s.items[0].name + "." && said[2].rfind("Now in the vault: " + s.items[1].name + ". You can take it out there", 0) == 0);
		// the vault does not take the ring: its reason
		Takes(s, false);
		CHECK(Has(MakePlan(s, empty), "and the vault can not take it: no."));
		// a test: old gear finds no room though there is a lot, the charms do
		State wide = Base();
		wide.items = {Charm(Pag(0, 0), 1), Thing(Bod(6), 1, 1), Charm(Own(3, 3), 1)};
		t = wide; t.items = {wide.items[2]}; t.items[0].spot = Pag(4, 0);
		Takes(wide);
		CHECK(MakePlan(wide, Saved(t)).toVault.empty());
		wide.testFull = true;
		const Plan test = run(wide, Saved(t));
		CHECK(test.toVault.size() == 1 && test.charms.comes == 1 && Moves(test, Where::Personal) == 1);
	}
	{   // the new armor leaves six cells of the stash free. A helm would fit in there, but then an old charm has no room: the helm goes into the vault
		State s = Base();
		s.grids = {{Where::Personal, 0, 2, 3}};
		s.items = {Thing(Own(0, 0), 2, 3), Thing(Bod(3), 2, 3), Thing(Bod(1), 2, 2)};
		for (int i = 0; i < 2; ++i) s.items.push_back(Charm(Pag(i, 0), 3));
		State t = s; t.items = {s.items[0]}; t.items[0].spot = Bod(3);
		Takes(s);
		const Plan p = run(s, Saved(t));
		CHECK(p.toVault.size() == 2 && Moves(p, Where::Personal) == 2);
		// without the charms the helm stays out of the vault
		s.items.resize(3);
		CHECK(run(s, Saved(t)).toVault.size() == 1);
	}
	{   // the armor is the bigger one, but nothing comes in its place: the sword first, and both have room
		State s = Base();
		s.grids = {{Where::Personal, 0, 2, 3}};
		s.items = {Thing(Own(0, 0), 2, 3), Thing(Bod(3), 2, 3), Thing(Bod(4), 1, 3)};
		State t = s; t.items = {s.items[0]}; t.items[0].spot = Bod(4);
		Takes(s);
		const Plan p = run(s, Saved(t));
		CHECK(p.toVault.size() == 1 && p.toVault.count(s.items[2].id) == 1 && Moves(p, Where::Personal) == 1);
	}
	{   // two charms alike to the last roll change boxes, two runewords on one base go into the vault, a token is paid: refused anywhere, all is as before, and nobody is taken for another
		State s = Base();
		s.grids = {{Where::Inventory, 0, 3, 1}, {Where::Personal, 0, 1, 1}};
		s.items = {Charm(Inv(0, 0), 1), Charm(Pag(1, 0), 1), Thing(Bod(4), 1, 3), Thing(Bod(5), 1, 3), Charm(Own(0, 0), 1)};
		s.items[1].key = s.items[0].key; s.items[0].key.seed = s.items[1].key.seed = 0;
		for (const std::size_t i : {std::size_t {2}, std::size_t {3}}) { s.items[i].key = s.items[2].key; s.items[i].key.seed = 0; s.items[i].key.sum = static_cast<std::uint32_t>(i); s.items[i].name = i == 2 ? "Spirit A" : "Spirit B"; }
		State t = s;
		t.items = {s.items[0], s.items[1], s.items[4]};
		t.items[0].spot = Pag(5, 0); t.items[1].spot = Pag(6, 0); t.items[2].spot = Inv(1, 0);
		t.points.strength += 5; t.points.vitality -= 5;
		const Build b = Saved(t);
		s.grids[0].width = 2; s.items.push_back(Thing(Inv(1, 0), 1, 1));   // the charm from the stash takes the place of the first one
		Takes(s);
		const Plan p = run(s, b);
		CHECK(p.toVault.size() == 2 && p.charms.comes == 2 && p.charms.shifts == 1 && p.token == Token::Materials);
		const int all = w.calls;
		int back = 0;
		for (int at = 0; at < all; ++at) for (const int times : {1, 2}) for (const bool ghosts : {false, true}) {
			w = World {}; w.Start(s); w.failAt = at; w.failFor = times; w.ghosts = ghosts; w.dice.seed(static_cast<unsigned>(at));
			const auto out = Run(p, w);
			const State now = Whole(s, w);
			CHECK(!out.lost && now.items.size() == s.items.size());
			if (out.end == End::Undone) { ++back; CHECK(Same(now, s) && w.vault.empty()); }
			else CHECK(out.end == End::Done ? Wrong(s, now, b, p).empty() : out.vault.size() == w.vault.size());
		}
		CHECK(back > all);
	}
}

// Random characters with charms, a vault, and everything (nearly) full.
auto Crammed(std::mt19937& rng, State& from, Build& b) -> bool {
	const auto roll = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
	if (!Character(rng, from, b)) return false;
	for (auto& i : from.items) if (!i.charm && i.id % 3 == 0) {   // runewords: no seed, and many have the same base
		const ItemKey was = i.key;
		i.key.seed = 0; i.key.code = static_cast<std::uint32_t>(10 * i.width + i.height); i.key.sum = static_cast<std::uint32_t>(i.id);
		for (auto& saved : b.gear) if (SameItem(saved.key, was)) saved.key = i.key;
	}
	const int holes = roll(3) == 0 ? 1000 : 4 + roll(30);
	World rules;
	for (const auto& grid : from.grids) {
		if (grid.where == Where::Inventory && roll(2) == 0) continue;   // the charms want in there
		for (int y = 0; y < grid.height; ++y) for (int x = 0; x < grid.width; ++x) {
			Item junk = Thing({}, 1, 1);
			if (roll(holes) == 0 || rules.May(from, junk, {grid.where, grid.page, x, y}) != nullptr) continue;
			junk.spot = {grid.where, grid.page, x, y};
			from.items.push_back(junk);
		}
	}
	const bool all = roll(2) == 0;
	from.vault = true;
	for (auto& i : from.items) { i.vaultTakes = !i.charm && i.spot.where == Where::Body && (all || roll(6) != 0); i.vaultNot = "no"; }
	return true;
}

void BothRandom() {
	std::mt19937 rng(4);
	const auto   roll = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
	int plain = 0, used = 0, together = 0, charmStops = 0, vaultStops = 0, otherStops = 0, done = 0, undone = 0, broken = 0, lost = 0, bad = 0, again = 0, less = 0, stays = 0, wide = 0, lostCharms = 0, room = 0, more = 0;
	std::size_t pieces = 0;
	double worst = 0;
	for (int round = 0; round < 20000 && bad < 5; ++round) {
		State from;
		Build b;
		if (!Crammed(rng, from, b)) continue;
		int number = 0;
		for (auto& i : from.items) i.name = "Item " + std::to_string(++number) + ".";   // the dot: 1 is not a part of 12
		const auto start = std::chrono::steady_clock::now();
		const Plan p = MakePlan(from, b);
		worst = (std::max)(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
		const auto wrong = [&](const std::string& what) { ++bad; std::printf("charms and vault, round %d: %s\n", round, what.c_str()); Dump(from, b, p); };
		State without = from; without.vault = false;
		const Plan alone = MakePlan(without, b);
		if (alone.Ok()) { ++plain; if (!p.Ok() || !p.toVault.empty() || p.moves != alone.moves) { wrong("the vault is used, or the plan is another one, though there was room"); continue; } }
		else if (alone.noRoom && !MakePlan(from, b, true).Same(p)) wrong("asked for the second time it is another plan");
		if (!p.Ok()) {
			const auto& why = p.problems.front();
			(why.find("make some in your stash.") != std::string::npos ? charmStops : why.find("the vault can not take it") != std::string::npos ? vaultStops : otherStops)++;
			if (!p.moves.empty() || !p.toVault.empty()) wrong("a stop with moves");
			// nothing is said about room for a piece the vault would take
			if (why.find("make some in your inventory or stash") != std::string::npos && std::none_of(from.items.begin(), from.items.end(), [&](const Item& i) { return why.find(i.name) != std::string::npos && std::any_of(p.gear.begin(), p.gear.end(), [&](const Found& f) { return f.index >= 0 && from.items[static_cast<std::size_t>(f.index)].id == i.id; }); })) wrong("no room, but the vault takes it: " + why);
			continue;
		}
		if (!p.toVault.empty()) {
			++used;
			pieces += p.toVault.size();
			together += p.charms.comes + p.charms.shifts + static_cast<int>(p.charms.out.size()) > 0;
			for (const auto& [id, name] : p.toVault) {   // none of them was there for nothing
				State keep = from;
				for (auto& i : keep.items) if (i.id == id) i.vaultTakes = false;
				const Plan other = MakePlan(keep, b);
				less += other.Ok() && other.toVault.size() < p.toVault.size();
			}
			State end = from;
			for (const auto& m : p.moves) Set(end, m.item, m.to);
			World rules;
			bool  fits = false;
			for (const auto& i : end.items) if (i.spot.where == Where::Vault) for (const auto& g : end.grids) for (int y = 0; y < g.height; ++y) for (int x = 0; x < g.width; ++x) fits = fits || rules.May(end, i, {g.where, g.page, x, y}) == nullptr;
			room += fits;
		}
		const View view = MakeView(from, b, p);
		for (const auto& line : view.question) wide += Wide(line, AskSize) > AskWide;
		wide += view.question.size() > 4;
		World w; w.Start(from);
		w.whole = roll(3) != 0;
		w.ghosts = round % 3 == 0;
		w.unsure = round % 2 == 0;
		w.dice.seed(rng());
		const int kind = round % 4;   // 0 = all goes well, 1, 2 = refusals and lost answers, 3 = the loader loses things
		if (kind == 1 || kind == 2) { w.failAt = roll(static_cast<int>(p.moves.size()) + 3); w.failFor = 1 + roll(3); w.lies = roll(3) == 0; w.vaultBad = roll(3) == 0 ? 1 + roll(4) : 0; }
		if (kind == 3) { w.chaos = &rng; w.loses = round % 8 == 3; w.failAt = roll(static_cast<int>(p.moves.size()) + 3); w.failFor = 1 + roll(2); w.vaultBad = roll(4) == 0 ? 2 : 0; }
		const auto  out = Run(p, w);
		const State now = Whole(from, w);
		std::string all = out.text;
		for (const auto& line : Report(from, b, p, out)) all += "\n" + line;
		const auto has = [&](const std::string& text) { return all.find(text) != std::string::npos; };
		if (now.items.size() + w.gone.size() - w.nowhere.size() != from.items.size()) wrong("the number of items");
		if (w.vault.size() < 8 && w.gone.size() < 8) for (const auto& i : w.vault) if (!has(i.name)) wrong("a piece in the vault is not named\n" + all);
		if (out.end != End::Done && out.end != End::Nothing && out.vault.size() != w.vault.size()) wrong("not the pieces that are in the vault\n" + all);
		again += !w.again.empty();
		if (!w.gone.empty()) {
			++lost;
			if (out.end != End::Broken || !out.lost || w.after != 0 || has("Everything is as before") || has("Nothing is lost") || !has("missing: ")) wrong("the loss was not noticed, or something was moved after it\n" + all);
			for (const auto id : w.gone) for (const auto& i : from.items) if (i.id == id) { lostCharms += i.charm; if (w.gone.size() < 6 && !has(i.name)) wrong("not named: " + i.name + "\n" + all); }
		} else if (out.lost) wrong("nothing is lost\n" + all);
		else if (out.end == End::Done) { ++done; 
			auto text = Wrong(from, now, b, p);
			if (text == "a second plan is not empty") {   // with so little room another Equip can bring one charm more, but that must end, and put nothing more into the vault
				++more;
				State next = w.s;
				next.charmStrength = (std::max)(0, World::Promise(next) - w.lack);
				for (auto& i : next.items) i.vaultTakes = false;
				for (int k = 0; k < 4; ++k) for (const auto& m : MakePlan(next, b).moves) Set(next, m.item, m.to);
				if (MakePlan(next, b).Nothing()) text.clear();
			}
			if (!text.empty() || w.vault.size() != p.toVault.size()) wrong("done but wrong: " + text);
		}
		else if (out.end == End::Undone) { ++undone; if (!Same(now, from) || !w.vault.empty()) wrong("undone but different\n" + all); }
		else if (out.end == End::Broken) { ++broken; stays += !w.vault.empty(); }
		else if (!p.Nothing()) wrong("nothing?");
		if (kind == 0 && !p.Nothing() && out.end != End::Done) wrong("refused: " + w.why);
	}
	std::printf("charms and vault: %d plans without it, %d with it (%zu pieces, %d with charms that move, %d could have fewer, %d have room for one at the end); stops: %d charms, %d the vault says no, %d others; %d lines too wide\n", plain, used, pieces, together, less, room, charmStops, vaultStops, otherStops, wide);
	std::printf("charms and vault: %d done, %d back as before (%d with gear out of it again), %d not all back (%d with gear in it), %d with something gone (%d charms); slowest plan %.1f ms; %d need another Equip\n", done, undone, again, broken, stays, lost, lostCharms, worst, more);
	CHECK(bad == 0 && wide == 0 && less < 40 && more < 40);   // less: the look for a better way has a limit
	CHECK(used > 800 && together > 500 && done > 1000 && undone > 200 && again > 70 && lost > 200 && lostCharms > 50);
}

// All of it at once: charms, everything full, a vault, points that change or were all taken back, red and broken pieces, refusals, lost answers, a loader that
// loses things, a vault that says no for good, not yet, or hangs a piece on the cursor. World + vault + what is gone is always all there was.
void Together(int first = 0, int rounds = 6000) {   // "armory_tests together 0 60000" does more of them
	std::mt19937 rng;
	const auto   roll = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
	constexpr int W[] = {0, 2, 1, 2, 1, 2, 1, 1, 2, 2, 2, 1, 2}, H[] = {0, 2, 1, 3, 3, 3, 1, 1, 1, 2, 2, 3, 3};
	struct Count { int plans = 0, vault = 0, wakes = 0, three = 0, stops = 0, done = 0, undone = 0, back = 0, broken = 0, lost = 0, newRed = 0, stillRed = 0, most = 0, spoiled = 0, early = 0, once = 0, half = 0, halfVault = 0; } c;
	int    bad = 0, slowAt = 0;
	double slow = 0;
	for (int round = first; round < first + rounds && bad < 5; ++round) {
		rng.seed(20261230U + static_cast<unsigned>(round));
		State from = Base(roll(3) == 0 ? 0 : 10, 4);
		from.grids = {{Where::Inventory, 0, 10, 4}, {Where::Personal, 0, 4 + roll(12), 4 + roll(9)}, {Where::Shared, 0, 4 + roll(12), 4 + roll(9)}};
		from.weaponSet = roll(2);
		from.inventoryCounts = from.inventoryCounts || roll(2) == 0;
		State target = from;
		World rules;
		const auto lay = [&](State& st, Item i, std::initializer_list<Where> where) {
			for (int k = 0; k < 60; ++k) {
				const Spot to {*(where.begin() + roll(static_cast<int>(where.size()))), 0, roll(16), roll(13)};
				i.spot = {};
				if (rules.May(st, i, to) == nullptr) { i.spot = to; st.items.push_back(i); return true; }
			}
			return false;
		};
		const bool share = roll(3) != 0;
		for (State* st : {&from, &target}) {
			State& other = st == &from ? target : from;
			st->points.strength = 50 + roll(80); st->points.dexterity = 25 + roll(60); st->points.vitality = 400 - st->points.strength - st->points.dexterity;
			std::vector<int> bodies {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
			std::shuffle(bodies.begin(), bodies.end(), rng);
			int str = st->points.strength, dex = st->points.dexterity;
			for (const int body : bodies) {
				if (roll(4) == 0) continue;
				Item i = Thing(Bod(body), W[body], H[body]);
				const auto on = std::find_if(from.items.begin(), from.items.end(), [&](const Item& o) { return o.spot == Bod(body); });
				const bool stays = st == &target && share && roll(3) != 0 && on != from.items.end();
				if (stays) { i = *on; std::erase_if(target.items, [&](const Item& o) { return o.id == i.id; }); }
				else {
					if (roll(4) == 0) { i.key.seed = 0; i.key.code = static_cast<std::uint32_t>(10 * i.width + i.height); i.key.sum = static_cast<std::uint32_t>(i.id); }
					if (roll(3) == 0) i.needStrength = str - roll(12);
					if (roll(4) == 0) i.needDexterity = dex - roll(12);
					if (roll(3) == 0) i.givesStrength = 5 + roll(30);
					if (roll(5) == 0) i.givesDexterity = 5 + roll(20);
					if (!lay(other, i, {Where::Personal, Where::Shared, Where::Inventory})) continue;
				}
				if (Pretend::InUse(*st, body)) { str += i.givesStrength; dex += i.givesDexterity; }
				i.spot = Bod(body);
				st->items.push_back(i);
			}
		}
		if (roll(2) == 0) for (int k = roll(30); k > 0; --k) {
			Item i = Charm({}, 1 + roll(3), roll(5) == 0 ? roll(15) : 0);
			if (roll(8) == 0) i = Only(i, 380 + static_cast<std::uint32_t>(roll(3)));
			if (from.pageThere) (void)lay(from, i, {Where::Inventory, Where::Page, Where::Page, Where::Personal, Where::Shared}); else (void)lay(from, i, {Where::Inventory, Where::Personal, Where::Shared});
			if (roll(3) != 0) { if (from.pageThere) (void)lay(target, i, {Where::Inventory, Where::Page, Where::Page}); else (void)lay(target, i, {Where::Inventory}); }
		}
		if (roll(5) != 0) {
			const int holes = 3 + roll(60);
			for (const auto& g : from.grids) for (int y = 0; y < g.height; ++y) for (int x = 0; x < g.width; ++x) {
				Item junk = Thing({}, 1, 1);
				if (roll(holes) == 0 || rules.May(from, junk, {g.where, g.page, x, y}) != nullptr) continue;
				junk.spot = {g.where, g.page, x, y};
				from.items.push_back(junk);
			}
		}
		const Build b = Saved(target);
		from.charmStrength = target.charmStrength = World::Promise(from);
		World marks; marks.Start(from);
		Pretend::LookAgain(from, marks.FromCharms(from));
		const int kindOf = roll(4);
		if (kindOf == 0) {   // all points were taken back, and often given out again since: the marks stay
			const Points had = from.points;
			from.freeStats += had.strength - from.least[0] + had.dexterity - from.least[2] + had.vitality - from.least[3];
			from.points.strength = from.least[0]; from.points.dexterity = from.least[2]; from.points.vitality = from.least[3];
			Pretend::LookAgain(from, marks.FromCharms(from));
			if (roll(3) == 0) { from.points = had; from.freeStats = 0; }
			if (roll(3) == 0) from.freeStats += 400;
		}
		from.freePoints = roll(3) == 0;
		if (roll(3) == 0) for (auto& i : from.items) if (!i.charm && i.spot.where == Where::Body && roll(5) == 0) i.broken = true;
		if (roll(12) == 0) from.potionsInUpperRows = true;
		const bool all = roll(2) == 0;
		from.vault = roll(8) != 0;
		for (auto& i : from.items) { i.vaultTakes = from.vault && !i.charm && i.spot.where == Where::Body && (all || roll(6) != 0) && !(from.potionsInUpperRows && i.spot.x == 8); i.vaultNot = "no"; }
		int number = 0;
		for (auto& i : from.items) i.name = "Item " + std::to_string(++number) + ".";

		const auto start = std::chrono::steady_clock::now();
		const Plan p = MakePlan(from, b);
		if (const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); ms > slow) { slow = ms; slowAt = round; }
		const auto wrong = [&](const std::string& what) { ++bad; std::printf("together, round %d: %s\n", round, what.c_str()); Dump(from, b, p); };
		State without = from; without.vault = false;
		if (const Plan alone = MakePlan(without, b); alone.Ok() && (alone.moves != p.moves || !p.toVault.empty())) { wrong("the vault is used, or the plan is another one, though there was room"); continue; }
		if (!p.Ok()) { ++c.stops; if (!p.moves.empty() || !p.toVault.empty()) wrong("a stop with moves"); continue; }
		if (p.Nothing()) continue;
		++c.plans;
		const bool wakes = std::any_of(p.moves.begin(), p.moves.end(), [](const Move& m) { return m.wake; });
		c.vault += !p.toVault.empty(); c.wakes += wakes; c.three += wakes && !p.toVault.empty();
		for (std::size_t i = 0; i < p.moves.size(); ++i) {
			const Move& m = p.moves[i];
			if (!m.wake) continue;
			const bool off = m.from.where == Where::Body, pair = off ? i + 1 < p.moves.size() && p.moves[i + 1].item == m.item && p.moves[i + 1].wake && p.moves[i + 1].to == m.from && p.moves[i + 1].from == m.to : i > 0 && p.moves[i - 1].item == m.item && p.moves[i - 1].wake;
			if (!pair || m.to.where == Where::Vault || m.from.where == Where::Vault || p.toVault.count(m.item) != 0) wrong("off and on again is no pair, or goes through the vault");
		}
		World w; w.Start(from);
		w.whole = roll(3) != 0; w.ghosts = round % 3 == 0; w.unsure = round % 2 == 0; w.dice.seed(rng()); w.spoils = round % 7 == 0;
		const int kind = round % 5;   // 0 = all goes well, 1 to 3 = refusals, lost answers, an odd vault, 4 = the loader loses things
		const int most = static_cast<int>(p.moves.size()) + 6;
		if (kind >= 1 && kind <= 3) { w.failAt = roll(most); w.failFor = 1 + roll(3); w.lies = roll(3) == 0; w.vaultBad = kind == 1 ? 0 : roll(2) == 0 ? 1 + roll(4) : 0; }
		if (kind == 4) { w.chaos = &rng; w.loses = roll(2) == 0; w.failAt = roll(most); w.failFor = 1 + roll(2); w.vaultBad = roll(3) == 0 ? 2 : 0; }
		const auto  out = Run(p, w);
		const State now = Whole(from, w);
		std::string text = out.text;
		for (const auto& line : Report(from, b, p, out)) text += "\n" + line;
		const auto has = [&](const std::string& what) { return text.find(what) != std::string::npos; };
		c.most = (std::max)(c.most, w.steps + w.vaultSteps);
		if (w.steps + w.vaultSteps > 12 * static_cast<int>(p.moves.size()) + 150) wrong("steps without an end");
		if (now.items.size() + w.gone.size() - w.nowhere.size() != from.items.size()) wrong("the number of items");
		std::set<std::uint64_t> ids;
		for (const auto& i : now.items) if (!ids.insert(i.id).second) wrong("one item two times");
		if (w.vault.size() < 6 && w.gone.size() < 6) for (const auto& i : w.vault) if (!has(i.name)) wrong("a piece in the vault is not named\n" + text);
		if (out.end != End::Done && out.vault.size() != w.vault.size()) wrong("not the pieces that are in the vault\n" + text);
		const auto reds = Pretend::Reds(now), redWas = Pretend::Reds(from);
		if (!w.gone.empty()) {
			++c.lost;
			if (out.end != End::Broken || !out.lost || w.after != 0 || has("Everything is as before") || has("Nothing is lost") || !has("missing: ")) wrong("the loss was not noticed, or something was moved after it\n" + text);
		} else if (w.spoiled > 0) {
			++c.spoiled;
			if (out.end != End::Broken || !out.lost || w.after != 0 || has("Nothing is lost") || !has("came back out of the vault without all that was in its sockets")) wrong("a rune is missing, and that is not said, or something was moved after it\n" + text);
		} else if (out.lost) wrong("nothing is lost\n" + text);
		else if (out.end == End::Done) {
			++c.done;
			bool wears = w.vault.size() == p.toVault.size();
			for (const auto& g : b.gear) wears = wears && std::any_of(now.items.begin(), now.items.end(), [&](const Item& i) { return i.spot == Bod(g.body) && SameItem(i.key, g.key); });
			for (const auto& i : now.items) if (i.spot.where == Where::Body && std::none_of(b.gear.begin(), b.gear.end(), [&](const SavedItem& g) { return g.body == i.spot.x; })) wears = false;
			if (!wears || !(w.s.points == b.points)) wrong("done, and it is not the build\n" + text);
			if (out.red.size() != reds.size()) wrong("done, and red ones are not named\n" + text);
			c.stillRed += !reds.empty();
		} else if (out.end == End::Undone) {
			++c.undone; c.back += !w.again.empty();
			if (!Same(now, from) || !w.vault.empty()) wrong("undone but different\n" + text);
			const bool more = !std::includes(redWas.begin(), redWas.end(), reds.begin(), reds.end());
			c.newRed += more;
			if (more && !w.again.empty() && !has("Red now: ")) wrong("other pieces are red after the vault, and nobody says it\n" + text);
			if (!w.idle.empty() && !has("Take a worn piece off and put it on again") && !has("Red now: ")) wrong("a piece out of the vault is worn and not counted, and nobody says it\n" + text);
			c.early += more && kind == 1 && w.failFor == 1 && w.again.empty() && p.stir.item != 0;
		} else if (out.end == End::Broken) ++c.broken;
		else wrong("nothing?");
		// The points go down, worn gear changes, so a piece turns red, and then a charm brings the strength back: the plan counts that piece, the game not before worn
		// gear changes again. Rare, with charms only, and all goes back but a broken piece
		if (kind == 0 && out.end != End::Done) { ++c.early; if ((out.end != End::Undone && std::none_of(from.items.begin(), from.items.end(), [](const Item& i) { return i.broken; })) || p.charms.comes + p.charms.shifts + static_cast<int>(p.charms.out.size()) == 0) wrong("refused: " + w.why + "\n" + text); }
		if (kind == 1 && w.failFor == 1 && !w.lies && out.end != End::Done && redWas.empty() && std::none_of(from.items.begin(), from.items.end(), [](const Item& i) { return i.broken; })) {
			++c.once;
			if (out.end == End::Broken) { ++c.half; c.halfVault += !p.toVault.empty(); if (rounds == 1) std::printf("not all back, round %d vault %zu: %s\n", round, p.toVault.size(), text.c_str()); }
		}
	}
	std::printf("together: %d plans, %d with the vault, %d with pieces off and on, %d with both, %d stops; %d done (%d with something red), %d as before (%d with gear out of the vault, %d with other red ones), %d not all back, %d with something gone, %d with a rune missing; %d steps at the most; refused once, nothing red or broken before: %d, not all back %d (%d with the vault); %d times too early; slowest plan %.1f ms (round %d)\n", c.plans, c.vault, c.wakes, c.three, c.stops, c.done, c.stillRed, c.undone, c.back, c.newRed, c.broken, c.lost, c.spoiled, c.most, c.once, c.half, c.halfVault, c.early, slow, slowAt);
	CHECK(bad == 0 && c.early * 1000 <= c.plans + 1000);
	CHECK(rounds < 6000 || (c.vault > 1000 && c.three > 70 && c.back > 150 && c.lost > 70 && c.undone > 500 && c.spoiled > 5));
}

// Every line has to fit its box, with the largest numbers there can be: the question (four lines and the warning), page Gear, the note.
void Lines() {
	const auto fits = [](const std::string& text, int size, int room) { if (Wide(text, size) > room) std::printf("  %d wide: %s\n", Wide(text, size), text.c_str()); return Wide(text, size) <= room; };
	const auto rows = [](const std::string& text, int size, int room) {   // so many lines the game makes of it
		int  lines = 1;
		std::string line;
		for (std::size_t at = 0; at < text.size();) {
			const std::size_t end = (std::min)(text.find(' ', at), text.size());
			const std::string word = text.substr(at, end - at), next = line.empty() ? word : line + " " + word;
			if (Wide(next, size) > room) { ++lines; line = word; } else line = next;
			at = end + 1;
		}
		return lines;
	};
	constexpr int Most = 188;   // of these digits the widest
	for (const int n : {0, 1, Most}) for (int i = 1; i < 8; ++i) for (const bool gear : {true, false}) {
		if (!gear && (n == 0 || (i & 1) != 0)) continue;   // charms never go into the inventory
		const auto text = OldGearText((i & 1) != 0, (i & 2) != 0, (i & 4) != 0, 0, n, gear);
		CHECK(fits(text, AskSize, AskWide) && rows(text, 22, 472) <= 2);
	}
	for (const int vault : {1, 12}) for (const int n : {0, 1, Most}) for (int i = 0; i < 8; ++i) for (const bool gear : {true, false}) {   // and with the vault
		if ((!gear && (n == 0 || (i & 1) != 0)) || (n > 0 && (i & 6) == 0)) continue;
		const auto text = OldGearText((i & 1) != 0, (i & 2) != 0, (i & 4) != 0, vault, n, gear);
		CHECK(fits(text, AskSize, AskWide) && rows(text, 22, 472) <= 2 && text.find("vault") != std::string::npos);
	}
	CHECK(OldGearText(true, true, true, 3, 5, true) == "3 old pieces: vault. Rest: inventory, stashes." && OldGearText(false, true, true, 1, 2, false) == "1 old piece: vault. Charms: both stashes.");
	CHECK(OldGearText(true, true, true, 0, 5, true) == "Old ones: inventory, stash and shared stash." && OldGearText(false, true, false, 0, 1, false) == "1 charm goes into your stash." && OldGearText(false, true, true, 0, 2, false) == "2 charms: stash and shared stash.");
	for (const int pieces : {0, 1, 12}) for (const int missing : {0, 1, Most}) for (const int noRoom : {0, 1, Most}) for (const int twins : {0, 1, Most}) {
		CharmsView c;
		c.missing = missing; c.noRoom = noRoom; c.twins = twins;
		const auto text = WarningText(pieces, c);
		CHECK(text.empty() == (pieces + missing + noRoom + twins == 0));
		CHECK(fits(text, AskSize, AskWide) && fits(CharmsWarn(c), 20, 482) && (!c.Warns() || fits(text, 18, 630)));
		if (pieces > 0 && noRoom + twins > 0) CHECK(text.find(" and " + std::to_string(missing + noRoom + twins) + " charm") != std::string::npos);
		c.comes = Most; c.out = Most;
		CHECK(fits(CharmsMove(c, false), 20, 482));
		View v; v.there = true; v.charms = c; v.charms.known = true;
		char colour = 0;
		CHECK(rows(CharmNote(v, colour), 20, 620) <= 2);
		v.charms.shifts = c.shifts = Most;
		CHECK(rows(CharmNote(v, colour), 20, 620) <= 2 && fits(CharmsMove(c, false), 20, 482));
		CHECK(fits("188 charms come back, 188 change places.", AskSize, AskWide));
	}
	// all of it at once: 12 pieces and 60 charms come, others go out, points change, a token is paid
	State s = Base(10, 12);
	s.grids = {{Where::Inventory, 0, 10, 4}, {Where::Personal, 0, 16, 13}, {Where::Shared, 0, 16, 13}};
	s.points.strength += 5; s.points.vitality -= 5; s.materials = 1234;
	for (int body = 1; body <= 12; ++body) { s.items.push_back(Thing(Bod(body), 1, 4)); s.items.push_back(Thing({Where::Shared, 0, body, 0}, 1, 4)); }
	for (int i = 0; i < 60; ++i) { s.items.push_back(Charm(Pag(i % 10, i / 10), 1)); s.items.push_back(Charm(Own(i % 16, i / 16), 1)); }
	State t = s;
	t.points = Base().points;
	for (std::size_t i = 0; i + 1 < t.items.size(); i += 2) std::swap(t.items[i].spot, t.items[i + 1].spot);
	Build b = Saved(t);
	b.charms.list.push_back(b.charms.list.back()); b.charms.list.back().item.key.seed = 5; b.charms.list.back().y = 11;   // one that is nowhere
	const Plan p = MakePlan(s, b);
	const View v = MakeView(s, b, p);
	CHECK(p.Ok() && v.warning == "1 charm was not found." && v.question == (std::vector<std::string> {"12 pieces and 60 charms go on.", v.old, "Your points are set as saved.", "Uses 1 Token of Absolution. You have 1234."}) && v.old.rfind("Old ones: ", 0) == 0);
	World w; w.Start(s);
	CHECK(Run(p, w).end == End::Done && w.s.materials == 1233);
	// and every question of the random characters
	std::mt19937 rng(7);
	int bad = 0, tokens = 0;
	for (int round = 0; round < 6000; ++round) {
		State from;
		Build build;
		if (!Character(rng, from, build)) continue;
		const Plan plan = MakePlan(from, build);
		const View view = MakeView(from, build, plan);
		if (!view.canWear) { bad += !view.question.empty(); continue; }
		bool good = view.question.size() <= 4 && fits(view.warning, AskSize, AskWide);
		for (const auto& line : view.question) good = good && fits(line, AskSize, AskWide);
		const bool token = !view.question.empty() && view.question.back().rfind("Uses 1 Token", 0) == 0;
		tokens += token;
		if (!good || token != (plan.token != Token::None) || view.warning.empty() != (plan.missing == 0 && !plan.charms.Warns()) || (!view.old.empty() && view.question.size() > 1 && std::count(view.question.begin(), view.question.end(), view.old) != 1)) ++bad;
	}
	CHECK(bad == 0 && tokens > 200);
}

}  // namespace

void CharmTests(int& checked, int& failed, int first, int rounds) {   // rounds > 0: only the last one
	if (rounds > 0) { Together(first, rounds); checked += Checked; failed += Failed; return; }
	Text(); Large(); Rules(); RoomRules(); Circles(); Strength(); RedUntilTheNextLook(); Uniques(); Random(); Loss(); Looks(); Lines(); PageCells(); Alike(); Crowded(); Needy(); Both(); BothRandom(); Together();
	checked += Checked;
	failed += Failed;
}
