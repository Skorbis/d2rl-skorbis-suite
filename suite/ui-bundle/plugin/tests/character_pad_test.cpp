// Offline tests of the stat book in the controller's Character window (src/character_pad.h): no game, no loader.
// Build: cmake ... -DSKORBIS_TESTS=ON, target character_pad_test; run it, exit code 0 = all good.
// character_pad_test json <scene> writes the places of all widgets as JSON: the picture script draws from that, so a picture shows what the plugin does.
// The real rows and headings of the book, example values.
#include "../src/statbook_fontw.inc"
#include "../src/statbook_rows.inc"
#include "../src/character_pad.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <string>
#include <tuple>

using namespace CharPad;

static int Failed = 0, Checks = 0;
#define CHECK(x) do { ++Checks; if (!(x)) { ++Failed; std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

// ---- the book with example values --------------------------------------------------------------------------------------------------
static const std::map<std::string, std::string> Values {
	{"Enhanced Damage", "+240%"}, {"Minimum Damage", "+15"}, {"Maximum Damage", "+48"}, {"Damage to Undead", "+150%"}, {"Adds Fire Damage", "35-80"}, {"Adds Lightning Damage", "1-350"},
	{"Adds Cold Damage", "20-45"}, {"Attack Rating", "+450"}, {"Bonus to Attack Rating", "20%"}, {"Deadly Strike", "+33%"}, {"Crushing Blow", "+25%"}, {"Life Stolen per Hit", "7%"},
	{"Mana Stolen per Hit", "4%"}, {"Prevent Monster Heal", "Yes"}, {"Increased Attack Speed", "+40%"}, {"Fire Skill Damage", "+18%"}, {"Cold Skill Damage", "+35%"}, {"Enemy Fire Resistance", "-5%"},
	{"Enemy Cold Resistance", "-20%"}, {"Cold Immunity Sundered", "Yes"}, {"Faster Cast Rate", "+105%"}, {"Defense", "+1210"}, {"Enhanced Defense", "+120%"}, {"Chance to Block", "42%"},
	{"Faster Block Rate", "+30%"}, {"Physical Damage Reduced", "8%"}, {"Damage Reduced by", "12"}, {"Faster Hit Recovery", "+60%"}, {"Cannot Be Frozen", "Yes"}, {"Fire Resist", "+155%"},
	{"Cold Resist", "+140%"}, {"Lightning Resist", "+148%"}, {"Poison Resist", "+110%"}, {"Max Fire Resist", "+5%"}, {"All Skills", "+7"}, {"Strength", "+156"}, {"Dexterity", "+60"},
	{"Vitality", "+410"}, {"Energy", "+50"}, {"Life", "+1480"}, {"Mana", "+900"}, {"Replenish Life", "+12"}, {"Regenerate Mana", "35%"}, {"Magic Find", "280%"}, {"Faster Run/Walk", "+45%"},
	{"Extra Gold", "120%"}, {"Light Radius", "+3"}};
static auto IsZero(const std::string& v) -> bool { return v == "No" || (v.find_first_of("123456789") == std::string::npos && v != "Yes"); }
static auto Lines(int page, bool hideZero = false) -> std::vector<Line> {   // like BuildLines of advanced_stats.cpp; -1 = all, under the four big headings
	static const char* const none[] {"0", "+0", "0%", "+0%", "0%", "No", "0-0", "0-0", "0%", "0", "+0%"};
	std::vector<Line> v;
	int last = -1, i = 0;
	const auto row = [&](const std::string& label, const std::string& value) {
		if (!hideZero || !IsZero(value)) v.push_back({false, i, label, value, 0, IsZero(value)});
		++i;
	};
	for (const auto& r : BookRows) {
		const auto& sec = BookSections[r.sec];
		if (page >= 0 && sec.page != page) continue;
		if (r.layer == 'K' && r.stat != 201 && r.stat != 204) continue;   // procs and charges: only what the items have
		const int head = page < 0 ? sec.head : r.sec;
		if (head != last) { v.push_back({true, -1, page < 0 ? BookHeads[head] : sec.name}); last = head; }
		if (r.stat == 201) row("Level 15 Chilling Armor", "10%");
		else if (r.stat == 204) row("Level 1 Teleport", "42/60");
		else if (r.stat == 107) { row("Frozen Orb", "+3"); row("Cold Mastery", "+3"); row("Charged Bolt Sentry", "+1"); }
		else { const auto it = Values.find(r.label); row(r.label, it != Values.end() ? it->second : none[r.fmt]); }
	}
	for (std::size_t k = 0; hideZero && k < v.size();) if (v[k].head && (k + 1 == v.size() || v[k + 1].head)) v.erase(v.begin() + static_cast<std::ptrdiff_t>(k)); else ++k;
	return v;
}
static auto Make(const std::vector<Line>& lines, Look look) -> View {
	View v;
	v.lines = &lines;
	v.rows = look == Look::Column ? LowRows : BigRows;
	v.cols = Split(lines, look == Look::Pages, v.rows);
	v.First();
	return v;
}
static auto All(const State& s) -> std::vector<Place> { return Places(s, ExocetW, FormalW); }

