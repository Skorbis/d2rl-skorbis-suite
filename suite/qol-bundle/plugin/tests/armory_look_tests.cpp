// Offline tests of the pictures of worn gear in the Armory (armory_sockets.cpp): which colour a piece has, where its sockets are, what is kept of them, and that
// nothing stays behind in a place when another piece comes there. No game, no SDK. armory_look_tests [time]
#include "../src/armory_mercs.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <set>

using namespace Armory;

namespace {

int Checked = 0, Failed = 0;
#define CHECK(what) do { ++Checked; if (!(what)) { ++Failed; std::printf("line %d: %s\n", __LINE__, #what); } } while (false)

struct Data final : MercStore {
	std::map<std::string, std::string> values;
	bool refuse = false;
	auto Get(const std::string& key, std::string& value) -> bool override { const auto it = values.find(key); if (it != values.end()) value = it->second; return it != values.end(); }
	auto Set(const std::string& key, const std::string& value) -> bool override { if (refuse) return false; values[key] = value; return true; }
	auto Remove(const std::string& key) -> bool override { values.erase(key); return true; }
};

struct Paper final : Screen {   // what is to be seen, and how much the game would be asked to do
	struct Part { bool shown = false; std::string file; Box at; std::int32_t tint = -1; };
	std::map<std::string, Part> parts;
	std::set<std::string>       missing;   // widgets an older data mod does not have
	int                         loads = 0;
	auto At(const std::string& part) -> Box override {
		if (missing.count(part) != 0) return {};
		return part.find("Cell") != std::string::npos ? Box {100, 200, 217, 412} : Box {-6000, 0, 98, 98};
	}
	void Show(const std::string& part, bool on) override { parts[part].shown = on; }
	std::map<std::string, std::string> says;
	void Say(const std::string& part, char, const std::string& text) override { says[part] = text; }
	void Place(const std::string& part, int x, int y, int w, int h) override { parts[part] = {true, parts[part].file, {x, y, w, h}}; }
	void Image(const std::string& part, const std::string& file, int x, int y, int w, int h) override {
		auto& p = parts[part];
		const Box at {x, y, w, h};
		if (!file.empty() && (p.file != file || std::memcmp(&p.at, &at, sizeof(at)) != 0)) ++loads;
		p = {!file.empty(), file, at, p.tint};
	}
	void Tint(const std::string& part, std::int32_t colour) override { parts[part].tint = colour; }
	void Button(const std::string&, bool, bool) override {}
	auto Count(const std::string& start) const -> int { int n = 0; for (const auto& [name, p] : parts) n += p.shown && name.rfind(start, 0) == 0; return n; }
	auto On(const std::string& part) const -> bool { const auto it = parts.find(part); return it != parts.end() && it->second.shown; }
};

auto Code(const char* text) -> std::uint32_t { std::uint32_t code = 0; std::memcpy(&code, text, 4); return code; }
auto Piece4(const char* code, std::uint32_t quality, std::uint32_t id, int w, int h, std::uint32_t sockets = 0) -> SavedItem {
	SavedItem item;
	item.key.code = Code(code); item.key.quality = quality; item.key.record = quality == 5 || quality == 7 ? id + 1 : 0; item.key.sockets = sockets;
	item.width = w; item.height = h;
	return item;
}
auto Rune(const char* code) -> Filling { return {Code(code), 2, 0, 0}; }
auto Same(const Sockets& a, const Sockets& b) -> bool {
	if (a.known != b.known || a.in.size() != b.in.size()) return false;
	for (std::size_t i = 0; i < a.in.size(); ++i) if (std::memcmp(&a.in[i], &b.in[i], sizeof(Filling)) != 0) return false;
	return true;
}

void Colours() {
	CHECK(PieceColour(Piece4("ulg ", 5, 96, 2, 2).key) == "lblu8");                    // Laying of Hands
	CHECK(PieceColour(Piece4("xlb ", 5, 97, 2, 2).key) == "lblu_leather_boots");       // Rite of Passage: the game has numbers for this picture
	CHECK(PieceColour(Piece4("uap ", 7, 248, 2, 2).key) == "cgrn_cap_hat");            // Harlequin Crest
	CHECK(PieceColour(Piece4("uit ", 7, 253, 2, 3).key).empty());                      // Stormshield: a picture of its own, no colour
	CHECK(PieceColour(Piece4("ulg ", 7, 96, 2, 2).key) != "lblu8");                    // the same number, but a unique
	CHECK(PieceColour(Piece4("ulg ", 6, 96, 2, 2).key).empty());
	SavedItem none = Piece4("uap ", 7, 0, 2, 2);
	none.key.record = 0;                                                               // not known which one
	CHECK(PieceColour(none.key).empty());
}

void Places() {   // the game's table for sockets, in half cells: count, width, height, where
	struct Row { int count, w, h; std::vector<std::pair<int, int>> at; };
	const std::vector<Row> table {
		{1, 1, 1, {{1, 1}}}, {1, 1, 2, {{1, 2}}}, {1, 1, 3, {{1, 3}}}, {1, 1, 4, {{1, 4}}}, {1, 2, 1, {{2, 1}}}, {1, 2, 2, {{2, 2}}}, {1, 2, 3, {{2, 3}}}, {1, 2, 4, {{2, 4}}},
		{2, 1, 1, {}}, {2, 1, 2, {{1, 1}, {1, 3}}}, {2, 1, 3, {{1, 2}, {1, 4}}}, {2, 1, 4, {{1, 3}, {1, 5}}}, {2, 2, 1, {{1, 1}, {3, 1}}}, {2, 2, 2, {{2, 1}, {2, 3}}}, {2, 2, 3, {{2, 2}, {2, 4}}}, {2, 2, 4, {{2, 2}, {2, 6}}},
		{3, 1, 1, {}}, {3, 1, 2, {}}, {3, 1, 3, {{1, 1}, {1, 3}, {1, 5}}}, {3, 1, 4, {{1, 2}, {1, 4}, {1, 6}}}, {3, 2, 1, {}}, {3, 2, 2, {{1, 1}, {3, 1}, {2, 3}}}, {3, 2, 3, {{2, 1}, {2, 3}, {2, 5}}}, {3, 2, 4, {{2, 2}, {2, 4}, {2, 6}}},
		{4, 1, 1, {}}, {4, 1, 2, {}}, {4, 1, 3, {}}, {4, 1, 4, {{1, 1}, {1, 3}, {1, 5}, {1, 7}}}, {4, 2, 1, {}}, {4, 2, 2, {{1, 1}, {3, 3}, {1, 3}, {3, 1}}}, {4, 2, 3, {{1, 2}, {3, 4}, {1, 4}, {3, 2}}}, {4, 2, 4, {{2, 1}, {2, 3}, {2, 5}, {2, 7}}},
		{5, 1, 4, {}}, {5, 2, 1, {}}, {5, 2, 2, {}}, {5, 2, 3, {{2, 3}, {1, 1}, {3, 5}, {1, 5}, {3, 1}}}, {5, 2, 4, {{2, 4}, {1, 2}, {3, 6}, {1, 6}, {3, 2}}},
		{6, 1, 4, {}}, {6, 2, 1, {}}, {6, 2, 2, {}}, {6, 2, 3, {{1, 1}, {1, 3}, {1, 5}, {3, 1}, {3, 3}, {3, 5}}}, {6, 2, 4, {{1, 2}, {1, 4}, {1, 6}, {3, 2}, {3, 4}, {3, 6}}}};
	for (const auto& row : table) for (int i = 0; i < row.count; ++i) CHECK(SocketAt(row.count, row.w, row.h, i) == (row.at.empty() ? std::pair {0, 0} : row.at[static_cast<std::size_t>(i)]));
	CHECK(SocketAt(4, 2, 3, 4) == std::pair(0, 0) && SocketAt(0, 2, 3, 0) == std::pair(0, 0) && SocketAt(7, 2, 4, 1) == std::pair(0, 0) && SocketAt(2, 3, 3, 0) == std::pair(0, 0));
}

// Two jewels of a test character's save, as the game's writer gives them (its bits 32 to 40 are not in the save file). Magic, pictures 1 and 3 of 0 to 5
void Jewels() {
	const auto bytes = [](const std::string& hex) { std::string out; for (std::size_t i = 0; i < hex.size(); i += 2) out += static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16)); return out; };
	const std::string one = bytes("10208000066a1000ba01848a5032b4318d6c00601dfc765693b7d2262cbb4f00"), two = bytes("10208000066a1000ba01844ba734f1311dc600a08d50882f5de353e0248ca100");
	const std::string armor(41, '\x5A');
	const std::string piece = armor + one + two;
	CHECK(JewelPicture(piece, 0x6864A115, 4) == 1 && JewelPicture(piece, 0xE2694E97, 4) == 3 && JewelPicture(armor + two + one, 0x6864A115, 4) == 1);
	CHECK(JewelPicture(piece, 0x6864A115, 6) == -1 && JewelPicture(piece, 0x6864A116, 4) == -1 && JewelPicture(armor, 0x6864A115, 4) == -1 && JewelPicture("", 0, 0) == -1);
	for (std::size_t cut = 0; cut < piece.size(); ++cut) { const int read = JewelPicture(piece.substr(0, cut), 0xE2694E97, 4); CHECK(read == 3 || read == -1); }   // never beyond its end
}
void Stored() {
	Build build;
	build.name = "One"; build.classId = 1; build.level = 90;
	build.gear.push_back({5, Piece4("uit ", 2, 0, 2, 4, 4).key, "Spirit"});
	SocketNote note;
	note[SocketPlace(-1, 5)] = {true, {Rune("r07 "), Rune("r10 "), Rune("r09 "), Rune("r11 ")}};
	note[SocketPlace(-1, 1)] = {true, {}};                                             // sockets with nothing in them
	note[SocketPlace(0, 3)]  = {true, {{Code("jew "), 7, 400, 4}}};
	note[SocketPlace(-1, 3)] = {};                                                     // not known: not kept
	Data store;
	KeepSockets(store, 2, build, note);
	CHECK(store.values.size() == 1 && store.values.count("armory.sockets.2") == 1);
	auto back = LoadSockets(store, 2, build);
	CHECK(back.size() == 3 && Same(back[SocketPlace(-1, 5)], note[SocketPlace(-1, 5)]) && Same(back[SocketPlace(-1, 1)], note[SocketPlace(-1, 1)]) && Same(back[SocketPlace(0, 3)], note[SocketPlace(0, 3)]));
	CHECK(LoadSockets(store, 1, build).empty());
	Build other = build;
	other.name = "Two"; other.colour = 5;
	CHECK(LoadSockets(store, 2, other).size() == 3);                                   // a new name changes nothing
	other.gear[0].key.seed = 99;
	CHECK(LoadSockets(store, 2, other).empty());                                       // saved again by a version without this: another piece, not its runes
	const std::string good = store.values["armory.sockets.2"];
	int taken = 0;
	for (std::size_t cut = 0; cut < good.size(); ++cut) { SocketNote half; taken += ReadSockets(good.substr(0, cut), BuildMark(build), half) || !half.empty(); }
	CHECK(taken == 0);
	std::mt19937 dice(5);
	for (int i = 0; i < 20000; ++i) {   // damaged: never more than there can be, never a hang
		std::string bad = good;
		for (int k = 0; k < 1 + i % 4; ++k) bad[dice() % bad.size()] = static_cast<char>("0123456789,; -end"[dice() % 17]);
		SocketNote read;
		if (ReadSockets(bad, BuildMark(build), read)) for (const auto& [place, sockets] : read) CHECK(sockets.in.size() <= MostSockets);
	}
	store.refuse = true;
	KeepSockets(store, 2, other, note);
	CHECK(store.values.empty());                                                       // refused: the old note does not stay for the new build
	store.refuse = false;
	KeepSockets(store, 2, build, note);
	DropSockets(store, 2);
	CHECK(store.values.empty());

	Jewels();
	const Sockets saved {true, {Rune("r07 "), {Code("jew "), 4, 0, 3}}}, now {true, {Rune("r07 "), {Code("jew "), 4, 0, 0}}}, others {true, {Rune("r08 "), {Code("jew "), 4, 0, 0}}};
	CHECK(WithPictures(now, saved).in[1].graphic == 3 && WithPictures(others, saved).in[1].graphic == 0 && Same(WithPictures({}, saved), saved) && Same(WithPictures(now, {}), now));
	CHECK(Same(WithPictures({true, {}}, saved), Sockets {true, {}}));                  // they were taken out
}

