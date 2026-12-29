// Offline tests of the button slots (src/inventory_places.h, src/first_places.h): no game, no loader.
// Build: cmake ... -DSKORBIS_TESTS=ON, target places_test; run it, exit code 0 = all good.
#include "../src/inventory_places.h"

#include <cstdio>
#include <random>
#include <set>

using namespace SkPlaces;

static int Failed = 0, Checks = 0;
#define CHECK(x) do { ++Checks; if (!(x)) { ++Failed; if (Failed < 40) std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

enum : int { I1, I2, I3, I4, S1, S2, S3, S4 };
static const char* const Vault = SkFirst::Vault, * const Armory = SkFirst::Armory, * const Deposit = SkFirst::Deposit, * const Identify = SkFirst::Identify, * const Charms = SkFirst::Charms,
	* const Lock = SkFirst::Lock, * const Stash = SkFirst::Stash;

// what the bundles register, in any order
static auto All() -> std::vector<Button> {
	std::vector<Button> v;
	for (const auto& p : SkFirst::All) v.push_back({p.id, p.windows, Home(p)});
	return v;
}
static auto File(std::initializer_list<std::pair<int, const char*>> named) -> Lines {
	Lines l;
	for (const auto& [p, id] : named) l[static_cast<std::size_t>(p)] = id;
	return l;
}
// the first start with these first places, then what stands where
static auto Start(Lines& l) -> List {
	for (const auto& [p, id] : Settle(l)) l[static_cast<std::size_t>(p)] = id;
	return Resolve(l, All());
}
static auto After(std::initializer_list<std::pair<int, const char*>> named) -> List { Lines l = File(named); return Start(l); }
static auto Is(const List& got, List want) -> bool {
	if (got == want) return true;
	for (int p = 0; p < Count; ++p) std::printf("  %s%d %-18s want %s\n", p < Slots ? "inventory " : "stash ", p % Slots + 1, got[static_cast<std::size_t>(p)].c_str(), want[static_cast<std::size_t>(p)].c_str());
	return false;
}

static void FirstPlaces() {
	std::set<int> homes;
	for (const auto& p : SkFirst::All) {
		CHECK(p.slot >= 1 && p.slot <= Slots && (p.windows & p.window) != 0);
		homes.insert(Home(p));
	}
	CHECK(homes.size() == std::size(SkFirst::All));   // nobody wants the place of another
	CHECK(SkFirst::Of("somebody.else").slot == 0);
	const List first {Charms, Identify, Lock, Stash, Vault, Armory, "", Deposit};
	CHECK(Settle(Lines {}).empty());                  // nothing named = nothing written
	CHECK(Is(After({}), first));
	// a bundle is missing: its slots stay empty, the others do not move
	auto some = All();
	std::erase_if(some, [](const Button& b) { return b.id.rfind("qol.", 0) == 0; });
	CHECK(Is(Resolve(Lines {}, some), {Charms, "", "", "", Vault, "", "", ""}));
}

