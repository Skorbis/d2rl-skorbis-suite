// Offline tests of armory_plan.cpp with a small pretend world that keeps the game's rules: one item per place, room in the stash,
// requirements at the moment an item is put on, no two-handed weapon beside a shield, an all-or-nothing step.
#include "../src/armory_view.h"
#include "armory_game.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>

using namespace Armory;

namespace {

int Failed = 0, Checked = 0;
#define CHECK(what) do { ++Checked; if (!(what)) { ++Failed; std::printf("FAILED line %d: %s\n", __LINE__, #what); } } while (false)

constexpr std::uint64_t TwoHanded = 1ULL << 40;   // in the id: this one needs both hands

struct World : Hands {
	State                          s;
	std::map<std::uint32_t, std::uint32_t> needs;   // skill -> the skill it needs
	bool                           whole = true;    // false: refuses a step with several moves (then it must go piece by piece)
	std::vector<Item>              vault;           // what it took, as it was worn
	std::map<std::uint64_t, std::uint64_t> again;   // a piece that came out of the vault is a new one for the game: old id -> new id
	int                            vaultBad = 0;    // one in so many calls of the vault goes wrong, in one of the ways the real one can
	std::mt19937                   dice {5};
	int                            failAt = -1, calls = 0, failFor = 1;   // the calls from number failAt on, failFor of them, are refused
	bool                           skillsOff = false;
	bool                           lies = false, paid = false;   // lies: does the refused step, but answers "no"
	bool                           unsure = false;               // the "no" of a refused step is not a sure one
	std::mt19937*                  chaos = nullptr;              // a refused step is "applied, not restored": every item of it ends up anywhere
	bool                           loses = false;                // ... or is gone
	std::vector<std::uint64_t>     gone;                         // these
	std::set<std::uint64_t>        nowhere;                      // still in the list, but in no place
	int                            steps = 0, after = 0, mostWorn = 0;   // steps taken; after something was gone; worn pieces in one step at the most
	int                            blindAt = -1, looks = 0;      // from this look on nothing can be read
	int                            vaultSteps = 0, goneInVaultStep = 0;
	bool                           ghosts = false, potion = false;   // what the vault destroyed stays in the list, in no place; a potion in an upper row of the belt
	std::vector<Seen>              ghost;
	std::map<std::uint64_t, Spot>  before;                       // where everything was at the first look
	bool                           twice = false;                // after the first step the first item is in the list two times
	Pretend::Idle                  idle;                         // back out of the vault and worn, but it does not count yet
	std::vector<std::string>       notes;
	bool                           stubborn = false;             // pieces that are red at the start stay red until they were off and on again
	std::set<std::uint64_t>        asleep;                       // these
	std::set<std::uint64_t>        redThen;                      // red when the last skill lost its last point

	bool                           noKeys = false;   // the game does not take the skill keys
	int                            keysSet = 0;
	std::map<std::uint64_t, std::uint32_t> gives;     // item -> the skill it gives while it is worn in the hand in use
	std::set<std::uint32_t>        tomes;             // skills of a tome or a scroll
	auto GearSkills() const -> std::set<std::uint32_t> {
		auto all = tomes;
		for (const auto& item : s.items) if (const auto it = gives.find(item.id); it != gives.end() && item.spot.where == Where::Body && item.spot.x < 11) all.insert(it->second);
		return all;
	}
	auto SkillsNow() -> std::set<std::uint32_t> override {
		auto all = GearSkills();
		for (const auto& one : s.points.skills) all.insert(one.first);
		return all;
	}
	auto Now() -> const State& { s.gearSkills = GearSkills(); return s; }   // as armory.cpp reads it
	auto SetKeys(const std::vector<KeyChange>& keys) -> bool override {
		CHECK(!skillsOff && !keys.empty());   // after the points and the mouse buttons
		++keysSet;
		if (noKeys) return false;
		for (const auto& change : keys) {
			auto& key = s.keys[static_cast<std::size_t>(change.key)];
			CHECK((key.skill != KeyLeave || key.item != 0) && change.to.skill != KeyLeave);   // not known = never touched
			CHECK(change.to.skill <= 5 || SkillsNow().count(static_cast<std::uint32_t>(change.to.skill)) == 1);   // the host refuses what is not there
			key = change.to;
		}
		return true;
	}

	auto Refuse() -> bool { const int n = calls++; return failAt >= 0 && n >= failAt && n < failAt + failFor; }
	auto SetStats(const Points& to, std::int32_t free) -> bool override {
		if (Refuse()) return false;
		s.points.strength = to.strength; s.points.energy = to.energy; s.points.dexterity = to.dexterity; s.points.vitality = to.vitality;
		s.freeStats = free;
		return true;
	}
	auto ChangeSkill(std::uint32_t skill, std::int32_t by, bool check) -> bool override {
		if (Refuse()) return false;
		const auto need = needs.find(skill);
		if (check && by > 0 && need != needs.end() && s.points.skills.find(need->second) == s.points.skills.end()) return false;
		const auto have = s.points.skills.find(skill);
		const int  rank = (have != s.points.skills.end() ? have->second : 0) + by;
		if (rank < 0 || s.freeSkills < by) return false;
		s.freeSkills -= by;
		if (rank == 0) { s.points.skills.erase(skill); redThen = Pretend::Reds(s); } else s.points.skills[skill] = rank;
		return true;
	}
	auto ReadPoints(Points& p, std::int32_t& a, std::int32_t& b) -> bool override { p = s.points; a = s.freeStats; b = s.freeSkills; return true; }
	std::int32_t                   leftWas = -1, rightWas = -1;   // before the points changed, as in armory.cpp
	void Pick(std::int32_t left, std::int32_t right) {   // the game takes only what is learned
		const auto may = [&](std::int32_t skill) { return skill >= 0 && (skill <= 5 || s.points.skills.find(static_cast<std::uint32_t>(skill)) != s.points.skills.end()); };
		if (may(left)) s.left = left;
		if (may(right)) s.right = right;
	}
	void Start(const State& state) { s = state; leftWas = s.left; rightWas = s.right; paid = false; }
	void HandsOffSkills() override { skillsOff = true; leftWas = s.left; rightWas = s.right; Pick(0, 0); }
	void HandsOnSkills(std::int32_t left, std::int32_t right) override { skillsOff = false; Pick(left >= 0 ? left : leftWas, right >= 0 ? right : rightWas); }
	static auto Fits(const State& st, const Item& item, const Spot& to) -> bool {
		if (to.where == Where::Body) {
			if (item.spot.where == Where::Body && item.red) return false;   // the mark is still on it
			for (const auto& o : st.items) {
				if (o.id == item.id || o.spot.where != Where::Body) continue;
				if (o.spot.x == to.x) return false;
				const bool pair = (o.spot.x == 4 && to.x == 5) || (o.spot.x == 5 && to.x == 4) || (o.spot.x == 11 && to.x == 12) || (o.spot.x == 12 && to.x == 11);
				if (pair && ((o.id | item.id) & TwoHanded) != 0) return false;
			}
			return Pretend::Meets(st, item, Pretend::Strong(st, {st.charmStrength, st.charmDexterity}, item.id));
		}
		const auto grid = std::find_if(st.grids.begin(), st.grids.end(), [&](const Grid& g) { return g.where == to.where && g.page == to.page; });
		const int  gw = grid != st.grids.end() ? grid->width : 10, gh = grid != st.grids.end() ? grid->height : 8;   // inventory, cube
		if (to.x < 0 || to.y < 0 || to.x + item.width > gw || to.y + item.height > gh) return false;
		for (const auto& o : st.items) {
			if (o.id == item.id || o.spot.where != to.where || o.spot.page != to.page) continue;
			if (o.spot.x < to.x + item.width && to.x < o.spot.x + o.width && o.spot.y < to.y + item.height && to.y < o.spot.y + o.height) return false;
		}
		return true;
	}
	void Chaos(const std::vector<Move>& moves, Token token, std::uint64_t tokenItem) {   // what the loader calls "could not restore every moved item"
		const auto roll = [&](unsigned n) { return (*chaos)() % n; };
		for (const auto& m : moves) {
			const auto it = std::find_if(s.items.begin(), s.items.end(), [&](const Item& i) { return i.id == m.item; });
			if (it == s.items.end()) continue;
			if (const auto what = roll(loses ? 4 : 2); what == 1) it->spot = m.to;
			else if (what >= 2) {
				gone.push_back(m.item);
				if (what == 2) s.items.erase(it); else { nowhere.insert(m.item); it->spot = {}; }
			}
		}
		if (loses && !s.items.empty() && roll(6) == 0) {   // one that had nothing to do with it
			const auto it = s.items.begin() + static_cast<std::ptrdiff_t>(roll(static_cast<unsigned>(s.items.size())));
			if (nowhere.count(it->id) == 0 && !it->token) { gone.push_back(it->id); s.items.erase(it); }   // a token that is gone is a used one: nobody can tell
		}
		Pretend::LookAgain(s, {s.charmStrength, s.charmDexterity}, asleep);
		if (token == Token::None || roll(2) == 0) return;
		paid = true;
		if (token == Token::Materials) --s.materials; else std::erase_if(s.items, [&](const Item& i) { return i.id == tokenItem; });
	}
	auto MoveAll(const std::vector<Move>& moves, Token token, std::uint64_t tokenItem) -> Answer override {
		if (steps++ == 0 && stubborn) asleep = Pretend::Reds(s);
		if (!gone.empty()) ++after;
		int worn = 0;
		for (const auto& m : moves) worn += m.from.where == Where::Body ? 1 : 0;
		mostWorn = (std::max)(mostWorn, worn);
		const Answer no  = unsure ? Answer::NotSure : Answer::Refused;
		const bool   lie = Refuse();
		if (lie && chaos != nullptr) { Chaos(moves, token, tokenItem); const auto say = static_cast<Answer>((*chaos)() % 3); return say == Answer::Done && token != Token::None && !paid ? Answer::NotSure : say; }   // and the answer is worth nothing
		if (lie && !lies) return no;
		if (!whole && moves.size() + (token != Token::None ? 1U : 0U) > 1) return Answer::Refused;
		CHECK(std::none_of(s.items.begin(), s.items.end(), [](const Item& i) { return i.spot.where == Where::Else; }) || again.empty());   // the cursor is free
		State next = idle.empty() ? s : Pretend::AsCounted(s, idle);
		std::vector<std::uint64_t> seen;
		bool worns = false;
		for (const auto& m : moves) {
			CHECK(std::find(seen.begin(), seen.end(), m.item) == seen.end());   // once per step
			seen.push_back(m.item);
			const auto it = std::find_if(next.items.begin(), next.items.end(), [&](const Item& i) { return i.id == m.item; });
			if (it == next.items.end() || !(it->spot == m.from) || !Fits(next, *it, m.to)) return Answer::Refused;
			it->spot = m.to;
			worns = worns || m.from.where == Where::Body || m.to.where == Where::Body;
			if (m.from.where == Where::Body || m.to.where == Where::Body) asleep.erase(m.item);
			if (m.to.where == Where::Body) it->red = false;
		}
		if (worns) Pretend::LookAgain(next, {next.charmStrength, next.charmDexterity}, asleep);
		else for (auto& i : next.items) if (idle.count(i.id) != 0) i.red = false;
		if (token == Token::Materials && --next.materials < 0) return Answer::Refused;
		if (token == Token::Loose) {
			const auto it = std::find_if(next.items.begin(), next.items.end(), [&](const Item& i) { return i.id == tokenItem && i.token; });
			if (it == next.items.end()) return Answer::Refused;
			next.items.erase(it);
		}
		if (token != Token::None) { CHECK(!paid); paid = true; }   // never twice
		if (worns) idle.clear();
		s = next;
		return lie ? Answer::NotSure : Answer::Done;
	}
	// The vault, as the real one is: its answer comes from a look of its own, but nobody can count on it. What it has a note of and is with the character
	// all the same is not in "vault": the next start of the character takes such a note out.
	void LookAgain() { idle.clear(); Pretend::LookAgain(s, {s.charmStrength, s.charmDexterity}, asleep); }
	auto LoaderPuts(const Item& i) const -> bool { return Pretend::LoaderPuts(s, i, {s.charmStrength, s.charmDexterity}, idle); }
	auto Bad() -> bool { return vaultBad > 0 && dice() % static_cast<unsigned>(vaultBad) == 0; }
	void Other(std::uint64_t but) {   // a piece that had nothing to do with it is gone
		if (chaos == nullptr || !loses || s.items.empty() || (*chaos)() % 4 != 0) return;
		const auto it = s.items.begin() + static_cast<std::ptrdiff_t>((*chaos)() % s.items.size());
		if (it->id != but && nowhere.count(it->id) == 0 && !it->token) { gone.push_back(it->id); s.items.erase(it); ++goneInVaultStep; }
	}
	auto ToVault(std::uint64_t item) -> Answer override {
		CHECK(s.vault);
		++vaultSteps;
		if (!gone.empty()) ++after;
		const auto at = [&] { return std::find_if(s.items.begin(), s.items.end(), [&](const Item& i) { return i.id == item; }); };
		CHECK(at() != s.items.end() && at()->spot.where == Where::Body && at()->vaultTakes);
		if (at() == s.items.end()) return Answer::Refused;
		const auto away = [&] {
			if (ghosts) ghost.push_back({at()->id, at()->key.code, at()->key.seed, {}, false});
			vault.push_back(*at());
			s.items.erase(at());
			LookAgain();
		};
		if (!Refuse() && !Bad()) { away(); return Answer::Done; }
		const auto what = dice() % 5;
		if (what == 1) away();                                          // it is in, and nobody can say so
		if (what == 2) { at()->spot = {Where::Else, 0, 0, 0}; LookAgain(); }   // not gone, but on the cursor, and no way back
		Other(item);
		return what == 0 ? Answer::Refused : what == 4 ? Answer::Done : Answer::NotSure;   // 3, 4 = it is still worn
	}
	auto FromVault(std::uint64_t item) -> Return override {
		++vaultSteps;
		if (!gone.empty()) ++after;
		const auto now = again.count(item) != 0 ? again[item] : item;
		const auto worn = [&](const Item& i) { return std::none_of(s.items.begin(), s.items.end(), [&](const Item& o) { return o.id != i.id && o.spot == before[item]; }); };
		if (const auto it = std::find_if(s.items.begin(), s.items.end(), [&](const Item& i) { return i.id == now; }); it != s.items.end()) {   // never left
			if (Bad()) return Return::NotYet;
			if (it->spot == before[item]) return Return::Worn;
			if (!worn(*it) || !LoaderPuts(*it)) return Return::NotYet;   // still on the cursor
			it->spot = before[item];
			LookAgain();
			return Return::Worn;
		}
		const auto it = std::find_if(vault.begin(), vault.end(), [&](const Item& i) { return i.id == item; });
		CHECK(it != vault.end());
		if (it == vault.end()) return Return::Never;
		if (!worn(*it)) return Return::NotYet;
		const bool later = Refuse(), bad = later || Bad();
		const auto what = bad ? dice() % 3 : 3;
		if (bad) Other(item);
		if (what == 0) {                                                  // could not be made
			if (ghosts && dice() % 2 == 0) ghost.push_back({item + (1ULL << 51), it->key.code, it->key.seed, {}, false});   // ... or it was, not whole, and is destroyed again
			return later ? Return::NotYet : Return::Never;
		}
		Item back = *it;
		vault.erase(it);
		back.id     = item + (1ULL << 50);
		again[item] = back.id;
		if (what == 1) back.spot = {Where::Else, 0, 0, 0};                 // made, but not at its place
		s.items.push_back(back);
		if (what != 1) Pretend::MadeAgain(s, back.id, {s.charmStrength, s.charmDexterity}, dice() % 2 == 0, idle, asleep);
		return what == 3 ? Return::Worn : what == 1 ? Return::NotYet : Return::Never;   // 2 = worn, and nobody can say so
	}
	auto Look(std::vector<Seen>& items, int& tokens) -> bool override {
		if (looks == 0) for (const auto& i : s.items) before[i.id] = i.spot;
		if (looks++ >= blindAt && blindAt >= 0) return false;
		for (const auto& i : s.items) items.push_back({i.id, i.key.code, i.key.seed, i.spot, nowhere.count(i.id) == 0, false, i.red && !i.broken && Pretend::IsOn(s, i)});
		items.insert(items.end(), ghost.begin(), ghost.end());
		if (potion) items.push_back({1ULL << 60, 7, 0, {}, true, true});
		if (twice && steps > 0 && !items.empty()) { items.push_back(items.front()); items.back().spot = {Where::Personal, 0, 9, 9}; }
		tokens = s.materials;
		return true;
	}
	void Note(const std::string& text) override { notes.push_back(text); }
};

std::uint64_t NextId = 1;
auto Piece(const char* name, Spot spot, int w, int h, int str = 0, int gives = 0) -> Item {
	Item i;
	i.id = NextId++;
	i.key.code = static_cast<std::uint32_t>(i.id * 7); i.key.quality = 7; i.key.seed = static_cast<std::uint32_t>(i.id * 1000003);
	if (i.id % 3 == 0) { i.key.seed = 0; i.key.code = static_cast<std::uint32_t>(10 * w + h); i.key.sum = static_cast<std::uint32_t>(i.id); }   // a runeword: no seed, and many have the same base
	i.name = name; i.spot = spot; i.width = w; i.height = h; i.needStrength = str; i.givesStrength = gives;
	return i;
}
auto Body(int b) -> Spot { return {Where::Body, 0, b, 0}; }
auto Stash(int x, int y) -> Spot { return {Where::Personal, 0, x, y}; }
auto Base() -> State {
	State s;
	s.classId = 1; s.level = 90;
	s.points = {100, 35, 25, 200, {{40, 20}, {41, 1}, {42, 20}}};
	s.least = {10, 35, 25, 10};
	s.grids = {{Where::Personal, 0, 10, 10}, {Where::Shared, 0, 10, 10}};
	s.materials = 2;
	s.left = 40; s.right = 42;
	s.keys.fill({KeyEmpty, false});
	s.keys[0] = {40, false}; s.keys[1] = {42, false}; s.keys[2] = {41, true}; s.keys[4] = {KeyLeave, false};   // the fifth: charges of an item
	return s;
}
auto Saved(const State& s, const char* name) -> Build {   // like the plugin saves it
	Build b;
	b.name = name; b.classId = s.classId; b.level = s.level; b.points = s.points; b.left = s.left; b.right = s.right; b.keys = s.keys;
	for (const auto& i : s.items) if (i.spot.where == Where::Body) b.gear.push_back({i.spot.x, i.key, i.name});
	return b;
}
auto Sorted(State s) -> std::vector<std::pair<std::uint64_t, Spot>> {
	std::vector<std::pair<std::uint64_t, Spot>> v;
	for (const auto& i : s.items) v.emplace_back(i.id, i.spot);
	std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
	return v;
}
auto SameWorld(const State& a, const State& b) -> bool {
	return Sorted(a) == Sorted(b) && a.points == b.points && a.freeStats == b.freeStats && a.freeSkills == b.freeSkills && a.materials == b.materials && a.left == b.left && a.right == b.right && a.keys == b.keys;
}
auto OldNumbers(const World& w) -> State {   // what came out of the vault is a new item for the game
	State s = w.s;
	for (auto& item : s.items) for (const auto& [old, now] : w.again) if (item.id == now) item.id = old;
	return s;
}
auto Contains(const std::vector<std::string>& lines, const std::string& text) -> bool { return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(text) != std::string::npos; }); }
auto Has(const Plan& p, const char* text) -> bool {
	return std::any_of(p.problems.begin(), p.problems.end(), [&](const std::string& t) { return t.find(text) != std::string::npos; });
}
auto Wears(const State& s, const Build& b) -> bool {
	State now = s;
	now.stops.clear();
	return MakePlan(now, b).Nothing();
}

