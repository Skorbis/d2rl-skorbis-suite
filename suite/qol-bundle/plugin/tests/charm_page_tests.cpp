// Who holds the charm page (charm_page_rule.h), with a pretend loader and pretend characters: no game, no call of the SDK.
// Every pair of UI Bundle and QoL Bundle, both load orders, every step of ours refused once and refused for good, all sizes and rules of the page.
//   charm_page_tests            all checks, exit 0 = passed. It also checks that the simple way (the UI Bundle waits for the end of loading) fails.
//   charm_page_tests simple     the same checks on the simple way: must report faults
#include "../src/charm_page_api.h"
#include "../src/charm_page_rule.h"
#include "../src/own_places.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

using namespace SkCharmPage;

namespace {

int  Checks = 0, Faults = 0, Shown = 0;
bool Quiet = false;
void Check(bool ok, const std::string& what) {
	++Checks;
	if (ok) return;
	++Faults;
	if (!Quiet && Shown++ < 25) std::printf("  FAULT: %s\n", what.c_str());
}

// ---- the loader, as its headers describe it (inventory.h, plugin_communication.h, lifecycle_events.h) ----------------------------------------------
enum : std::uint32_t { Ok = 0, Conflict = 9, Busy = 10, NotFound = 11, Refused = 99 };
enum class State { Loading, Active, Failed };
struct PageRec { std::string owner; std::uint32_t w = 0, h = 0; bool policy = false; Work work = Work::Inventory; };   // no size = reserved only
struct Fault { int call = -1; bool forGood = false; int second = -1; };   // our call number n is refused; forGood: and every later call of the same kind by the same plugin; second: this one too

struct Loader {
	bool                         extended = false;   // extended saves: a page for each plugin
	std::map<std::string, State> plugins;
	std::vector<PageRec>         pages;
	std::vector<std::pair<std::string, std::function<void()>>> atEnd;
	Fault                        fault;
	int                          calls = 0;
	std::string                  bad;   // forGood: "plugin/kind"
	std::string                  said;  // second: the two that were refused
	bool                         notOurs = false;   // the calls of an old bundle are not refused