// ---- tests ---------------------------------------------------------------------------------------------------------------------------
static void TestSplit() {
	for (int page = -1; page < 6; ++page) for (const bool zero : {false, true}) {
		const auto lines = Lines(page, zero);
		const auto cols = Split(lines, true, BigRows);
		CHECK(cols.size() == 2 && !cols[0].empty());
		std::vector<int> seen;
		int again = 0;
		for (const auto& c : cols) {
			CHECK(c.empty() || lines[static_cast<std::size_t>(c.front())].head);                      // a column begins with a heading
			CHECK(c.empty() || !lines[static_cast<std::size_t>(c.back())].head);                      // and never ends with one
			for (const int i : c) if (!seen.empty() && i <= seen.back()) { ++again; CHECK(lines[static_cast<std::size_t>(i)].head); } else seen.push_back(i);
		}
		CHECK(seen.size() == lines.size() && again <= 1);                                          // every line once, in order
		const int n = static_cast<int>(lines.size()), tall = static_cast<int>((std::max)(cols[0].size(), cols[1].size()));
		CHECK(tall <= BigRows || tall <= n / 2 + 4);
		CHECK(Split(lines, false, LowRows)[0].size() == lines.size());
	}
	CHECK(Split({}, true, 10)[0].empty() && Split({}, true, 10)[1].empty());
	std::vector<Line> one {{true, -1, "A"}};                                                      // one long section is cut inside
	for (int i = 0; i < 30; ++i) one.push_back({false, i, "Row", "1"});
	const auto cols = Split(one, true, 10);
	CHECK(cols[0].size() == 16 && cols[1].size() == 16 && cols[1][0] == 0);
	one.resize(9);
	CHECK(Split(one, true, 10)[1].empty());                                                      // short enough: not cut
}
static void TestMark() {
	for (const Look look : {Look::Pages, Look::Column}) for (int page = -1; page < 6; ++page) {
		const auto lines = Lines(page);
		auto v = Make(lines, look);
		CHECK(v.Marked() != nullptr && v.scroll == 0 && v.mark == (Mark {0, 1}));
		std::set<std::pair<int, int>> been;
		for (int col = 0; col < static_cast<int>(v.cols.size()); ++col) {
			if (col > 0) { CHECK(v.Step(StashPad::Right)); CHECK(v.mark.col == col); while (v.mark.row > 1) CHECK(v.Step(StashPad::Up)); }
			for (int i = 0; i < 300; ++i) {
				been.insert({v.mark.col, v.mark.row});
				CHECK(v.Marked() != nullptr && v.mark.row >= v.scroll && v.mark.row < v.scroll + v.rows && v.scroll <= v.Most());
				if (v.mark.row > v.scroll) CHECK(true); else CHECK(v.mark.row == 0 || v.Row(v.mark.col, v.mark.row - 1));   // its heading is seen
				CHECK(v.Step(StashPad::Down));
			}
			CHECK(v.mark.row == v.Size(col) - 1);
		}
		std::size_t rows = 0;
		for (const auto& c : v.cols) for (const int i : c) rows += lines[static_cast<std::size_t>(i)].head ? 0 : 1;
		CHECK(been.size() == rows);                                                              // the D-pad gets to every row
		for (int i = 1; i < static_cast<int>(v.cols.size()); ++i) CHECK(v.Step(StashPad::Left));
		CHECK(!v.Step(StashPad::Left) && v.mark.col == 0);                                       // left of the first column: out
		for (int i = 0; i < 300; ++i) CHECK(v.Step(StashPad::Up));
		CHECK(v.scroll == 0 && v.mark.row == 1);
		for (int i = 0; i < 400; ++i) { v.ScrollBy(1); CHECK(v.Marked() != nullptr && v.scroll <= v.Most()); if (v.Near(v.mark.col, 0, v.scroll, v.scroll + v.rows) >= 0) CHECK(v.mark.row >= v.scroll && v.mark.row < v.scroll + v.rows); }
		CHECK(v.scroll == v.Most());
		v.ScrollBy(-1000);
		CHECK(v.scroll == 0 && v.mark.row < v.rows);
	}
	const std::vector<Line> none;
	auto v = Make(none, Look::Pages);
	CHECK(v.Marked() == nullptr && v.Most() == 0 && v.Step(StashPad::Down) && !v.Step(StashPad::Left));
	v.Keep(); v.ScrollBy(3);
	CHECK(v.scroll == 0);
	// fewer lines than before (hide_zero): the mark stays on a row
	const auto many = Lines(0), few = Lines(0, true);
	auto w = Make(many, Look::Pages);
	for (int i = 0; i < 100; ++i) (void)w.Step(StashPad::Down);
	w.lines = &few; w.cols = Split(few, true, BigRows); w.Keep();
	CHECK(w.Marked() != nullptr && w.scroll <= w.Most());
	// rows go away one by one, also the marked one at the upper edge: the mark stays inside the list
	for (int from = 0; from < 40; ++from) {
		auto less = Lines(3);
		auto k = Make(less, Look::Column);
		k.ScrollBy(from);
		k.mark.row = k.Near(0, k.scroll, k.scroll, k.scroll + k.rows);
		for (int i = 0; i < 12 && k.mark.row >= 0; ++i) {
			less.erase(less.begin() + k.mark.row);
			k.cols = Split(less, false, LowRows);
			k.Keep();
			CHECK(k.Marked() != nullptr && k.mark.row >= k.scroll && k.mark.row < k.scroll + k.rows);
		}
	}
}

