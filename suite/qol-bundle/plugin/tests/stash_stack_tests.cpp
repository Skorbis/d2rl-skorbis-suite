// Offline tests of stash_stack.h: a pretend loader that answers as the real one does (read in D2RCore.dll 1.4.2: both functions, and what the item transaction
// does with the first item of a kind). And the sentences of Deposit (deposit_say.h).
#include "../src/deposit_say.h"
#include "../src/stash_click.h"
#include "../src/stash_stack.h"
#include "../src/window_row.h"

#include <cstdio>
#include <map>

namespace {

namespace Inv = D2RL::Inventory;
int Checked = 0, Failed = 0;
#define CHECK(x) do { ++Checked; if (!(x)) { ++Failed; std::printf("line %d: %s\n", __LINE__, #x); } } while (0)

struct World {
	bool readable = true;                                   // the tabs can be read
	std::uint32_t capacity = 99;
	std::map<std::uint32_t, std::uint32_t> now, old;        // class -> count, this season's tab and the last one's
} W;
constexpr std::uint32_t El = 625, Amethyst = 576, Rejuv = 531, Sword = 1, Nothing = 9999;
constexpr D2RL::UnitHandle Me = 7;

auto __cdecl Entry(const D2RL::PluginContext*, D2RL::UnitHandle, std::uint32_t classId, Inv::AdvancedStashEntry* out) noexcept -> Inv::Result {
	if (classId == Nothing) return Inv::Result::NotFound;
	if (classId == Sword) return Inv::Result::Unsupported;
	if (!W.readable) return Inv::Result::Unavailable;
	const auto put = [&](std::uint32_t count, std::uint32_t flags) { *out = {Inv::AdvancedStashEntrySize, flags, classId, count, W.capacity, 0}; return Inv::Result::Success; };
	if (const auto it = W.now.find(classId); it != W.now.end()) return put(it->second, 1);
	if (const auto it = W.old.find(classId); it != W.old.end()) return put(it->second, 7);
	return Inv::Result::Unavailable;
}
auto __cdecl Each(const D2RL::PluginContext*, D2RL::UnitHandle, Inv::AdvancedStashCallback callback, void* user, std::uint32_t*) noexcept -> Inv::Result {
	if (!W.readable) return Inv::Result::Unavailable;
	for (const auto* tab : {&W.now, &W.old}) for (const auto& [id, count] : *tab) {
		if (count == 0) continue;
		const Inv::AdvancedStashEntry e {Inv::AdvancedStashEntrySize, tab == &W.now ? 1U : 7U, id, count, W.capacity, 0};
		if (callback(nullptr, &e, user) == Inv::IterationAction::Stop) return Inv::Result::Success;
	}
	return Inv::Result::Success;
}

}  // namespace

// the row at the bottom of the windows Armory and Vault (window_row.h): three different places for every choice of the player, as on the stash when it can be
void Row() {
	using namespace SkWindowRow;
	for (int vault = -1; vault <= 5; ++vault) for (int armory = -1; armory <= 5; ++armory) {
		const Places p = PlacesFor(vault, armory);
		for (const int slot : {p.vault, p.chest, p.armory}) CHECK(slot >= 1 && slot <= 4);
		CHECK(p.vault != p.chest && p.vault != p.armory && p.chest != p.armory);
		if (vault >= 1 && vault <= 4) CHECK(p.vault == vault);
		if (armory >= 1 && armory <= 4 && armory != vault) CHECK(p.armory == armory);
	}
	const auto are = [](Places p, int vault, int chest, int armory) { return p.vault == vault && p.chest == chest && p.armory == armory; };
	CHECK(are(PlacesFor(SkFirst::Of(VaultButton).slot, SkFirst::Of(ArmoryButton).slot), 1, 4, 2));   // the first places
	CHECK(are(PlacesFor(0, 0), 1, 4, 2));                                                             // not on the stash at all
	CHECK(are(PlacesFor(4, 3), 4, 2, 3));                                                             // the chest: 4, then 3, 2, 1
	CHECK(are(PlacesFor(4, 2), 4, 3, 2));
	CHECK(are(PlacesFor(0, 1), 2, 4, 1));
	CHECK(are(PlacesFor(2, 0), 2, 4, 1));
	const Start here {Chest, 100, 100, 1, 7};
	CHECK(Same(here, {Nowhere, 104, 96, 1, 7}));
	CHECK(!Same(here, {Nowhere, 105, 100, 1, 7}));
	CHECK(!Same(here, {Nowhere, 100, 95, 1, 7}));
	CHECK(!Same(here, {Nowhere, 100, 100, 2, 7}));
	CHECK(!Same(here, {Nowhere, 100, 100, 1, 8}));
}

