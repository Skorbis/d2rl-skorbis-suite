// Skorbis QoL Bundle - Armory, the part without the game (see armory_plan.h).

#include "armory_plan.h"
#include "armory_charms.h"
#include "armory_view.h"   // SkillName

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <optional>
#include <set>

namespace Armory {

auto SlotName(int body) -> const char* {
	constexpr const char* Names[] = {"?", "Head", "Amulet", "Armor", "Weapon I", "Off-Hand I", "Ring I", "Ring II", "Belt", "Boots", "Gloves", "Weapon II", "Off-Hand II"};
	return body >= BodyFirst && body <= BodyLast ? Names[body] : Names[0];
}

// ---- saved builds as text --------------------------------------------------------------------------------------------------------------
// One word per line in front, then its values; the last line is a checksum over everything above it. Names are written as hex.

namespace {

constexpr int Format = 1;
constexpr std::int32_t MostPoints = 100000, MostRank = 255, MostSkill = 0x7FFE;   // the game writes a skill key in 15 bits, all of them on = empty

auto Check(std::string_view text) -> std::uint32_t {   // FNV-1a
	std::uint32_t sum = 2166136261U;
	for (const unsigned char c : text) sum = (sum ^ c) * 16777619U;
	return sum;
}
auto Hex(const std::string& text) -> std::string {
	std::string out = "x";
	for (const unsigned char c : text) {
		char two[3];
		std::snprintf(two, sizeof(two), "%02x", c);
		out += two;
	}
	return out;
}
auto Unhex(std::string_view text, std::string& out) -> bool {
	if (text.size() % 2 != 1 || text[0] != 'x') return false;
	out.clear();
	for (std::size_t i = 1; i < text.size(); i += 2) {
		unsigned value = 0;
		const auto r = std::from_chars(text.data() + i, text.data() + i + 2, value, 16);
		if (r.ec != std::errc() || r.ptr != text.data() + i + 2) return false;
		out.push_back(static_cast<char>(value));
	}
	return true;
}
auto Words(std::string_view line) -> std::vector<std::string_view> {
	std::vector<std::string_view> out;
	while (!line.empty()) {
		const std::size_t end = line.find(' ');
		if (end != 0) out.push_back(line.substr(0, end));
		if (end == std::string_view::npos) break;
		line.remove_prefix(end + 1);
	}
	return out;
}
template <typename T> auto Number(std::string_view word, T& value) -> bool {
	const auto r = std::from_chars(word.data(), word.data() + word.size(), value);
	return r.ec == std::errc() && r.ptr == word.data() + word.size();
}

}  // namespace

auto Write(const Build& build) -> std::string {
	const auto n = [](auto value) { return " " + std::to_string(value); };
	std::string out = "armory" + n(Format) + "\nname " + Hex(build.name) + "\ncolour" + n(build.colour) + "\nwho" + n(build.classId) + n(build.level)
		+ "\nstats" + n(build.points.strength) + n(build.points.energy) + n(build.points.dexterity) + n(build.points.vitality)
		+ "\nhands" + n(build.left) + n(build.right) + "\n";
	for (const auto& [skill, rank] : build.points.skills) out += "skill" + n(skill) + n(rank) + "\n";
	for (int i = 0; i < KeyCount; ++i) if (const auto& key = build.keys[static_cast<std::size_t>(i)]; key.skill != KeyLeave) out += "key" + n(i + 1) + n(key.skill) + n(key.left ? 1 : 0) + "\n";
	for (int i = 0; i < KeyCount; ++i) if (const auto skill = build.charges[static_cast<std::size_t>(i)]; skill >= 0) out += "charges" + n(i + 1) + n(skill) + "\n";
	for (int i = 0; i < 2; ++i) if (const auto skill = build.mouseCharges[static_cast<std::size_t>(i)]; skill >= 0) out += "mousecharges" + n(i) + n(skill) + "\n";
	for (const auto& item : build.gear) {
		const auto& k = item.key;
		out += "item" + n(item.body) + n(k.code) + n(k.quality) + n(k.record) + n(k.level) + n(k.flags) + n(k.sockets) + n(k.seed) + n(k.sum);
		for (const auto affix : k.affixes) out += n(affix);
		out += n(item.graphic) + n(item.width) + n(item.height) + " " + Hex(item.name) + "\n";
	}
	if (const auto& c = build.charms; c.known) {
		out += "charms" + n(c.ignore ? 1 : 0) + n(c.width[0]) + n(c.height[0]) + n(c.width[1]) + n(c.height[1]) + "\n";
		for (const auto& charm : c.list) {
			const auto& k = charm.item.key;
			out += "charm" + n(static_cast<int>(charm.bag)) + n(charm.x) + n(charm.y) + n(k.code) + n(k.quality) + n(k.record) + n(k.level) + n(k.flags) + n(k.sockets) + n(k.seed) + n(k.sum);
			for (const auto affix : k.affixes) out += n(affix);
			out += n(charm.item.graphic) + n(charm.item.width) + n(charm.item.height) + " " + Hex(charm.item.name) + "\n";
		}
		for (const auto& other : c.others) {
			const auto& k = other.item.key;
			out += "other" + n(other.x) + n(other.y) + n(k.code) + n(k.quality) + n(k.record) + n(other.item.graphic) + n(other.item.width) + n(other.item.height) + "\n";
		}
	}
	return out + "end" + n(Check(out)) + "\n";
}

auto Read(const std::string& text, Build& build) -> bool {
	Build            b;
	std::string_view rest = text;
	bool             head = false, name = false, colour = false, who = false, stats = false, hands = false;
	std::set<int>    bodies, keys, cells;
	const auto place = [&](const SavedCharm& c) {   // inside its box, and nothing else on its cells
		const auto box = static_cast<std::size_t>(c.bag);
		if (c.item.width < 1 || c.item.width > 4 || c.item.height < 1 || c.item.height > 6 || c.x < 0 || c.y < 0 || c.x >= MostSide || c.y >= MostSide
			|| c.x + c.item.width > b.charms.width[box] || c.y + c.item.height > b.charms.height[box]) return false;
		for (int y = c.y; y < c.y + c.item.height; ++y) for (int x = c.x; x < c.x + c.item.width; ++x) if (!cells.insert((static_cast<int>(box) * MostSide + y) * MostSide + x).second) return false;
		return true;
	};
	while (!rest.empty()) {
		const std::size_t at = rest.find('\n');
		if (at == std::string_view::npos) return false;
		const std::string_view line = rest.substr(0, at);
		const auto             w    = Words(line);
		if (w.empty()) return false;
		if (w[0] == "end") {
			std::uint32_t sum = 0;
			const std::size_t above = text.size() - rest.size();
			if (w.size() != 2 || !Number(w[1], sum) || sum != Check(std::string_view(text).substr(0, above)) || rest.size() != at + 1) return false;
			if (!head || !name || !colour || !who || !stats || !hands) return false;
			build = std::move(b);
			return true;
		}
		rest.remove_prefix(at + 1);
		if (w[0] == "armory") {
			int format = 0;
			if (head || w.size() != 2 || !Number(w[1], format) || format != Format) return false;
			head = true;
		} else if (!head) return false;
		else if (w[0] == "name") { if (w.size() != 2 || !Unhex(w[1], b.name)) return false; name = true; }
		else if (w[0] == "colour") { if (w.size() != 2 || !Number(w[1], b.colour) || b.colour < -1 || b.colour > 0xFFFFFF) return false; colour = true; }
		else if (w[0] == "who") { if (w.size() != 3 || !Number(w[1], b.classId) || !Number(w[2], b.level)) return false; who = true; }
		else if (w[0] == "stats") {
			if (w.size() != 5) return false;
			std::int32_t* const to[] = {&b.points.strength, &b.points.energy, &b.points.dexterity, &b.points.vitality};
			for (std::size_t i = 0; i < 4; ++i) if (!Number(w[i + 1], *to[i]) || *to[i] < 0 || *to[i] > MostPoints) return false;
			stats = true;
		} else if (w[0] == "hands") { if (w.size() != 3 || !Number(w[1], b.left) || !Number(w[2], b.right)) return false; hands = true; }
		else if (w[0] == "skill") {
			std::uint32_t skill = 0;
			std::int32_t  rank = 0;
			if (w.size() != 3 || !Number(w[1], skill) || !Number(w[2], rank) || rank < 1 || rank > MostRank || !b.points.skills.emplace(skill, rank).second) return false;
		} else if (w[0] == "key") {   // builds from before the skill keys have none of these
			int          key = 0, left = 0;
			std::int32_t skill = 0;
			if (w.size() != 4 || !Number(w[1], key) || key < 1 || key > KeyCount || !Number(w[2], skill) || skill < KeyEmpty || skill > MostSkill || !Number(w[3], left) || left < 0 || left > 1
				|| !keys.insert(key).second) return false;
			b.keys[static_cast<std::size_t>(key - 1)] = {skill, left == 1};
		} else if (w[0] == "mousecharges") {   // the same
			int          button = 0;
			std::int32_t skill  = 0;
			if (w.size() != 3 || !Number(w[1], button) || button < 0 || button > 1 || !Number(w[2], skill) || skill < 0 || skill > MostSkill) return false;
			b.mouseCharges[static_cast<std::size_t>(button)] = skill;
		} else if (w[0] == "charges") {   // builds from before have none of these
			int          key = 0;
			std::int32_t skill = 0;
			if (w.size() != 3 || !Number(w[1], key) || key < 1 || key > KeyCount || !Number(w[2], skill) || skill < 0 || skill > MostSkill) return false;
			b.charges[static_cast<std::size_t>(key - 1)] = skill;
		} else if (w[0] == "item") {
			SavedItem item;
			auto&     k = item.key;
			if (w.size() != 20 || !Number(w[1], item.body) || item.body < BodyFirst || item.body > BodyLast || !bodies.insert(item.body).second) return false;
			std::uint32_t* const to[] = {&k.code, &k.quality, &k.record, &k.level, &k.flags, &k.sockets, &k.seed, &k.sum, &k.affixes[0], &k.affixes[1], &k.affixes[2], &k.affixes[3], &k.affixes[4], &k.affixes[5]};
			for (std::size_t i = 0; i < 14; ++i) if (!Number(w[i + 2], *to[i])) return false;
			if (!Number(w[16], item.graphic) || !Number(w[17], item.width) || !Number(w[18], item.height) || !Unhex(w[19], item.name)) return false;
			if (item.width < 1 || item.width > 4 || item.height < 1 || item.height > 6) return false;
			b.gear.push_back(std::move(item));
		} else if (w[0] == "charms") {   // builds from before the charms have none of the next three
			int   ignore = 0;
			auto& c = b.charms;
			if (c.known || w.size() != 6 || !Number(w[1], ignore) || ignore < 0 || ignore > 1) return false;
			for (std::size_t i = 0; i < 2; ++i) if (!Number(w[2 + i * 2], c.width[i]) || !Number(w[3 + i * 2], c.height[i]) || c.width[i] < 0 || c.width[i] > MostSide || c.height[i] < 0
				|| c.height[i] > MostSide || (c.width[i] == 0) != (c.height[i] == 0)) return false;
			c.known  = true;
			c.ignore = ignore == 1;
		} else if (w[0] == "charm") {
			SavedCharm charm;
			auto&      k = charm.item.key;
			int        box = 0;
			if (!b.charms.known || w.size() != 22 || !Number(w[1], box) || box < 0 || box > 1 || !Number(w[2], charm.x) || !Number(w[3], charm.y)) return false;
			std::uint32_t* const to[] = {&k.code, &k.quality, &k.record, &k.level, &k.flags, &k.sockets, &k.seed, &k.sum, &k.affixes[0], &k.affixes[1], &k.affixes[2], &k.affixes[3], &k.affixes[4], &k.affixes[5]};
			for (std::size_t i = 0; i < 14; ++i) if (!Number(w[i + 4], *to[i])) return false;
			charm.bag = static_cast<Bag>(box);
			if (!Number(w[18], charm.item.graphic) || !Number(w[19], charm.item.width) || !Number(w[20], charm.item.height) || !Unhex(w[21], charm.item.name) || !place(charm)) return false;
			b.charms.list.push_back(std::move(charm));
		} else if (w[0] == "other") {
			SavedCharm other;
			auto&      k = other.item.key;
			if (!b.charms.known || w.size() != 9 || !Number(w[1], other.x) || !Number(w[2], other.y) || !Number(w[3], k.code) || !Number(w[4], k.quality) || !Number(w[5], k.record)
				|| !Number(w[6], other.item.graphic) || !Number(w[7], other.item.width) || !Number(w[8], other.item.height) || !place(other)) return false;
			b.charms.others.push_back(std::move(other));
		} else return false;
	}
	return false;   // no end line
}

// ---- the same item again -----------------------------------------------------------------------------------------------------------------

auto SameItem(const ItemKey& a, const ItemKey& b) -> bool {
	if (a.code != b.code || a.quality != b.quality) return false;
	if (a.seed != 0 && b.seed != 0) return a.seed == b.seed && a.record == b.record;   // sockets may have been filled since: still that item
	return a == b;                                                                     // one of the two has no seed: every roll must be the same
}

auto Find(const std::vector<Item>& items, const ItemKey& key, int body, const std::vector<bool>& taken) -> int {
	int best = -1, bestRank = 99;
	for (std::size_t i = 0; i < items.size(); ++i) {
		const Item& item = items[i];
		if (i < taken.size() && taken[i]) continue;
		if (item.spot.where == Where::Else || item.spot.where == Where::Page || !SameItem(item.key, key)) continue;
		// several alike: the one that is nearest to done
		const int rank = item.spot.where == Where::Body ? (item.spot.x == body ? 0 : 1) : 2 + static_cast<int>(item.spot.where);
		if (rank < bestRank) { best = static_cast<int>(i); bestRank = rank; }
	}
	return best;
}

// ---- the plan --------------------------------------------------------------------------------------------------------------------------------

namespace {

auto IsHand(int body) -> bool { return body == 4 || body == 5 || body == 11 || body == 12; }
auto OtherHand(int body) -> int { return body == 4 ? 5 : body == 5 ? 4 : body == 11 ? 12 : 11; }
auto InactiveHand(int body, int set) -> bool { return IsHand(body) && (body >= 11) != (set == 1); }

struct Sums { int strength, dexterity; };

auto Lacks(const Item& item, const State& now, const Sums& sums) -> std::string {
	if (!item.classFits) return "is for another class";
	if (item.needLevel > static_cast<int>(now.level)) return "needs level " + std::to_string(item.needLevel);
	if (item.needStrength > sums.strength) return "needs " + std::to_string(item.needStrength) + " strength, you would have " + std::to_string(sums.strength);
	if (item.needDexterity > sums.dexterity) return "needs " + std::to_string(item.needDexterity) + " dexterity, you would have " + std::to_string(sums.dexterity);
	return "";
}

auto Meets(const Item& item, const State& now, const Sums& sums) -> bool {   // the same as Lacks without a text
	return item.classFits && item.needLevel <= static_cast<int>(now.level) && item.needStrength <= sums.strength && item.needDexterity <= sums.dexterity;
}

auto Name(const Item& item) -> std::string { return item.name.empty() ? "an item" : item.name; }

// stat and skill points: are they enough, does it take a token
void PlanPoints(const State& now, const Build& build, Plan& plan) {
	plan.before = now.points;
	plan.after  = build.points;
	plan.freeStatsBefore = plan.freeStatsAfter = now.freeStats;
	plan.freeSkillsBefore = plan.freeSkillsAfter = now.freeSkills;
	plan.points = !(now.points == build.points);
	if (!plan.points) return;
	if (!now.pointsKnown) {
		plan.problems.emplace_back("The points differ, and this loader cannot set them.");
		return;
	}
	const std::int32_t to[]   = {build.points.strength, build.points.energy, build.points.dexterity, build.points.vitality};
	const std::int32_t from[] = {now.points.strength, now.points.energy, now.points.dexterity, now.points.vitality};
	bool         down  = false;
	std::int32_t stats = 0, skills = 0;
	for (std::size_t i = 0; i < 4; ++i) {
		if (to[i] < now.least[i]) { plan.problems.emplace_back("The saved stat points are not possible for this class."); return; }
		stats += to[i] - from[i];
		down = down || to[i] < from[i];
	}
	for (const auto& [skill, rank] : build.points.skills) {
		const auto it = now.points.skills.find(skill);
		skills += rank - (it != now.points.skills.end() ? it->second : 0);
		down = down || (it != now.points.skills.end() && rank < it->second);
	}
	for (const auto& [skill, rank] : now.points.skills) if (build.points.skills.find(skill) == build.points.skills.end()) { skills -= rank; down = true; }
	plan.freeStatsAfter  = now.freeStats - stats;
	plan.freeSkillsAfter = now.freeSkills - skills;
	if (plan.freeStatsAfter < 0) plan.problems.push_back("The build has " + std::to_string(-plan.freeStatsAfter) + (plan.freeStatsAfter == -1 ? " more stat point than" : " more stat points than") + " this character.");
	if (plan.freeSkillsAfter < 0) plan.problems.push_back("The build has " + std::to_string(-plan.freeSkillsAfter) + (plan.freeSkillsAfter == -1 ? " more skill point than" : " more skill points than") + " this character.");
	if (!down || now.freePoints) return;   // only free points are spent: anyone may do that without a token
	if (now.materials > 0) { plan.token = Token::Materials; return; }
	const Item* loose = nullptr;   // not in the Materials tab: first from the shared pages, then the own stash, the cube, the inventory (the order of Where, backwards)
	for (const auto& item : now.items) if (item.token && item.spot.where >= Where::Inventory && item.spot.where <= Where::Shared && (loose == nullptr || item.spot.where > loose->spot.where)) loose = &item;
	if (loose == nullptr) { plan.problems.emplace_back("The points differ, and there is no Token of Absolution."); return; }
	if (!now.materialsOpen) { plan.problems.emplace_back("Put the Token of Absolution into the Materials tab first."); return; }
	plan.token     = Token::Loose;
	plan.tokenItem = loose->id;
	plan.tokenSpot = loose->spot;
}

// A key for the charges of an item is left alone while that item can be used afterwards: worn (any hand), or a charm in the inventory or on a page. Else the key is empty.
// The game's save names that item by its place in a list, and counts wrong when other items were moved after it was put on (read from the saves, also with this
// bundle off). After the load the key then names another item, one without charges of that skill: the game shows the key empty, and empty it is.
auto HasCharges(const Item& item, const SkillKey& key) -> bool { return !item.charges || key.charge < 0 || item.charges->count(static_cast<std::uint32_t>(key.charge)) != 0; }   // not known = yes
auto KeysAfterGear(const State& now, const Plan& plan) -> SkillKeys {
	std::map<std::uint64_t, Spot> goal;
	for (const auto& move : plan.moves) goal[move.item] = move.to;
	SkillKeys keys = now.keys;
	for (auto& key : keys) {
		if (key.item == 0) continue;
		const bool stays = std::any_of(now.items.begin(), now.items.end(), [&](const Item& item) {
			if (item.unit != key.item || !HasCharges(item, key)) return false;
			const auto it = goal.find(item.id);
			const Where then = (it != goal.end() ? it->second : item.spot).where;
			return then == Where::Body || (item.charm && (then == Where::Inventory || then == Where::Page || then == Where::Else));
		});
		key = {stays ? KeyLeave : KeyEmpty, false};
	}
	return keys;
}

// Can everything be worn at the same time? Puts it on in thought, one after the other: gear that gives strength lets the next piece follow.
// true = no, but with the other weapons in the hands it can
auto CheckWearable(const State& now, const Build& build, const std::array<int, BodyLast + 1>& want, const Gives& charms, Plan& plan) -> bool {
	const auto item = [&](int body) -> const Item& { return now.items[static_cast<std::size_t>(want[static_cast<std::size_t>(body)])]; };
	Sums       sums {};
	const auto left = [&](int set) {   // what can not go on with these weapons in the hands
		sums = {build.points.strength + charms.strength, build.points.dexterity + charms.dexterity};
		std::vector<int> open;
		for (int body = BodyFirst; body <= BodyLast; ++body) if (want[static_cast<std::size_t>(body)] >= 0) open.push_back(body);
		for (bool more = true; more;) {
			more = false;
			for (std::size_t i = 0; i < open.size(); ++i) {
				if (!Lacks(item(open[i]), now, sums).empty()) continue;
				if (!InactiveHand(open[i], set)) {
					sums.strength += item(open[i]).givesStrength;
					sums.dexterity += item(open[i]).givesDexterity;
				}
				open.erase(open.begin() + static_cast<std::ptrdiff_t>(i));
				more = true;
				break;
			}
		}
		return open;
	};
	const bool other = !left(now.weaponSet).empty() && left(1 - now.weaponSet).empty();   // the other weapons of the build give what is missing
	for (const int body : left(now.weaponSet)) {
		const Item& one = item(body);
		plan.problems.push_back(Name(one) + " " + (other ? "needs " + (one.needStrength > sums.strength ? std::to_string(one.needStrength) + " strength" : std::to_string(one.needDexterity) + " dexterity")
			+ ": take your other weapons first." : Lacks(one, now, sums) + "."));
	}
	return other;
}

// The order of the moves: put on what can be put on, else take off the next piece. A piece that leaves the stash makes room for the next one.
// beltFirst: the belt is the only piece that holds other items, so its exchange comes before all others: when it fails, nothing else has moved yet.
// The charms have their turns in between: before the rest of the gear, or after it (gearFirst).
constexpr int Belt = 8;
struct Way {
	bool          beltFirst = false, gearFirst = false;
	bool          gearWaits = false;   // no old gear takes a cell of the stash while an old charm still looks for one
	bool          vault = false;       // old gear that has no room goes in there, but only when nothing else goes on. Never a charm
	bool          byNew = false;       // ... first the one whose follower leaves the most cells, not the biggest one
	std::set<int> keep {};             // ... these never
};
void OrderMoves(const State& now, const Build& build, const std::array<int, BodyLast + 1>& want, CharmMover& charms, const Way& way, Plan& plan) {
	std::vector<Item> items = now.items;
	Cells             cells = charms.Taken(items);
	charms.Begin();
	std::array<int, BodyLast + 1> worn;
	worn.fill(-1);
	for (std::size_t i = 0; i < items.size(); ++i)
		if (items[i].spot.where == Where::Body && items[i].spot.x >= BodyFirst && items[i].spot.x <= BodyLast) worn[static_cast<std::size_t>(items[i].spot.x)] = static_cast<int>(i);
	const auto at    = [](auto& list, int body) -> auto& { return list[static_cast<std::size_t>(body)]; };
	const auto wanted = [&](int body) { return want[static_cast<std::size_t>(body)]; };
	// What worn gear gives. A piece whose needs are not met is red and gives nothing: that can make the next one red. The game works it out from nothing upwards,
	// and only when worn gear changes, not when the points do. So a piece that is red now (all points taken back) stays red until then, whatever the points are.
	// To be sure, it counts here only after it was off and on again itself (wake).
	bool          stirred = false;   // worn gear has changed
	std::set<int> trusted;           // red, and only taken for good because of that (trust)
	std::array<bool, BodyLast + 1> missed {};   // could not be worn when worn gear changed the last time. When a charm brings the strength after that, it is red until the next change
	const auto red     = [&](int body) { return at(worn, body) >= 0 && !InactiveHand(body, now.weaponSet) && items[static_cast<std::size_t>(at(worn, body))].red && !items[static_cast<std::size_t>(at(worn, body))].broken; };
	const auto sums    = [&](int without, std::array<bool, BodyLast + 1>* counts = nullptr, bool look = false) {   // look = as if worn gear changed now
		const Gives c = charms.Now(items);
		Sums        s {build.points.strength + c.strength, build.points.dexterity + c.dexterity};
		std::array<bool, BodyLast + 1> on {};
		for (bool more = true; more;) {
			more = false;
			for (int body = BodyFirst; body <= BodyLast; ++body) {
				const int i = at(worn, body);
				if (i < 0 || i == without || at(on, body) || InactiveHand(body, now.weaponSet) || red(body) || (!look && at(missed, body)) || !Meets(items[static_cast<std::size_t>(i)], now, s)) continue;
				s.strength += items[static_cast<std::size_t>(i)].givesStrength;
				s.dexterity += items[static_cast<std::size_t>(i)].givesDexterity;
				at(on, body) = more = true;
			}
		}
		if (counts != nullptr) *counts = on;
		return s;
	};
	const auto move = [&](int i, const Spot& to, bool awake = false) {
		Item& item = items[static_cast<std::size_t>(i)];
		plan.moves.push_back({item.id, item.spot, to, awake});
		stirred = stirred || item.spot.where == Where::Body || to.where == Where::Body;
		if (item.spot.where == Where::Body) { item.red = false; trusted.erase(i); }   // off: its mark goes when it is put on again
		if (item.spot.where == Where::Body) at(worn, item.spot.x) = -1;
		else cells.Set(item.spot, item.width, item.height, false);
		if (to.where == Where::Body) at(worn, to.x) = i;
		else cells.Set(to, item.width, item.height, true);
		const bool look = item.spot.where == Where::Body || to.where == Where::Body;
		item.spot = to;
		if (!look) return;
		std::array<bool, BodyLast + 1> counts {};
		(void)sums(-1, &counts, true);
		for (int body = BodyFirst; body <= BodyLast; ++body) at(missed, body) = at(worn, body) >= 0 && !InactiveHand(body, now.weaponSet) && !items[static_cast<std::size_t>(at(worn, body))].broken && !at(counts, body);
	};
	const auto late = [&] {   // these are red now, and the next change of worn gear takes the mark off
		std::array<bool, BodyLast + 1> counts {};
		if (std::find(missed.begin(), missed.end(), true) == missed.end()) return counts;
		(void)sums(-1, &counts, true);
		for (int body = BodyFirst; body <= BodyLast; ++body) at(counts, body) = at(counts, body) && at(missed, body);
		return counts;
	};
	const auto putOn = [&](int only = 0) {
		for (int body = BodyFirst; body <= BodyLast; ++body) {
			const int i = wanted(body);
			if ((only != 0 && body != only) || i < 0 || at(worn, body) == i || at(worn, body) >= 0) continue;
			// the other hand must already hold what belongs there: a two-handed weapon and a shield never meet
			if (IsHand(body) && at(worn, OtherHand(body)) >= 0 && at(worn, OtherHand(body)) != wanted(OtherHand(body))) continue;
			if (!Meets(items[static_cast<std::size_t>(i)], now, sums(i))) continue;
			if (const Spot& from = items[static_cast<std::size_t>(i)].spot; from.where == Where::Body) {   // from one hand straight to another only when it is not red
				std::array<bool, BodyLast + 1> counts {};
				(void)sums(-1, &counts);
				if (items[static_cast<std::size_t>(i)].red || (!InactiveHand(from.x, now.weaponSet) && !at(counts, from.x))) continue;
			}
			move(i, {Where::Body, 0, body, 0});
			return true;
		}
		return false;
	};
	const auto mayVault = [&](int i) { return way.vault && std::find(want.begin(), want.end(), i) == want.end() && way.keep.count(i) == 0; };   // not one that only changes its place: it has to stay at hand
	bool        waits = way.gearWaits;
	std::string full, refused;   // an old piece without room; ... and the vault does not take it
	const auto takeOff = [&](int only = 0) {
		int best = -1, bestSize = -1;
		Spot spot;
		full.clear();
		const bool wait = waits && !charms.Full(items).empty();
		for (int body = BodyFirst; body <= BodyLast; ++body) {
			const int i = at(worn, body);
			if ((only != 0 && body != only) || i < 0 || i == wanted(body)) continue;
			const Item& item = items[static_cast<std::size_t>(i)];
			Spot        to;
			if (now.testFull || (wait && (!way.vault || (item.vaultTakes && mayVault(i)))) || !cells.Room(now.grids, item.width, item.height, to)) { full = Name(item); continue; }
			// big pieces first: they need the largest holes
			if (item.width * item.height > bestSize) { best = i; bestSize = item.width * item.height; spot = to; }
		}
		if (best < 0) return false;
		move(best, spot);
		return true;
	};
	// Nothing can be put on and no old piece has room anywhere: then the biggest one goes into the vault, its place frees the most.
	const auto intoVault = [&] {
		int best = -1, bestSize = -1;
		for (int body = BodyFirst; body <= BodyLast; ++body) {
			const int i = at(worn, body);
			if (i < 0 || !mayVault(i)) continue;
			const Item& item = items[static_cast<std::size_t>(i)];
			if (!item.vaultTakes) { refused = "There is no room for " + Name(item) + ", and the vault can not take it: " + item.vaultNot + "."; continue; }
			int size = item.width * item.height;
			if (way.byNew) {
				const int next = wanted(body);
				size += next < 0 || items[static_cast<std::size_t>(next)].spot.where == Where::Body ? 0 : 100 * items[static_cast<std::size_t>(next)].width * items[static_cast<std::size_t>(next)].height;
			}
			if (size > bestSize) { best = i; bestSize = size; }
		}
		if (best < 0) return false;
		plan.toVault[items[static_cast<std::size_t>(best)].id] = Name(items[static_cast<std::size_t>(best)]);
		move(best, {Where::Vault, 0, 0, 0});
		return true;
	};
	// Nothing goes on, or all is done, and something is still red: a piece that is where it belongs goes off and at once on again. First one that is red and gives
	// strength or dexterity, then any red one, and when nothing worn has changed at all, or not since a charm came, any piece: then the game looks again too. Small ones first.
	std::string belt;   // red, and it can not be taken off now
	const auto  wake = [&] {
		const auto waits = late();
		const bool look  = std::find(waits.begin(), waits.end(), true) != waits.end();
		bool any = look;
		for (int body = BodyFirst; body <= BodyLast; ++body) any = any || red(body);
		if (!any) return false;
		int  best = 0, bestRank = 0;
		Spot spot;
		for (int body = BodyFirst; body <= BodyLast; ++body) {
			const int i = at(worn, body);
			if (i < 0 || i != wanted(body) || InactiveHand(body, now.weaponSet) || (!red(body) && stirred && !look)) continue;
			const Item& item = items[static_cast<std::size_t>(i)];
			Spot        to;
			if (item.broken || !Meets(item, now, sums(i))) continue;
			if (body == Belt && now.potionsInUpperRows) { if (red(body)) belt = "The belt is red: take the potions out of its upper rows first."; continue; }
			if (!cells.Room(now.grids, item.width, item.height, to)) { if (red(body) && full.empty()) full = Name(item); continue; }
			const int rank = (!red(body) && !at(waits, body) ? 200 : item.givesStrength > 0 || item.givesDexterity > 0 ? 0 : 100) + (body == Belt ? 50 : 0) + (item.charges ? 25 : 0) + item.width * item.height;
			if (best == 0 || rank < bestRank) { best = body; bestRank = rank; spot = to; }
		}
		if (best == 0) return false;
		const int i = at(worn, best);
		move(i, spot, true);
		move(i, {Where::Body, 0, best, 0}, true);
		return true;
	};
	const auto trust = [&] {   // the last way: no room for that, but worn gear has changed, so the game has looked at all of them again
		const auto waits = late();   // those too: whether the game looks when a charm comes is not known
		bool       any   = false;
		for (int body = BodyFirst; body <= BodyLast; ++body) {
			if (stirred && red(body)) { items[static_cast<std::size_t>(at(worn, body))].red = at(missed, body) = false; trusted.insert(at(worn, body)); any = true; }
			if (at(waits, body)) { at(missed, body) = false; any = true; }
		}
		return any;
	};
	if (way.beltFirst && at(worn, Belt) != wanted(Belt)) {
		charms.Hold(items, cells);
		if (at(worn, Belt) >= 0) (void)takeOff(Belt);
		(void)putOn(Belt);
		cells.HoldNothing();
		if (at(worn, Belt) != wanted(Belt)) {   // no room, or it needs the strength of something that comes later
			plan.problems.emplace_back("The belt cannot be the first.");
			plan.moves.clear();
			return;
		}
	}
	const auto  gear = [&] {   // all that can be done now; true = everything is where it belongs
		charms.Hold(items, cells);
		bool done = false;
		for (int guard = 0; guard < 200; ++guard) {
			done = true;
			for (int body = BodyFirst; body <= BodyLast; ++body) done = done && at(worn, body) == wanted(body);
			if (done || !(putOn() || takeOff() || wake() || trust())) break;
		}
		cells.HoldNothing();
		return done;
	};
	if (way.gearFirst) (void)gear();
	for (int guard = 0; guard < 1000; ++guard) {
		const std::size_t before = plan.moves.size();
		charms.Go(items, cells, plan.moves);
		const bool done = gear();
		refused.clear();
		if (plan.moves.size() != before || (!done && charms.Hurry(items, cells, plan.moves)) || charms.Untangle(items, cells, plan.moves)
			|| (!done && charms.GearAside(items, cells, plan.moves)) || (!done && !full.empty() && intoVault())) continue;
		if (std::exchange(waits, false) && !done && !full.empty()) continue;   // it waited for nothing
		const std::string charm = charms.Full(items);
		if (done && charm.empty()) {   // a charm can lie somewhere else at the end than in the first thought: is the gear still strong enough?
			(void)CheckWearable(now, build, want, charms.Now(items), plan);
			if (!plan.Ok()) break;
			// the vault made room: a red piece that had none then may have some now
			if (!plan.toVault.empty()) for (const int i : trusted) if (wanted(items[static_cast<std::size_t>(i)].spot.x) == i) items[static_cast<std::size_t>(i)].red = true;
			if (plan.points || !plan.moves.empty()) while (wake()) {}
			return;
		}
		// the vault takes no charms, but the cells that old gear got are cells for them
		plan.noRoom = done ? std::any_of(plan.moves.begin(), plan.moves.end(), [](const Move& m) { return !m.wake && m.from.where == Where::Body && m.to.where != Where::Vault; }) : !full.empty();
		plan.problems.push_back(done ? "There is no room for " + charm + ": make some in your stash." : !refused.empty() ? refused
			: !full.empty() ? "There is no room for " + full + ": make some in your inventory or stash." : !belt.empty() ? belt : "This gear cannot be put on in any order.");
		break;
	}
	if (plan.Ok()) plan.problems.emplace_back("No order was found for these moves.");
	plan.moves.clear();
	plan.toVault.clear();
}

// For the way back (Plan::stir): the smallest worn piece that can be taken off and put on again with what the character has without any other gear.
auto Stir(const State& now) -> Move {
	const Cells cells(now.grids, now.items);
	const Sums  own {now.points.strength + now.charmStrength, now.points.dexterity + now.charmDexterity};
	Move        best;
	int         bestSize = 0;
	for (const auto& item : now.items) {
		Spot to;
		if (item.spot.where != Where::Body || item.spot.x == Belt || InactiveHand(item.spot.x, now.weaponSet) || item.red || item.broken || item.charges || !Meets(item, now, own)) continue;
		if (const int size = item.width * item.height; (bestSize == 0 || size < bestSize) && cells.Room(now.grids, item.width, item.height, to)) { best = {item.id, item.spot, to, true}; bestSize = size; }
	}
	return best;
}

}  // namespace

auto KeyChanges(const SkillKeys& now, SkillKeys want, const std::set<std::uint32_t>& skills) -> std::vector<KeyChange> {
	const auto has   = [&](std::int32_t skill) { return skill <= 5 || skills.find(static_cast<std::uint32_t>(skill)) != skills.end(); };   // 0 to 5 = Attack, Kick, Throw ...
	SkillKeys  after = now;
	for (std::size_t i = 0; i < now.size(); ++i) {
		if (now[i].skill == KeyLeave || want[i].skill == KeyLeave || !has(want[i].skill)) continue;   // stays as it is
		if (want[i].skill < 0) want[i] = {KeyEmpty, false};
		const bool twice = std::any_of(want.begin(), want.begin() + static_cast<std::ptrdiff_t>(i), [&](const SkillKey& other) { return other.skill >= 0 && other.skill == want[i].skill; });
		after[i] = twice ? SkillKey {KeyEmpty, false} : want[i];   // in the build: the first one counts
	}
	const auto moved = [&](std::size_t i) { return after[i].skill >= 0 && !(after[i] == now[i]); };
	for (std::size_t i = 0; i < now.size(); ++i) if (moved(i))
		for (std::size_t k = 0; k < now.size(); ++k) if (k != i && !moved(k) && after[k].skill == after[i].skill) after[k] = {KeyEmpty, false};
	std::vector<KeyChange> out;
	for (const bool clear : {true, false}) for (std::size_t i = 0; i < now.size(); ++i)
		if ((after[i].skill == KeyEmpty) == clear && after[i].skill != KeyLeave && !(after[i].skill == now[i].skill && (clear || after[i].left == now[i].left))) out.push_back({static_cast<int>(i), after[i]});
	return out;
}

void KeyWait::Arrived(int key) {
	std::erase_if(keys, [&](const KeyChange& change) { return change.key == key; });
}
auto KeyWait::Late(std::uint64_t now) -> bool {
	if (keys.empty() || now - since <= Patience) return false;
	keys.clear();
	return true;
}
void KeyWait::Over(SkillKeys& now) const { for (const auto& [key, to] : keys) now[static_cast<std::size_t>(key)] = to; }

auto Plan::Same(const Plan& other) const -> bool {
	return Ok() == other.Ok() && moves == other.moves && points == other.points && before == other.before && after == other.after && token == other.token && tokenItem == other.tokenItem
		&& freeStatsAfter == other.freeStatsAfter && freeSkillsAfter == other.freeSkillsAfter && hands == other.hands && left == other.left && right == other.right && keys == other.keys && keysNow == other.keysNow && keysWant == other.keysWant;
}

auto MakePlan(const State& given, const Build& build, bool full) -> Plan {
	State now = given;   // the build knows the names of its items, the game tells only those of worn ones
	Plan  plan;
	plan.problems = now.stops;
	if (build.classId != now.classId) {
		plan.problems.emplace_back("This build belongs to another class.");
		return plan;
	}
	PlanPoints(now, build, plan);
	// 0 to 5 = Attack, Kick, Throw ...: everybody has them. Every other skill only when it has a point then
	const auto learned = [&](std::int32_t skill) { return skill >= 0 && (skill <= 5 || plan.after.skills.find(static_cast<std::uint32_t>(skill)) != plan.after.skills.end()); };
	if (learned(build.left)) plan.left = build.left;
	if (learned(build.right)) plan.right = build.right;
	plan.hands = (plan.left >= 0 && plan.left != now.left) || (plan.right >= 0 && plan.right != now.right);

	std::array<int, BodyLast + 1> want;
	want.fill(-1);
	std::vector<bool> taken(now.items.size(), false);
	std::string       weak;   // a broken piece whose strength others may need
	// first the ones that are in their place already, so two alike never change places for nothing
	std::vector<const SavedItem*> later;
	for (const auto& saved : build.gear) {
		const int i = Find(now.items, saved.key, saved.body, taken);
		if (i >= 0 && now.items[static_cast<std::size_t>(i)].spot == Spot {Where::Body, 0, saved.body, 0}) {
			want[static_cast<std::size_t>(saved.body)] = i;
			taken[static_cast<std::size_t>(i)] = true;
		} else later.push_back(&saved);
	}
	for (const auto* saved : later) {
		const int i = Find(now.items, saved->key, saved->body, taken);
		if (i < 0) {
			++plan.missing;   // no reason to stop: like in Diablo III its place stays empty
			continue;
		}
		want[static_cast<std::size_t>(saved->body)] = i;
		taken[static_cast<std::size_t>(i)] = true;
		if (now.items[static_cast<std::size_t>(i)].name.empty()) now.items[static_cast<std::size_t>(i)].name = saved->name;
		if (!now.items[static_cast<std::size_t>(i)].identified) plan.problems.push_back(saved->name + " is not identified.");
		if (now.items[static_cast<std::size_t>(i)].broken) plan.problems.push_back(Name(now.items[static_cast<std::size_t>(i)]) + " is broken: repair it first.");
	}
	for (std::size_t i = 0; i < now.items.size(); ++i) {   // one that is worn where it belongs may stay, but it gives nothing
		Item& item = now.items[i];
		if (!item.broken || (item.givesStrength == 0 && item.givesDexterity == 0)) continue;
		item.givesStrength = item.givesDexterity = 0;
		if (taken[i] && item.spot.where == Where::Body && want[static_cast<std::size_t>(item.spot.x)] == static_cast<int>(i)) weak = Name(item) + " is broken: repair it first.";
	}
	const auto found = want;   // for the window: which item belongs to which saved piece
	// the same two rings the other way round are the same build
	const auto wornAt = [&](int i) { return i >= 0 && now.items[static_cast<std::size_t>(i)].spot.where == Where::Body ? now.items[static_cast<std::size_t>(i)].spot.x : 0; };
	if (wornAt(want[6]) == 7 || wornAt(want[7]) == 6) std::swap(want[6], want[7]);

	for (const auto& saved : build.gear) {
		const int i = found[static_cast<std::size_t>(saved.body)];
		plan.gear.push_back({saved.body, saved.name, i, wornAt(i) > 0 && want[static_cast<std::size_t>(wornAt(i))] == i});
	}
	std::sort(plan.gear.begin(), plan.gear.end(), [](const Found& a, const Found& b) { return a.body < b.body; });

	// A large stash has thousands of items, and many orders are tried on the game's own thread. Most of them only take their cells: "few" is without those
	State             few;
	std::vector<Item> rest;
	std::vector<int>  number;   // of each item of few: which one it is
	{
		const auto all = std::exchange(now.items, {});
		few = now;
		for (std::size_t i = 0; i < all.size(); ++i) {
			const Item& item = all[i];
			const bool  only = (item.spot.where == Where::Personal || item.spot.where == Where::Shared) && !item.charm && item.carry == 0 && !taken[i];
			if (!only) number.push_back(static_cast<int>(i));
			(only ? rest : few.items).push_back(item);
		}
		now.items = all;
	}
	auto fewWant = want;
	for (auto& i : fewWant) if (i >= 0) i = static_cast<int>(std::lower_bound(number.begin(), number.end(), i) - number.begin());
	CharmMover charms(few, build, fewWant, rest);
	const std::size_t before = plan.problems.size();
	const bool weapons = CheckWearable(few, build, fewWant, charms.AtTheEnd(), plan);   // then nobody has to go to the smith for it
	if (plan.problems.size() > before && !weak.empty() && !weapons) plan.problems.insert(plan.problems.begin() + static_cast<std::ptrdiff_t>(before), weak);
	int belt = -1;   // the one worn now
	for (std::size_t i = 0; i < now.items.size(); ++i) if (now.items[i].spot == Spot {Where::Body, 0, Belt, 0}) belt = static_cast<int>(i);
	if (now.potionsInUpperRows && belt != want[Belt]) plan.problems.emplace_back("The belt changes: take the potions out of its upper rows first.");
	if (plan.Ok()) {
		// the first order that works. When a charm finds no place that way, another order may be better. The vault only when none of them works without it
		std::optional<Plan> best;
		Plan                no;             // why not, as the plain order has it
		bool                room = full;    // is it only the room for old gear?
		int                 tries = 0, lifts = 0;
		// The plan is made on the game's own thread, so the look for less in the vault ends some time. Numbers and no clock: the same character always gets the same plan
		constexpr int       MostTries = 40, MostLifts = 150;
		std::vector<std::set<int>> open;   // pieces that stay out of the vault, still to be tried
		const auto tired  = [&] { return tries >= MostTries || lifts >= MostLifts; };
		const auto search = [&](const Way& given, std::size_t enough) {
			for (const auto& [beltFirst, gearFirst] : {std::pair {true, false}, std::pair {true, true}, std::pair {false, false}, std::pair {false, true}}) {
				if ((beltFirst && belt == want[Belt]) || (gearFirst && (!charms.Any() || (given.gearWaits && !given.vault))) || (given.vault && best && tired())) continue;
				Way  way = given;
				Plan one = plan;
				way.beltFirst = beltFirst;
				way.gearFirst = gearFirst;
				OrderMoves(few, build, fewWant, charms, way, one);
				if (one.Ok()) charms.Result(few, one);
				++tries;
				lifts += charms.Lifts();
				room = room || one.noRoom;
				if (!one.Ok()) { if (!beltFirst && !gearFirst && !way.gearWaits && way.keep.empty()) no = std::move(one); continue; }
				for (std::size_t i = 0; i < few.items.size(); ++i) if (one.toVault.count(few.items[i].id) != 0) {   // without this one it may go too, with another one or with less
					auto keep = way.keep;
					keep.insert(static_cast<int>(i));
					if (std::find(open.begin(), open.end(), keep) == open.end()) open.push_back(std::move(keep));
				}
				if (!best || one.toVault.size() < best->toVault.size() || (one.toVault.size() == best->toVault.size() && one.charms.noRoom < best->charms.noRoom)) best = std::move(one);
				if (best->charms.noRoom == 0 && best->toVault.size() <= enough) return true;
			}
			return false;
		};
		if (!full) (void)search({}, 0);
		if (!full && !best && room && charms.Any()) (void)search({false, false, true}, 0);
		if (!best && now.vault && room) {
			// The biggest piece first; then every other choice, as long as less in the vault could do it
			open.emplace_back();
			tries = lifts = 0;
			for (std::size_t next = 0; next < open.size(); ++next) for (const bool byNew : {false, true}) for (const bool waits : {false, true}) {
				if ((waits && !charms.Any()) || (best && best->toVault.empty()) || ((next > 0 || byNew) && tired())) continue;
				(void)search({false, false, waits, true, byNew, open[next]}, best ? best->toVault.size() - 1 : 0);
			}
		}
		no.noRoom = room;
		plan      = best ? std::move(*best) : std::move(no);
	}
	if (!plan.Ok()) plan.moves.clear();
	else if (!plan.toVault.empty() || (plan.points && !plan.moves.empty() && std::any_of(now.items.begin(), now.items.end(), [](const Item& item) { return item.red; }))) plan.stir = Stir(now);
	charms.Result(few, plan);
	for (auto& one : plan.charms.found) if (one.index >= 0) one.index = number[static_cast<std::size_t>(one.index)];
	for (auto& one : plan.charms.out) one = number[static_cast<std::size_t>(one)];
	for (const auto& item : now.items) if (!item.name.empty()) plan.names[item.id] = item.name;
	for (std::size_t i = 0; i < plan.charms.found.size(); ++i)
		if (const int item = plan.charms.found[i].index; item >= 0 && !build.charms.list[i].item.name.empty()) plan.names.try_emplace(now.items[static_cast<std::size_t>(item)].id, build.charms.list[i].item.name);
	plan.keysNow  = KeysAfterGear(now, plan);
	plan.keysWant = build.keys;
	auto skills   = now.gearSkills;   // exact when nothing else changes
	for (const auto& [skill, rank] : plan.after.skills) skills.insert(skill);
	plan.keys = KeyChanges(plan.keysNow, plan.keysWant, skills);
	return plan;
}

// ---- carrying it out ------------------------------------------------------------------------------------------------------------------------

namespace {

auto HasPoints(Hands& hands, const Points& points, std::int32_t freeStats, std::int32_t freeSkills) -> bool {
	Points       now;
	std::int32_t stats = 0, skills = 0;
	return hands.ReadPoints(now, stats, skills) && now == points && stats == freeStats && skills == freeSkills;
}

// From what is there to "to": first down, then up, in rounds, because a skill can need another one first.
auto SetPoints(Hands& hands, const Points& to, std::int32_t freeStats, std::int32_t freeSkills, bool check) -> bool {
	Points       now;
	std::int32_t a = 0, b = 0;
	if (!hands.ReadPoints(now, a, b) || !hands.SetStats(to, freeStats)) return false;
	for (const auto& [skill, rank] : now.skills) {
		const auto it   = to.skills.find(skill);
		const auto goal = it != to.skills.end() ? it->second : 0;
		if (rank > goal && !hands.ChangeSkill(skill, goal - rank, false)) return false;
	}
	std::map<std::uint32_t, std::int32_t> open;
	for (const auto& [skill, rank] : to.skills) {
		const auto it   = now.skills.find(skill);
		const auto have = it != now.skills.end() ? it->second : 0;
		if (rank > have) open[skill] = rank - have;
	}
	while (!open.empty()) {
		const std::size_t before = open.size();
		for (auto it = open.begin(); it != open.end();) it = hands.ChangeSkill(it->first, it->second, check) ? open.erase(it) : std::next(it);
		if (open.size() == before) return false;
	}
	return HasPoints(hands, to, freeStats, freeSkills);
}

auto List(const std::vector<std::string>& names, std::size_t most = 150) -> std::string {   // one chat line at the most
	std::string text;
	for (std::size_t i = 0; i < names.size(); ++i) {
		if (i > 0 && text.size() + names[i].size() > most) { text += " and " + std::to_string(names.size() - i) + " more"; break; }
		text += (i == 0 ? "" : ", ") + names[i];
	}
	return text;
}
auto OutOfVault(std::size_t n) -> std::string { return std::string("You can take ") + (n == 1 ? "it" : "them") + " out there after you left the game and came back with this character."; }
auto Count(std::size_t n, const char* one, const char* more) -> std::string { return std::to_string(n) + " " + (n == 1 ? one : more); }

// The one way anything is moved or paid, there and back, whatever kind of place it is: a step, then a look at ALL items of the character. What the step
// answered does not count, only what is there. As soon as one item is missing (or there is one more) nothing is moved any more, by any call.
class Mover {
public:
	enum class Took {
		Yes,       // done, everything is where it should be
		Refused,   // nothing has moved, and that was for sure before anything started: another way may be tried
		Failed,    // nothing has moved, but the game may have been in the middle of it: do not go on, only back
		Half,      // nothing is missing, but something is not where it should be
		Lost       // an item is missing, or the items cannot be read: no further step
	};
	Mover(Hands& hands, const Plan& plan) : hands_(hands), plan_(plan) {}

