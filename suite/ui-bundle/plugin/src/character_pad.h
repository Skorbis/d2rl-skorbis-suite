// Skorbis UI Bundle - Advanced Stats in the Character window of the controller: the rules without any game call (tested offline:
// plugin/tests/character_pad_test.cpp). Where every widget stands, which rows are seen, where the mark goes next, what the buttons are called.
//   Look "pages":  the attributes stay on the left, the rest is a page: Stats (the game's values), then the six pages of the stat book in two columns.
//   Look "column": all values of the game in narrower columns, the book as one column on the right, with a filter over it.
// The widgets: mod.js padStatBook (all hidden there), the narrow boxes: tools/gen_character_art.py. Numbers = units of the window (2740 x 1416).
// The game's own widgets are only moved, never hidden or shown (the game does that itself): what is not wanted stands outside, x = Away.
#pragma once

#include "stash_pad_move.h"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace CharPad {

enum class Look { Off, Pages, Column };
struct Rect { int x = 0, y = 0, w = 0, h = 0; auto operator==(const Rect&) const -> bool = default; };

// ---- places ------------------------------------------------------------------------------------------------------------------------
inline constexpr int Away = -5000;
inline constexpr int Top = 235, Bottom = 1315;           // of the game's boxes; the bar at the bottom begins at 1336
inline constexpr int RowW = 848, LabelW = 598;           // = gen_character_art.py ROW, LABEL
inline constexpr int LabelX = 26, LabelRoom = 563, ValueX = 607, ValueRoom = 232;
inline constexpr int TrackX = 2654, TrackH = 1080, KnobX = TrackX + 5, KnobTop = Top + 20, KnobWay = TrackH - 40 - 33;
inline constexpr int BarMid = 1385;                      // the middle of the bar at the bottom
// look "pages"
inline constexpr int BigRows = 10, BigStep = 108, BigH = 108, BigMid = 54;
inline constexpr int PageX = 907, PageEnd = 2682, ScrollEnd = 2642;   // the second column moves in when the scroll bar is there
inline constexpr int PagesLineX = 877, MidOn = PageX - 869;           // the line needs room beside the plus buttons: the middle column goes that much on
// look "column"
inline constexpr int LowRows = 15, LowStep = 67, LowH = 62, LowMid = 29, LowTop = Bottom - LowRows * LowStep + LowStep - LowH;
inline constexpr int BookX = 1794, ColumnLineX = 1760;
inline constexpr int PickX = BookX + 96, PickH = 62;                  // the filter's box (656 wide) between LT and RT
inline constexpr int AttrX = 32, PlusX = 508, MidX = 632, ResX = 1198;
inline constexpr int LineUp = 20;                                     // two values in one cell: so far over and under its middle
inline constexpr int Slots = 20;                                      // rows in the layout
inline constexpr int Thick = 3;                                       // of every line made of a rectangle