	auto Refuse(const std::string& who, const char* kind) -> bool {
		if (notOurs) return false;
		const std::string key = who + "/" + kind;
		const int  n   = calls++;
		const bool now = n == fault.call || (n == fault.second && fault.second >= 0);
		if (now && fault.forGood) bad = key;
		if (now && fault.second >= 0) said += (said.empty() ? "" : " + ") + key;
		return now || key == bad;
	}
	auto Find(const std::string& who) -> PageRec* {
		for (auto& p : pages) if (p.owner == who) return &p;
		return nullptr;
	}
	auto Register(const std::string& who) -> std::uint32_t {
		if (Refuse(who, "register")) return Refused;
		if (extended ? Find(who) != nullptr : !pages.empty()) return Conflict;   // retail saves: one page, whoever has it
		pages.push_back({who});
		return Ok;
	}
	auto Unregister(const std::string& who) -> std::uint32_t {
		if (Refuse(who, "unregister")) return Busy;
		const auto n = std::erase_if(pages, [&](const PageRec& p) { return p.owner == who; });
		return n != 0 ? Ok : NotFound;
	}
	auto Size(const std::string& who, std::uint32_t w, std::uint32_t h) -> std::uint32_t {
		if (Refuse(who, "size")) return Refused;
		PageRec* p = Find(who);
		if (p == nullptr) return NotFound;
		p->w = w; p->h = h;
		return Ok;
	}
	auto Policy(const std::string& who) -> std::uint32_t {
		if (Refuse(who, "policy")) return Refused;
		PageRec* p = Find(who);
		if (p == nullptr) return NotFound;
		p->policy = true;
		return Ok;
	}
	auto Charms(const std::string& who, Work work) -> std::uint32_t {
		if (Refuse(who, "charms")) return Refused;
		PageRec* p = Find(who);
		if (p == nullptr) return NotFound;
		if (plugins[who] != State::Loading) return Busy;   // only while the page is staged = in the plugin's own load
		for (const auto& other : pages) if (&other != p && other.work != Work::Inventory) return Conflict;
		p->work = work;
		return Ok;
	}
	auto OnEnd(const std::string& who, std::function<void()> call) -> std::uint32_t {
		if (Refuse(who, "listener")) return Refused;
		atEnd.emplace_back(who, std::move(call));
		return Ok;
	}
	void Run(const std::string& who, const std::function<bool()>& load) {
		plugins[who] = State::Loading;
		if (load()) { plugins[who] = State::Active; return; }
		plugins[who] = State::Failed;   // everything it registered is gone
		std::erase_if(pages, [&](const PageRec& p) { return p.owner == who; });
		std::erase_if(atEnd, [&](const auto& l) { return l.first == who; });
	}
	void End() {
		const auto list = atEnd;
		for (const auto& [who, call] : list) if (plugins[who] == State::Active) call();
	}
};

// ---- the plugins -----------------------------------------------------------------------------------------------------------------------------------
enum class QolKind { None, FailsFirst, FailsLast, Old, New };           // FailsLast: takes the page, then its load fails after all
enum class UiKind { None, FailsLast, Old, OldModuleOff, New };
enum class His { None, First, Last, Refused };                         // Last: from another folder. Refused: beside ours, but the loader did not take it
struct Settings { bool on = true, bagToo = false; int size = 1; };
const char* const QolNames[] = {"no QoL", "QoL fails first", "QoL fails last", "old QoL", "new QoL"};
const char* const UiNames[]  = {"no UI", "UI fails last", "old UI", "old UI, module off", "new UI"};

struct Ours {   // what each of our two bundles is for the rule
	Loader&       l;
	std::string   me;
	std::uint32_t w, h;
	Work          work;
	Grip          grip {};
	auto Do(Step s) -> std::uint32_t {
		switch (s) {
		case Step::Register: return l.Register(me);
		case Step::Size:     return l.Size(me, w, h);
		case Step::Items:    return l.Policy(me);
		default:             return l.Charms(me, work);
		}
	}
	auto Back() -> bool { return l.Unregister(me) == Ok; }
	auto Alive() -> bool { return !l.Refuse(me, "ask") && l.plugins[me] != State::Failed && l.Find(me) != nullptr; }
};

struct Case { QolKind qol; UiKind ui; bool uiFirst; His his; bool extended; Settings set; };
auto NameOf(const Case& c) -> std::string {
	const std::string q = QolNames[static_cast<int>(c.qol)], u = UiNames[static_cast<int>(c.ui)];
	static const char* const his[] = {"", ", his first", ", his last", ", his refused"};
	return (c.uiFirst ? u + " then " + q : q + " then " + u) + his[static_cast<int>(c.his)] + (c.extended ? ", extended saves" : "") + ", size " + Sizes[c.set.size].key
		+ (c.set.on ? c.set.bagToo ? ", bag too" : "" : ", module off");
}

struct Start {   // one start of the game
	Loader l;
	Ours   qol, ui;
	bool   simple;
	Start(const Case& c, Fault f, bool simpleWay)
		: qol {l, "qol", Sizes[c.set.size].w, Sizes[c.set.size].h, WorkOf(c.set.on, c.set.bagToo)}, ui {l, "ui", HoldWidth, HoldHeight, WorkOf(c.set.on, c.set.bagToo)}, simple(simpleWay) {
		l.extended = c.extended;
		l.fault    = f;
		if (c.his == His::First) Dimentio();
		if (c.his == His::Refused) l.plugins["his"] = State::Failed;
		if (c.uiFirst) { Ui(c); Qol_(c); } else { Qol_(c); Ui(c); }
		if (c.his == His::Last) Dimentio();
		l.End();
	}
	Start(const Start&) = delete;
	auto operator=(const Start&) -> Start& = delete;

