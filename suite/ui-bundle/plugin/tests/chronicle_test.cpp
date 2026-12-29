// Offline tests of the Chronicle Tab's rules (src/chronicle_logic.h, src/chronicle_layout.h): no game, no loader.
// Build: cmake ... -DSKORBIS_TESTS=ON, target chronicle_test; run it, exit code 0 = all good.
#include "../src/chronicle_layout.h"
#include "../src/chronicle_logic.h"
#include "../src/chronicle_pad.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

using namespace Chronicle;

static int Failed = 0, Checks = 0;
#define CHECK(x) do { ++Checks; if (!(x)) { ++Failed; std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static auto Code(const char* s) -> std::uint32_t {   // like the game: padded with blanks
	std::uint32_t v = 0;
	bool end = false;
	for (int i = 0; i < 4; ++i) { if (!end && s[i] == 0) end = true; v |= static_cast<std::uint32_t>(static_cast<unsigned char>(end ? ' ' : s[i])) << (8 * i); }
	return v;
}
static auto PlaceNamed(const char* name) -> int { for (int i = 0; i < EntryN; ++i) if (std::string(Entries[i].name) == name) return i; return -1; }

static void List() {
	CHECK(EntryN == 637);
	int n[KindN] {}, last = 0;
	std::set<std::pair<int, int>> ids;
	std::set<std::string> names;
	for (int i = 0; i < EntryN; ++i) {
		const auto& e = Entries[i];
		CHECK(e.kind >= last && e.kind < KindN);
		last = e.kind;
		++n[e.kind];
		CHECK(ids.insert({e.kind, e.id}).second);
		CHECK(names.insert(std::to_string(e.kind) + e.name).second);
		CHECK(e.name[0] != 0 && e.key[0] != 0);
		CHECK(e.kind == KRuneword ? e.picture[0] == 0 : std::string(e.picture).rfind("ITEMS\\", 0) == 0);
		CHECK((e.set[0] != 0) == (e.kind == KSet) && (e.setKey[0] != 0) == (e.kind == KSet) && (e.runes[0] != 0) == (e.kind == KRuneword));
		CHECK(e.cats > 0 && e.cats < (1 << CatCount(e.kind)));
		CHECK(e.type >= 0 && (e.kind == KUnique || e.type == 0));
		CHECK((e.cats & (e.cats - 1)) == 0 || e.kind == KRuneword);   // only runewords are in two categories
		if (e.kind == KRuneword) continue;
		CHECK(e.w >= 1 && e.w <= 2 && e.h >= 1 && e.h <= 4);
		for (const char* c : e.code) CHECK(FindPlace(e.kind == KSet ? Kind::Set : Kind::Unique, e.id, Code(c)) == i);   // every item finds its own place
	}
	CHECK(n[0] == 403 && n[1] == 135 && n[2] == 99);
	// every unique is behind exactly one type button, no button is empty, four pages at most (Body Armor: 37)
	int sum = 0;
	const Counts none {};
	for (int c = 0; c < CatCount(KUnique); ++c) for (int ty = 0; ty < TypeCount(c); ++ty) {
		const int k = CountTotal(none, KUnique, c, ty).all;
		CHECK(k > 0 && k <= 4 * ChLayout::PlaceN);
		sum += k;
	}
	CHECK(sum == 403);
	CHECK(TypeCount(0) == 13 && TypeCount(1) == 6 && TypeCount(2) == 3 && TypeCount(3) == 0);
}
static void Runewords() {
	std::vector<std::uint32_t> ids(static_cast<std::size_t>(EntryN), 0);
	const int spirit = PlaceNamed("Spirit"), enigma = PlaceNamed("Enigma");
	CHECK(spirit >= 0 && enigma >= 0);
	ids[static_cast<std::size_t>(spirit)] = 2718; ids[static_cast<std::size_t>(enigma)] = 20000; ids[0] = 55;
	CHECK(FindRuneword(ids, 2718) == spirit && FindRuneword(ids, 20000) == enigma);
	CHECK(FindRuneword(ids, 0) == -1 && FindRuneword(ids, 1) == -1 && FindRuneword({}, 2718) == -1 && FindRuneword(ids, 55) == -1);   // 55: not a runeword's place
	CHECK(std::string(Entries[enigma].runes) == "Jah Ith Ber" && InView(enigma, KRuneword, 2, -1) && !InView(enigma, KRuneword, 0, -1));
	CHECK(InView(spirit, KRuneword, 0, -1) && InView(spirit, KRuneword, 3, -1) && !InView(spirit, KRuneword, 1, -1));   // shown twice, counted once
	Counts n {};
	n[static_cast<std::size_t>(spirit)] = 2;
	CHECK(CountTotal(n, KRuneword).have == 1 && CountTotal(n, KRuneword).all == 99 && CountTotal(n, KRuneword, 0).have == 1 && CountTotal(n, KRuneword, 3).have == 1);
}
static void SetBoxes() {
	using namespace ChLayout;
	const Counts none {};
	int pieces = 0, boxes = 0;
	const int wantPages[3] = {7, 4, 4};
	for (int c = 0; c < CatCount(KSet); ++c) {
		const auto pages = SetPages(none, c, Filter::All);
		CHECK(static_cast<int>(pages.size()) == wantPages[c]);
		for (const auto& v : pages) {
			CHECK(static_cast<int>(v.cells.size()) <= PlaceN && static_cast<int>(v.boxes.size()) <= BoxN);
			std::size_t at = 0;
			for (std::size_t b = 0; b < v.boxes.size(); ++b) {
				const auto& s = v.boxes[b];
				CHECK(s.x >= Left && s.x + s.w <= Right && s.y >= Grid2Y && s.y + SetH + 12 <= LineY);
				for (std::size_t o = 0; o < b; ++o) CHECK(v.boxes[o].y != s.y || v.boxes[o].x + v.boxes[o].w < s.x);   // boxes side by side
				for (int k = 0; k < s.all; ++k, ++at) {   // the cells come box by box, inside their box, all of one set
					const auto& p = v.cells[at];
					CHECK(p.inSet && std::string(Entries[p.place].setKey) == Entries[s.first].setKey);
					CHECK(p.x >= s.x + SetPad && p.x + TileW == s.x + SetPad + SetTilePX * k + TileW && p.x + TileW <= s.x + s.w - SetPad && p.y >= s.y + SetHeadH && p.y + TileH <= s.y + SetH);
				}
				++boxes;
			}
			CHECK(at == v.cells.size());
			pieces += static_cast<int>(at);
		}
	}
	CHECK(pieces == 135 && boxes == 34);
	// filters keep a set whole
	Counts n {};
	const int gaze = PlaceNamed("Aldur's Stony Gaze"), advance = PlaceNamed("Aldur's Advance"), dec = PlaceNamed("Aldur's Deception"), rhythm = PlaceNamed("Aldur's Rhythm");
	n[static_cast<std::size_t>(gaze)] = 3;
	auto have = SetPages(n, 2, Filter::Have);
	CHECK(have.size() == 1 && have[0].boxes.size() == 1 && have[0].cells.size() == 4 && have[0].boxes[0].have == 1 && have[0].boxes[0].all == 4);
	auto boxesOf = [&](Filter f) { std::size_t k = 0; for (const auto& v : SetPages(n, 2, f)) k += v.boxes.size(); return k; };
	const std::size_t missing = boxesOf(Filter::Missing);
	CHECK(missing == boxesOf(Filter::All));
	for (const int p : {advance, dec, rhythm}) { CHECK(p >= 0); n[static_cast<std::size_t>(p)] = 1; }
	CHECK(boxesOf(Filter::Missing) == missing - 1);            // complete: gone from "Missing"
	CHECK(SetPages(none, 2, Filter::Have).size() == 1 && SetPages(none, 2, Filter::Have)[0].cells.empty());
	// names without the set's name
	auto is = [](const std::vector<std::string>& a, const std::vector<std::string>& b) { return ShortNames(a) == b; };
	CHECK(is({"Aldur's Stony Gaze", "Aldur's Advance"}, {"Stony Gaze", "Advance"}));
	CHECK(is({"Immortal King's Will", "Immortal King's Stone Crusher"}, {"Will", "Stone Crusher"}));
	CHECK(is({"Hsarus' Iron Heel", "Hsarus' Iron Fist"}, {"Iron Heel", "Iron Fist"}));
	CHECK(is({"Arctic Horn", "Arctic Furs"}, {"Horn", "Furs"}));
	CHECK(is({"Telling of Beads", "Laying of Hands"}, {"Telling of Beads", "Laying of Hands"}));
	CHECK(is({"Aldur", "Aldur Two"}, {"Aldur", "Aldur Two"}) && is({"One Piece"}, {"One Piece"}) && ShortNames({}).empty());
	for (int c = 0; c < 3; ++c) for (const auto& v : SetPages(none, c, Filter::All)) {   // the real names: short enough for two lines, never empty, never the same twice
		std::size_t at = 0;
		for (const auto& s : v.boxes) {
			std::vector<std::string> names;
			for (int k = 0; k < s.all; ++k) names.push_back(Entries[v.cells[at++].place].name);
			std::set<std::string> seen;
			for (const auto& x : ShortNames(names)) { CHECK(!x.empty() && x.size() <= 22); CHECK(seen.insert(x).second); }
		}
	}
}
static void Plain() {
	using namespace ChLayout;
	CHECK(PlainPages({}, Grid2Y).size() == 1 && PlainPages({}, Grid2Y)[0].cells.empty());
	std::vector<int> v(15, 7);
	for (const int top : {Grid2Y, UniqueTop(3), UniqueTop(TypeCount(0))}) {
		const auto p = PlainPages(v, top);
		CHECK(p.size() == 2 && p[0].cells.size() == 12 && p[1].cells.size() == 3 && p[1].cells[0].x == Left && p[1].cells[0].y == top);
		const auto& last = p[0].cells.back();
		CHECK(last.x + TileW <= Right && last.y + TileH + 12 <= LineY);
	}
	// pages of the types and of the runewords
	const Counts none {};
	auto pages = [&](int kind, int cat, int type) { return PlainPages(Shown(none, kind, cat, type, Filter::All), Grid2Y).size(); };
	CHECK(pages(KUnique, 0, 2) == 3 && pages(KUnique, 1, 0) == 3 && pages(KUnique, 1, 1) == 4 && pages(KUnique, 1, 2) == 3);
	CHECK(pages(KRuneword, 0, -1) == 5 && pages(KRuneword, 1, -1) == 2 && pages(KRuneword, 2, -1) == 2 && pages(KRuneword, 3, -1) == 1);
}
static void Tiles() {
	using namespace ChLayout;
	auto inside = [](const Spot& s) { return s.w > 0 && s.h > 0 && s.x >= PicX && s.y >= PicY && s.x + s.w <= PicX + PicW && s.y + s.h <= PicY + PicH; };
	for (int i = 0; i < EntryN; ++i) {
		const auto& e = Entries[i];
		if (e.kind == KRuneword) {
			const auto pics = RunePictures(i);
			CHECK(pics.size() >= 2 && pics.size() <= static_cast<std::size_t>(RuneMax));
			for (int cat = -1; cat < CatMax; ++cat) {
				const int slot = SlotOf(i, cat);
				CHECK((e.cats >> slot & 1) != 0 && (cat < 0 || (e.cats >> cat & 1) == 0 || slot == cat));
				CHECK(RuneSpots(static_cast<int>(pics.size()), slot == 1).size() == pics.size());
			}
			continue;
		}
		const auto item = PicSpot(i, 0), stone = PicSpot(i, ReliefRim);
		CHECK(item.w == 98 * e.w && item.h == 98 * e.h);          // real size
		CHECK(inside(item) && inside(stone) && stone.w >= item.w && stone.h >= item.h);
		CHECK(2 * item.x + item.w == 2 * PicX + PicW && 2 * item.y + item.h == 2 * PicY + PicH && 2 * stone.x + stone.w == 2 * PicX + PicW && 2 * stone.y + stone.h == 2 * PicY + PicH);   // in the middle
		CHECK(ReliefOf(i).rfind(ArtDir, 0) == 0 && ReliefOf(i).size() > std::string(ArtDir).size() && ReliefOf(i).find('\\', std::string(ArtDir).size()) == std::string::npos);
	}
	CHECK(ReliefOf(PlaceNamed("The Gnasher")) == "PANEL\\Skorbis\\Chronicle\\the_gnasher");
	const int enigma = PlaceNamed("Enigma"), spirit = PlaceNamed("Spirit");
	CHECK((RunePictures(enigma) == std::vector<std::string> {"ITEMS\\misc\\rune\\jah_rune", "ITEMS\\misc\\rune\\ith_rune", "ITEMS\\misc\\rune\\ber_rune"}));
	CHECK(SlotOf(spirit, 0) == 0 && SlotOf(spirit, 3) == 3 && SlotOf(spirit, -1) == 0 && SlotOf(spirit, 1) == 0 && SlotOf(enigma, -1) == 2);
	for (int n = 0; n <= RuneMax; ++n) for (const bool helmet : {false, true}) {
		const auto v = RuneSpots(n, helmet);
		CHECK(static_cast<int>(v.size()) == n);
		for (std::size_t a = 0; a < v.size(); ++a) {
			CHECK(inside(v[a]));
			for (std::size_t b = 0; b < a; ++b) CHECK(std::abs(v[a].x - v[b].x) >= SocketS || std::abs(v[a].y - v[b].y) >= SocketS);
		}
	}
	const auto line = RuneSpots(3, false), triangle = RuneSpots(3, true);
	CHECK(line[0].x == line[1].x && line[1].x == line[2].x && line[1].y - line[0].y == ItemCell);
	CHECK(triangle[0].y == triangle[1].y && triangle[1].x - triangle[0].x == ItemCell && triangle[2].y == triangle[0].y + ItemCell && triangle[2].x == line[0].x);
}
static void Mapping() {
	const int shako = PlaceNamed("Harlequin Crest");
	CHECK(shako >= 0);
	const auto& e = Entries[shako];
	CHECK(FindPlace(Kind::Unique, e.id, Code("uap")) == shako);
	CHECK(FindPlace(Kind::Unique, e.id, Code("rin")) == -1);      // same row, other base = other item tables
	CHECK(FindPlace(Kind::Other, e.id, Code("uap")) == -1);
	CHECK(FindPlace(Kind::Set, e.id, Code("uap")) != shako);
	CHECK(FindPlace(Kind::Unique, -1, Code("uap")) == -1);
	CHECK(FindPlace(Kind::Unique, 99999, Code("uap")) == -1);
	CHECK(FindPlace(Kind::Unique, 125, Code("hst")) == -1);       // Horadric Staff: a quest item
	CHECK(CodeText(Code("cm1")) == "cm1" && CodeText(0) == "");
}
static void Counting() {
	const int a = PlaceNamed("Annihilus"), b = PlaceNamed("Harlequin Crest");
	std::vector<Copy> v;
	auto add = [&](int place, std::uint32_t id, int page, int x, int y) { Copy c; c.place = place; c.runtimeId = id; c.page = page; c.x = x; c.y = y; v.push_back(c); };
	add(b, 1, 9, 0, 0); add(b, 2, 3, 4, 2); add(b, 3, 3, 0, 2); add(a, 4, 0, 0, 0); add(-1, 5, 0, 1, 0);
	const auto n = CountCopies(v);
	CHECK(n[static_cast<std::size_t>(b)] == 3 && n[static_cast<std::size_t>(a)] == 1);
	const auto c = CopiesOf(v, b);                                // copies stay separate items, in stash order
	CHECK(c.size() == 3 && c[0].runtimeId == 3 && c[1].runtimeId == 2 && c[2].runtimeId == 1);
	CHECK(CopiesOf(v, -1).size() == 1 && CopiesOf(v, 0).empty());
	const auto t = CountTotal(n, -1);
	CHECK(t.have == 2 && t.all == EntryN);
	CHECK(CountTotal(n, KUnique, 1, 0).have == 1 && CountTotal(n, KUnique, 2, 2).have == 1 && CountTotal(n, KSet).have == 0);
	for (int k = 0; k < KindN; ++k) for (int cat = 0; cat < CatCount(k); ++cat) {
		const auto all = Shown(n, k, cat, -1, Filter::All), have = Shown(n, k, cat, -1, Filter::Have), missing = Shown(n, k, cat, -1, Filter::Missing);
		CHECK(!all.empty() && all.size() == have.size() + missing.size() && static_cast<int>(all.size()) == CountTotal(n, k, cat).all);
	}
}
static void Free() {
	Room r(4, 4);
	CHECK(r.Fits(4, 4) && r.Fits(1, 1) && !r.Fits(5, 1) && !r.Fits(0, 1));
	r.Take(1, 0, 1, 4);
	CHECK(r.Fits(2, 4) && !r.Fits(3, 1));
	r.Take(2, 1, 2, 2);
	CHECK(!r.Fits(2, 2) && r.Fits(2, 1) && r.Fits(1, 4));
	r.Take(-1, -1, 9, 9);
	CHECK(!r.Fits(1, 1));
	CHECK(!Room(0, 0).Fits(1, 1));
	int x = -1, y = -1;
	Room p(16, 12);
	CHECK(p.Last(2, 3, x, y) && x == 14 && y == 9);      // an empty page: the lower right corner
	p.Take(14, 9, 2, 3);
	CHECK(p.Last(2, 3, x, y) && x == 12 && y == 9);      // then to the left
	CHECK(p.Last(1, 1, x, y) && x == 13 && y == 11);
	p.Take(0, 9, 14, 3);
	CHECK(p.Last(2, 4, x, y) && x == 14 && y == 5);      // then upward
	p.Take(0, 0, 16, 9);
	CHECK(!p.Last(1, 1, x, y) && !p.Fits(1, 1) && !Room(0, 0).Last(1, 1, x, y));
	Room full(16, 12);                                    // a page takes as many items as cells allow, none lies on another
	int put = 0;
	while (full.Last(2, 4, x, y)) { CHECK(full.Fits(2, 4) && x >= 0 && y >= 0 && x + 2 <= 16 && y + 4 <= 12); full.Take(x, y, 2, 4); ++put; }
	CHECK(put == 24);
}
static void CarryOne() {
	const int anni = PlaceNamed("Annihilus"), torch = PlaceNamed("Hellfire Torch"), shako = PlaceNamed("Harlequin Crest"), gheed = PlaceNamed("Gheed's Fortune");
	CHECK(CarryConflict(anni, {shako, anni}) && CarryConflict(torch, {torch}) && CarryConflict(gheed, {gheed}));
	CHECK(!CarryConflict(anni, {torch, gheed, shako}) && !CarryConflict(shako, {shako}) && !CarryConflict(anni, {}) && !CarryConflict(-1, {anni}));
}
static void Same() {
	const Ident a {Code("uap"), 7, 248, 0x10, 85, 1, 1};
	auto b = a;
	CHECK(a == b);
	b.filled = 0; CHECK(!(a == b));             // the gem was taken out in between: not the clicked state any more
	b = a; b.state = 0; CHECK(!(a == b));
	b = a; b.record = 3; CHECK(!(a == b));
	b = a; b.runeword = 5; CHECK(!(a == b));
}
static void Texts() {
	const auto l = PlainTip("\xEE\x81\xBE" "3Required Level: 62\nShako\n\xC3\xBF" "c4Harlequin Crest\n");
	CHECK(l.size() == 3 && l[0] == "Harlequin Crest" && l[1] == "Shako" && l[2] == "Required Level: 62");
	CHECK(PlainTip("").empty());
	CHECK(PlainTip("\xEE\x81\xBE").empty());    // code at the very end
	Copy c;
	c.page = 80; c.itemLevel = 85; c.ethereal = true; c.sockets = 1; c.filled = 1;
	CHECK(CopyText(c, "") == "Page 81   iLvl 85   Eth   1 Socket, 1 filled");
	c.ethereal = false; c.sockets = 0; c.filled = 0;
	CHECK(CopyText(c, "Mage Plate") == "Page 81   Mage Plate   iLvl 85");
}
static void Search() {
	const int shako = PlaceNamed("Harlequin Crest"), guard = PlaceNamed("Tal Rasha's Guardianship");
	CHECK(guard >= 0);
	CHECK(NameHas(shako, "Harlequin Crest", Words("  crest HARL ")) && !NameHas(shako, "Harlequin Crest", Words("harl x")));
	CHECK(NameHas(shako, "Harlekinskrone", Words("krone")) && NameHas(shako, "Harlekinskrone", Words("crest")));   // the game's language and English
	CHECK(NameHas(shako, "", Words("")) && Words("   ").empty());
	int set = 0;
	for (int i = 0; i < EntryN; ++i) if (Entries[i].kind == KSet && NameHas(i, "", Words(Entries[guard].set))) ++set;
	CHECK(set == 5);                            // the set's name finds all its parts
	std::string s = Utf8('a') + Utf8(0xF6) + Utf8(0x8D64);
	CHECK(s == "a\xC3\xB6\xE8\xB5\xA4");
	DropLast(s); CHECK(s == "a\xC3\xB6");
	DropLast(s); CHECK(s == "a");
	DropLast(s); DropLast(s); CHECK(s.empty());
	const auto wide = [](const std::string& t) { return static_cast<int>(t.size()); };
	CHECK(LinesOf("Tal Rasha's Fine-Spun Cloth", 15, wide) == 2 && LinesOf("Tal Rasha's Fine-Spun Cloth", 12, wide) == 3 && LinesOf("Sling", 2, wide) == 1 && LinesOf("", 5, wide) == 1);
	CHECK(PlainName("[fs]Krone") == "Krone" && PlainName("\xC3\xBF" "c4Shako") == "Shako" && PlainName("").empty() && PlainName("[") == "[");
}
// the frame lines after the game's rounding: place and size each on its own, at the usual heights of the window (the panels are made for 2160; 800 and 900 still lose a few)
static void Edges() {
	using namespace ChLayout;
	for (const int high : {720, 1080, 1440, 2160}) for (int x = 0; x < 60; ++x) for (int w = 60; w < 130; ++w) {
		const auto px = [&](int v) { return v * high / 2160; };
		const int left = px(x + EdgeW) - px(x), right = px(x) + px(w) - px(x + EdgeW) - px(w - 2 * EdgeW);
		CHECK(left >= 1 && right >= 1);
		if (high == 1440) CHECK(left == 2 && right == 2);
	}
}
static void Layout() {
	using namespace ChLayout;
	CHECK(TabW * TabCount == 390 * 4);
	CHECK(Left >= PlateX && Right <= PlateX + PlateW && KindRight < FilterX && FilterX < Right);
	CHECK(KindY + KindH <= CatY && CatY + CatH <= TypeY && TypeY + TypeH <= Grid3Y && CatY + CatH <= Grid2Y);
	CHECK(LineY + LineH <= BoxY && LineY + LineH <= PlateY + PlateH && BoxY + BoxH <= FootY + FootH && PlateY + PlateH == FootY);
	CHECK(FootX > 260 + 98 + 20 && FootX + FootW < 1388 - 20 && FootX <= BoxX && BoxX + BoxW <= FootX + FootW);   // the button slots 2 and 3 with their frames stay free
	CHECK(FrameX >= FootX && FrameX + FrameW <= FootX + FootW && FrameY >= FootY && FrameY + FrameH <= FootY + FootH);
	CHECK(SearchX + SearchW <= PageX - ArrowW && PageX + PageW + ArrowW <= SumX && SumX + SumW <= PlateX + PlateW);
	CHECK(TitleY >= BoxY && TitleY + TitleH <= BoxY + BoxLine && BoxY + BoxLine < InfoY && InfoY + InfoH <= CopyY && CopyY + CopyH * CopyRows <= HintY && HintY + HintH < BoxY + BoxH);
	CHECK(CopyX > BoxX && CopyX + CopyW < BoxX + BoxW);
	CHECK(NameY + NameH <= PicY && NameY + NameH <= RunesY && RunesY + RunesH <= RwPicY && RwPicY + RwPicH == PicY + PicH && PicX + PicW <= TileW && PicY + PicH <= TileH);
	CHECK(PicW == 2 * ItemCell && PicH == 4 * ItemCell && RuneS < SocketS && SetHeadH + TileH + SetFoot == SetH);
	CHECK(TilePX >= TileW && TilePY >= TileH && SetTilePX >= TileW && SetPY >= SetH);
}