	auto Start() -> bool {   // false = not read, or not as planned: nothing may begin
		if (!Read(now_, tokens_) || !twice_.empty()) return false;
		before_       = now_;
		tokensBefore_ = tokens_;
		std::set<std::uint64_t> seen;
		for (const auto& move : plan_.moves) {
			const auto it = now_.find(move.item);
			if (it == now_.end() || !it->second.placed || (seen.insert(move.item).second && !(it->second.spot == move.from))) return false;
		}
		return plan_.token != Token::Loose || now_.count(plan_.tokenItem) == 1;
	}

	auto Step(const std::vector<Move>& moves, Token token = Token::None) -> Took {
		if (stopped_) return Took::Lost;
		const bool in = Vaults(moves, &Move::to), back = Vaults(moves, &Move::from);
		step_ = in || back ? moves.front().item : 0;
		if ((in || back) && (moves.size() != 1 || token != Token::None)) return Took::Refused;   // the vault takes one piece by itself
		if (const auto held = Held(); !held.empty() && !back) {
			hands_.Note(held + " is on the cursor: nothing else is moved before it is worn again");
			return Took::Refused;
		}
		Answer answer = Answer::Refused;
		if (in) {
			const Spot at = At(moves[0].item);
			if (at.where != Where::Body) { hands_.Note("only a worn piece may go into the vault, never a charm"); return Took::Refused; }
			if (at.x == Belt && std::any_of(now_.begin(), now_.end(), [](const auto& one) { return one.second.upper; })) {
				hands_.Note("the belt has potions in its upper rows: never into the vault");
				return Took::Refused;
			}
			answer = hands_.ToVault(moves[0].item);
			if (answer != Answer::Refused) vault_.insert(moves[0].item);
			vaulted_.insert(moves[0].item);
		} else if (back) {
			const auto came = hands_.FromVault(moves[0].item);
			answer = came == Return::Worn ? Answer::Done : Answer::Refused;
			if (came == Return::Never) never_.insert(moves[0].item);
			if (came == Return::Unwhole) unwhole_.push_back(moves[0].item);
			if (answer == Answer::Done) vault_.erase(moves[0].item);
		} else {
			auto real = moves;   // a piece that came out of the vault has another number now
			for (auto& move : real) for (const auto& [number, old] : again_) if (old == move.item) move.item = number;
			answer = hands_.MoveAll(real, token, token == Token::Loose ? plan_.tokenItem : 0);
		}
		const bool   paid   = Paid();
		auto         moved  = Check();
		if (!unwhole_.empty()) stopped_ = true;                    // a rune is missing, so it is as with a missing item
		if (token != Token::None && answer == Answer::Done && !Paid()) {   // a "yes" counts for the token: its number may be new only a moment later
			hands_.Note("the token is paid, but it is still counted");
			paid_ = true;
		}
		if (stopped_) return Took::Lost;
		for (const auto& move : moves) {   // the way back goes from where a thing really is
			const auto it = moved.find(move.item);
			if (it != moved.end() && it->second.from.where != Where::Vault && !(in && answer != Answer::Refused)) done_.push_back(it->second);
		}
		if (in && answer != Answer::Refused) done_.push_back(moves[0]);   // the vault has a note of it, wherever it is: only the vault can take that back
		if (in && answer == Answer::NotSure) return Took::Failed;
		const bool all  = std::all_of(moves.begin(), moves.end(), [&](const Move& move) { return At(move.item) == move.to; });
		const bool none = moved.empty() && Paid() == paid;
		for (const auto& move : moves) moved.erase(move.item);
		if (token == Token::Loose) moved.erase(plan_.tokenItem);
		if (all && moved.empty() && (token == Token::None || Paid())) return Took::Yes;
		if (none) return answer == Answer::Refused ? Took::Refused : Took::Failed;
		return Took::Half;
	}

