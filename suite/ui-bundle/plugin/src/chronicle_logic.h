// Skorbis UI Bundle - Chronicle tab: the rules without any game call (tested offline: plugin/tests/chronicle_test.cpp).
// Item list, item -> place, counting, filter, pages with their places and set boxes, which shared stash pages take items, free room, the carry-one rule.
#pragma once

#include "chronicle_layout.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Chronicle {

struct Entry {
	int kind;                // 0 unique, 1 set item, 2 runeword
	int cats;                // bit = category (Cats below); a runeword can be in two (Spirit: Weapons + Shields)
	int type;                // uniques: index into Types
	int id;                  // row in UniqueItems or SetItems = ItemInfo::qualityRecordId (runewords: row in Runes, not used in the game)
	const char* code[3];     // base item: normal, exceptional, elite (a cube upgrade changes the base, not the item)
	int level, w, h;
	int carry;               // carry-one group (Annihilus, Hellfire Torch, Gheed's Fortune), 0 = none
	const char* name;        // English
	const char* key;         // the game's string key
	const char* set;         // English
	const char* setKey;
	const char* runes;
	const char* picture;     // empty for runewords: they show the empty slot of their category
};
inline constexpr Entry Entries[] = {
#include "chronicle_items.inc"
};
inline constexpr int EntryN = static_cast<int>(sizeof(Entries) / sizeof(Entries[0]));
inline constexpr int KindN = 3, CatMax = 4, TypeMax = 13;
inline constexpr int KUnique = 0, KSet = 1, KRuneword = 2;
// button texts; the uniques' types = the pages of the Skorbis Ingame Wiki (same order as tools/gen_chronicle_items.py)
inline constexpr const char* KindName[KindN] = {"Uniques", "Sets", "Runewords"};
inline constexpr const char* CatName[KindN][CatMax] = {
	{"Weapons", "Armor", "Jewelry & Charms", nullptr}, {"Common Sets", "Uncommon Sets", "Class Sets", nullptr}, {"Weapons", "Helmets", "Armors", "Shields"}};
inline constexpr const char* TypeName[CatMax][TypeMax] = {
	{"Axes", "Maces", "Swords", "Daggers", "Throwing", "Spears", "Polearms", "Bows", "Crossbows", "Scepters", "Staves", "Wands", "Class"},
	{"Helmets", "Armors", "Shields", "Gloves", "Boots", "Belts"}, {"Amulets", "Rings", "Charms & Jewels"}, {}};
inline auto CatCount(int kind) -> int { int n = 0; while (n < CatMax && CatName[kind][n] != nullptr) ++n; return n; }
inline auto TypeCount(int cat) -> int { int n = 0; while (n < TypeMax && TypeName[cat][n] != nullptr) ++n; return n; }

enum class Kind { Other, Unique, Set };

inline auto CodeText(std::uint32_t code) -> std::string {   // "cm1 " -> "cm1"
	std::string s;
	for (int i = 0; i < 4; ++i) {
		const char c = static_cast<char>((code >> (8 * i)) & 0xFF);
		if (c == 0 || c == ' ') break;
		s.push_back(c);
	}
	return s;
}

// The place of an item, -1 = none. The base must fit too: with a mod that changed the item tables the same row number can be
// another item, and that one must not land in a wrong place.
inline auto FindPlace(Kind kind, int id, std::uint32_t code) -> int {
	if (kind == Kind::Other || id < 0) return -1;
	const std::string c = CodeText(code);
	for (int i = 0; i < EntryN; ++i) {
		const Entry& e = Entries[i];
		if (e.id != id || e.kind != (kind == Kind::Set ? KSet : KUnique)) continue;
		return c == e.code[0] || c == e.code[1] || c == e.code[2] ? i : -1;
	}
	return -1;
}

// Runewords: the item carries the number of its name's text. That number is only known in the game: ids[i] = the number for Entries[i], 0 = none.
inline auto FindRuneword(const std::vector<std::uint32_t>& ids, std::uint32_t nameId) -> int {
	if (nameId == 0) return -1;
	for (std::size_t i = 0; i < ids.size() && i < static_cast<std::size_t>(EntryN); ++i) if (ids[i] == nameId && Entries[i].kind == KRuneword) return static_cast<int>(i);
	return -1;
}

