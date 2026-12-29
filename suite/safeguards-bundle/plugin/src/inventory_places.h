// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// Inventory Buttons + Stash Buttons of the UI Bundle: which button stands in which place (inventory_slots.cpp), and what a profile says about it
// (options_tab.cpp of the Safeguards Bundle). No game, no loader: tests/places_test.cpp of the UI Bundle.
//
// place = 0..3 the slots of the inventory, 4..7 those of the stash. Lines = what the settings file says for each place, nullopt = it has no such line.
#pragma once

#include "first_places.h"

#include <array>
#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace SkPlaces {

inline constexpr int Slots = SkInvSlots::SlotCount, Count = 2 * Slots;
inline constexpr const char* None = "none";
inline constexpr const char* Sects[2] = {"inventory_slots", "stash_slots"}, * Keys[Slots] = {"slot1", "slot2", "slot3", "slot4"};   // in the settings file

using Lines = std::array<std::optional<std::string>, Count>;
using List  = std::array<std::string, Count>;                                    // the button in each place, "" = none
struct Button { std::string id; std::uint32_t windows; int home; };              // home = its place until the player picks one, -1 = none
struct Wrong { int place; const char* why; };                                    // a line that counts as None

inline auto Fits(std::uint32_t windows, int place) -> bool { return (windows & (1u << (place / Slots))) != 0; }
inline auto Home(const SkFirst::Place& p) -> int { return (p.window == SkInvSlots::Stash ? Slots : 0) + p.slot - 1; }
inline auto Has(const List& list, const std::string& id) -> bool { return std::find(list.begin(), list.end(), id) != list.end(); }

// The settings pages keep a button in one slot; a file written by hand may not:
//   - a button named twice stands in the first place that names it (inventory 1..4, then stash 1..4), the other one counts as None
//   - a button that may not stand in that window counts as None
//   - a slot the file does not name has the button that is at home there, if no other slot has it
inline auto Resolve(const Lines& lines, const std::vector<Button>& buttons, std::vector<Wrong>* wrong = nullptr) -> List {
	List out;
	for (int p = 0; p < Count; ++p) {
		const auto& line = lines[static_cast<std::size_t>(p)];
		if (!line) continue;
		const auto b = std::find_if(buttons.begin(), buttons.end(), [&](const Button& one) { return one.id == *line; });
		if (b == buttons.end()) continue;   // None, or the button of a plugin that is not loaded
		const char* const why = !Fits(b->windows, p) ? "can not stand in this window" : Has(out, b->id) ? "stands in another slot already" : nullptr;
		if (why == nullptr) out[static_cast<std::size_t>(p)] = b->id;
		else if (wrong != nullptr) wrong->push_back({p, why});
	}
	for (int p = 0; p < Count; ++p) {
		if (lines[static_cast<std::size_t>(p)]) continue;
		const auto b = std::find_if(buttons.begin(), buttons.end(), [&](const Button& one) { return one.home == p; });
		if (b != buttons.end() && !Has(out, b->id)) out[static_cast<std::size_t>(p)] = b->id;
	}
	return out;
}

