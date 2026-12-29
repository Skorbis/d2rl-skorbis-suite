// Offline tests of what the Armory says and shows of an item under the mouse (armory_tips.cpp) on the page "Mercenaries": there now, gone, not known, and
// nothing of one mercenary stays when another one is picked. The game, the loader and Perfect Items are pretended.
#include "../src/armory.h"
#include "../src/armory_tips.h"
#include "../src/qol.h"

#include <chrono>
#include <cstdio>
#include <thread>
#include <cstring>

namespace {
std::map<std::uint64_t, std::string> Game;       // what the game says of an item now
std::set<std::uint64_t>              Perfect;
std::set<std::uint64_t>              Asked;      // which ones a verdict was asked for
std::vector<PerfectSpot>             Glow;       // the pictures with an effect
bool                                 TipUp = false, TipPerfect = false;
int Checked = 0, Failed = 0;
#define CHECK(what) do { ++Checked; if (!(what)) { ++Failed; std::printf("line %d: %s\n", __LINE__, #what); } } while (false)
}  // namespace

namespace Armory {
auto TextOf(std::uint64_t unit) -> std::string { const auto it = Game.find(unit); return it != Game.end() ? it->second : ""; }
bool Fails = false;   // an item in the hand, or the look at it failed
int  Looks = 0;
auto PerfectOf(std::uint64_t unit, bool now) -> int { Asked.insert(unit); Looks += now ? 1 : 0; return Fails ? -1 : Game.count(unit) == 0 ? 0 : !now ? -1 : Perfect.count(unit) != 0 ? 1 : 0; }
}  // namespace Armory
auto PerfectLine() noexcept -> std::string { return "Perfect"; }
void PerfectWindow(const std::vector<PerfectSpot>& spots) noexcept { Glow = spots; }
void PerfectWindowTip(bool up, bool perfect, const PerfectSpot&) noexcept { TipUp = up; TipPerfect = perfect; }

using namespace Armory;