// ---- the game's widgets: where they stand without us (= the layout; the plugin leaves the window alone when one stands elsewhere) ---------------
enum class Of { Attr, Plus, Mid, In, Res, Points };       // In = inside a group of the middle column, its places count from the group
enum class As { Box, Two, Cut, Whole, Name, Value, Left, Right, Upper, Lower };
// Upper, Lower = the two values of an attack with a weapon in each hand. The game shows them beside each other; the narrow cell has no room for
// "736-1654" twice, so there they are two lines, the game's "Top" over its "Bottom" as in the window for the mouse. One value stands in a widget of its own (Value).
// w and h 0 = a picture: only its corner counts. Only h 0 = a number of the game that has no height on purpose (mod.js flatten): it is drawn all the same,
// but its own tooltip can not come up beside ours. It never gets a height here.
struct Moved { const char* path; Rect home; Of of; As as; };
inline constexpr Moved Game[] = {
	{"StrengthBG", {43, 223, 0, 0}, Of::Attr, As::Box}, {"StrengthTitle", {73, 236, 497, 102}, Of::Attr, As::Name},
	{"SkorbisStrengthValueBlue", {570, 236, 167, 102}, Of::Attr, As::Value}, {"SkorbisStrengthValueRed", {570, 236, 167, 102}, Of::Attr, As::Value},
	{"SkorbisStrengthValueGold", {570, 236, 167, 102}, Of::Attr, As::Value}, {"SkorbisStrengthValue", {570, 236, 167, 102}, Of::Attr, As::Value},
	{"DexBG", {43, 547, 0, 0}, Of::Attr, As::Box}, {"DexTitle", {73, 560, 497, 102}, Of::Attr, As::Name},
	{"SkorbisDexterityValueBlue", {570, 560, 167, 102}, Of::Attr, As::Value}, {"SkorbisDexterityValueRed", {570, 560, 167, 102}, Of::Attr, As::Value},
	{"SkorbisDexterityValueGold", {570, 560, 167, 102}, Of::Attr, As::Value}, {"SkorbisDexterityValue", {570, 560, 167, 102}, Of::Attr, As::Value},
	{"VitalityBG", {43, 979, 0, 0}, Of::Attr, As::Box}, {"VitalityTitle", {73, 992, 497, 102}, Of::Attr, As::Name},
	{"SkorbisVitalityValueBlue", {570, 992, 167, 102}, Of::Attr, As::Value}, {"SkorbisVitalityValueRed", {570, 992, 167, 102}, Of::Attr, As::Value},
	{"SkorbisVitalityValueGold", {570, 992, 167, 102}, Of::Attr, As::Value}, {"SkorbisVitalityValue", {570, 992, 167, 102}, Of::Attr, As::Value},
	{"EnergyBG", {43, 1195, 0, 0}, Of::Attr, As::Box}, {"EnergyTitle", {73, 1206, 497, 102}, Of::Attr, As::Name},
	{"SkorbisEnergyValueBlue", {570, 1206, 167, 102}, Of::Attr, As::Value}, {"SkorbisEnergyValueRed", {570, 1206, 167, 102}, Of::Attr, As::Value},
	{"SkorbisEnergyValueGold", {570, 1206, 167, 102}, Of::Attr, As::Value}, {"SkorbisEnergyValue", {570, 1206, 167, 102}, Of::Attr, As::Value},
	{"DamageBG_L", {869, 234, 0, 0}, Of::Mid, As::Box}, {"Divider01", {1365, 249, 0, 0}, Of::Mid, As::Cut}, {"RatingBG_L", {869, 342, 0, 0}, Of::Mid, As::Box},
	{"Divider02", {1365, 358, 0, 0}, Of::Mid, As::Cut}, {"LeftSkillStats/Damage", {880, 247, 974, 84}, Of::Mid, As::Whole},
	{"LeftSkillStats/Damage/AttackDamageTitle", {0, 0, 488, 84}, Of::In, As::Name},
	{"LeftSkillStats/Damage/SkorbisLeftDamageTitleTip", {0, 0, 488, 84}, Of::In, As::Name},
	{"LeftSkillStats/Damage/AttackDamageStat", {490, 42, 486, 0}, Of::In, As::Value},
	{"LeftSkillStats/Damage/AttackDamageStatTop", {731, 42, 248, 0}, Of::In, As::Upper},
	{"LeftSkillStats/Damage/AttackDamageStatBottom", {490, 42, 248, 0}, Of::In, As::Lower},
	{"LeftSkillStats/Damage/SkorbisLeftDamageTip", {490, 0, 489, 84}, Of::In, As::Value}, {"LeftSkillStats/Rating", {880, 357, 974, 84}, Of::Mid, As::Whole},
	{"LeftSkillStats/Rating/AttackRatingTitle", {0, 0, 488, 84}, Of::In, As::Name},
	{"LeftSkillStats/Rating/SkorbisLeftRatingTitleTip", {0, 0, 488, 84}, Of::In, As::Name},
	{"LeftSkillStats/Rating/AttackRatingStat", {490, 42, 486, 0}, Of::In, As::Value},
	{"LeftSkillStats/Rating/AttackRatingStatTop", {490, 42, 248, 0}, Of::In, As::Upper},
	{"LeftSkillStats/Rating/AttackRatingStatBottom", {731, 42, 248, 0}, Of::In, As::Lower},
	{"LeftSkillStats/Rating/SkorbisLeftRatingTip", {490, 0, 489, 84}, Of::In, As::Value}, {"DamageBG_R", {869, 558, 0, 0}, Of::Mid, As::Box},
	{"Divider03", {1365, 574, 0, 0}, Of::Mid, As::Cut}, {"RatingBG_R", {869, 666, 0, 0}, Of::Mid, As::Box}, {"Divider04", {1365, 682, 0, 0}, Of::Mid, As::Cut},
	{"RightSkillStats/Damage", {880, 575, 974, 84}, Of::Mid, As::Whole}, {"RightSkillStats/Damage/AttackDamageTitle", {0, 0, 492, 84}, Of::In, As::Name},
	{"RightSkillStats/Damage/SkorbisRightDamageTitleTip", {0, 0, 492, 84}, Of::In, As::Name},
	{"RightSkillStats/Damage/AttackDamageStat", {490, 42, 488, 0}, Of::In, As::Value},
	{"RightSkillStats/Damage/AttackDamageStatTop", {490, 42, 248, 0}, Of::In, As::Upper},
	{"RightSkillStats/Damage/AttackDamageStatBottom", {731, 42, 248, 0}, Of::In, As::Lower},
	{"RightSkillStats/Damage/SkorbisRightDamageTip", {490, 0, 489, 84}, Of::In, As::Value}, {"RightSkillStats/Rating", {880, 683, 974, 84}, Of::Mid, As::Whole},
	{"RightSkillStats/Rating/AttackRatingTitle", {0, 0, 492, 84}, Of::In, As::Name},
	{"RightSkillStats/Rating/SkorbisRightRatingTitleTip", {0, 0, 492, 84}, Of::In, As::Name},
	{"RightSkillStats/Rating/AttackRatingStat", {490, 42, 488, 0}, Of::In, As::Value},
	{"RightSkillStats/Rating/AttackRatingStatTop", {490, 42, 248, 0}, Of::In, As::Upper},
	{"RightSkillStats/Rating/AttackRatingStatBottom", {731, 42, 248, 0}, Of::In, As::Lower},
	{"RightSkillStats/Rating/SkorbisRightRatingTip", {490, 0, 489, 84}, Of::In, As::Value}, {"Row05", {869, 774, 0, 0}, Of::Mid, As::Box},
	{"Divider05", {1365, 792, 0, 0}, Of::Mid, As::Cut}, {"ArmorClassTitle", {880, 788, 488, 89}, Of::Mid, As::Name},
	{"ArmorClass", {1371, 832, 488, 0}, Of::Mid, As::Value}, {"SkorbisDefenseTip", {1371, 788, 488, 89}, Of::Mid, As::Value},
	{"Row06", {869, 990, 0, 0}, Of::Mid, As::Two}, {"Divider06", {1365, 1007, 0, 0}, Of::Mid, As::Cut}, {"Divider07", {1610, 1007, 0, 0}, Of::Mid, As::Cut},
	{"StaminaTitle", {880, 1003, 488, 89}, Of::Mid, As::Name}, {"MaxStamina", {1625, 1048, 236, 0}, Of::Mid, As::Right},
	{"SkorbisStaminaTip", {1376, 1006, 485, 84}, Of::Mid, As::Value}, {"CurrentStamina", {1376, 1048, 236, 0}, Of::Mid, As::Left},
	{"Row07", {869, 1098, 0, 0}, Of::Mid, As::Two}, {"Divider08", {1365, 1115, 0, 0}, Of::Mid, As::Cut}, {"Divider09", {1610, 1115, 0, 0}, Of::Mid, As::Cut},
	{"HPTitle", {880, 1112, 489, 88}, Of::Mid, As::Name}, {"MaxHP", {1624, 1158, 236, 0}, Of::Mid, As::Right},
	{"SkorbisLifeTip", {1376, 1116, 484, 84}, Of::Mid, As::Value}, {"CurrentHP", {1376, 1158, 236, 0}, Of::Mid, As::Left},
	{"Row08", {869, 1206, 0, 0}, Of::Mid, As::Two}, {"Divider10", {1365, 1221, 0, 0}, Of::Mid, As::Cut}, {"Divider11", {1610, 1221, 0, 0}, Of::Mid, As::Cut},
	{"ManaTitle", {880, 1219, 489, 88}, Of::Mid, As::Name}, {"MaxMana", {1624, 1265, 236, 0}, Of::Mid, As::Right},
	{"SkorbisManaTip", {1376, 1223, 484, 84}, Of::Mid, As::Value}, {"CurrentMana", {1376, 1265, 236, 0}, Of::Mid, As::Left},
	{"FireResistanceBG", {1967, 775, 0, 0}, Of::Res, As::Box}, {"FireResistanceTitle", {1989, 795, 488, 79}, Of::Res, As::Name},
	{"FireText", {2481, 834, 197, 0}, Of::Res, As::Value}, {"SkorbisFireTip", {2481, 795, 197, 79}, Of::Res, As::Value},
	{"ColdResistanceBG", {1967, 883, 0, 0}, Of::Res, As::Box}, {"ColdResistanceTitle", {1989, 902, 488, 79}, Of::Res, As::Name},
	{"ColdText", {2481, 941, 197, 0}, Of::Res, As::Value}, {"SkorbisColdTip", {2481, 902, 197, 79}, Of::Res, As::Value},
	{"LightningResistanceBG", {1967, 991, 0, 0}, Of::Res, As::Box}, {"LightningResistanceTitle", {1989, 1010, 488, 79}, Of::Res, As::Name},
	{"LightningText", {2481, 1049, 197, 0}, Of::Res, As::Value}, {"SkorbisLightningTip", {2481, 1010, 197, 79}, Of::Res, As::Value},
	{"PoisonResistanceBG", {1967, 1099, 0, 0}, Of::Res, As::Box}, {"PoisonResistanceTitle", {1989, 1120, 488, 79}, Of::Res, As::Name},
	{"PoisonText", {2481, 1159, 197, 0}, Of::Res, As::Value}, {"SkorbisPoisonTip", {2481, 1120, 197, 79}, Of::Res, As::Value},
	{"SkorbisPadRow0", {1967, 1207, 0, 0}, Of::Res, As::Box}, {"SkorbisPhysResistTitle", {1989, 1228, 488, 79}, Of::Res, As::Name},
	{"SkorbisPhysResistText", {2481, 1228, 197, 79}, Of::Res, As::Value}, {"SkorbisPadRow1", {1967, 235, 0, 0}, Of::Res, As::Box},
	{"SkorbisMoveSpeedTitle", {1989, 256, 488, 79}, Of::Res, As::Name}, {"SkorbisMoveSpeedText", {2481, 256, 197, 79}, Of::Res, As::Value},
	{"SkorbisPadRow2", {1967, 343, 0, 0}, Of::Res, As::Box}, {"SkorbisAttackSpeedTitle", {1989, 364, 488, 79}, Of::Res, As::Name},
	{"SkorbisAttackSpeedText", {2481, 364, 197, 79}, Of::Res, As::Value}, {"SkorbisPadRow3", {1967, 451, 0, 0}, Of::Res, As::Box},
	{"SkorbisCastRateTitle", {1989, 472, 488, 79}, Of::Res, As::Name}, {"SkorbisCastRateText", {2481, 472, 197, 79}, Of::Res, As::Value},
	{"SkorbisPadRow4", {1967, 559, 0, 0}, Of::Res, As::Box}, {"SkorbisHitRecoveryTitle", {1989, 580, 488, 79}, Of::Res, As::Name},
	{"SkorbisHitRecoveryText", {2481, 580, 197, 79}, Of::Res, As::Value}, {"SkorbisPadRow5", {1967, 667, 0, 0}, Of::Res, As::Box},
	{"SkorbisBlockRateTitle", {1989, 688, 488, 79}, Of::Res, As::Name}, {"SkorbisBlockRateText", {2481, 688, 197, 79}, Of::Res, As::Value},
	{"LevelUpInfo/StrengthPointButton", {753, 236, 0, 0}, Of::Plus, As::Name}, {"LevelUpInfo/DexPointButton", {753, 560, 0, 0}, Of::Plus, As::Name},
	{"LevelUpInfo/VitalityPointButton", {753, 993, 0, 0}, Of::Plus, As::Name}, {"LevelUpInfo/EnergyPointButton", {753, 1208, 0, 0}, Of::Plus, As::Name},
	{"CombinedPointsInfo", {4, 1353, 2730, 64}, Of::Points, As::Name},
};
inline auto PlaceOf(const Moved& m, Look look, bool book) -> Rect {   // book = a page of the stat book is open (look "pages")
	Rect r = m.home;
	const bool column = m.of == Of::Mid || m.of == Of::Res;
	if (look == Look::Pages) {
		if (column && book) r.x = Away;
		else if (m.of == Of::Mid) r.x += MidOn;
		else if (m.of == Of::Points) { r.x = 43; r.w = 817; }
	} else if (look == Look::Column) {
		if (m.as == As::Box || m.as == As::Two || m.as == As::Cut) { r.x = Away; return r; }   // our narrow boxes take their place
		const auto put = [&](int x, int w) { r.x = x; r.w = w; };
		const int from = m.of == Of::In ? 0 : MidX;
		switch (m.of) {
		case Of::Attr: if (m.as == As::Name) put(AttrX + 46, 268); else put(AttrX + 342, 112); break;
		case Of::Plus: r.x = PlusX; break;
		case Of::Res:  if (m.as == As::Name) put(ResX + 18, 372); else put(ResX + 408, 130); break;
		case Of::Mid: case Of::In:
			switch (m.as) {
			case As::Whole: put(MidX, 550); break;
			case As::Name:  put(from + 10, 252); break;
			case As::Left:  put(from + 274, 128); break;
			case As::Right: put(from + 414, 128); break;
			case As::Upper: put(from + 274, 268); r.y -= LineUp; break;
			case As::Lower: put(from + 274, 268); r.y += LineUp; break;
			default:        put(from + 274, 268); break;
			}
			break;
		default: break;
		}
	}
	return r;
}