void Format() {
	{   // charges of an item on a mouse button: written only when there are some, and nothing but a button and a skill
		Build b;
		b.name = "B";
		const auto plain = Write(b);
		CHECK(plain.find("mousecharges") == std::string::npos);
		b.mouseCharges = {-1, 246};
		Build back;
		CHECK(Read(Write(b), back) && back.mouseCharges == b.mouseCharges && back.right == -1);
		CHECK(Read(plain, back) && back.mouseCharges == (std::array<std::int32_t, 2> {-1, -1}));
	}
	State s = Base();
	s.items = {Piece("Harlequin \"Crest\"\n\xC3\xA9", Body(1), 2, 2), Piece("", Body(4), 1, 3)};
	s.items[0].key.affixes = {1, 2, 3, 4, 5, 4294967295U};
	Build b = Saved(s, "Meteor MF");
	b.colour = 0xFFA800;
	const auto text = Write(b);
	Build r;
	CHECK(Read(text, r));
	CHECK(Write(r) == text && r.name == b.name && r.colour == b.colour && r.gear.size() == 2 && r.gear[0].name == b.gear[0].name && r.gear[0].key == b.gear[0].key && r.points == b.points && r.keys == b.keys);
	CHECK(text.find("\nkey 1 40 0\n") != std::string::npos && text.find("\nkey 3 41 1\nkey 4 -1 0\nkey 6 -1 0\n") != std::string::npos);
	int taken = 0;
	for (std::size_t i = 0; i < text.size(); ++i) {   // one changed or missing byte is never accepted
		std::string bad = text;
		bad[i] = static_cast<char>(bad[i] == '1' ? '2' : '1');
		if (bad != text && Read(bad, r)) ++taken;
		if (Read(text.substr(0, i), r)) ++taken;
	}
	CHECK(taken == 0);
	CHECK(!Read("", r) && !Read(text + "x", r));
}

void Matching() {
	std::vector<Item> items {Piece("ring", Stash(0, 0), 1, 1), Piece("ring", Body(6), 1, 1)};
	if (items[0].key.seed == 0) items[0].key.seed = 5;
	items[1].key = items[0].key;   // two alike, one is worn
	CHECK(Find(items, items[0].key, 6, {false, false}) == 1);
	CHECK(Find(items, items[0].key, 6, {false, true}) == 0);
	ItemKey k = items[0].key;
	k.sum = 99;                    // same seed, a rune was put in since
	CHECK(Find(items, k, 1, {}) >= 0);
	k.seed += 1;
	CHECK(Find(items, k, 1, {}) == -1);
	k = items[0].key; k.seed = 0; items[0].key.seed = 0;
	CHECK(Find(items, k, 1, {}) == 1 || Find(items, k, 1, {}) == 0);
	k.sum = 5;                     // no seed and other rolls: not the same
	CHECK(Find(items, k, 1, {}) == -1);
	items[0].spot.where = Where::Else; items[1].spot.where = Where::Else;
	CHECK(Find(items, items[1].key, 6, {}) == -1);   // on the cursor
}

void GearOnly() {
	State s = Base();
	s.items = {Piece("Shako", Body(1), 2, 2), Piece("Ring A", Body(6), 1, 1), Piece("Ring B", Body(7), 1, 1), Piece("Tal", Stash(0, 0), 2, 2), Piece("junk", Stash(2, 0), 2, 4)};
	State t = s;
	t.items[0].spot = Stash(8, 8); t.items[3].spot = Body(1);
	std::swap(t.items[1].spot, t.items[2].spot);   // rings the other way round
	World w; w.s = s;
	const Build b = Saved(t, "Tal");
	const Plan  p = MakePlan(s, b);
	CHECK(p.gear.size() == 3 && !p.gear[0].stays && p.gear[1].stays && p.gear[2].stays && p.gear[1].index >= 0);
	CHECK(p.Ok() && p.moves.size() == 2 && !p.points && p.token == Token::None);
	CHECK(Run(p, w).end == End::Done && Wears(w.s, b) && w.s.materials == 2);
	CHECK(Run(MakePlan(w.s, b), w).end == End::Nothing);
	// one ring only, worn on the other hand: it is the build already
	State one = Base(); one.items = {Piece("Ring", Body(7), 1, 1)};
	State side = one; side.items[0].spot = Body(6);
	const Plan r = MakePlan(one, Saved(side, "ring"));
	CHECK(r.Ok() && r.Nothing() && r.gear.size() == 1 && r.gear[0].index == 0 && r.gear[0].stays);
	// one empty place in the build: that piece goes off too
	Build bare = b; bare.gear.erase(bare.gear.begin());
	CHECK(MakePlan(s, bare).Ok());
}

void Respec() {
	State s = Base();
	Build b = Saved(s, "x");
	b.points.strength = 50; b.points.vitality = 250;
	b.points.skills = {{41, 1}, {50, 20}, {49, 1}, {42, 10}};
	World w; w.s = s; w.needs = {{49, 50}, {50, 41}};
	Plan p = MakePlan(s, b);
	CHECK(p.Ok() && p.points && p.token == Token::Materials && p.freeSkillsAfter == 9 && p.freeStatsAfter == 0);
	CHECK(Run(p, w).end == End::Done && w.s.points == b.points && w.s.materials == 1 && w.s.freeSkills == 9 && !w.skillsOff);
	// no token anywhere
	s.materials = 0;
	CHECK(Has(MakePlan(s, b), "no Token"));
	// a loose one, the stash before the inventory
	s.items = {Piece("Token", Stash(0, 0), 1, 1), Piece("Token", {Where::Inventory, 0, 3, 3}, 1, 1)};
	s.items[0].token = s.items[1].token = true;
	p = MakePlan(s, b);
	CHECK(p.Ok() && p.token == Token::Loose && p.tokenItem == s.items[0].id);
	{   // Materials, shared pages, own stash, cube, inventory: in this order, wherever they stand in the list
		State o = s;
		o.items = {Piece("Token", {Where::Inventory, 0, 3, 3}, 1, 1), Piece("Token", {Where::Cube, 0, 0, 0}, 1, 1), Piece("Token", {Where::Shared, 4, 2, 2}, 1, 1), Piece("Token", Stash(0, 0), 1, 1)};
		for (auto& i : o.items) i.token = true;
		for (const auto where : {Where::Shared, Where::Personal, Where::Cube, Where::Inventory}) {
			const Plan next = MakePlan(o, b);
			CHECK(next.Ok() && next.token == Token::Loose && next.tokenSpot.where == where);
			std::erase_if(o.items, [&](const Item& i) { return i.id == next.tokenItem; });
		}
		CHECK(o.items.empty() && Has(MakePlan(o, b), "no Token"));
		o = s; o.materials = 1;
		CHECK(MakePlan(o, b).token == Token::Materials);
	}
	w.s = s; w.paid = false;
	CHECK(Run(p, w).end == End::Done && w.s.items.size() == 1);
	// on the cursor it does not count
	s.items = {Piece("Token", {Where::Else, 0, 0, 0}, 1, 1)}; s.items[0].token = true;
	CHECK(!MakePlan(s, b).Ok());
	// the setting: no token is needed and none is used up
	s = Base(); s.materials = 0; s.freePoints = true;
	p = MakePlan(s, b);
	CHECK(p.Ok() && p.points && p.token == Token::None);
	w = World {}; w.s = s; w.needs = {{49, 50}, {50, 41}};
	CHECK(Run(p, w).end == End::Done && w.s.points == b.points && !w.paid);
	s.materials = 2;
	CHECK(MakePlan(s, b).token == Token::None);
	// only free points are spent: no token
	State low = Base(); low.materials = 0; low.freeStats = 5; low.freeSkills = 1;
	Build up = Saved(low, "up"); up.points.vitality += 5; up.points.skills[60] = 1;
	p = MakePlan(low, up);
	CHECK(p.Ok() && p.token == Token::None && p.points);
	w.s = low; w.paid = false;
	CHECK(Run(p, w).end == End::Done && w.s.freeStats == 0 && w.s.freeSkills == 0);
	up.points.vitality += 1;
	CHECK(Has(MakePlan(low, up), "1 more stat"));
	up = Saved(low, "bad"); up.points.strength = 9;
	CHECK(!MakePlan(low, up).Ok());
	low.pointsKnown = false; up = Saved(low, "p"); up.points.vitality += 1;
	CHECK(!MakePlan(low, up).Ok());
	up = Saved(low, "other class"); up.classId = 2;
	CHECK(!MakePlan(low, up).Ok());
}

// Every line of the question stays inside its box: the ones the random builds bring (Random), and the longest there can be.
auto Fits(const View& v) -> bool {
	bool good = Wide(v.warning, AskSize) <= AskWide;
	for (const auto& line : v.question) good = good && Wide(line, AskSize) <= AskWide;
	if (!good) for (const auto& line : v.question) std::printf("%d wide: %s\n", Wide(line, AskSize), line.c_str());
	return good && v.question.size() + (v.warning.empty() ? 0 : 1) <= 5;
}
void Question() {
	View over;
	over.question = SaveQuestion();
	CHECK(Fits(over) && over.question.size() <= 4);
	for (int i = 1; i < 16; ++i) {
		View v;
		v.question = {OldGearText((i & 1) != 0, (i & 2) != 0, (i & 4) != 0, (i & 8) != 0), "Uses 1 Token of Absolution. You have 1234.", "Points, mouse skills, skill keys: as saved.", "Your mouse skills and skill keys change."};
		v.warning  = "12 pieces are missing. Their places stay empty.";
		CHECK(Fits(v));
	}
	CHECK(OldGearText(false, false, false, false).empty());
}

// The question counts every token Equip could take, wherever it lies; which one it takes is another matter (Respec).
void TokenCount() {
	State s = Base();
	Build b = Saved(s, "x");
	b.points.strength -= 5; b.points.vitality += 5;
	for (const auto where : {Where::Shared, Where::Personal, Where::Cube, Where::Inventory, Where::Else}) s.items.push_back(Piece("Token", {where, 0, 3, 3}, 1, 1));   // Else = on the cursor
	for (auto& i : s.items) i.token = true;
	s.items.push_back(Piece("Ring", Stash(5, 5), 1, 1));
	s.materials = 1;
	World w; w.Start(s);
	for (int left = 5; left > 0; --left) {   // paid one after the other: the number goes down by one each time
		const Plan p = MakePlan(w.s, b);
		const View v = MakeView(w.s, b, p);
		CHECK(v.tokens == left && v.inTab == (left == 5 ? 1 : 0) && (p.token == Token::Materials) == (left == 5));
		CHECK(!v.question.empty() && v.question.back() == "Uses 1 Token of Absolution. You have " + std::to_string(left) + ".");
		w.paid = false;
		CHECK(Run(p, w).end == End::Done);
		w.s.points = s.points;
	}
	CHECK(MakeView(w.s, b, MakePlan(w.s, b)).tokens == 0 && Has(MakePlan(w.s, b), "no Token"));
}

void Order() {
	// armor needs 150, amulet gives 30, belt needs 120 and gives 20: amulet, belt, armor
	State s = Base();
	s.items = {Piece("Armor", Stash(0, 0), 2, 3, 150), Piece("Amulet", Stash(2, 0), 1, 1, 0, 30), Piece("Belt", Stash(3, 0), 2, 1, 120, 20)};
	State t = s;
	t.items[0].spot = Body(3); t.items[1].spot = Body(2); t.items[2].spot = Body(8);
	const Build b = Saved(t, "str");
	World w; w.s = s;
	Plan p = MakePlan(s, b);
	CHECK(p.Ok() && p.moves.size() == 3 && p.moves[0].item == s.items[1].id && p.moves[2].item == s.items[0].id);
	CHECK(Run(p, w).end == End::Done);
	s.items[1].givesStrength = 10;
	p = MakePlan(s, b);
	CHECK(!p.Ok() && Has(p, "Armor needs 150 strength, you would have 110") && p.moves.empty());
	{	// the strength comes from the weapon of set I, and set II is in the hands
		State two = Base();
		two.items = {Piece("Boots", Stash(0, 0), 2, 2, 120), Piece("Claw", Body(4), 1, 3, 0, 30)};
		State on  = two;
		on.items[0].spot = Body(9);
		const Build claws = Saved(on, "claws");
		CHECK(MakePlan(two, claws).Ok());
		two.weaponSet = 1;
		CHECK(MakePlan(two, claws).problems == (std::vector<std::string> {"Boots needs 120 strength: take your other weapons first."}));
		{	// a worn broken piece is no reason then: nobody has to go to the smith for it
			State belt = two, wears = on;
			belt.items.push_back(Piece("Belt", Body(8), 2, 1, 0, 5));   // it would give strength
			belt.items.back().broken = true;
			wears.items = belt.items;
			wears.items[0].spot = Body(9);
			CHECK(MakePlan(belt, Saved(wears, "belt")).problems == (std::vector<std::string> {"Boots needs 120 strength: take your other weapons first."}));
			belt.items[1].givesStrength = 10; wears.items[1].givesStrength = 10;
			CHECK(MakePlan(belt, Saved(wears, "belt")).problems.front() == "Belt is broken: repair it first.");
		}
		two.items[1].givesStrength = 10;                      // not enough with these either: the numbers
		CHECK(Has(MakePlan(two, claws), "Boots needs 120 strength, you would have 100"));
	}
	s.charmStrength = 40;
	CHECK(MakePlan(s, b).Ok());
	// strength from the second weapon set does not count
	State u = Base();
	u.items = {Piece("Swap", Stash(0, 0), 1, 3, 0, 50), Piece("Helm", Stash(1, 0), 2, 2, 130)};
	t = u; t.items[0].spot = Body(11); t.items[1].spot = Body(1);
	CHECK(!MakePlan(u, Saved(t, "swap")).Ok());
	u.weaponSet = 1;
	CHECK(MakePlan(u, Saved(t, "swap")).Ok());
	// old gear gives the strength for the new gear only while it is worn: not possible
	State v = Base();
	v.items = {Piece("Old", Body(2), 1, 1, 0, 50), Piece("New", Stash(0, 0), 1, 1), Piece("Heavy", Stash(1, 0), 2, 3, 150)};
	t = v; t.items[0].spot = Stash(5, 5); t.items[1].spot = Body(2); t.items[2].spot = Body(3);
	CHECK(Has(MakePlan(v, Saved(t, "h")), "Heavy needs 150"));
}