namespace {

struct Paper final : Screen {
	auto At(const std::string& part) -> Box override { return {part[3] == 'C' ? 100 : 500, 10 * (part.back() - '0'), 50, 8}; }
	void Show(const std::string&, bool) override {}
	void Say(const std::string&, char, const std::string&) override {}
	void Place(const std::string&, int, int, int, int) override {}
	void Image(const std::string&, const std::string&, int, int, int, int) override {}
	void Tint(const std::string&, std::int32_t) override {}
	void Button(const std::string&, bool, bool) override {}
};
struct Parts final : ItemTips::Hover {   // the game's tooltips: part -> text
	std::map<std::string, std::string> says;
	bool there = true;
	auto HoverText(const std::string& part, const Box&, const std::string& text) -> bool override {
		if (!there) return false;
		if (text.empty()) says.erase(part); else says[part] = text;
		return true;
	}
	auto Any(const std::string& word) const -> bool { for (const auto& [part, text] : says) if (text.find(word) != std::string::npos) return true; return false; }
};
auto Piece(int body, const char* name, const char* text) -> MercPiece { MercPiece p; p.item.body = body; p.item.name = name; p.text = text; return p; }

struct Window {   // as armory_window.cpp does it with every drawing
	View     view;
	Choice   look;
	ItemTips tips;
	Paper    paper;
	Parts    parts;
	std::string under;
	void Draw() { tips.Show(ItemSpots(look, view, paper), view.number, under, {1000, 500, 0.5F}, parts); tips.Point(under, {}); }
	void Settle() { for (int i = 0; i < 12; ++i) Draw(); }
};

void Mercenaries() {
	auto set = std::make_shared<MercSet>();
	set->kept = Kept::Good;
	set->mercs.resize(2);
	set->mercs[0].name = "Razan"; set->mercs[1].name = "Barani";
	set->mercs[0].gear = {Piece(1, "Helm", "old helm"), Piece(3, "Mail", "old mail"), Piece(4, "Spear", ""), Piece(8, "Belt", "old belt")};
	set->mercs[1].gear = {Piece(1, "Cap", "old cap"), Piece(5, "Shield", "")};
	auto look = std::make_shared<MercLook>();
	look->set = set;
	look->unit[0][1] = 11; look->unit[0][3] = 13; look->unit[0][4] = 14;   // the belt is gone
	look->unit[1][1] = 21;
	Game    = {{11, "live helm"}, {13, "live mail"}, {21, "live cap"}};    // 14: the player's side does not know it
	Perfect = {11, 14};
	Window w;
	w.view.number = 1; w.view.picked = 0; w.view.there = true; w.view.tabs[0].used = true;
	w.view.mercs  = look;
	w.look.page   = Page::Mercenaries;
	w.Settle();
	const std::string grey = "\xEE\x81\xBE" "5As it was saved\n\xEE\x81\xBE" "0";
	CHECK(w.parts.says["SkmCell1"] == "live helm\nPerfect" && w.parts.says["SkmRow2"] == "live helm\nPerfect");   // there: the game's text, the line of Perfect Items
	CHECK(w.parts.says["SkmCell3"] == "live mail" && w.parts.says["SkmRow4"] == "live mail");
	CHECK(w.parts.says["SkmCell8"] == grey + "old belt" && w.parts.says["SkmRow6"] == grey + "old belt");          // gone: the text of the save
	CHECK(w.parts.says.count("SkmCell4") == 0 && w.tips.Text("SkmCell4").empty() && !w.tips.ByGame("SkmCell4"));  // no text at all: the window shows the name
	CHECK(Asked.count(0) == 0 && Glow.size() == 1 && Glow[0].l == 1050 && Glow[0].worn);                           // one effect: the helm in the doll, not in the list
	w.under = "SkmCell1"; w.Draw();
	CHECK(TipUp && TipPerfect);
	w.under = "SkmCell8"; w.Draw();
	CHECK(TipUp && !TipPerfect);
	w.under = "SkmCell4"; w.Draw();
	CHECK(!TipUp && !TipPerfect);

	// another portrait, the same view, the pointer still on the head: at the very next drawing nothing of the first one is left
	w.under = "SkmCell1"; w.Draw();
	CHECK(TipPerfect);
	w.look.merc = 1;
	w.Draw();
	CHECK(w.parts.says["SkmCell1"] == "live cap" && w.parts.says.size() == 2 && !w.parts.Any("helm") && !w.parts.Any("mail") && !w.parts.Any("belt") && !w.parts.Any("Perfect"));
	CHECK(Glow.empty() && TipUp && !TipPerfect && w.tips.Text("SkmCell3").empty() && w.tips.Text("SkmCell8").empty());
	w.look.merc = 0;
	w.Draw();
	CHECK(w.parts.says["SkmCell1"] == "live helm\nPerfect" && Glow.size() == 1 && TipPerfect);

	// he is dismissed, the piece is sold: the old view goes on without a crash, the next look has the saved text and no effect
	Game.clear();
	w.Draw();
	CHECK(w.parts.says["SkmCell1"] == "live helm\nPerfect");
	w.view.number = 2;
	w.Draw();
	CHECK(w.parts.says["SkmCell1"] == grey + "old helm" && Glow.empty() && TipUp && !TipPerfect);

	// no answer at first: asked again while the window stays open, without a new look and without the pointer on it, but not at every drawing
	Game = {{11, "live helm"}};
	Fails = true; Looks = 0; w.under = "";
	w.view.number = 9; w.Settle();
	CHECK(Glow.empty() && Looks == 1);
	Fails = false; w.Settle();
	CHECK(Glow.empty() && Looks == 1);
	std::this_thread::sleep_for(std::chrono::milliseconds(550));
	w.Settle();
	CHECK(Glow.size() == 1 && Looks == 2);
	w.under = "SkmCell1";

	// another page, a question over the window, closing: all gone at once
	Game = {{11, "live helm"}};
	w.view.number = 10; w.Settle();
	CHECK(Glow.size() == 1);
	w.look.page = Page::Stats;
	w.Draw();
	CHECK(w.parts.says.empty() && Glow.empty() && !TipUp && !TipPerfect);
	w.look.page = Page::Mercenaries; w.Settle();
	CHECK(Glow.size() == 1 && TipPerfect);
	w.tips.Close();
	CHECK(Glow.empty() && !TipUp && !TipPerfect);

	// an old data mod without the hover parts: the window draws the same text itself
	Window old;
	old.view = w.view; old.look = w.look; old.parts.there = false;
	old.Settle();
	CHECK(!old.tips.ByGame("SkmCell1") && old.tips.Text("SkmCell1") == "live helm\nPerfect" && old.tips.Text("SkmCell8") == grey + "old belt");
}

}  // namespace

int main() {
	Mercenaries();
	std::printf("%d checks, %d failed\n", Checked, Failed);
	return Failed == 0 ? 0 : 1;
}