// ---- text widths (no measuring in the SDK): the advance tables of statbook_fontw.inc ----------------------------------------------------------
template <std::size_t N> inline auto Wide(const std::string& t, const short (&table)[N], int size) -> int {
	long sum = 0;
	for (const unsigned char c : t) sum += c >= 32 && c < 32 + N ? table[c - 32] : table[0];
	return static_cast<int>(sum * size * 4 / 3 / 1000) + 1;
}
template <std::size_t N> inline auto Cut(std::string t, const short (&table)[N], int size, int room) -> std::string {
	if (Wide(t, table, size) <= room) return t;
	while (t.size() > 3 && Wide(t + "..", table, size) > room) t.pop_back();
	return t + "..";
}
// A text has a normal and a small size (mod.js), the game takes the small one when the normal one does not fit. The game's largest look for a small
// screen writes with 40. That fits for some rows only and the list would have two sizes: so no text gets more room than it needs with 36.
inline constexpr int Small = 32, Even = 36;

// ---- the lines in columns ------------------------------------------------------------------------------------------------------------
struct Line { bool head = false; int idx = -1; std::string text, value; int colour = 0; bool zero = false; };   // idx = the row of the book
using Column = std::vector<int>;                          // numbers of lines
struct Mark { int col = 0, row = 0; auto operator==(const Mark&) const -> bool = default; };