void Weapons() {
	State s = Base();
	s.items = {Piece("Bow", Body(4), 2, 4), Piece("Sword", Stash(0, 0), 1, 3), Piece("Shield", Stash(1, 0), 2, 3), Piece("CTA", Body(11), 1, 3), Piece("Spirit", Body(12), 2, 3)};
	s.items[0].id |= TwoHanded;
	State t = s;
	t.items[0].spot = Stash(5, 5); t.items[1].spot = Body(4); t.items[2].spot = Body(5);
	World w; w.s = s;
	const Build shield = Saved(t, "shield"), bow = Saved(s, "bow");
	CHECK(Run(MakePlan(w.s, shield), w).end == End::Done && Wears(w.s, shield));
	CHECK(Run(MakePlan(w.s, bow), w).end == End::Done && Wears(w.s, bow));
	// the two sets change places: every item moves twice or into a free hand
	t = s;
	t.items[0].spot = Body(11); t.items[3].spot = Body(4); t.items[4].spot = Body(5);
	const Build other = Saved(t, "other");
	for (const bool whole : {true, false}) {
		w.s = s; w.whole = whole;
		CHECK(Run(MakePlan(w.s, other), w).end == End::Done && Wears(w.s, other));
		CHECK(Run(MakePlan(w.s, bow), w).end == End::Done && Wears(w.s, bow));
	}
}

void Room() {
	State s = Base();
	s.grids = {{Where::Personal, 0, 2, 4}};
	s.items = {Piece("Old armor", Body(3), 2, 3), Piece("New armor", Stash(0, 0), 2, 3), Piece("Old belt", Body(8), 2, 1), Piece("Boots", Stash(0, 3), 1, 1)};
	State t = s;
	t.items[0].spot = Stash(0, 0); t.items[1].spot = Body(3);
	CHECK(Has(MakePlan(s, Saved(t, "a")), "no room for Old armor"));   // nothing is taken off when it cannot be finished
	s.items.pop_back(); t.items.pop_back();
	CHECK(!MakePlan(s, Saved(t, "a")).Ok());
	s.grids.push_back({Where::Shared, 3, 2, 3});
	const Plan p = MakePlan(s, Saved(t, "a"));
	CHECK(p.Ok() && p.moves[0].to == Spot({Where::Shared, 3, 0, 0}));
	// the first swap makes the room for the second
	State u = Base();
	u.grids = {{Where::Personal, 0, 2, 3}};
	u.items = {Piece("Amulet old", Body(2), 1, 1), Piece("Belt new", Stash(0, 0), 2, 1), Piece("Amulet new", Stash(0, 1), 1, 1), Piece("junk", Stash(1, 1), 1, 2)};
	t = u; t.items[0].spot = Stash(0, 0); t.items[1].spot = Body(8); t.items[2].spot = Body(2);
	World w; w.s = u;
	CHECK(Run(MakePlan(u, Saved(t, "b")), w).end == End::Done);
}

// As the plugin fills it in: what comes off goes into the inventory, then the own stash, then the shared pages, page by page.
void OldGear() {
	State s = Base();
	s.grids = {{Where::Inventory, 0, 10, 4}, {Where::Personal, 0, 4, 4}, {Where::Shared, 0, 2, 4}, {Where::Shared, 1, 10, 10}};
	s.items = {Piece("Armor old", Body(3), 2, 3), Piece("Armor new", {Where::Shared, 1, 6, 5}, 2, 3), Piece("Helm old", Body(1), 2, 2), Piece("Helm new", Stash(0, 0), 2, 2), Piece("Boots", Body(9), 2, 2),
		Piece("Bow", Body(4), 2, 4), Piece("Sword", {Where::Shared, 1, 0, 0}, 1, 3), Piece("charms", {Where::Inventory, 0, 0, 0}, 7, 4), Piece("junk", {Where::Inventory, 0, 9, 0}, 1, 4)};
	State t = s;
	for (const std::size_t i : {0U, 2U, 4U, 5U}) t.items[i].spot = {Where::Else, 0, 0, 0};
	t.items[1].spot = Body(3); t.items[3].spot = Body(1); t.items[6].spot = Body(4);
	const Build b = Saved(t, "Fortitude");
	for (const bool whole : {true, false}) {
		World w; w.s = s; w.whole = whole;
		const Plan p = MakePlan(s, b);
		const auto end = Run(p, w);
		CHECK(end.end == End::Done && Wears(w.s, b) && w.s.items.size() == s.items.size());
		int inventory = 0, own = 0, shared = 0;
		for (const std::size_t i : {0U, 2U, 4U, 5U}) {
			const auto where = w.s.items[i].spot.where;
			inventory += where == Where::Inventory; own += where == Where::Personal; shared += where == Where::Shared;
		}
		CHECK(inventory == 1 && inventory + own + shared == 4 && own >= 1);   // two free columns: one piece fits, the largest first
		CHECK(w.s.items[5].spot.where == Where::Inventory);                   // the bow is the largest one
		const auto said = Report(s, b, p, end);
		CHECK(said.size() >= 3 && said[0] == "\"Fortitude\" is on: 3 pieces put on." && said[1].rfind("Now in your ", 0) == 0);
	}
	// everything is full: nothing moves
	State full = s;
	full.grids.resize(1);
	const Plan no = MakePlan(full, b);
	CHECK(!no.Ok() && no.moves.empty() && Has(no, "There is no room for"));
	World w; w.s = full;
	CHECK(Run(no, w).end == End::Nothing && w.calls == 0 && SameWorld(w.s, full));
}

// Everything is full: the biggest old piece goes into the vault, and only as many as must.
void IntoTheVault() {
	State s = Base();
	s.grids = {{Where::Personal, 0, 2, 3}};
	s.items = {Piece("Helm old", Body(1), 2, 2), Piece("Armor old", Body(3), 2, 3), Piece("Ring old", Body(6), 1, 1), Piece("Armor new", Stash(0, 0), 2, 3)};
	State t = s;
	t.items[0].spot = t.items[2].spot = Stash(9, 9);
	t.items[1].spot = Stash(5, 5); t.items[3].spot = Body(3);
	const Build b = Saved(t, "x");
	Plan p = MakePlan(s, b);
	CHECK(!p.Ok() && p.noRoom && p.moves.empty() && Has(p, "make some in your inventory or stash"));   // no vault: as always
	s.vault = true;
	for (auto& item : s.items) { item.vaultTakes = item.spot.where == Where::Body; item.vaultNot = "one like it is in the vault"; }
	p = MakePlan(s, b);
	CHECK(p.Ok() && !p.noRoom && p.toVault.size() == 1 && p.moves.front().item == s.items[1].id && p.moves.front().to.where == Where::Vault && p.moves.size() == 4);   // the armor: its place frees the most. The others have room then
	World w; w.s = s;
	const auto end  = Run(p, w);
	const auto said = Report(s, b, p, end);
	CHECK(end.end == End::Done && Wears(w.s, b) && w.vault.size() == 1 && w.s.items.size() == 3);
	CHECK(said.size() == 3 && said[2] == "Now in the vault: Armor old. You can take it out there after you left the game and came back with this character.");
	CHECK(MakeView(s, b, p).question == std::vector<std::string>({"1 piece goes on.", "Old gear: stash and vault.", "No token is used."}));
	{   // all four places are one line
		Plan four = p;
		four.moves = {{s.items[0].id, Body(1), {Where::Inventory, 0, 0, 0}}, {s.items[1].id, Body(3), {Where::Vault, 0, 0, 0}}, {s.items[2].id, Body(6), Stash(0, 0)}};
		CHECK(MakeView(s, b, four).question[1] == "Old gear: inventory, stash and vault.");
	}
	CHECK(!Long({"There is no room for X: make some in your inventory or stash."}) && Long({"There is no room for The Stone of Jordan, and the vault can not take it: one like it is in the vault."}));
	CHECK(!Long({"Open your stash first."}, true) && !Long({"There is no room for X: make some in your inventory or stash."}, true) && Long({"a", "b"}, true));
	CHECK(Long({"There is no room for The Stone of Jordan, and the vault can not take it: its sockets were changed, leave the game and come back first."}, true));
	CHECK(RowsAt("one two", 10000, 20) == std::vector<std::string> {"one two"} && RowsAt("one two", 1, 20) == (std::vector<std::string> {"one", "two"}) && RowsAt("", 10, 20).empty());
	// the vault says no to that one: the next one, when that is enough
	s.items[1].vaultTakes = false;
	p = MakePlan(s, b);
	CHECK(!p.Ok() && p.noRoom && p.toVault.empty() && Has(p, "There is no room for Armor old, and the vault can not take it: one like it is in the vault."));   // the helm's place frees nothing for the armor
	s.items[1].vaultTakes = true;
	// refused at the last step: back out of the vault, and the token is still there
	Build points = b; points.points.strength -= 5; points.points.vitality += 5;
	p = MakePlan(s, points);
	CHECK(p.Ok() && p.token == Token::Materials);
	const int  all = [&] { World n; n.s = s; (void)Run(p, n); return n.calls; }();
	int        back = 0;
	for (int at = 0; at < all; ++at) for (const int times : {1, 2, 3}) {
		w = World {}; w.Start(s); w.failAt = at; w.failFor = times;
		const auto undone = Run(p, w);
		CHECK(w.s.items.size() + w.vault.size() == s.items.size() && (undone.end == End::Done ? w.vault.size() == 1 && w.s.materials == 1 : undone.end == End::Undone && w.vault.empty() && w.s.materials == 2));
		back += undone.end == End::Undone;
	}
	CHECK(back > 5);
	// the piece for the vault is the last move of all: the token is a step after it
	State bare = Base();
	bare.grids = {{Where::Personal, 0, 1, 1}};
	bare.items = {Piece("Armor old", Body(3), 2, 3)};
	bare.vault = bare.items[0].vaultTakes = true;
	State none = bare; none.items.clear();
	Build off = Saved(none, "off"); off.points.strength -= 5; off.points.vitality += 5;
	w = World {}; w.Start(bare);
	p = MakePlan(bare, off);
	CHECK(p.Ok() && p.moves.size() == 1 && Run(p, w).end == End::Done && w.vault.size() == 1 && w.s.materials == 1);
	// it can not come back: the text names it
	struct Stuck final : World {   // the vault says no for good to one of them, "never" = to all: each such answer took the game a look at everything
		std::map<std::uint64_t, int> asked;
		std::uint64_t                never = 0;
		auto FromVault(std::uint64_t item) -> Return override { ++asked[item]; return never != 0 && item != never ? World::FromVault(item) : Return::Never; }
	} stuck;
	stuck.Start(s); stuck.failAt = all - 1; stuck.failFor = 3;
	p = MakePlan(s, points);
	const auto broken = Run(p, stuck);
	const auto lines  = Report(s, points, p, broken);
	const auto has    = [](const std::vector<std::string>& list, const std::string& text) { return std::any_of(list.begin(), list.end(), [&](const std::string& l) { return l.find(text) != std::string::npos; }); };
	CHECK(broken.end == End::Broken && !broken.lost && broken.vault == std::vector<std::uint64_t> {s.items[1].id} && stuck.vault.size() == 1);
	CHECK(stuck.asked[s.items[1].id] == 1);   // once and not again: a second time can not be better
	CHECK(has(lines, "In the vault, not lost: Armor old. You can take it out there after you left the game and came back with this character.") && has(lines, "No token was used") && has(lines, "Nothing is lost"));
	// a piece that only changes its place is not one of the old ones: it stays at hand
	State ring = Base();
	ring.grids = {{Where::Personal, 0, 1, 1}};
	ring.items = {Piece("Ring A", Body(6), 1, 1), Piece("Ring B", Body(7), 1, 1), Piece("Ring C", Stash(0, 0), 1, 1)};
	ring.vault = true;
	for (auto& item : ring.items) item.vaultTakes = true;
	State other = ring;
	other.items[0].spot = Body(7); other.items[1].spot = Stash(5, 5); other.items[2].spot = Body(6);
	p = MakePlan(ring, Saved(other, "x"));
	CHECK(p.toVault.count(ring.items[0].id) == 0);
	for (const auto& move : p.moves) CHECK(move.from.where != Where::Vault);

	// "yes" and it is still worn; "not known" and it is gone, on the cursor or still worn: never forward, and what can go back does
	p = MakePlan(s, b);
	struct Odd final : World {
		int how = 0;
		auto ToVault(std::uint64_t item) -> Answer override {
			const auto it = std::find_if(this->s.items.begin(), this->s.items.end(), [&](const Item& i) { return i.id == item; });
			if (how == 1) { vault.push_back(*it); this->s.items.erase(it); }
			if (how == 2) it->spot = {Where::Else, 0, 0, 0};
			if (how == 4) { vault.push_back(*it); const auto id = it->id; this->s.items.erase(it); std::erase_if(this->s.items, [&](const Item& i) { return i.id != id && i.spot == Body(1); }); return Answer::Done; }   // and the helm is gone
			if (how == 5) { this->s.items.erase(it); return Answer::Refused; }   // "no", but it is nowhere
			return how == 0 ? Answer::Done : how == 6 ? Answer::Refused : Answer::NotSure;
		}
	};
	for (int how = 0; how <= 6; ++how) {
		Odd odd; odd.Start(s); odd.how = how; odd.ghosts = true;
		const auto out  = Run(p, odd);
		const auto told = Report(s, b, p, out);
		CHECK(odd.steps == 0);   // nothing else was moved after it
		if (how <= 3 || how == 6) { CHECK(out.end == End::Undone && odd.vault.empty() && odd.s.items.size() == s.items.size()); continue; }
		CHECK(out.end == End::Broken && out.lost && odd.vaultSteps == 0 && out.vault.size() == odd.vault.size() && told.back().size() < 230);
		CHECK(how == 5 ? out.text == "CAREFUL, missing: Armor old. Equip stopped. Read the chat." && !has(told, "in the vault")
			: out.text == "CAREFUL, missing: Helm old. Equip stopped. Read the chat." && has(told, "Armor old is in the vault. When you put the old character back, you have it again.") && !has(told, "take it out") && has(told, "missing after a step of Equip: Helm old (Head)."));
	}
	{   // two runewords without a seed on the same base, in the hands of both weapon sets: each comes back as itself, wherever the Equip is refused
		State two = Base();
		two.grids = {{Where::Personal, 0, 1, 1}};
		two.items = {Piece("Spirit A", Body(4), 1, 3), Piece("Spirit B", Body(11), 1, 3), Piece("Enigma", Body(3), 2, 3)};
		for (auto& item : two.items) { item.key.seed = 0; item.key.code = 77; item.vaultTakes = true; }
		two.vault = true;
		State empty = two; empty.items.clear();
		Build off2 = Saved(empty, "off"); off2.points.strength -= 5; off2.points.vitality += 5;
		const Plan plan = MakePlan(two, off2);
		CHECK(plan.Ok() && plan.toVault.size() == 3);
		const int calls = [&] { World n; n.Start(two); CHECK(Run(plan, n).end == End::Done && n.vault.size() == 3); return n.calls; }();
		for (int at = 0; at < calls; ++at) for (const bool ghosts : {false, true}) {
			w = World {}; w.Start(two); w.failAt = at; w.ghosts = ghosts;
			const auto out = Run(plan, w);
			CHECK(out.end == End::Undone && !out.lost && SameWorld(OldNumbers(w), two) && w.vault.empty());
		}
	}
	{   // three pieces in the vault, the middle one does not come back: asked once, the others are on again
		State three = Base();
		three.grids.clear();
		three.items = {Piece("Helm old", Body(1), 2, 2), Piece("Armor old", Body(3), 2, 3), Piece("Ring old", Body(6), 1, 1)};
		for (auto& item : three.items) item.vaultTakes = true;
		three.vault = true;
		Build bareAll = Saved(three, "Bare");
		Plan  plan;
		for (const auto& item : three.items) { plan.moves.push_back({item.id, item.spot, {Where::Vault, 0, 0, 0}}); plan.toVault[item.id] = item.name; plan.names[item.id] = item.name; }
		plan.token = Token::Materials;                       // refused as the last step
		Stuck kept; kept.Start(three); kept.never = three.items[1].id; kept.failAt = 3;
		const auto out = Run(plan, kept);
		CHECK(out.end == End::Broken && !out.lost && kept.vault.size() == 1 && kept.s.items.size() == 2 && kept.s.materials == three.materials);
		CHECK(!Contains(out.lines, "CAREFUL") && Contains(out.lines, "In the vault, not lost: Armor old."));
		// it comes, but without a rune, and the game does not take it away again: that is never "as before"
		struct Spoiled final : World { auto FromVault(std::uint64_t item) -> Return override { const auto r = World::FromVault(item); return item == bad && r == Return::Worn ? Return::Unwhole : r; } std::uint64_t bad = 0; } spoiled;
		spoiled.Start(three); spoiled.bad = three.items[1].id; spoiled.failAt = 3;
		const auto rune = Run(plan, spoiled);
		CHECK(rune.end == End::Broken && rune.lost && rune.text == "CAREFUL, empty sockets: Armor old. Equip stopped. Read the chat." && Contains(rune.lines, "CAREFUL: Armor old (Armor) came back out of the vault without all that was in its sockets."));
		CHECK(!Contains(rune.lines, "Nothing is lost") && Contains(rune.lines, "To get everything back:") && Contains(rune.lines, "Helm old is in the vault"));
		CHECK(kept.asked[three.items[0].id] == 1 && kept.asked[three.items[1].id] == 1 && kept.asked[three.items[2].id] == 1);
	}
	{   // the belt goes into the vault, then a potion is in its upper row: whatever the plan says, it stays on
		State girdle = Base();
		girdle.grids = {{Where::Personal, 0, 1, 1}};
		girdle.items = {Piece("Belt old", Body(8), 2, 1)};
		girdle.vault = girdle.items[0].vaultTakes = true;
		State bare2 = girdle; bare2.items.clear();
		const Plan gone = MakePlan(girdle, Saved(bare2, "off"));
		CHECK(gone.Ok() && gone.toVault.size() == 1);
		w = World {}; w.Start(girdle); w.potion = true;
		CHECK(Run(gone, w).end == End::Undone && w.vaultSteps == 0 && w.s.items.size() == 1);
		w = World {}; w.Start(girdle);
		CHECK(Run(gone, w).end == End::Done && w.vault.size() == 1);
		girdle.potionsInUpperRows = true;
		CHECK(!MakePlan(girdle, Saved(bare2, "off")).Ok());
	}
}