// One item in the shared stash. Copies are never merged: a count is the number of these.
struct Copy {
	int place = -1;                  // index into Entries
	std::uint32_t runtimeId = 0;
	int page = 0, x = 0, y = 0;      // page starts at 0
	bool ethereal = false;
	int sockets = 0, filled = 0, itemLevel = 0;
	std::uint32_t code = 0;          // base item
};
using Counts = std::array<int, static_cast<std::size_t>(EntryN)>;
inline auto CountCopies(const std::vector<Copy>& copies) -> Counts {
	Counts n {};
	for (const auto& c : copies) if (c.place >= 0 && c.place < EntryN) ++n[static_cast<std::size_t>(c.place)];
	return n;
}
inline auto CopiesOf(const std::vector<Copy>& copies, int place) -> std::vector<Copy> {   // in stash order
	std::vector<Copy> v;
	for (const auto& c : copies) if (c.place == place) v.push_back(c);
	std::sort(v.begin(), v.end(), [](const Copy& a, const Copy& b) {
		return a.page != b.page ? a.page < b.page : a.y != b.y ? a.y < b.y : a.x != b.x ? a.x < b.x : a.runtimeId < b.runtimeId;
	});
	return v;
}

struct Total { int have = 0, all = 0; };
inline auto InView(int place, int kind, int cat, int type) -> bool {   // -1 = any
	const Entry& e = Entries[place];
	return (kind < 0 || e.kind == kind) && (cat < 0 || (e.cats >> cat & 1) != 0) && (type < 0 || e.type == type);
}
inline auto CountTotal(const Counts& n, int kind, int cat = -1, int type = -1) -> Total {
	Total t;
	for (int i = 0; i < EntryN; ++i) {
		if (!InView(i, kind, cat, type)) continue;
		++t.all;
		if (n[static_cast<std::size_t>(i)] > 0) ++t.have;
	}
	return t;
}

enum class Filter { All, Have, Missing };
inline auto Passes(const Counts& n, int place, Filter f) -> bool { return f == Filter::All || (f == Filter::Have) == (n[static_cast<std::size_t>(place)] > 0); }
inline auto Shown(const Counts& n, int kind, int cat, int type, Filter f) -> std::vector<int> {
	std::vector<int> v;
	for (int i = 0; i < EntryN; ++i) if (InView(i, kind, cat, type) && Passes(n, i, f)) v.push_back(i);
	return v;
}