// Two columns, one after the other. Cut before a heading, where the longer one is shortest. When that still has to scroll and a cut inside a section
// saves three rows or more: there, and the second column says the heading again.
inline auto Split(const std::vector<Line>& lines, bool two, int rows) -> std::vector<Column> {
	const int n = static_cast<int>(lines.size());
	std::vector<Column> cols(two ? 2 : 1);
	int at = n, best = INT_MAX, head = -1;
	bool again = false;
	const auto longer = [&](int i, int more) { return (std::max)(i, n - i + more); };
	if (two) {
		for (int i = 1; i <= n; ++i) if (i == n || lines[static_cast<std::size_t>(i)].head) if (const int l = longer(i, 0); l < best) { best = l; at = i; }
		if (best > rows) {
			int inside = INT_MAX, where = 0;
			for (int i = 2; i + 1 < n; ++i) {               // two rows at least on both sides of the cut
				const auto row = [&](int k) { return k >= 0 && k < n && !lines[static_cast<std::size_t>(k)].head; };
				if (row(i - 2) && row(i - 1) && row(i) && row(i + 1) && longer(i, 1) < inside) { inside = longer(i, 1); where = i; }
			}
			if (inside <= best - 3) { at = where; again = true; }
		}
	}
	for (int i = 0; i < n; ++i) {
		if (i == at && again) cols[1].push_back(head);
		if (lines[static_cast<std::size_t>(i)].head) head = i;
		cols[i < at ? 0 : 1].push_back(i);
	}
	return cols;
}

struct View {
	const std::vector<Line>* lines = nullptr;
	std::vector<Column> cols;
	int rows = BigRows, scroll = 0;
	Mark mark;

	[[nodiscard]] auto Size(int col) const -> int { return col >= 0 && col < static_cast<int>(cols.size()) ? static_cast<int>(cols[static_cast<std::size_t>(col)].size()) : 0; }
	[[nodiscard]] auto At(int col, int row) const -> const Line* {
		return row < 0 || row >= Size(col) ? nullptr : &(*lines)[static_cast<std::size_t>(cols[static_cast<std::size_t>(col)][static_cast<std::size_t>(row)])];
	}
	[[nodiscard]] auto Row(int col, int row) const -> bool { const Line* l = At(col, row); return l != nullptr && !l->head; }
	[[nodiscard]] auto Most() const -> int {
		int most = 0;
		for (int c = 0; c < static_cast<int>(cols.size()); ++c) most = (std::max)(most, Size(c) - rows);
		return most;
	}
	[[nodiscard]] auto Marked() const -> const Line* { return Row(mark.col, mark.row) ? At(mark.col, mark.row) : nullptr; }