// Pieces that are nowhere: the others go on, their places stay empty, and what was worn there goes off.
void Missing() {
	State s = Base();
	s.items = {Piece("Shako", Stash(0, 0), 2, 2), Piece("Mail", Body(3), 2, 3), Piece("Ring", Body(6), 1, 1)};
	State t = s;
	t.items[0].spot = Body(1); t.items[1].spot = Stash(5, 5);
	t.items.push_back(Piece("Enigma", Body(3), 2, 3)); t.items.push_back(Piece("Boots", Body(9), 2, 2));
	const Build b = Saved(t, "x");
	const Plan  p = MakePlan(s, b);
	CHECK(p.Ok() && p.missing == 2 && p.gear.size() == 4);
	World w; w.s = s;
	const auto end = Run(p, w);
	CHECK(end.end == End::Done && w.s.items[0].spot == Body(1) && w.s.items[1].spot.where != Where::Body && w.s.items[2].spot == Body(6) && w.s.items.size() == 3);
	const auto said = Report(s, b, p, end);
	CHECK(said.size() == 3 && said[1] == "Now in your stash: Mail." && said[2] == "Not found, so its place is empty: Enigma (Armor), Boots (Boots).");
	const Plan again = MakePlan(w.s, b);
	CHECK(again.Ok() && again.Nothing() && again.missing == 2 && Run(again, w).end == End::Nothing);
	// one found again since the question: another plan
	State back = s; back.items.push_back(t.items[3]); back.items[3].spot = Stash(5, 5);
	CHECK(!MakePlan(back, b).Same(p));
	// only other hands: these pieces are put on too, and points alone are no pieces
	State hands = Base();
	hands.items = {Piece("Staff", Body(4), 1, 3), Piece("Wand", Body(11), 1, 2)};
	State sets = hands; std::swap(sets.items[0].spot, sets.items[1].spot);
	const Build other = Saved(sets, "s");
	const Plan  both  = MakePlan(hands, other);
	World h; h.s = hands;
	const auto all = Run(both, h);
	CHECK(all.end == End::Done && Report(hands, other, both, all) == std::vector<std::string> {"\"s\" is on: 2 pieces put on."});
	Build free = Saved(hands, "p");
	free.points.strength += 1; State rich = hands; rich.freeStats = 5;
	const Plan  spend = MakePlan(rich, free);
	World r; r.s = rich;
	const auto spent = Run(spend, r);
	CHECK(spent.end == End::Done && Report(rich, free, spend, spent) == std::vector<std::string> {"\"p\" is on: points set as saved."});
	// a missing piece gives no strength to the others
	State low = Base();
	low.items = {Piece("Heavy", Stash(0, 0), 2, 3, 150)};
	State want = low; want.items[0].spot = Body(3); want.items.push_back(Piece("Belt of strength", Body(8), 2, 1, 0, 60));
	CHECK(Has(MakePlan(low, Saved(want, "h")), "Heavy needs 150"));
	// nothing is there at all: everything worn goes off, nothing is lost
	State none = Base();
	none.items = {Piece("Cap", Body(1), 2, 2)};
	State far = Base(); far.items = {Piece("Gone", Body(1), 2, 2)};
	const Plan bare = MakePlan(none, Saved(far, "g"));
	World v; v.s = none;
	CHECK(bare.Ok() && bare.moves.size() == 1 && Run(bare, v).end == End::Done && v.s.items.size() == 1 && v.s.items[0].spot.where != Where::Body);
}

// The skills on the mouse buttons: set also when no point changes, and only learned ones.
void MouseSkills() {
	State s = Base();
	Build b = Saved(s, "x");
	CHECK(MakePlan(s, b).Nothing());
	b.left = 0; b.right = 41;
	Plan p = MakePlan(s, b);
	CHECK(p.Ok() && !p.Nothing() && p.hands && !p.points && p.moves.empty() && p.token == Token::None);
	World w; w.Start(s);
	const auto end = Run(p, w);
	CHECK(end.end == End::Done && w.s.left == 0 && w.s.right == 41 && w.s.points == s.points && w.s.materials == 2 && w.calls == 0 && MakePlan(w.s, b).Nothing());
	CHECK(Report(s, b, p, end) == std::vector<std::string> {"\"x\" is on: the skills on your mouse buttons."});
	// not learned, or none saved: that button stays as it is, and it is no difference
	b.left = 99; b.right = -1;
	p = MakePlan(s, b);
	CHECK(p.Nothing() && p.left == -1 && p.right == -1);
	// learned only with the points of the build
	b.left = 50; b.right = 42; b.points.skills = {{41, 1}, {42, 20}, {50, 20}};
	p = MakePlan(s, b);
	w = World {}; w.Start(s);
	CHECK(p.Ok() && p.hands && p.points && Run(p, w).end == End::Done && w.s.left == 50 && w.s.right == 42);
	// another skill since the question: not the same any more
	State other = s; other.right = 41;
	b = Saved(s, "y");
	CHECK(!MakePlan(other, b).Same(MakePlan(s, b)));
	// refused on the way: the old skills are back
	b.left = 50; b.points.skills = {{41, 1}, {42, 20}, {50, 20}};
	w = World {}; w.Start(s); w.failAt = 2;
	CHECK(Run(MakePlan(s, b), w).end == End::Undone && SameWorld(w.s, s) && w.s.left == 40);
}

// "The game did not take all skill keys" only when one really never arrived.
void KeysOnTheirWay() {
	const std::vector<KeyChange> asked {{0, {40, false}}, {3, {KeyEmpty, false}}, {7, {54, true}}};
	SkillKeys now; now.fill({KeyEmpty, false}); now[3] = {41, false};
	KeyWait w {asked, 1, 1000};
	SkillKeys seen = now;
	w.Over(seen);
	CHECK(seen[0].skill == 40 && seen[3].skill == KeyEmpty && seen[7] == SkillKey({54, true}) && !w.Late(1000 + KeyWait::Patience));
	for (const auto& change : asked) w.Arrived(change.key);
	CHECK(w.keys.empty() && !w.Late(600000));   // all there: no word minutes later, whatever the player did to the keys since
	seen = now; w.Over(seen);
	CHECK(seen == now);
	w = {asked, 1, 1000};
	w.Arrived(0); w.Arrived(3); w.Arrived(12);  // one is missing, and a key nobody asked for
	CHECK(!w.Late(2000) && w.Late(600000) && !w.Late(600001));   // told once
}

// Keys of skills that need no own point: worn gear gives them, or a tome. And keys for the charges of an item.
void GearKeys() {
	const auto key = [](State& s, int n) -> SkillKey& { return s.keys[static_cast<std::size_t>(n - 1)]; };
	State s = Base();
	key(s, 5) = {KeyEmpty, false};
	s.items = {Piece("Enigma", Body(3), 2, 3), Piece("Mail", Stash(0, 0), 2, 3), Piece("CTA", Body(11), 1, 3)};
	World w; w.gives = {{s.items[0].id, 54}, {s.items[2].id, 149}};
	{   // a tome: another build takes its key, and it comes back. Without the tome the key stays as it is
		State a = s; key(a, 8) = {220, false};
		State b = s; key(b, 8) = {KeyEmpty, false};
		const Build with = Saved(a, "portal"), without = Saved(b, "no portal");
		w.Start(a); w.tomes = {220};
		CHECK(MakePlan(w.Now(), with).Nothing());
		CHECK(Run(MakePlan(w.Now(), without), w).end == End::Done && w.s.keys[7].skill == KeyEmpty);
		const Plan back = MakePlan(w.Now(), with);
		CHECK(back.keys.size() == 1 && Run(back, w).end == End::Done && w.s.keys[7] == SkillKey({220, false}) && MakePlan(w.Now(), with).Nothing());
		w.Start(b); w.tomes.clear();
		CHECK(MakePlan(w.Now(), with).Nothing());
	}
	// Enigma on with Teleport on its key, then Mail, then Enigma again
	State on = s; key(on, 7) = {54, false}; key(on, 9) = {149, false};   // 149: from the other hands, not there now
	const Build teleport = Saved(on, "Enigma");
	State off = s; std::swap(off.items[0].spot, off.items[1].spot); key(off, 7) = {41, false}; key(off, 3) = {KeyEmpty, false};
	const Build mail = Saved(off, "Mail");
	w.Start(on);
	CHECK(MakePlan(w.Now(), teleport).Nothing());
	CHECK(Run(MakePlan(w.Now(), mail), w).end == End::Done && w.s.keys[6].skill == 41 && w.s.keys[8].skill == KeyEmpty);
	const Plan p = MakePlan(w.Now(), teleport);
	CHECK(p.Ok() && std::none_of(p.keys.begin(), p.keys.end(), [](const KeyChange& c) { return c.to.skill == 54; }));   // the plan can not know it yet
	w.keysSet = 0;
	CHECK(Run(p, w).end == End::Done && w.keysSet == 1 && w.s.keys[6] == SkillKey({54, false}) && w.s.keys[2] == SkillKey({41, true}));
	CHECK(w.s.keys[8].skill == KeyEmpty && MakePlan(w.Now(), teleport).Nothing());   // Battle Orders is not there with these hands: left as it is, and no difference
	{   // the chat names what is not there now, but not a skill of the own class that is only not learned
		State wants = on;
		key(wants, 9) = {149, false}; key(wants, 10) = {220, false}; key(wants, 11) = {60, false};
		wants.items.push_back(Piece("Orb", Body(4), 1, 3));
		State from = off;
		from.items.push_back(wants.items.back());
		const Build b = Saved(wants, "all");
		w.Start(from);
		const State before = w.Now();
		const Plan  q      = MakePlan(before, b);
		const auto  said   = Report(before, b, q, Run(q, w));
		const auto  has    = [&](const char* line) { return std::find(said.begin(), said.end(), line) != said.end(); };
		CHECK(has("Not on their keys, you do not have these skills now: Battle Orders, Tome of Town Portal."));
		CHECK(has("If your other weapons give it, take them in the hands and equip this build once more."));
		CHECK(!MakeView(before, b, q).keysSure);
		w.Start(on);
		const Plan none = MakePlan(w.Now(), mail);   // that build wants nothing of the kind
		for (const auto& line : Report(on, mail, none, Run(none, w))) CHECK(line.find("Not on") == std::string::npos);
	}
	{   // the armor is nowhere: no Teleport, the key stays
		State gone = off; gone.items.erase(gone.items.begin());
		w.Start(gone);
		const auto end = Run(MakePlan(w.Now(), teleport), w);
		CHECK(end.end == End::Done && w.s.keys[6].skill == KeyEmpty && w.s.keys[2].skill == 41);   // 41 went back to its own key, one skill has one key
	}
	// charges: left alone while the item stays on
	State staff = s;
	staff.items.push_back(Piece("Staff", Body(4), 1, 3)); staff.items.push_back(Piece("Wand", Stash(4, 0), 1, 2));
	for (std::size_t i = 0; i < staff.items.size(); ++i) staff.items[i].unit = static_cast<std::uint32_t>(100 + i);
	key(staff, 6) = {KeyLeave, false, 103};
	State other = staff; key(other, 6) = {40, false}; key(other, 1) = {KeyEmpty, false};
	const Build same = Saved(other, "same gear");
	w.Start(staff);
	const auto alone = [](const Plan& plan) { return std::none_of(plan.keys.begin(), plan.keys.end(), [](const KeyChange& c) { return c.key == 5; }); };
	CHECK(alone(MakePlan(w.Now(), same)) && Run(MakePlan(w.Now(), same), w).end == End::Done && w.s.keys[5] == SkillKey({KeyLeave, false, 103}));
	State hands = staff; hands.items[3].spot = Body(11); hands.items[2].spot = Stash(4, 4); key(hands, 6) = {40, false}; key(hands, 1) = {KeyEmpty, false};
	CHECK(alone(MakePlan(staff, Saved(hands, "other hands"))));   // worn in the other weapon set
	// it goes off, or lies somewhere already: the build's own skill gets the key
	std::swap(other.items[3].spot, other.items[4].spot);
	const Build wand = Saved(other, "wand");
	w.Start(staff);
	CHECK(!alone(MakePlan(w.Now(), wand)) && Run(MakePlan(w.Now(), wand), w).end == End::Done && w.s.keys[5] == SkillKey({40, false}) && w.s.keys[0].skill == KeyEmpty && MakePlan(w.Now(), wand).Nothing());
	State lies = other; key(lies, 6) = {KeyLeave, false, 103}; key(lies, 1) = {40, false};
	for (const auto where : {Where::Inventory, Where::Cube, Where::Personal, Where::Shared}) { lies.items[3].spot = {where, 0, 6, 6}; CHECK(!alone(MakePlan(lies, wand))); }
	key(lies, 6).item = 999;                                      // not there at all
	CHECK(!alone(MakePlan(lies, wand)));
	key(lies, 6).item = 103; lies.items[3].charm = true; lies.items[3].spot = {Where::Inventory, 0, 6, 6};
	CHECK(alone(MakePlan(lies, wand)));                           // a charm works where it lies
	lies.items[3].spot = {Where::Else, 0, 0, 0};
	CHECK(alone(MakePlan(lies, wand)));                           // the charm page
	{   // after a load: the number of the key is that of another worn item, without these charges. The game shows the key empty, so the build's skill goes there
		State load = staff;
		key(load, 6) = {KeyLeave, false, 103, 54};
		load.items[3].charges = {54};
		CHECK(alone(MakePlan(load, same)));                       // the right item: left alone as before
		load.items[3].charges = {54, 58};
		CHECK(alone(MakePlan(load, same)));
		load.items[3].charges.reset();
		CHECK(alone(MakePlan(load, same)));                       // could not be read: left alone
		for (const auto& others : {std::set<std::uint32_t> {}, std::set<std::uint32_t> {58}}) {
			load.items[3].charges = others;
			w.Start(load);
			const Plan put = MakePlan(w.Now(), same);
			CHECK(!alone(put) && !put.Nothing() && MakeView(load, same, put).canWear);   // not "You wear this build."
			CHECK(Run(put, w).end == End::Done && w.s.keys[5] == SkillKey({40, false}) && MakePlan(w.Now(), same).Nothing());
		}
		Build wants = same; wants.keys[5] = {149, false};         // a skill she has not got now: the key stays empty, and the chat says so
		w.Start(load);
		const State before = w.Now();
		const Plan  none   = MakePlan(before, wants);
		const auto  said   = Report(before, wants, none, Run(none, w));
		CHECK(std::find(said.begin(), said.end(), "Not on its key, you do not have this skill now: Battle Orders.") != said.end());
		CHECK(MakePlan(load, Saved(load, "s")).keys.empty());     // a build saved with charges on that key says nothing about it
	}
	// and a build never saves the charges
	CHECK(Write(Saved(staff, "s")).find("\nkey 6 ") == std::string::npos);
}