static auto Right(const Place& p) -> int { return p.r.x + p.r.w; }
static auto Low(const Place& p) -> int { return p.r.y + p.r.h; }
static void TestPlaces() {
	State off;
	std::set<std::string> names;
	for (const auto& p : All(off)) {
		CHECK(names.insert(p.name).second);                                                       // every widget once
		if (!p.game) CHECK(!p.shown);                                                             // off: nothing of ours is seen ...
	}
	const auto home = All(off);
	for (std::size_t i = 0; i < std::size(Game); ++i) CHECK(home[i].name == Game[i].path && home[i].r == Game[i].home);   // ... and the game's stand where they were
	for (const Look look : {Look::Pages, Look::Column}) for (int page = 0; page < (look == Look::Column ? FilterN : PageN); ++page) {
		const auto lines = look == Look::Pages && page == 0 ? std::vector<Line> {} : Lines(page == 7 ? -1 : page - 1);
		State s;
		s.look = look; s.page = page; s.filter = "All Stats"; s.ours = true; s.view = Make(lines, look);
		for (int step = 0; step < 60; ++step, (void)s.view.Step(StashPad::Down)) {
			const auto all = All(s);
			CHECK(all.size() == home.size());
			std::vector<Place> texts;
			for (std::size_t i = 0; i < all.size(); ++i) {
				const auto& p = all[i];
				CHECK(p.name == home[i].name);
				if (p.game || !p.shown || p.name == "SbPadBar" || p.name == "SbPadHint") continue;
				const bool bar = p.name.starts_with("SbPadPage") || p.name == "SbPadEnd" || (look == Look::Pages && (p.name == "SbPadLT" || p.name == "SbPadRT"));
				if (!bar) CHECK(p.r.y >= 213 && Low(p) <= 1336);                                        // over the bar at the bottom ...
				else CHECK(p.r.y >= 1348 && Low(p) <= 1417);                                           // ... or inside it
				if (p.name.starts_with("SbPadRow") || p.name.starts_with("SbPadLow")) CHECK(p.r.y + (look == Look::Column ? LowH : BigH) <= Bottom);
				CHECK(p.r.x >= 30 && Right(p) <= 2690);                                               // inside the frame
				if (p.hasText) { CHECK(p.r.w >= 8 || p.text.empty()); texts.push_back(p); }
			}
			for (std::size_t a = 0; a < texts.size(); ++a) for (std::size_t b = a + 1; b < texts.size(); ++b) {   // no two texts on each other
				const auto &p = texts[a], &q = texts[b];
				CHECK(Right(p) <= q.r.x || Right(q) <= p.r.x || Low(p) <= q.r.y || Low(q) <= p.r.y);
			}
		}
	}
	// the plus buttons (107 x 104) stand free in both looks
	for (const Look look : {Look::Pages, Look::Column}) for (const auto& m : Game) if (m.of == Of::Plus) {
		const Rect plus = PlaceOf(m, look, true);
		CHECK(plus.x >= (look == Look::Column ? AttrX + 470 : 43 + 696) && plus.x + 107 + 10 <= (look == Look::Column ? MidX : PagesLineX));
	}
	CHECK(Turn(0, -1, Look::Pages) == 0 && Turn(6, 1, Look::Pages) == 6 && Turn(6, 1, Look::Column) == 7 && Turn(7, 1, Look::Column) == 7);
}
static void TestTexts() {
	for (const auto& r : BookRows) CHECK(Cut(r.label, FormalW, Small, LabelRoom) == r.label);        // no name of the book is cut
	for (const auto& s : BookSections) CHECK(Wide(s.name, ExocetW, Even) <= RowW - 80);
	CHECK(Cut("Level 20 Of A Very Long Name That Nobody Has", FormalW, Small, LabelRoom).ends_with(".."));
	const Signs s;
	CHECK(HintLine(Look::Pages, Where::Ours, false, false, s) == "LT RT Page     A Details     B Close Menu");
	CHECK(HintLine(Look::Column, Where::Ours, true, true, s) == "LT RT Filter     A Hide Details     RS Scroll     B Close Menu");
	CHECK(HintLine(Look::Pages, Where::Plus, false, false, s) == "LT RT Page     A Hold: Spend a Point     B Close Menu");
	CHECK(HintLine(Look::Column, Where::None, true, true, s) == "LT RT Filter     RS Scroll     B Close Menu");
	CHECK(HintLine(Look::Pages, Where::Game, false, false, s) == "LT RT Page     B Close Menu");
}