	auto Near(int col, int row, int from, int to) const -> int {   // the row of the book nearest to that one, -1 = none
		int best = -1;
		for (int r = (std::max)(0, from); r < (std::min)(Size(col), to); ++r) if (Row(col, r) && (best < 0 || std::abs(r - row) < std::abs(best - row))) best = r;
		return best;
	}
	void Show() {                                             // the mark is seen, and the heading right above it too
		if (mark.row >= scroll + rows) scroll = mark.row - rows + 1;
		if (mark.row < scroll) scroll = mark.row;
		if (mark.row == scroll && scroll > 0 && !Row(mark.col, mark.row - 1)) --scroll;
		scroll = std::clamp(scroll, 0, Most());
	}
	void First() {
		scroll = 0;
		mark = {};
		for (int c = 0; c < static_cast<int>(cols.size()); ++c) if (const int r = Near(c, 0, 0, INT_MAX); r >= 0) { mark = {c, r}; return; }
	}
	void Keep() {                                             // new lines: the mark stays on something that is there
		scroll = std::clamp(scroll, 0, Most());
		mark.col = std::clamp(mark.col, 0, (std::max)(0, static_cast<int>(cols.size()) - 1));
		const int r = Near(mark.col, mark.row, 0, INT_MAX);
		if (r < 0) First(); else mark.row = r;
		ScrollBy(0);                                            // and inside the list
	}
	void ScrollBy(int by) {                                   // the right stick: the mark is taken along
		scroll = std::clamp(scroll + by, 0, Most());
		int r = Near(mark.col, mark.row, scroll, scroll + rows);
		if (r < 0) for (int c = 0; c < static_cast<int>(cols.size()) && r < 0; ++c) if (r = Near(c, mark.row, scroll, scroll + rows); r >= 0) mark.col = c;
		if (r >= 0) mark.row = r;
	}
	auto Step(int way) -> bool {                              // false = to the left and out, to the game's values
		if (way == StashPad::Up || way == StashPad::Down) {
			const int by = way == StashPad::Up ? -1 : 1;
			int r = mark.row + by;
			while (r >= 0 && r < Size(mark.col) && !Row(mark.col, r)) r += by;
			if (Row(mark.col, r)) mark.row = r;
			else if (by < 0) scroll = 0;                          // the heading over the first row
		} else {
			const int col = mark.col + (way == StashPad::Left ? -1 : 1);
			if (col < 0) return false;
			if (const int r = Near(col, mark.row, 0, INT_MAX); r >= 0) mark = {col, r};
		}
		Show();
		return true;
	}
};

// ---- where the rows of the book stand -------------------------------------------------------------------------------------------------
inline auto BigX(int col, bool scrolls) -> int { return col == 0 ? PageX : (scrolls ? ScrollEnd : PageEnd) - RowW; }
inline auto RowRect(Look look, const View& v, int col, int row) -> Rect {   // row = in its column
	const int i = row - v.scroll;
	return look == Look::Pages ? Rect {BigX(col, v.Most() > 0), Top + i * BigStep, RowW, BigH} : Rect {BookX, LowTop + i * LowStep, RowW, LowH};
}

// ---- the names of the pages ------------------------------------------------------------------------------------------------------------
inline constexpr const char* PageNames[] = {"Stats", "Offense", "Spells", "Defense", "Resistances", "Skills", "Utility"};
inline constexpr int PageN = 7, FilterN = 8;              // the filter: All Stats, the six pages, Charm Inventory
inline auto Turn(int page, int step, Look look) -> int { return std::clamp(page + step, 0, (look == Look::Column ? FilterN : PageN) - 1); }

// ---- our button line. The signs come from the game (getGlyphText), else they are letters ----------------------------------------------------------
struct Signs { std::string lt = "LT", rt = "RT", rs = "RS", a = "A", b = "B"; };
enum class Where { Ours, Plus, Game, None };              // where the focus is: on the book, on a plus button, on a value of the game, on nothing
inline auto HintLine(Look look, Where where, bool scrolls, bool details, const Signs& s) -> std::string {
	std::string t;
	const auto add = [&](const std::string& sign, const char* what) { t += (t.empty() ? "" : "     ") + sign + " " + what; };
	add(s.lt + " " + s.rt, look == Look::Column ? "Filter" : "Page");
	if (where == Where::Ours) add(s.a, details ? "Hide Details" : "Details");
	if (where == Where::Plus) add(s.a, "Hold: Spend a Point");
	if (scrolls) add(s.rs, "Scroll");
	add(s.b, "Close Menu");
	return t;
}

// ---- the pointer. The game gives the focus to what lies under its pointer (not seen with a controller), so the two always go together ----------------------
struct Point { float x = 0, y = 0; };
struct Under { bool in = false; Mark mark; };             // in = over the rows of the book; mark = the row there, or the nearest one
inline auto At(Look look, const View& v, float x, float y) -> Under {   // a place in units of the window
	const bool pages = look == Look::Pages;
	const float top = static_cast<float>(pages ? Top : LowTop), step = static_cast<float>(pages ? BigStep : LowStep);
	if (look == Look::Off || y < top || y >= static_cast<float>(Bottom)) return {};
	for (int c = static_cast<int>(v.cols.size()) - 1; c >= 0; --c) {
		const int from = pages ? BigX(c, v.Most() > 0) : BookX;
		if (x < static_cast<float>(from) || x >= static_cast<float>(from + RowW)) continue;
		const int row = v.Near(c, v.scroll + static_cast<int>((y - top) / step), v.scroll, v.scroll + v.rows);
		if (row >= 0) return {true, {c, row}};
	}
	return {};
}
inline auto MiddleOf(const Moved& m, Look look, bool book) -> int { const Rect r = PlaceOf(m, look, book); return r.y + (r.h > 0 ? r.h / 2 : 52); }   // a plus button is 104 high
// To the left and out of the book: the plus button nearest in height, without one the name of the game's value nearest in height (it carries a tooltip)
inline auto LeaveTo(Look look, int y, const std::vector<std::string>& plus) -> const Moved* {   // plus = the plus buttons that are there
	const Moved* best = nullptr;
	const auto nearer = [&](const Moved& m) { if (best == nullptr || std::abs(MiddleOf(m, look, true) - y) < std::abs(MiddleOf(*best, look, true) - y)) best = &m; };
	for (const auto& m : Game) if (m.of == Of::Plus && std::find(plus.begin(), plus.end(), m.path) != plus.end()) nearer(m);
	if (best != nullptr) return best;
	for (const auto& m : Game) if (m.as == As::Name && m.of == (look == Look::Column ? Of::Res : Of::Attr)) nearer(m);
	return best;
}
// Up or down from a value of the game: the next of those names, nullptr = it was the last one
inline auto NextName(Look look, int y, int way) -> const Moved* {
	const Moved* best = nullptr;
	for (const auto& m : Game) {
		if (m.as != As::Name || m.of != (look == Look::Column ? Of::Res : Of::Attr)) continue;
		const int away = way == StashPad::Up ? y - MiddleOf(m, look, true) : MiddleOf(m, look, true) - y;
		if (away > 20 && (best == nullptr || away < std::abs(MiddleOf(*best, look, true) - y))) best = &m;
	}
	return best;
}
inline constexpr Point Calm {400, 460};                   // between two attributes: nothing of the game's lies there