// The skill keys: as saved, but only learned skills, and never the key of an item's charges.
void Keys() {
	const auto key  = [](State& s, int n) -> SkillKey& { return s.keys[static_cast<std::size_t>(n - 1)]; };
	State      s    = Base();
	Build      b    = Saved(s, "x");
	CHECK(MakePlan(s, b).Nothing());
	{   // the text of a build from before the keys, byte by byte as the plugin wrote it (0.4.2-dev.70)
		const std::string old = "armory 1\nname x78\ncolour -1\nwho 1 90\nstats 100 35 25 200\nhands 40 42\nskill 40 20\nskill 41 1\nskill 42 20\n";
		std::uint32_t     sum = 2166136261U;
		for (const unsigned char c : old) sum = (sum ^ c) * 16777619U;
		Build r;
		CHECK(Read(old + "end " + std::to_string(sum) + "\n", r) && r.points == b.points && r.left == 40);
		for (const auto& k : r.keys) CHECK(k.skill == KeyLeave);
		CHECK(Write(r) == old + "end " + std::to_string(sum) + "\n");   // renamed or not: it stays a build without keys
		State other = s; other.keys.fill({KeyEmpty, false}); key(other, 9) = {41, true};
		CHECK(MakePlan(other, r).Nothing() && MakePlan(other, r).keys.empty());
		r.points.skills[41] = 2; other.freeSkills = 1;
		World w; w.Start(other);
		CHECK(Run(MakePlan(other, r), w).end == End::Done && w.keysSet == 0 && w.s.keys == other.keys);
	}
	for (const char* bad : {"key 0 40 0", "key 17 40 0", "key 1 -2 0", "key 1 40 2", "key 1 32767 0", "key 1 40", "key 1 40 0\nkey 1 41 0"}) {
		std::string   text = "armory 1\nname x78\ncolour -1\nwho 1 90\nstats 1 1 1 1\nhands 0 0\n" + std::string(bad) + "\n";
		std::uint32_t sum = 2166136261U;
		for (const unsigned char c : text) sum = (sum ^ c) * 16777619U;
		Build r;
		CHECK(!Read(text + "end " + std::to_string(sum) + "\n", r));
	}
	// other keys only: a difference, no token, nothing else moves; changed places, an empty one, another hand
	State now = s;
	key(now, 1) = {42, false}; key(now, 2) = {40, false}; key(now, 3) = {41, false}; key(now, 4) = {0, false}; key(now, 5) = {KeyLeave, false};
	Plan p = MakePlan(now, b);
	CHECK(p.Ok() && !p.Nothing() && p.keys.size() == 4 && !p.hands && !p.points && p.moves.empty() && p.token == Token::None);
	CHECK(p.keys[0] == KeyChange({3, {KeyEmpty, false}}));   // the clear ones first
	now = s;
	key(now, 1) = {KeyEmpty, false}; key(now, 10) = {40, false}; key(now, 3) = {41, false}; key(now, 4) = {0, false};
	p = MakePlan(now, b);
	World w; w.Start(now);
	auto end = Run(p, w);
	CHECK(end.end == End::Done && end.text == "Done." && w.s.keys == s.keys && w.calls == 0 && w.s.materials == 2 && MakePlan(w.s, b).Nothing());
	CHECK(Report(now, b, p, end) == std::vector<std::string> {"\"x\" is on: your skill keys."});
	CHECK(!MakePlan(s, b).Same(p));
	// the game does not take them: the rest counts, and the text says so
	w = World {}; w.Start(now); w.noKeys = true;
	end = Run(p, w);
	CHECK(end.end == End::Done && end.keysRefused && end.text == "Done. The skill keys could not be set." && w.s.keys == now.keys);
	CHECK(Report(now, b, p, end) == std::vector<std::string>({"\"x\" is on.", "The skill keys could not be set. They are as before."}));
	{
		State from = now;
		from.items = {Piece("Shako", Stash(0, 0), 2, 2)};
		State to = s; to.items = from.items; to.items[0].spot = Body(1); to.points.vitality -= 5; to.points.strength += 5;
		const Build all = Saved(to, "all");
		w = World {}; w.Start(from); w.noKeys = true;
		CHECK(Run(MakePlan(from, all), w).end == End::Done && w.s.items[0].spot == Body(1) && w.s.points == to.points && w.s.materials == 1 && w.keysSet == 1);
		// refused in the middle: the keys were never touched
		w = World {}; w.Start(from); w.failAt = 1; w.failFor = 2;
		CHECK(Run(MakePlan(from, all), w).end == End::Undone && w.keysSet == 0 && SameWorld(w.s, from));
	}
	// not learned: that key stays as it is and is no difference. Learned with the points of the build: set
	b = Saved(s, "y");
	b.keys[5] = {99, false};
	CHECK(MakePlan(s, b).Nothing());
	b.keys[5] = {50, false}; b.points.skills = {{41, 1}, {42, 20}, {50, 20}};
	p = MakePlan(s, b);
	w = World {}; w.Start(s);
	CHECK(p.keys.size() == 1 && Run(p, w).end == End::Done && w.s.keys[5] == SkillKey({50, false}) && w.s.keys[0] == s.keys[0]);
	// the key of an item's charges is left alone, both ways
	b = Saved(s, "z");
	State item = s; key(item, 1) = {KeyLeave, false}; key(item, 5) = {0, false};
	CHECK(MakePlan(item, b).Nothing());
	// a skill never keeps two keys: the one the build does not know is cleared, and that settles it
	State two = s; key(two, 1) = {KeyEmpty, false}; key(two, 5) = {40, false};
	p = MakePlan(two, b);
	CHECK(p.keys == std::vector<KeyChange>({{4, {KeyEmpty, false}}, {0, {40, false}}}));
	w = World {}; w.Start(two);
	CHECK(Run(p, w).end == End::Done && MakePlan(w.s, b).Nothing());
	b.keys[7] = {40, false};   // and a build that names it twice ends too
	p = MakePlan(two, b);
	w = World {}; w.Start(two);
	CHECK(Run(p, w).end == End::Done && w.s.keys[0].skill == 40 && w.s.keys[7].skill == KeyEmpty && MakePlan(w.s, b).Nothing());
	// not known at all (no game of ours): nothing is saved, nothing is a difference
	State blind = s; blind.keys.fill({});
	CHECK(MakePlan(blind, b).Nothing() && Write(Saved(blind, "b")).find("\nkey ") == std::string::npos);
}

void Stops() {
	State s = Base();
	s.items = {Piece("Shako", Stash(0, 0), 2, 2), Piece("Belt", Body(8), 2, 1)};
	State t = s; t.items[0].spot = Body(1); t.items[1].spot = Stash(5, 5);
	const Build b = Saved(t, "x");
	s.potionsInUpperRows = true;
	CHECK(Has(MakePlan(s, b), "belt"));
	s.potionsInUpperRows = false;
	s.stops = {"Only in town."};
	World w; w.s = s;
	const Plan p = MakePlan(s, b);
	CHECK(!p.Ok() && Run(p, w).end == End::Nothing && w.calls == 0);
	s.stops.clear();
	s.items[0].identified = false;
	CHECK(!MakePlan(s, b).Ok());
	s.items.erase(s.items.begin());
	CHECK(MakePlan(s, b).Ok() && MakePlan(s, b).missing == 1);
}

// A random character, and what he is to wear and to be.
void Character(std::mt19937& rng, State& from, State& target) {
	const auto roll = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
	constexpr int W[13] = {0, 2, 1, 2, 1, 2, 1, 1, 2, 2, 2, 1, 2}, H[13] = {0, 2, 1, 3, 3, 3, 1, 1, 1, 2, 2, 3, 3};
	from = Base();
	from.grids = {{Where::Inventory, 0, 4 + roll(7), 4 + roll(5)}, {Where::Personal, 0, 5 + roll(6), 6 + roll(5)}, {Where::Shared, 0, 4 + roll(6), 4 + roll(6)}};
	from.weaponSet = roll(2);
	from.freeStats = roll(4);
	from.freeSkills = roll(3);
	target = from;
	for (int set = 0; set < 2; ++set) for (int body = 1; body <= 12; ++body) {
		if (roll(4) == 0) continue;
		Item i = Piece("p", Body(body), W[body], H[body], roll(5) == 0 ? 80 + roll(60) : 0, roll(4) == 0 ? roll(40) : 0);
		State& mine  = set == 0 ? from : target;
		State& other = set == 0 ? target : from;
		if ((body == 4 || body == 11) && roll(4) == 0) i.id |= TwoHanded;
		if ((body == 5 || body == 12) && !mine.items.empty() && (mine.items.back().id & TwoHanded) != 0 && mine.items.back().spot.x == body - 1) continue;
		Item stored = i;
		bool ok = false;
		for (int k = 0; k < 300 && !ok; ++k) {
			stored.spot = {roll(2) == 0 ? Where::Personal : roll(3) == 0 ? Where::Inventory : Where::Shared, 0, roll(10), roll(10)};
			ok = World::Fits(other, stored, stored.spot);
		}
		if (!ok) continue;
		mine.items.push_back(i);
		other.items.push_back(stored);
	}
	if (roll(2) == 0) {
		target.points.strength -= 20; target.points.vitality += 20;
		target.points.skills = {{40, 5}, {41, 1}, {43, 20}, {44, roll(10) + 1}};
		target.right = 43;
	}
	if (roll(4) == 0) target.left = 41;
	if (roll(3) == 0) for (State* side : {&from, &target}) {   // each learned skill on one key at the most
		side->keys.fill({KeyEmpty, false});
		for (const auto& one : side->points.skills) side->keys[static_cast<std::size_t>(roll(KeyCount))] = {static_cast<std::int32_t>(one.first), roll(2) == 0};
		if (roll(3) == 0) side->keys[static_cast<std::size_t>(roll(KeyCount))] = {KeyLeave, false};
	}
	Pretend::LookAgain(from, {});
}

// Many random characters: a switch either ends exactly in the build or changes nothing at all, wherever it is refused.
void Random() {
	std::mt19937 rng(20261224);
	const auto   roll = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
	int done = 0, undone = 0, refused = 0, broken = 0, planBad = 0, vaulted = 0, back = 0, moves = 0, steps = 0, clean = 0;
	for (int round = 0; round < 20000; ++round) {
		State from, target;
		Character(rng, from, target);
		const Build b = Saved(target, "r");
		std::vector<std::uint64_t> gone;   // now and then a saved piece is nowhere any more
		if (roll(3) == 0) for (std::size_t i = 0; i < from.items.size();) {
			if (roll(8) == 0 && from.items[i].spot.where != Where::Body) { gone.push_back(from.items[i].id); from.items.erase(from.items.begin() + static_cast<std::ptrdiff_t>(i)); } else ++i;
		}
		// often everything is full, and there is a vault that takes most of it
		if (roll(2) == 0) {
			for (auto& grid : from.grids) for (int y = 0; y < grid.height; ++y) for (int x = 0; x < grid.width; ++x) {
				Item junk = Piece("junk", {grid.where, grid.page, x, y}, 1, 1);
				if (roll(12) != 0 && World::Fits(from, junk, junk.spot)) from.items.push_back(junk);
			}
			from.vault = roll(4) != 0;
			for (auto& item : from.items) { item.vaultTakes = roll(6) != 0; item.vaultNot = "no"; }
		}
		const Plan  p = MakePlan(from, b);
		if (!Fits(MakeView(from, b, p))) ++planBad;
		if (p.missing != static_cast<int>(gone.size())) ++planBad;
		if (!p.Ok()) { ++refused; if (!p.moves.empty()) ++planBad; continue; }
		World w; w.s = from; w.needs = {{43, 41}, {44, 43}};
		w.whole = roll(2) == 0;
		w.dice.seed(rng());
		if (roll(2) == 0) { w.vaultBad = roll(2) == 0 ? 0 : 1 + roll(4); w.failAt = roll(12); w.failFor = 1 + roll(3); w.lies = roll(3) == 0; }
		w.unsure = round % 2 == 0;
		w.ghosts = round % 3 == 0;
		// the starting gear itself may be impossible to put on again (random needs): then going back can fail, but nothing may get lost
		const auto out = Run(p, w);
		if (out.end == End::Done) { ++done; vaulted += !w.vault.empty(); if (!Wears(w.s, b) || w.s.items.size() + w.vault.size() != from.items.size() || w.vault.size() != p.toVault.size() || w.s.materials != from.materials - (p.token == Token::Materials ? 1 : 0)) { ++planBad; std::printf("round %d: done but wrong\n", round); } }
		else if (out.end == End::Undone) { ++undone; back += !w.again.empty(); if (!SameWorld(OldNumbers(w), from) || !w.vault.empty()) { ++planBad; std::printf("round %d: undone but different\n", round); } }
		else if (out.end == End::Broken) {
			++broken;
			if (w.s.items.size() + w.vault.size() != from.items.size() || out.vault.size() != w.vault.size() || w.s.materials != from.materials - (w.paid ? 1 : 0)) { ++planBad; std::printf("round %d: broken and lost something\n", round); }
		} else if (!p.Nothing()) ++planBad;
		if (w.mostWorn > 1 || out.lost || (out.text.find("No token") != std::string::npos && w.paid)) { ++planBad; std::printf("round %d: %s\n", round, out.text.c_str()); }
		if (w.failAt < 0 && w.whole && out.end == End::Done && !p.moves.empty()) { ++clean; moves += static_cast<int>(p.moves.size()); steps += w.steps; }
		// without a failure it must always work
		if (w.failAt < 0 && w.vaultBad == 0 && !p.Nothing() && out.end != End::Done) { ++planBad; std::printf("round %d: %s\n", round, out.text.c_str()); }
	}
	std::printf("random: %d done, %d undone, %d broken, %d refused before anything moved; %d with gear in the vault, %d with gear out of it again\n", done, undone, broken, refused, vaulted, back);
	std::printf("random: %.1f moves in %.1f steps for each Equip that went well\n", static_cast<double>(moves) / clean, static_cast<double>(steps) / clean);
	CHECK(planBad == 0);
	CHECK(done > 500 && undone > 50 && vaulted > 500 && back > 50);
}