auto Worn(int body, SavedItem item, Sockets sockets = {}) -> std::pair<int, Slot> { Slot slot; slot.state = Piece::Stays; slot.item = std::move(item); slot.sockets = std::move(sockets); return {body, slot}; }

void Drawing() {
	const Sockets spirit {true, {Rune("r07 "), Rune("r10 "), Rune("r09 "), Rune("r11 ")}};
	View view;
	view.picked = 0; view.there = true;
	view.tabs[0].used = true;
	const auto put = [&view](std::pair<int, Slot> one) { view.gear[static_cast<std::size_t>(one.first)] = std::move(one.second); };
	put(Worn(10, Piece4("ulg ", 5, 96, 2, 2)));
	put(Worn(1, Piece4("uap ", 7, 248, 2, 2, 1), {true, {Rune("r31 ")}}));
	put(Worn(5, Piece4("uit ", 2, 0, 2, 4, 4), spirit));
	put(Worn(4, Piece4("crs ", 2, 0, 2, 3, 5), {true, {Rune("r08 ")}}));
	put(Worn(12, Piece4("xpl ", 2, 0, 2, 3)));
	Choice look;
	Paper  paper;
	Draw(look, view, paper);
	CHECK(paper.On("SkaCo10_lblu8") && !paper.On("SkaPic10") && paper.On("SkaCo1_cgrn_cap_hat") && paper.On("SkaPic5") && paper.Count("SkaCo") == 2);
	CHECK(paper.Count("SkaSo5") == 4 && paper.Count("SkaGe5") == 4 && paper.Count("SkaSo4") == 5 && paper.Count("SkaGe4") == 1 && paper.Count("SkaSo1") == 1 && paper.Count("SkaSo3") == 0);
	CHECK(paper.parts["SkaGe5_0"].file.find("tal") != std::string::npos && paper.parts["SkaSo5_0"].tint == 0xA4936E);
	const Box ring = paper.parts["SkaSo5_0"].at, gem = paper.parts["SkaGe5_0"].at;
	CHECK(gem.width == 63 && ring.width == 78 && std::abs(ring.x * 2 + ring.width - gem.x * 2 - gem.width) <= 1);
	const int loads = paper.loads;
	Draw(look, view, paper);
	CHECK(paper.loads == loads);                                                       // nothing new = nothing is loaded again
	look.set = 1;                                                                      // the other weapon set
	Draw(look, view, paper);
	CHECK(paper.Count("SkaSo5") == 0 && paper.Count("SkaGe5") == 0 && paper.Count("SkaSo4") == 0);
	look.set = 0;
	put(Worn(10, Piece4("tgl ", 6, 0, 2, 2)));                                         // another piece in the same place
	Draw(look, view, paper);
	CHECK(paper.Count("SkaCo10") == 0 && paper.On("SkaPic10"));
	view.gear[10] = {};
	view.gear[1]  = {};
	Draw(look, view, paper);
	CHECK(paper.Count("SkaCo") == 0 && !paper.On("SkaPic10") && !paper.On("SkaPic1") && paper.Count("SkaSo1") == 0);

	look.sockets = false;                                                              // as in the game: only under the pointer
	Draw(look, view, paper);
	CHECK(paper.Count("SkaSo") == 0 && paper.Count("SkaGe") == 0);
	look.under = "SkaCell5";
	DrawSockets(look, view, paper);
	CHECK(paper.Count("SkaSo") == 4 && paper.Count("SkaGe") == 4 && paper.parts["SkaGe5_0"].at.width == 98);
	look.under = "SkaRow1";
	DrawSockets(look, view, paper);
	CHECK(paper.Count("SkaSo") == 0 && paper.Count("SkaGe") == 0);

	Paper old;                                                                         // a data mod without the coloured pictures
	old.missing = {"SkaCo10_lblu8"};
	put(Worn(10, Piece4("ulg ", 5, 96, 2, 2)));
	look = {};
	Draw(look, view, old);
	CHECK(old.On("SkaPic10") && old.Count("SkaCo") == 0);
	put(Worn(5, Piece4("uit ", 2, 0, 2, 4, 4)));                                       // a saved piece that is gone, and nothing is known of its sockets
	Draw(look, view, old);
	CHECK(old.Count("SkaSo5") == 0);
	put(Worn(5, Piece4("zzz ", 2, 0, 2, 4, 4), spirit));                               // no picture for the piece: its name stands there, no rings over it
	Draw(look, view, old);
	CHECK(old.Count("SkaSo5") == 0 && !old.On("SkaPic5"));

	auto set = std::make_shared<MercSet>();
	set->kept = Kept::Good;
	for (int i = 0; i < 2; ++i) { SavedMerc merc; merc.name = "A"; SavedItem helm = Piece4("usk ", 7, 345, 2, 2, 1); helm.body = 1; merc.gear.push_back({i == 0 ? helm : Piece4("uap ", 2, 0, 2, 2), ""}); merc.gear.back().item.body = 1; set->mercs.push_back(merc); }
	auto mercs = std::make_shared<MercLook>();
	mercs->set = set;
	mercs->sockets[SocketPlace(0, 1)] = {true, {Rune("r15 ")}};
	view.mercs = mercs;
	look.page  = Page::Mercenaries;
	Paper page;
	Draw(look, view, page);
	CHECK(page.On("SkmCo1_dred2") && page.Count("SkmSo1") == 1 && page.Count("SkmGe1") == 1);
	look.merc = 1;
	Draw(look, view, page);
	CHECK(page.Count("SkmCo") == 0 && page.On("SkmPic1") && page.Count("SkmSo") == 0 && page.Count("SkmGe") == 0);
	view.mercs = nullptr;                                                              // being read
	Draw(look, view, page);
	CHECK(page.Count("SkmPic") == 0 && page.Count("SkmSo") == 0);
}