// ---- who gets which button. The bits of D2RL::Input::ControllerButton (character_tab.inc compares them) ---------------------------------------------
enum Button : std::uint32_t { PadUp = 0x1, PadDown = 0x2, PadLeft = 0x4, PadRight = 0x8, PadStart = 0x10, PadSelect = 0x20, PadL3 = 0x40, PadR3 = 0x80, PadLB = 0x100, PadRB = 0x200,
	PadLT = 0x400, PadRT = 0x800, PadA = 0x1000, PadB = 0x2000, PadX = 0x4000, PadY = 0x8000 };
inline constexpr std::uint32_t PadWays = PadUp | PadDown | PadLeft | PadRight;
struct Situation {
	bool  live = false;                                     // the tab is open with our part, and nothing lies over it
	bool  book = false;                                     // rows of the book are shown: every page but Stats, the look "column" always
	bool  scrolls = false;                                  // more rows than fit
	Where where = Where::None;
};
enum class Act { Game, Nothing, Back, Next, Step, Take, Details, Name };   // Game = the game gets the button; Take = the focus comes to the book; Name = to the next name of the game's values
inline auto ActOf(std::uint32_t button, const Situation& s) -> Act {
	if (!s.live) return Act::Game;
	if (button == PadLT) return Act::Back;
	if (button == PadRT) return Act::Next;
	if (button == PadSelect) return Act::Nothing;           // the game's own Advanced Stats would lie over ours
	if (!s.book) return Act::Game;
	const bool way = (button & PadWays) != 0;
	switch (s.where) {
	case Where::Ours: return way ? Act::Step : button == PadA ? Act::Details : Act::Game;
	case Where::None: return way ? Act::Take : Act::Game;
	// The book is the last thing on the right, nothing is on the left (the game keeps its own values there, far outside the window). On a value the game has
	// nothing for up and down either: it would drink the potion of that way
	case Where::Plus: return button == PadRight ? Act::Take : button == PadLeft ? Act::Nothing : Act::Game;
	default:          return button == PadRight ? Act::Take : button == PadLeft ? Act::Nothing : way ? Act::Name : Act::Game;
	}
}

// Which presses are ours. Who took the press gets its end too, also when the window closed in between.
// The left stick: the game keeps a place of its own for it, goes on from there with every push, wherever the pointer was put meanwhile, and takes the
// pointer's place over only when it sees the stick at rest, exactly 0, 0. So a push belongs to one from beginning to end, the rest always goes to the
// game, and after we moved the pointer (Put) the next push over the game's values is led by us, at about the game's speed.
class Presses {
public:
	enum class Kind { Down, Repeat, Up };
	enum class Owner { Nobody, Game, Ours, Led };
	struct Answer { bool ours = false; Act act = Act::Game; int way = 0; };

	auto Press(Kind kind, std::uint32_t code, std::uint32_t remap, const Situation& s) -> Answer {   // remap = what another plugin made of the button
		if (kind == Kind::Repeat) return {(owned_ & code) != 0};
		if (kind == Kind::Up) {
			if (button_ == static_cast<int>(code)) button_ = 0;
			const bool ours = (owned_ & code) != 0;
			owned_ &= ~code;
			return {ours};
		}
		const Act act = remap != 0 && remap != code ? Act::Game : ActOf(code, s);
		if (act == Act::Game) { owned_ &= ~code; return {}; }
		owned_ |= code;
		const int way = act == Act::Step || act == Act::Name ? static_cast<int>(code) : 0;
		if (way != 0) button_ = way;
		return {true, act, way};
	}
	auto Stick(float x, float y, const Situation& s) -> Answer {
		if (x == 0 && y == 0) { left_ = Owner::Nobody; put_ = false; push_ = 0; return {}; }
		if (left_ == Owner::Nobody) left_ = !s.live ? Owner::Game : s.where == Where::Ours ? Owner::Ours : put_ ? Owner::Led : Owner::Game;
		if (!s.live) left_ = Owner::Game;                      // the window is closed: a push that is still held is for the character
		if (left_ == Owner::Game) { push_ = 0; return {}; }
		if (left_ == Owner::Led || s.where != Where::Ours) { push_ = 0; return {true, Act::Nothing}; }   // it led out of the book: nothing more until it was let go
		const float push = x * x + y * y, ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
		const int way = push <= (push_ != 0 ? 0.16F : 0.36F) ? 0 : ax > ay ? (x > 0 ? StashPad::Right : StashPad::Left) : (y > 0 ? StashPad::Up : StashPad::Down);
		if (way == push_) return {true, Act::Nothing};
		push_ = way;
		return {true, way != 0 ? Act::Step : Act::Nothing, way};
	}
	auto RightStick(float x, float y, const Situation& s) -> bool { return One(right_, x != 0 || y != 0, s.live && s.scrolls, s.live); }
	auto Trigger(bool right, float pull, const Situation& s) -> bool { return One(trigger_[right ? 1 : 0], pull > 0, s.live, true); }   // the pull as a number: like its button