// Builds that can be worn, one after the other: what holds up another piece may come off first, and then that one is red and gives nothing.
void Red() {
	std::mt19937 rng(7);
	const auto   roll = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
	int tried = 0, bad = 0;
	for (int round = 0; round < 200000 && tried < 5000; ++round) {
		State from = Base();
		from.grids = {{Where::Personal, 0, 16, 13}};
		State target = from;
		if (round % 2 == 0) { target.points.strength -= 20; target.points.vitality += 20; }
		int cell = 0;
		for (int set = 0; set < 2; ++set) for (const int body : {1, 2, 3, 6, 7, 8, 9, 10}) {
			if (roll(5) == 0) continue;
			const Item i = Piece("p", Body(body), 1, 1, roll(3) == 0 && body != 2 && body != 6 && body != 7 ? 90 + roll(70) : 0, roll(4) == 0 ? 5 + roll(30) : 0);
			Item stored = i;
			stored.spot = Stash(cell % 16, cell / 16);
			++cell;
			(set == 0 ? from : target).items.push_back(i);
			(set == 0 ? target : from).items.push_back(stored);
		}
		const auto wearable = [](State s) { Pretend::LookAgain(s, {}); return Pretend::Reds(s).empty(); };
		if (!wearable(from) || !wearable(target)) continue;
		const Build b = Saved(target, "r");
		const Plan  p = MakePlan(from, b);
		if (!p.Ok() || p.moves.empty()) continue;
		++tried;
		World w; w.Start(from);
		if (Run(p, w).end != End::Done || !Wears(w.s, b) || !Pretend::Reds(w.s).empty()) ++bad;
	}
	std::printf("red: %d of %d switches between builds that can be worn went wrong\n", bad, tried);
	CHECK(tried == 5000 && bad == 0);
}

