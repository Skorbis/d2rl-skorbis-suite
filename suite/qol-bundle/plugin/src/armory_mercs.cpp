// Skorbis QoL Bundle - Armory, the page "Mercenaries" (see armory_mercs.h). No SDK in here.

#include "armory_mercs.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <set>

namespace Armory {

namespace {

constexpr int Format = 1;

auto Sum(std::string_view text) -> std::uint32_t {   // FNV-1a
	std::uint32_t sum = 2166136261U;
	for (const unsigned char c : text) sum = (sum ^ c) * 16777619U;
	return sum;
}
// Which build they belong to: what was saved with them. Not its name and colour (Rename keeps them), and not lines a later version adds.
auto Belongs(const Build& build) -> std::uint32_t {
	std::string all;
	const auto  add = [&](auto number) { all += std::to_string(number) + ' '; };
	add(build.classId); add(build.level);
	add(build.points.strength); add(build.points.energy); add(build.points.dexterity); add(build.points.vitality);
	for (const auto& [skill, rank] : build.points.skills) { add(skill); add(rank); }
	for (const auto& item : build.gear) { add(item.body); add(item.key.code); add(item.key.quality); add(item.key.seed); add(item.key.sum); }
	return Sum(all);
}

auto HeadKey(int index) -> std::string { return "armory.mercs." + std::to_string(index); }
auto PartKey(int index, std::size_t part) -> std::string { return HeadKey(index) + "." + std::to_string(part); }

// Lines of numbers and words with one space between them. Texts are not escaped: their length stands in front, and they follow after the line.
class Reader {
public:
	explicit Reader(std::string_view text) : rest_(text) {}
	auto Word(std::string_view want) -> bool {
		if (rest_.substr(0, want.size()) != want) return false;
		rest_.remove_prefix(want.size());
		return true;
	}
	template <typename T> auto Number(T& value, T least, T most) -> bool {
		if (!Word(" ")) return false;
		const auto r = std::from_chars(rest_.data(), rest_.data() + rest_.size(), value);
		if (r.ec != std::errc() || value < least || value > most) return false;
		rest_.remove_prefix(static_cast<std::size_t>(r.ptr - rest_.data()));
		return true;
	}
	auto Bytes(std::size_t size, std::string& out) -> bool {
		if (rest_.size() < size) return false;
		out.assign(rest_.substr(0, size));
		rest_.remove_prefix(size);
		return out.find('\0') == std::string::npos;
	}
	auto Left() const -> std::size_t { return rest_.size(); }

private:
	std::string_view rest_;
};

constexpr std::uint32_t Any = 0xFFFFFFFFU;

auto Ended(const std::string& text) -> std::string { return text + "end " + std::to_string(Sum(text)) + "\n"; }
auto EndsWell(Reader& in, const std::string& text) -> bool {   // the last line: a checksum over all above it, and nothing after it
	const std::size_t above = text.size() - in.Left();
	std::uint32_t     sum   = 0;
	return in.Word("end") && in.Number(sum, 0U, Any) && in.Word("\n") && in.Left() == 0 && sum == Sum(std::string_view(text).substr(0, above));
}

struct Head { Kept kept = Kept::Good; std::uint32_t build = 0; std::vector<std::uint32_t> parts; };   // kept: Good, Whose or NoRoom
auto WriteHead(const Head& head) -> std::string {
	std::string out = "mercs " + std::to_string(Format) + "\nbuild " + std::to_string(head.build) + "\nkept " + std::to_string(static_cast<std::uint32_t>(head.kept)) + "\nparts " + std::to_string(head.parts.size());
	for (const auto sum : head.parts) out += " " + std::to_string(sum);
	return Ended(out + "\n");
}
auto ReadHead(const std::string& text, Head& head) -> bool {
	Reader        in(text);
	int           format = 0;
	std::uint32_t kept = 0, count = 0;
	if (!in.Word("mercs") || !in.Number(format, Format, Format) || !in.Word("\nbuild") || !in.Number(head.build, 0U, Any) || !in.Word("\nkept") || !in.Number(kept, 0U, 4U)
		|| !in.Word("\nparts") || !in.Number(count, 0U, static_cast<std::uint32_t>(MostMercs))) return false;
	head.kept = static_cast<Kept>(kept);
	if (head.kept != Kept::Good && (count != 0 || (head.kept != Kept::Whose && head.kept != Kept::NoRoom))) return false;
	head.parts.assign(count, 0);
	for (auto& sum : head.parts) if (!in.Number(sum, 0U, Any)) return false;
	return in.Word("\n") && EndsWell(in, text);
}

auto CodeAt(std::string_view text, std::size_t at) -> std::size_t {   // the length of a colour code that starts here: the mark and one letter; 0 = none
	return (text.compare(at, 3, "\xEE\x81\xBE") == 0 || text.compare(at, 3, "\xC3\xBF" "c") == 0) && at + 3 < text.size() ? 4 : 0;
}

}  // namespace

auto CutName(std::string text, std::size_t most) -> std::string {
	std::erase(text, '\0');
	if (text.size() <= most) return text;
	while (most > 0 && (static_cast<unsigned char>(text[most]) & 0xC0) == 0x80) --most;
	text.resize(most);
	return text;
}

// The game writes the text from the bottom line up, so the name stands at the end: whole lines go at the front, "..." takes their place, and the colour
// that was on at the cut goes on.
auto CutText(const std::string& whole, std::size_t most) -> std::string {
	std::string text = whole;
	std::erase(text, '\0');
	if (text.size() <= most) return text;
	const std::string dots = "\xC3\xBF" "c5...\n";
	const std::size_t room = most > dots.size() + 4 ? most - dots.size() - 4 : 0;   // 4 = the code of the colour that goes on
	std::size_t       from = text.size() - (std::min)(room, text.size());
	if (const auto line = text.find('\n', from); line != std::string::npos && line + 1 < text.size()) from = line + 1;
	std::string colour;
	std::size_t at = 0;
	while (at < from) {   // letter by letter from the start: this finds the colour, and a cut is never inside a letter or a code
		if (const auto code = CodeAt(text, at); code != 0) { colour = text.substr(at, code); at += code; continue; }
		++at;
		while (at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) ++at;
	}
	return dots + (colour.empty() ? "\xC3\xBF" "c0" : colour) + text.substr(at);
}

auto WriteMerc(const SavedMerc& merc) -> std::string {
	const auto  n    = [](auto value) { return " " + std::to_string(value); };
	const auto  name = CutName(merc.name, MostWord), type = CutName(merc.type, MostWord), icon = CutName(merc.icon, MostWord);
	std::string out  = "merc" + n(Format) + "\nwho" + n(merc.classId) + n(merc.act) + n(merc.level) + n(merc.dead ? 1 : 0) + n(merc.known ? 1 : 0)
		+ "\nwords" + n(name.size()) + n(type.size()) + n(icon.size()) + "\n" + name + type + icon + "\nitems" + n((std::min)(merc.gear.size(), MostPieces)) + "\n";
	for (std::size_t i = 0; i < merc.gear.size() && i < MostPieces; ++i) {
		const SavedItem& item = merc.gear[i].item;
		const ItemKey&   k    = item.key;
		const auto       what = CutName(item.name, MostItemName), text = CutText(merc.gear[i].text, MostItemText);
		out += "item" + n(item.body) + n(k.code) + n(k.quality) + n(k.record) + n(k.level) + n(k.flags) + n(k.sockets) + n(k.seed) + n(k.sum);
		for (const auto affix : k.affixes) out += n(affix);
		out += n(item.graphic) + n(std::clamp(item.width, 1, 4)) + n(std::clamp(item.height, 1, 6)) + n(what.size()) + n(text.size()) + "\n" + what + text + "\n";
	}
	return Ended(out);
}

auto ReadMerc(const std::string& text, SavedMerc& merc) -> bool {
	Reader        in(text);
	SavedMerc     m;
	int           format = 0, dead = 0, known = 0;
	std::uint32_t name = 0, type = 0, icon = 0, count = 0;
	constexpr auto Word = static_cast<std::uint32_t>(MostWord);
	if (!in.Word("merc") || !in.Number(format, Format, Format) || !in.Word("\nwho") || !in.Number(m.classId, 0U, Any) || !in.Number(m.act, 0U, 255U) || !in.Number(m.level, 0U, 100000U)
		|| !in.Number(dead, 0, 1) || !in.Number(known, 0, 1) || !in.Word("\nwords") || !in.Number(name, 0U, Word) || !in.Number(type, 0U, Word) || !in.Number(icon, 0U, Word) || !in.Word("\n")
		|| !in.Bytes(name, m.name) || !in.Bytes(type, m.type) || !in.Bytes(icon, m.icon) || !in.Word("\nitems") || !in.Number(count, 0U, static_cast<std::uint32_t>(MostPieces)) || !in.Word("\n")) return false;
	m.dead  = dead == 1;
	m.known = known == 1;
	std::set<int> bodies;
	for (std::uint32_t i = 0; i < count; ++i) {
		MercPiece     piece;
		SavedItem&    item = piece.item;
		ItemKey&      k    = item.key;
		std::uint32_t what = 0, words = 0;
		if (!in.Word("item") || !in.Number(item.body, BodyFirst, static_cast<int>(MostPieces)) || !bodies.insert(item.body).second) return false;
		for (std::uint32_t* to : {&k.code, &k.quality, &k.record, &k.level, &k.flags, &k.sockets, &k.seed, &k.sum, &k.affixes[0], &k.affixes[1], &k.affixes[2], &k.affixes[3], &k.affixes[4], &k.affixes[5], &item.graphic})
			if (!in.Number(*to, 0U, Any)) return false;
		if (!in.Number(item.width, 1, 4) || !in.Number(item.height, 1, 6) || !in.Number(what, 0U, static_cast<std::uint32_t>(MostItemName)) || !in.Number(words, 0U, static_cast<std::uint32_t>(MostItemText))
			|| !in.Word("\n") || !in.Bytes(what, item.name) || !in.Bytes(words, piece.text) || !in.Word("\n")) return false;
		m.gear.push_back(std::move(piece));
	}
	if (!EndsWell(in, text)) return false;
	merc = std::move(m);
	return true;
}

// ---- beside the build ----------------------------------------------------------------------------------------------------------------------

auto BuildMark(const Build& build) -> std::uint32_t { return Belongs(build); }

void DropMercs(MercStore& store, int index) {
	(void)store.Remove(HeadKey(index));   // first: without it the parts are nothing
	for (std::size_t part = 0; part < static_cast<std::size_t>(MostMercs); ++part) (void)store.Remove(PartKey(index, part));
}

auto KeepMercs(MercStore& store, int index, const Build& build, const MercSet& set) -> Kept {
	DropMercs(store, index);
	Head head {set.kept == Kept::Whose ? Kept::Whose : Kept::Good, Belongs(build), {}};
	if (head.kept == Kept::Good) for (std::size_t part = 0; part < set.mercs.size() && part < static_cast<std::size_t>(MostMercs); ++part) {
		const auto text = WriteMerc(set.mercs[part]);
		SavedMerc  check;
		if (!ReadMerc(text, check) || !store.Set(PartKey(index, part), text)) { head.kept = Kept::NoRoom; break; }
		head.parts.push_back(Sum(text));
	}
	if (head.kept == Kept::Good && store.Set(HeadKey(index), WriteHead(head))) return Kept::Good;
	if (head.kept == Kept::Good) head.kept = Kept::NoRoom;
	if (head.kept == Kept::NoRoom) DropMercs(store, index);   // all or none
	head.parts.clear();
	(void)store.Set(HeadKey(index), WriteHead(head));          // so the page can say why. Refused too: it says "Not saved yet"
	return head.kept;
}

auto MercHeadText(MercStore& store, int index) -> std::string {
	std::string text;
	return store.Get(HeadKey(index), text) ? text : "";
}

auto LoadMercs(MercStore& store, int index, const Build* build) -> MercSet {
	MercSet     set;
	Head        head;
	const auto  text = MercHeadText(store, index);
	if (text.empty()) return set;
	set.kept = Kept::Unreadable;
	if (!ReadHead(text, head)) return set;
	if (build != nullptr && head.build != Belongs(*build)) { set.kept = Kept::Never; return set; }   // the build was saved again by a version without this page
	if (head.kept != Kept::Good) { set.kept = head.kept; return set; }
	std::vector<SavedMerc> mercs;
	for (std::size_t part = 0; part < head.parts.size(); ++part) {
		std::string one;
		SavedMerc   merc;
		if (!store.Get(PartKey(index, part), one) || Sum(one) != head.parts[part] || !ReadMerc(one, merc)) return set;
		mercs.push_back(std::move(merc));
	}
	set.kept  = Kept::Good;
	set.mercs = std::move(mercs);
	return set;
}

// ---- the page --------------------------------------------------------------------------------------------------------------------------------

namespace {

struct Place { const char* name; int body; };
constexpr std::array<Place, MostPieces> Places {{{"Weapon", 4}, {"Off-Hand", 5}, {"Head", 1}, {"Amulet", 2}, {"Armor", 3}, {"Gloves", 10}, {"Belt", 8}, {"Boots", 9}, {"Ring I", 6}, {"Ring II", 7}}};

auto N(const char* part, int i) -> std::string { return part + std::to_string(i); }

auto FitNameAt(const std::string& text, int room, int size) -> std::string {   // Fit cuts by bytes: no half letter may stay
	const std::string fits = FitAt(text, room, size);
	return fits == text ? text : CutName(text, fits.size() - 2) + "..";
}

auto SetOf(const Choice& look, const View& view) -> const MercSet* { return view.there && view.picked == look.picked && view.mercs != nullptr ? view.mercs->set.get() : nullptr; }
auto PickOf(const Choice& look, const MercSet& set) -> int { return std::clamp(look.merc, 0, (std::max)(0, static_cast<int>(set.mercs.size()) - 1)); }
auto PieceOf(const SavedMerc& merc, int body) -> const MercPiece* {
	for (const auto& piece : merc.gear) if (piece.item.body == body) return &piece;
	return nullptr;
}

}  // namespace

auto MercPicked(const Choice& look, const View& view) -> int {
	const MercSet* set = SetOf(look, view);
	return set != nullptr && !set->mercs.empty() ? PickOf(look, *set) : -1;
}
auto MercItem(const View& view, int merc, int body) -> const SavedItem* {
	const MercPiece* piece = PieceOf(view.mercs->set->mercs[static_cast<std::size_t>(merc)], body);
	return piece != nullptr ? &piece->item : nullptr;
}

auto FitName(const std::string& text, int room, int size) -> std::string { return FitNameAt(text, room, Drawn(size)); }
// for a text box of two lines, at exactly this size: a word that is too wide, or a third line, is cut
auto FitTwoAt(const std::string& text, int room, int size) -> std::string {
	std::string first;
	std::size_t at = 0;
	while (at < text.size()) {
		const auto        end  = (std::min)(text.find(' ', at), text.size());
		const std::string more = first + (first.empty() ? "" : " ") + text.substr(at, end - at);
		if (WideAt(more, size) > room) break;
		first = more;
		at    = end + 1;
	}
	if (at >= text.size()) return first;
	if (first.empty()) return FitNameAt(text, room, size);
	return first + " " + FitNameAt(text.substr(at), room, size);
}

auto MercHas(const MercLook& look, std::size_t merc, int body) -> bool {
	return look.has[static_cast<std::size_t>(body)] || (look.set != nullptr && merc < look.set->mercs.size() && PieceOf(look.set->mercs[merc], body) != nullptr);
}
auto MercPlaces(const MercLook& look, std::size_t merc) -> std::vector<int> {
	std::vector<int> out;
	for (const Place& place : Places) if (MercHas(look, merc, place.body)) out.push_back(place.body);
	return out;
}
auto MercCount(const View& view) -> int { return view.mercs != nullptr && view.mercs->set != nullptr ? static_cast<int>(view.mercs->set->mercs.size()) : 0; }

auto MercNote(const View& view) -> std::string {
	if (view.mercs == nullptr || view.mercs->set == nullptr || view.mercs->set->kept != Kept::Good) return "";
	const int count = MercCount(view);
	return count == 0 ? "Saved without a mercenary." : "Saved with " + std::to_string(count) + (count == 1 ? " mercenary." : " mercenaries.");
}

auto NoUse(const State& now) -> std::vector<std::string> {
	std::vector<std::string> out;
	const auto idle = [&](int body) { return (body == 4 || body == 5 || body >= 11) && (body >= 11) != (now.weaponSet == 1); };
	for (const auto& item : now.items) if (item.spot.where == Where::Body && item.spot.x >= BodyFirst && item.spot.x <= BodyLast
		&& (item.broken || (item.red && !idle(item.spot.x)))) out.push_back(item.name.empty() ? "a piece" : item.name);   // the game does not look at the weapons that are not in the hands
	return out;
}
auto SavedText(const std::string& build, Kept kept, const std::vector<std::string>& noUse) -> std::string {
	if (kept == Kept::Good && !noUse.empty()) return "\"" + Fit(build, 300, 20) + "\" is saved. You can not use " + (noUse.size() == 1 ? Fit(noUse.front(), 300, 20) : std::to_string(noUse.size()) + " pieces of it") + " now.";
	if (kept == Kept::Good) return "\"" + build + "\" is saved.";
	return "\"" + Fit(build, 300, 20) + "\" is saved, " + (kept == Kept::Whose ? "not your mercenaries: other players here." : "but not your mercenaries: there is no room.");
}

auto NoUseText(Kept kept, const std::vector<std::string>& noUse) -> std::string {
	if (noUse.empty() || (kept == Kept::Good && noUse.size() == 1 && Fit(noUse.front(), 300, 20) == noUse.front())) return "";   // the answer above has the one name, in full
	std::string names;
	for (const auto& one : noUse) names += (names.empty() ? "" : ", ") + one;
	return "Red or broken, so you can not use " + std::string(noUse.size() == 1 ? "it" : "them") + " now: " + names + ".";
}

// The game has own shapes for the weapons of its four kinds of mercenaries (frames of Hireables_Paperdoll, by MonStats row); -1 = the one of the characters
auto WeaponShape(const SavedMerc* merc, int cell) -> int {
	switch (merc != nullptr ? merc->classId : 0) {
	case 271: return 0;                      // Rogue: bow
	case 338: return 1;                      // Desert Mercenary: spears
	case 359: return cell == 4 ? 2 : 3;      // Iron Wolf: swords, shield
	case 560: case 561: case 562: return 4;  // Barbarian: great swords
	default:  return -1;
	}
}

constexpr int FaceSize = 108;   // = SkmFace in mod.js. Not asked from the window: there a picture is as large as the sprite in it, at first a small letter

void DrawMercs(const Choice& look, const View& view, Screen& s) {
	const MercSet*   set   = SetOf(look, view);
	const int        count = set != nullptr ? static_cast<int>(set->mercs.size()) : 0, pick = set != nullptr ? PickOf(look, *set) : 0;
	const SavedMerc* merc  = pick < count ? &set->mercs[static_cast<std::size_t>(pick)] : nullptr;
	for (int i = 0; i < MostMercs; ++i) {
		const bool on = i < count, lit = on && i == pick;
		s.Show(N("SkmOff", i), on && !lit);
		s.Show(N("SkmOn", i), lit);
		const SavedMerc* one = on ? &set->mercs[static_cast<std::size_t>(i)] : nullptr;
		const Box        face = s.At(N("SkmFace", i)), name = s.At(N("SkmName", i) + "_g"), type = s.At(N("SkmType", i) + "_d");
		s.Image(N("SkmFace", i), on && !one->icon.empty() ? "HIREABLES\\" + one->icon : "", face.x, face.y, FaceSize, FaceSize);
		s.Say(N("SkmName", i), lit ? 'w' : 'g', on ? FitName(one->name, name.width, 23) : "");
		s.Say(N("SkmType", i), lit ? 'l' : 'd', on ? FitTwoAt(one->type, type.width, Drawn(17)) : "");
	}
	for (int cell = 1; cell <= static_cast<int>(MostPieces); ++cell) {
		const std::string id    = std::to_string(cell);
		const MercPiece*  piece = merc != nullptr ? PieceOf(*merc, cell) : nullptr;
		const auto        file  = piece != nullptr ? PictureFile(piece->item) : "";
		if (cell == 2 || cell >= 6) s.Show("SkmNo" + id, view.mercs != nullptr && !MercHas(*view.mercs, static_cast<std::size_t>(pick), cell));   // stone over the places mercenaries do not have
		const bool empty = view.picked == look.picked && piece == nullptr;   // the game's shape of the place; a place he does not have lies under the stone
		const int  shape = cell == 4 || cell == 5 ? WeaponShape(merc, cell) : -1;
		s.Show("SkmEmp" + id, empty && shape < 0);
		if (cell == 4 || cell == 5) for (int i = 0; i < 5; ++i) s.Show("SkmEw" + id + std::to_string(i), empty && i == shape);
		s.Say("SkmWord" + id, 'l', piece != nullptr && file.empty() ? piece->item.name : "");
		if (cell != 2 && cell != 6 && cell != 7) s.Show("SkmEth" + id, !file.empty() && IsEthereal(piece->item.key));
		DrawPiece(s, "Skm", cell, file.empty() ? nullptr : &piece->item);
	}

	// the box on the right: the picked one, or why there is none
	const bool  here = view.picked == look.picked, empty = here && !view.tabs[static_cast<std::size_t>(look.picked)].used;
	std::string title, say;
	if (merc != nullptr) {
		title = merc->name;
		if (!merc->known) say = "What this mercenary wears could not be read when you saved.";
		else if (merc->dead && merc->gear.empty()) say = "This mercenary was dead when you saved. No gear could be seen.";   // wore none, or the game did not have it: both are possible
	} else if (empty) {
		title = "Nothing saved here";
		say   = "Save keeps a look at your mercenaries too: who they are and what they wear.";
	} else if (set != nullptr) switch (set->kept) {
	case Kept::Good:       title = "No mercenary"; say = "You had no mercenary when you saved this build."; break;
	case Kept::Never:      title = "Not saved yet"; say = "This build holds no mercenaries yet. Save adds them."; break;
	case Kept::Unreadable: title = "Not readable"; say = "The mercenaries of this build are damaged or from a newer version. The build itself is fine. Save puts new ones in."; break;
	case Kept::Whose:      title = "Not saved"; say = "Other players were in the game, and it did not say which mercenaries are yours. The build itself is fine."; break;
	case Kept::NoRoom:     title = "Not saved"; say = "There was no room for the mercenaries in the data of this character. The build itself is fine."; break;
	}
	const bool list = merc != nullptr && say.empty();
	s.Say("SkmTitle", 'g', FitName(title, 480, 27));
	const std::string level = merc != nullptr && merc->level > 0 ? ", level " + std::to_string(merc->level) : "";   // 0 = not known
	s.Say("SkmSub", 'l', merc == nullptr ? "" : FitName(merc->type.empty() ? "Mercenary" : merc->type, 490 - Wide(level, 22), 22) + level);
	s.Say("SkmSay", 'l', say);
	s.Show("SkmRule0", merc != nullptr);
	s.Show("SkmRule1", merc != nullptr);
	s.Say("SkmOnly", 'd', merc != nullptr ? "Only to look at: your mercenaries keep what they wear." : "");
	const auto places = list ? MercPlaces(*view.mercs, static_cast<std::size_t>(pick)) : std::vector<int> {};
	for (int i = 0; i < static_cast<int>(Places.size()); ++i) {
		const bool       on    = i < static_cast<int>(places.size());
		const MercPiece* piece = on ? PieceOf(*merc, places[static_cast<std::size_t>(i)]) : nullptr;
		s.Say(N("SkmRowA", i), 'd', on ? std::find_if(Places.begin(), Places.end(), [&](const Place& p) { return p.body == places[static_cast<std::size_t>(i)]; })->name : "");
		SayLong(s, "SkmRowB", i, piece == nullptr ? 'k' : ColourOf(piece->item.key), !on ? "" : piece == nullptr ? "Empty" : piece->item.name.empty() ? "?" : piece->item.name, {296, 296, 296}, MercSizes);
	}
}

auto MercSpots(const Choice& look, const View& view, Screen& screen) -> std::vector<ItemSpot> {
	std::vector<ItemSpot> out;
	const MercSet*        set = SetOf(look, view);
	if (look.page != Page::Mercenaries || set == nullptr || set->mercs.empty()) return out;
	const auto  pick  = static_cast<std::size_t>(PickOf(look, *set));
	const auto& units = view.mercs->unit[pick];
	const auto  add   = [&](const std::string& part, int body, bool picture) {
		const MercPiece* piece = PieceOf(set->mercs[pick], body);
		if (piece == nullptr) return;
		out.push_back({part, screen.At(part), units[static_cast<std::size_t>(body)], piece->item.name, "", picture, true, piece->text, "As it was saved"});
	};
	for (int cell = 1; cell <= static_cast<int>(MostPieces); ++cell) add(N("SkmCell", cell), cell, true);
	const auto places = MercPlaces(*view.mercs, pick);
	if (set->mercs[pick].known) for (int row = 0; row < static_cast<int>(places.size()); ++row) add(N("SkmRow", row), places[static_cast<std::size_t>(row)], false);
	return out;
}

}  // namespace Armory