	void Dimentio() {   // his calls are not ours to refuse
		l.plugins["his"] = State::Active;
		if (l.extended || l.pages.empty()) l.pages.push_back({"his", 10, 12, true, Work::Page});
	}
	auto HisNow() -> bool { return l.plugins.count("his") != 0 && l.plugins["his"] != State::Failed; }
	auto SeeQol() -> QolSeen {
		const bool listed = !l.Refuse("ui", "list");
		QolSeen seen;
		seen.active = listed ? l.plugins.count("qol") != 0 && l.plugins["qol"] == State::Active : l.plugins.count("qol") != 0;
		seen.held   = seen.active && qolNew && Look(qol, qol.grip);
		return seen;
	}
	struct UiSide {
		Start& s;
		auto There() -> bool { return s.uiNew && s.l.plugins.count("ui") != 0 && s.l.plugins["ui"] == State::Active; }
		auto LetsGo() -> LetGo { return UiLetsGo(s.ui, s.ui.grip, s.uiTold); }
		auto Takes() -> bool { return UiAtEnd(false, s.SeeQol(), s.ui, s.ui.grip); }
		auto Holds() -> bool { return Look(s.ui, s.ui.grip); }
	};
	void OldUi(const Case& c) {   // Suite 0.1.0: takes the page in its load; refused = its module is off
		l.notOurs = true;
		if (l.Register("ui") == Ok) {
			(void)l.Size("ui", Sizes[c.set.size].w, Sizes[c.set.size].h);
			(void)l.Policy("ui");
			(void)l.Charms("ui", c.ui == UiKind::OldModuleOff ? Work::Inventory : WorkOf(c.set.on, c.set.bagToo));
		}
		l.notOurs = false;
	}
	void Ui(const Case& c) {
		uiNew = c.ui == UiKind::New || c.ui == UiKind::FailsLast;
		if (c.ui == UiKind::None) return;
		l.Run("ui", [&] {
			if (!uiNew) { if (c.his == His::None || c.his == His::Last) OldUi(c); return true; }   // it looks for his file beside ours
			uiTold = l.OnEnd("ui", [this] { (void)UiAtEnd(HisNow(), SeeQol(), ui, ui.grip); }) == Ok;
			if (!simple) (void)UiAtLoad(HisNow(), SeeQol(), ui, ui.grip);
			return c.ui == UiKind::New;
		});
	}
	void Qol_(const Case& c) {
		qolNew = c.qol == QolKind::New || c.qol == QolKind::FailsLast;
		if (c.qol == QolKind::None) return;
		l.Run("qol", [&] {
			if (!qolNew) return c.qol == QolKind::Old;
			(void)l.OnEnd("qol", [this] { (void)QolAtEnd(HisNow(), qol, qol.grip, UiSide {*this}); });
			does = QolAtLoad(HisNow(), qol, qol.grip, UiSide {*this});
			return c.qol == QolKind::New;
		});
	}
	auto Owner() -> std::string { return l.pages.size() == 1 && l.pages[0].w != 0 ? l.pages[0].owner : l.pages.empty() ? "nobody" : l.pages.size() == 1 ? "no size" : "two"; }
	bool       uiNew = false, qolNew = false, uiTold = false;
	SkCharmPage::Qol does = SkCharmPage::Qol::Off;
};

// ---- a character ----------------------------------------------------------------------------------------------------------------------------------
struct Charm { int x, y; int unique; };   // 1 x 1; unique 0 = none
struct Character {
	std::string        pageOwner = "ui";   // extended saves know it
	std::vector<Charm> page, bag;
	[[nodiscard]] auto Count() const -> std::size_t { return page.size() + bag.size(); }
};
auto Hero(int size) -> Character {
	const auto w = static_cast<int>(Sizes[size].w), h = static_cast<int>(Sizes[size].h);
	Character c;
	c.page = {{0, 0, 1}, {w - 1, 0, 0}, {0, h - 1, 0}, {w - 1, h - 1, 0}};   // a charm in the last cell
	c.bag  = {{0, 0, 2}, {1, 0, 2}, {2, 0, 0}};                              // two alike uniques
	return c;
}
struct Loaded { bool refused = false; std::size_t outOfPage = 0, spares = 0; };
// what a start of the game does to a character: seen in the game (page too small = refused, save untouched; no page = the charms are taken out) and
// told by our own settings page (any rule but "page only": the game deletes a second alike unique in the inventory)
auto LoadCharacter(Loader& l, Character& c) -> Loaded {
	Loaded   out;
	PageRec* page = l.extended ? l.Find(c.pageOwner) : l.pages.empty() ? nullptr : &l.pages[0];
	if (page != nullptr && page->w == 0) { out.refused = true; return out; }   // reserved without cells: not known, the worst is taken
	if (page != nullptr) for (const auto& charm : c.page) if (charm.x >= static_cast<int>(page->w) || charm.y >= static_cast<int>(page->h)) { out.refused = true; return out; }
	if (page == nullptr) { out.outOfPage = c.page.size(); c.page.clear(); }
	const bool pageOnly = std::any_of(l.pages.begin(), l.pages.end(), [](const PageRec& p) { return p.work == Work::Page; });
	if (!pageOnly) for (std::size_t a = 0; a < c.bag.size(); ++a) for (std::size_t b = a + 1; b < c.bag.size();) {
		if (c.bag[a].unique == 0 || c.bag[a].unique != c.bag[b].unique) { ++b; continue; }
		c.bag.erase(c.bag.begin() + static_cast<std::ptrdiff_t>(b));
		++out.spares;
	}
	return out;
}

// ---- the table of the plan (normal saves) ---------------------------------------------------------------------------------------------------------
// who has the page, and by which rule: "own" = the player's, "game" = the game's own (the page came after the load of its plugin)
struct Want { std::string owner; bool gamesRule = false; };
auto Table(const Case& c) -> Want {
	const bool qol = c.qol == QolKind::New;
	if (c.his == His::First) return {"his"};
	if (c.his == His::Last) {   // whoever had it first keeps it
		Case without = c;
		without.his  = His::None;
		const Want first = Table(without);
		const bool free = c.qol == QolKind::FailsLast && c.uiFirst && c.ui == UiKind::New;   // given to QoL, whose load failed: free until all are loaded, and he comes before that
		return first.owner == "nobody" || free ? Want {"his"} : first;
	}
	if (c.his == His::Refused && (c.ui == UiKind::Old || c.ui == UiKind::OldModuleOff)) return {qol ? "qol" : "nobody"};   // the old one stands down for his file
	switch (c.ui) {
	case UiKind::None:
	case UiKind::FailsLast: return {qol ? "qol" : "nobody"};
	case UiKind::Old:
	case UiKind::OldModuleOff: return qol && !c.uiFirst ? Want {"qol"} : Want {"ui", c.ui == UiKind::OldModuleOff};
	default:
		if (qol) return {"qol"};
		return {"ui", c.qol == QolKind::FailsLast && c.uiFirst};   // the page came to QoL first and then its load failed: late, the game's rule
	}
}

// Two calls refused in one start: any two, also the two tries of one step. The character loads, and no charm leaves the page while one of ours could have it.
struct Two { int runs = 0, spares = 0, out = 0; std::map<std::string, int> how; };
void TwoRefused(const Case& c, int calls, Two& two) {
	const Want want = Table(c);
	for (int a = 0; a < calls + 4; ++a) for (int b = a + 1; b < calls + 6; ++b) {
		Start s(c, {a, false, b}, false);
		if (s.l.said.find(" + ") == std::string::npos) continue;   // there were not that many calls
		++two.runs;
		Character         hero   = Hero(c.set.size);
		const std::size_t before = hero.Count();
		const Loaded      got    = LoadCharacter(s.l, hero);
		const std::string name   = NameOf(c) + ", refused: " + s.l.said;
		Check(!got.refused && hero.Count() + got.spares + got.outOfPage == before, name + ": refused or miscounted");
		if (got.spares != 0 && c.set.on && !c.set.bagToo && want.owner != "nobody" && !want.gamesRule) ++two.spares;
		if (got.outOfPage == 0 || want.owner == "nobody") continue;
		++two.out;
		++two.how[std::string(QolNames[static_cast<int>(c.qol)]) + (c.uiFirst ? " after " : " before ") + UiNames[static_cast<int>(c.ui)] + ": " + s.l.said];
	}
}

struct Sum { int cells = 0, runs = 0, faultRuns = 0, sparesNamed = 0, sparesOnce = 0, sparesForGood = 0, hopeless = 0, cleanFaults = 0; };

void OneRun(const Case& c, Fault f, bool simple, Sum& sum, int* calls) {
	Start s(c, f, simple);
	if (calls != nullptr) *calls = s.l.calls;
	++sum.runs;
	const bool        faulty = f.call >= 0;
	const std::string name = NameOf(c) + (faulty ? ", call " + std::to_string(f.call) + (f.forGood ? " refused for good" : " refused once") : "");
	const Want        want = Table(c);
	const std::string owner = s.Owner();
	// the loader refuses a page (or its cells) for good, and no second new bundle is there: nothing can be done, and nothing pretends otherwise
	const auto active  = [&](const char* id, bool isNew) { return isNew && s.l.plugins.count(id) != 0 && s.l.plugins[id] == State::Active; };
	const bool hopeless = (s.l.bad == "ui/register" || s.l.bad == "ui/size") ? !active("qol", s.qolNew) : (s.l.bad == "qol/register" || s.l.bad == "qol/size") && !active("ui", s.uiNew);
	if (hopeless && owner == "nobody") { ++sum.hopeless; return; }
	if (!faulty) Check(owner == want.owner, name + ": the page is with " + owner + ", not " + want.owner);
	else if (want.owner == "nobody") Check(owner == "nobody", name + ": the page is with " + owner);
	else if (owner == "nobody") Check(false, name + ": nobody has the page");
	else Check(owner == "qol" || owner == "ui" || owner == want.owner || (c.his == His::Last && owner == "his"),   // he comes last and takes what ours could not get
		 name + ": the page is with " + owner);

	Character         hero   = Hero(c.set.size);
	const std::size_t before = hero.Count();
	const Loaded      got    = LoadCharacter(s.l, hero);
	Check(!got.refused, name + ": the character is refused");
	Check(hero.Count() + got.spares + got.outOfPage == before, name + ": the count is wrong");
	if (want.owner != "nobody") Check(got.outOfPage == 0, name + ": charms were taken out of the page");
	// the spare unique: gone only when the player chose a rule that does so, or in the named cases
	const bool chosen = !c.set.on || c.set.bagToo, his = want.owner == "his";
	if (got.spares != 0 && !chosen && want.owner != "nobody") {
		const bool lateOnFault = faulty && s.l.pages.size() == 1 && s.l.pages[0].work == Work::Inventory;
		Check(want.gamesRule || lateOnFault, name + ": the spare unique is gone");
		++(want.gamesRule ? sum.sparesNamed : f.forGood ? sum.sparesForGood : sum.sparesOnce);
	}
	if (!faulty && !chosen && !his && want.owner != "nobody" && !want.gamesRule) Check(got.spares == 0, name + ": the spare unique is gone");
	if (!faulty && !want.gamesRule && want.owner != "nobody" && !his && s.l.pages.size() == 1) Check(s.l.pages[0].work == WorkOf(c.set.on, c.set.bagToo) && s.l.pages[0].policy, name + ": wrong rule or no policy");
}

template <class Each>
void AllCases(bool extended, Each&& each) {
	for (int q = 0; q < 5; ++q) for (int u = 0; u < 5; ++u) for (int order = 0; order < 2; ++order) for (int h = 0; h < 4; ++h)
		for (int size = 0; size < 6; ++size) for (int rule = 0; rule < 3; ++rule)
			each(Case {static_cast<QolKind>(q), static_cast<UiKind>(u), order == 1, static_cast<His>(h), extended, {rule != 2, rule == 1, size}});
}

auto RunTable(bool simple) -> Sum {
	Sum sum;
	AllCases(false, [&](const Case& c) {
		++sum.cells;
		int calls = 0;
		const int before = Faults;
		OneRun(c, {}, simple, sum, &calls);
		sum.cleanFaults += Faults - before;
		for (int n = 0; n < calls; ++n) for (const bool good : {false, true}) { ++sum.faultRuns; OneRun(c, {n, good}, simple, sum, nullptr); }
	});
	return sum;
}

auto TwoTable() -> Two {
	Two two;
	AllCases(false, [&](const Case& c) {
		if (c.his == His::Last || c.his == His::Refused || (c.set.size != 0 && c.set.size != 4) || c.set.bagToo) return;
		Start clean(c, {}, false);
		TwoRefused(c, clean.l.calls, two);
	});
	return two;
}

// Extended saves know the owner of a page. Only this is asked there: no fault without a reason, never two sets of charms, the charms of the UI Bundle's page
// stay as long as a UI Bundle has a page. What the move costs there is told in the release text.
void Extended() {
	int moved = 0, cells = 0;
	AllCases(true, [&](const Case& c) {
		if (c.his != His::None) return;
		++cells;
		Start s(c, {}, false);
		Character hero = Hero(c.set.size);
		const std::size_t before = hero.Count();
		const Loaded got = LoadCharacter(s.l, hero);
		Check(!got.refused && hero.Count() + got.spares + got.outOfPage == before, NameOf(c) + ": count");
		if (s.l.Find("ui") != nullptr) Check(got.outOfPage == 0, NameOf(c) + ": charms were taken out");
		if (c.ui == UiKind::New && c.qol == QolKind::New) { Check(s.Owner() == "qol", NameOf(c) + ": " + s.Owner()); moved += got.outOfPage != 0; }
	});
	std::printf("extended saves: %d cells, in %d of them (new UI + new QoL) the charms are taken out once, as the release text says\n", cells, moved);
}

// ---- held with 10 x 12, then the QoL Bundle comes with its smaller page: nothing may have got into a far cell --------------------------------------
// Every way into the page asks the policy of the page (inventory.h: host placement and preview; item.h: PolicyRejected). A held page says no to all.
void FarCells() {
	int tries = 0;
	for (int size = 0; size < 6; ++size) for (const bool policy : {true, false}) {
		Character hero = Hero(size);
		const std::size_t before = hero.page.size();
		for (int y = 0; y < static_cast<int>(HoldHeight); ++y) for (int x = 0; x < static_cast<int>(HoldWidth); ++x) for (const bool charm : {true, false}) {
			++tries;
			const bool taken = std::any_of(hero.page.begin(), hero.page.end(), [&](const Charm& c) { return c.x == x && c.y == y; });
			if (!taken && (!policy || HoldAdmits(false, charm) == Admit::Yes)) hero.page.push_back({x, y, 0});
		}
		const Case later {QolKind::New, UiKind::New, false, His::None, false, {true, false, size}};
		Start s(later, {}, false);
		const Loaded got = LoadCharacter(s.l, hero);
		if (policy) Check(!got.refused && hero.page.size() == before, std::string("held, then QoL with ") + Sizes[size].key + ": something got in");
		else Check(got.refused == (Sizes[size].w * Sizes[size].h < HoldWidth * HoldHeight), std::string("without the policy the test must see it: ") + Sizes[size].key);
	}
	Check(HoldAdmits(true, true) == Admit::Yes && HoldAdmits(true, false) == Admit::StayOnly, "what is in the save stays");
	std::printf("held page, then a smaller one: %d placements tried, none got in; without the policy the characters are refused (so the test sees it)\n", tries);
}

// The size could not be found out in one start: the biggest page, with a window, but charms only go out. The next start has the real size again.
void TakeOnlyStart() {
	for (int size = 0; size < 6; ++size) for (const bool takeOnly : {true, false}) {
		Character hero = Hero(size);
		const std::size_t before = hero.Count();
		const Case unsure {QolKind::New, UiKind::New, false, His::None, false, {true, false, 5}};
		Start now(unsure, {}, false);
		Check(!LoadCharacter(now.l, hero).refused, "unsure start: the character loads");
		hero.bag.erase(hero.bag.begin());   // one alike unique is enough here
		const std::size_t count = hero.Count();
		int in = 0;
		for (int t = 0; t < 20; ++t) {   // from the last cell backwards, as far away as it gets
			const int x = 9 - t % 10, y = 11 - t / 10;
			const bool taken = std::any_of(hero.page.begin(), hero.page.end(), [&](const Charm& c) { return c.x == x && c.y == y; });
			if (taken || hero.bag.empty() || PageAdmits(takeOnly, false, true) != Admit::Yes) continue;
			hero.page.push_back({x, y, 0});
			hero.bag.pop_back();
			++in;
		}
		hero.bag.push_back(hero.page.front());   // taking one out works
		hero.page.erase(hero.page.begin());
		const Case later {QolKind::New, UiKind::New, false, His::None, false, {true, false, size}};
		Start next(later, {}, false);
		const Loaded got = LoadCharacter(next.l, hero);
		const std::string name = std::string("unsure start, then ") + Sizes[size].key;
		if (takeOnly) Check(in == 0 && !got.refused && got.outOfPage == 0 && hero.Count() == count && count + 1 == before, name + ": " + std::to_string(in) + " got in" + (got.refused ? ", refused" : ""));
		else Check(in > 0 && got.refused == (size != 5), name + ": the test must see what happens without it");
	}
	Check(PageAdmits(false, false, true) == Admit::Yes && PageAdmits(false, false, false) == Admit::No && PageAdmits(false, true, false) == Admit::StayOnly && PageAdmits(true, true, true) == Admit::Yes, "what the page takes");
}

// Our buttons without the UI Bundle: never two in one place
void Places() {
	for (int bits = 0; bits < 64; ++bits) {
		const SkOwnPlaces::Shown s {(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0, (bits & 8) != 0, (bits & 16) != 0, (bits & 32) != 0};
		const auto at = SkOwnPlaces::Of(s);
		std::vector<int> used;
		if (s.identify) used.push_back(SkOwnPlaces::Identify);
		if (s.deposit) used.push_back(SkOwnPlaces::Deposit);
		if (s.stash) used.push_back(SkOwnPlaces::Stash);
		if (s.lock) used.push_back(SkOwnPlaces::Lock);
		const std::size_t fixed = used.size();
		if (at.armory != 0) used.push_back(at.armory);
		if (at.charms != 0) used.push_back(at.charms);
		std::sort(used.begin(), used.end());
		Check(std::adjacent_find(used.begin(), used.end()) == used.end(), "two buttons in one place, " + std::to_string(bits));
		Check((at.armory != 0) == (s.armory && fixed < 4) && (at.charms != 0) == (s.charms && fixed + (s.armory ? 1U : 0U) < 4), "a button without a place although one is free, " + std::to_string(bits));
	}
}

void SizesFit() {
	for (const auto& s : Sizes) Check(s.w <= HoldWidth && s.h <= HoldHeight, std::string("held page smaller than ") + s.key);
	for (const bool on : {false, true}) for (const bool bag : {false, true}) Check(WorkOf(on, bag, false) == Work::Page, "settings not known: only the page counts");
	Check(WorkOf(false, true) == Work::Inventory && WorkOf(true, true) == Work::Both && WorkOf(true, false) == Work::Page, "rules");
}

// the functions of a plugin that unloads: after Set(nullptr) none of them runs
std::atomic<bool> Unloaded {false};
std::atomic<int>  Late {0};
auto __cdecl GuestAnswer() noexcept -> bool { SwitchToThread(); if (Unloaded.load()) ++Late; return true; }
void __cdecl GuestCells(std::int32_t* w, std::int32_t* h) noexcept { *w = 1; *h = 1; }
void Guests() {
	const Functions functions {sizeof(Functions), GuestAnswer, GuestAnswer, GuestAnswer, GuestAnswer, GuestCells};
	Guest guest;
	std::atomic<bool> stop {false};
	std::atomic<int>  yes {0};
	std::vector<std::thread> threads;
	for (int i = 0; i < 4; ++i) threads.emplace_back([&] { while (!stop.load()) if (guest.Ask([](const Functions& f) { return f.isActive(); }, false)) ++yes; });
	for (int i = 0; i < 2000 || yes.load() < 2000; ++i) {
		Unloaded.store(false);
		guest.Set(&functions);
		SwitchToThread();
		guest.Set(nullptr);
		Unloaded.store(true);
	}
	stop.store(true);
	for (auto& t : threads) t.join();
	Check(Late.load() == 0 && yes.load() > 0 && !guest.There(), "a function ran after it was taken away: " + std::to_string(Late.load()));
	// a function that faults never comes back (the loader catches it): the end of the game does not wait for it for ever
	const Functions stuck {sizeof(Functions), []() noexcept -> bool { Sleep(5000); return true; }, GuestAnswer, GuestAnswer, GuestAnswer, GuestCells};
	guest.Set(&stuck);
	std::thread inside([&] { (void)guest.Ask([](const Functions& f) { return f.isActive(); }, false); });
	Sleep(200);
	const ULONGLONG from = GetTickCount64();
	guest.Set(nullptr);
	const auto waited = GetTickCount64() - from;
	inside.join();
	Check(waited >= 1500 && waited < 4000 && !guest.There(), "a call that does not come back: waited " + std::to_string(waited) + " ms");
	std::printf("service: given and taken away 2000 times or more under 4 threads, %d answers, %d too late\n", yes.load(), Late.load());
}

}  // namespace

auto main(int argc, char** argv) -> int {
	const bool simple = argc > 1 && std::string(argv[1]) == "simple";
	if (simple) {
		const Sum sum = RunTable(true);
		std::printf("simple way: %d cells, %d runs, %d checks, %d faults\n", sum.cells, sum.runs, Checks, Faults);
		return Faults != 0 ? 1 : 0;
	}
	Quiet = true;   // the test must see what is wrong with the simple way
	const Sum way = RunTable(true);
	const int seen = Faults;
	Quiet = false;
	Checks = Faults = 0;
	Check(seen > 0, "the simple way passed: the test is blind");
	std::printf("simple way (the UI Bundle waits for the end of loading): %d faults in %d runs, %d of them with nothing refused at all, as it must be\n", seen, way.runs, way.cleanFaults);

	const Sum sum = RunTable(false);
	std::printf("the rule: %d cells, %d runs with a refused call\n", sum.cells, sum.faultRuns);
	std::printf("spare unique gone by the game's own rule: %d runs in the named cells, %d with a call refused once, %d with a call refused for good\n", sum.sparesNamed, sum.sparesOnce, sum.sparesForGood);
	std::printf("nobody has the page because the loader refused it for good to the only new bundle: %d runs\n", sum.hopeless);
	const Two two = TwoTable();
	std::printf("two calls refused in one start: %d runs, spare unique gone in %d, charms taken out in %d\n", two.runs, two.spares, two.out);
	Check(two.runs > 4000 && std::all_of(two.how.begin(), two.how.end(), [](const auto& one) { return one.first.starts_with("QoL fails last after new UI: ui/"); }), "two refused: charms are taken out in a case that is not named");
	for (const auto& [what, n] : two.how) std::printf("  charms out: %s (%d)\n", what.c_str(), n);
	SizesFit();
	FarCells();
	TakeOnlyStart();
	Places();
	Extended();
	Guests();
	std::printf("%d checks, %d faults\n", Checks, Faults);
	return Faults != 0 ? 1 : 0;
}
