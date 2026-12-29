// Offline tests of the Armory's page "Mercenaries": written, read back, damaged, too much, and that a switch knows nothing of them. No game, no SDK.
#include "../src/armory_mercs.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <random>

using namespace Armory;

namespace {

int Checked = 0, Failed = 0;
#define CHECK(what) do { ++Checked; if (!(what)) { ++Failed; std::printf("line %d: %s\n", __LINE__, #what); } } while (false)

const std::string Code = "\xC3\xBF" "c", Mark = "\xEE\x81\xBE";

struct Data final : MercStore {   // the loader's store: 64 KiB for a value with its key, a limit for all of them
	std::map<std::string, std::string> values;
	std::size_t most = 1024 * 1024;
	int         refuse = -1, sets = 0;   // refuse = this Set (from 0 on) is refused
	auto Total() const -> std::size_t { std::size_t all = 0; for (const auto& [key, value] : values) all += key.size() + value.size(); return all; }
	auto Get(const std::string& key, std::string& value) -> bool override {
		const auto it = values.find(key);
		if (it != values.end()) value = it->second;
		return it != values.end();
	}
	auto Set(const std::string& key, const std::string& value) -> bool override {
		CHECK(key.size() <= 64);
		if (sets++ == refuse || key.size() + value.size() > 65536) return false;
		const auto it = values.find(key);
		if (Total() - (it != values.end() ? key.size() + it->second.size() : 0) + key.size() + value.size() > most) return false;
		values[key] = value;
		return true;
	}
	auto Remove(const std::string& key) -> bool override { values.erase(key); return true; }
};

auto Piece(int body, const char* code, std::uint32_t quality, const std::string& name, const std::string& text) -> MercPiece {
	MercPiece p;
	p.item.body = body;
	std::memcpy(&p.item.key.code, code, 4);
	p.item.key.quality = quality;
	p.item.key.seed    = 1000003U * static_cast<std::uint32_t>(body);
	p.item.key.sum     = 0xFFFFFFF0U + static_cast<std::uint32_t>(body);
	p.item.key.affixes = {1, 2, 3, 4, 5, 4294967295U};
	p.item.name    = name;
	p.item.graphic = 3;
	p.item.width   = 2;
	p.item.height  = 4;
	p.text         = text;
	return p;
}
auto Same(const SavedMerc& a, const SavedMerc& b) -> bool {
	return a.name == b.name && a.type == b.type && a.icon == b.icon && a.classId == b.classId && a.act == b.act && a.level == b.level && a.dead == b.dead && a.known == b.known && a.gear.size() == b.gear.size()
		&& std::equal(a.gear.begin(), a.gear.end(), b.gear.begin(), [](const MercPiece& x, const MercPiece& y) {
			return x.text == y.text && x.item.body == y.item.body && x.item.key == y.item.key && x.item.name == y.item.name && x.item.graphic == y.item.graphic && x.item.width == y.item.width && x.item.height == y.item.height;
		});
}
auto Merc(const std::string& name, int pieces) -> SavedMerc {
	SavedMerc m;
	m.name = name; m.type = "Desert Mercenary"; m.icon = "act2hireableicon"; m.classId = 338; m.act = 2; m.level = 79;
	for (int body = 1; body <= pieces; ++body) m.gear.push_back(Piece(body, "cap ", 7, "Harlequin Crest", Code + "3+2 to All Skills\n" + Code + "4Shako\nHarlequin Crest"));
	return m;
}
auto Some(int count, const char* first = "Razan") -> MercSet {
	MercSet set;
	set.kept = Kept::Good;
	for (int i = 0; i < count; ++i) set.mercs.push_back(Merc(first + std::to_string(i), i * 2 + 1));
	return set;
}
auto SomeBuild(std::uint32_t seed = 5) -> Build {
	Build b;
	b.name = "Meteor"; b.classId = 1; b.level = 87;
	b.points = {156, 35, 25, 289, {{36, 20}, {47, 20}}};
	b.gear = {{1, {}, "Shako", 0, 2, 2}};
	b.gear[0].key.code = 7; b.gear[0].key.quality = 7; b.gear[0].key.seed = seed;
	return b;
}
auto Sum(const std::string& text) -> std::uint32_t { std::uint32_t sum = 2166136261U; for (const unsigned char c : text) sum = (sum ^ c) * 16777619U; return sum; }

void RoundTrip() {
	SavedMerc back;
	for (const auto& name : {std::string("Razan"), std::string(""), std::string("Two Words"), std::string("end 5\nitem 1 2 3\n"), std::string("\xD0\xA0\xD0\xB0\xD0\xB7\xD0\xB0\xD0\xBD"), std::string("\xE6\xB2\x99\xE6\xBC\xA0"), Code + "4Gold", std::string("  spaces  ")}) {
		auto m = Merc(name, 10);
		m.dead = true;
		m.gear[2].text.clear();
		m.gear[3].item.name.clear();
		m.gear[4].text = name + "\r\n\n" + Mark + "4" + name + "\n";
		m.gear[5].item.name = name;
		const auto text = WriteMerc(m);
		CHECK(ReadMerc(text, back) && Same(m, back));
		CHECK(text.find('\0') == std::string::npos);
	}
	auto none = Merc("Nobody", 0);
	none.known = false; none.icon.clear(); none.type.clear();
	CHECK(ReadMerc(WriteMerc(none), back) && Same(none, back) && !back.known);
	// what a mod or the loader can hand over: too long, a zero in it, a size that is none
	auto odd = Merc(std::string(500, 'n') + "\xD0\xA0", 1);
	odd.gear[0].item.name = std::string("a\0b", 3) + std::string(400, 'x');
	odd.gear[0].item.width = 0; odd.gear[0].item.height = 99;
	CHECK(ReadMerc(WriteMerc(odd), back) && back.name.size() == MostWord && back.gear[0].item.name.size() == MostItemName && back.gear[0].item.name[1] == 'b' && back.gear[0].item.width == 1 && back.gear[0].item.height == 6);
	auto many = Merc("Many", 10);
	many.gear.push_back(many.gear[0]);
	CHECK(ReadMerc(WriteMerc(many), back) && back.gear.size() == MostPieces);
}

void Damaged() {
	const auto text = WriteMerc(Merc("Razan", 4));
	SavedMerc  back = Merc("before", 1);
	int        read = 0;
	for (std::size_t cut = 0; cut < text.size(); ++cut) if (ReadMerc(text.substr(0, cut), back)) ++read;
	std::mt19937 rng(4);
	for (int i = 0; i < 20000; ++i) {
		std::string bad = text;
		const auto  at  = rng() % bad.size();
		const char  c   = static_cast<char>(rng() & 255);
		if (c == bad[at]) continue;
		bad[at] = c;
		if (ReadMerc(bad, back)) ++read;
	}
	CHECK(read == 0);
	CHECK(!ReadMerc(text + "x", back) && !ReadMerc(text + text, back) && !ReadMerc("", back) && !ReadMerc("merc 2" + text.substr(6), back));
	CHECK(back.name == "before");   // a failed read changes nothing
	// a right checksum over wrong contents: every limit is looked at
	const auto with = [&](const std::string& from, const std::string& to) {
		std::string bad = text.substr(0, text.rfind("end "));
		const auto  at  = bad.find(from);
		CHECK(at != std::string::npos);
		bad.replace(at, from.size(), to);
		return bad + "end " + std::to_string(Sum(bad)) + "\n";
	};
	CHECK(ReadMerc(with("who 338", "who 339"), back));
	CHECK(!ReadMerc(with("who 338", "who -1"), back) && !ReadMerc(with("who 338", "who 99999999999"), back) && !ReadMerc(with("who 338", "who  338"), back) && !ReadMerc(with("merc 1", "merc 2"), back));
	CHECK(!ReadMerc(with("items 4", "items 5"), back) && !ReadMerc(with("items 4", "items 3"), back) && !ReadMerc(with("items 4", "items 11"), back));
	CHECK(!ReadMerc(with("item 2 ", "item 1 "), back) && !ReadMerc(with("item 2 ", "item 11 "), back) && !ReadMerc(with("item 2 ", "item 0 "), back));
	CHECK(!ReadMerc(with("words 5 ", "words 4000000000 "), back) && !ReadMerc(with("words 5 ", "words 4 "), back) && !ReadMerc(with("79 0 1", "79 2 1"), back));
}

void Cutting() {
	CHECK(CutText("short", 100) == "short" && CutText("", 100).empty());
	std::string text;
	for (int i = 0; i < 200; ++i) text += Code + "3+" + std::to_string(i) + " to something long\n";
	text += Code + "4Shako\nHarlequin Crest";
	const auto cut = CutText(text, MostItemText);
	CHECK(cut.size() <= MostItemText && cut.size() > MostItemText - 60);
	CHECK(cut.ends_with(Code + "4Shako\nHarlequin Crest") && cut.starts_with(Code + "5...\n" + Code + "3"));
	// one colour for everything: it goes on after the cut
	std::string blue = Code + "3";
	for (int i = 0; i < 300; ++i) blue += "line " + std::to_string(i) + "\n";
	CHECK(CutText(blue, 500).starts_with(Code + "5...\n" + Code + "3line "));
	// never half a letter or half a code, wherever the cut is; also without any line break
	const std::string letters[] = {"\xD0\xA0", "\xE6\xB2\x99", Mark + "4", Code + "3", "a"};
	std::mt19937 rng(7);
	const auto   whole = [](const std::string& s) {   // valid UTF-8, and every mark has its letter
		for (std::size_t i = 0; i < s.size();) {
			const auto c = static_cast<unsigned char>(s[i]);
			const std::size_t size = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
			if (size == 0 || i + size > s.size()) return false;
			for (std::size_t k = 1; k < size; ++k) if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
			i += size;
		}
		return true;
	};
	int bad = 0;
	for (int round = 0; round < 3000; ++round) {
		std::string s;
		const auto  lines = rng() % 3 == 0;
		while (s.size() < 400) s += lines && rng() % 9 == 0 ? "\n" : letters[rng() % 5];
		const auto most = 40 + rng() % 200;
		const auto out  = CutText(s, most);
		if (out.size() > most || !whole(out) || !whole(CutName(s, most)) || CutName(s, most).size() > most) ++bad;
		// what is left is the end of the text, from the start of a letter
		const auto tail = out.substr(out.find('\n') + 5);
		if (!s.ends_with(tail) || tail.rfind("4\xD0", 0) == 0 && s[s.size() - tail.size() - 1] == '\xBE') ++bad;
	}
	CHECK(bad == 0);
}

void Stored() {
	const Build a = SomeBuild(), b = SomeBuild(6);
	for (const int count : {0, 1, 3, 5}) {
		Data box;
		CHECK(KeepMercs(box, 2, a, Some(count)) == Kept::Good && box.values.size() == static_cast<std::size_t>(count) + 1);
		const auto back = LoadMercs(box, 2, &a);
		CHECK(back.kept == Kept::Good && back.mercs.size() == static_cast<std::size_t>(count));
		for (int i = 0; i < count; ++i) CHECK(Same(back.mercs[static_cast<std::size_t>(i)], Some(count).mercs[static_cast<std::size_t>(i)]));
		CHECK(LoadMercs(box, 1, &a).kept == Kept::Never);   // another tab
		CHECK(LoadMercs(box, 2, &b).kept == Kept::Never && LoadMercs(box, 2, nullptr).kept == Kept::Good);   // the build was replaced without them
		Build named = a;
		named.name = "Another name"; named.colour = 0xFF0000;
		CHECK(LoadMercs(box, 2, &named).kept == Kept::Good);   // Rename loses nothing
		// fewer than before: nothing is left over
		CHECK(KeepMercs(box, 2, b, Some(1, "New")) == Kept::Good && box.values.size() == 2 && LoadMercs(box, 2, &b).mercs[0].name == "New0");
		DropMercs(box, 2);
		CHECK(box.values.empty() && LoadMercs(box, 2, &b).kept == Kept::Never && MercHeadText(box, 2).empty());
	}
	Data box;   // six are too many: the first five
	CHECK(KeepMercs(box, 0, a, Some(6)) == Kept::Good && LoadMercs(box, 0, &a).mercs.size() == 5);
	MercSet whose;
	whose.kept = Kept::Whose;
	CHECK(KeepMercs(box, 0, a, whose) == Kept::Whose && box.values.size() == 1 && LoadMercs(box, 0, &a).kept == Kept::Whose);
	// head and parts of two saves mixed, a part gone, a part or the head damaged: never the wrong people
	Data one, two;
	CHECK(KeepMercs(one, 0, a, Some(3, "One")) == Kept::Good && KeepMercs(two, 0, a, Some(3, "Two")) == Kept::Good);
	for (const char* key : {"armory.mercs.0", "armory.mercs.0.0", "armory.mercs.0.2"}) {
		Data mixed = one;
		mixed.values[key] = two.values[key];
		CHECK(LoadMercs(mixed, 0, &a).kept == Kept::Unreadable && LoadMercs(mixed, 0, &a).mercs.empty());
		mixed = one;
		mixed.values[key].pop_back();
		CHECK(LoadMercs(mixed, 0, &a).kept == Kept::Unreadable);
		mixed.values.erase(key);
		CHECK(LoadMercs(mixed, 0, &a).kept == (key == std::string("armory.mercs.0") ? Kept::Never : Kept::Unreadable));
	}
	// refused at any place: all or none, and the page can say why whenever a head fits
	for (int at = 0; at < 7; ++at) {
		Data full;
		CHECK(KeepMercs(full, 0, a, Some(4, "Old")) == Kept::Good);
		full.sets = 0; full.refuse = at;
		const auto kept = KeepMercs(full, 0, b, Some(5));
		CHECK(kept == (at < 6 ? Kept::NoRoom : Kept::Good));
		const auto now = LoadMercs(full, 0, &b);
		CHECK(now.kept == kept && now.mercs.size() == (at < 6 ? 0U : 5U) && full.values.size() == (at < 6 ? 1U : 6U));
	}
	Data tiny;
	tiny.most = 10;
	CHECK(KeepMercs(tiny, 0, a, Some(2)) == Kept::NoRoom && tiny.values.empty() && LoadMercs(tiny, 0, &a).kept == Kept::Never);
}

// The largest there can be: 5 builds, 5 mercenaries each, 10 pieces each, every text and number as long as it may be
void Room() {
	SavedMerc big = Merc(std::string(MostWord, 'n'), 0);
	big.type = big.icon = std::string(MostWord, 't');
	big.classId = 0xFFFFFFFFU; big.act = 255; big.level = 9999;
	for (int body = 1; body <= 10; ++body) {
		auto  p = Piece(body, "\xFF\xFF\xFF\xFF", 0xFFFFFFFFU, std::string(300, 'i'), std::string(9000, 'x'));
		auto& k = p.item.key;
		k = {0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, {}};
		k.affixes.fill(0xFFFFFFFFU);
		p.item.graphic = 0xFFFFFFFFU;
		big.gear.push_back(p);
	}
	MercSet all;
	all.kept = Kept::Good;
	all.mercs.assign(5, big);
	Data box;
	for (int build = 0; build < Builds; ++build) CHECK(KeepMercs(box, build, SomeBuild(), all) == Kept::Good);
	std::size_t largest = 0;
	for (const auto& [key, value] : box.values) largest = (std::max)(largest, key.size() + value.size());
	std::printf("the largest mercenary %zu bytes, 25 of them %zu bytes = %zu KiB\n", largest, box.Total(), box.Total() / 1024);
	CHECK(largest < 65536 && box.Total() + 5 * 65536 < 1024 * 1024);   // also beside five builds of the largest size the loader takes
	// a usual one: five pieces, 700 bytes of text each
	Data usual;
	auto m = Merc("Razan", 6);
	for (auto& p : m.gear) p.text = std::string(700, 'x');
	all.mercs.assign(5, m);
	CHECK(KeepMercs(usual, 0, SomeBuild(), all) == Kept::Good);
	std::printf("usual: 5 mercenaries with 6 pieces %zu bytes\n", usual.Total());
}

// Equip knows nothing of them: the text of the build, the plan and what it does are the same with and without
void PlanUnchanged() {
	State now;
	now.classId = 1; now.level = 87; now.points = {146, 35, 35, 289, {{36, 20}, {47, 20}}}; now.least = {10, 35, 25, 10}; now.materials = 2;
	now.grids = {{Where::Inventory, 0, 10, 6}, {Where::Personal, 0, 16, 12}};
	const auto put = [&](std::uint64_t id, std::uint32_t seed, Spot spot) { Item i; i.id = id; i.key.code = 7; i.key.quality = 7; i.key.seed = seed; i.spot = spot; i.width = i.height = 2; i.name = "Shako"; now.items.push_back(i); };
	put(1, 5, {Where::Personal, 0, 3, 3});
	put(2, 9, {Where::Body, 0, 1, 0});
	const Build build  = SomeBuild();
	const auto  before = Write(build);
	const Plan  plan   = MakePlan(now, build);
	CHECK(plan.Ok() && plan.moves.size() == 2 && plan.points);
	Data box;
	box.values["armory.build.0"] = before;
	auto set = Some(5);   // one of them wears the very piece the build wants, by its seed and kind
	set.mercs[0].gear[0].item.key = build.gear[0].key;
	CHECK(KeepMercs(box, 0, build, set) == Kept::Good);
	Build again;
	CHECK(box.values["armory.build.0"] == before && Read(box.values["armory.build.0"], again) && Write(again) == before);
	const Plan with = MakePlan(now, again);
	CHECK(with.Same(plan) && with.moves == plan.moves && with.missing == plan.missing && with.token == plan.token && with.problems == plan.problems);
	View view = MakeView(now, again, with);
	CHECK(view.mercs == nullptr && view.comes == 1);
	// the piece is only on a mercenary: missing for the build, never taken from him
	now.items.erase(now.items.begin());
	const Plan gone = MakePlan(now, again);
	CHECK(gone.missing == 1 && std::none_of(gone.moves.begin(), gone.moves.end(), [](const Move& m) { return m.item != 2; }));
	DropMercs(box, 0);
	CHECK(box.values.size() == 1 && box.values["armory.build.0"] == before);
}

void Page2() {
	View   view;
	Choice look;
	look.page = Page::Mercenaries;
	view.picked = 0; view.there = true; view.tabs[0].used = true;
	const auto show = [&](MercSet set) {
		auto mercs = std::make_shared<MercLook>();
		mercs->set = std::make_shared<const MercSet>(std::move(set));
		mercs->unit[1][2] = 77;
		view.mercs = mercs;
	};
	struct Paper final : Screen {   // only says where a part is
		auto At(const std::string& part) -> Box override { return {static_cast<int>(part.size()), 1, 10, 10}; }
		void Show(const std::string&, bool) override {}
		void Say(const std::string&, char, const std::string&) override {}
		void Place(const std::string&, int, int, int, int) override {}
		std::vector<Box> faces;
		void Image(const std::string& part, const std::string& file, int x, int y, int w, int h) override { if (!file.empty() && part.rfind("SkmFace", 0) == 0) faces.push_back({x, y, w, h}); }
		void Tint(const std::string&, std::int32_t) override {}
		void Button(const std::string&, bool, bool) override {}
	} paper;
	std::vector<ItemSpot> spots;
	const auto list = [&] { spots = ItemSpots(look, view, paper); return spots.size(); };
	const auto at   = [&](const std::string& part) -> const ItemSpot* { list(); for (const auto& spot : spots) if (spot.part == part) return &spot; return nullptr; };
	CHECK(MercCount(view) == 0 && MercNote(view).empty() && list() == 0);
	show(Some(2));
	CHECK(MercCount(view) == 2 && MercNote(view) == "Saved with 2 mercenaries.");
	CHECK(list() == 2 && at("SkmCell1") != nullptr && at("SkmRow2") != nullptr && at("SkmCell1")->unit == 0);   // the first has one piece
	DrawMercs(look, view, paper);   // the window says 10 x 10 for every part, as the game does for a picture that is not there yet
	CHECK(paper.faces.size() == 2 && paper.faces[0].width == 108 && paper.faces[0].height == 108 && paper.faces[1].width == 108);
	look.merc = 1;   // three pieces: head, amulet, armor, each in the doll and in the list
	CHECK(list() == 6 && at("SkmRow0") == nullptr && at("SkmMer1") == nullptr);
	CHECK(at("SkmCell2") != nullptr && at("SkmCell2")->unit == 77 && at("SkmCell2")->picture && at("SkmCell2")->worn);
	CHECK(at("SkmRow3") != nullptr && at("SkmRow3")->unit == 77 && !at("SkmRow3")->picture);
	CHECK(at("SkmCell1")->unit == 0 && at("SkmCell1")->saved == "Harlequin Crest" && at("SkmCell1")->earlier == Some(1).mercs[0].gear[0].text && !at("SkmCell1")->earlierPlace.empty());
	look.merc = 4;   // more than there are: the last one
	CHECK(list() == 6);
	look.page = Page::Gear;
	CHECK(list() == 0);
	look.page = Page::Mercenaries;
	look.picked = 1;   // the answer for another tab is on its way
	CHECK(list() == 0);
	look.picked = 0;
	auto unread = Some(1);
	unread.mercs[0].known = false;
	unread.mercs[0].gear.clear();
	show(unread);
	CHECK(list() == 0 && MercNote(view) == "Saved with 1 mercenary.");
	for (const char* name : {"MMMMMMMMMMMMMMMMMMMM", "Necromancer Summoner", "A"}) for (const auto kept : {Kept::Good, Kept::Whose, Kept::NoRoom}) for (const char* red : {"", "Tal Rasha's Horadric Crest", "MMMMMMMMMMMMMMMMMMMMMMMMMMMMMM"}) {   // two lines of 620 in the frame
		int         lines = 1;
		std::string line, rest = SavedText(name, kept, *red == 0 ? std::vector<std::string> {} : std::vector<std::string> {red}) + " ";
		for (std::size_t end = 0; (end = rest.find(' ')) != std::string::npos; rest.erase(0, end + 1)) {
			const std::string more = line + (line.empty() ? "" : " ") + rest.substr(0, end);
			if (!line.empty() && Wide(more, 20) > 620) { ++lines; line = rest.substr(0, end); } else line = more;
		}
		CHECK(lines <= 2);
	}
	CHECK(FitTwoAt("Necromancer", 174, 17) == "Necromancer" && FitTwoAt("Desert Mercenary", 174, 17) == "Desert Mercenary");   // under the portraits (SkmType in mod.js)
	{   // Save names what can not be used now
		State now;
		const auto worn = [&](const char* item, int body, bool red, bool broken) { Item one; one.name = item; one.spot = {Where::Body, 0, body, 0}; one.red = red; one.broken = broken; now.items.push_back(one); };
		worn("Cap", 1, false, false);
		CHECK(NoUse(now).empty() && SavedText("A", Kept::Good, NoUse(now)) == "\"A\" is saved.");
		worn("Armor", 3, true, false); worn("Second sword", 11, true, false);   // the other weapons: the game does not look at them
		CHECK(NoUse(now) == std::vector<std::string> {"Armor"} && SavedText("A", Kept::Good, NoUse(now)) == "\"A\" is saved. You can not use Armor now.");
		worn("Boots", 9, false, true); now.weaponSet = 1;
		CHECK(NoUse(now).size() == 3 && SavedText("A", Kept::Good, NoUse(now)) == "\"A\" is saved. You can not use 3 pieces of it now.");
		now.items[1].spot = {Where::Inventory, 0, 0, 0};
		CHECK(NoUse(now).size() == 2);
	}
	show(Some(0));
	CHECK(MercNote(view) == "Saved without a mercenary." && list() == 0);
	show({});
	CHECK(MercNote(view).empty() && list() == 0);
}

// Names in the lists: whole, whatever the item is. Without a file the longest ones of the game (uniques, sets, runewords, rares), with one every line of it.
struct Boxes : Screen {
	std::map<std::string, std::string> texts;
	auto At(const std::string&) -> Box override { return {0, 0, 100, 40}; }
	void Show(const std::string&, bool) override {}
	void Say(const std::string& part, char, const std::string& text) override { texts[part] = text; }
	void Place(const std::string&, int, int, int, int) override {}
	void Image(const std::string&, const std::string&, int, int, int, int) override {}
	void Tint(const std::string&, std::int32_t) override {}
	void Button(const std::string&, bool, bool) override {}
};
void LongNames(const char* file) {
	std::vector<std::string> names {"Immortal King's Stone Crusher", "Bul-Kathos' Tribal Guardian", "Tal Rasha's Fine-Spun Cloth", "The General's Tan Do Li Ga", "Tal Rasha's Horadric Crest", "Bul-Kathos' Sacred Charge",
		"Immortal King's Soul Cage", "Bul-Kathos' Wedding Band", "Sazabi's Cobalt Redeemer", "Tal Rasha's Adjudication", "Breath of the Dying", "Armageddon Bludgeon", "Corruption Bludgeon", "Superior Blasphemous Compendium", "Andariel's Visage"};
	if (file != nullptr) {
		names.clear();
		std::ifstream in(file);
		for (std::string line; std::getline(in, line);) if (!line.empty()) names.push_back(line);
	}
	const LongSizes room[] = {{410, 384, 390}, {322, 294, 300}, {296, 296, 296}};   // Gear left and right beside the longest word, Mercenaries
	for (const int percent : {100, 106}) {
		LargeText(percent);
		int count[3] {};
		for (const auto& name : names) for (int place = 0; place < 3; ++place) {
			const auto& sizes = place == 2 ? MercSizes : GearSizes;
			Boxes       s;
			SayLong(s, "B", 0, 'g', name, room[place], sizes);
			const std::string &one = s.texts["B0"], &less = s.texts["BM0"], &two = s.texts["BS0"];
			CHECK(one + less + two == name);   // whole, in one of the three
			CHECK((one == name) == (Wide(name, sizes.usual) <= room[place].usual));   // what fits looks as ever
			if (one + less + two != name) std::printf("  %s -> %s%s%s\n", name.c_str(), one.c_str(), less.c_str(), two.c_str());
			++count[one == name ? 0 : less == name ? 1 : 2];
		}
		if (file != nullptr) std::printf("%d %%: %d usual, %d smaller, %d in two lines\n", percent, count[0], count[1], count[2]);
		for (int skill = 0; skill < 420; ++skill) if (const auto name = SkillName(skill); !name.empty()) for (const int wide : {250, 190}) {   // page Stats: the skills on the mouse buttons
			Boxes s;
			SayLong(s, "B", 0, 'd', name, {wide, wide, wide == 190 ? 194 : 250}, StatSizes);
			CHECK(s.texts["B0"] + s.texts["BM0"] + s.texts["BS0"] == name);
			if (s.texts["B0"] + s.texts["BM0"] + s.texts["BS0"] != name) std::printf("  %s\n", name.c_str());
		}
	}
	LargeText(100);
	struct Older final : Boxes { auto At(const std::string&) -> Box override { return {}; } } old;   // a data mod without the small boxes: cut, but no half letter
	std::string umlauts;
	for (int i = 0; i < 40; ++i) umlauts += "\xC3\x9C";
	SayLong(old, "B", 0, 'g', umlauts, room[2], MercSizes);
	const std::string& left = old.texts["B0"];
	CHECK(left.size() > 4 && left.size() % 2 == 0 && left.ends_with("\x9C..") && old.texts["BM0"].empty() && old.texts["BS0"].empty());
}

}  // namespace

int main(int count, char** words) {
	LongNames(count > 1 ? words[1] : nullptr);
	RoundTrip(); Damaged(); Cutting(); Stored(); Room(); PlanUnchanged(); Page2();
	std::printf("%d checks, %d failed\n", Checked, Failed);
	return Failed == 0 ? 0 : 1;
}
