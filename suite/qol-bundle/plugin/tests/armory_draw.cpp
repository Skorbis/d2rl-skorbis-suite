// Runs the look of the Armory window without the game: armory_draw <places.txt> <out folder>. tools/draw_armory.py writes the places (from the
// layout of the data mod), starts this and draws the result. It also fails when the look names a part the layout does not have.
// The layout for a controller (it has SkaPadGo) gets the same scenes, with the mark and the line at the bottom.
#include "../src/armory_pad.h"
#include "../src/armory_charms.h"
#include "../src/armory_view.h"
#include "../src/armory_mercs.h"
#include "../src/armory_rename.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace Armory;

namespace {

std::map<std::string, Box> Places;
std::set<std::string>      Unknown;

struct Paper final : Screen {
	struct State { bool shown = true, enabled = true; Box at; std::string text, file; std::int32_t tint = -1; };
	std::map<std::string, State> parts;
	static auto Home(const std::string& part) -> Box {
		const auto it = Places.find(part);
		if (it == Places.end()) Unknown.insert(part);
		return it != Places.end() ? it->second : Box {};
	}
	auto Of(const std::string& part) -> State& {
		auto [it, fresh] = parts.try_emplace(part);
		if (fresh) { it->second.at = Home(part); it->second.shown = false; }
		return it->second;
	}
	auto At(const std::string& part) -> Box override { return Home(part); }
	void Show(const std::string& part, bool on) override { auto& p = Of(part); p.shown = on; if (on) p.at = Home(part).x > -3000 ? Home(part) : Box {0, 0, 1750, 1713}; }
	void Say(const std::string& part, char colour, const std::string& text) override {
		if (colour == 0) { auto& p = Of(part); p.shown = !text.empty(); p.text = text; return; }
		for (const char c : std::string("wgdklrxnbyopt")) if (const auto name = part + "_" + c; c == colour ? !text.empty() || Places.count(name) != 0 : Places.count(name) != 0) { auto& p = Of(name); p.shown = c == colour && !text.empty(); p.text = p.shown ? text : ""; }
	}
	void Place(const std::string& part, int x, int y, int w, int h) override { auto& p = Of(part); p.shown = true; p.at = {x, y, w, h}; }
	void Image(const std::string& part, const std::string& file, int x, int y, int w, int h) override { auto& p = Of(part); p.shown = !file.empty(); p.at = {x, y, w, h}; p.file = file; }
	void Tint(const std::string& part, std::int32_t colour) override { Of(part).tint = colour; }
	void Button(const std::string& part, bool on, bool enabled) override { auto& p = Of(part); p.shown = on; p.enabled = enabled; }
	void Write(const std::string& file) const {
		std::ofstream out(file, std::ios::binary);
		for (const auto& [name, p] : parts) out << name << '\t' << p.shown << '\t' << p.enabled << '\t' << p.at.x << '\t' << p.at.y << '\t' << p.at.width << '\t' << p.at.height << '\t' << p.tint << '\t' << p.file << '\t' << p.text << '\n';
	}
};

// ---- the widget service of the loader, as far as the colour window uses it: it draws on the paper ------------------------------------------------

Paper*                   Sheet = nullptr;
std::vector<std::string> Handles;   // handle = index + 1
auto PretendService() -> const D2RL::WidgetService* {
	using namespace D2RL::Widgets;
	using C = const D2RL::PluginContext*;
	static D2RL::WidgetService s {};
	s.serviceSize      = sizeof(s);
	s.serviceVersion   = D2RL::WidgetService::AbiVersion;
	s.getWidgetRect    = [](C, WidgetHandle h, Rect* r) noexcept { const Box b = Paper::Home(Handles[h - 1]); *r = {b.x, b.y, b.width, b.height}; return Result::Success; };
	s.setWidgetVisible = [](C, WidgetHandle h, bool on) noexcept { Sheet->Of(Handles[h - 1]).shown = on; return Result::Success; };
	s.setText          = [](C, WidgetHandle h, const char* t) noexcept { Sheet->Of(Handles[h - 1]).text = t; return Result::Success; };
	s.setWidgetRect    = [](C, WidgetHandle h, const Rect* r) noexcept { Sheet->Of(Handles[h - 1]).at = {r->x, r->y, r->width, r->height}; return Result::Success; };
	s.setImageColor    = [](C, WidgetHandle h, const ImageColor* c) noexcept {   // hue, saturation and brightness moved away from pure red
		const float v = c->value + 1, sat = c->saturation + 1, hue = c->hue * 6;
		const auto  channel = [&](float n) { const float k = std::fmod(n + hue, 6.0F); return static_cast<int>(std::lround(255 * (v - v * sat * (std::max)(0.0F, (std::min)({k, 4 - k, 1.0F}))))); };
		Sheet->Of(Handles[h - 1]).tint = channel(5) << 16 | channel(3) << 8 | channel(1);
		return Result::Success;
	};
	return &s;
}

// ---- the character of the approved pictures: a Sorceress with "Meteor MF" picked ---------------------------------------------------------------

std::uint64_t NextId = 1;
auto Make(const char* name, const char* code, int quality, int record, Spot spot, int w, int h, std::uint32_t graphic = 0) -> Item {
	Item i;
	i.id = NextId++;
	std::memcpy(&i.key.code, code, 4);
	i.key.quality = static_cast<std::uint32_t>(quality);
	i.key.record  = static_cast<std::uint32_t>(record);
	i.key.seed    = static_cast<std::uint32_t>(i.id * 7919);
	i.name = name; i.spot = spot; i.width = w; i.height = h; i.graphic = graphic;
	return i;
}
auto Charm(Spot spot, int h, std::uint32_t picture, int record = 0) -> Item {
	Item i = Make(record == 401 ? "Hellfire Torch" : h == 1 ? "Small Charm of Good Luck" : "Shimmering Grand Charm of Vita", h == 1 ? "cm1 " : h == 2 ? "cm2 " : "cm3 ", record > 0 ? 7 : 4, record, spot, 1, h, picture);
	i.charm = true;
	return i;
}
auto Save(const Item& item, int body) -> SavedItem { return {body, item.key, item.name, item.graphic, item.width, item.height}; }

struct Scene { State now; Build build; };
auto Example() -> Scene {
	Scene s;
	const auto body  = [](int b) { return Spot {Where::Body, 0, b, 0}; };
	const auto stash = [](int x, int y) { return Spot {Where::Personal, 0, x, y}; };
	auto& items = s.now.items;
	const auto want = [&](Item item, int b) { s.build.gear.push_back(Save(item, b)); items.push_back(std::move(item)); };
	want(Make("Harlequin Crest", "uap ", 7, 0, stash(0, 0), 2, 2), 1);
	want(Make("Mara's Kaleidoscope", "amu ", 7, 0, body(2), 1, 1, 0), 2);
	want(Make("Skullder's Ire", "xpl ", 7, 0, {Where::Shared, 1, 0, 0}, 2, 3), 3);
	want(Make("The Oculus", "oba ", 7, 0, body(4), 1, 3), 4);
	want(Make("Spirit", "uit ", 2, 0, body(5), 2, 4), 5);
	want(Make("Nagelring", "rin ", 7, 0, stash(4, 0), 1, 1, 1), 6);
	want(Make("Nagelring", "rin ", 7, 0, stash(5, 0), 1, 1, 3), 7);
	want(Make("Goldwrap", "tbl ", 7, 0, {Where::Shared, 0, 4, 4}, 2, 1), 8);
	want(Make("War Traveler", "xtb ", 7, 0, stash(6, 0), 2, 2), 9);
	want(Make("Chance Guards", "mgl ", 7, 0, stash(8, 0), 2, 2), 10);
	want(Make("Call to Arms", "crs ", 2, 0, body(11), 2, 3), 11);
	want(Make("Spirit", "uit ", 2, 0, stash(0, 4), 2, 4), 12);
	for (auto* list : {&items[4], &items[10], &items[11]}) list->key.flags = 0x04000000;
	for (const std::size_t k : {4U, 10U, 11U}) s.build.gear[k].key.flags = 0x04000000;
	for (const std::size_t k : {2U, 3U, 8U}) items[k].key.flags = s.build.gear[k].key.flags = 0x00400000;   // ethereal: the armor and the boots go on, the weapon is worn
	items.push_back(Make("Old Cap", "cap ", 6, 0, body(1), 2, 2));
	items.push_back(Make("Old Mail", "ltp ", 5, 0, body(3), 2, 3));
	s.now.classId = s.build.classId = 1;
	s.now.level = s.build.level = 87;
	s.now.points = {156, 35, 146, 168, {{45, 20}, {55, 20}, {59, 20}, {39, 20}, {65, 11}, {40, 1}, {44, 1}, {42, 1}, {43, 1}, {54, 1}, {36, 1}, {37, 1}}};
	s.build.points = {156, 35, 25, 289, {{36, 20}, {37, 1}, {38, 1}, {40, 1}, {41, 1}, {42, 1}, {43, 1}, {46, 1}, {47, 20}, {49, 1}, {51, 1}, {54, 1}, {56, 20}, {58, 1}, {61, 17}, {62, 10}}};
	s.build.left = 47; s.build.right = 56; s.now.left = 45; s.now.right = 59;
	for (const std::uint32_t skill : {36, 37, 41, 46, 47, 51, 52, 56, 61, 62}) s.now.skillKinds[skill] = {0, 1};
	for (const std::uint32_t skill : {38, 42, 43, 48, 49, 53, 54, 57, 58, 63}) s.now.skillKinds[skill] = {1, 2};
	for (const std::uint32_t skill : {39, 40, 44, 45, 50, 55, 59, 60, 64, 65}) s.now.skillKinds[skill] = {2, 4};
	items[0].skills = {{127, 0, 2}}; items[1].skills = {{127, 0, 2}}; items[3].skills = {{83, 1, 3}, {107, 53, 1}}; items[4].skills = {{127, 0, 2}};
	s.build.name = "Meteor MF"; s.build.colour = 0xFFA800;
	s.now.least = {10, 35, 25, 10};
	s.now.materials = 3;
	s.now.grids = {{Where::Inventory, 0, 10, 6}, {Where::Personal, 0, 16, 12}, {Where::Shared, 0, 16, 12}, {Where::Shared, 1, 16, 12}};
	s.now.pageThere = true;
	s.now.page = {Where::Page, 0, 10, 12};
	State saved = s.now;   // as it was then: 9 grand ones, the torch, 7 small ones, 1 in the inventory; three of them lie in the stash now
	saved.items.clear();
	const auto inv = [](int x, int y) { return Spot {Where::Inventory, 0, x, y}; };
	const auto page = [](int x, int y) { return Spot {Where::Page, 0, x, y}; };
	saved.items = {Make("Horadric Cube", "box ", 2, 0, inv(0, 0), 2, 2), Make("Tome of Town Portal", "tbk ", 2, 0, inv(2, 0), 1, 2), Make("Tome of Identify", "ibk ", 2, 0, inv(3, 0), 1, 2), Make("Key", "key ", 2, 0, inv(4, 0), 1, 1), Charm(inv(9, 0), 1, 1)};
	for (int i = 0; i < 9; ++i) saved.items.push_back(Charm(page(i, 0), 3, static_cast<std::uint32_t>(i % 3)));
	saved.items.push_back(Charm(page(0, 3), 2, 0, 401));
	saved.items.push_back(Charm(page(1, 3), 1, 0));
	for (int i = 0; i < 6; ++i) saved.items.push_back(Charm(page(i, 5), 1, static_cast<std::uint32_t>(i % 3)));
	s.build.charms = CharmsNow(saved, false);
	saved.items[11].spot = stash(10, 0); saved.items[12].spot = stash(11, 0); saved.items[15].spot = {Where::Shared, 1, 8, 0};
	saved.items.push_back(Charm(page(9, 3), 1, 2)); saved.items.push_back(Charm(page(9, 6), 3, 1));   // two that are not in the build
	for (auto& item : saved.items) items.push_back(item);
	return s;
}

// the five of the approved picture; the last one is dressed
auto Mercs(std::size_t count) -> std::shared_ptr<const MercLook> {
	auto       set  = std::make_shared<MercSet>();
	const auto wear = [](SavedMerc& merc, int body, const char* name, const char* code, int quality, int w, int h, std::uint32_t flags = 0) {
		auto item = Make(name, code, quality, 0, {Where::Body, 0, body, 0}, w, h);
		item.key.flags = flags;
		merc.gear.push_back({Save(item, body), "\xC3\xBF" "c4" + std::string(name)});
	};
	set->kept = Kept::Good;
	for (const auto& [name, type, icon] : {std::array {"Elly", "Rogue", "rogueicon"}, {"Hygelac", "Barbarian", "barbhirable_icon"}, {"Barani", "Iron Wolf", "act3hireableicon"}, {"Geshef", "Iron Wolf", "act3hireableicon"}, {"Razan", "Desert Mercenary", "act2hireableicon"}}) {
		SavedMerc merc;
		merc.name = name; merc.type = type; merc.icon = icon; merc.level = 79; merc.classId = std::string(type) == "Rogue" ? 271 : std::string(type) == "Barbarian" ? 560 : std::string(type) == "Iron Wolf" ? 359 : 338;
		wear(merc, 4, "Insight", "scy ", 2, 2, 4, 0x04000000);
		wear(merc, 1, "Andariel's Visage", "msk ", 7, 2, 2);
		wear(merc, 3, "Fortitude", "aar ", 2, 2, 3, 0x04000000);
		wear(merc, 10, "Dracul's Grasp", "tgl ", 7, 2, 2);
		wear(merc, 8, "String of Ears", "tbl ", 7, 2, 1);
		wear(merc, 9, "Gore Rider", "vbt ", 7, 2, 2);
		set->mercs.push_back(std::move(merc));
	}
	set->mercs.erase(set->mercs.begin(), set->mercs.end() - static_cast<std::ptrdiff_t>(count));
	auto look = std::make_shared<MercLook>();
	look->set = std::move(set);
	return look;
}
auto Without(Kept kept) -> std::shared_ptr<const MercLook> {
	auto look = std::make_shared<MercLook>();
	look->set = std::make_shared<const MercSet>(MercSet {kept, {}});
	return look;
}

void Tabs(View& view) {
	view.tabs = {{{true, true, "Blizzard", 0x82C5FF}, {true, true, "Meteor MF", 0xFFA800}, {true, true, "Uber Keys", 0x5AC85A}, {}, {}}};
	view.number = 1;
}

}  // namespace