// A settings file or a profile from before these first places (first_places.h), once. Its lines stay as they are. A button whose new first place they took, or left as
// "none" when another button moved away from there, would be nowhere: it gets a line of its own for a free slot. In this order:
//   a slot nobody named, in its own window, then in the other one; a slot that says "none"; last, a button that fits both windows makes room.
//   Slots that are the first place of a button still without one come after the others.
// Charm Inventory stood in slot 4 of the inventory before: "none" there and no other line for it = the player does not want its button.
// Lock comes last: its button is seen only while Lock is on. Returns the lines to write, nothing for a file without any.
inline auto Settle(const Lines& lines) -> std::vector<std::pair<int, std::string>> {
	if (std::none_of(lines.begin(), lines.end(), [](const auto& l) { return l.has_value(); })) return {};
	std::vector<Button> named;   // all of them, loaded or not, without a home
	for (const auto& p : SkFirst::All) named.push_back({p.id, p.windows, -1});
	List at = Resolve(lines, named);
	for (int p = 0; p < Count; ++p) {   // the button of another plugin keeps its slot too
		const auto& line = lines[static_cast<std::size_t>(p)];
		if (line && *line != None && !line->empty() && SkFirst::Of(*line).slot == 0) at[static_cast<std::size_t>(p)] = *line;
	}
	const bool noCharms = lines[3] == None && !Has(at, SkFirst::Charms);

	const auto empty = [&](int p, bool line) { return at[static_cast<std::size_t>(p)].empty() && lines[static_cast<std::size_t>(p)].has_value() == line; };
	std::vector<SkFirst::Place> left;
	for (const auto& b : SkFirst::All) {
		if (Has(at, b.id) || (noCharms && std::string(b.id) == SkFirst::Charms)) continue;
		if (std::string(b.id) != SkFirst::Lock && empty(Home(b), false)) at[static_cast<std::size_t>(Home(b))] = b.id;
		else left.push_back(b);
	}
	const auto free = [&](const SkFirst::Place& b) -> int {
		const auto wanted = [&](int p) {
			return std::any_of(std::begin(SkFirst::All), std::end(SkFirst::All), [&](const SkFirst::Place& o) { return Home(o) == p && std::string(o.id) != b.id && !Has(at, o.id); });
		};
		for (const bool line : {false, true}) {
			if (empty(Home(b), line)) return Home(b);
			for (const bool own : {true, false}) for (const bool others : {false, true}) for (int p = 0; p < Count; ++p)
				if ((p / Slots == Home(b) / Slots) == own && Fits(b.windows, p) && empty(p, line) && wanted(p) == others) return p;
		}
		return -1;
	};
	for (std::size_t i = 0; i < left.size(); ++i) {   // grows by a button that made room
		const auto b = left[i];
		int p = free(b);
		if (p < 0 && b.windows != SkFirst::Both) for (int q = 0; q < Slots && p < 0; ++q) {
			const auto other = SkFirst::Of(at[static_cast<std::size_t>(q)]);
			if (lines[static_cast<std::size_t>(q)] || other.windows != SkFirst::Both || free(other) < 0) continue;
			left.insert(left.begin() + static_cast<std::ptrdiff_t>(i) + 1, other);
			p = q;
		}
		if (p >= 0) at[static_cast<std::size_t>(p)] = b.id;
	}

	std::vector<std::pair<int, std::string>> out;
	for (int p = 0; p < Count; ++p) {
		const auto& id = at[static_cast<std::size_t>(p)];
		const auto  b  = SkFirst::Of(id);
		if (!id.empty() && lines[static_cast<std::size_t>(p)] != id && (b.slot == 0 || Home(b) != p || lines[static_cast<std::size_t>(p)])) out.push_back({p, id});
	}
	if (const int home = Home(SkFirst::Of(SkFirst::Charms)); noCharms && empty(home, false)) out.push_back({home, None});
	return out;
}

// What a profile says, as the settings pages take it: one slot after the other, and a button that is picked goes away from its old slot.
//   marked = it knows these places (SkFirst::MarkKey). An older one is settled as above.
//   a button named twice stands in the first slot, one in the wrong window nowhere; a slot the profile does not name must not take its button away from one that it names.
// The player sees the result before Apply and can still change it.
inline auto Profile(Lines lines, bool marked) -> Lines {
	if (!marked) for (const auto& [p, id] : Settle(lines)) lines[static_cast<std::size_t>(p)] = id;
	List seen;
	for (std::size_t p = 0; p < lines.size(); ++p) {
		if (!lines[p] || *lines[p] == None) continue;
		const auto b = SkFirst::Of(*lines[p]);
		if (Has(seen, *lines[p]) || (b.slot > 0 && !Fits(b.windows, static_cast<int>(p)))) lines[p] = None;
		else seen[p] = *lines[p];
	}
	for (const auto& b : SkFirst::All) if (auto& line = lines[static_cast<std::size_t>(Home(b))]; !line && Has(seen, b.id)) line = None;
	return lines;
}

}  // namespace SkPlaces
