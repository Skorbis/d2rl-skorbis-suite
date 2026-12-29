// Skorbis UI Bundle - Chronicle tab with a controller: the rules without any game call (tested offline: plugin/tests/chronicle_test.cpp).
// Where the button rows stand, where the D-pad goes, which page comes after the last one, what the buttons are called.
#pragma once

#include "chronicle_logic.h"
#include "stash_pad_move.h"

#include <cstdlib>

namespace Chronicle {

// ---- the button rows (also for the mouse) --------------------------------------------------------------------------------------
enum class Act { Kind, Filter, Cat, Type };
struct ButtonPlace { Act act; int arg, x, y, w, h; };
inline constexpr int FilterN = 3;
inline auto ButtonPlaces(int kind, int cat, bool search) -> std::vector<ButtonPlace> {   // search = a name is searched: no types
	using namespace ChLayout;
	std::vector<ButtonPlace> v;
	const auto line = [&](Act act, int n, int x0, int x1, int y, int h) {
		const int w = (x1 - x0 - BtnGap * (n - 1)) / n;
		for (int i = 0; i < n; ++i) v.push_back({act, i, x0 + i * (w + BtnGap), y, w, h});
	};
	line(Act::Kind, KindN, Left, KindRight, KindY, KindH);
	line(Act::Filter, FilterN, FilterX, Right, KindY, KindH);
	line(Act::Cat, CatCount(kind), Left, Right, CatY, CatH);
	if (kind == KUnique && !search) {
		const int n = TypeCount(cat), cols = (std::min)(n, TypeCols), w = (Right - Left - BtnGap * (cols - 1)) / cols;
		for (int i = 0; i < n; ++i) v.push_back({Act::Type, i, Left + i % cols * (w + BtnGap), TypeY + i / cols * TypePY, w, TypeH});
	}
	return v;
}

// ---- where the D-pad goes: the buttons and the places of one page ----------------------------------------------------------------
inline constexpr int SpotButton = 0, SpotPlace = 1;   // StashPad::Spot::kind; arg = index into ButtonPlaces / into the cells of the view
inline auto PadSpots(const std::vector<ButtonPlace>& buttons, const View& view) -> std::vector<StashPad::Spot> {
	std::vector<StashPad::Spot> v;
	for (std::size_t i = 0; i < buttons.size(); ++i) { const auto& b = buttons[i]; v.push_back({b.x, b.y, b.x + b.w, b.y + b.h, SpotButton, static_cast<int>(i)}); }
	for (std::size_t i = 0; i < view.cells.size(); ++i) { const auto& c = view.cells[i]; v.push_back({c.x, c.y, c.x + ChLayout::TileW, c.y + ChLayout::TileH, SpotPlace, static_cast<int>(i)}); }
	return v;
}

// Up and down: always the next row, in it the nearest one. Left and right: only in the row. nullptr = there is nothing that way.
inline auto PadNext(const std::vector<StashPad::Spot>& all, const StashPad::Spot& now, int way) -> const StashPad::Spot* {
	const bool upDown = way == StashPad::Up || way == StashPad::Down;
	const StashPad::Spot* best = nullptr;
	int bestAlong = 0, bestAside = 0;
	for (const auto& s : all) {
		const int along = way == StashPad::Up ? now.y0 - s.y0 : way == StashPad::Down ? s.y0 - now.y0 : way == StashPad::Left ? now.x0 - s.x0 : s.x0 - now.x0;
		if (along <= 0 || (!upDown && s.y0 != now.y0)) continue;
		const int aside = upDown ? std::abs((s.x0 + s.x1) - (now.x0 + now.x1)) : 0;
		if (best == nullptr || along < bestAlong || (along == bestAlong && aside < bestAside)) { best = &s; bestAlong = along; bestAside = aside; }
	}
	return best;
}

// ---- LB / RB: after the last page comes the next type, after the last type the next category, at the end the first one again -------
struct Group { int kind = 0, cat = 0, type = -1; auto operator==(const Group&) const -> bool = default; };
inline auto Groups() -> std::vector<Group> {
	std::vector<Group> v;
	for (int k = 0; k < KindN; ++k) for (int c = 0; c < CatCount(k); ++c) {
		if (k != KUnique) v.push_back({k, c, -1});
		else for (int t = 0; t < TypeCount(c); ++t) v.push_back({k, c, t});
	}
	return v;
}
inline auto NextGroup(const Group& now, int step) -> Group {
	static const auto all = Groups();
	const int n = static_cast<int>(all.size());
	for (int i = 0; i < n; ++i) if (all[static_cast<std::size_t>(i)] == now) return all[static_cast<std::size_t>((i + step + n) % n)];
	return all[0];
}

// The stash search counts the tabs 0 Personal, 1 Shared, 2 Socketables, 3 Materials, 4 Chronicle; this is their place on the bar with five tabs.
inline auto TabOnBar(int tab) -> int { return tab == 4 ? ChLayout::TabIndex : tab >= ChLayout::TabIndex ? tab + 1 : tab; }

// ---- the letters of the name search --------------------------------------------------------------------------------------------
inline constexpr const char* PadKeys = "1234567890qwertyuiopasdfghjkl'zxcvbnm-+%";   // = mod.js PAD.keys
inline constexpr int PadKeyN = ChLayout::KeyCols * ChLayout::KeyRows;
inline auto NextKey(int now, int way) -> int {   // -1 = up and out of the letters
	const int row = now / ChLayout::KeyCols, col = now % ChLayout::KeyCols;
	switch (way) {
	case StashPad::Up:    return row == 0 ? -1 : now - ChLayout::KeyCols;
	case StashPad::Down:  return row + 1 == ChLayout::KeyRows ? now : now + ChLayout::KeyCols;
	case StashPad::Left:  return col == 0 ? now + ChLayout::KeyCols - 1 : now - 1;
	case StashPad::Right: return col + 1 == ChLayout::KeyCols ? now - ChLayout::KeyCols + 1 : now + 1;
	default:              return now;
	}
}

// ---- our button line. The signs are letters of the game's own font (its texts use them too, ui-controller.json) ---------------------
inline constexpr const char *SignA = "\xEE\x80\x93", *SignB = "\xEE\x80\x94", *SignX = "\xEE\x80\x95", *SignY = "\xEE\x80\x96", *SignLB = "\xEE\x80\x8B", *SignRB = "\xEE\x80\x8C";
enum class Area { Buttons, Places, List, Letters };
enum class PadFocus { None, Ours, Item, Other };   // Item = an item of the character has the game's focus
struct PadLineOf { PadFocus focus = PadFocus::None; Area area = Area::Places; int copies = 0; bool search = false, known = false, hand = false, only = false; };   // only = nothing can be taken out here; known = that item (or the one in the hand) has a place here, hand = an item is in the hand
inline auto PadLine(const PadLineOf& s) -> std::string {   // empty = the game's own line stays
	std::string t;
	const auto add = [&](std::initializer_list<const char*> signs, const std::string& text) {
		if (!t.empty()) t += "     ";
		for (const char* c : signs) t += c;
		t += " " + text;
	};
	if (s.hand) {   // the game's line would say "X Drop", but this tab drops nothing
		const bool other = s.focus == PadFocus::Item || s.focus == PadFocus::Other;
		if (other) add({SignA}, "Place");
		if (s.known) add({other ? SignX : SignA}, "Put into the Chronicle");
		add({SignB}, "Close Menu");
	} else if (s.focus == PadFocus::Item) {
		add({SignA}, "Pick Up");
		if (s.known) add({SignX}, "Put into the Chronicle");
		add({SignY}, "Compare");
		add({SignB}, "Close Menu");
	} else if (s.focus == PadFocus::Ours) switch (s.area) {
	case Area::Letters: add({SignA}, "Pick"); add({SignX}, "Delete"); add({SignY}, "Space"); add({SignB}, s.search ? "Clear" : "Close"); break;
	case Area::List:  if (!s.only) add({SignA}, "Take out"); add({SignB}, "Back"); break;
	default:
		if (s.area == Area::Buttons) add({SignA}, "Choose");
		else if (s.copies > 0) add({SignA}, s.copies == 1 ? "Look at the copy" : "Look at the " + std::to_string(s.copies) + " copies");
		add({SignX}, "Search"); add({SignY}, "Have / Missing"); add({SignLB, SignRB}, "Page"); add({SignB}, s.search ? "Clear Search" : "Close Menu");
	}
	return t;
}

}  // namespace Chronicle