void Texts() {
	View view;
	view.picked = 0; view.there = true;
	view.tabs[0].used = true;
	Choice look;
	look.page = Page::Stats;
	int cut = 0, marked = 0, skills = 0;
	for (int skill = 0; skill < 500; ++skill) {   // every skill as charges on a mouse button, in both columns
		const auto name = SkillName(skill);
		if (name.empty()) continue;
		++skills;
		view.left = view.leftNow = -1;
		view.mouseCharges[0] = view.mouseChargesNow[0] = skill;
		Paper paper;
		Draw(look, view, paper);
		for (const std::string column : {"SkaStB", "SkaStC"}) {
			const auto text = paper.says[column + "7"] + paper.says[column + "M7"] + paper.says[column + "S7"];
			cut += text.rfind(name, 0) != 0 || (text != name && text != name + " (item)");
			marked += text != name;
		}
	}
	std::printf("%d skills: %d of %d places have room for \"(item)\"\n", skills, marked, 2 * skills);
	CHECK(skills > 200 && cut == 0 && marked > skills);

	const std::vector<std::string> one {"Plate Mail"}, two {"Plate Mail", "Cap"}, longer {"A Name That Is So Very Long That It Does Not Fit There"};
	CHECK(NoUseText(Kept::Good, {}).empty() && NoUseText(Kept::Good, one).empty() && SavedText("Build 3", Kept::Good, one) == "\"Build 3\" is saved. You can not use Plate Mail now.");
	CHECK(NoUseText(Kept::Good, two) == "Red or broken, so you can not use them now: Plate Mail, Cap.");
	CHECK(NoUseText(Kept::Whose, one) == "Red or broken, so you can not use it now: Plate Mail.");   // the answer speaks of the mercenaries then
	CHECK(NoUseText(Kept::Good, longer).find(longer[0]) != std::string::npos);                       // cut in the answer
}