// ---- pages: where every place is drawn ---------------------------------------------------------------------------------------
struct Cell { int place = -1, x = 0, y = 0; bool inSet = false; };          // inSet = a piece in a set box
struct SetBox { int first = -1, x = 0, y = 0, w = 0, have = 0, all = 0; };   // first = place of its first piece
struct View { std::vector<Cell> cells; std::vector<SetBox> boxes; };
inline auto PlainPages(const std::vector<int>& places, int top) -> std::vector<View> {
	using namespace ChLayout;
	std::vector<View> v(1);
	for (const int p : places) {
		if (static_cast<int>(v.back().cells.size()) == PlaceN) v.emplace_back();
		const int i = static_cast<int>(v.back().cells.size());
		v.back().cells.push_back({p, Left + TilePX * (i % Cols), top + TilePY * (i / Cols), false});
	}
	return v;
}
// Sets stay whole: with the filter "Have" the sets you have a piece of, with "Missing" those that are not complete. In list order; a later
// set that fits fills the rest of a row.
inline auto SetPages(const Counts& n, int cat, Filter f) -> std::vector<View> {
	using namespace ChLayout;
	std::vector<std::vector<int>> sets;
	for (const int p : Shown(n, KSet, cat, -1, Filter::All)) {
		if (sets.empty() || std::string(Entries[sets.back().front()].setKey) != Entries[p].setKey) sets.emplace_back();
		sets.back().push_back(p);
	}
	if (f != Filter::All) std::erase_if(sets, [&](const std::vector<int>& s) { return std::none_of(s.begin(), s.end(), [&](int p) { return Passes(n, p, f); }); });
	std::vector<View> v(1);
	int row = 0;
	while (!sets.empty()) {
		if (row == SetRows) { v.emplace_back(); row = 0; }
		int x = Left, boxes = 0;
		for (auto s = sets.begin(); s != sets.end() && boxes < SetPerRow;) {
			const int k = static_cast<int>(s->size());
			SetBox b {s->front(), x, Grid2Y + SetPY * row, SetTilePX * k - (SetTilePX - TileW) + 2 * SetPad, 0, k};
			if (boxes > 0 && x + b.w > Right) { ++s; continue; }
			for (int i = 0; i < k; ++i) {
				const int p = (*s)[static_cast<std::size_t>(i)];
				if (n[static_cast<std::size_t>(p)] > 0) ++b.have;
				v.back().cells.push_back({p, x + SetPad + SetTilePX * i, b.y + SetHeadH, true});
			}
			v.back().boxes.push_back(b);
			x += b.w + SetGap;
			++boxes;
			s = sets.erase(s);
		}
		++row;
	}
	return v;
}
// uniques: the places begin below one or two rows of type buttons
inline auto UniqueTop(int types) -> int { return ChLayout::Grid3Y + (types > ChLayout::TypeCols ? ChLayout::TypePY : 0); }
// lines a text takes in a width (words as they are); wide(text) = its width
template <class Wide> inline auto LinesOf(const std::string& text, int room, Wide&& wide) -> int {
	int lines = 1;
	std::string line;
	for (std::size_t at = 0; at <= text.size();) {
		const auto end = (std::min)(text.find(' ', at), text.size());
		const std::string word = text.substr(at, end - at), more = line.empty() ? word : line + " " + word;
		if (!line.empty() && wide(more) > room) { ++lines; line = word; } else line = more;
		at = end + 1;
	}
	return lines;
}
// ---- what a tile shows -------------------------------------------------------------------------------------------------------
inline constexpr const char* ArtDir = "PANEL\\Skorbis\\Chronicle\\";
// the stone shape of a unique or set item you do not have: named like the item's picture (tools/gen_chronicle_art.py)
inline auto ReliefOf(int place) -> std::string {
	const std::string p = Entries[place].picture;
	return ArtDir + p.substr(p.rfind('\\') + 1);
}
// A picture at its real size in the middle of the tile's item area. rim = more on both sides together, up to the whole area.
struct Spot { int x = 0, y = 0, w = 0, h = 0; };
inline auto PicSpot(int place, int rim) -> Spot {
	using namespace ChLayout;
	const int w = (std::min)(PicW, Entries[place].w * ItemCell + rim), h = (std::min)(PicH, Entries[place].h * ItemCell + rim);
	return {PicX + (PicW - w) / 2, PicY + (PicH - h) / 2, w, h};
}
// A runeword shows the empty slot of the category it is looked at in; `cat` -1 (name search) or not one of its own = its first category.
inline auto SlotOf(int place, int cat) -> int {
	const int cats = Entries[place].cats;
	if (cat >= 0 && (cats >> cat & 1) != 0) return cat;
	int c = 0;
	while ((cats >> c & 1) == 0) ++c;
	return c;
}
// Its runes, placed like the game places sockets: 1, 1-1, 1-1-1, 2-2, 2-1-2, 2-2-2, on a helmet three as 2-1. Upper left corners of the rings.
inline auto RuneSpots(int n, bool helmet) -> std::vector<Spot> {
	using namespace ChLayout;
	static const std::vector<int> Lines[RuneMax + 1] = {{}, {1}, {1, 1}, {1, 1, 1}, {2, 2}, {2, 1, 2}, {2, 2, 2}};
	const std::vector<int> triangle {2, 1};
	const auto& lines = helmet && n == 3 ? triangle : Lines[std::clamp(n, 0, RuneMax)];
	std::vector<Spot> v;
	int y = RwPicY + (RwPicH - ItemCell * static_cast<int>(lines.size())) / 2 + (ItemCell - SocketS) / 2;
	for (const int k : lines) {
		for (int i = 0; i < k; ++i) v.push_back({PicX + PicW / 2 - SocketS / 2 + (k == 1 ? 0 : i == 0 ? -ItemCell / 2 : ItemCell / 2), y, SocketS, SocketS});
		y += ItemCell;
	}
	return v;
}
// Inside a set box the pieces go without the set's name: "Aldur's Advance" -> "Advance". Works on the names on show (any language): the words all
// pieces start with, up to the last one that ends in 's or s' if there is one ("Hsarus' Iron Heel" -> "Iron Heel").
inline auto ShortNames(const std::vector<std::string>& names) -> std::vector<std::string> {
	if (names.size() < 2) return names;
	std::size_t common = 0, owner = 0;
	for (std::size_t end = names[0].find(' '); end != std::string::npos; end = names[0].find(' ', end + 1)) {
		const std::string start = names[0].substr(0, end + 1);
		if (!std::all_of(names.begin(), names.end(), [&](const std::string& s) { return s.size() > start.size() && s.compare(0, start.size(), start) == 0; })) break;
		common = end + 1;
		if (end >= 2 && (names[0].compare(end - 2, 2, "'s") == 0 || names[0].compare(end - 2, 2, "s'") == 0)) owner = common;
	}
	if (owner > 0) common = owner;
	std::vector<std::string> v;
	for (const auto& s : names) v.push_back(s.substr(common));
	return v;
}