// All points taken back at Akara, the gear of the build still worn or partly put away: what is too heavy now is red and gives nothing, also when the points are
// back, until worn gear changes. One Equip has to do it, and nothing may be red afterwards.
auto Respecced(const State& worn) -> State {
	State s = worn;
	const auto& p = worn.points;
	s.freeStats  += p.strength - s.least[0] + p.energy - s.least[1] + p.dexterity - s.least[2] + p.vitality - s.least[3];
	for (const auto& [skill, rank] : p.skills) s.freeSkills += rank;
	s.points = {s.least[0], s.least[1], s.least[2], s.least[3], {}};
	s.left = s.right = 0;   // the game puts Attack on both buttons
	Pretend::LookAgain(s, {s.charmStrength, s.charmDexterity});
	return s;
}
void Respecs() {
	const auto good = [](const State& from, const Build& b, bool stubborn, std::size_t most = 99) {   // most = so many steps at the most
		const Plan p = MakePlan(from, b);
		World w; w.Start(from); w.stubborn = stubborn;
		const auto end = Run(p, w);
		const bool all = p.Ok() && end.end == End::Done && Wears(w.s, b) && Pretend::Reds(w.s).empty() && w.s.items.size() == from.items.size() && w.steps <= static_cast<int>(most);
		if (!all) std::printf("  respec: %s, %d steps, %zu red\n", p.Ok() ? end.text.c_str() : p.problems.front().c_str(), w.steps, Pretend::Reds(w.s).size());
		return all;
	};
	// AssaLab: 166 of her own, Chaos +10, Bartuc's +20, boots that need 167. The claws are in each other's hand, boots and gloves in the bag
	State a = Base();
	a.grids = {{Where::Inventory, 0, 10, 4}, {Where::Personal, 0, 10, 10}};
	a.points.strength = 166; a.points.dexterity = 131;
	a.items = {Piece("Chaos", Body(4), 1, 3, 79, 10), Piece("Bartuc's", Body(5), 1, 3, 79, 20), Piece("Shadow Dancer", Body(9), 2, 2, 167), Piece("Soul Drainer", Body(10), 2, 2, 106), Piece("Raven Frost", Body(6), 1, 1)};
	a.items[0].needDexterity = a.items[1].needDexterity = 79; a.items[4].givesDexterity = 20;
	const Build assa = Saved(a, "Build 1");
	State bag = a;
	std::swap(bag.items[0].spot, bag.items[1].spot); bag.items[2].spot = {Where::Inventory, 0, 7, 0}; bag.items[3].spot = {Where::Inventory, 0, 7, 2};
	bag = Respecced(bag);
	CHECK(Pretend::Reds(bag).size() == 2);
	for (const bool stubborn : {false, true}) CHECK(good(bag, assa, stubborn));
	State one = bag; one.items[1].spot = Stash(0, 0);   // only Chaos is worn
	for (const bool stubborn : {false, true}) CHECK(good(one, assa, stubborn));
	// AmaLab: the helm is in its place and red, the bow needs its strength, the other pieces need nothing or only points
	State m = Base();
	m.points.strength = 120; m.points.dexterity = 225;
	m.items = {Piece("Andariel's", Body(1), 2, 2, 102, 30), Piece("Mist", Body(4), 2, 4, 134), Piece("Ring", Body(6), 1, 1)};
	const Build ama = Saved(m, "Build 1");
	State off = m; off.items[1].spot = Stash(0, 0);
	State both = off; both.items[2].spot = Stash(5, 0);
	for (const State& s : {off, both}) for (const bool stubborn : {false, true}) CHECK(good(Respecced(s), ama, stubborn));
	// everything is still worn: only the points change, but the red ones have to come back too. One piece off and on is enough for the game as we know it
	const State all = Respecced(m);
	CHECK(Pretend::Reds(all).size() == 2 && good(all, ama, false, 2) && good(all, ama, true));
	const View v = MakeView(all, ama, MakePlan(all, ama));
	CHECK(v.canWear && v.old.empty() && v.question == (std::vector<std::string> {"Your gear stays as it is.", "Points and mouse skills are set as saved.", "No token is used."}));
	{
		World w; w.Start(all);
		const Plan p = MakePlan(all, ama);
		CHECK(Report(all, ama, p, Run(p, w)) == std::vector<std::string> {"\"Build 1\" is on: points set as saved."});
	}
	// nothing is red: no piece is touched for it
	State light = m; for (auto& i : light.items) i.needStrength = 0;
	CHECK(MakePlan(Respecced(light), Saved(light, "x")).moves.empty());
	// no free cell anywhere: a ring is enough, and there is none for that either
	State full = all;
	full.grids = {{Where::Inventory, 0, 1, 1}};
	CHECK(good(full, ama, false, 2));
	full.grids.clear();
	{
		const Plan p = MakePlan(full, ama);
		World w; w.Start(full);
		const auto end  = Run(p, w);
		const auto said = Report(full, ama, p, end);
		CHECK(end.end == End::Done && w.steps == 0 && w.s.points == ama.points && said.size() == 2 && said[1] == "Still red: Andariel's, Mist. Take one worn piece off and put it on again.");
	}
	full = Respecced(off); full.grids = {{Where::Inventory, 0, 1, 1}}; full.items[1].spot = {Where::Cube, 0, 0, 0};   // the helm has no room to come off, but the ring has
	CHECK(good(full, ama, false));
	full.grids.clear();
	CHECK(Has(MakePlan(full, ama), "There is no room for Andariel's"));
	// a red belt with potions in its upper rows stays where it is: another piece does it
	State belt = m; belt.items.push_back(Piece("Belt", Body(8), 2, 1, 110, 5));
	const Build girt = Saved(belt, "belt");
	belt = Respecced(belt); belt.potionsInUpperRows = true;
	for (const auto& move : MakePlan(belt, girt).moves) CHECK(move.item != belt.items.back().id);
	CHECK(good(belt, girt, false));
	State only = belt; only.items.erase(only.items.begin(), only.items.end() - 1);
	const Build alone = Saved(only, "only the belt");
	Build strong = alone; strong.points = m.points;
	const Plan p = MakePlan(only, strong);
	CHECK(p.Ok() && p.moves.empty());
	belt.potionsInUpperRows = false;
	CHECK(good(belt, girt, true));

	// the other weapon set shows no red. Its two weapons change places, then the ring is refused: both go back while the points of the build are still there
	State set = Base();
	set.items = {Piece("Fury", Body(11), 1, 3, 90), Piece("Beast", Body(12), 1, 3, 95), Piece("Ring", Stash(5, 5), 1, 1)};
	State other2 = set; std::swap(other2.items[0].spot, other2.items[1].spot); other2.items[2].spot = Body(7);
	const Build swapped = Saved(other2, "swapped");
	const State start = Respecced(set);
	const Plan  change = MakePlan(start, swapped);
	int undone = 0;
	for (int at = 1; at < 40; ++at) {
		World w; w.Start(start); w.failAt = at;
		const auto end = Run(change, w);
		CHECK(end.end != End::Broken && (end.end != End::Undone || SameWorld(w.s, start)));
		undone += end.end == End::Undone;
	}
	CHECK(change.Ok() && undone > 3);

	// many of them: chains (each piece may need the strength of others), both weapon sets, charms, a part of the gear in the stash or other gear on
	std::mt19937 rng(20261228);
	const auto   roll = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
	int tried = 0, bad = 0, reds = 0, steps = 0, half = 0, back = 0, stopped = 0, wakes = 0, other = 0, tight = 0, narrow = 0;
	for (int round = 0; round < 20000 && bad < 5; ++round) {
		State target = Base();
		target.grids = {{Where::Inventory, 0, 10, 8}, {Where::Personal, 0, 16, 13}};
		target.weaponSet = roll(2);
		target.charmStrength = roll(3) == 0 ? roll(30) : 0; target.charmDexterity = roll(4) == 0 ? roll(20) : 0;
		target.points.strength = 40 + roll(80); target.points.dexterity = 25 + roll(60);
		int cell = 0;
		const auto store = [&] { const int n = cell++; return Stash(2 * (n % 8), 3 * (n / 8)); };
		const auto dress = [&](State& s) {   // in some order, each as heavy as it may be at that moment
			std::vector<int> bodies {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
			std::shuffle(bodies.begin(), bodies.end(), rng);
			std::vector<Item> on;
			int str = s.points.strength + s.charmStrength, dex = s.points.dexterity + s.charmDexterity;
			for (const int body : bodies) {
				if (roll(5) == 0) continue;
				Item i = Piece("p", Body(body), 1 + roll(2), 1 + roll(3));
				if (roll(2) == 0) i.needStrength = str - roll(12);
				if (roll(4) == 0) i.needDexterity = dex - roll(12);
				if (roll(3) == 0) i.givesStrength = 5 + roll(30);
				if (roll(5) == 0) i.givesDexterity = 5 + roll(20);
				if (Pretend::InUse(s, body)) { str += i.givesStrength; dex += i.givesDexterity; }
				on.push_back(i);
			}
			return on;
		};
		State from = target;
		target.items = dress(target);
		const Build b = Saved(target, "r");
		for (auto i : target.items) { if (roll(3) == 0) i.spot = store(); from.items.push_back(i); }
		if (roll(3) == 0) for (auto i : dress(from)) {   // old gear where there is room for it
			if (std::none_of(from.items.begin(), from.items.end(), [&](const Item& o) { return o.spot == i.spot; })) from.items.push_back(i);
		}
		if (roll(4) == 0) {   // the two hands the other way round
			for (auto& i : from.items) if (i.spot.where == Where::Body && (i.spot.x == 4 || i.spot.x == 5)) i.spot.x = 9 - i.spot.x;
		}
		if (roll(6) == 0) for (auto& i : from.items) if (i.spot.where == Where::Body && (i.spot.x == 4 || i.spot.x == 5 || i.spot.x > 10)) i.spot.x = i.spot.x > 10 ? i.spot.x - 7 : i.spot.x + 7;
		from = Respecced(from);
		if (roll(5) == 0) from.freePoints = true; else if (roll(5) == 0) { from.points.vitality += 20; from.freeStats -= 20; }   // or a token is needed
		const bool small = round % 4 == 0;   // hardly any room: then it may be refused before anything moves, but never half way
		if (small) from.grids = {{Where::Inventory, 0, 1 + roll(3), 1 + roll(4)}};
		const Plan plan = MakePlan(from, b);
		if (plan.Nothing()) continue;
		if (small && !plan.Ok()) { ++tight; if (!Has(plan, "There is no room for") && !Has(plan, "any order")) { ++bad; std::printf("respecs, round %d: %s\n", round, plan.problems.front().c_str()); } continue; }
		narrow += small;
		++tried;
		reds += !Pretend::Reds(from).empty();
		World w; w.Start(from); w.stubborn = !small && roll(2) == 0;
		w.failAt = roll(3) == 0 ? 1 + roll(25) : -1; w.failFor = 1 + roll(2);
		const auto out = Run(plan, w);
		steps += w.steps;
		wakes += std::any_of(plan.moves.begin(), plan.moves.end(), [](const Move& move) { return move.wake; });
		const auto no = [&](const char* what) { ++bad; std::printf("respecs, round %d: %s (%s)\n", round, what, plan.Ok() ? out.text.c_str() : plan.problems.front().c_str()); };
		if (!plan.Ok()) no("refused before anything moved");
		else if (w.s.items.size() != from.items.size()) no("a piece is lost");
		else if (out.end == End::Done) { if (!Wears(w.s, b) || out.red.size() != Pretend::Reds(w.s).size() || (!out.red.empty() && (!small || w.steps > 0))) no("done, but red or not as saved"); }
		else if (w.failAt < 0) no("the game refused it");
		else if (out.end == End::Undone) { ++back; if (!SameWorld(w.s, from)) no("undone but different"); if (Pretend::Reds(w.s) != Pretend::Reds(from)) { if (plan.stir.item != 0) no("other pieces are red"); else ++other; } else if (w.failFor == 1 && w.redThen != Pretend::Reds(from)) no("the skills went back too early"); }
		else if (out.end == End::Broken) ++half;   // old gear that is too heavy for both, or two refusals
		else ++stopped;
	}
	std::printf("respecs: %d, %d with red pieces, %d with a piece that goes off and on, %.1f steps; refused on the way: %d back as before (%d with other pieces red), %d not all back; hardly any room: %d refused before, %d done or back\n", tried, reds, wakes, static_cast<double>(steps) / tried, back, other, half, tight, narrow);
	CHECK(bad == 0);
	CHECK(tried > 13000 && reds > 10000 && back > 1000 && half * 3 < back && other * 10 < back && stopped == 0 && tight > 500 && narrow > 1000);
}

// From one build to another, each with its own points (more strength and less dexterity, or the other way round), and one step is refused: all is as before,
// also which pieces are red.
void Refused() {
	std::mt19937 rng(20261229);
	const auto   roll = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
	int back = 0, half = 0, redBack = 0, redHalf = 0, redOther = 0, newRed = 0, lost = 0;
	for (int round = 0; round < 40000; ++round) {
		State from = Base();
		from.grids = {{Where::Inventory, 0, 10, 8}, {Where::Personal, 0, 16, 13}};
		from.weaponSet = roll(2);
		State target = from;
		int cell = 0;
		for (State* s : {&from, &target}) {
			s->points.strength = 40 + roll(80); s->points.dexterity = 25 + roll(80);
			s->points.vitality = 400 - s->points.strength - s->points.dexterity;
			std::vector<int> bodies {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
			std::shuffle(bodies.begin(), bodies.end(), rng);
			int str = s->points.strength, dex = s->points.dexterity;
			for (const int body : bodies) {
				if (roll(4) == 0) continue;
				Item i = Piece("p", Body(body), 1 + roll(2), 1 + roll(3));
				if (roll(2) == 0) i.needStrength = str - roll(12);
				if (roll(2) == 0) i.needDexterity = dex - roll(12);
				if (roll(3) == 0) i.givesStrength = 5 + roll(30);
				if (roll(4) == 0) i.givesDexterity = 5 + roll(20);
				if (Pretend::InUse(*s, body)) { str += i.givesStrength; dex += i.givesDexterity; }
				Item stored = i;
				stored.spot = Stash(2 * (cell % 8), 3 * (cell / 8));
				++cell;
				s->items.push_back(i);
				(s == &from ? target : from).items.push_back(stored);
			}
		}
		if (cell > 32) continue;
		if (round % 4 == 0) {   // some of the old gear is red already
			const int less = (std::min)(roll(40), from.points.strength - from.least[0]);
			from.points.strength -= less; from.points.vitality += less;
			Pretend::LookAgain(from, {});
		}
		const bool  red = !Pretend::Reds(from).empty();
		const Build b = Saved(target, "r");
		const Plan  p = MakePlan(from, b);
		if (!p.Ok()) continue;
		World w; w.Start(from); w.failAt = 1 + roll(30);
		const auto out = Run(p, w);
		if (out.end == End::Done) continue;
		lost += w.s.items.size() != from.items.size();
		if (out.end == End::Undone) { ++(red ? redBack : back); lost += !SameWorld(w.s, from); (red ? redOther : newRed) += Pretend::Reds(w.s) != Pretend::Reds(from); } else ++(red ? redHalf : half);
	}
	std::printf("refused: %d back as before, %d not all back; %d with other pieces red; some red at the start: %d, %d, %d\n", back, half, newRed, redBack, redHalf, redOther);
	CHECK(lost == 0 && back > 9000 && half * 100 < back && newRed == 0 && redBack > 1000 && redOther * 20 < redBack);   // old gear that is red and too heavy for both can not go back on
}

// Red and broken pieces while everything is full, so that old gear goes into the vault: off and on again before and after that step, refused anywhere, and what
// comes back out of the vault: a red piece, a broken one, one that is too heavy at that moment.
// Two old pieces go into the vault, one is red already, and the build has less strength than the other one needs. A later step is refused: that one comes back
// while the points of the build are still there, so it is worn, not red, and not counted. The points alone do not make the game look again.
void NotCounted() {
	for (const bool room : {false, true}) {
		State a = Base();
		a.points.strength = 100; a.freeStats = 0; a.grids.clear();
		if (room) a.grids = {{Where::Inventory, 0, 1, 1}};
		a.items = {Piece("Armor", Body(3), 2, 3, 100), Piece("Boots red", Body(9), 2, 2, 200)};
		if (room) a.items.push_back(Piece("Ring", Body(6), 1, 1, 10));
		a.items[1].red = true; a.vault = true;
		for (std::size_t i = 0; i < 2; ++i) a.items[i].vaultTakes = true;
		State t = a; t.points.strength = 60; t.points.vitality += 40;
		t.items.erase(t.items.begin(), t.items.begin() + 2);
		const Plan p = MakePlan(a, Saved(t, "less"));
		CHECK(p.Ok() && p.toVault.size() == 2 && (p.stir.item != 0) == room);
		const int calls = [&] { World n; n.Start(a); (void)Run(p, n); return n.calls; }();
		int       said = 0;
		for (int at = 0; at < calls; ++at) for (unsigned d = 0; d < 8; ++d) {
			World w; w.Start(a); w.failAt = at; w.dice.seed(d);
			const auto e = Run(p, w);
			if (e.end != End::Undone) continue;
			CHECK(SameWorld(OldNumbers(w), a) && w.vault.empty());
			const bool told = std::any_of(e.lines.begin(), e.lines.end(), [](const std::string& line) { return line.find("Take a worn piece off and put it on again") != std::string::npos; });
			CHECK(room ? w.idle.empty() : w.idle.empty() || told);
			said += told;
		}
		CHECK(room || said > 0);
	}
}

void RedAndVault() {
	const auto reds = [](const World& w) { State s = OldNumbers(w); return Pretend::Reds(s); };
	const auto step = [](const Plan& p, const char* what) {   // where in the plan: "wake" = a piece goes off and on again, "vault"
		std::vector<int> out;
		for (std::size_t i = 0; i < p.moves.size(); ++i) if (what[0] == 'w' ? p.moves[i].wake : p.moves[i].to.where == Where::Vault) out.push_back(static_cast<int>(i));
		return out;
	};
	const auto full = [](State& s) { s.vault = true; for (auto& i : s.items) { i.vaultTakes = i.spot.where == Where::Body; i.vaultNot = "no"; } };
	const auto number = [](const World& w) { return w.s.items.size() + w.vault.size(); };

	// all points were taken back. The amulet gives the strength for the helm and the new armor; only one cell is free, and the old armor has no room
	State fit = Base();
	fit.points.strength = 120;
	fit.items = {Piece("Amulet", Body(2), 1, 1, 110, 30), Piece("Helm", Body(1), 2, 2, 145, 5), Piece("Armor new", Body(3), 2, 3, 150), Piece("Ring", Body(6), 1, 1, 100)};
	const Build b = Saved(fit, "red");
	State s = fit;
	s.grids = {{Where::Personal, 0, 2, 3}, {Where::Inventory, 0, 1, 1}};
	s.items[2].spot = Stash(0, 0);
	s.items.push_back(Piece("Armor old", Body(3), 2, 3, 130));
	s = Respecced(s);
	const auto old = s.items[4].id;
	CHECK(Pretend::Reds(s).size() == 4 && Pretend::Reds(s).count(old) == 1);
	const Plan none = MakePlan(s, b);
	CHECK(!none.Ok() && none.noRoom && Has(none, "There is no room for Armor old"));
	full(s);
	const Plan p     = MakePlan(s, b);
	const auto wakes = step(p, "wake"), vaults = step(p, "vault");
	CHECK(p.Ok() && vaults.size() == 1 && p.moves[static_cast<std::size_t>(vaults[0])].item == old && p.toVault.size() == 1);
	CHECK(wakes.size() >= 4 && wakes.front() < vaults[0] && wakes.back() > vaults[0]);   // before it and after it
	for (const int i : wakes) CHECK(p.moves[static_cast<std::size_t>(i)].to.where != Where::Vault && p.moves[static_cast<std::size_t>(i)].item != old);
	const View v = MakeView(s, b, p);
	CHECK(v.question.size() == 3 && v.question[0] == "1 piece goes on." && v.question[1] == "Your old gear goes into the vault.");   // off and on again is no old gear
	int all[2] {}, back = 0, came = 0;
	for (const bool stubborn : {false, true}) {
		World w; w.Start(s); w.stubborn = stubborn;
		const auto end = Run(p, w);
		CHECK(end.end == End::Done && Wears(w.s, b) && Pretend::Reds(w.s).empty() && end.red.empty() && w.vault.size() == 1 && w.vault[0].id == old);
		const auto said = Report(s, b, p, end);
		CHECK(said.size() == 2 && said[0] == "\"red\" is on: 1 piece put on, points set as saved." && said[1].find("Now in the vault: Armor old.") == 0);
		all[stubborn] = w.calls;
	}
	for (const bool stubborn : {false, true}) for (int at = 0; at < all[stubborn]; ++at) for (const int times : {1, 2, 3, 8}) for (const int bad : {0, 2}) for (const bool lies : {false, true}) {
		World w; w.Start(s); w.stubborn = stubborn; w.failAt = at; w.failFor = times; w.vaultBad = bad; w.lies = lies; w.ghosts = at % 2 == 0; w.dice.seed(static_cast<unsigned>(at * 100 + times));
		const auto end = Run(p, w);
		CHECK(number(w) == s.items.size() && w.steps + w.vaultSteps < 200 && !end.lost);
		if (end.end == End::Done) { CHECK(Wears(w.s, b) && w.vault.size() == 1); continue; }
		CHECK(end.end == End::Undone || end.end == End::Broken);
		if (end.end == End::Undone) {
			++back; came += !w.again.empty();
			CHECK(SameWorld(OldNumbers(w), s) && w.vault.empty());
			const auto red = reds(w), was = Pretend::Reds(s);
			CHECK(std::includes(was.begin(), was.end(), red.begin(), red.end()));   // none that was not. Fewer: there was no piece to make the game look once more
		} else {
			for (const auto& i : w.vault) CHECK(Contains(end.lines, i.name));
			CHECK(end.vault.size() == w.vault.size());
		}
		if (times == 1 && bad == 0 && !lies) CHECK(end.end == End::Undone);
	}
	CHECK(back > 40 && came > 10);

	// a red piece that was in the vault is worn at once and still red: nothing asks for the cursor
	State one = Base();
	one.points.strength = 50; one.freePoints = true;
	one.grids.clear();
	one.items = {Piece("Red", Body(3), 2, 3, 90), Piece("Ring", Body(6), 1, 1)};
	Pretend::LookAgain(one, {});
	full(one);
	State bare = one; bare.items.erase(bare.items.begin());
	const Plan off = MakePlan(one, Saved(bare, "off"));
	CHECK(off.Ok() && off.moves.size() == 1 && off.toVault.size() == 1);
	State naked = one; naked.items.clear();
	const Plan both = MakePlan(one, Saved(naked, "nothing"));
	CHECK(both.Ok() && both.toVault.size() == 2 && step(both, "wake").empty());
	for (int at = 1; at <= 2; ++at) {
		World w; w.Start(one); w.failAt = at - 1; w.dice.seed(3);   // the first or the second piece
		const auto end = Run(both, w);
		CHECK(number(w) == 2 && end.end == End::Undone && SameWorld(OldNumbers(w), one) && reds(w) == Pretend::Reds(one));
	}

	// broken old gear: the vault takes it, and it comes back, which it could not out of the stash
	State broken = Base();
	broken.grids.clear();
	broken.items = {Piece("Broken", Body(1), 2, 2, 20), Piece("Ring", Body(6), 1, 1)};
	broken.items[0].broken = true;
	full(broken);
	State empty = broken; empty.items.clear();
	Build bareB = Saved(empty, "nothing"); bareB.points.strength -= 5; bareB.points.vitality += 5;
	const Plan rid = MakePlan(broken, bareB);
	CHECK(rid.Ok() && rid.toVault.size() == 2 && rid.token == Token::Materials);
	const int calls = [&] { World n; n.Start(broken); CHECK(Run(rid, n).end == End::Done && n.vault.size() == 2); return n.calls; }();
	for (int at = 0; at < calls; ++at) {
		World w; w.Start(broken); w.failAt = at;
		CHECK(Run(rid, w).end == End::Undone && SameWorld(OldNumbers(w), broken) && w.vault.empty());
	}

	// after a refused Equip a small piece goes off and on again, so that the armor is red as before. That piece was in the vault: the game knows it by another number now
	State twin = Base();
	twin.grids = {{Where::Personal, 0, 1, 1}};
	twin.freeStats = 40;
	twin.items = {Piece("Ring II", Body(7), 1, 1), Piece("Ring I", Body(6), 1, 1), Piece("Armor", Body(3), 2, 3, 130), Piece("New I", {Where::Cube, 0, 0, 0}, 1, 1), Piece("New II", {Where::Cube, 0, 1, 0}, 1, 1)};
	Pretend::LookAgain(twin, {});
	full(twin);
	State news = twin;
	news.items[0].spot = Stash(5, 5); news.items[1].spot = Stash(6, 6); news.items[3].spot = Body(6); news.items[4].spot = Body(7);
	news.points.strength = 140; news.freeStats = 0;
	const Plan rings = MakePlan(twin, Saved(news, "rings"));
	CHECK(rings.Ok() && rings.toVault.count(twin.items[0].id) == 1 && rings.toVault.size() == 1 && rings.stir.item == twin.items[0].id && Pretend::Reds(twin).size() == 1);
	int again = 0;
	const int end2 = [&] { World n; n.Start(twin); CHECK(Run(rings, n).end == End::Done && Pretend::Reds(n.s).empty()); return n.calls; }();
	for (int at = 0; at < end2; ++at) {
		World w; w.Start(twin); w.failAt = at;
		if (Run(rings, w).end == End::Done) { CHECK(at == 1 && Pretend::Reds(w.s).empty()); continue; }   // taken piece by piece
		CHECK(SameWorld(OldNumbers(w), twin) && w.vault.empty() && reds(w) == Pretend::Reds(twin));
		again += !w.again.empty();
	}
	CHECK(again > 0);

	// made again, but it can not be put on: it hangs on the cursor. Nothing else may move then, also not while the points go back, and with those it goes on
	struct Hand final : World {
		int heavy = 0, asked = 0, tried = 0, others = 0;   // too heavy with less strength than this
		std::uint64_t the = 0;
		auto FromVault(std::uint64_t item) -> Return override {
			if (item != the) return World::FromVault(item);
			++asked;
			const auto put = [&](Item& i) { if (s.points.strength < heavy) return Return::NotYet; i.spot = before[item]; LookAgain(); return Return::Worn; };
			if (again.count(item) != 0) { for (auto& i : s.items) if (i.id == again[item]) return put(i); }
			Item i = vault.back(); CHECK(i.id == item); vault.pop_back();
			i.id = item + (1ULL << 50); i.spot = {Where::Else, 0, 0, 0}; again[item] = i.id;
			s.items.push_back(i);
			return put(s.items.back());
		}
		auto MoveAll(const std::vector<Move>& moves, Token token, std::uint64_t tokenItem) -> Answer override {
			others += std::any_of(s.items.begin(), s.items.end(), [](const Item& i) { return i.spot.where == Where::Else; });
			return World::MoveAll(moves, token, tokenItem);
		}
	};
	State hand = Base();
	hand.grids = {{Where::Personal, 0, 1, 1}};
	hand.items = {Piece("Red", Body(2), 1, 1, 70), Piece("Heavy", Body(3), 2, 3, 95), Piece("Ring new", Stash(0, 0), 1, 1)};
	hand.items[0].red = true;   // from the time before the points came back
	full(hand);
	State light = hand; light.items[0].spot = Stash(5, 5); light.items[1].spot = Stash(6, 6); light.items[2].spot = Body(6);
	light.points.strength = 60; light.points.vitality += 40;
	const Build less = Saved(light, "less");
	const Plan  down = MakePlan(hand, less);
	CHECK(down.Ok() && down.toVault.count(hand.items[1].id) == 1 && down.token == Token::Materials);
	const int most = [&] { World n; n.Start(hand); CHECK(Run(down, n).end == End::Done); return n.calls; }();
	for (const int heavy : {95, 1000}) for (int at = 0; at < most; ++at) {
		Hand w; w.Start(hand); w.failAt = at; w.heavy = heavy; w.the = hand.items[1].id;
		const auto end = Run(down, w);
		CHECK(number(w) == hand.items.size() && w.others == 0 && w.asked < 12);
		if (heavy == 95 || w.asked == 0) CHECK(end.end == End::Undone && SameWorld(OldNumbers(w), hand));
		else CHECK(end.end == End::Broken && !end.lost && Contains(end.lines, "Not in its place: Heavy") && Contains(end.lines, "Nothing is lost"));
	}
}

// No durability left: such a piece can not be put on, and that is said before anything moves. Where it belongs it may stay, but it gives nothing.
void Broken() {
	State s = Base();
	s.items = {Piece("Waterwalk", Stash(0, 0), 2, 2), Piece("Ring", Stash(5, 0), 1, 1), Piece("Andariel's", Body(1), 2, 2, 100, 30), Piece("Heavy", Stash(6, 0), 2, 3, 120)};
	State t = s;
	t.items[0].spot = Body(9); t.items[1].spot = Body(6);
	const Build boots = Saved(t, "boots");
	CHECK(MakePlan(s, boots).Ok());
	s.items[0].broken = true;
	const Plan p = MakePlan(s, boots);
	CHECK(p.problems == std::vector<std::string> {"Waterwalk is broken: repair it first."} && p.moves.empty());
	const View v = MakeView(s, boots, p);
	CHECK(!v.canWear && v.stops == p.problems);
	World w; w.Start(s);
	CHECK(Run(p, w).end == End::Nothing && w.calls == 0 && w.steps == 0);
	State worn = s; worn.items[0].spot = Body(9); worn.items[0].red = true;   // it broke while it was worn: it stays, and the ring goes on
	const Plan stays = MakePlan(worn, boots);
	w = World {}; w.Start(worn);
	const auto end = Run(stays, w);
	CHECK(stays.moves.size() == 1 && end.end == End::Done && end.red.empty() && w.steps == 1);
	CHECK(Report(worn, boots, stays, end) == (std::vector<std::string> {"\"boots\" is on: 1 piece put on.", "Broken, so it gives you nothing: Waterwalk. Repair it."}));
	worn.items[0].spot = Body(10);   // it is worn, but not where it belongs
	CHECK(Has(MakePlan(worn, boots), "Waterwalk is broken"));
	// the strength of a broken piece is missed: both are said, the reason first
	t.items[3].spot = Body(3); t.items[0].spot = Stash(0, 0);
	const Build heavy = Saved(t, "heavy");
	CHECK(MakePlan(s, heavy).Ok());
	s.items[2].broken = true;
	CHECK(MakePlan(s, heavy).problems == (std::vector<std::string> {"Andariel's is broken: repair it first.", "Heavy needs 120 strength, you would have 100."}));
}

// A step that fails in the middle and is not put back: what it held lies anywhere or is gone. That is noticed every time, whatever the step answered,
// nothing is moved after it, and every text is true.
void Loss() {
	std::mt19937 rng(20261227);
	int lost = 0, back = 0, half = 0, done = 0, bad = 0, most = 0, during = 0, after = 0, earlier = 0, again = 0, stays = 0;
	for (int round = 0; round < 24000; ++round) {
		State from, target;
		Character(rng, from, target);
		if (round % 5 == 0) { from.materials = 0; Item t = Piece("Token", {Where::Cube, 0, 0, 0}, 1, 1); t.token = true; from.items.push_back(t); }
		if (round % 2 == 0) {   // everything is full, and the vault takes the old gear
			for (auto& grid : from.grids) for (int y = 0; y < grid.height; ++y) for (int x = 0; x < grid.width; ++x) {
				const Item junk = Piece("junk", {grid.where, grid.page, x, y}, 1, 1);
				if (World::Fits(from, junk, junk.spot)) from.items.push_back(junk);
			}
			from.vault = true;
			for (auto& item : from.items) item.vaultTakes = true;
		}
		int number = 0;
		for (auto& i : from.items) if (!i.token) i.name = "Piece " + std::to_string(++number) + ".";   // the dot: 1 is not a part of 12
		const Build b = Saved(target, "r");
		const Plan  p = MakePlan(from, b);
		if (!p.Ok() || p.Nothing()) continue;
		World w; w.Start(from); w.needs = {{43, 41}, {44, 43}};
		w.whole  = rng() % 3 != 0;
		w.chaos  = &rng;
		w.loses  = round % 3 != 0;
		w.failAt = static_cast<int>(rng() % 24);
		w.failFor = 1 + static_cast<int>(rng() % 2);
		w.vaultBad = round % 8 == 0 ? 2 : 0;
		w.ghosts = round % 4 == 0;
		w.dice.seed(rng());
		const auto out  = Run(p, w);
		const auto said = Report(from, b, p, out);
		std::string all = out.text;
		for (const auto& line : said) all += "\n" + line;
		const auto wrong = [&](const char* what) { ++bad; std::printf("loss, round %d: %s\n%s\n", round, what, all.c_str()); };
		const auto has   = [&](const char* text) { return all.find(text) != std::string::npos; };
		if (has("No token was used") && w.paid) wrong("the token was used");
		if (has("1 Token of Absolution was used") && !w.paid) wrong("no token was used");
		if (has("points are as before") && !(w.s.points == from.points)) wrong("the points are not as before");
		if (has("Everything is as before") && !SameWorld(OldNumbers(w), from)) wrong("not as before");
		if (w.s.items.size() - w.nowhere.size() + w.vault.size() + w.gone.size() + (p.token == Token::Loose && w.paid ? 1 : 0) != from.items.size()) wrong("the number of items");
		if (out.end != End::Done && out.vault.size() != w.vault.size()) wrong("not the pieces that are in the vault");
		for (const auto& i : w.vault) if (w.vault.size() < 8 && !Contains(said, i.name)) wrong("a piece in the vault is not named");
		if (w.vault.empty() == (has("In the vault, not lost") || has("Now in the vault") || has(" in the vault. When you put"))) wrong("in the vault or not");
		for (const auto& line : said) if (line.size() > 260) wrong("a line is too long");
		if (out.text.size() > 125) wrong("too long for the window");
		if (!w.gone.empty()) {
			++lost;
			most = (std::max)(most, static_cast<int>(w.gone.size()));
			during  += w.goneInVaultStep > 0;
			after   += w.goneInVaultStep == 0 && !w.vault.empty();
			earlier += w.vaultSteps == 0 && !p.toVault.empty();
			if (out.end != End::Broken || !out.lost) wrong("the loss was not noticed");
			if (w.after != 0) wrong("something was moved after the loss");
			if (w.keysSet != 0) wrong("the keys were set after the loss");
			if (has("Everything is as before") || has("Nothing is lost") || has("Done.") || !has("missing: ") || !has("D2RLoader Backups")) wrong("not the truth");
			for (const auto id : w.gone) for (const auto& i : from.items) if (i.id == id && (!Contains(w.notes, std::to_string(id)) || (!i.name.empty() && w.gone.size() < 8 && !Contains(said, i.name)))) wrong("not named");
			for (const auto& i : w.s.items) if (!i.name.empty() && w.nowhere.count(i.id) == 0 && said.front().find(i.name) != std::string::npos) wrong("names a piece that is there");
		} else if (out.lost) wrong("nothing is lost");
		else if (out.end == End::Done) { ++done; if (!Wears(w.s, b)) wrong("done but wrong"); }
		else if (out.end == End::Undone) { ++back; again += !w.again.empty(); if (!SameWorld(OldNumbers(w), from) || !w.vault.empty()) wrong("undone but different"); }
		else { ++half; stays += !w.vault.empty(); }
	}
	std::printf("loss: %d with items gone (%d at the most), nothing gone: %d back as before, %d not all back, %d done\n", lost, most, back, half, done);
	std::printf("loss, with the vault: %d gone in its step, %d after it, %d before it; %d back out of it, %d stay in it\n", during, after, earlier, again, stays);
	CHECK(during > 100 && after > 100 && earlier > 100 && again > 100 && stays > 50);
	CHECK(bad == 0);
	CHECK(lost > 500 && back > 200 && done > 200 && most <= 3);

	// the case from the game: six worn pieces change, and the step with the belt fails for good. The belt is the first, so nothing else has moved
	State s = Base();
	constexpr int Bodies[] = {3, 1, 10, 9, 8, 6};
	for (int i = 0; i < 6; ++i) { s.items.push_back(Piece("Old", Body(Bodies[i]), 1, 1)); s.items.push_back(Piece("New", Stash(i, 0), 1, 1)); s.items.back().name += std::to_string(i); }
	s.items[8].name = "Tal Rasha's Fine-Spun Cloth";
	State t = s;
	for (std::size_t i = 0; i < 6; ++i) { t.items[2 * i].spot = Stash(static_cast<int>(i), 5); t.items[2 * i + 1].spot = Body(Bodies[i]); }
	const Build b = Saved(t, "Plain");
	const Plan  p = MakePlan(s, b);
	CHECK(p.Ok() && p.moves.size() == 12 && p.moves[0].item == s.items[8].id && p.moves[1].item == s.items[9].id);
	struct Belt final : Hands {   // only the belt goes, whatever the step answers
		World w;
		auto SetStats(const Points& a, std::int32_t c) -> bool override { return w.SetStats(a, c); }
		auto ChangeSkill(std::uint32_t a, std::int32_t c, bool d) -> bool override { return w.ChangeSkill(a, c, d); }
		auto ReadPoints(Points& a, std::int32_t& c, std::int32_t& d) -> bool override { return w.ReadPoints(a, c, d); }
		void HandsOffSkills() override { w.HandsOffSkills(); }
		void HandsOnSkills(std::int32_t a, std::int32_t c) override { w.HandsOnSkills(a, c); }
		auto SkillsNow() -> std::set<std::uint32_t> override { return w.SkillsNow(); }
		auto SetKeys(const std::vector<KeyChange>& k) -> bool override { return w.SetKeys(k); }
		auto Look(std::vector<Seen>& i, int& c) -> bool override { return w.Look(i, c); }
		auto ToVault(std::uint64_t i) -> Answer override { return w.ToVault(i); }
		auto FromVault(std::uint64_t i) -> Return override { return w.FromVault(i); }
		void Note(const std::string& n) override { w.Note(n); }
		auto MoveAll(const std::vector<Move>&, Token, std::uint64_t) -> Answer override { ++w.steps; std::erase_if(w.s.items, [](const Item& i) { return i.spot == Body(8); }); return Answer::Refused; }
	} belt;
	belt.w.Start(s);
	const auto end = Run(p, belt);
	CHECK(end.end == End::Broken && end.lost && belt.w.steps == 1 && belt.w.s.items.size() == 11);
	CHECK(end.text == "CAREFUL, missing: Tal Rasha's Fine-Spun Cloth. Equip stopped. Read the chat.");
	CHECK(end.lines.size() == 4 && end.lines[0] == "CAREFUL: 1 item is missing after a step of Equip: Tal Rasha's Fine-Spun Cloth (Belt)." && end.lines[1] == "Equip stopped at once. No token was used.");
	for (const auto& line : end.lines) CHECK(line.size() <= 230);   // one line of the chat

	// a "no" that is not a sure one: nothing has moved, and the same pieces are not tried another way
	World w; w.Start(s); w.failAt = 0; w.unsure = true;
	CHECK(Run(p, w).end == End::Undone && w.steps == 1 && SameWorld(w.s, s));
	w = World {}; w.Start(s); w.failAt = 0;   // a sure one: piece by piece
	CHECK(Run(p, w).end == End::Done && w.steps == 8 && Wears(w.s, b));
	w = World {}; w.Start(s); w.blindAt = 1;   // after the first step nothing can be read
	const auto blind = Run(p, w);
	CHECK(blind.end == End::Broken && blind.lost && w.steps == 1 && Contains(blind.lines, "could not be read") && !Contains(blind.lines, "as before"));
	w = World {}; w.Start(s); w.twice = true;   // one item in two places
	const auto twice = Run(p, w);
	CHECK(twice.end == End::Broken && twice.lost && w.steps == 1 && Contains(twice.lines, "CAREFUL: 1 item"));
	w = World {}; w.Start(s); w.blindAt = 0;
	CHECK(Run(p, w).end == End::Nothing && w.steps == 0);
	w = World {}; w.Start(s); w.s.items[1].spot = Stash(9, 9);   // not where the plan has it
	CHECK(Run(p, w).end == End::Nothing && w.steps == 0);
	// the new belt needs the strength of another new piece: then it has to wait
	State low = s; low.items[9].needStrength = 150; low.items[1].givesStrength = 60;
	const Plan later = MakePlan(low, b);
	CHECK(later.Ok() && later.moves.size() == 12 && later.moves[0].item != low.items[8].id);
}

// the levels on the page Skills: own points + gear + charms + sets
void Levels() {
	State s;
	Build b;
	std::uint64_t id = 1;
	s.classId = b.classId = 1;
	s.level = 90;
	s.skillKinds = {{47, {0, 1}}, {54, {1, 0}}, {59, {2, 4}}, {61, {0, 1}}};
	s.points.skills = {{47, 20}, {61, 1}};
	b.points.skills = {{59, 20}};
	const auto add = [&](int body, std::uint32_t quality, std::uint32_t record, std::vector<SkillGift> gifts) -> Item& {
		Item item;
		item.id = id; item.key.seed = static_cast<std::uint32_t>(1000 + id++); item.key.quality = quality; item.key.record = record; item.skills = std::move(gifts);
		item.spot = {Where::Body, 0, body, 0};
		s.items.push_back(item);
		return s.items.back();
	};
	add(4, 7, 1, {{83, 1, 3}, {107, 47, 2}});           // +3 to the class, +2 to Fire Ball
	add(11, 7, 1, {{127, 0, 9}});                       // the other weapon set gives nothing
	add(2, 7, 1, {{127, 0, 2}, {126, 1, 1}, {188, 8, 1}});   // all, fire, the first tree
	auto now = LevelsNow(s);
	CHECK(now.size() == 2 && now[47] == 20 + 3 + 2 + 2 + 1 + 1 && now[61] == 1 + 3 + 2 + 1 + 1);
	add(3, 6, 1, {{97, 54, 1}});                        // a skill for any class gives it without a point, and then the rest counts too
	add(1, 6, 1, {{97, 47, 18}});                       // of an own skill at most 3
	now = LevelsNow(s);
	CHECK(now[54] == 1 + 3 + 2 && now[47] == 29 + 3 && !now.contains(59));
	s.items[4].broken = true;
	CHECK(LevelsNow(s)[47] == 29);
	// a set: Tal Rasha's, five pieces = +3 to the class, its first piece +1 from two pieces on
	s.items.clear();
	for (int i = 0; i < 5; ++i) add(std::array {2, 1, 3, 8, 4}[static_cast<std::size_t>(i)], 5, static_cast<std::uint32_t>(76 + 1 + i), {});
	const auto count = [&](std::size_t pieces) { State part = s; part.items.resize(pieces); return LevelsNow(part)[47]; };
	CHECK(count(1) == 20 && count(4) == 21 && count(5) == 24);
	const auto own = WithoutSet({{83, 1, 1}, {107, 61, 2}}, 79);   // Lidless Eye: its bonus for two pieces goes
	CHECK(own.size() == 1 && own[0].stat == 107 && WithoutSet({{83, 1, 1}}, 78).size() == 1);
	// charms: only where they work, only from their level on; the build's points and its gear, not those worn now
	Item charm;
	charm.id = id++; charm.charm = true; charm.skills = {{188, 10, 1}}; charm.spot = {Where::Inventory, 0, 0, 0};
	State with = s;
	with.points.skills[59] = 5;
	with.items.push_back(charm);
	CHECK(LevelsNow(with)[59] == 5 + 4 + 1);
	with.inventoryCounts = false;
	CHECK(LevelsNow(with)[59] == 9);
	with.inventoryCounts = true;
	with.items.back().needLevel = 91;
	CHECK(LevelsNow(with)[59] == 9);
	with.items.back().needLevel = 0;
	Plan plan;
	plan.gear = {{2, "", 0, true}, {3, "", 2, true}};
	auto to = LevelsWith(with, b, plan);                // two of the set, one of them the piece with the bonus; the charm is left alone
	CHECK(to.size() == 1 && to[59] == 20 + 1 + 1);
	plan.charms.out = {5};
	CHECK(LevelsWith(with, b, plan)[59] == 21);
	b.classId = 2;
	CHECK(LevelsWith(with, b, plan).empty());
}

}  // namespace

void CharmTests(int& checked, int& failed, int first, int rounds);   // armory_charm_tests.cpp

// a chat line that is too long goes on in the next one: nothing is cut
void Chat() {
	const std::string names = "Now in the vault: Beryl Sash, Cap of Self-Repair, Superior Leather Gloves, Bul-Kathos' Wedding Band, Tal Rasha's Lidless Eye, Thundergod's Vigor, Laying of Hands and 2 more.",
		out = "You can take them out there after you left the game and came back with this character.";
	CHECK((names + " " + out).size() > 230 && (ChatLines(names + " " + out, 230) == std::vector<std::string> {names, out}));
	CHECK((ChatLines(names, 230) == std::vector<std::string> {names}) && ChatLines("", 230).empty());
	std::mt19937 random(3);
	for (int round = 0; round < 20000; ++round) {
		std::string text;
		for (int words = static_cast<int>(random() % 30); words > 0; --words) {
			if (!text.empty()) text += random() % 5 == 0 ? ". " : " ";
			for (int n = static_cast<int>(1 + random() % 14); n > 0; --n) text += random() % 9 == 0 ? "\xC3\xA6" : "a";
		}
		std::string all;
		bool good = true;
		for (const auto& part : ChatLines(text, 60)) {
			good = good && !part.empty() && part.size() <= 60 && (static_cast<unsigned char>(part[0]) & 0xC0) != 0x80;
			all += (all.empty() ? "" : " ") + part;
		}
		CHECK(good && all == text);
	}
	const auto cut = ChatLines(std::string(130, 'x'), 60);   // no space at all
	CHECK(cut.size() == 3 && cut[0].size() == 60 && cut[2].size() == 10);
}

int main(int argc, char** argv) {
	if (argc == 4 && std::string(argv[1]) == "together") {
		CharmTests(Checked, Failed, std::atoi(argv[2]), std::atoi(argv[3]));
		std::printf("%d checks, %d failed\n", Checked, Failed);
		return Failed == 0 ? 0 : 1;
	}
	Chat(); Levels(); Format(); Matching(); GearOnly(); Respec(); Question(); TokenCount(); Order(); Weapons(); Room(); OldGear(); IntoTheVault(); Missing(); MouseSkills(); Keys(); KeysOnTheirWay(); GearKeys(); Stops(); Random(); Red(); Respecs(); Refused(); Broken(); NotCounted(); RedAndVault(); Loss();
	CharmTests(Checked, Failed, 0, 0);
	std::printf("%d checks, %d failed\n", Checked, Failed);
	return Failed == 0 ? 0 : 1;
}