	// Puts back what was moved, last one first and one at a time; a piece that cannot go back yet is tried again after the others. What is left then waits
	// for the next call.
	void Back() {
		auto todo = std::exchange(done_, {});
		std::reverse(todo.begin(), todo.end());
		std::size_t tries = 5 * todo.size() + 40;   // each has its look, and with many charms the rounds would never end
		for (int idle = 0, failed = 0; !todo.empty() && idle < 3;) {   // three rounds without any progress = give up
			const std::size_t before = todo.size();
			std::set<std::uint64_t> waiting;   // an item that moved twice goes back in its own order
			for (auto it = todo.begin(); it != todo.end();) {
				const bool back = it->to.where == Where::Vault;
				const bool may  = waiting.count(it->item) == 0 && it->to.where != Where::Else;
				if (may && tries-- == 0) { done_.clear(); return; }
				const auto took = may ? Step({{it->item, it->to, it->from}}) : Took::Refused;
				if (took == Took::Yes) { it = todo.erase(it); continue; }
				if (back && never_.count(it->item) != 0 && (took == Took::Refused || took == Took::Failed)) { it = todo.erase(it); continue; }   // it stays in the vault. The others still go back
				// Made again, but it can not be put on now (too little strength at this moment), so it is on the cursor. It is asked again, and nothing else moves before that
				const bool held = back && !stopped_ && !Held().empty();
				if (!held && (took == Took::Lost || took == Took::Half || (took == Took::Failed && ++failed == 3))) { done_.clear(); return; }
				waiting.insert(it->item);
				++it;
			}
			idle = todo.size() == before ? idle + 1 : 0;
		}
		std::reverse(todo.begin(), todo.end());
		done_ = std::move(todo);
	}