	void Put() { put_ = true; }                            // we moved the pointer, the game does not know that place yet
	void Stop() { button_ = push_ = 0; }                   // a way that is held goes on no more. put_ stays: only a rest of the stick ends it, also with the window closed
	[[nodiscard]] auto Way() const -> int { return button_ != 0 ? button_ : push_; }   // the way that is held, 0 = none
	[[nodiscard]] auto Stick() const -> Owner { return left_; }
	[[nodiscard]] auto Moves() const -> bool { return left_ == Owner::Game || left_ == Owner::Led; }   // the pointer is on its way
	[[nodiscard]] auto Scrolls() const -> bool { return right_ == Owner::Ours; }

private:
	static auto One(Owner& who, bool pushed, bool wanted, bool keep) -> bool {
		if (!pushed) { const bool ours = who == Owner::Ours; who = Owner::Nobody; return ours; }
		if (who == Owner::Nobody) who = wanted ? Owner::Ours : Owner::Game;
		if (!keep) who = Owner::Game;
		return who == Owner::Ours;
	}
	std::uint32_t owned_ = 0;
	int           button_ = 0, push_ = 0;                  // held: a way of the D-pad, of the stick
	bool          put_ = false;
	Owner         left_ = Owner::Nobody, right_ = Owner::Nobody, trigger_[2] {};
};

// A push that we lead: the next place of the pointer, in pixels
class Lead {
public:
	void Stop() { moves_ = false; }
	auto Step(float x, float y, const Point& pointer, float height, std::int64_t now, Point* to) -> bool {   // up is positive; height = of the game's window. false = it stays
		if (x * x + y * y < 0.0025F) { moves_ = false; return false; }
		if (!moves_) { moves_ = true; at_ = pointer; since_ = last_ = now; return false; }
		const auto away = [](float a, float b) { return a > b + 3 || b > a + 3; };
		if (away(at_.x, pointer.x) || away(at_.y, pointer.y)) at_ = pointer;   // something else has moved it, or it stood at the border
		const float part = (std::min)(1.0F, 0.3F + 0.7F * static_cast<float>(now - since_) / 250);   // a quarter of a second until the full speed
		const float way  = height * 0.75F * part * static_cast<float>((std::min)(now - last_, std::int64_t {50})) / 1000;
		last_ = now;
		at_   = {at_.x + x * way, at_.y - y * way};
		*to   = at_;
		return true;
	}
private:
	bool         moves_ = false;
	Point        at_;
	std::int64_t since_ = 0, last_ = 0;
};

// The right stick: rows from a push, faster the further it is pushed
class Scroller {
public:
	auto Rows(float y, int ms) -> int {                     // up is positive; how many rows on
		const float force = y < 0 ? -y : y;
		if (force < 0.25F) { rest_ = 0; return 0; }
		const float part = (force - 0.25F) / 0.75F;
		rest_ += (y > 0 ? -1.0F : 1.0F) * (4.0F + 22.0F * part * part) * static_cast<float>(ms) / 1000.0F;
		const int rows = static_cast<int>(rest_);
		rest_ -= static_cast<float>(rows);
		return rows;
	}
private:
	float rest_ = 0;
};

// Is the widget where the layout or one of our looks puts it? The game keeps places over a game, so one of ours can still be there.
inline auto Known(const Moved& m, const Rect& now) -> bool {
	for (const Look look : {Look::Off, Look::Pages, Look::Column}) for (const bool book : {false, true}) {
		const Rect r = PlaceOf(m, look, book);
		if (now.x == r.x && now.y == r.y && ((m.home.w == 0 && m.home.h == 0) || (now.w == r.w && now.h == r.h))) return true;
	}
	return false;
}

// ---- everything that is drawn --------------------------------------------------------------------------------------------------------------
struct State {
	Look look = Look::Off;
	int page = 0;                                           // PageNames, or the number of the filter
	std::string filter;                                     // its name (look "column")
	View view;                                              // empty on the page Stats
	bool ours = false, details = false;                     // the focus is on the book; its tooltip is wanted
	std::string message, hint;                              // instead of rows; the button line
	Signs signs;
};
struct Place { std::string name; Rect r; std::string text; bool shown = false, game = false, hasText = false; };
inline constexpr const char* ColourNames[] = {"W", "R", "B", "Y", "G", "M", "O", "Gr"};
inline constexpr int GreyColour = 7;

