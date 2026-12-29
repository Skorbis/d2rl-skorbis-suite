// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// Who holds the charm page of the character save? Decisions only: no call of the loader is in here, so the offline test runs the same code
// (suite/qol-bundle/plugin/tests/charm_page_tests.cpp).
//
// The Charm Inventory is a module of the QoL Bundle. Its charms lie on an extra page in the character save, and a game without a plugin that has this
// page takes them out of the character. So the UI Bundle holds the page whenever the QoL Bundle does not: same page, no window, nothing goes in.
// Exactly one of the two may have it:
//   - the UI Bundle holds it from its own load on, unless the QoL Bundle has it already. Only during its own load a plugin can say which charms work,
//     and with the game's own rule spare unique charms in the inventory are deleted. So it does not wait for the end of loading;
//   - the QoL Bundle takes it at the end of its load. A UI Bundle that is there already gives it back first, and takes it again if that failed;
//   - when all plugins are loaded both look once more: nobody has it = take it now (then with the game's own rule for charms).
#pragma once

#include <cstdint>

namespace SkCharmPage {

inline constexpr const char* PageId = "charms";   // for ever: it is in the saves

struct SizeDef { const char* key; const char* shown; std::uint32_t w, h; };
inline constexpr SizeDef Sizes[] = {
	{"half", "5 x 4", 5, 4}, {"default", "10 x 4", 10, 4}, {"six", "6 x 6", 6, 6}, {"10x6", "10 x 6", 10, 6}, {"double", "10 x 8", 10, 8}, {"triple", "10 x 12", 10, 12},
};
// The page of the UI Bundle: every size fits into it. A page that is too small for a charm in the save = the loader refuses the character.
inline constexpr std::uint32_t HoldWidth = 10, HoldHeight = 12;

// ---- which charms work (the settings of the Charm Inventory) -------------------------------------------------------------------------------------
enum class Work { Inventory, Page, Both };   // Inventory = the game's own rule
// sure = false: the settings could not be read. Then only the page counts: every other rule deletes spare unique charms in the inventory.
constexpr auto WorkOf(bool moduleOn, bool inventoryToo, bool sure = true) noexcept -> Work { return !sure ? Work::Page : !moduleOn ? Work::Inventory : inventoryToo ? Work::Both : Work::Page; }

// ---- what may go into the page while the UI Bundle holds it: nothing. What is in the save stays in it --------------------------------------------
enum class Admit { Yes, No, StayOnly };
constexpr auto HoldAdmits(bool fromSave, bool charm) noexcept -> Admit { return !fromSave ? Admit::No : charm ? Admit::Yes : Admit::StayOnly; }

// The page of the Charm Inventory itself: charms. takeOnly = its size is not known in this start (settings file not readable), so it has the biggest page:
// a charm put into a far cell now would lie outside of the real, smaller page at the next start. So it only gives charms away, as the held page.
constexpr auto PageAdmits(bool takeOnly, bool fromSave, bool charm) noexcept -> Admit {
	return takeOnly ? HoldAdmits(fromSave, charm) : charm ? Admit::Yes : fromSave ? Admit::StayOnly : Admit::No;
}

// ---- taking the page: four steps -----------------------------------------------------------------------------------------------------------------
enum class Step { None, Register, Size, Items, Charms };   // the page, its cells, what may go in, which charms work
struct Grip {
	bool          registered = false, sized = false, items = false, charms = false;
	Step          failed     = Step::None;   // the last step that failed, and the loader's answer to it
	std::uint32_t result     = 0;
	[[nodiscard]] constexpr auto Holds() const noexcept -> bool { return registered && sized; }   // the charms in the save are safe
	[[nodiscard]] constexpr auto Whole() const noexcept -> bool { return registered && sized && items && charms; }
};

// Page: Do(Step) -> the loader's result, 0 = done; Back() -> bool, true = the page is given back; Alive() -> bool, the loader still has our page.
template <class Page>
auto GiveBack(Page& page, Grip& grip) -> bool {
	if (!grip.registered) return true;
	if (!page.Back()) return false;
	const Grip old = grip;
	grip           = {};
	grip.failed    = old.failed;
	grip.result    = old.result;
	return true;
}

// all = every step must work, else the page is given back (another one can take it). Without it only the first two must: the page without its item policy
// or without its rule for charms is better than no page. true = we have the page.
template <class Page>
auto Take(Page& page, Grip& grip, bool all) -> bool {
	const auto step = [&](Step s, bool& done) {
		for (int turn = 0; !done && turn < 2; ++turn) {   // twice: "not now" can be over at once
			const std::uint32_t r = page.Do(s);
			if (r == 0) done = true;
			else { grip.failed = s; grip.result = r; }
		}
		return done;
	};
	if (!step(Step::Register, grip.registered)) return false;
	if (step(Step::Size, grip.sized) && (step(Step::Items, grip.items) || !all)) (void)step(Step::Charms, grip.charms);
	if (!grip.sized || (all && !grip.Whole())) (void)GiveBack(page, grip);   // refused = it stays ours, as far as it came
	return grip.Holds();
}

// what we believe against what the loader says
template <class Page>
auto Look(Page& page, Grip& grip) -> bool {
	if (grip.registered && !page.Alive()) grip = {};
	return grip.Holds();
}

// ---- the UI Bundle -------------------------------------------------------------------------------------------------------------------------------
enum class LetGo : int { Nothing = 0, Done = 1, Refused = 2 };   // the answer of its export: it had no page / it gave it back now / it could not
struct QolSeen {
	bool active = false;   // the loader's list says so (no list: its DLL is there)
	bool held   = false;   // it says it has the page
	[[nodiscard]] constexpr auto Has() const noexcept -> bool { return active && held; }
};
// his = Dimentio's Charm Inventory runs: then the page is his. It loads before ours from the same folder. From another folder and later the loader tells
// him that the page is taken. His file alone says nothing: the loader may refuse it, and then the page would belong to nobody.
template <class Page>
auto UiAtLoad(bool his, QolSeen qol, Page& page, Grip& grip) -> bool { return !his && !qol.Has() && Take(page, grip, false); }
template <class Page>
auto UiAtEnd(bool his, QolSeen qol, Page& page, Grip& grip) -> bool { return Look(page, grip) || (!his && !qol.Has() && Take(page, grip, false)); }
// Without a word at the end of loading it keeps the page: nobody would notice if the load of the QoL Bundle failed after all.
template <class Page>
auto UiLetsGo(Page& page, Grip& grip, bool toldAtEnd) -> LetGo {
	if (!grip.registered) return LetGo::Nothing;
	return toldAtEnd && GiveBack(page, grip) ? LetGo::Done : LetGo::Refused;
}

// ---- the QoL Bundle ------------------------------------------------------------------------------------------------------------------------------
enum class Qol { Off, Mine, Theirs, NotGiven };   // Theirs = another plugin has the page (or nobody could take it), NotGiven = the UI Bundle could not give it back
// Ui, the new UI Bundle: There() = loaded, with its exports; LetsGo() -> LetGo; Takes() -> bool; Holds() -> bool.
// An older UI Bundle needs no question here: it has registered the page in its own load, the loader then says "conflict" to us, and it goes on as before.
template <class Page, class Ui>
auto QolAtLoad(bool his, Page& page, Grip& grip, Ui&& ui) -> Qol {
	if (his) return Qol::Off;
	const bool there = ui.There();
	if (there && ui.LetsGo() == LetGo::Refused) return Qol::NotGiven;
	if (Take(page, grip, true)) return Qol::Mine;
	if (there && !grip.registered) (void)ui.Takes();
	return Qol::Theirs;
}
// The page came this late = no window for it (the loader binds window and page only during the load), but the charms are safe.
template <class Page, class Ui>
auto QolAtEnd(bool his, Page& page, Grip& grip, Ui&& ui) -> bool { return Look(page, grip) || (!his && !(ui.There() && ui.Holds()) && Take(page, grip, false)); }

}  // namespace SkCharmPage