	auto NeedsBuild() const -> bool {   // something that was worn has moved, and it may only be light enough with the points of the build
		const bool more = plan_.after.strength >= plan_.before.strength && plan_.after.dexterity >= plan_.before.dexterity;   // the other weapon set shows no red. With less of one of them old gear could turn red
		return std::any_of(done_.begin(), done_.end(), [&](const Move& move) { const Seen& was = before_.at(move.item); return was.red || (more && was.spot.where == Where::Body); });
	}
	auto IsAt(std::uint64_t item, const Spot& spot) const -> bool { return now_.count(item) == 1 && now_.at(item).spot == spot; }
	auto OtherReds() const -> bool {   // not the same pieces are red as before the first step
		return std::any_of(before_.begin(), before_.end(), [&](const auto& one) { return now_.count(one.first) == 1 && now_.at(one.first).red != one.second.red; });
	}
	auto NewReds() const -> std::vector<std::string> {   // red now and not before the first step
		std::vector<std::uint64_t> ids;
		for (const auto& [id, item] : now_) if (item.red && before_.count(id) == 1 && !before_.at(id).red) ids.push_back(id);
		return Names(ids, false);
	}
	auto UsedVault() const -> bool { return !vaulted_.empty(); }
	auto Red() const -> std::vector<std::string> {   // worn, in use, and marked by the game: at the last look
		std::vector<std::uint64_t> ids;
		for (const auto& [id, item] : now_) if (item.red) ids.push_back(id);
		return Names(ids, false);
	}