int main(int count, char** args) {
	if (count != 3 && count != 4) { std::puts("usage: armory_draw <places.txt> <out folder> [percent of Large Font Mode]"); return 2; }
	if (count == 4) LargeText(std::atoi(args[3]));
	std::ifstream in(args[1]);
	for (std::string line; std::getline(in, line);) {
		std::istringstream s(line);
		std::string name;
		Box b;
		if (s >> name >> b.x >> b.y >> b.width >> b.height) Places[name] = b;
	}
	const std::string out = std::string(args[2]) + "/";
	int bad = 0;
	RenameWindow rename;
	const bool pad = Places.count("SkaPadGo") != 0;
	std::string mark = "SkaCell4";
	int menu = -1;
	const auto CheckKeys = [&](bool good) { if (!good) { std::printf("the other skill keys are wrong\n"); ++bad; } };
	const auto draw = [&](const char* name, const Choice& scene, const View& seen, const Tip& tip = {}, int renames = -1) {
		Choice look = scene;
		look.pad = pad;
		View view = seen;
		if (pad) Pad::Words(view);
		Paper paper;
		Draw(look, view, paper);
		std::vector<Box> charms;
		if (!pad) for (const auto& spot : ItemSpots(look, view, paper)) {   // each has its area and, at the same place, its hover part
			if (spot.part.rfind("SkaChm", 0) == 0) {   // a charm: its hover part waits far away and goes there, over no other one
				const Box& a = spot.at;
				if (Paper::Home(spot.part + "H").width == 0 || a.width <= 0 || a.height <= 0 || std::any_of(charms.begin(), charms.end(), [&](const Box& b) { return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height; })) { std::printf("%s: the hover part of %s\n", name, spot.part.c_str()); ++bad; }
				charms.push_back(a);
				continue;
			}
			const Box a = Paper::Home(spot.part), h = Paper::Home(spot.part + "H");
			if (a.width == 0 || std::memcmp(&a, &h, sizeof(a)) != 0) { std::printf("%s: the hover part of %s is somewhere else\n", name, spot.part.c_str()); ++bad; }
		}
		Sheet = &paper;
		rename.Lookup(nullptr, PretendService(), [](const char* part) -> D2RL::Widgets::WidgetHandle {
			if (Places.count(part) == 0) return D2RL::Widgets::InvalidHandle;   // before / now: only in Options > Extensions
			Handles.emplace_back(part);
			return Handles.size();
		});
		if (renames >= 0) rename.Start(renames, false, view.tabs[static_cast<std::size_t>(renames)].name, view.tabs[static_cast<std::size_t>(renames)].colour);
		rename.Draw(paper);
		DrawTip(tip, paper);
		if (pad) {
			const auto at = Pad::Keep(look, view, mark);
			const auto over = look.ask != Ask::None ? Pad::Over::Question : renames >= 0 ? Pad::Over::Name : menu >= 0 ? Pad::Over::Menu : Pad::Over::Nothing;
			const Box  save = Pad::NameSpots()[static_cast<std::size_t>(Pad::NameSpotOf(Pad::NameSpot::Letter, 'g'))].at;
			Pad::Draw(over == Pad::Over::Nothing ? Pad::BoxOf(look, view, at, paper) : over == Pad::Over::Name ? save : Box {}, Pad::LineFor(look, view, Pad::Focus::Ours, false, over), paper);
			Pad::DrawMenu(menu, view.tabs[static_cast<std::size_t>(look.picked)].name, paper);
			Pad::DrawKeys(over == Pad::Over::Name, Pad::IsBig(Pad::Capital::Auto, rename.text), paper);
		}
		paper.Write(out + name + ".txt");
		for (const auto& [part, p] : paper.parts) if (p.shown && !p.text.empty() && part.size() > 2 && part[part.size() - 2] == '_') {
			if (Places.count(part) == 0) { std::printf("%s: no text box %s\n", name, part.c_str()); ++bad; }
		}
	};
	auto scene = Example();
	const auto view = [&](Scene& s) {
		View v = MakeView(s.now, s.build, MakePlan(s.now, s.build));
		Tabs(v);
		v.picked = 1;
		return v;
	};
	const View ready = view(scene);
	Choice look;
	look.picked = 1;
	draw("gear", look, ready);
	draw("rename", look, ready, {}, 1);
	if (pad) {
		menu = 0;
		draw("menu", look, ready);
		menu = -1;
	}
	{
		View wide = ready;
		wide.tabs[1].name = "MMMMMMMMMMMMMMMMMMMM";
		draw("rename-wide", look, wide, {}, 1);
	}
	look.page = Page::Inventory;
	mark = "SkaGrC1.6.1";
	draw("inventory", look, ready);
	{
		Tip text;
		const auto& cells = ready.charms.cells;
		for (std::size_t i = 0; i < cells.size(); ++i) if (cells[i].slot.state == Piece::Comes) {
			text.text = GameTip("\xC3\xBF" "c3+20 to Life\n+1 to Fire Skills (Sorceress only)\n\xC3\xBF" "c0Required Level: 50\nKeep in Inventory to Gain Bonus\n\xC3\xBF" "c3" + cells[i].slot.item.name, "\xEE\x81\xBE" ";Perfect", cells[i].slot.where);
			Paper paper;
			text.at = CharmSpots(ready, paper)[i].at;   // the charms are the first cells
			break;
		}
		draw("inventory-text", look, ready, text);
		auto other = Example();   // ticked, one is gone, one has a picture nobody knows
		other.build.charms.ignore = true;
		other.build.charms.list[3].item.key.code = 0x20787878;
		std::erase_if(other.now.items, [&](const Item& item) { return item.key == other.build.charms.list[5].item.key; });
		draw("inventory-ignored", look, view(other));
		other = Example();   // small boxes; the page is smaller now, another charm lies on a place
		other.now.grids[0].height = 4;
		for (auto& item : other.now.items) if (item.spot.where == Where::Page) item.spot.where = Where::Cube;
		other.now.page = {Where::Page, 0, 5, 4};
		State small = other.now;
		small.items = {Charm({Where::Inventory, 0, 1, 1}, 3, 0), Charm({Where::Page, 0, 4, 3}, 1, 1)};
		other.build.charms = CharmsNow(small, false);
		draw("inventory-small", look, view(other));
		other.now.pageThere = false;   // without the UI Bundle, 8 rows
		other.now.grids[0].height = 8;
		small.pageThere = false; small.grids[0].height = 8;
		other.build.charms = CharmsNow(small, false);
		draw("inventory-alone", look, view(other));
		other = Example();
		other.build.charms = {};
		draw("inventory-old", look, view(other));
		look.page = Page::Gear;
		draw("gear-old", look, view(other));
		View none;
		Tabs(none);
		none.charms = MakeCharmsView(other.now, nullptr, nullptr);
		none.picked = 3;
		Choice blank = look;
		blank.picked = 3; blank.page = Page::Inventory;
		draw("inventory-empty", blank, none);
	}
	look.page = Page::Stats;
	draw("stats", look, ready);
	{   // one token in the Materials tab, others elsewhere
		auto more = Example();
		more.now.materials = 1;
		for (int i = 0; i < 4; ++i) { more.now.items.push_back(Make("Token of Absolution", "toa ", 2, 0, {Where::Shared, 0, 10 + i, 10}, 1, 1)); more.now.items.back().token = true; }
		draw("stats-tokens", look, view(more));
	}
	look.page = Page::Skills;
	draw("skills", look, ready);
	look.mark = 0xFFA800;
	look.treeMarks = true;
	draw("skills-orange", look, ready);
	look.treeMarks = false;
	look.points = true;
	draw("skills-points", look, ready);
	look.points = false;
	look.mark = 0x3CDCFF;
	{   // only the skills on the mouse buttons and the skill keys are different
		auto keys = Example();
		keys.now.keys.fill({KeyEmpty, false});
		for (std::size_t i = 0; i < 12; ++i) keys.build.keys[i] = {static_cast<std::int32_t>(i < 5 ? i : 36 + i), false};
		draw("skills-keys", look, view(keys));
		{   // also skills that are not in the trees: gear, charges, a tome, one without a picture; one key has no name
			auto other = keys;
			other.build.keys.fill({KeyLeave, false});
			other.build.keys[0] = {59, false}; other.build.keys[1] = {54, false}; other.build.keys[2] = {149, false}; other.build.keys[3] = {220, false}; other.build.keys[4] = {409, false}; other.build.keys[8] = {155, false};
			other.build.charges[5] = 87;
			CheckKeys(Bindings(look, view(other)).size() == 8);   // L, R and six keys
			{   // an item's charges on the right button: with that key, or an icon of their own
				auto mouse = other;
				mouse.build.right = -1;
				mouse.build.mouseCharges[1] = 87;
				const auto on = Bindings(look, view(mouse));
				CheckKeys(on.size() == 7 && std::count_if(on.begin(), on.end(), [](const Binding& one) { return one.charges && one.skill == 87 && !one.key.empty() && std::string(one.mouse) == "R"; }) == 1);
				mouse.build.mouseCharges[1] = 88;
				const auto own = Bindings(look, view(mouse));
				CheckKeys(own.size() == 8 && std::count_if(own.begin(), own.end(), [](const Binding& one) { return one.charges && one.skill == 88 && one.key.empty() && std::string(one.mouse) == "R"; }) == 1);
			}
			draw("skills-other-keys", look, view(other));
			Choice named = look;
			for (std::size_t i = 0; i < named.keyNames.size(); ++i) named.keyNames[i] = i < 8 ? "F" + std::to_string(i + 1) : i < 12 ? "N" + std::to_string(i - 3) : "M4";
			for (std::size_t i = 0; i < 16; ++i) other.build.keys[i] = {static_cast<std::int32_t>(130 + i), false};
			draw("skills-most-keys", named, view(other));
			{   // the skill of the right button has a key too: one icon with both
				const View first = view(other);
				auto       both  = other;
				both.build.keys[3] = {first.right, false};
				const auto all = Bindings(named, view(both));
				CheckKeys(all.size() == MostBindings && all[3].key == "F4" && std::string(all[3].mouse) == "R" && all[0].mouse[0] == 0);   // the left one has no key and no room
				named.keyNames[15] = "";
				CheckKeys(Bindings(named, view(both)).size() == MostBindings && Bindings(named, view(both))[0].key.empty());   // now it has room, in front
				CheckKeys(Bindings(named, view(other)).size() == 15);   // no key has one of the two: both or none
				named.keyNames[14] = "";
				CheckKeys(Bindings(named, view(other)).size() == MostBindings);
				named.keyNames[14] = named.keyNames[15] = "M4";
				draw("skills-mouse-key", named, view(both));
			}
			other.build.keys[0].skill = other.build.keys[1].skill = 54; other.build.charges[2] = 54;   // three times the same: the third one shows its name
			CheckKeys(Bindings(named, view(other)).size() == MostBindings);
			draw("skills-same-keys", named, view(other));
		}
		keys.now.points = keys.build.points;
		keys.now.items.clear();
		keys.build.gear.clear();
		Choice only = look;
		const View same = view(keys);
		only.ask = Ask::Wear; only.name = "Meteor MF"; only.question = same.question;
		draw("question-keys", only, same);
	}
	for (const std::uint32_t who : {4U, 7U}) {
		View other = ready;
		other.classId = who;
		other.saved.skills = {{who == 4 ? 126U : 373U, 20}, {who == 4 ? 155U : 402U, 1}};
		other.have = other.saved;
		other.left = other.right = who == 4 ? 126 : 373;
		draw(who == 4 ? "skills-barbarian" : "skills-warlock", look, other);
	}
	look.page = Page::Gear;
	look.set = 1;
	mark = "SkaRow8";
	draw("gear-set2", look, ready);
	mark = "SkaCell3";
	look.set = 0;
	look.ask = Ask::Wear; look.name = "Meteor MF"; look.question = ready.question;
	draw("question", look, ready);
	look.ask = Ask::None;
	if (!pad) {
		Tip name;
		name.text = "\xC3\xBF" "c4Meteor MF\n\xC3\xBF" "c0Right click: name and colour\n";
		name.plain = name.under = true;
		name.at = {95 + 312, 156, 312, 66};
		draw("tab-tip", look, ready, name);
		look.list = true; look.row = 2;
		draw("page-list", look, ready);
		look.list = false; look.row = -1;
	}
	Tip tip;
	tip.text = "\xC3\xBF" "c3Repairs 1 Durability in 5 Seconds\nMagic Damage Reduced by 10\nMagic Items (Based on Character Level)\n160% Better Chance of Getting\n+200% Enhanced Defense\n+1 to All Skills\n\xC3\xBF" "c0Required Level: 42\nRequired Strength: 97\nDurability: 60 of 60\nDefense: 1467\n\xC3\xBF" "c4Russet Armor\nSkullder's Ire";
	tip.own = "Shared stash, page 2";
	tip.at  = Places["SkaCell3"];
	draw("item-text", look, ready, tip);
	{   // the text the game's own tooltip gets; the picture shows it in our box, for the case that the game shows none
		const std::string perfect = "\xEE\x81\xBE" ";Perfect", all = GameTip(tip.text + "\n", perfect, tip.own);
		if (all != "\xEE\x81\xBE" "5Shared stash, page 2\n\xEE\x81\xBE" "0" + tip.text + "\n" + perfect || !GameTip("", perfect, tip.own).empty() || GameTip("a", "", "") != "a") { std::puts("the text of the tooltip is not right"); ++bad; }
		Tip same;
		same.text = all;
		same.at   = tip.at;
		draw("item-perfect", look, ready, same);
	}

	{   // the longest names of the game, for each place
		View full = ready;
		const std::pair<int, const char*> names[] = {{1, "Tal Rasha's Horadric Crest"}, {2, "Tal Rasha's Adjudication"}, {3, "Immortal King's Soul Cage"}, {10, "Immortal King's Forge"}, {8, "Tal Rasha's Fine-Spun Cloth"},
			{9, "Immortal King's Pillar"}, {6, "Bul-Kathos' Wedding Band"}, {7, "The Stone of Jordan"}, {4, "Immortal King's Stone Crusher"}, {5, "Moser's Blessed Circle"}, {11, "Bul-Kathos' Tribal Guardian"}, {12, "Superior Blasphemous Compendium"}};
		const char* const where[] = {"Worn", "Inventory", "Shared 12", "Other set"};
		int               n = 0;
		for (const auto& [body, name] : names) {
			Slot& slot = full.gear[static_cast<std::size_t>(body)];
			slot.item.name = name;
			slot.state     = Piece::Comes;
			slot.where     = where[n++ % 4];
		}
		draw("gear-long", look, full);
		Choice stats = look;
		stats.page = Page::Stats;
		full.left = 53; full.leftNow = 49; full.right = 261; full.rightNow = 80;
		draw("stats-long", stats, full);
	}
	{   // the longest lines there can be, and a name of 20 wide letters
		View full = ready;
		full.old = OldGearText(true, true, true, 12, 180, true);
		CharmsView most;
		most.missing = most.noRoom = 94;
		look.ask = Ask::Wear; look.name = "MMMMMMMMMMMMMMMMMMMM"; look.warning = WarningText(12, most);
		look.question = {"12 pieces and 180 charms go on.", full.old, "Your points are set as saved.", "Uses 1 Token of Absolution. You have 1234."};
		draw("question-longest", look, full);
		look.ask = Ask::Save; look.warning.clear(); look.question = SaveQuestion();
		draw("question-save", look, ready);
		look.ask = Ask::None;
	}

	{   // the page Mercenaries
		Choice page;
		page.picked = 1;
		page.page   = Page::Mercenaries;
		mark        = "SkmCell3";
		View seen   = ready;
		draw("mercenaries-wait", page, seen);   // the first moment: they are being read
		const auto with = [&](const char* name, std::shared_ptr<const MercLook> mercs, int merc, const Tip& text = {}) {
			seen.mercs = std::move(mercs);
			page.merc  = merc;
			draw(name, page, seen, text);
		};
		with("mercenaries", Mercs(5), 4);
		with("mercenaries-1", Mercs(1), 0);
		with("mercenaries-3", Mercs(3), 0);
		with("mercenaries-0", Mercs(0), 0);
		auto fewer = std::make_shared<MercLook>(*Mercs(3));   // as the Merc Bundle has it at first: no amulet, no rings
		auto seven = std::make_shared<MercSet>(*fewer->set);
		std::erase_if(seven->mercs[0].gear, [](const MercPiece& piece) { const int b = piece.item.body; return b == 2 || b == 6 || b == 7; });
		fewer->set = seven;
		fewer->has[2] = fewer->has[6] = fewer->has[7] = false;
		with("mercenaries-slots", fewer, 0);
		auto game = std::make_shared<MercLook>(*fewer);       // the game's own four places
		auto four = std::make_shared<MercSet>(*seven);
		std::erase_if(four->mercs[0].gear, [](const MercPiece& piece) { return piece.item.body > 5; });
		game->set = four;
		game->has[8] = game->has[9] = game->has[10] = false;
		with("mercenaries-four", game, 0);
		with("mercenaries-old", Without(Kept::Never), 0);
		with("mercenaries-damaged", Without(Kept::Unreadable), 0);
		with("mercenaries-whose", Without(Kept::Whose), 0);
		with("mercenaries-noroom", Without(Kept::NoRoom), 0);
		auto odd = std::make_shared<MercSet>(*Mercs(5)->set);   // long names, every quality, no portrait, gear that could not be read, an item without a picture
		odd->mercs[0].name = "Bartholomew the Endless"; odd->mercs[0].type = "Desert Mercenary of the Far East";
		odd->mercs[1].icon.clear(); odd->mercs[1].type = "Eastern Sorceror";
		odd->mercs[2].known = false; odd->mercs[2].gear.clear();
		auto& gear = odd->mercs[0].gear;
		gear[0].item.name = "Griswold's Legacy of the Colossus"; gear[0].item.key.flags = 0; gear[0].item.key.quality = 6;
		gear[1].item.key.quality = 5; gear[2].item.key.flags = 0; gear[3].item.key.quality = 4; gear[4].item.key.quality = 8; gear[5].item.key.quality = 1;
		std::memcpy(&gear[5].item.key.code, "zzz ", 4);
		auto look2 = std::make_shared<MercLook>();
		look2->set = odd;
		with("mercenaries-odd", look2, 0);
		auto lengthy = std::make_shared<MercSet>(*Mercs(1)->set);   // the longest names of the game
		const char* const names[] = {"The General's Tan Do Li Ga", "Tal Rasha's Horadric Crest", "Immortal King's Soul Cage", "Andariel's Visage", "Tal Rasha's Fine-Spun Cloth", "Immortal King's Stone Crusher"};
		for (std::size_t i = 0; i < lengthy->mercs[0].gear.size(); ++i) { auto& one = lengthy->mercs[0].gear[i].item; one.name = names[i % std::size(names)]; one.key.flags = 0; one.key.quality = i % 2 == 0 ? 7 : 5; }
		auto look4 = std::make_shared<MercLook>();
		look4->set = lengthy;
		with("mercenaries-long", look4, 0);
		with("mercenaries-unread", look2, 2);
		auto dead = std::make_shared<MercSet>(*Mercs(2)->set);
		for (auto& merc : dead->mercs) merc.gear.clear();
		dead->mercs[0].dead = true;
		auto look3 = std::make_shared<MercLook>();
		look3->set = dead;
		with("mercenaries-dead", look3, 0);
		with("mercenaries-bare", look3, 1);
		seen.mercs = Mercs(5);
		page.merc  = 4;
		Tip words;   // a piece that is gone: the text from the save
		words.text = GameTip("\xC3\xBF" "c3Fire Resist -30%\n+30 to Strength\n+2 to All Skills\n\xC3\xBF" "c0Required Level: 83\nDefense: 387\n\xC3\xBF" "c4Demonhead\nAndariel's Visage", "", "As it was saved");
		words.at   = Places["SkmCell1"];
		draw("mercenaries-text", page, seen, words);
		View late = seen;
		late.stops = {"Open your stash first."};
		draw("mercenaries-stops", page, late);
		View bare;
		Tabs(bare);
		bare.picked = page.picked = 3;
		draw("mercenaries-empty", page, bare);
	}

	mark = "SkaCell3";
	auto gone = Example();
	gone.build.name = "Uber Keys";
	gone.build.points = gone.now.points;
	gone.now.items.erase(gone.now.items.begin() + 2);
	View lost = view(gone);
	lost.picked = look.picked = 2;
	draw("missing", look, lost);
	{
		auto both = Example();
		both.build.points = both.now.points;
		both.now.items.erase(both.now.items.begin() + 2);
		for (const std::size_t k : {4U, 7U}) std::erase_if(both.now.items, [&](const Item& item) { return item.key == both.build.charms.list[k].item.key; });
		View less = view(both);
		if (pad) mark = "SkaNoteBox|SkaRow3";
		draw("missing-charms", {1, Page::Gear, 0, 0, Ask::None, "", {}, "", false}, less);
		draw("question-missing-charms", {1, Page::Gear, 0, 0, Ask::Wear, "Meteor MF", less.question, less.warning, false}, less);
		for (const auto& text : less.question) std::printf("question: %s\n", text.c_str());
	}
	look.ask = Ask::Wear; look.name = "Uber Keys"; look.question = lost.question; look.warning = lost.warning;
	draw("question-missing", look, lost);
	look.ask = Ask::None;
	auto late = Example();
	late.now.stops = {"Open your stash first."};
	late.now.level = 41;
	late.now.items[0].needLevel = 62;
	late.now.items[5].needLevel = 7;
	late.now.materials = 0;
	View stop = view(late);
	look.picked = 1;
	draw("stops", look, stop);
	{   // the longest reasons and answers there are, with the longest name
		const std::string name = "Superior Blasphemous Compendium";
		View full = ready;
		full.canWear = full.wears = false;
		int n = 0;
		for (const auto& why : {name + ", and the vault can not take it: its sockets were changed, leave the game and come back first.", name + ", and the vault can not take it: it could not give it back in this game version.",
			name + ": make some in your inventory or stash."}) {
			full.stops = {"There is no room for " + why};
			if (n == 2) full.stops.push_back("Open your stash first.");
			Tip all;
			for (const auto& text : full.stops) all.text += "\xC3\xBF" "c1" + text + "\n";
			all.plain = true;
			all.at    = Places[pad ? "SkaNoteBox" : "SkaWear"];
			if (pad) mark = "SkaNoteBox|SkaRow3";
			draw(("stops-long" + std::to_string(++n)).c_str(), look, full, Long(full.stops, pad) ? all : Tip {});
		}
		mark = "SkaCell4";
		full = ready;
		full.good = false;
		Choice says  = look;
		says.message = true;
		n = 0;
		for (const char* rest : {". Everything is as before.", ". Everything is as before. No token was used.", ". Not everything is as before. 1 Token of Absolution was used. Read the chat."}) {
			full.message = "The game refused " + name + rest;
			draw(("answer-long" + std::to_string(++n)).c_str(), says, full);
		}
		full.message = "The game refused a step. Everything is as before. No token was used.";
		draw("answer-step", says, full);
	}

	{   // the colours of uniques and sets, runes and gems in the sockets: worn, coming, missing, see-through
		const auto rune = [](const char* code, std::uint32_t picture = 0) { Filling one; std::memcpy(&one.code, code, 4); one.quality = 2; one.graphic = picture; return one; };
		const Sockets spirit {true, {rune("r07 "), rune("r10 "), rune("r09 "), rune("r11 ")}};
		View   pieces = ready;
		Choice at     = look;
		at.page = Page::Gear; at.picked = 1; at.set = 0;
		const auto put = [&](int body, const char* name, const char* code, int quality, int id, int w, int h, Piece state, std::uint32_t sockets = 0, const Sockets& in = {}, std::uint32_t flags = 0) {
			Slot& slot = pieces.gear[static_cast<std::size_t>(body)];
			slot.item  = Save(Make(name, code, quality, id >= 0 ? id + 1 : 0, {}, w, h), body);
			slot.item.key.sockets = sockets; slot.item.key.flags = flags;
			slot.state = state; slot.sockets = in;
			slot.where = state == Piece::Missing ? "Not found" : state == Piece::Stays ? "Worn" : "Stash";
		};
		put(1, "Harlequin Crest", "uap ", 7, 248, 2, 2, Piece::Comes, 1, {true, {rune("gpw ")}});
		put(3, "Tal Rasha's Howling Wind", "uth ", 5, 79, 2, 3, Piece::Stays, 1, {true, {rune("r31 ")}});
		put(4, "Call to Arms", "crs ", 2, -1, 2, 3, Piece::Missing, 5, {true, {rune("r11 "), rune("r08 "), rune("r23 "), rune("r24 "), rune("r27 ")}}, 0x04000000);
		put(5, "Spirit", "uit ", 2, -1, 2, 4, Piece::Stays, 4, spirit, 0x04000000);
		put(8, "Tal Rasha's Fire-Spun Cloth", "zmb ", 5, 76, 2, 1, Piece::Stays);
		put(9, "Rite of Passage", "xlb ", 5, 97, 2, 2, Piece::Comes);
		put(10, "Laying of Hands", "ulg ", 5, 96, 2, 2, Piece::Stays);
		put(11, "Heart of the Oak", "fla ", 2, -1, 2, 3, Piece::Comes, 4, {true, {rune("r18 "), rune("r20 "), rune("r21 "), rune("r05 ")}}, 0x04000000);
		put(12, "Larzuk's Plate", "aar ", 2, -1, 2, 3, Piece::Stays, 4, {true, {rune("gpr "), rune("jew ", 2)}}, 0x00400000);
		draw("look", at, pieces);
		at.set = 1;
		draw("look-set2", at, pieces);
		at.set = 0; at.sockets = false;
		draw("look-off", at, pieces);
		at.under = "SkaCell5"; mark = "SkaCell5";
		draw("look-off-pointer", at, pieces);
		auto       mercs = std::make_shared<MercLook>();
		auto       five  = std::make_shared<MercSet>(*Mercs(5)->set);
		auto&      gear  = five->mercs[4].gear;
		const auto of    = [&](int body, int id, std::uint32_t sockets, const Sockets& in) {
			for (auto& piece : gear) if (piece.item.body == body) { piece.item.key.record = static_cast<std::uint32_t>(id + 1); piece.item.key.sockets = sockets; }
			mercs->sockets[SocketPlace(4, body)] = in;
		};
		of(4, -1, 4, {true, {rune("r08 "), rune("r03 "), rune("r07 "), rune("r12 ")}});
		of(1, 345, 1, {true, {rune("r15 ")}});
		of(3, -1, 4, {true, {rune("r01 "), rune("r12 "), rune("r14 "), rune("r28 ")}});
		of(10, 364, 0, {}); of(8, 242, 0, {}); of(9, 241, 0, {});
		mercs->set = five;
		Choice page;
		page.picked = 1; page.page = Page::Mercenaries; page.merc = 4;
		mark = "SkmCell3";
		pieces.mercs = mercs;
		draw("look-mercenaries", page, pieces);
		mark = "SkaCell4";
	}

	View none;
	Tabs(none);
	none.picked = look.picked = 3;
	draw("empty", look, none);

	for (const auto& name : Unknown) { std::printf("the layout has no part %s\n", name.c_str()); ++bad; }
	std::printf("%zu places, %d problems\n", Places.size(), bad);
	return bad == 0 ? 0 : 1;
}