void Time() {   // how long one drawing of the page takes on our side, and how many pictures the game has to load for it
	View view;
	view.picked = 0; view.there = true;
	const Sockets six {true, std::vector<Filling>(6, Rune("r30 "))};
	view.gear[4] = Worn(4, Piece4("7cr ", 2, 0, 2, 3, 6), six).second;
	view.gear[5] = Worn(5, Piece4("7cr ", 2, 0, 2, 3, 6), six).second;
	view.gear[3] = Worn(3, Piece4("uth ", 5, 79, 2, 3, 4), {true, std::vector<Filling>(4, Rune("r30 "))}).second;
	view.gear[1] = Worn(1, Piece4("uap ", 7, 248, 2, 2, 3), {true, std::vector<Filling>(3, Rune("r30 "))}).second;
	view.gear[10] = Worn(10, Piece4("ulg ", 5, 96, 2, 2)).second;
	Choice look;
	Paper  paper;
	const auto ms = [](auto from, int n) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / n; };
	auto start = std::chrono::steady_clock::now();
	Draw(look, view, paper);
	const double first = ms(start, 1);
	const int    loads = paper.loads;
	start = std::chrono::steady_clock::now();
	for (int i = 0; i < 1000; ++i) Draw(look, view, paper);
	std::printf("19 sockets, all full: first drawing %.3f ms with %d pictures, each later one %.3f ms with %d\n", first, loads, ms(start, 1000), paper.loads - loads);
}

}  // namespace

int main(int count, char**) {
	Colours();
	Places();
	Stored();
	Drawing();
	Texts();
	if (count > 1) Time();
	std::printf("%d checks, %d failed\n", Checked, Failed);
	return Failed == 0 ? 0 : 1;
}