	auto Same() -> bool {   // looks again: is everything still where the last step left it?
		const bool still = !stopped_ && Check().empty();
		return still && !stopped_;
	}
	auto Home() -> bool {   // looks again: is everything as it was before the first step?
		(void)Same();
		return !stopped_ && vault_.empty() && Away().empty() && !Paid() && (plan_.token == Token::None || tokens_ == tokensBefore_);
	}
	auto Stopped() const -> bool { return stopped_; }
	auto Missing() const -> bool { return !lost_.empty() || !unwhole_.empty(); }
	auto InVault() const -> const std::set<std::uint64_t>& { return vault_; }
	auto Paid() const -> bool {   // one token less than before
		if (paid_) return true;
		if (tokens_ < 0 || tokensBefore_ < 0) return plan_.token == Token::Loose && now_.count(plan_.tokenItem) == 0;
		return plan_.token == Token::Materials ? tokens_ < tokensBefore_ : plan_.token == Token::Loose && now_.count(plan_.tokenItem) == 0 && tokens_ == tokensBefore_;
	}
	auto Lines() const -> std::vector<std::string> {   // what is wrong, for the chat
		std::vector<std::string> out;
		if (!lost_.empty()) out.push_back("CAREFUL: " + Count(lost_.size(), "item is", "items are") + " missing after a step of Equip: " + List(Names(lost_, true)) + ".");
		if (!unwhole_.empty()) out.push_back("CAREFUL: " + List(Names(unwhole_, true)) + " came back out of the vault without all that was in its sockets.");
		if (!extra_.empty()) out.push_back("CAREFUL: " + Count(extra_.size(), "item is", "items are") + " there that were not there before: " + List(extra_) + ".");
		if (blind_) out.emplace_back("CAREFUL: your items could not be read after a step of Equip. Look yourself if everything is there.");
		if (!vault_.empty()) {
			const auto names = List(Names({vault_.begin(), vault_.end()}, false));
			out.push_back(!stopped_ ? "In the vault, not lost: " + names + ". " + OutOfVault(vault_.size())
				: names + (vault_.size() == 1 ? " is" : " are") + " in the vault. When you put the old character back, you have " + (vault_.size() == 1 ? "it" : "them") + " again.");
		}
		std::vector<std::pair<std::string, std::vector<std::uint64_t>>> places;
		for (const auto id : Away()) {
			const Spot& spot  = now_.at(id).spot;
			const auto  place = spot.where == Where::Body ? std::string("Worn now") : spot.where == Where::Else ? std::string("Not in its place") : "Now in: " + PlaceName(spot);
			auto        at    = std::find_if(places.begin(), places.end(), [&](const auto& p) { return p.first == place; });
			if (at == places.end()) at = places.insert(places.end(), {place, {}});
			at->second.push_back(id);
		}
		if (!blind_) for (const auto& [place, ids] : places) out.push_back(place + ": " + List(Names(ids, false)) + ".");
		if (plan_.token == Token::Loose && now_.count(plan_.tokenItem) == 0 && !Paid() && !blind_) out.emplace_back("Your Token of Absolution is in the Materials tab now.");
		return out;
	}
	auto Short() const -> std::string {   // the same for the window
		return !lost_.empty() ? "CAREFUL, missing: " + List(Names(lost_, false), 45) + "." : !unwhole_.empty() ? "CAREFUL, empty sockets: " + List(Names(unwhole_, false), 40) + "." : !extra_.empty() ? "CAREFUL, there are more items than before." : "CAREFUL, your items could not be read.";
	}

private:
	class Items {   // by id, in one piece of memory: made anew after every step, and with many charms that is often
	public:
		using List = std::vector<std::pair<std::uint64_t, Seen>>;
		void Take(const std::vector<Seen>& items, std::vector<Seen>& twice) {   // twice = one item in two places
			list_.clear();
			list_.reserve(items.size());
			for (const auto& one : items) list_.emplace_back(one.id, one);
			std::stable_sort(list_.begin(), list_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			twice.clear();
			for (std::size_t i = 1; i < list_.size(); ++i) if (list_[i].first == list_[i - 1].first) twice.push_back(list_[i].second);
			if (!twice.empty()) list_.erase(std::unique(list_.begin(), list_.end(), [](const auto& a, const auto& b) { return a.first == b.first; }), list_.end());
		}
		auto begin() const -> List::const_iterator { return list_.begin(); }
		auto end() const -> List::const_iterator { return list_.end(); }
		auto find(std::uint64_t id) const -> List::const_iterator {
			const auto it = std::lower_bound(list_.begin(), list_.end(), id, [](const auto& a, std::uint64_t b) { return a.first < b; });
			return it != list_.end() && it->first == id ? it : list_.end();
		}
		auto count(std::uint64_t id) const -> std::size_t { return find(id) != end() ? 1 : 0; }
		auto at(std::uint64_t id) const -> const Seen& { return find(id)->second; }   // only for one that is there
		void Rename(std::uint64_t from, std::uint64_t to) {                            // from is there, to is not
			for (auto& [id, item] : list_) if (id == from) { id = to; item.id = to; }
			std::sort(list_.begin(), list_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		}
	private:
		List list_;
	};
	auto Read(Items& items, int& tokens) -> bool {
		for (int i = 0; i < 2; ++i) {
			std::vector<Seen> list;
			if (!hands_.Look(list, tokens)) continue;
			// The vault destroyed it, the list just does not know that yet. Also one that it made and destroyed again: that one has a number nobody has seen before
			std::erase_if(list, [&](const Seen& one) {
				return !one.placed && (vaulted_.count(one.id) != 0 || (before_.count(one.id) == 0 && std::any_of(vaulted_.begin(), vaulted_.end(), [&](std::uint64_t id) { return before_.at(id).code == one.code && before_.at(id).seed == one.seed; })));
			});
			for (auto& one : list) if (const auto it = again_.find(one.id); it != again_.end()) one.id = it->second;
			items.Take(list, twice_);
			return true;
		}
		return false;
	}
	// What is somewhere else than at the last look, from where to where. Every item from before the first step has to be there; if not, that was the last step.
	auto Check() -> std::map<std::uint64_t, Move> {
		Items items;
		int   tokens = 0;
		std::map<std::uint64_t, Move> moved;
		if (stopped_) return moved;
		if (!Read(items, tokens)) { blind_ = stopped_ = true; hands_.Note("the items could not be read after a step"); return moved; }
		if (vaulted_.count(step_) != 0) Known(step_, items);      // the piece of this step first: two runewords on the same base look alike here
		for (const auto id : vaulted_) Known(id, items);
		for (const auto& [id, old] : before_) {
			const auto it = items.find(id);
			if (it == items.end() && vault_.count(id) != 0) continue;
			// the seed: another item could have got the number of one that is gone
			if (it != items.end() && (it->second.placed || !old.placed) && it->second.code == old.code && (it->second.seed == old.seed || it->second.seed == 0 || old.seed == 0)) continue;
			if (id == plan_.tokenItem && plan_.token == Token::Loose && it == items.end() && tokens >= tokensBefore_ && tokensBefore_ >= 0) continue;   // used up, or in the Materials tab
			lost_.push_back(id);
			hands_.Note("MISSING: " + Names({id}, true).front() + ", item " + std::to_string(id) + ", code " + std::to_string(old.code) + ", seed " + std::to_string(old.seed) + ", was " + PlaceName(old.spot)
				+ (it == items.end() ? ": not in the list any more" : !it->second.placed ? ": still in the list, but in no place" : ": its number belongs to another item now"));
		}
		for (const auto& [id, item] : items) if (before_.count(id) == 0) {
			extra_.push_back(CodeText(item.code));
			hands_.Note("ONE MORE: item " + std::to_string(id) + ", code " + std::to_string(item.code) + ", seed " + std::to_string(item.seed) + ", " + PlaceName(item.spot));
		}
		for (const auto& item : twice_) {
			extra_.push_back(before_.count(item.id) == 1 ? Names({item.id}, false).front() : CodeText(item.code));
			hands_.Note("TWICE: item " + std::to_string(item.id) + ", code " + std::to_string(item.code) + ", " + PlaceName(items.at(item.id).spot) + " and " + PlaceName(item.spot));
		}
		stopped_ = !lost_.empty() || !extra_.empty();
		for (const auto& [id, item] : items) {
			const auto it = now_.find(id);
			if (it != now_.end() ? !(it->second.spot == item.spot) : vault_.count(id) != 0) moved[id] = {id, it != now_.end() ? it->second.spot : Spot {Where::Vault, 0, 0, 0}, item.spot};
		}
		std::erase_if(vault_, [&](std::uint64_t id) { return items.count(id) != 0; });   // what is there is not in the vault
		now_    = std::move(items);
		tokens_ = tokens;
		return moved;
	}
	// A piece the vault had in its hands: made again it has another number for the game, so it is known by its code and its seed (a runeword has none: 0).
	void Known(std::uint64_t id, Items& items) {
		const auto& old = before_.at(id);
		if (items.count(id) != 0) return;
		std::vector<std::uint64_t> like;
		for (const auto& [number, item] : items) if (before_.count(number) == 0 && item.placed && item.code == old.code && item.seed == old.seed) like.push_back(number);
		if (like.size() != 1) return;   // two of them: that is one more
		items.Rename(like[0], id);
		again_[like[0]] = id;
		hands_.Note("item " + std::to_string(id) + " came out of the vault, its number is " + std::to_string(like[0]) + " now");
	}
	auto Held() const -> std::string {   // the piece out of the vault that hangs on the cursor, "" = none
		for (const auto id : vaulted_) if (const auto it = now_.find(id); it != now_.end() && it->second.placed && it->second.spot.where == Where::Else) return Names({id}, false).front();
		return "";
	}
	auto At(std::uint64_t id) const -> Spot {
		if (const auto it = now_.find(id); it != now_.end()) return it->second.spot;
		return {vault_.count(id) != 0 ? Where::Vault : Where::Else, 0, 0, 0};
	}
	static auto Vaults(const std::vector<Move>& moves, Spot Move::* side) -> bool { return std::any_of(moves.begin(), moves.end(), [&](const Move& move) { return (move.*side).where == Where::Vault; }); }
	auto Away() const -> std::vector<std::uint64_t> {   // is there, but not where it was before the first step
		std::vector<std::uint64_t> out;
		for (const auto& [id, old] : before_) if (const auto it = now_.find(id); it != now_.end() && it->second.placed && !(it->second.spot == old.spot)) out.push_back(id);
		return out;
	}
	static auto CodeText(std::uint32_t code) -> std::string {
		std::string text;
		for (int i = 0; i < 4; ++i) if (const char c = static_cast<char>((code >> (8 * i)) & 0xFF); c > ' ' && c < 127) text.push_back(c);
		return "an item (" + text + ")";
	}
	auto Names(const std::vector<std::uint64_t>& ids, bool slots) const -> std::vector<std::string> {
		std::vector<std::string> out;
		for (const auto id : ids) {
			const auto& old  = before_.at(id);
			const auto  it   = plan_.names.find(id);
			const bool  worn = slots && old.spot.where == Where::Body;
			out.push_back((id == plan_.tokenItem && plan_.token == Token::Loose ? std::string("Token of Absolution") : it != plan_.names.end() ? it->second : CodeText(old.code)) + (worn ? std::string(" (") + SlotName(old.spot.x) + ")" : ""));
		}
		return out;
	}

	Hands&      hands_;
	const Plan& plan_;
	Items       before_, now_;
	int         tokensBefore_ = 0, tokens_ = 0;
	std::vector<Move>          done_;                              // what has moved, in this order
	std::set<std::uint64_t>    vaulted_, vault_;                    // the vault had it in its hands; it is in there (or nobody can say, and the next start of the character finds out)
	std::uint64_t              step_ = 0;                          // the piece that goes in or comes back in this step
	std::map<std::uint64_t, std::uint64_t> again_;                // came out of it: the number in the game now -> the one from before
	std::vector<std::uint64_t> lost_, unwhole_;                    // unwhole_: back out of the vault without all that was in its sockets
	std::set<std::uint64_t>    never_;                             // the vault said no for good
	std::vector<std::string>   extra_;
	std::vector<Seen>          twice_;                             // in the last look
	bool                       paid_ = false, stopped_ = false, blind_ = false;   // stopped_ = no further step
};

// One body place after the other: what comes off and what goes on there are one step. A step that fails for good can cost what it holds (all six worn
// pieces of a step with six, seen in the game), so it holds one worn piece only; what was done before can be taken back. Into the vault is a step of its own.
auto Steps(const std::vector<Move>& moves) -> std::vector<std::vector<Move>> {
	std::vector<std::vector<Move>> out;
	for (std::size_t i = 0; i < moves.size(); ++i) {
		out.push_back({moves[i]});
		if (i + 1 < moves.size() && moves[i].to.where != Where::Vault && moves[i].from.where == Where::Body && moves[i + 1].to == moves[i].from && moves[i + 1].item != moves[i].item) out.back().push_back(moves[++i]);
	}
	return out;
}

}  // namespace

auto PieceName(const Plan& plan, std::uint64_t item) -> std::string {
	const auto it = plan.names.find(item);
	return it == plan.names.end() || it->second.empty() ? "a piece" : it->second.size() > 24 ? it->second.substr(0, 22) + ".." : it->second;
}

auto Run(const Plan& plan, Hands& hands) -> Outcome {
	if (!plan.Ok()) return {End::Nothing, "Nothing changed: " + plan.problems.front()};
	if (plan.Nothing()) return {End::Nothing, plan.missing > 0 || plan.charms.Warns() ? "Nothing changed: there is nothing to put on." : "You already wear this build."};
	Mover mover(hands, plan);
	if (!mover.Start()) return {End::Nothing, "Nothing changed: your items could not be read, or something has moved."};
	const auto pointsBack = [&] {
		if (!plan.points) return true;
		bool same = HasPoints(hands, plan.before, plan.freeStatsBefore, plan.freeSkillsBefore);
		for (int i = 0; i < 3 && !same; ++i) same = SetPoints(hands, plan.before, plan.freeStatsBefore, plan.freeSkillsBefore, false);
		if (same) hands.HandsOnSkills(-1, -1);
		return same;
	};
	// Something went wrong. "As before" is only said after a last look at everything.
	enum class Pts { Back, Bad, Build };   // as before, neither nor, as in the build
	bool stirred = false;
	const auto wrong = [&](const std::string& what, Pts points) -> Outcome {
		const bool        home  = mover.Home();
		const std::string token = mover.Paid() ? "1 Token of Absolution was used." : "No token was used.";
		if (home && points == Pts::Back) {
			Outcome out {End::Undone, what + " Everything is as before. No token was used."};
			// a piece that came back out of the vault is worn again whether it is too heavy now or not
			if (const auto red = mover.NewReds(); mover.UsedVault() && !red.empty()) out.lines = {out.text, "Red now: " + List(red) + ". Put on by hand first what gives more strength or dexterity."};
			else if (mover.UsedVault() && !stirred) out.lines = {out.text, "Are your stats lower than before? Take a worn piece off and put it on again."};   // it can be worn, not red, and not counted yet
			return out;
		}
		Outcome out {End::Broken};
		out.lost  = mover.Stopped();
		out.vault.assign(mover.InVault().begin(), mover.InVault().end());
		out.lines = mover.Lines();
		const std::string pointsText = !plan.points ? "" : points == Pts::Back ? " Your points are as before." : points == Pts::Build ? " Your points are those of the build." : " Your points are not as before.";
		if (out.lost) {
			out.text = mover.Short() + " Equip stopped. Read the chat.";
			out.lines.push_back("Equip stopped at once. " + token + pointsText);
			out.lines.emplace_back(std::string(mover.Missing() ? "To get everything back:" : "If something is wrong:") + " Save and Exit. Then put back your character and your shared stash from the start of this game,");
			out.lines.emplace_back("the newest copy of both in Saved Games, Diablo II Resurrected, D2RLoader Backups. Do not play on before that.");
		} else {
			out.text = what + " Not everything is as before. " + token + " Read the chat.";
			out.lines.insert(out.lines.begin(), what + " Not everything went back. " + token + pointsText + " Nothing is lost. Look before you go on.");
		}
		return out;
	};
	if (plan.points) {
		hands.HandsOffSkills();
		if (!SetPoints(hands, plan.after, plan.freeStatsAfter, plan.freeSkillsAfter, true)) return wrong("The points could not be set.", pointsBack() ? Pts::Back : Pts::Bad);
	}
	using Took = Mover::Took;
	auto took  = Took::Yes;
	std::uint64_t no = 0;   // the piece the game did not let her wear
	const auto steps = Steps(plan.moves);
	int        slept = 0;
	for (std::size_t i = 0; i < steps.size(); ++i) {
		const auto& step = steps[i];
		if (step.front().wake && step.front().from.where == Where::Body && mover.Red().empty()) { ++i; ++slept; continue; }   // off and on, for nothing: nobody is red any more
		took = mover.Step(step);
		if (took == Took::Refused && step.size() > 1) {   // the game plans both hands with what is worn now: a bow for a sword and a shield is refused as one step
			hands.Note("not taken as one step, going piece by piece");
			for (const auto& move : step) if ((took = mover.Step({move})) != Took::Yes) { if (move.to.where == Where::Body) no = move.item; break; }
		} else if (step.size() == 1 && step[0].to.where == Where::Body) no = step[0].item;
		if (took != Took::Yes) break;
		no = 0;
	}
	// The token comes last and alone: it is only used up when everything else is done and looked at.
	if (took == Took::Yes && plan.token != Token::None) took = mover.Step({}, plan.token);
	if (took != Took::Yes) {
		if (mover.Paid()) return wrong("The game refused a step.", Pts::Build);   // it is paid: what it was paid for stays
		const std::string why = took == Took::Refused && no != 0 ? hands.WhyNot(no) : "";
		const bool        red = !mover.Red().empty();
		// Off and on again, so that the game looks who is red. Also for a piece out of the vault: it can be worn and not be counted yet, and nothing shows that
		const auto stir = [&] {
			if (plan.stir.item == 0 || mover.Stopped() || !(mover.OtherReds() || mover.UsedVault()) || !mover.IsAt(plan.stir.item, plan.stir.from) || mover.Step({{plan.stir.item, plan.stir.from, plan.stir.to}}) != Took::Yes) return;
			mover.Back();
			stirred = true;
		};
		// After a respec the old gear can be too heavy without the points of the build: then it goes back first. The skill points go back last, when the gear has
		// the old stat points: a skill that a worn piece gives as well stays on its key and in the list of the game when the piece turns red only after that.
		if (plan.points && !mover.Stopped() && mover.NeedsBuild()) mover.Back();
		if (plan.points && !mover.Stopped() && hands.SetStats(plan.before, plan.freeStatsBefore)) {
			mover.Back();
			stir();
		}
		const auto points = pointsBack() ? Pts::Back : Pts::Bad;                  // no item moves for that, so also when something is missing
		if (!mover.Stopped()) mover.Back();
		if (!plan.points) stir();
		if (took != Took::Refused || no == 0) return wrong("The game refused a step.", points);
		auto out    = wrong("The game refused " + PieceName(plan, no) + ".", points);
		out.refused = no;
		if (out.end == End::Undone) {   // the chat has room for all of it, the window for two lines
			const std::string reds = out.lines.size() == 2 ? out.lines[1] : "";
			out.lines = {out.text};
			if (!why.empty()) out.lines.push_back(why);
			if (!reds.empty()) out.lines.push_back(reds);
			out.lines.emplace_back(red ? "Take the red pieces off by hand, then Equip again." : !why.empty() ? "Put on by hand first what gives more of it, then Equip again." : "Move this piece once by hand in your stash, then Equip again.");
			out.text  = "The game refused " + PieceName(plan, no) + ". Everything is as before.";
		}
		return out;
	}
	if (slept > 0) hands.Note(std::to_string(slept) + " pieces need not go off and on: nothing is red any more");
	if (plan.points || plan.hands) hands.HandsOnSkills(plan.left, plan.right);   // after the gear: a skill can need its weapon
	auto skills = hands.SkillsNow();   // the new gear is on: now it can be asked what it gives
	for (const auto& [skill, rank] : plan.after.skills) skills.insert(skill);
	const auto  change  = KeyChanges(plan.keysNow, plan.keysWant, skills);
	const bool  refused = !change.empty() && !hands.SetKeys(change);   // the rest is done and stays done
	std::vector<std::int32_t> missed;   // Battle Orders of the other weapons, a portal without a scroll
	for (std::size_t i = 0; i < plan.keysWant.size(); ++i)
		if (const auto skill = plan.keysWant[i].skill; skill > 5 && plan.keysNow[i].skill != KeyLeave && !(plan.keysNow[i] == plan.keysWant[i]) && skills.find(static_cast<std::uint32_t>(skill)) == skills.end()) missed.push_back(skill);
	if (!mover.Same()) {
		auto out        = wrong("The gear is on, but something has moved.", Pts::Build);
		out.keysRefused = refused;
		return out;
	}
	return {End::Done, std::string(plan.token != Token::None ? "Done. 1 Token of Absolution was used." : "Done.") + (refused ? " The skill keys could not be set." : ""), refused, false, {}, std::move(missed), {}, 0,
		plan.points || !plan.moves.empty() ? mover.Red() : std::vector<std::string> {}};
}

auto PlaceName(const Spot& spot) -> std::string {
	switch (spot.where) {
	case Where::Body:      return "Worn";
	case Where::Inventory: return "Inventory";
	case Where::Cube:      return "Cube";
	case Where::Personal:  return "Stash";
	case Where::Shared:    return "Shared " + std::to_string(spot.page + 1);
	case Where::Page:      return "Charm Inventory";
	case Where::Vault:     return "Vault";
	default:               return "?";
	}
}

auto ChatLines(const std::string& text, std::size_t most) -> std::vector<std::string> {
	std::vector<std::string> out;
	std::size_t at = 0;
	while (text.size() - at > most) {
		const std::string part = text.substr(at, most + 1);   // one more: a space right behind a full line is a good place
		std::size_t end = part.rfind(". ");
		if (end != std::string::npos && end >= most / 3) ++end;
		else end = part.rfind(' ');
		std::size_t next = end + 1;                           // without the space
		if (end == std::string::npos || end == 0) {
			for (end = most; end > 1 && (static_cast<unsigned char>(text[at + end]) & 0xC0) == 0x80; --end) {}   // never inside a letter
			next = end;
		}
		out.push_back(text.substr(at, end));
		at += next;
	}
	if (at < text.size()) out.push_back(text.substr(at));
	return out;
}

auto Report(const State& now, const Build& build, const Plan& plan, const Outcome& outcome) -> std::vector<std::string> {
	if (outcome.end != End::Done) return outcome.lines.empty() ? std::vector<std::string> {outcome.text} : outcome.lines;
	std::vector<std::string> out;
	int on = 0;
	std::map<std::uint64_t, Spot> goal;
	for (const auto& move : plan.moves) goal[move.item] = move.to;
	std::vector<std::pair<std::string, std::vector<std::string>>> places;   // where the old gear went, in the order it was tried
	std::vector<std::string> vault;
	for (const auto& item : now.items) {
		const auto it = goal.find(item.id);
		if (it == goal.end()) continue;
		if (it->second.where == Where::Page || (item.charm && it->second.where == Where::Inventory)) continue;   // a charm that came back
		if (it->second.where == Where::Body) { on += item.spot != it->second ? 1 : 0; continue; }
		if (it->second.where == Where::Vault) { vault.push_back(Name(item)); continue; }
		const std::string place = it->second.where == Where::Inventory ? "in your inventory" : it->second.where == Where::Personal ? "in your stash" : "on shared page " + std::to_string(it->second.page + 1);
		auto at = std::find_if(places.begin(), places.end(), [&](const auto& p) { return p.first == place; });
		if (at == places.end()) at = places.insert(places.end(), {place, {}});
		at->second.push_back(Name(item));
	}
	std::vector<std::string> done;
	if (on > 0) done.push_back(std::to_string(on) + (on == 1 ? " piece" : " pieces") + " put on");
	if (const auto charms = CharmsDone(plan.charms); !charms.empty()) done.push_back(charms);
	if (plan.points) done.emplace_back("points set as saved");
	if (plan.hands && plan.moves.empty() && !plan.points) done.emplace_back("the skills on your mouse buttons");
	if (!plan.keys.empty() && plan.moves.empty() && !plan.points && !outcome.keysRefused) done.emplace_back("your skill keys");
	if (plan.token != Token::None) done.emplace_back("1 Token of Absolution used");
	std::string first = "\"" + build.name + "\" is on";
	for (std::size_t i = 0; i < done.size(); ++i) first += (i == 0 ? ": " : ", ") + done[i];
	out.push_back(first + ".");
	for (const auto& [place, names] : places) out.push_back("Now " + place + ": " + List(names) + ".");
	if (!vault.empty()) out.push_back("Now in the vault: " + List(vault) + ". " + OutOfVault(vault.size()));
	std::vector<std::string> gone;
	for (const auto& found : plan.gear) if (found.index < 0) gone.push_back((found.name.empty() ? std::string("?") : found.name) + " (" + SlotName(found.body) + ")");
	if (outcome.keysRefused) out.emplace_back("The skill keys could not be set. They are as before.");
	else {   // skills of the own class are not named: a key can keep one that is not learned any more, and the game shows that key empty
		const int  own   = build.classId < FirstSkill.size() ? FirstSkill[build.classId] : 0;
		bool       gear  = false;
		std::vector<std::string> names;
		for (const auto skill : outcome.keysMissed) {
			if (skill >= own && skill < own + 30) continue;
			const auto name = SkillName(skill);
			names.push_back(name.empty() ? "skill " + std::to_string(skill) : name);
			gear = gear || skill < 217 || skill > 220;   // those are of tomes and scrolls
		}
		const auto hands = [&](int a, int b) { return std::any_of(plan.gear.begin(), plan.gear.end(), [&](const auto& found) { return found.index >= 0 && (found.body == a || found.body == b); }); };
		if (!names.empty()) out.push_back("Not on " + std::string(names.size() == 1 ? "its key" : "their keys") + ", you do not have " + (names.size() == 1 ? "this skill" : "these skills") + " now: " + List(names) + ".");
		if (gear && hands(4, 5) && hands(11, 12)) out.emplace_back("If your other weapons give it, take them in the hands and equip this build once more.");
	}
	std::vector<std::string> broken;   // worn where it belongs, so it stays
	for (const auto& found : plan.gear) if (found.index >= 0 && now.items[static_cast<std::size_t>(found.index)].broken) broken.push_back(found.name.empty() ? std::string("?") : found.name);
	if (!broken.empty()) out.push_back("Broken, so it gives you nothing: " + List(broken) + ". Repair it.");
	if (!outcome.red.empty()) out.push_back("Still red: " + List(outcome.red) + ". Take one worn piece off and put it on again.");
	if (!gone.empty()) out.push_back("Not found, so its place is empty: " + List(gone) + ".");
	for (const auto& [text, names] : CharmsNotDone(build.charms, plan.charms)) out.push_back(text + List(names) + ".");
	return out;
}

}  // namespace Armory