// ---- the buttons ----------------------------------------------------------------------------------------------------------------------------
static void TestButtons() {
	constexpr std::uint32_t all[] {PadUp, PadDown, PadLeft, PadRight, PadStart, PadSelect, PadL3, PadR3, PadLB, PadRB, PadLT, PadRT, PadA, PadB, PadX, PadY};
	for (const bool live : {false, true}) for (const bool book : {false, true}) for (const bool scrolls : {false, true})
		for (const Where where : {Where::Ours, Where::Plus, Where::Game, Where::None}) for (const auto b : all) {
			const Act act = ActOf(b, {live, book, scrolls, where});
			Act want = Act::Game;
			if (live) switch (b) {
			case PadLT: want = Act::Back; break;
			case PadRT: want = Act::Next; break;
			case PadSelect: want = Act::Nothing; break;
			case PadA: if (book && where == Where::Ours) want = Act::Details; break;
			case PadUp: case PadDown: if (book) want = where == Where::Ours ? Act::Step : where == Where::None ? Act::Take : where == Where::Game ? Act::Name : Act::Game; break;
			case PadLeft: if (book) want = where == Where::Ours ? Act::Step : where == Where::None ? Act::Take : Act::Nothing; break;
			case PadRight: if (book) want = where == Where::Ours ? Act::Step : Act::Take; break;
			default: break;                                         // LB, RB, B, Start, X, Y and the sticks pressed in: always the game's
			}
			CHECK(act == want);
			Presses p;                                              // the end belongs to who had the press, whatever happened meanwhile
			const auto down = p.Press(Presses::Kind::Down, b, b, {live, book, scrolls, where});
			CHECK(down.ours == (want != Act::Game) && (!down.ours || down.act == want));
			CHECK((p.Way() != 0) == (want == Act::Step || want == Act::Name) && down.way == p.Way());
			for (const bool later : {false, true}) CHECK(p.Press(Presses::Kind::Repeat, b, 0, {later, !book, scrolls, Where::None}).ours == down.ours);
			p.Stop();
			CHECK(p.Way() == 0 && p.Press(Presses::Kind::Up, b, 0, {!live, !book, scrolls, Where::Ours}).ours == down.ours);
			CHECK(!p.Press(Presses::Kind::Up, b, 0, {true, true, true, Where::Ours}).ours);
			CHECK(!p.Press(Presses::Kind::Down, b, b == PadB ? PadA : PadB, {live, book, scrolls, where}).ours);   // another plugin made something else of it
		}
	// the other sticks and the triggers as numbers
	const Situation on {true, true, true, Where::Game}, off {};
	Presses p;
	CHECK(p.RightStick(0, 0.5F, on) && p.Scrolls() && p.RightStick(0, 0.1F, on) && p.RightStick(0, 0, on) && !p.Scrolls());
	CHECK(!p.RightStick(0, 0.5F, off) && !p.RightStick(0, 0.7F, on) && !p.RightStick(0, 0, on));   // began as the game's: stays so
	CHECK(p.RightStick(0, 0.5F, on) && !p.RightStick(0, 0.5F, off) && !p.RightStick(0, 0, off));   // the window closed: the game gets the rest of it
	CHECK(!p.RightStick(0, 0.5F, {true, true, false, Where::Ours}));                               // nothing to scroll
	CHECK(p.Trigger(false, 0.4F, on) && p.Trigger(false, 1, off) && p.Trigger(false, 0, off) && !p.Trigger(true, 0.4F, off) && !p.Trigger(true, 0.6F, on) && !p.Trigger(true, 0, on));
}
// The left stick against the game as it was read: it keeps a place of its own, a push goes on from there, only a rest it sees brings it to the pointer
static void TestStick() {
	Situation in {true, true, false, Where::Ours}, plus {true, true, false, Where::Plus}, off {};
	Presses p;
	auto a = p.Stick(-0.9F, 0, in);
	CHECK(a.ours && a.act == Act::Step && a.way == StashPad::Left && p.Way() == StashPad::Left);
	p.Put();                                                                                        // it led out: the pointer stands on a plus button now
	CHECK(p.Stick(-1, 0, plus).ours && p.Way() == 0 && !p.Moves());                                 // the push that led out does nothing more
	CHECK(!p.Stick(0, 0, plus).ours);                                                               // the game sees the rest and with it the new place
	CHECK(!p.Stick(0.4F, 0, plus).ours && p.Moves());                                               // and the next push is its own
	CHECK(!p.Stick(0.9F, 0, in).ours && p.Moves());                                                 // it led into the book: still the game's until it rests
	CHECK(!p.Stick(0, 0, in).ours && p.Stick(0, 0.5F, in).act == Act::Nothing);
	CHECK(p.Stick(0, 0.8F, in).way == StashPad::Up && p.Stick(0, 0.5F, in).act == Act::Nothing && p.Way() == StashPad::Up);
	CHECK(p.Stick(0.9F, 0.2F, in).way == StashPad::Right);
	CHECK(!p.Stick(0, 0, in).ours && p.Way() == 0);
	p.Put();                                                                                        // by a button this time: no rest of the stick after it
	CHECK(p.Stick(0.5F, 0, plus).ours && p.Stick() == Presses::Owner::Led && p.Moves());
	CHECK(!p.Stick(0.5F, 0, off).ours && !p.Moves() == false);                                      // closed: the game has it, the character walks
	CHECK(!p.Stick(0, 0, off).ours);

	std::mt19937 random(7);
	const auto roll = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
	Presses q;
	Situation s = in;
	int pointer = 0, own = 0, marks = 0;                                                             // places as numbers
	bool pushed = false, late = false;                                                               // the last thing the game saw was a push; late = moved by us during such a push
	for (int i = 0; i < 400000; ++i) {
		switch (roll(6)) {
		case 0: s.where = static_cast<Where>(roll(4)); break;
		case 1: s.live = roll(8) != 0; if (!s.live) q.Stop(); break;
		case 2: if (s.live) { pointer = ++marks; q.Put(); late = pushed; } break;
		default: {
			const bool rest = roll(3) == 0;
			const float x = rest ? 0 : static_cast<float>(roll(21) - 10) / 10, y = rest ? 0 : static_cast<float>(roll(20) + 1) / 20;
			const auto got = q.Stick(x, y, s);
			if (got.act == Act::Step) CHECK(s.live && s.where == Where::Ours && got.ours);
			if (rest) { CHECK(!got.ours); own = pointer; pushed = late = false; }
			else if (!got.ours) {
				if (s.live && !late && own != pointer) CHECK(pushed);                                  // never a jump to an old place by a push that began in the window
				pushed = true;
			} else if (pushed) CHECK(false);                                                         // a push the game saw is the game's to its end
			break;
		}
		}
	}
}
static void TestPointer() {
	for (const Look look : {Look::Pages, Look::Column}) for (int page = 0; page < 6; ++page) {
		const auto lines = Lines(page);
		auto v = Make(lines, look);
		for (int i = 0; i < 80; ++i, (void)v.Step(i % 9 == 8 ? StashPad::Right : StashPad::Down)) {
			const Rect r = RowRect(look, v, v.mark.col, v.mark.row);
			const Under u = At(look, v, static_cast<float>(r.x + r.w / 2), static_cast<float>(r.y + r.h / 2));
			CHECK(u.in && u.mark == v.mark);                                                        // the middle of the marked row is the marked row
		}
		for (int x = 0; x < 2740; x += 37) for (int y = 0; y < 1416; y += 23) if (const Under u = At(look, v, static_cast<float>(x), static_cast<float>(y)); u.in)
			CHECK(v.Row(u.mark.col, u.mark.row) && u.mark.row >= v.scroll && u.mark.row < v.scroll + v.rows && x >= (look == Look::Column ? BookX : PageX) && y >= Top && y < Bottom);
		for (const auto& m : Game) if (m.of != Of::In && PlaceOf(m, look, true).x > 0 && m.of != Of::Points) CHECK(!At(look, v, static_cast<float>(PlaceOf(m, look, true).x), static_cast<float>(MiddleOf(m, look, true))).in);
	}
	const std::vector<std::string> plus {"LevelUpInfo/StrengthPointButton", "LevelUpInfo/DexPointButton", "LevelUpInfo/VitalityPointButton", "LevelUpInfo/EnergyPointButton"};
	const auto name = [](const Moved* m) { return m == nullptr ? std::string() : std::string(m->path); };
	CHECK(name(LeaveTo(Look::Pages, 290, plus)) == plus[0] && name(LeaveTo(Look::Pages, 600, plus)) == plus[1] && name(LeaveTo(Look::Column, 1290, plus)) == plus[3]);
	CHECK(name(LeaveTo(Look::Pages, 290, {plus[3]})) == plus[3]);
	CHECK(name(LeaveTo(Look::Pages, 1000, {})) == "VitalityTitle" && name(LeaveTo(Look::Column, 500, {})) == "SkorbisCastRateTitle" && name(LeaveTo(Look::Column, 1260, {})) == "SkorbisPhysResistTitle");
	CHECK(name(NextName(Look::Pages, 287, StashPad::Down)) == "DexTitle" && name(NextName(Look::Pages, 611, StashPad::Up)) == "StrengthTitle" && NextName(Look::Pages, 287, StashPad::Up) == nullptr && NextName(Look::Pages, 1257, StashPad::Down) == nullptr);
	int steps = 0;
	for (const auto* m = LeaveTo(Look::Column, 0, {}); m != nullptr; m = NextName(Look::Column, MiddleOf(*m, Look::Column, true), StashPad::Down)) ++steps;
	CHECK(steps == 10);
	for (const auto& m : Game) if (m.home.h == 0) for (const Look look : {Look::Off, Look::Pages, Look::Column}) CHECK(PlaceOf(m, look, true).h == 0);   // never a height: the game's own tooltip would come
	const auto put = [](const char* path) { for (const auto& m : Game) if (path == std::string(m.path)) return PlaceOf(m, Look::Column, true); return Rect {}; };
	CHECK(put("LeftSkillStats/Damage/AttackDamageStat").h == 0 && put("CurrentHP").h == 0 && put("FireText").h == 0 && put("SkorbisLifeTip").h == 84);
	CHECK(put("LeftSkillStats/Damage/AttackDamageStat").w >= Wide("12400-13100", ExocetW, 28) - 8);        // Wide adds up a little too much
	CHECK(put("SkorbisLifeTip").x <= put("CurrentHP").x && Right({"", put("SkorbisLifeTip"), "", true, true, false}) >= Right({"", put("MaxHP"), "", true, true, false}));
	for (const auto& m : Game) if (m.of == Of::Attr && m.as != As::Box) CHECK(Calm.y < static_cast<float>(m.home.y) || Calm.y >= static_cast<float>(m.home.y + m.home.h));   // nothing under the calm place
	for (const auto& m : Game) {
		CHECK(Known(m, m.home) && Known(m, PlaceOf(m, Look::Column, true)) && Known(m, PlaceOf(m, Look::Pages, true)) && Known(m, PlaceOf(m, Look::Pages, false)));
		CHECK(!Known(m, {m.home.x + 3, m.home.y, m.home.w, m.home.h}));
	}
	Scroller s;
	int rows = 0;
	for (int i = 0; i < 100; ++i) rows += s.Rows(-1, 10);
	CHECK(rows >= 25 && rows <= 26 && s.Rows(0.1F, 1000) == 0 && s.Rows(1, 100) == -2);
	Lead lead;
	Point to {};
	CHECK(!lead.Step(1, 0, {100, 100}, 1000, 0, &to));
	for (int t = 16; t <= 1000; t += 16) CHECK(lead.Step(1, 0, to.x > 0 ? to : Point {100, 100}, 1000, t, &to));
	CHECK(to.x > 600 && to.x < 850 && to.y == 100 && !lead.Step(0, 0, to, 1000, 1010, &to));
}

