// Skorbis QoL Bundle - offline tests of the Armory window with a controller (armory_pad.h): no game, no SDK.
#include "../src/armory_pad.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <utility>

using namespace Armory;
using namespace Armory::Pad;

namespace {

constexpr std::array Overs {Over::Nothing, Over::Question, Over::Menu, Over::Name};

int Checks = 0, Failed = 0;
void Check(bool ok, const std::string& what) {
	++Checks;
	if (ok) return;
	++Failed;
	std::printf("FAILED: %s\n", what.c_str());
}

using Kind = Presses::Kind;
constexpr std::array<std::uint32_t, 16> All {Up, Down, Left, Right, Start, Select, StickL, StickR, LB, RB, LT, RT, Armory::Pad::A, B, X, Y};

auto States() -> std::vector<Situation> {
	std::vector<Situation> out;
	for (const bool open : {false, true}) for (const Over over : Overs) for (const bool hand : {false, true}) for (int p = 0; p < Pages; ++p)
		for (const Focus f : {Focus::None, Focus::Ours, Focus::Item, Focus::Other}) out.push_back({open, over, hand, static_cast<Page>(p), f});
	return out;
}
auto At(Focus f, Page page = Page::Stats, Over over = Over::Nothing, bool hand = false) -> Situation { return {true, over, hand, page, f}; }

// Every place is reached from every other one, each has a way out to the right, and nothing leads to a place that is not there. The number of places
auto Walk(const std::string& what, const Choice& look, const View& view) -> std::set<std::string> {
	const std::string first = First(look, view);
	std::set<std::string>    seen {first};
	std::vector<std::pair<std::string, std::string>> steps;
	std::vector<std::string> todo {first};
	Check(There(look, view, first), what + ": the first place is not there");
	const auto plain = [&](const std::string& at) {   // an item is one place, whichever of its cells the mark came to
		if (OnNote(at)) return std::string(Note);
		const InCell all = Whole(view, CellOf(at));
		return all.box >= 0 ? NameOf(all.box, all.x, all.y) : at;
	};
	while (!todo.empty()) {
		const auto at = todo.back();
		todo.pop_back();
		std::string right = at;   // held to the right it always ends in the inventory
		for (int n = 0; n < 60 && right != ToInventory; ++n) right = Next(look, view, right, Right);
		Check(right == ToInventory, what + ": no way out to the right from " + at);
		for (const int way : {Up, Down, Left, Right}) {
			const auto to = Next(look, view, at, way);
			if (to.empty()) continue;
			if (to == ToInventory) { Check(way == Right, what + ": only right leads out, " + at); continue; }
			Choice there = look;
			if (const int face = NumberOf(OnNote(to) ? FromOf(to) : to, "SkmMer"); face >= 0) there.merc = face;   // it is picked by going there
			Check(There(there, view, to) && Keep(there, view, to) == to, what + ": " + at + " leads to " + to + ", which is not there");
			steps.emplace_back(at, to);
			if (seen.insert(to).second) todo.push_back(to);
		}
	}
	std::set<std::string> places;
	for (const auto& at : seen) places.insert(plain(at));
	// from each of them all the others
	std::map<std::string, std::size_t> state, place;
	for (const auto& at : seen) state.emplace(at, state.size());
	for (const auto& at : places) place.emplace(at, place.size());
	std::vector<std::vector<std::size_t>> next(state.size());
	std::vector<std::size_t>              is(state.size());
	for (const auto& [from, to] : steps) next[state[from]].push_back(state[to]);
	for (const auto& [at, n] : state) is[n] = place[plain(at)];
	for (std::size_t start = 0; start < next.size(); ++start) {
		std::vector<char>        been(next.size()), found(place.size());
		std::vector<std::size_t> open {start};
		std::size_t              many = 0;
		been[start] = 1;
		while (!open.empty()) {
			const auto at = open.back();
			open.pop_back();
			if (std::exchange(found[is[at]], static_cast<char>(1)) == 0) ++many;
			for (const auto to : next[at]) if (std::exchange(been[to], static_cast<char>(1)) == 0) open.push_back(to);
		}
		Check(many == place.size(), what + ": not every place is reached from every other one");
	}
	return places;
}

auto OneView() -> View {
	View view;
	view.number = 1; view.picked = 0; view.there = true;
	view.tabs[0] = {true, true, "Build", -1};
	view.charms.known = true;
	return view;
}
auto SomeMercs(int count, bool known) -> std::shared_ptr<const MercLook> {
	auto set = std::make_shared<MercSet>();
	set->kept = Kept::Good;
	set->mercs.resize(static_cast<std::size_t>(count));
	for (auto& merc : set->mercs) merc.known = known;
	auto look = std::make_shared<MercLook>();
	look->set = std::move(set);
	return look;
}

void FewPlaces() {   // the game's own mercenary has four places, the Merc Bundle's seven at first: the mark never stops on bare stone
	Choice look;
	look.page = Page::Mercenaries;
	for (const std::vector<int>& gone : {std::vector<int> {2, 6, 7}, {2, 6, 7, 8, 9, 10}, {}}) {
		View view = OneView();
		auto mercs = std::make_shared<MercLook>(*SomeMercs(2, true));
		for (const int body : gone) mercs->has[static_cast<std::size_t>(body)] = false;
		view.mercs = mercs;
		const auto spots = Walk("mercenaries with fewer places", look, view);
		Check(spots.size() == 22 - 2 * gone.size(), "every place that is there and its line, and the two portraits: " + std::to_string(spots.size()));
		for (const int body : gone) Check(std::none_of(spots.begin(), spots.end(), [&](const auto& at) { return at == "SkmCell" + std::to_string(body); }), "no way to a place that is not there");
	}
}

void Ways_() {
	FewPlaces();
	Choice look;
	for (const bool note : {false, true}) {
		View view = OneView();
		if (note) view.missing = 1;
		const std::size_t more = note ? 1 : 0;
		look.page = Page::Gear;
		Check(Walk("gear", look, view).size() == 22 + more, "gear: 10 places of the doll, 12 lines");
		{
			View empty = view;
			empty.there = false;
			empty.tabs[0] = {};
			Check(Walk("an empty tab", look, empty).size() == 10 && Keep(look, empty, "SkaRow4") == "SkaCell1", "an empty tab has no list");
			const auto line = LineFor(look, empty, Focus::Ours, false, Over::Nothing);
			Check(line.canSave && !line.used, "an empty tab can be saved, not renamed");
		}
		for (const Page page : {Page::Stats, Page::Skills}) {
			look.page = page;
			const auto all = Walk("points", look, view);
			Check(all.size() == 1 + more && all.count(Nowhere) == 1, "stats and skills: nothing but the note");
		}
		look.page = Page::Mercenaries;
		for (int count = 0; count <= MostMercs; ++count) for (const bool known : {false, true}) for (look.merc = 0; look.merc < (std::max)(1, count); ++look.merc) {
			view.mercs = SomeMercs(count, known);
			Check(Walk("mercenaries", look, view).size() == static_cast<std::size_t>(count == 0 ? 1 : 10 + count + (known ? 10 : 0)) + more, "mercenaries: every portrait, place and line");
		}
		look.merc = 0;
		// charm boxes of every kind: any size, any number of charms, other things between them, one box missing
		std::srand(7);
		look.page = Page::Inventory;
		for (int round = 0; round < 600; ++round) {
			View bags = view;
			CharmsView& c = bags.charms;
			for (std::size_t b = 0; b < 2; ++b) if (std::rand() % 8 != 0) { c.width[b] = 1 + std::rand() % 16; c.height[b] = 1 + std::rand() % 12; }
			const int fill = std::rand() % 3 == 0 ? 400 : std::rand() % 60;   // 400 = crowded
			std::set<std::string> taken;
			for (int n = 0; n < fill; ++n) {
				CharmCell one;
				one.box = std::rand() % 2;
				const auto b = static_cast<std::size_t>(one.box);
				one.other = one.box == 0 && std::rand() % 5 == 0;
				one.slot.item.width  = one.other ? 1 + std::rand() % 2 : 1;
				one.slot.item.height = 1 + std::rand() % 3;
				if (c.width[b] < one.slot.item.width || c.height[b] < one.slot.item.height) continue;
				one.x = std::rand() % (c.width[b] - one.slot.item.width + 1);
				one.y = std::rand() % (c.height[b] - one.slot.item.height + 1);
				std::vector<std::string> cells;
				for (int x = 0; x < one.slot.item.width; ++x) for (int y = 0; y < one.slot.item.height; ++y) cells.push_back(NameOf(one.box, one.x + x, one.y + y));
				if (std::any_of(cells.begin(), cells.end(), [&](const std::string& cell) { return taken.count(cell) != 0; })) continue;
				taken.insert(cells.begin(), cells.end());
				c.cells.push_back(one);
			}
			const auto reached = Walk("inventory", look, bags);
			std::set<std::string> items;
			for (const auto& at : reached) items.insert(at);
			for (const auto& one : c.cells) Check(items.count(NameOf(one.box, one.x, one.y)) == 1, "a charm that can not be reached");
		}
	}
	const auto way = [](Page page, const char* at, int w, const char* to) {
		View view = OneView();
		view.mercs = SomeMercs(3, true);
		view.charms.width = {10, 10}; view.charms.height = {6, 12};
		CharmCell grand; grand.box = 1; grand.x = 2; grand.y = 1; grand.slot.item.width = 1; grand.slot.item.height = 3;
		view.charms.cells = {grand};
		Choice c;
		c.page = page; c.merc = 1;
		const auto is = Next(c, view, at, w);
		Check(is == to, std::string(at) + " " + std::to_string(w) + " should be " + to + ", is " + is);
	};
	const auto gear = [&](const char* at, int w, const char* to) { way(Page::Gear, at, w, to); };
	gear("SkaCell4", Right, "SkaCell3"); gear("SkaCell3", Right, "SkaCell5"); gear("SkaCell1", Left, "SkaCell4"); gear("SkaCell1", Right, "SkaCell2"); gear("SkaCell2", Right, "SkaCell5");
	gear("SkaCell10", Right, "SkaCell6"); gear("SkaCell6", Right, "SkaCell8"); gear("SkaCell8", Right, "SkaCell7"); gear("SkaCell7", Right, "SkaCell9"); gear("SkaCell6", Up, "SkaCell3");
	gear("SkaCell2", Down, "SkaCell7"); gear("SkaCell5", Down, "SkaCell9"); gear("SkaCell4", Down, "SkaCell10"); gear("SkaCell5", Right, ToInventory); gear("SkaCell9", Right, ToInventory);
	gear("SkaCell10", Down, "SkaRow0"); gear("SkaCell8", Down, "SkaRow0"); gear("SkaCell7", Down, "SkaRow6"); gear("SkaCell9", Down, "SkaRow6"); gear("SkaRow0", Up, "SkaCell10"); gear("SkaRow6", Up, "SkaCell9");
	gear("SkaRow2", Right, "SkaRow8"); gear("SkaRow8", Left, "SkaRow2"); gear("SkaRow11", Right, ToInventory); gear("SkaRow11", Down, ""); gear("SkaRow5", Down, ""); gear("SkaRow0", Left, ""); gear("SkaCell4", Left, "");
	const auto merc = [&](const char* at, int w, const char* to) { way(Page::Mercenaries, at, w, to); };
	merc("SkmCell1", Up, ""); merc("SkmMer0", Up, "SkmCell8"); merc("SkmRow9", Down, "SkmMer1"); merc("SkmMer1", Left, "SkmMer0"); merc("SkmMer2", Right, ToInventory); merc("SkmMer0", Down, ""); merc("SkmCell5", Right, "SkmRow3"); merc("SkmCell9", Right, "SkmRow9");
	merc("SkmRow0", Up, ""); merc("SkmRow3", Left, "SkmCell5"); merc("SkmRow9", Left, "SkmCell9"); merc("SkmRow4", Right, ToInventory); merc("SkmCell8", Down, "SkmMer1");
	const auto bags = [&](const char* at, int w, const char* to) { way(Page::Inventory, at, w, to); };
	bags("SkaGrC0.9.4", Right, "SkaGrC1.0.4"); bags("SkaGrC1.0.9", Left, "SkaGrC0.9.5"); bags("SkaGrC1.9.2", Right, ToInventory); bags("SkaGrC1.1.3", Right, "SkaGrC1.2.3"); bags("SkaGrC1.2.3", Right, "SkaGrC1.3.3");
	bags("SkaGrC1.2.3", Up, "SkaGrC1.2.0"); bags("SkaGrC1.2.1", Down, "SkaGrC1.2.4"); bags("SkaGrC0.0.0", Left, ""); bags("SkaGrC0.0.5", Down, "");
	{   // another build, another look: the mark stays while its place is there, and never stands on nothing
		View view = OneView();
		Choice c;
		view.missing = 1;
		const std::string note = Next(c, view, "SkaRow5", Down);
		Check(OnNote(note) && Next(c, view, note, Up) == "SkaRow5" && Keep(c, view, note) == note, "down to the note and back");
		view.missing = 0;
		Check(Keep(c, view, note) == "SkaRow5" && Keep(c, view, "SkaCell7") == "SkaCell7" && Keep(c, view, "") == "SkaCell1", "the note has nothing more to say");
		c.page = Page::Mercenaries;
		Check(Keep(c, view, "SkmRow3") == "SkmRow3", "the mercenaries are being read");
		view.mercs = SomeMercs(2, true);
		c.merc = 1;
		Check(Keep(c, view, "SkmMer4") == "SkmMer1" && Keep(c, view, "SkmRow3") == "SkmRow3" && Keep(c, view, Nowhere) == "SkmCell1", "other mercenaries");
		view.mercs = SomeMercs(2, false);
		Check(Keep(c, view, "SkmRow3") == "SkmCell1", "no list");
		view.mercs = SomeMercs(0, true);
		Check(Keep(c, view, "SkmCell3") == Nowhere, "no mercenary");
		c.page = Page::Inventory;
		view.charms.width = {0, 5}; view.charms.height = {0, 4};
		Check(Keep(c, view, "SkaGrC0.3.2") == "SkaGrC1.0.0" && Keep(c, view, "SkaGrC1.4.3") == "SkaGrC1.4.3" && Keep(c, view, "SkaGrC1.5.3") == "SkaGrC1.0.0", "smaller boxes");
	}
}

// The way of the player's thumb must not surprise: a step to the right goes to the right on the picture, and so on
void Directions() {
	struct At { int x, y; };
	const View view = OneView();
	std::map<std::string, At> at {{"SkaCell1", {600, 368}}, {"SkaCell2", {789, 487}}, {"SkaCell3", {600, 659}}, {"SkaCell4", {225, 513}}, {"SkaCell5", {978, 513}}, {"SkaCell6", {414, 900}}, {"SkaCell7", {789, 900}},
		{"SkaCell8", {600, 900}}, {"SkaCell9", {978, 851}}, {"SkaCell10", {225, 851}}};
	for (int i = 0; i < 12; ++i) at["SkaRow" + std::to_string(i)] = {i < 6 ? 490 : 1250, 1020 + i % 6 * 46};
	for (const auto& [from, p] : at) for (const int way : {Up, Down, Left, Right}) {
		const auto to = Next({}, view, from, way);
		if (to.empty() || to == ToInventory) continue;
		const At q = at[to];
		Check(way == Up ? q.y < p.y : way == Down ? q.y > p.y : way == Left ? q.x < p.x : q.x > p.x, from + " " + std::to_string(way) + " goes the wrong way: " + to);
	}
}

void Buttons() {
	const auto states = States();
	for (const auto& s : states) for (const auto code : All) for (const std::uint32_t remap : {0U, code, static_cast<std::uint32_t>(X), static_cast<std::uint32_t>(RT), static_cast<std::uint32_t>(Armory::Pad::A)}) {
		Presses hands;
		const auto down = hands.Press(Kind::Down, code, remap, s);
		const bool plain = remap == 0 || remap == code, over = s.over != Over::Nothing, beside = s.focus == Focus::Item || s.focus == Focus::Other;
		const bool first = s.page == Page::Gear, last = s.page == Page::Skills;
		const std::string name = std::to_string(code) + " as " + std::to_string(remap) + (s.open ? " open" : " closed") + " over " + std::to_string(static_cast<int>(s.over)) + (s.hand ? " hand" : "") + " page " + std::to_string(static_cast<int>(s.page)) + " focus " + std::to_string(static_cast<int>(s.focus));
		if (!s.open) Check(!down.ours && down.act == Act::Nothing, name + ": a closed window takes a button");
		if (s.open && ((code | remap) & (X | LT | RT)) != 0) Check(down.ours, name + ": the game gets X, LT or RT");
		if (s.open && over) Check(down.ours, name + ": not everything is ours while something is asked");
		if (s.open && s.over == Over::Question) Check(down.act == Act::Nothing || (code == Armory::Pad::A && down.act == Act::Yes) || (code == B && down.act == Act::No), name + ": what does that button do in a question");
		if (s.over != Over::Question) Check(down.act != Act::Yes && down.act != Act::No, name + ": an answer without a question");
		if (s.open && s.over != Over::Nothing && plain && (code & (LT | RT | Start | Select | StickL | StickR)) != 0) Check(down.act == Act::Nothing, name + ": those do nothing while something is asked");
		if (!over && down.ours) Check(down.act < Act::Yes, name + ": an act of a question on the page");
		if (over && down.ours) Check(down.act == Act::Nothing || down.act == Act::Step || down.act >= Act::Yes, name + ": an act of the page under a question");
		if (!down.ours) Check(down.act == Act::Nothing || (code == B && down.act == Act::GameCloses), name + ": acts on a button of the game");
		if (s.open && !over && !beside && (code & Ways) != 0) Check(down.ours, name + ": a way of the D-pad reaches the game, a potion is gone");
		if (s.open && !over && plain) {
			if (code == LB || code == RB) Check(down.ours == !((code == LB && first) || (code == RB && last)), name + ": LB and RB are the game's only at the two ends");
			if (code == B) Check(down.ours == s.hand && down.act == (s.hand ? Act::Close : beside ? Act::Nothing : Act::GameCloses), name + ": B");
			if (beside && (code & (Never | LB | RB | B)) == 0) Check(!down.ours, name + ": the inventory's buttons");
			if (!beside && (code & (Ways | Armory::Pad::A | Y | StickL | StickR)) != 0) Check(down.ours, name + ": our buttons");
			if (code == Start || code == Select) Check(!down.ours, name + ": the game's buttons");
		}
		// whoever took the press gets the rest of it, whatever happens in between
		for (const auto& later : states) for (const Kind end : {Kind::Up, Kind::Cancel}) {
			Presses h = hands;
			const bool runs = (code & Ways) != 0 && Takes(code, later);   // a way of the game that is held until the focus is here: its repeats end, its release stays the game's
			const auto more = h.Press(Kind::Repeat, code, code, later);
			const bool same = more.ours == (down.ours || runs) && more.act == Act::Nothing;
			const auto up = h.Press(end, code, code, later);
			if (!same || up.ours != down.ours || up.act != Act::Nothing || h.Holds() || h.Way() != 0 || h.Press(end, code, code, later).ours) Check(false, name + ": the rest of a press");
			++Checks;
		}
	}
	// a button that opened the window: its press went to the game, its release too, the other ones do not change that
	Presses hands;
	const Situation closed {}, open = At(Focus::Ours);
	Check(!hands.Press(Kind::Down, RB, RB, closed).ours, "closed: RB is the game's");
	Check(hands.Press(Kind::Down, LB, LB, open).ours && !hands.Press(Kind::Repeat, RB, RB, open).ours && !hands.Press(Kind::Up, RB, RB, open).ours, "the release of the button that opened the window");
	Check(hands.Press(Kind::Down, X, X, open).act == Act::Save && hands.Press(Kind::Up, LB, LB, closed).ours && hands.Press(Kind::Up, X, X, closed).ours && !hands.Holds(), "closed in between");
	// the last RB of ours is held while page 5 comes: its repeats never turn the game's tab
	Check(hands.Press(Kind::Down, RB, RB, open).act == Act::PageNext && hands.Press(Kind::Repeat, RB, RB, At(Focus::Ours, Page::Skills)).ours && hands.Press(Kind::Up, RB, RB, At(Focus::Ours, Page::Skills)).ours, "RB held into the last page");
	// what they do
	const auto act = [](std::uint32_t code, const Situation& s) { return Presses().Press(Kind::Down, code, code, s).act; };
	for (const Focus f : {Focus::Ours, Focus::Item, Focus::Other, Focus::None}) {
		const auto s = At(f);
		Check(act(LT, s) == Act::BuildBack && act(RT, s) == Act::BuildNext && act(LB, s) == Act::PageBack && act(RB, s) == Act::PageNext && act(X, s) == Act::Save, "the buttons that always mean the same");
	}
	const auto beside = At(Focus::Item), nobody = At(Focus::None);
	for (const Focus f : {Focus::Ours, Focus::Item, Focus::None}) {   // whatever has the focus
		const auto menu = At(f, Page::Stats, Over::Menu), named = At(f, Page::Stats, Over::Name);
		Check(act(Armory::Pad::A, menu) == Act::Choose && act(B, menu) == Act::Back && act(Down, menu) == Act::Step && act(X, menu) == Act::Nothing && act(Y, menu) == Act::Nothing, "Rename / Delete");
		Check(act(Armory::Pad::A, named) == Act::Pick && act(B, named) == Act::Cancel && act(X, named) == Act::Rub && act(Y, named) == Act::Space && act(LB, named) == Act::Shift && act(RB, named) == Act::Shift && act(Left, named) == Act::Step, "the window for a name");
	}
	Check(act(Y, open) == Act::Menu && act(Y, beside) == Act::Nothing, "Y opens the menu on our side only");
	Check(act(Armory::Pad::A, open) == Act::Equip && act(StickR, open) == Act::Switch && act(Down, open) == Act::Step && act(Right, open) == Act::Step && act(Start, open) == Act::Nothing && act(StickL, open) == Act::Nothing, "our side");
	Check(act(Armory::Pad::A, beside) == Act::Nothing && act(StickR, beside) == Act::Nothing && act(Down, nobody) == Act::TakeFocus && act(Right, nobody) == Act::TakeFocus && act(Armory::Pad::A, nobody) == Act::TakeFocus, "the other sides");
}

void Sticks() {
	const Situation open = At(Focus::Ours), beside = At(Focus::Item), asks = At(Focus::Ours, Page::Stats, Over::Question), closed {};
	Presses h;
	Check(!h.Stick(0, 0, open).way && h.Stick(0.9F, 0.1F, open).way == Right && h.Way() == Right, "a push to the right");
	Check(h.Stick(0.95F, 0, open).act == Act::Nothing && h.Way() == Right, "held: no second step by itself");
	Check(h.Stick(0.1F, 0, open).ours && h.Way() == 0, "let go");
	Check(h.Stick(0, 1, open).way == Up && h.Stick(0, -1, open).way == Down && h.Stick(-1, 0, open).way == Left, "up is positive");
	(void)h.Stick(0, 0, open);
	// the push that leads into the inventory does not go on there; after the middle the stick is the game's
	Check(h.Stick(1, 0, open).act == Act::Step && h.Stick(1, 0, beside).ours && h.Stick(0.9F, 0, beside).ours && h.Way() == 0 && !h.Stick(0, 0, beside).ours && !h.Stick(1, 0, beside).ours, "right at the edge leaves with one step");
	Presses gone;   // the window closed while the stick is pushed: the character can walk at once
	(void)gone.Stick(1, 0, open);
	Check(gone.Stick(1, 0, beside).ours && !gone.Stick(1, 0, closed).ours && !gone.Stick(1, 0, beside).ours, "a closed window keeps no stick");
	Presses come;   // the stick is still pushed when the focus comes to us
	Check(!come.Stick(-1, 0, beside).ours && come.Stick(-1, 0, open).act == Act::Nothing && come.Stick(-0.9F, 0, open).act == Act::Nothing && come.Way() == 0, "first back to the middle");
	(void)come.Stick(0, 0, open);
	Check(come.Stick(-1, 0, open).way == Left, "then a new push counts");
	Presses q;
	Check(q.Stick(1, 0, asks).ours && q.Way() == 0 && !q.Stick(1, 0, closed).ours, "a question takes the stick, a closed window does not");
	Presses none;
	Check(none.Stick(0, 0, At(Focus::None)).ours && none.Stick(1, 0, At(Focus::None)).act == Act::TakeFocus, "nobody has the focus: it comes to us");
	// a stick the game saw pushed: it sees it go back too, whoever has it by then. One it never saw stays ours
	Presses back;
	Check(!back.Stick(-1, 0, beside).ours && back.Stick(-1, 0, open).ours && !back.Stick(-0.3F, 0, open).ours && !back.Stick(0, 0, open).ours && back.Stick(0, 0, open).ours, "the game sees the stick go back, then it is ours");
	Check(back.Stick(-1, 0, open).ours && back.Stick(-0.2F, 0, open).ours && back.Stick(0, 0, open).ours, "a push that was ours stays ours to the end");
	Presses walk;   // the window opens while the character walks
	Check(!walk.Stick(0, 1, closed).ours && walk.Stick(0, 1, open).ours && walk.Way() == 0 && !walk.Stick(0, 0, open).ours, "walking into the window: she stops");
	Presses held;   // the same, but nobody listened before: the state of the stick is read when the window opens
	held.Begin(1, 0, 0.5F, 0);
	Check(held.Stick(0, 1, open).ours && held.Way() == 0 && !held.Stick(0, 0, open).ours && held.Stick(0, 1, open).way == Up, "held when the window opened: no step, the game sees it go back, then it counts");
	Check(!held.Trigger(false, 0, open) && held.Trigger(true, 1, open) && held.Trigger(true, 0, open), "a trigger that was pulled before the same");
	Presses rest;
	rest.Begin(0, 0, 0, 0);
	Check(rest.Stick(1, 0, open).way == Right, "a stick at rest counts at once");
	Presses look;
	Check(!look.RightStick(1, 0, open) && look.RightStick(1, 0, asks) && !look.RightStick(0, 0, asks) && look.RightStick(1, 0, asks), "the right stick the same");
	// B over the inventory can close something small of the game: no closing of ours after it
	Presses b;
	Check(b.Press(Kind::Down, Armory::Pad::B, Armory::Pad::B, beside).act == Act::Nothing && b.Press(Kind::Down, Armory::Pad::B, Armory::Pad::B, open).act == Act::GameCloses, "B: who looks after it");
	// D-pad held, the stick rests: the way stays
	Presses both;
	(void)both.Press(Kind::Down, Down, Down, open);
	(void)both.Stick(0.05F, 0, open);
	Check(both.Way() == Down, "the resting stick does not end a held D-pad");
	// triggers as a pull
	for (const bool right : {false, true}) {
		Presses t;
		Check(t.Trigger(right, 0.5F, open) && t.Holds() && t.Trigger(right, 0.9F, closed) && t.Trigger(right, 0, closed) && !t.Holds() && !t.Trigger(right, 0.4F, closed), "a pull that began here ends here");
		Check(!t.Trigger(right, 0.4F, closed) && t.Trigger(right, 0.8F, open) && !t.Trigger(right, 0, open) && !t.Holds(), "the game sees a trigger let go that it saw pulled");
		Check(!t.Trigger(right, 0, closed), "at rest");
	}
}

// There is always a way back from nothing, never a loop
void Back() {
	using Do = Watch::Do;
	const auto look = [](Watch& w, Side side, bool pushed = false, bool asks = false) { return w.Look(side, asks, pushed); };
	Watch w;
	Check(look(w, Side::Inventory) == Do::Nothing && w.Beside() && look(w, Side::None) == Do::Nothing && look(w, Side::None) == Do::Back && w.Beside(), "on nothing for two looks: back to the inventory");
	Watch o;
	Check(look(o, Side::Ours) == Do::Nothing && look(o, Side::None) == Do::Nothing && look(o, Side::Ours) == Do::Nothing && look(o, Side::None) == Do::Nothing && look(o, Side::None) == Do::Back && !o.Beside(), "one look alone is nothing; back to us");
	Watch held;   // the stick is held right out of the last column
	(void)look(held, Side::Inventory, true);
	for (int i = 0; i < 100; ++i) Check(look(held, Side::None, true) == Do::Nothing, "a held stick: it would run out again at once");
	Check(look(held, Side::None) == Do::Back && look(held, Side::Inventory) == Do::Nothing, "let go: back at once");
	Watch hopeless;
	int   tries = 0;
	for (int i = 0; i < 100; ++i) tries += look(hopeless, Side::None) == Do::Back ? 1 : 0;
	Check(tries == 3, "it does not try for ever");
	Watch asks;
	for (int i = 0; i < 10; ++i) Check(look(asks, i % 2 != 0 ? Side::None : Side::Tabs, false, true) == Do::Nothing, "while something is asked the focus does not matter");
	// the game's row of tabs
	Watch tabs;
	(void)look(tabs, Side::Ours);
	Check(look(tabs, Side::Tabs) == Do::Take && look(tabs, Side::Tabs) == Do::Nothing && look(tabs, Side::Ours) == Do::Nothing && look(tabs, Side::Tabs) == Do::Nothing, "from us to the tabs: taken back once");
	tabs.Pressed(false);
	(void)look(tabs, Side::Ours);
	Check(look(tabs, Side::Tabs) == Do::Take, "after another press once more");
	Watch runs;   // the game holds a way of the D-pad and goes on by itself
	for (int i = 0; i < 20; ++i) {
		(void)runs.Look(Side::Ours, false, false, true);
		Check(runs.Look(Side::Tabs, false, false, true) == Do::Take, "left is held: taken back every time");
	}
	(void)runs.Look(Side::Ours, false, false, true);
	Check(look(runs, Side::Tabs) == Do::Take && look(runs, Side::Tabs) == Do::Nothing, "let go just when it was on the tabs: once more, then no more");
	runs.Pressed(true);
	(void)look(runs, Side::Ours);
	Check(runs.Look(Side::Tabs, false, false, true) == Do::Nothing, "LB while left is held: the game's way out");
	Watch tabUp;
	(void)look(tabUp, Side::Inventory);
	for (int i = 0; i < 5; ++i) Check(tabUp.Look(Side::Tabs, false, false, true) == Do::Nothing, "up held from the inventory: the player's way");
	Watch up;
	(void)look(up, Side::Ours);
	(void)look(up, Side::Inventory);
	Check(look(up, Side::Tabs) == Do::Nothing, "D-pad up from the inventory to the tabs is the player's way");
	Watch fast;   // left held out of the inventory: we had the focus only between two looks
	(void)look(fast, Side::Inventory);
	fast.Seen(Side::Ours);
	Check(look(fast, Side::Tabs) == Do::Take, "seen between two looks");
	Watch away;
	(void)look(away, Side::Ours);
	away.Pressed(true);
	Check(look(away, Side::Tabs) == Do::Nothing, "LB, RB, Start: the game's way out");
	for (const Kind end : {Kind::Up, Kind::Cancel}) for (const auto code : All) {   // which ways the game holds
		Presses p;
		(void)p.Press(Kind::Down, code, code, At(Focus::Item));
		Check(p.GameHolds() == ((code & Ways) != 0), "only a way the game got");
		(void)p.Press(end, code, code, At(Focus::Ours));
		Check(!p.GameHolds(), "let go");
		(void)p.Press(Kind::Down, code, code, At(Focus::Ours));
		Check(!p.GameHolds(), "one of ours is not the game's");
	}
	Presses missed;   // its end was never seen: the next opening begins at rest
	(void)missed.Press(Kind::Down, Left, Left, At(Focus::Item));
	missed.Begin(0, 0, 0, 0);
	Check(!missed.GameHolds(), "a new start");
	// the buttons that are held
	const auto beside = At(Focus::Item), open = At(Focus::Ours), nobody = At(Focus::None);
	Presses h;
	Check(!h.Press(Kind::Down, Left, Left, beside).ours && !h.Press(Kind::Repeat, Left, 0, beside).ours && h.Press(Kind::Repeat, Left, 0, open).ours && h.Way() == 0 && !h.Press(Kind::Up, Left, 0, open).ours, "left held out of the inventory: the repeats end here, the mark stays, the release is the game's");
	for (const auto code : All) if ((code & Ways) == 0) { Presses p; Check(p.Press(Kind::Repeat, code, 0, open).ours == false, "the repeat of the button that opened the window"); }
	for (const auto code : All) if ((code & (Never | LB | RB | B | Start | Select)) == 0) Check(Presses().Press(Kind::Down, code, code, nobody).act == Act::TakeFocus, "on nothing: each button of ours brings it back");
	// the whole round with the stick: out over the last column, let go, back, the next push counts
	Presses s;
	Check(!s.Stick(1, 0, beside).ours && s.Pushed() && s.Stick(0.9F, 0, nobody).ours && s.Way() == 0 && s.Pushed(), "pushed out: no step, no taking");
	Check(!s.Stick(0, 0, nobody).ours && !s.Pushed() && !s.Stick(1, 0, beside).ours, "the game sees it go back, then the stick is its own again");
	Presses k;   // on nothing at rest, then a push: that brings it back and goes no further
	Check(k.Stick(0, 0, nobody).ours && k.Stick(1, 0, nobody).act == Act::TakeFocus && k.Stick(0.95F, 0, beside).ours && k.Stick(0.99F, 0, beside).ours && k.Stick(0, 0, beside).ours == false && !k.Stick(1, 0, beside).ours, "the push that brought it back is used up");
	Presses d;   // held out of the inventory, and a button brings the focus back: the held stick does nothing more
	Check(!d.Stick(1, 0, beside).ours && d.Stick(1, 0, nobody).ours && d.Stick(0.98F, 0, beside).ours && !d.Stick(0, 0, beside).ours, "the push that led out is used up too");
}

// Where the pointer goes
void Places() {
	for (const float scale : {1.F / 3, 0.5F, 2.F / 3, 1.F, 0.8286F / 3}) {
		const Armory::Pad::Area go {125 * scale, 235 * scale, GoWide * scale, GoHigh * scale};
		const auto at = OurPoint(go);
		Check(OnOurs(go, at) && at.x > go.x + 4 && OnOurs(go, {std::floor(at.x), std::floor(at.y)}), "our point is on our side, also in whole pixels");
		Check(OnOurs(go, Middle(go)), "the middle, where the game puts it");
		Check(OnOurs(go, {go.x - 15 * scale, at.y}) && !OnOurs(go, {go.x - 31 * scale, at.y}) && !OnOurs(go, {go.x + go.width + 1, at.y}) && !OnOurs(go, {at.x, go.y - 1}) && !OnOurs(go, {at.x, go.y + go.height + 1}), "beside it");
		for (const auto& [x, y] : {std::pair {604, 966}, {1134, 1067}, {604, 1084}, {1134, 1185}}) Check(!OnOurs(go, {go.x + static_cast<float>(x - 125) * scale, go.y + static_cast<float>(y - 235) * scale}), "not on the buttons of the question");
		const Armory::Pad::Area grid {1000 * scale, 900 * scale, 980 * scale, 588 * scale};   // ten columns, six rows
		for (int c = 0; c < GridColumns; ++c) for (int row = 0; row < 6; ++row) {
			const auto p = CellAt(grid, c, row);
			Check(p.x > grid.x + 98 * scale * static_cast<float>(c) && p.x < grid.x + 98 * scale * static_cast<float>(c + 1) && RowAt(grid, p.y) == row, "the middle of a cell");
		}
		Check(RowAt(grid, 0) == 0 && RowAt(grid, 5000) == 5, "the nearest row");
	}
	for (const Over over : Overs) Check(ItemsShow(over) == (over == Over::Nothing), "no effects and no item text over a question, the menu or the window for a name");
	Check(!OnOurs({}, {0, 0}) && RowAt({}, 5) == 0, "no window");
}

// The pointer was put into the inventory: we lead it until the game saw the stick at rest
void Leads() {
	const Point cell {744, 339};
	Point       to {-1, -1};
	Lead        a;
	Check(!a.On() && !a.Step(1, 0, cell, 720, 0, &to), "nothing was put: nothing is led");
	a.Put(false);
	Check(a.On() && !a.Step(0, 0, cell, 720, 0, &to) && !a.Step(1, 0, cell, 720, 1000, &to) && to.x < 0, "the first picture of a push only looks where the pointer is");
	Point at = cell;
	for (int ms = 1016; ms <= 1200; ms += 16) { Check(a.Step(1, 0, at, 720, ms, &to) && to.x > at.x && to.y == at.y, "to the right"); at = to; }
	Check(at.x > cell.x + 32 && at.x < cell.x + 130, "0.2 s of a full push: one to four cells of 32 pixels, " + std::to_string(at.x - cell.x));
	for (const auto& [x, y] : {std::pair {0.F, 1.F}, {0.F, -1.F}, {-1.F, 0.F}}) {
		Lead b;
		b.Put(false);
		(void)b.Step(x, y, cell, 720, 0, &to);
		Check(b.Step(x, y, cell, 720, 16, &to) && (x == 0 ? to.x == cell.x : to.x < cell.x) && (y > 0 ? to.y < cell.y : y < 0 ? to.y > cell.y : to.y == cell.y), "the way of the stick, up is up");
		Point far {};
		Check(b.Step(x, y, to, 720, 5000, &far) && std::abs(far.x - to.x) + std::abs(far.y - to.y) < 40, "a long picture is no leap");
	}
	Lead moved;
	moved.Put(false);
	(void)moved.Step(1, 0, cell, 720, 0, &to);
	Check(moved.Step(1, 0, {900, 500}, 720, 16, &to) && to.x > 900 && to.y == 500, "it goes on from where the pointer is");
	Lead held;   // the push that led in
	held.Put(true);
	Check(!held.Step(1, 0, cell, 720, 0, &to) && !held.Step(1, 0, cell, 720, 100, &to) && !held.Step(0.2F, 0, cell, 720, 200, &to) && held.On(), "the push that led in does nothing more");
	(void)held.Step(0.9F, 0, cell, 720, 300, &to);
	Check(held.Step(0.9F, 0, cell, 720, 316, &to), "the next one counts, also when the stick was never quite in the middle");
	a.Clear();
	Check(!a.On() && !a.Step(1, 0, cell, 720, 9000, &to), "over");
	{   // the game's pointer glides through the Armory after a press of the D-pad in the inventory
		Glide glide;
		Check(!glide.On(5000), "nothing passes at first");
		glide.Begin(5000);
		Check(glide.On(5000) && glide.On(5100) && !glide.On(5000 + Glide::Longest), "a moment only");
		glide.Begin(6000);
		glide.Clear();
		Check(!glide.On(6001), "over at once when we move the pointer");
		Check(LeadsOut(Left, "grid", 0) && LeadsOut(Left, "slot_right_arm", -1) && LeadsOut(Left, "slot_gloves", -1) && LeadsOut(Left, "DepositPadReady", -1), "left from the edge of the inventory is the way out");
		Check(!LeadsOut(Left, "grid", 1) && !LeadsOut(Left, "slot_torso", -1) && !LeadsOut(Right, "grid", 0) && !LeadsOut(Up, "slot_gloves", -1), "every other press stays inside");
		using Kind = Presses::Kind;
		const Situation passes = At(Focus::Ours);
		for (const std::uint32_t code : {std::uint32_t {A}, std::uint32_t {Y}, std::uint32_t {StickR}, std::uint32_t {Up}, std::uint32_t {Down}, std::uint32_t {Left}, std::uint32_t {Right}}) {
			Presses p;
			const auto down = p.Press(Kind::Down, code, 0, passes, true);
			Check(down.ours && down.act == Act::Nothing && down.way == 0 && p.Way() == 0, "a press in that moment does nothing here, and the game does not get it");
			Check(p.Press(Kind::Repeat, code, 0, At(Focus::Item)).ours && p.Press(Kind::Up, code, 0, At(Focus::Item)).ours && !p.Holds(), "nor its repeats and its end");
			Check(p.Press(Kind::Down, code, 0, passes).act != Act::Nothing || code == StickR, "after it the Armory has it again");
		}
		Presses p;
		Check(p.Press(Kind::Down, X, 0, passes, true).act == Act::Save && p.Press(Kind::Down, LT, 0, passes, true).act == Act::BuildBack && p.Press(Kind::Down, RB, 0, passes, true).act == Act::PageNext, "what is ours over the inventory too stays so");
		const auto b = p.Press(Kind::Down, B, 0, passes, true);
		Check(!b.ours && b.act == Act::Nothing, "B is the game's, as over the inventory");
		Situation asks = passes;
		asks.over = Over::Question;
		Check(p.Press(Kind::Down, A, 0, asks, true).act == Act::Yes, "a question has every button");
	}
	Lead late;   // the state can come after the event
	late.Put(false);
	late.Begin();
	Check(!late.Rests(false, true, 1000) && !late.Rests(false, true, 1099) && !late.Rests(true, true, 1100) && !late.Rests(false, true, 1200) && late.Rests(false, true, 1300), "the state may say 0 for a moment");
	late.Begin();
	Check(!late.Rests(false, true, 5000) && late.Rests(false, false, 5001), "a new push begins anew, and with both at 0 it is over at once");

	const Situation beside = At(Focus::Item), open = At(Focus::Ours), nobody = At(Focus::None);
	Situation       closed = beside;
	closed.open = false;
	Presses s;
	Check(s.Stick(0.01F, 0, beside, true).ours && s.Stick(0.9F, 0, beside, true).ours && s.Stick(0.3F, 0.1F, beside, true).ours && s.Stick(0, 0.02F, beside, true).ours, "in by D-pad: the game gets no push");
	Check(!s.Stick(0, 0, beside, true).ours && !s.Stick(1, 0, beside).ours, "but the rest, and then all of it");
	Presses in;
	Check(in.Stick(1, 0, open).act == Act::Step && in.Stick(1, 0, beside, true).ours && in.Stick(0.3F, 0, beside, true).ours && !in.Stick(0, 0, beside, true).ours, "in by stick: a real one comes back slowly, the game sees only the end of it");
	Presses out;
	Check(out.Stick(-1, 0, beside, true).ours && out.Stick(-1, 0, open).ours && out.Way() == 0 && out.Stick(0, 0, open).ours && out.Stick(-1, 0, open).way == Left, "led out to us: that push makes no step");
	Presses none;
	Check(none.Stick(1, 0, beside, true).ours && none.Stick(0.9F, 0, nobody, true).act == Act::Nothing && none.Stick(0.8F, 0, beside, true).ours && !none.Stick(0, 0, beside, true).ours, "over a gap");
	Presses shut;
	Check(!shut.Stick(1, 0, closed, true).ours, "a closed window takes nothing");
}

void Naming_() {
	const auto& all = NameSpots();
	Check(all.size() == static_cast<std::size_t>(SkModel::PaletteCount + 3 + 3 + LetterCount), "every colour, slider, button and letter");
	for (std::size_t i = 0; i < all.size(); ++i) {
		const Box& a = all[i].at;
		Check(a.x >= 83 && a.x + a.width <= 1661 && a.y >= 229 && a.y + a.height <= 1561, "it lies on the window");
		for (std::size_t k = 0; k < i; ++k) { const Box& b = all[k].at; Check(a.x >= b.x + b.width || b.x >= a.x + a.width || a.y >= b.y + b.height || b.y >= a.y + a.height, "two places on each other"); }
		std::set<int> seen {static_cast<int>(i)};
		std::vector<int> todo {static_cast<int>(i)};
		while (!todo.empty()) {
			const int at = todo.back();
			todo.pop_back();
			for (const int way : {Up, Down, Left, Right}) {
				if (all[static_cast<std::size_t>(at)].kind == NameSpot::Slider && (way == Left || way == Right)) continue;   // its value
				const int to = NameNext(at, way);
				const Box &p = all[static_cast<std::size_t>(at)].at, &q = all[static_cast<std::size_t>(to)].at;
				if (to != at) Check(way == Up ? q.y + q.height <= p.y : way == Down ? q.y >= p.y + p.height : way == Left ? q.x + q.width <= p.x : q.x >= p.x + p.width, "a way that goes somewhere else");
				if (seen.insert(to).second) todo.push_back(to);
			}
		}
		Check(seen.size() == all.size(), "not every place is reached from " + std::to_string(i));
	}
	const auto key = [](char c) { return NameSpotOf(NameSpot::Letter, c); };
	Check(NameNext(key('g'), Left) == key('f') && NameNext(key('g'), Up) == key('t') && NameNext(key('g'), Down) == key('b') && NameNext(key('p'), Right) == key('p'), "the letters stand in rows");
	Check(NameNext(NameSpotOf(NameSpot::Slider, 0), Down) == NameSpotOf(NameSpot::Slider, 1) && NameNext(NameSpotOf(NameSpot::Slider, 2), Down) == NameSpotOf(NameSpot::Button, 1) && NameNext(NameSpotOf(NameSpot::Button, 2), Left) == NameSpotOf(NameSpot::Button, 1), "sliders and buttons");
	Check(all[static_cast<std::size_t>(NameSpotOf(NameSpot::Button, 2))].kind == NameSpot::Button, "Save");
	Check(IsBig(Capital::Auto, "") && !IsBig(Capital::Auto, "Me") && IsBig(Capital::Auto, "Meteor ") && IsBig(Capital::Big, "Me") && !IsBig(Capital::Small, ""), "capitals");
	Check(KeyOf('m', true) == 'M' && KeyOf('m', false) == 'm' && KeyOf('7', true) == '7' && KeyOf('+', true) == '+' && std::string(Keys).size() == LetterCount, "letters");
	for (const Over over : {Over::Menu, Over::Name}) {
		LineOf line;
		line.over = over;
		const auto text = Line(line);
		Check(text.find("Equip") == std::string::npos && text.find("Close") == std::string::npos && (text.find("Capitals") != std::string::npos) == (over == Over::Name), "its own line: " + text);
	}
}

void LinesAndMark() {
	int widest = 0;
	constexpr const char* turns[Pages] = {"Weapon Set", "Next Mercenary", "Ignore Inventory", "", ""};
	for (const Focus f : {Focus::None, Focus::Ours, Focus::Item, Focus::Other}) for (const Ask ask : {Ask::None, Ask::Wear, Ask::Save, Ask::Delete}) for (int p = 0; p < Pages; ++p)
		for (const bool wear : {false, true}) for (const bool save : {false, true}) for (const bool hand : {false, true}) for (const bool used : {false, true}) {
			const std::string line = Line({f, ask, static_cast<Page>(p), wear, save, hand, turns[p], Over::Nothing, used});
			std::string plain;
			int signs = 0;
			for (std::size_t i = 0; i < line.size(); ++i) if (line[i] == '\xEE') { i += 2; ++signs; } else plain += line[i];
			const int wide = Wide(plain, 26) + signs * 70;
			widest = (std::max)(widest, wide);
			Check(!line.empty() && wide < 2880, "the line at the bottom is too wide: " + plain);
			const bool beside = f == Focus::Item || f == Focus::Other;
			Check((line.find("Equip") != std::string::npos) == (ask == Ask::None && f == Focus::Ours && wear), "Equip in the line: " + plain);
			Check((line.find("Save") != std::string::npos) == (ask == Ask::None && save), "Save in the line: " + plain);
			Check((line.find("Next Tab") != std::string::npos) == (ask == Ask::None && p == Pages - 1) && (line.find("Previous Tab") != std::string::npos) == (ask == Ask::None && p == 0) && (line.find("Swap Weapons") != std::string::npos) == (ask == Ask::None && beside), "names the wrong buttons: " + plain);
			Check((line.find("Rename / Delete") != std::string::npos) == (ask == Ask::None && !beside && used) && (line.find("Close") != std::string::npos) == (ask == Ask::None && !hand), "names what does nothing: " + plain);
		}
	std::printf("widest line %d of 2880\n", widest);
	const auto mark = Mark({100, 200, 50, 60});
	Check(mark[0].x == 97 && mark[0].y == 197 && mark[0].width == 56 && mark[1].y == 260 && mark[2].height == 60 && mark[3].x == 150, "the frame stands around the place");
	for (const Box& b : mark) Check(b.width >= Edge && b.height >= Edge, "a side of the frame is too thin");
}

void StashPlace() {
	const Pad::Place at {7, 42, 1000, 2000, 1};
	const auto with = [&](std::uint64_t game, std::uint64_t unit, std::uint32_t x, std::uint32_t y, std::uint32_t level) { return Near(at, {game, unit, x, y, level}); };
	Check(with(7, 42, 1000, 2000, 1) && with(7, 42, 997, 2003, 1) && !with(7, 42, 1004, 2000, 1) && !with(7, 42, 1000, 1996, 1), "three steps around the stash");
	Check(!with(8, 42, 1000, 2000, 1) && !with(7, 43, 1000, 2000, 1) && !with(7, 42, 1000, 2000, 2) && !Near({}, {}), "another game, character or level, or nothing remembered");
	View view;
	view.stops = {NoStash, "You are dead."};
	Words(view);
	Check(view.stops[0] == NoStashPad && view.stops[1] == "You are dead.", "how to be at the stash with a controller");
	Check(Wide(NoStashPad, 24) < 1536, "that line fits the note");
}

void Large() {   // the option Large Font Mode: the same sizes as shared/d2rmm/large_font.js
	const int normal = Wide("Meteor MF", 26);
	LargeText(106);
	Check(Drawn(18) == 19 && Drawn(26) == 28 && Drawn(31) == 32 && Drawn(32) == 32 && Drawn(34) == 34 && LargeRoom(38) == 40, "the sizes that are drawn");
	Check(Wide("Meteor MF", 26) > normal && WideAt("Meteor MF", 26) == normal && Wide("Meteor MF", 34) == WideAt("Meteor MF", 34), "how wide they are");
	Check(Wide(Fit("A very long name of an item", 300, 23), 23) <= 300, "cut at the size that is drawn");
	LargeText(100);
	Check(Drawn(26) == 26 && Wide("Meteor MF", 26) == normal && LargeRoom(38) == 38, "the normal look");
}

void Alone_() {   // opened from the stash: no tab of the game's row
	for (const Focus focus : {Focus::None, Focus::Ours, Focus::Item, Focus::Other}) for (int p = 0; p < Pages; ++p) {
		Situation now {true, Over::Nothing, false, static_cast<Page>(p), focus, true};
		Check(Takes(LB, now) && Takes(RB, now) && Takes(B, now) && Takes(Select, now), "the bumpers, B and View are ours");
		Check(Takes(Start, now) && ActOf(Start, now) == Act::Close, "Menu closes it");
		Check(ActOf(Select, now) == Act::Window && ActOf(B, now) == Act::Close && ActOf(LB, now) == Act::PageBack && ActOf(RB, now) == Act::PageNext, "what they do");
		now.alone = false;
		Check(!Takes(Select, now) && !Takes(Start, now) && !Takes(B, now) && Takes(LB, now) == (p != 0) && Takes(RB, now) == (p != Pages - 1), "as a tab they lead on");
		for (const Over over : {Over::Question, Over::Menu, Over::Name}) {
			const Situation asks {true, over, false, static_cast<Page>(p), focus, true};
			Check(Takes(Select, asks) && ActOf(Select, asks) == Act::Nothing, "View does nothing while something is asked");
		}
		LineOf line;
		line.page = static_cast<Page>(p); line.focus = focus; line.alone = true;
		Check(Line(line).find("Tab") == std::string::npos && Line(line).find("Page") != std::string::npos, "the line names no tab");
	}
}

}  // namespace

auto main() -> int {
	Alone_();
	Ways_();
	Directions();
	Buttons();
	Sticks();
	Back();
	Places();
	Leads();
	Naming_();
	LinesAndMark();
	StashPlace();
	Large();
	std::printf("%d checks, %d failed\n", Checks, Failed);
	return Failed == 0 ? 0 : 1;
}