// a double click on the chest of the two windows (stash_click.h)
void Click() {
	SkStashClick::Watch w;
	CHECK(!w.Takes(5000));                       // no stash
	w.See(false, 10000);
	w.See(true, 10100);                          // the first click brought the stash back
	CHECK(!w.Takes(10100) && !w.Takes(10300));   // the second one, as the game showed it: 0.2 s later
	w.See(true, 10650);                          // looked at again: the moment it opened stays
	CHECK(!w.Takes(10699) && w.Takes(10700) && w.Takes(99999));
	w.See(false, 20000);
	CHECK(!w.Takes(20000));
	w.See(true, 20050);                          // opened again
	CHECK(!w.Takes(20600) && w.Takes(20650));
	CHECK(!w.Takes(20040));                      // a clock read a moment before
}

int main() {
	Row();
	Click();
	D2RL::InventoryService service {};
	service.getAdvancedStashEntry     = Entry;
	service.forEachAdvancedStashEntry = Each;
	Inv::AdvancedStashEntry e {};
	const auto room = [&](std::uint32_t id) { return SkStash::Stack(&service, nullptr, Me, id, e) ? SkStash::Room(e) : 0U; };

	// a new player: both tabs are empty
	CHECK(room(El) == 99 && e.count == 0 && e.classId == El && e.structSize == Inv::AdvancedStashEntrySize);
	CHECK(room(Amethyst) == 99);
	CHECK(room(Rejuv) == 99);
	// one El lies there, nothing else
	W.now[El] = 1;
	CHECK(room(El) == 98 && e.count == 1);
	CHECK(room(Amethyst) == 99 && e.count == 0);
	// a stack that was used up, a full one, one beyond full
	W.now[Amethyst] = 0;
	CHECK(room(Amethyst) == 99);
	W.now[El] = 99;
	CHECK(room(El) == 0 && e.count == 99);
	W.now[El] = 120;
	CHECK(room(El) == 0);
	// another number of places: the other stacks say it
	W.capacity = 50;
	W.now[El]  = 10;
	CHECK(room(El) == 40);
	CHECK(room(Rejuv) == 50);
	// only in the tab of the last season: that one gives only, the new tab has room
	W.old[Rejuv] = 30;
	CHECK(room(Rejuv) == 50 && e.count == 0);
	// what the stash does not take, and tabs nobody can read: never
	CHECK(room(Sword) == 0);
	CHECK(room(Nothing) == 0);
	W.readable = false;
	CHECK(room(El) == 0);
	CHECK(room(Amethyst) == 0);
	// no such tab at all: the loader's answers are those of two empty tabs, so it can not be told apart. The move is what gets refused then
	W = {};
	CHECK(room(El) == 99 && e.count == 0);

	// what the screen says
	using SkDeposit::Text;
	CHECK(Text({.moved = 1}) == "1 item put into the stash.");
	CHECK(Text({.moved = 4, .full = 2}) == "4 items put into the stash. No room for 2 items.");
	CHECK(Text({}) == "Nothing put into the stash.");
	CHECK(Text({.stopped = "the stash was closed"}) == "Nothing put into the stash: the stash was closed.");
	CHECK(Text({.full = 1, .stopped = "the stash was closed"}) == "Nothing put into the stash. No room for 1 item.");
	CHECK(Text({.moved = 2, .stopped = "the stash was closed"}) == "2 items put into the stash.");
	// not read is not the same as no room
	CHECK(Text({.unread = 3}) == "Nothing put into the stash. The stash could not be read, so 3 items stay where they are.");
	CHECK(Text({.moved = 1, .full = 1, .unread = 1}) == "1 item put into the stash. No room for 1 item. The stash could not be read, so 1 item stays where it is.");
	// no answer: never "nothing"
	CHECK(Text({.look = SkDeposit::NoAnswer, .stopped = "x"}) == "No answer from the game for one item. Look if it is in the stash.");
	CHECK(Text({.moved = 2, .full = 1, .look = SkDeposit::NoAnswer, .stopped = "x"}) == "2 items put into the stash. No answer from the game for one item. Look if it is in the stash. No room for 1 item.");
	CHECK(Text({.look = SkDeposit::YouLeft, .stopped = "x"}) == "You left the game while an item was on its way. Look if it is in the stash.");
	CHECK(Text({.look = SkDeposit::Refused}) == "The game refused one item. Look if it is in your hand.");
	// wrong counts: only that
	CHECK(Text({.moved = 4, .full = 1, .wrong = true, .stopped = "x"}) == SkDeposit::Stopped);
	std::printf("%d checks, %d failed\n", Checked, Failed);
	return Failed == 0 ? 0 : 1;
}