// ---- the places as JSON -----------------------------------------------------------------------------------------------------------------
static auto Json(const std::string& scene) -> int {
	State s;
	s.signs = {"{LT}", "{RT}", "{RS}", "{A}", "{B}"};
	std::vector<Line> lines;
	Where where = Where::Ours;
	if (scene == "off") s.look = Look::Off;
	else if (scene.starts_with("column")) { s.look = Look::Column; s.filter = "All Stats"; lines = Lines(-1); }
	else { s.look = Look::Pages; s.page = std::atoi(scene.c_str() + 5); if (s.page > 0) lines = Lines(s.page - 1); }
	s.view = Make(lines, s.look);
	const auto steps = [&](int down) { for (int i = 0; i < down; ++i) (void)s.view.Step(StashPad::Down); };
	if (scene.ends_with("-scroll")) { steps(16); (void)s.view.Step(StashPad::Right); }
	else if (scene.ends_with("-points") || scene == "page-0") where = scene == "page-0" ? Where::Game : Where::Plus;
	else steps(3);
	s.ours = where == Where::Ours;
	s.hint = HintLine(s.look, where, s.view.Most() > 0, s.details, s.signs);
	const auto quote = [](const std::string& t) { std::string q = "\""; for (const char c : t) { if (c == '"' || c == '\\') q += '\\'; q += c; } return q + "\""; };
	std::printf("[\n");
	bool first = true;
	for (const auto& p : All(s)) {
		std::printf("%s{\"name\": %s, \"x\": %d, \"y\": %d, \"w\": %d, \"h\": %d, \"shown\": %s, \"game\": %s, \"text\": %s}", first ? "" : ",\n", quote(p.name).c_str(), p.r.x, p.r.y, p.r.w, p.r.h,
			p.shown ? "true" : "false", p.game ? "true" : "false", p.hasText ? quote(p.text).c_str() : "null");
		first = false;
	}
	std::printf("\n]\n");
	return 0;
}

int main(int argc, char** argv) {
	if (argc == 3 && std::strcmp(argv[1], "json") == 0) return Json(argv[2]);
	TestSplit();
	TestMark();
	TestPlaces();
	TestTexts();
	TestButtons();
	TestStick();
	TestPointer();
	std::printf("%d checks, %d failed\n", Checks, Failed);
	return Failed == 0 ? 0 : 1;
}