static void Named() {
	// every slot named: nothing changes, also with None
	Lines full = File({{I1, Lock}, {I2, Stash}, {I3, Identify}, {I4, Charms}, {S1, Deposit}, {S2, None}, {S3, Armory}, {S4, Vault}});
	CHECK(Settle(full).empty());
	CHECK(Is(Resolve(full, All()), {Lock, Stash, Identify, Charms, Deposit, "", Armory, Vault}));
	// only one named: Identify All on the stash, in the Armory's new slot. The Armory goes into the free one, the rest into its first places
	CHECK(Is(After({{S2, Identify}}), {Charms, "", Lock, Stash, Vault, Identify, Armory, Deposit}));
	// the same with the "none" it left in the inventory, where Lock would stand now
	CHECK(Is(After({{S2, Identify}, {I3, None}}), {Charms, Lock, "", Stash, Vault, Identify, Armory, Deposit}));
	// the Vault moved from slot 4 to 2 and left a "none" there: neither the Armory nor Deposit is lost
	CHECK(Is(After({{S2, Vault}, {S4, None}}), {Charms, Identify, Lock, Stash, Armory, Vault, Deposit, ""}));
	// Charm Inventory moved from slot 4 to 1: the slot it left says "none"
	const List moved = After({{I1, Charms}, {I4, None}});
	CHECK(moved[I1] == Charms && moved[I4].empty() && Has(moved, Identify) && Has(moved, Stash) && moved[I2] == Identify);
	// Charm Inventory taken out of slot 4 by the player: it does not come back in slot 1
	Lines out = File({{I4, None}});
	const List without = Start(out);
	CHECK(!Has(without, Charms) && Has(without, Stash) && without[I4].empty() && without[I2] == Identify && without[S1] == Vault);
	// a profile of Skorbis Suite 0.1.0, applied after the mark was written: slots 1 to 3 "none", Charm Inventory in 4. Without the mark nobody is lost
	const std::initializer_list<std::pair<int, const char*>> old {{I1, None}, {I2, None}, {I3, None}, {I4, Charms}};
	CHECK(!Has(Resolve(File(old), All()), Stash) && !Has(Resolve(File(old), All()), Identify));   // what the profile alone would do
	CHECK(Is(After(old), {Stash, "", Lock, Charms, Vault, Armory, Identify, Deposit}));
	CHECK(Is(Resolve(Profile(File(old), false), All()), {Stash, "", Lock, Charms, Vault, Armory, Identify, Deposit}));
	// the player takes one of them away before Apply: that None stays, nothing comes back for it
	Lines hand = Profile(File(old), false);
	hand[S1] = None;
	CHECK(Is(Resolve(hand, All()), {Stash, "", Lock, Charms, "", Armory, Identify, Deposit}));
	// a profile of today means every "none" it says
	CHECK(Profile(File(old), true) == File(old));
	CHECK(Profile(Lines {}, false) == Lines {} && Profile(Lines {}, true) == Lines {});
	// the Vault in the inventory, the stash not named: its first place there must not take it back
	const Lines part = Profile(File({{I1, Vault}, {I3, Vault}}), true);
	CHECK(part[I1] == Vault && part[I3] == None && part[S1] == None && !part[I2] && !part[S2]);
	// the button of another plugin keeps its slot
	const auto theirs = After({{I1, "their.button"}, {S1, "their.other"}});
	CHECK(theirs[I1].empty() && theirs[S1].empty() && Has(theirs, Identify) && Has(theirs, Vault));   // not loaded here, so nothing is seen in the two
	// three slots of the inventory taken by buttons that fit both windows: Identify All makes room for Charm Inventory
	const List tight = After({{I1, Vault}, {I3, Armory}, {I4, Stash}});
	CHECK(tight[I2] == Charms && tight[I4] == Stash && Has(tight, Identify));
	// written by hand: one button twice, one in the wrong window
	std::vector<Wrong> wrong;
	const List twice = Resolve(File({{I2, Vault}, {S1, Vault}, {S3, Charms}}), All(), &wrong);
	CHECK(twice[I2] == Vault && twice[S1].empty() && twice[S3].empty() && twice[I1] == Charms && wrong.size() == 2);
	// after the first start "none" is the player's wish: the Vault taken out of slot 1 stays away
	CHECK(!Has(Resolve(File({{S1, None}}), All()), Vault));
}

// what must hold for every settings file
static void Rules(const Lines& before) {
	std::vector<Button> names;
	for (const auto& p : SkFirst::All) names.push_back({p.id, p.windows, -1});
	const List kept = Resolve(before, names);   // the buttons that stand where the file names them
	Lines after = before;
	const List now = Start(after);
	std::multiset<std::string> seen;
	int spare = 0;   // slots in the inventory without a button of the player
	for (std::size_t p = 0; p < Count; ++p) {
		if (!kept[p].empty()) CHECK(now[p] == kept[p]);
		if (!now[p].empty()) seen.insert(now[p]);
		if (p < Slots && kept[p].empty()) ++spare;
		if (after[p] != before[p] && before[p]) CHECK(*before[p] == None || kept[p].empty());
	}
	const bool noCharms = before[I4] == None && !Has(kept, Charms);
	int need = 0;
	for (const char* id : {Charms, Stash}) if (!Has(kept, id) && !(noCharms && id == Charms)) ++need;
	for (const auto& b : SkFirst::All) {
		const auto n = seen.count(b.id);
		CHECK(n <= 1);
		if (noCharms && std::string(b.id) == Charms) CHECK(n == 0);
		else if (need > spare && b.windows != SkFirst::Both) continue;   // the player's own buttons fill the inventory, these two fit nowhere else
		else CHECK(n == 1);
	}
	const Lines page = Profile(before, false);   // a profile says the same as the file, in a way the pages can take one by one
	CHECK(Resolve(page, All()) == now);
	std::set<std::string> once;
	for (const auto& line : page) if (line && *line != None) CHECK(once.insert(*line).second);
	if (!noCharms) CHECK(Settle(after).empty() || need > spare);   // the mark could not be written: the next start changes nothing more
}

int main() {
	FirstPlaces();
	Named();
	// every file that names up to two slots, and many others
	std::vector<std::string> values {None};
	for (const auto& p : SkFirst::All) values.push_back(p.id);
	for (std::size_t a = 0; a < Count; ++a) for (const auto& x : values) for (std::size_t b = a; b < Count; ++b) for (const auto& y : values) {
		Lines l;
		l[a] = x;
		l[b] = y;
		Rules(l);
	}
	std::mt19937 random(5);
	for (int i = 0; i < 200000; ++i) {
		Lines l;
		for (auto& line : l) if (const auto pick = random() % 14; pick < values.size()) line = values[pick];
		Rules(l);
	}
	std::printf("%d checks, %d failed\n", Checks, Failed);
	return Failed == 0 ? 0 : 1;
}
