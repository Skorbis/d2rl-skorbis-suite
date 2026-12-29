// Skorbis QoL Bundle - Armory: the pictures of worn gear as the inventory shows them, on the pages Equipment and Mercenaries: the colour the game gives a
// unique or set piece, and its sockets with what is in them. No SDK in here (tests/armory_look_tests.cpp, tests/armory_draw.cpp).
//
// The colour: the game's own numbers, in picture widgets of the data mod (mod.js armoryColours), one for each place and colour. The plugin only picks the one
// that fits. Without it (an older data mod) the piece has its plain picture.
// The sockets: the places are the game's (0x2A73C0), the look is that of "Always Show Sockets" of the UI Bundle; with that off they show as in the game,
// while the pointer or the mark of the controller is on the piece.
// What is in the sockets lies beside the saved build, "armory.sockets.<build>". Nothing but these pictures uses it: a build without it shows the runes of the
// pieces that are there, and Equip never looks at it.

#include "armory_mercs.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>

namespace Armory {

namespace {

#include "armory_colours.inc"

constexpr int           Cell = 98;                     // of the inventory
constexpr int           Format = 1;
constexpr std::uint32_t Set = 5, Unique = 7;           // D2RL::Items::Quality

auto Key(int index) -> std::string { return "armory.sockets." + std::to_string(index); }

// middle of each socket in half cells, by how many there are and the size of the piece; {0, 0} = the game has no place for that many
struct Half { int x, y; };
auto PlaceOf(int count, int width, int height, int i) -> Half {
	const auto column = [&](int x, int first, int step) { return Half {x, first + i * step}; };
	const int  middle = width;                          // of the piece, in half cells
	if (count == 1) return {width, height};
	if (width == 1) {
		if (count == 2 && height >= 2) return column(1, height - 1, 2);
		if (count == 3 && height >= 3) return column(1, height - 2, 2);
		if (count == 4 && height == 4) return column(1, 1, 2);
		return {0, 0};
	}
	if (width != 2) return {0, 0};
	static constexpr Half Three[] {{1, 1}, {3, 1}, {2, 3}};
	static constexpr Half Four[] {{1, -1}, {3, 1}, {1, 1}, {3, -1}};      // from the middle: the game fills them crosswise
	static constexpr Half Five[] {{2, 0}, {1, -2}, {3, 2}, {1, 2}, {3, -2}};
	switch (count) {
	case 2: return height == 1 ? Half {1 + 2 * i, 1} : height == 4 ? column(middle, 2, 4) : column(middle, height - 1, 2);
	case 3: return height == 2 ? Three[i] : height > 2 ? column(middle, height - 2, 2) : Half {0, 0};
	case 4: return height == 4 ? column(middle, 1, 2) : height > 1 ? Half {Four[i].x, height + Four[i].y} : Half {0, 0};
	case 5: return height > 2 ? Half {Five[i].x, height + Five[i].y} : Half {0, 0};
	case 6: return height > 2 ? Half {i < 3 ? 1 : 3, height - 2 + 2 * (i % 3)} : Half {0, 0};
	default: return {0, 0};
	}
}

template <typename T> auto Next(std::string_view& text, T& value) -> bool {   // a number and the one letter behind it
	const auto r = std::from_chars(text.data(), text.data() + text.size(), value);
	if (r.ec != std::errc() || r.ptr == text.data() + text.size()) return false;
	text.remove_prefix(static_cast<std::size_t>(r.ptr - text.data()));
	return true;
}

}  // namespace

// ---- what is in the sockets ------------------------------------------------------------------------------------------------------------------

auto SocketAt(int count, int width, int height, int i) -> std::pair<int, int> {
	const Half at = i >= 0 && i < count ? PlaceOf(count, width, height, i) : Half {0, 0};
	return {at.x, at.y};
}

auto WithPictures(Sockets now, const Sockets& saved) -> Sockets {
	if (!now.known) return saved;
	if (!saved.known || now.in.size() != saved.in.size()) return now;
	for (std::size_t i = 0; i < now.in.size(); ++i) {
		const Filling &a = now.in[i], &b = saved.in[i];
		if (a.code != b.code || a.quality != b.quality || a.record != b.record) return now;
	}
	for (std::size_t i = 0; i < now.in.size(); ++i) if (now.in[i].graphic == 0) now.in[i].graphic = saved.in[i].graphic;
	return now;
}

// What is in the sockets stands behind the piece itself, each from a full byte on and written like an item that lies free: the code from bit 62 on, a jewel's
// seed from bit 87 on, then its level, its quality, "has a picture" and which one (as PictureOf in armory.cpp). Code, seed and quality have to fit, all 58 bits.
auto JewelPicture(const std::string& piece, std::uint32_t seed, std::uint32_t quality) -> int {
	constexpr std::uint32_t Jewel = 0x1006E8;   // "jew " as the game writes a code
	const auto read = [&piece](std::size_t from, int count) {
		std::uint32_t value = 0;
		for (int i = 0; i < count; ++i, ++from) value |= static_cast<std::uint32_t>((static_cast<unsigned char>(piece[from / 8]) >> (from % 8)) & 1) << i;
		return value;
	};
	for (std::size_t at = 0; at * 8 + 87 + 47 <= piece.size() * 8; ++at) {
		const std::size_t bit = at * 8;
		if (read(bit + 62, 22) == Jewel && read(bit + 87, 32) == seed && read(bit + 87 + 39, 4) == quality) return read(bit + 87 + 43, 1) == 1 ? static_cast<int>(read(bit + 87 + 44, 3)) : -1;
	}
	return -1;
}

auto WriteSockets(std::uint32_t build, const SocketNote& note) -> std::string {   // "1 <build>;<place>,<how many>,<code>,<quality>,<record>,<picture>, ... ;end"
	std::string out = std::to_string(Format) + " " + std::to_string(build) + ";";
	for (const auto& [place, sockets] : note) {
		if (!sockets.known || sockets.in.size() > MostSockets) continue;
		out += std::to_string(place) + "," + std::to_string(sockets.in.size()) + ",";
		for (const auto& one : sockets.in) for (const std::uint32_t number : {one.code, one.quality, one.record, one.graphic}) out += std::to_string(number) + ",";
		out += ";";
	}
	return out + "end";
}

auto ReadSockets(const std::string& text, std::uint32_t build, SocketNote& note) -> bool {
	SocketNote       out;
	std::string_view rest   = text;
	int              format = 0;
	std::uint32_t    whose  = 0;
	const auto       letter = [&rest](char c) { const bool good = !rest.empty() && rest[0] == c; if (good) rest.remove_prefix(1); return good; };
	if (!Next(rest, format) || format != Format || !letter(' ') || !Next(rest, whose) || whose != build || !letter(';')) return false;
	while (rest != "end") {
		int         place = 0;
		std::size_t count = 0;
		Sockets     sockets {true, {}};
		if (!Next(rest, place) || !letter(',') || !Next(rest, count) || count > MostSockets || !letter(',')) return false;
		for (std::size_t i = 0; i < count; ++i) {
			Filling one;
			for (std::uint32_t* to : {&one.code, &one.quality, &one.record, &one.graphic}) if (!Next(rest, *to) || !letter(',')) return false;
			sockets.in.push_back(one);
		}
		if (!letter(';') || !out.emplace(place, std::move(sockets)).second) return false;
	}
	note = std::move(out);
	return true;
}

void KeepSockets(MercStore& store, int index, const Build& build, const SocketNote& note) {
	if (!store.Set(Key(index), WriteSockets(BuildMark(build), note))) (void)store.Remove(Key(index));
}
auto LoadSockets(MercStore& store, int index, const Build& build) -> SocketNote {
	std::string text;
	SocketNote  note;
	if (store.Get(Key(index), text)) (void)ReadSockets(text, BuildMark(build), note);
	return note;
}
void DropSockets(MercStore& store, int index) { (void)store.Remove(Key(index)); }

// ---- the pictures ------------------------------------------------------------------------------------------------------------------------------

auto PieceColour(const ItemKey& key) -> std::string {
	const auto find = [&key](const auto& table) -> std::string {
		for (const auto& one : table) if (key.record > 0 && one.id == static_cast<int>(key.record) - 1) return one.colour;
		return "";
	};
	return key.quality == Unique ? find(SkColoursUniques) : key.quality == Set ? find(SkColoursSets) : "";
}

namespace {

// in the middle of its place, as large as in the inventory
auto PictureBox(Screen& s, const std::string& id, const std::string& cell, const SavedItem& item) -> Box {
	const Box b = s.At(id + "Cell" + cell);
	const int w = (std::min)(item.width * Cell, b.width), h = (std::min)(item.height * Cell, b.height);
	return {b.x + (b.width - w) / 2, b.y + (b.height - h) / 2, w, h};
}

void DrawSocketsOf(const Choice& look, Screen& s, const std::string& id, int place, const SavedItem* item, const Sockets& sockets) {
	const std::string cell  = std::to_string(place);
	const bool        on    = item != nullptr && sockets.known && (look.sockets || look.under == id + "Cell" + cell) && !PictureFile(*item).empty();
	const std::string hole = id + "So" + cell + "_", gem = id + "Ge" + cell + "_";
	int               count = on ? static_cast<int>((std::min)(item->key.sockets, static_cast<std::uint32_t>(MostSockets))) : 0;
	if (count > 0 && (SocketAt(count, item->width, item->height, 0).first == 0 || s.At(hole + "0").width == 0)) count = 0;   // no places for so many, or an older data mod
	const int         full = (std::min)(count, static_cast<int>(sockets.in.size()));
	const int         size = look.sockets ? Cell * look.socketSize / 100 : Cell, ring = look.sockets ? Cell * (look.socketSize + 15) / 100 : Cell;
	const Box         at   = count > 0 ? PictureBox(s, id, cell, *item) : Box {};
	for (int i = 0; i < count; ++i) {
		const auto [x, y] = SocketAt(count, item->width, item->height, i);
		const int  midX   = at.x + at.width * x / (2 * item->width), midY = at.y + at.height * y / (2 * item->height);
		const auto middle = [&](const std::string& part, const std::string& file, int wide) { s.Image(part, file, midX - wide / 2, midY - wide / 2, wide, wide); };
		const auto number = std::to_string(i);
		middle(hole + number, look.sockets ? "PANEL\\SkorbisQol\\armory_socket" : "PANEL\\SkorbisQol\\armory_socket_soft", ring);
		if (look.sockets) s.Tint(hole + number, look.ring);
		if (i >= full) continue;
		const Filling& one = sockets.in[static_cast<std::size_t>(i)];
		SavedItem      inside;
		inside.key.code = one.code; inside.key.quality = one.quality; inside.key.record = one.record; inside.graphic = one.graphic;
		middle(gem + number, PictureFile(inside), size);
	}
	s.Rest(hole, count, static_cast<int>(MostSockets));   // those that were never used are not asked for: the loader gives a plugin only so many handles
	s.Rest(gem, full, static_cast<int>(MostSockets));
}

constexpr std::array<int, 4> WithSockets {1, 3, 4, 5};   // the places whose pieces can have some

}  // namespace

void DrawPiece(Screen& s, const std::string& id, int place, const SavedItem* item) {
	const std::string cell = std::to_string(place), plain = id + "Pic" + cell, file = item != nullptr ? PictureFile(*item) : "";
	std::string       part = plain;
	if (const auto colour = file.empty() ? "" : PieceColour(item->key); !colour.empty())
		if (const auto own = id + "Co" + cell + "_" + colour; s.At(own).width > 0) part = own;
	std::string& last = s.coloured[plain];   // the coloured one that lies in this place
	if (!last.empty() && last != part) s.Show(last, false);
	last = part != plain ? part : "";
	if (file.empty() || part != plain) s.Show(plain, false);
	if (file.empty()) return;
	const Box at = PictureBox(s, id, cell, *item);
	s.Image(part, file, at.x, at.y, at.width, at.height);
}

void DrawSockets(const Choice& look, const View& view, Screen& s) {
	if (look.page == Page::Gear) {
		for (const int place : WithSockets) {
			const Slot& slot = view.gear[static_cast<std::size_t>(look.set == 1 && place > 3 ? place + 7 : place)];
			const bool  on   = view.there && view.picked == look.picked && slot.state != Piece::None;
			DrawSocketsOf(look, s, "Ska", place, on ? &slot.item : nullptr, slot.sockets);
		}
	} else if (look.page == Page::Mercenaries) {
		const int merc = MercPicked(look, view);
		for (const int place : WithSockets) {
			const SavedItem* item = merc >= 0 ? MercItem(view, merc, place) : nullptr;
			const auto       at   = item != nullptr ? view.mercs->sockets.find(SocketPlace(merc, place)) : std::map<int, Sockets>::const_iterator {};
			DrawSocketsOf(look, s, "Skm", place, item, item != nullptr && at != view.mercs->sockets.end() ? at->second : Sockets {});
		}
	}
}

}  // namespace Armory