template <std::size_t N, std::size_t M> inline auto Places(const State& s, const short (&exocet)[N], const short (&formal)[M]) -> std::vector<Place> {
	std::vector<Place> all;
	const bool column = s.look == Look::Column, pages = s.look == Look::Pages, book = column || (pages && s.page > 0);
	for (const auto& m : Game) all.push_back({m.path, PlaceOf(m, s.look, book), "", true, true, false});
	const auto put = [&](const std::string& name, bool on, const Rect& r) { all.push_back({name, r, "", on, false, false}); };
	const auto text = [&](const std::string& name, bool on, const Rect& r, const std::string& t) { all.push_back({name, r, t, on, false, true}); };
	const auto middle = [](int x, int w, int y, int h) { return Rect {x - w / 2, y - h / 2, w, h}; };
	const auto num = [](const char* name, int i) { return name + std::to_string(i); };

	// the narrow boxes and the line
	int attr = 0, one = 0, two = 0, res = 0;
	for (const auto& m : Game) {
		if (m.as == As::Two) put(num("SbPadTwo", two++), column, {MidX, m.home.y});
		if (m.as != As::Box) continue;
		if (m.of == Of::Attr) put(num("SbPadAttr", attr++), column, {AttrX, m.home.y});
		if (m.of == Of::Mid) put(num("SbPadOne", one++), column, {MidX, m.home.y});
		if (m.of == Of::Res) put(num("SbPadRes", res++), column, {ResX, m.home.y});
	}
	put("SbPadLine", s.look != Look::Off, {pages ? PagesLineX : ColumnLineX, 213});
	put("SbPadEnd", pages, {PagesLineX, 1350});

	// the pages in the bar at the bottom: the same gap between all names
	constexpr int SignW = 100;
	const int from = PageX + SignW, to = PageEnd - SignW;
	int sum = 0;
	for (const char* n : PageNames) sum += Wide(n, exocet, Small);
	const int gap = (to - from - sum) / PageN;
	int x = from + gap / 2;
	Rect under {};
	for (int i = 0; i < PageN; ++i) {
		const int w = Wide(PageNames[i], exocet, Small), room = Wide(PageNames[i], exocet, Even);
		text(num("SbPadPage", i), pages && i != s.page, middle(x + w / 2, room, BarMid, 64), PageNames[i]);
		text(num("SbPadPageOn", i), pages && i == s.page, middle(x + w / 2, room, BarMid, 64), PageNames[i]);
		if (i == s.page) under = {x, BarMid + 24, w, Thick};
		x += w + gap;
	}
	put("SbPadPageLine", pages, under);
	const int signY = column ? Top + PickH / 2 : BarMid;
	text("SbPadLT", s.look != Look::Off, middle(column ? BookX + 45 : PageX + 45, 90, signY, 64), s.signs.lt);
	text("SbPadRT", s.look != Look::Off, middle(column ? BookX + RowW - 45 : PageEnd - 45, 90, signY, 64), s.signs.rt);
	put("SbPadPick", column, {PickX, Top});
	text("SbPadPickText", column, {PickX + 12, Top, 656 - 24, PickH - 4}, s.filter);

	// the rows
	const bool scrolls = book && s.view.Most() > 0;
	const int cols = column ? 1 : 2, rows = column ? LowRows : BigRows;
	for (int i = 0; i < Slots; ++i) {
		const int col = i / rows, row = s.view.scroll + i % rows;
		const Line* l = book && col < cols ? s.view.At(col, row) : nullptr;
		const bool head = l != nullptr && l->head, line = l != nullptr && !l->head;
		const Rect r = l != nullptr ? RowRect(s.look, s.view, col, row) : Rect {0, 0, 10, 10};
		const int mid = r.y + (column ? LowMid : BigMid), high = column ? 56 : 84;
		put(num("SbPadRow", i), line && !column, {r.x, r.y});
		put(num("SbPadLow", i), line && column, {r.x, r.y});
		const std::string label = line ? Cut(l->text, formal, Small, LabelRoom) : "", value = line ? l->value : "", name = head ? l->text : "";
		const Rect at {r.x + LabelX, mid - high / 2, (std::min)(LabelRoom, Wide(label, formal, Even)), high};
		text(num("SbPadL", i), line && !l->zero, at, label);
		text(num("SbPadLg", i), line && l->zero, at, label);
		for (int c = 0; c <= GreyColour; ++c)
			text(std::string("SbPadV") + ColourNames[c] + std::to_string(i), line && c == (l->zero ? GreyColour : l->colour),
				middle(r.x + ValueX + ValueRoom / 2, (std::min)(ValueRoom, Wide(value, exocet, Even)), mid, high), value);
		const int w = (std::min)(Wide(name, exocet, Even), RowW - 80), side = (RowW - w) / 2 - 30;
		text(num("SbPadH", i), head, middle(r.x + RowW / 2, w, mid, high), name);
		put(num("SbPadHl", i), head, {r.x + 14, mid - 1, side, Thick});
		put(num("SbPadHr", i), head, {r.x + RowW - 14 - side, mid - 1, side, Thick});
	}
	put("SbPadScroll", scrolls, {TrackX, Top});
	put("SbPadKnob", scrolls, {KnobX, KnobTop + (scrolls ? KnobWay * s.view.scroll / s.view.Most() : 0)});
	text("SbPadMsg", book && !s.message.empty(), column ? Rect {BookX + 40, LowTop, RowW - 80, 300} : Rect {PageX + 40, Top, PageEnd - PageX - 80, 300}, s.message);

	// the mark: four lines round the row, the button that carries the tooltip lies on it
	const Line* marked = book ? s.view.Marked() : nullptr;
	const bool on = marked != nullptr && s.view.mark.row >= s.view.scroll && s.view.mark.row < s.view.scroll + rows;
	const Rect m = on ? RowRect(s.look, s.view, s.view.mark.col, s.view.mark.row) : Rect {0, 0, 10, 10};
	put("SbPadGo", on, m);
	const bool lit = on && s.ours;
	const Rect o {m.x - Thick, m.y - 1, m.w + 2 * Thick, m.h + Thick};
	put("SbPadMark0", lit, {o.x, o.y, o.w, Thick});
	put("SbPadMark1", lit, {o.x, o.y + o.h - Thick, o.w, Thick});
	put("SbPadMark2", lit, {o.x, o.y, Thick, o.h});
	put("SbPadMark3", lit, {o.x + o.w - Thick, o.y, Thick, o.h});

	put("SbPadBar", s.look != Look::Off, {-67, 1487});
	text("SbPadHint", s.look != Look::Off, {-67, 1487, 2880, 103}, s.hint);
	return all;
}

}  // namespace CharPad