// with a controller: from every spot of a page every other one is reached, and the way out to the inventory too
static void PadWalk(const std::vector<ButtonPlace>& buttons, const View& view) {
	const auto all = PadSpots(buttons, view);
	CHECK(all.size() == buttons.size() + view.cells.size());
	std::vector<std::vector<std::size_t>> to(all.size());
	bool out = false;
	for (std::size_t i = 0; i < all.size(); ++i) for (const int way : {StashPad::Up, StashPad::Down, StashPad::Left, StashPad::Right}) {
		const auto* n = PadNext(all, all[i], way);
		if (n != nullptr && (way == StashPad::Up || way == StashPad::Down))   // no row is jumped over
			for (const auto& s : all) CHECK(way == StashPad::Up ? !(s.y0 < all[i].y0 && s.y0 > n->y0) : !(s.y0 > all[i].y0 && s.y0 < n->y0));
		if (n != nullptr) to[i].push_back(static_cast<std::size_t>(n - all.data()));
		else if (way == StashPad::Right) out = true;
	}
	CHECK(out);
	const auto reach = [&](std::size_t from, bool back) {
		std::vector<bool> seen(all.size(), false);
		std::vector<std::size_t> todo {from};
		seen[from] = true;
		std::size_t n = 1;
		while (!todo.empty()) {
			const auto s = todo.back();
			todo.pop_back();
			for (std::size_t j = 0; j < all.size(); ++j) {
				const auto& ways = back ? to[j] : to[s];
				const bool goes = std::find(ways.begin(), ways.end(), back ? s : j) != ways.end();
				if (goes && !seen[j]) { seen[j] = true; ++n; todo.push_back(j); }
			}
		}
		return n;
	};
	CHECK(reach(0, false) == all.size());
	CHECK(reach(0, true) == all.size());
	for (const auto& a : all) for (const auto& b : all) CHECK(&a == &b || a.x1 <= b.x0 || b.x1 <= a.x0 || a.y1 <= b.y0 || b.y1 <= a.y0);   // nothing lies on something else
}
static void PadPages() {
	Counts n {};
	for (int i = 0; i < EntryN; i += 3) n[static_cast<std::size_t>(i)] = 1 + i % 4;
	for (const auto& g : Groups()) for (const Filter f : {Filter::All, Filter::Have, Filter::Missing}) {
		const auto views = g.kind == KSet ? SetPages(n, g.cat, f) : PlainPages(Shown(n, g.kind, g.cat, g.type, f), g.kind == KUnique ? UniqueTop(TypeCount(g.cat)) : ChLayout::Grid2Y);
		for (const auto& v : views) PadWalk(ButtonPlaces(g.kind, g.cat, false), v);
	}
	for (int k = 0; k < KindN; ++k) PadWalk(ButtonPlaces(k, 0, true), PlainPages({1, 2, 3}, ChLayout::Grid2Y)[0]);
	PadWalk(ButtonPlaces(KUnique, 0, false), View {});   // nothing found
	CHECK(TabOnBar(0) == 0 && TabOnBar(1) == 1 && TabOnBar(4) == 2 && TabOnBar(2) == 3 && TabOnBar(3) == 4);
	const auto all = Groups();
	CHECK(all.size() == 13 + 6 + 3 + 3 + 4);
	Group g = all[0];
	for (std::size_t i = 0; i < all.size(); ++i) { CHECK(g == all[i]); CHECK(NextGroup(NextGroup(g, 1), -1) == g); g = NextGroup(g, 1); }
	CHECK(g == all[0]);
	CHECK(static_cast<int>(std::string(PadKeys).size()) == PadKeyN);
	for (int k = 0; k < PadKeyN; ++k) for (const int way : {StashPad::Up, StashPad::Down, StashPad::Left, StashPad::Right}) { const int to = NextKey(k, way); CHECK(to < PadKeyN && (to >= 0 || (way == StashPad::Up && k < 10))); }
	// the button line: X says "put in" only on an item that has a place
	CHECK(PadLine({PadFocus::None}).empty() && PadLine({PadFocus::Other}).empty());
	CHECK(PadLine({PadFocus::Item, Area::Places, 0, false, true}).find("Put into") != std::string::npos && PadLine({PadFocus::Item}).find(SignX) == std::string::npos);
	CHECK(PadLine({PadFocus::Ours, Area::Places, 0}).find("Look") == std::string::npos && PadLine({PadFocus::Ours, Area::Places, 1}).find("the copy") != std::string::npos);
	PadLineOf list {PadFocus::Ours, Area::List, 2};
	CHECK(PadLine(list).find("Take out") != std::string::npos);
	list.only = true;   // Stash Anywhere for this tab alone: only the way back is named
	CHECK(PadLine(list).find("Take out") == std::string::npos && PadLine(list).find(SignA) == std::string::npos && PadLine(list).find("Back") != std::string::npos);
	PadLineOf hand;
	hand.focus = PadFocus::Ours;
	hand.hand = true;
	CHECK(PadLine(hand).find(SignX) == std::string::npos && PadLine(hand).find(SignA) == std::string::npos && PadLine(hand).find(SignB) != std::string::npos);
	hand.known = true;
	CHECK(PadLine(hand).find(std::string(SignA) + " Put into") != std::string::npos);
	hand.focus = PadFocus::Other;
	CHECK(PadLine(hand).find(std::string(SignX) + " Put into") != std::string::npos && PadLine(hand).find(std::string(SignA) + " Place") != std::string::npos);
	using namespace ChLayout;
	CHECK(SearchX + SearchW <= PageX - ArrowW - PadArrowGap && PageX + PageW + ArrowW + PadArrowGap <= SumX);
	CHECK(LineY + LineH <= PadBoxY && PadBoxY + PadBoxH <= PlateY + PadPlateH && PadBoxX == Left && PadBoxX + PadBoxW == Right);
	CHECK(PadTitleY >= PadBoxY && PadTitleY + TitleH <= PadInfoY + 4 && PadInfoY + InfoH <= PadNoteY && PadNoteY + PadNoteH <= PadBoxY + PadBoxH);
	CHECK(PadTextX + PadTextW <= PadBoxX + PadLineX && PadBoxX + PadLineX < PadCopyX && PadCopyX + PadCopyW < PadBoxX + PadBoxW);
	CHECK(PadCopyY > PadBoxY && PadCopyY + CopyH * CopyRows < PadBoxY + PadBoxH);
	CHECK(KeysX >= Left && KeysX + KeysW <= Right && KeysY + KeysH <= LineY && KeyX + KeyStepX * (KeyCols - 1) + KeyW <= KeysW);
}

int main() {
	List(); Runewords(); SetBoxes(); Plain(); Tiles(); Mapping(); Counting(); Free(); CarryOne(); Same(); Texts(); Search(); Layout(); Edges(); PadPages();
	std::printf("%d checks, %d failed\n", Checks, Failed);
	return Failed == 0 ? 0 : 1;
}