// ---- search by name: every word must be in the game's name, the English name or the set's name ----------------------------------
inline auto Lower(std::string s) -> std::string {   // ASCII only, other letters stay as they are
	for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
	return s;
}
inline auto Words(const std::string& s) -> std::vector<std::string> {
	std::vector<std::string> v;
	std::string w;
	for (const char c : Lower(s) + " ") {
		if (c != ' ') w.push_back(c);
		else if (!w.empty()) { v.push_back(w); w.clear(); }
	}
	return v;
}
// "Jah Ith Ber" -> the runes' pictures
inline auto RunePictures(int place) -> std::vector<std::string> {
	auto v = Words(Entries[place].runes);
	for (auto& s : v) s = "ITEMS\\misc\\rune\\" + s + "_rune";
	return v;
}
inline auto NameHas(int place, const std::string& shownName, const std::vector<std::string>& words) -> bool {
	const std::string hay = Lower(shownName + "\n" + Entries[place].name + "\n" + Entries[place].set);
	return std::all_of(words.begin(), words.end(), [&](const std::string& w) { return hay.find(w) != std::string::npos; });
}
inline auto Utf8(unsigned c) -> std::string {   // a typed character
	std::string s;
	if (c < 0x80) s.push_back(static_cast<char>(c));
	else if (c < 0x800) { s.push_back(static_cast<char>(0xC0 | (c >> 6))); s.push_back(static_cast<char>(0x80 | (c & 0x3F))); }
	else if (c < 0x10000) { s.push_back(static_cast<char>(0xE0 | (c >> 12))); s.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F))); s.push_back(static_cast<char>(0x80 | (c & 0x3F))); }
	return s;
}
inline void DropLast(std::string& s) {   // backspace: one whole character
	while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
	if (!s.empty()) s.pop_back();
}
// ---- where items go ------------------------------------------------------------------------------------------------------
// New items fill the shared stash pages from the end: the last page first, on it the last free spot, never below the page `lowest`
// (1 = the first shared page).
inline constexpr int LowestPage = 6;
struct FreePlace { int page = 0, x = 0, y = 0; };   // counted from 0

class Room {   // the free cells of one page
public:
	Room(int w, int h) : W(w), H(h), Used(static_cast<std::size_t>((std::max)(0, w) * (std::max)(0, h)), false) {}
	void Take(int x, int y, int w, int h) {
		for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) if (i >= 0 && j >= 0 && i < W && j < H) Used[At(i, j)] = true;
	}
	auto Fits(int w, int h) const -> bool {
		if (w <= 0 || h <= 0) return false;
		for (int y = 0; y + h <= H; ++y) for (int x = 0; x + w <= W; ++x) if (Free(x, y, w, h)) return true;
		return false;
	}
	auto Last(int w, int h, int& x, int& y) const -> bool {   // the free place nearest to the lower right corner, row by row
		if (w <= 0 || h <= 0) return false;
		for (y = H - h; y >= 0; --y) for (x = W - w; x >= 0; --x) if (Free(x, y, w, h)) return true;
		return false;
	}
private:
	auto At(int x, int y) const -> std::size_t { return static_cast<std::size_t>(y * W + x); }
	auto Free(int x, int y, int w, int h) const -> bool {
		for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) if (Used[At(i, j)]) return false;
		return true;
	}
	int W, H;
	std::vector<bool> Used;
};

// Taking out: the game allows one Annihilus, one Torch, one Gheed's on a character and deletes spare ones when it loads him.
// carried = the places of all items the character has now.
inline auto CarryConflict(int place, const std::vector<int>& carried) -> bool {
	if (place < 0 || place >= EntryN || Entries[place].carry == 0) return false;
	for (const int c : carried) if (c >= 0 && c < EntryN && Entries[c].carry == Entries[place].carry) return true;
	return false;
}

// The same item on both sides (window / game)? The number of an item can change hands, so everything else must fit as well.
struct Ident {
	std::uint32_t code = 0, quality = 0;
	int record = -1;
	std::uint32_t state = 0, level = 0, sockets = 0, filled = 0;
	std::uint32_t runeword = 0;   // number of its name, 0 = no runeword
	static auto Level(std::uint32_t l) -> std::uint32_t { return (std::min)(l, 99U); }   // the window's copy of an item ends at level 99, the game's does not (seen: 99 / 100)
	auto operator==(const Ident&) const -> bool = default;
};

// ---- texts ----------------------------------------------------------------------------------------------------------------
// The game's item text: colour codes (U+E07E or U+00FF 'c', + one sign) out, lines turned round (it is stored bottom-up).
inline auto PlainTip(const std::string& s) -> std::vector<std::string> {
	std::vector<std::string> lines(1);
	for (std::size_t i = 0; i < s.size(); ++i) {
		if (s.compare(i, 3, "\xEE\x81\xBE") == 0) { i += 3; continue; }
		if (s.compare(i, 3, "\xC3\xBF" "c") == 0) { i += 3; continue; }
		if (s[i] == '\r') continue;
		if (s[i] == '\n') lines.emplace_back();
		else lines.back().push_back(s[i]);
	}
	while (!lines.empty() && lines.back().empty()) lines.pop_back();
	std::reverse(lines.begin(), lines.end());
	while (!lines.empty() && lines.back().empty()) lines.pop_back();
	return lines;
}
inline auto PlainName(const std::string& s) -> std::string {   // first line, without grammar marks like "[fs]"
	const auto l = PlainTip(s);
	std::string n = l.empty() ? "" : l.back();
	while (!n.empty() && n.front() == '[') {
		const auto e = n.find(']');
		if (e == std::string::npos || e > 5) break;
		n.erase(0, e + 1);
	}
	return n;
}
inline auto CopyText(const Copy& c, const std::string& base) -> std::string {   // base = its name, runewords only
	std::string s = "Page " + std::to_string(c.page + 1) + (base.empty() ? "" : "   " + base) + "   iLvl " + std::to_string(c.itemLevel);
	if (c.ethereal) s += "   Eth";
	if (!base.empty()) return s;   // the sockets of a runeword are always full, and the line has no room for more
	if (c.sockets > 0) s += "   " + std::to_string(c.sockets) + (c.sockets == 1 ? " Socket" : " Sockets");
	if (c.filled > 0) s += ", " + std::to_string(c.filled) + " filled";
	return s;
}

}  // namespace Chronicle
