// Skorbis Safeguards Bundle - the window "Vault" (see vault.h).
//
// Our own panel skorbis-safeguards-bundle/VaultPanel (data mod, vaultWindow() in mod.js) in the look of the Skorbis stash, beside the inventory.
// Opened by the hotkey "Vault" (Options > Controls > Skorbis, Shift+V at first), the Vault button (vault_button.cpp) or skvault open.
// Take out only:
// With a controller: the same window as a panel of its own in the game's frame (pad_row.h), without the inventory: the pages stand in the right half, and a pointer
// (vault_pad.h). Opened from the stash it has the row Stash / Armory / Vault over it.
//   tabs Stash / Character / Mercenary / Other, items in their old spots, a page per old page; the page grid at the side shows only pages that
//   hold something, the search box looks through all tabs; a click takes an item into the inventory, a click on the gold what fits.
//   A fifth tab "Not sure" is there only while something waits for an answer (vault_rescue.cpp): a click picks an item, two buttons in a box say what
//   happened to it. The box covers half of the grid, so an old page with items in both halves is shown as two pages.
// SDK only: panel, widgets, input listener + text session. The item pictures are the game's own sprites (item_art.inc).

#include "large_font.h"
#include "safeguards.h"
#include "sk_item_bytes.h"
#include "vault.h"
#include "vault_row.h"
#include "pad_row.h"
#include "vault_pad.h"
#include "vault_tip.h"

#include "item_art.inc"
#include "statbook_fontw.inc"

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

using namespace Vault;
using Clock = std::chrono::steady_clock;
using WH    = D2RL::Widgets::WidgetHandle;
namespace Itm = D2RL::Items;

// ---- geometry = mod.js vaultWindow() -----------------------------------------------------------------------------------------------------------
constexpr int GX = 89, GY = 229, Cell = 98, Cols = 16, Rows = 12, Cells = Cols * Rows;
constexpr int PanelW = 1750, SideCW = 150, SideCH = 131, SidePX = 151, SidePY = 132;
constexpr int TabX = 95, TabY = 156, TabH = 72, Tabs = 5, TabsWide = 1560, TabAsk = 4;   // four of 390, or five of 312 while something waits
constexpr int HalfRows = 6, AskX = 146, AskYLow = 875, AskYHigh = 239, AskW = 1455, AskH = 510;   // the question's box: under the upper rows or over the lower ones
constexpr int AskBX = 67, AskBStep = 690, AskBY = 225, AskBW = 630, AskBH = 93, AskAllX = 400, AskAllY = 405, AskAllW = 655, AskAllH = 75;   // in the box
constexpr int AllW = 330, AllH = 66;   // the button "Take all out"
constexpr int BoxW = 465, BoxH = 70, BoxXx = 415;
constexpr int GoldX = 560, GoldW = 630, GoldH = 92, Far = -5000;
// What stands in another place in the window for a controller (vaultpadhd.json): it lies in the game's frame, the pages in its right half
struct Look { int sideX, sideY, sideCols, sideN, allX, allY, boxX, boxY, arrowL, arrowR, pageY, goldY, tipBottom, tipLeft, tipRight; };
constexpr Look WithMouse {1745, 256, 3, 33, 150, 64, 1745, 184, 553, 1136, 1430, 1540, 1690, 10, 2205}, OnPlate {1820, 256, 6, 54, 2396, 172, 1820, 170, 556, 1140, 1418, 1478, 1625, 92, 2830};
auto At() -> const Look&;
constexpr int TipSize = 30, TipSpace = 5, TipLine = 42, TipPad = 14, TipGap = 14, TipTop = 20, TipColours = 9;
constexpr std::array<int, TipColours> TipPool {44, 12, 44, 44, 16, 16, 12, 6, 4};   // = TIP in mod.js: white, red, green, blue, gold, grey, orange, yellow, purple
constexpr const char* TabNames[Tabs] = {"Stash", "Character", "Mercenary", "Other", "Not sure"};

const D2RL::PluginContext*       Ctx     = nullptr;
const D2RL::PanelService*        Panels  = nullptr;
const D2RL::OverlayService*      Overlay = nullptr;
const D2RL::InputService*        Input   = nullptr;
const D2RL::LocalizationService* Texts   = nullptr;   // null = the needs of an item keep the colour they were read with
D2RL::Panels::RegistrationHandle Panel   = D2RL::Panels::InvalidHandle;
D2RL::Overlay::CallbackHandle    FrameCb = D2RL::Overlay::InvalidCallbackHandle;
D2RL::Input::ActionHandle        Hotkey  = D2RL::Input::InvalidHandle;
D2RL::Input::KeyListenerHandle   KeyListener = D2RL::Input::InvalidKeyListenerHandle;
bool                             InputOk = false, Watching = false;
constexpr const char*            PanelName = "skorbis-safeguards-bundle/VaultPanel", * PadName = "skorbis-safeguards-bundle/VaultPad";
D2RL::Panels::RegistrationHandle PadPanel = D2RL::Panels::InvalidHandle;   // the same window for a controller
std::atomic_bool                 OnPad {false};                              // the open window is that one
auto At() -> const Look& { return OnPad.load() ? OnPlate : WithMouse; }

// ---- widgets: looked up when they are first needed, only changes are sent ------------------------------------------------------------------------

struct Widget { WH handle = D2RL::Widgets::InvalidHandle; int shown = -1; std::string text, file; D2RL::Widgets::Rect rect {Far, Far, -1, -1}; };
std::unordered_map<std::string, Widget> Known;
WH                                      Root = D2RL::Widgets::InvalidHandle;
int                                     Lost = 0;
// A window that opens again still has its parts where they were last. What was moved in from outside goes back there first, so nothing old is seen: no
// message of the last time, no tooltip, no box. One list for each of the two windows.
std::array<std::set<std::string>, 2>    Moved;

auto Get(const std::string& name) -> Widget* {
	auto [at, fresh] = Known.try_emplace(name);
	if (fresh && widgets->findWidget(Ctx, Root, name.c_str(), &at->second.handle) != D2RL::Widgets::Result::Success) {
		at->second.handle = D2RL::Widgets::InvalidHandle;
		if (++Lost == 1) Log("window: the part " + name + " is missing. Is the data mod the same version?");
	}
	return at->second.handle != D2RL::Widgets::InvalidHandle ? &at->second : nullptr;
}
void Forget() {
	for (const auto& [name, one] : Known) if (one.handle != D2RL::Widgets::InvalidHandle) (void)widgets->releaseHandle(Ctx, one.handle);
	if (Root != D2RL::Widgets::InvalidHandle) (void)widgets->releaseHandle(Ctx, Root);
	Known.clear();
	Root = D2RL::Widgets::InvalidHandle;
	Lost = 0;
}
auto Waiting(const std::string& name) -> bool {   // = the parts mod.js puts at x -5000
	if (name.size() > 4 && name[4] >= '0' && name[4] <= '9' && (name[3] == 'T' || name[3] == 'P' || name[3] == 'Q' || name[3] == 'D')) return true;
	for (const char* start : {"SkvTip", "SkvHov", "SkvCHov", "SkvCur", "SkvMsg", "SkvAsk", "SkvSel", "SkvFive", "SkvRow"}) if (name.rfind(start, 0) == 0) return true;
	return false;
}
void Show(const std::string& name, bool on) {
	// The panel shows every part when it opens, whatever the layout says. Parts of the pools wait outside the screen: leave them until they are needed.
	if (!on && Known.find(name) == Known.end() && Waiting(name)) return;
	if (Widget* w = Get(name); w != nullptr && w->shown != static_cast<int>(on)) {
		(void)widgets->setWidgetVisible(Ctx, w->handle, on);
		w->shown = on;
	}
}
void Place(const std::string& name, int x, int y, int width, int height) {
	const D2RL::Widgets::Rect rect {x, y, width, height};
	if (Widget* w = Get(name); w != nullptr && std::memcmp(&w->rect, &rect, sizeof(rect)) != 0) {
		(void)widgets->setWidgetRect(Ctx, w->handle, &rect);
		w->rect = rect;
		if (x != Far && Waiting(name)) Moved[OnPad.load() ? 1 : 0].insert(name);
	}
}
void AllAway() {   // just opened
	std::set<std::string> names;
	names.swap(Moved[OnPad.load() ? 1 : 0]);
	for (const auto& name : names) Place(name, Far, 0, 10, 10);
}
void Say(const std::string& name, const std::string& text) {
	if (Widget* w = Get(name); w != nullptr && w->text != text) {
		(void)widgets->setText(Ctx, w->handle, text.c_str());
		w->text = text;
	}
	Show(name, !text.empty());
}
// "" = mouse and keyboard, else the game's sign of the button A of this controller
auto PadSign() -> std::string {
	if (!OnPad.load()) return "";
	char          text[128] {};
	std::uint32_t need = 0;
	return D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetGlyphTextFieldEnd) && widgets->getGlyphText(Ctx, D2RL::Input::ControllerButton::A, text, sizeof(text), &need) == D2RL::Widgets::Result::Success
		&& text[0] != 0 ? text : "A";
}
void Picture(const std::string& name, const std::string& file, int x, int y, int width, int height) {
	Widget* w = Get(name);
	if (w == nullptr) return;
	const D2RL::Widgets::Rect box {x, y, width, height};
	const bool                moved = std::memcmp(&w->rect, &box, sizeof(box)) != 0;
	Place(name, x, y, width, height);
	if (moved || w->file != file) {
		(void)widgets->setImageSprite(Ctx, w->handle, file.c_str(), &box);
		w->file = file;
	}
	Show(name, true);
}

// ---- texts ------------------------------------------------------------------------------------------------------------------------------------------

constexpr float Stretch = 1.08F;   // font tables -> panel units, measured in the game ("Shared.." at size 21 = 117 units)
auto Wide(const std::string& text, const short* table, int size, int spacing) -> int {
	long sum = 0;
	for (const unsigned char c : text) sum += c >= 32 && c < 127 ? table[c - 32] : table[0];
	return static_cast<int>(static_cast<float>(sum * SkLargeFont::Pt(size)) * Stretch / 1000.0F) + spacing * static_cast<int>(text.size());
}
auto Fit(std::string text, int room, int size) -> std::string {
	if (Wide(text, ExocetW, size, 2) <= room) return text;
	while (text.size() > 2 && Wide(text + "..", ExocetW, size, 2) > room) text.pop_back();
	return text + "..";
}
auto Lower(std::string text) -> std::string {
	for (char& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
	return text;
}
auto Number(std::uint64_t value) -> std::string { return std::to_string(value); }

// Which of its pictures a ring, an amulet, a jewel or a charm has: the loader's number for it is always 0 on the host's side (1.4.2-beta), but the item's
// bytes have it, behind its code, seed, level and quality. The code takes more or less room, so every code has its own place. Only for the picture;
// if the seed and the quality do not stand where they should, it is the first one.
auto VariantOf(const Item& item) -> std::uint32_t {
	struct Known { char code[4]; std::size_t at; };         // the first bit of the seed
	constexpr Known           known[] = {{"rin", 85}, {"amu", 82}, {"jew", 87}, {"cjw", 86}, {"cm1", 84}, {"cm2", 83}, {"cm3", 84}, {"cs2", 82}, {"vip", 86}};
	const std::string         bytes   = SkItemBytes::WithoutOwner(item.bytes);
	const auto                read    = [&](std::size_t at, int count) {
		std::uint32_t value = 0;
		for (int i = 0; i < count; ++i, ++at) if (at / 8 < bytes.size() && ((static_cast<unsigned char>(bytes[at / 8]) >> (at % 8)) & 1) != 0) value |= 1U << i;
		return value;
	};
	for (const auto& one : known) if (std::memcmp(one.code, &item.facts.code, 3) == 0)
		return read(one.at, 32) == item.facts.generationSeed && read(one.at + 39, 4) == item.facts.quality && read(one.at + 43, 1) == 1 ? read(one.at + 44, 3) : item.facts.graphic;
	return item.facts.graphic;
}

// the three keys share one picture in the game; a data mod can give each its own (then it is used, as in the inventory)
auto KeyPicture(const char* code) -> const char* {
	static const char* const own[3] {"ITEMS\\misc\\key\\sk_key_terror", "ITEMS\\misc\\key\\sk_key_hate", "ITEMS\\misc\\key\\sk_key_destruction"};
	if (code[0] != 'p' || code[1] != 'k' || code[2] < '1' || code[2] > '3') return nullptr;
	static const bool there = [] {
		if (!D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceLoadImageFieldEnd)) return false;
		D2RL::Overlay::ImageHandle image = D2RL::Overlay::InvalidImageHandle;
		if (Overlay->loadImage(Ctx, "data/hd/global/ui/items/misc/key/sk_key_terror.sprite", 0, &image, nullptr) != D2RL::Overlay::Result::Success) return false;
		(void)Overlay->releaseImage(Ctx, image);
		return true;
	}();
	return there ? own[code[2] - '1'] : nullptr;
}

auto PictureOf(const Item& item) -> std::string {
	const Facts& f = item.facts;
	char code[5] {};
	std::memcpy(code, &f.code, 4);
	for (char& c : code) if (c == ' ') c = 0;
	if (f.record > 0) {
		const int  id   = static_cast<int>(f.record) - 1;
		const auto find = [&](const auto& table) -> const char* {
			for (const auto& one : table) if (one.id == id) return one.sprite;
			return nullptr;
		};
		const char* own = f.quality == static_cast<std::uint32_t>(Itm::Quality::Unique) ? find(SkArtUniques) : f.quality == static_cast<std::uint32_t>(Itm::Quality::Set) ? find(SkArtSets) : nullptr;
		if (own != nullptr) return own;
	}
	if (const char* key = KeyPicture(code); key != nullptr) return key;
	for (const auto& base : SkArtBases) {
		if (std::strcmp(base.code, code) != 0) continue;
		return base.variants > 0 ? std::string(base.sprite) + std::to_string(VariantOf(item) % base.variants + 1) : std::string(base.sprite);
	}
	return "";   // another mod's item: no picture of ours, the name stands in its cells
}
auto ColourOf(const Facts& f) -> int {   // white, grey, blue, yellow, green, gold, orange
	if ((f.flags & Itm::ItemFlagRuneword) != 0) return 5;
	switch (static_cast<Itm::Quality>(f.quality)) {
	case Itm::Quality::Inferior: return 1;
	case Itm::Quality::Magic:    return 2;
	case Itm::Quality::Rare:     return 3;
	case Itm::Quality::Set:      return 4;
	case Itm::Quality::Unique:   return 5;
	case Itm::Quality::Crafted:  return 6;
	default:                     return 0;
	}
}

// ---- pages --------------------------------------------------------------------------------------------------------------------------------------------

struct Spot { std::size_t entry; int x, y, w, h; };
struct Names { std::string who, kind; };   // "MercStudy" + "cube": the page bar shows both, the small cell at the side one over the other
struct Page { int tab = 0; std::string name; Names side; int number = 1; std::vector<Spot> spots; std::uint64_t gold = 0; std::uint32_t goldId = 0; int hits = 0; bool low = false; };   // low: a question's page that shows the lower rows

std::vector<Entry>       All;
std::vector<bool>        Hit;
std::vector<Page>        Pages;       // tab by tab
std::array<int, Tabs>    Open {-1, -1, -1, -1, -1};   // the open page of every tab, index into Pages
int                      Tab = 0, SideTop = 0;
int                      Asked = 0;                // how many items wait for an answer
std::uint32_t            Picked = 0;               // the one the player clicked, its number
std::vector<std::uint32_t> ForAll;                 // not empty = the box asks the second question: one answer for these
std::uint32_t            Seen = 0;
std::string              Query, SeenQuery, Message;
bool                     InBox = false;            // the message stands in the box of "Not sure", instead of its two lines
Clock::time_point        MessageUntil {};
float                    MouseX = -1, MouseY = -1;
std::atomic_bool         Active {false}, Typing {false};

void AddTo(std::vector<Page>& out, int tab, const Names& names, const std::vector<std::size_t>& items) {
	const std::string name = names.who + (names.kind.empty() ? "" : " " + names.kind);
	Page              page;
	std::vector<bool> taken(Cells, false);
	const auto        free = [&](int x, int y, int w, int h) {
		if (x < 0 || y < 0 || x + w > Cols || y + h > Rows) return false;
		for (int b = y; b < y + h; ++b) for (int a = x; a < x + w; ++a) if (taken[static_cast<std::size_t>(b * Cols + a)]) return false;
		return true;
	};
	const auto put = [&](std::size_t i, int x, int y, int w, int h) {
		for (int b = y; b < y + h; ++b) for (int a = x; a < x + w; ++a) taken[static_cast<std::size_t>(b * Cols + a)] = true;
		page.spots.push_back({i, x, y, w, h});
	};
	const auto start = [&](int number) {
		page      = {};
		page.tab  = tab;
		page.name = number == 1 ? name : name + " - " + std::to_string(number);
		page.side = names;
		page.number = number;
		std::fill(taken.begin(), taken.end(), false);
	};
	start(1);
	std::vector<std::size_t> later;
	for (const auto i : items) {
		const auto& f = All[i].item.facts;
		if (f.code == GoldCode) {
			page.gold += f.quantity;
			page.goldId = All[i].id;
			continue;
		}
		const int  w = std::clamp(static_cast<int>(f.width), 1, 4), h = std::clamp(static_cast<int>(f.height), 1, 6);
		const bool grid = f.merc == 0 && f.container != static_cast<std::uint32_t>(Itm::ItemContainer::Equipment) && f.container != static_cast<std::uint32_t>(Itm::ItemContainer::Belt)
			&& f.container != static_cast<std::uint32_t>(Itm::ItemContainer::Cursor);
		if (grid && free(f.x, f.y, w, h)) put(i, f.x, f.y, w, h);   // its old spot
		else later.push_back(i);
	}
	int number = 1;
	while (!later.empty()) {   // worn ones, and two of different days from the same spot
		std::vector<std::size_t> rest;
		for (const auto i : later) {
			const auto& f = All[i].item.facts;
			const int   w = std::clamp(static_cast<int>(f.width), 1, 4), h = std::clamp(static_cast<int>(f.height), 1, 6);
			bool        done = false;
			for (int y = 0; y < Rows && !done; ++y) for (int x = 0; x < Cols && !done; ++x) if (free(x, y, w, h)) {
				put(i, x, y, w, h);
				done = true;
			}
			if (!done) rest.push_back(i);
		}
		later = std::move(rest);
		if (later.empty()) break;
		out.push_back(page);
		start(++number);
	}
	out.push_back(page);
}

// A page of "Not sure": only half of the rows can be seen beside the box. Upper rows with the box below, lower rows on a page of their own with the box above.
void AddQuestions(std::vector<Page>& out, const Names& names, const std::vector<std::size_t>& items) {
	struct Half { Page page; std::vector<bool> taken = std::vector<bool>(Cells, false); };
	std::vector<Half> halves(2);
	halves[1].page.low = true;
	const auto put = [&](Half& half, std::size_t i, int x, int y, int w, int h) {
		const int first = half.page.low ? HalfRows : 0;
		if (x < 0 || y < first || x + w > Cols || y + h > first + HalfRows) return false;
		for (int b = y; b < y + h; ++b) for (int a = x; a < x + w; ++a) if (half.taken[static_cast<std::size_t>(b * Cols + a)]) return false;
		for (int b = y; b < y + h; ++b) for (int a = x; a < x + w; ++a) half.taken[static_cast<std::size_t>(b * Cols + a)] = true;
		half.page.spots.push_back({i, x, y, w, h});
		return true;
	};
	std::vector<std::size_t> later;
	const auto wide = [](const Facts& f) { return f.code == GoldCode ? 2 : std::clamp(static_cast<int>(f.width), 1, 4); };
	const auto high = [](const Facts& f) { return f.code == GoldCode ? 1 : std::clamp(static_cast<int>(f.height), 1, HalfRows); };
	for (const auto i : items) {
		const auto& f    = All[i].item.facts;
		const bool  grid = f.code != GoldCode && f.merc == 0 && f.container != static_cast<std::uint32_t>(Itm::ItemContainer::Equipment) && f.container != static_cast<std::uint32_t>(Itm::ItemContainer::Belt)
			&& f.container != static_cast<std::uint32_t>(Itm::ItemContainer::Cursor);
		if (!grid || !(put(halves[0], i, f.x, f.y, wide(f), high(f)) || put(halves[1], i, f.x, f.y, wide(f), high(f)))) later.push_back(i);
	}
	for (const auto i : later) {   // worn ones, gold, and what lay in both halves: the first free spot
		const auto& f    = All[i].item.facts;
		bool        done = false;
		for (std::size_t n = 0; !done; ++n) {
			if (n == halves.size()) halves.emplace_back();
			const int first = halves[n].page.low ? HalfRows : 0;
			for (int y = first; y < first + HalfRows && !done; ++y) for (int x = 0; x < Cols && !done; ++x) done = put(halves[n], i, x, y, wide(f), high(f));
		}
	}
	const std::string name   = names.who + (names.kind.empty() ? "" : " " + names.kind);
	int               number = 0;
	for (auto& half : halves) {
		if (half.page.spots.empty()) continue;
		half.page.tab    = TabAsk;
		half.page.side   = names;
		half.page.number = ++number;
		half.page.name   = number == 1 ? name : name + " - " + std::to_string(number);
		out.push_back(std::move(half.page));
	}
}

auto TabCount() -> int { return Asked > 0 ? Tabs : TabAsk; }
auto TabWidth() -> int { return TabsWide / TabCount(); }

void Build() {
	const std::string openName = Open[static_cast<std::size_t>(Tab)] >= 0 && Open[static_cast<std::size_t>(Tab)] < static_cast<int>(Pages.size()) ? Pages[static_cast<std::size_t>(Open[static_cast<std::size_t>(Tab)])].name : std::string();
	Seen = Generation();
	All  = List();
	// what Equip put in and what still waits for the save: not to be taken out yet, but whoever looks for it has to see it
	for (auto& one : Filed()) if (one.state == State::Coming && !one.back) All.push_back(std::move(one));
	const auto waits = Waits(Who());
	if (Asked != static_cast<int>(waits.size())) ForAll.clear();
	Asked = static_cast<int>(waits.size());
	All.insert(All.end(), waits.begin(), waits.end());
	std::map<std::tuple<int, int, std::string, int>, std::pair<Names, std::vector<std::size_t>>> groups;   // tab, order, character, order -> name, items
	for (std::size_t i = 0; i < All.size(); ++i) {
		const auto& item = All[i].item;
		const auto& f    = item.facts;
		std::tuple<int, int, std::string, int> key;
		Names                                  name;
		const bool                             ask = All[i].state == State::Waiting;
		if (f.merc != 0) { key = {2, 0, item.who, 0}; name = {item.who, ""}; }
		else if (f.container == FromGolem) { key = {3, 1, item.who, 0}; name = {item.who, "golem"}; }
		else switch (static_cast<Itm::ItemContainer>(f.container)) {
		case Itm::ItemContainer::PersonalStash: key = {0, 0, item.who, 0}; name = {item.who, ""}; break;
		case Itm::ItemContainer::SharedStash:   key = {0, 1, "", f.tab}; name = {"Shared " + std::to_string(f.tab + 1), ""}; break;
		case Itm::ItemContainer::Equipment: case Itm::ItemContainer::Belt: case Itm::ItemContainer::Cursor: key = {1, 0, item.who, 1}; name = {item.who, "worn"}; break;
		case Itm::ItemContainer::Inventory:     key = {1, 0, item.who, 0}; name = {item.who, ""}; break;
		case Itm::ItemContainer::CustomPage:    key = {1, 0, item.who, 2}; name = {item.who, "charms"}; break;
		case Itm::ItemContainer::Cube:          key = {1, 0, item.who, 3}; name = {item.who, "cube"}; break;
		default:                                key = {3, 0, item.who, 0}; name = {item.who, ""}; break;
		}
		if (ask) {   // all places in one tab, so the page says which one it is
			if (f.merc != 0) name.kind = "merc";
			else if (f.container == static_cast<std::uint32_t>(Itm::ItemContainer::PersonalStash)) name.kind = "stash";
			key = {TabAsk, std::get<0>(key) * 10 + std::get<1>(key), std::get<2>(key), std::get<3>(key)};
		}
		auto& group = groups[key];
		group.first = name;
		group.second.push_back(i);
	}
	Pages.clear();
	for (const auto& [key, group] : groups) {
		if (std::get<0>(key) == TabAsk) AddQuestions(Pages, group.first, group.second);
		else AddTo(Pages, std::get<0>(key), group.first, group.second);
	}
	if (Tab >= TabCount()) {   // the last question is answered
		Tab = 0;
		for (int t = 0; t < TabAsk; ++t) if (std::any_of(Pages.begin(), Pages.end(), [t](const Page& p) { return p.tab == t; })) { Tab = t; break; }
	}
	for (int t = 0; t < Tabs; ++t) {
		int first = -1, same = -1;
		for (std::size_t p = 0; p < Pages.size(); ++p) if (Pages[p].tab == t) {
			if (first < 0) first = static_cast<int>(p);
			if (t == Tab && Pages[p].name == openName) same = static_cast<int>(p);
		}
		Open[static_cast<std::size_t>(t)] = same >= 0 ? same : first;
	}
	SeenQuery = "\x01";   // look again
}

auto TipPlain(const std::string& tip) -> std::string;
void Search() {
	if (SeenQuery == Query) return;
	SeenQuery = Query;
	std::vector<std::string> words;
	std::string              word;
	for (const char c : Lower(Query) + " ") {
		if (c != ' ') { word += c; continue; }
		if (!word.empty()) words.push_back(word);
		word.clear();
	}
	Hit.assign(All.size(), true);
	for (std::size_t i = 0; i < All.size(); ++i) {
		const auto        text = WordsOf(All[i].item);
		const std::string hay  = Lower(text.name + " " + text.base + " " + All[i].item.who + " " + PlaceText(All[i].item.facts) + " " + TipPlain(All[i].item.tip));
		for (const auto& one : words) if (hay.find(one) == std::string::npos) Hit[i] = false;
	}
	for (auto& page : Pages) page.hits = static_cast<int>(std::count_if(page.spots.begin(), page.spots.end(), [](const Spot& s) { return Hit[s.entry]; }));
	SideTop = 0;
}

auto Searching() -> bool { return !Query.empty(); }
// the pages in the grid at the side: of this tab, or of all tabs with something the search found
auto SidePages() -> std::vector<int> {
	std::vector<int> out;
	for (std::size_t p = 0; p < Pages.size(); ++p) if (Searching() ? Pages[p].hits > 0 : Pages[p].tab == Tab) out.push_back(static_cast<int>(p));
	return out;
}
auto OpenPage() -> const Page* {
	const int p = Open[static_cast<std::size_t>(Tab)];
	return p >= 0 && p < static_cast<int>(Pages.size()) ? &Pages[static_cast<std::size_t>(p)] : nullptr;
}
auto SpotAt(float x, float y) -> const Spot* {
	const Page* page = OpenPage();
	if (page == nullptr) return nullptr;
	for (const auto& s : page->spots) if (x >= GX + s.x * Cell && x < GX + (s.x + s.w) * Cell && y >= GY + s.y * Cell && y < GY + (s.y + s.h) * Cell) return &s;
	return nullptr;
}
// ---- the box of "Not sure" ----
enum class AskPart { Outside, Nothing, Lost, Sold, All };
auto AskY(const Page& page) -> int { return page.low ? AskYHigh : AskYLow; }
auto Within(float x, float y, int left, int top, int width, int height) -> bool { return x >= left && x < left + width && y >= top && y < top + height; }
auto AskAt(float x, float y) -> AskPart {
	const Page* page = OpenPage();
	if (Tab != TabAsk || page == nullptr || !Within(x, y, AskX, AskY(*page), AskW, AskH)) return AskPart::Outside;
	const int top = AskY(*page);
	if (Within(x, y, AskX + AskBX, top + AskBY, AskBW, AskBH)) return AskPart::Lost;
	if (Within(x, y, AskX + AskBX + AskBStep, top + AskBY, AskBW, AskBH)) return AskPart::Sold;
	if (Within(x, y, AskX + AskAllX, top + AskAllY, AskAllW, AskAllH)) return AskPart::All;
	return AskPart::Nothing;
}
auto PickedSpot() -> const Spot* {   // only on the page that is seen: an answer never goes to an item nobody looks at
	const Page* page = OpenPage();
	if (Tab != TabAsk || page == nullptr || Picked == 0) return nullptr;
	for (const auto& s : page->spots) if (All[s.entry].id == Picked) return &s;
	return nullptr;
}

// What "Take all out" takes, in this order: what is seen on the open page, then the other pages; large ones first, gold last. While a search is on only what it found.
auto AllOfThem() -> std::vector<VaultAll::One> {
	struct Place { VaultAll::One one; bool here; };
	std::vector<Place> list;
	const Page* const  open = OpenPage();
	for (const auto& page : Pages) {
		if (page.tab == TabAsk) continue;
		for (const auto& s : page.spots) {
			const Entry& entry = All[s.entry];
			if (entry.state != State::Here || !Hit[s.entry]) continue;
			list.push_back({{entry.id, std::clamp(static_cast<int>(entry.item.facts.width), 1, 4), std::clamp(static_cast<int>(entry.item.facts.height), 1, 6)}, &page == open});
		}
	}
	if (Query.empty()) for (const auto& entry : All) if (entry.state == State::Here && entry.item.facts.code == GoldCode) list.push_back({{entry.id, 0, 0}, false});
	std::stable_sort(list.begin(), list.end(), [](const Place& a, const Place& b) { return a.here != b.here ? a.here : a.one.w * a.one.h > b.one.w * b.one.h; });
	std::vector<VaultAll::One> out;
	for (const auto& one : list) out.push_back(one.one);
	return out;
}

auto SideAt(float x, float y) -> int {   // a page, -1 = none
	if (x < At().sideX || y < At().sideY) return -1;
	const int c = static_cast<int>(x - At().sideX) / SidePX, r = static_cast<int>(y - At().sideY) / SidePY, n = SideTop * At().sideCols + r * At().sideCols + c;
	const auto pages = SidePages();
	return c < At().sideCols && r < At().sideN / At().sideCols && n < static_cast<int>(pages.size()) ? pages[static_cast<std::size_t>(n)] : -1;
}

// ---- drawing --------------------------------------------------------------------------------------------------------------------------------------------

// The game's own tooltip text (kept with the item) in coloured pieces. The game writes it from the bottom line up; a colour holds on until the
// next code. A TextBox has one colour, so every colour has its own row of text boxes (mod.js TIP).
struct Piece { int colour; std::string text; };
using Line = std::vector<Piece>;
auto TipColour(char code) -> int {
	switch (code) {
	case '1': return 1;                       // red
	case '2': case ':': return 2;             // green (set)
	case '3': return 3;                       // blue
	case '4': case '7': return 4;             // gold (unique, runeword)
	case '5': return 5;                       // grey
	case '8': case 'J': case 'L': return 6;   // orange (crafted, runes)
	case '9': return 7;                       // yellow (rare)
	case ';': return 8;                       // purple
	default:  return 0;
	}
}
auto TipLines(const std::string& tip) -> std::vector<Line> {
	std::vector<Line> out;
	Line              line;
	std::string       text;
	int               colour = 0;
	const auto        cut    = [&] {
		if (!text.empty()) line.push_back({colour, text});
		text.clear();
	};
	for (std::size_t i = 0; i <= tip.size(); ++i) {
		if (i == tip.size() || tip[i] == '\n') {
			cut();
			while (!line.empty()) {   // no spaces at the ends: the line stands in the middle
				auto& last = line.back().text;
				while (!last.empty() && last.back() == ' ') last.pop_back();
				if (!last.empty()) break;
				line.pop_back();
			}
			if (!line.empty() || !out.empty()) out.push_back(line);   // the game's empty lines inside stay
			line.clear();
			continue;
		}
		const std::size_t code = tip.compare(i, 3, "\xEE\x81\xBE") == 0 || tip.compare(i, 3, "\xC3\xBF" "c") == 0 ? 3 : 0;
		if (code != 0 && i + code < tip.size()) {
			cut();
			colour = TipColour(tip[i + code]);
			i += code;
		} else if (tip[i] != '\r') text += tip[i];
	}
	while (!out.empty() && out.back().empty()) out.pop_back();
	std::reverse(out.begin(), out.end());
	return out;
}
auto TipPlain(const std::string& tip) -> std::string {
	std::string out;
	for (const auto& line : TipLines(tip)) {
		for (const auto& piece : line) out += piece.text;
		out += ' ';
	}
	return out;
}

std::array<int, TipColours> TipUsed {};

// what the character of now has, for the lines "Required Strength" and so on (UI thread)
auto Needs() -> std::array<VaultTip::Rule, 3> {
	std::array<VaultTip::Rule, 3> rules;
	if (Texts == nullptr) return rules;
	constexpr std::array<std::pair<const char*, std::uint32_t>, 3> lines {{{"d2r:ItemStats1e", 0}, {"d2r:ItemStats1f", 2}, {"d2r:ItemStats1p", 12}}};   // strength, dexterity, level: rows of itemstatcost.txt
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	const bool       there  = Sv.units != nullptr && Sv.stats != nullptr && Sv.units->getLocalPlayer(Ctx, &player) == D2RL::Units::Result::Success;
	for (std::size_t i = 0; i < lines.size(); ++i) {
		char         text[256] {};
		std::int32_t has = 0;
		if (Texts->getStringByKey(Ctx, lines[i].first, text, sizeof(text), nullptr) == D2RL::Localization::Result::Success) rules[i].pattern = text;
		rules[i].known = there && Sv.stats->readStat(Ctx, player, lines[i].second, 0, D2RL::Stats::ValueKind::Effective, &has) == D2RL::Stats::Result::Success;
		rules[i].have  = has;
	}
	return rules;
}

void Frame(const std::string& name, int x, int y, int width, int height, int thick) {   // four thin bars
	Place(name + "0", x, y, width, thick);
	Place(name + "1", x, y + height - thick, width, thick);
	Place(name + "2", x, y + thick, thick, height - 2 * thick);
	Place(name + "3", x + width - thick, y + thick, thick, height - 2 * thick);
}

void DrawAskHover() {
	const AskPart over = AskAt(MouseX, MouseY);
	Show("SkvAskB0h", over == AskPart::Lost);
	Show("SkvAskB1h", over == AskPart::Sold);
	Show("SkvAskAllH", over == AskPart::All);
}

void DrawAllHover() {
	const bool on = Within(MouseX, MouseY, At().allX, At().allY, AllW, AllH) && !AllOfThem().empty();
	Show("SkvAllH", on);
}
void DrawAll() {   // grey while there is nothing it can take
	const bool        any  = !AllOfThem().empty();
	const std::string text = Searching() ? "Take found" : "Take all out";
	Say("SkvAllT", any ? text : "");
	Say("SkvAllG", any ? "" : text);
	DrawAllHover();
}

void DrawAsk() {
	const Page* page = OpenPage();
	const bool  on   = Tab == TabAsk && page != nullptr;
	const Spot* spot = PickedSpot();
	if (spot != nullptr) Frame("SkvSel", GX + spot->x * Cell - 4, GY + spot->y * Cell - 4, spot->w * Cell + 6, spot->h * Cell + 6, 6);
	for (const char* part : {"SkvSel0", "SkvSel1", "SkvSel2", "SkvSel3"}) Show(part, spot != nullptr);
	for (const char* part : {"SkvAskBg", "SkvAskE0", "SkvAskE1", "SkvAskE2", "SkvAskE3", "SkvAskB0o", "SkvAskB0i", "SkvAskB0l", "SkvAskB0f", "SkvAskB1o", "SkvAskB1i", "SkvAskB1l", "SkvAskB1f"}) Show(part, on);
	const bool        all = on && !ForAll.empty();
	const std::string n   = std::to_string(ForAll.size());
	// asked for another reason than a game without this bundle (he was a guest in another game, a time that can not be read, a look that failed): do not say what is not known
	const bool without = on && std::all_of(All.begin(), All.end(), [](const Entry& e) { return e.state != State::Waiting || e.ask.why == Why::Played; });
	const bool equip = on && std::all_of(All.begin(), All.end(), [](const Entry& e) { return e.state != State::Waiting || e.ask.why == Why::Equip; });   // put in by the Armory
	const bool inside = equip && std::any_of(All.begin(), All.end(), [](const Entry& e) { return e.state == State::Waiting && e.item.facts.filled > 0; });   // an older save can have it in parts
	const std::string press = PadSign();
	Say("SkvAskTitle", !on ? "" : all ? "One answer for all " + n : without ? "You played without the Safeguards Bundle" : "The vault is not sure about these");
	Say("SkvAskL0", !on || InBox ? "" : all ? "It counts for every item on all pages of Not sure." : inside ? "Not on you, your corpse or another character? Then you lost it." : equip ? "Equip put them into the vault. The save after that is not sure." : "You had these before. The vault can not know why they are gone.");
	Say("SkvAskL1", !on || InBox ? "" : all ? "What the vault forgets can not come back." : inside ? "Its runes or gems and its base are with you? Then you did not lose it." : equip ? "Not on you, your corpse or another character? Then you lost it." : press.empty() ? "Click an item, then say what happened to it." : "Press " + press + " on an item, then say what happened to it.");
	Say("SkvAskB0t", !on ? "" : all ? "I lost them all" : "I lost it");
	Say("SkvAskB1t", !on ? "" : all ? "I sold or used them all" : "I sold or used it");
	Say("SkvAskB0s", !on ? "" : all ? "they go into the vault, take them out there" : "it goes into the vault, take it out there");
	Say("SkvAskB1s", !on ? "" : all ? "the vault forgets them" : "the vault forgets it");
	Say("SkvAskAll", !on ? "" : all ? "Back, one by one" : "Answer for all of them at once...");
	if (on) {
		const int top = AskY(*page);
		Place("SkvAskBg", AskX, top, AskW, AskH);
		Frame("SkvAskE", AskX, top, AskW, AskH, 4);
		Place("SkvAskTitle", AskX, top + 20, AskW, 62);
		Place("SkvAskL0", AskX, top + 97, AskW, 51);
		Place("SkvAskL1", AskX, top + 148, AskW, 51);
		for (int b = 0; b < 2; ++b) {
			const std::string name = "SkvAskB" + std::to_string(b);
			const int         x    = AskX + AskBX + b * AskBStep, y = top + AskBY;
			Place(name + "o", x, y, AskBW, AskBH);
			for (const auto& [part, in] : {std::pair {"i", 4}, {"l", 8}, {"f", 10}, {"h", 4}}) Place(name + part, x + in, y + in, AskBW - 2 * in, AskBH - 2 * in);
			Place(name + "t", x, y, AskBW, AskBH);
			Place(name + "s", x, y + 97, AskBW, 42);
		}
		Place("SkvAskAll", AskX + AskAllX, top + AskAllY, AskAllW, AskAllH);
		Place("SkvAskAllH", AskX + AskAllX + 90, top + AskAllY + 60, AskAllW - 180, 2);
	}
	DrawAskHover();
}

void DrawTip() {
	DrawAskHover();
	DrawAllHover();
	const Spot*                 spot = SpotAt(MouseX, MouseY);
	std::array<int, TipColours> used {};
	if (spot != nullptr) {
		const int left = GX + spot->x * Cell, top = GY + spot->y * Cell, right = left + spot->w * Cell, bottom = top + spot->h * Cell;
		Place("SkvHov", left, top, spot->w * Cell - 2, spot->h * Cell - 2);
		const auto& item  = All[spot->entry].item;
		auto        lines = TipLines(item.tip);
		if (lines.empty()) {   // not known: the name, the base and the sockets
			constexpr std::array<int, 7> colours {0, 5, 3, 7, 2, 4, 6};   // ColourOf -> ours
			const auto        words = WordsOf(item);
			const std::string base  = words.base + (item.facts.sockets > 0 ? (words.base.empty() ? "" : ", ") + std::to_string(item.facts.sockets) + (item.facts.sockets == 1 ? " socket" : " sockets") + (item.facts.filled > 0 ? " (" + std::to_string(item.facts.filled) + " filled)" : "") : "");
			lines.push_back({{colours[static_cast<std::size_t>(ColourOf(item.facts))], words.name}});
			if (!base.empty()) lines.push_back({{0, base}});
		}
		const auto needs = Needs();
		for (auto& line : lines) if (line.size() == 1 && line[0].colour <= 1) if (const int colour = VaultTip::Colour(line[0].text, needs); colour >= 0) line[0].colour = colour;
		const std::size_t most = static_cast<std::size_t>((At().tipBottom - TipTop - 2 * TipPad - TipGap) / TipLine - 2);
		if (lines.size() > most) {
			lines.resize(most - 1);
			lines.push_back({{5, "..."}});
		}
		const std::size_t own = lines.size();
		const bool ask = All[spot->entry].state == State::Waiting;
		if (item.facts.code == GoldCode) lines.push_back({{5, "Missing from the gold of " + item.who}});
		else lines.push_back({{5, "Was in: " + PlaceText(item.facts) + (item.facts.container == static_cast<std::uint32_t>(Itm::ItemContainer::SharedStash) && item.facts.merc == 0 ? "" : ", " + item.who)}});
		if (ask && All[spot->entry].ask.why == Why::Equip) lines.push_back({{5, "Equip put it into the vault. Look on your corpse too"}});
		if (ask && All[spot->entry].ask.why == Why::Equip && item.facts.filled > 0) lines.push_back({{5, "Its runes or gems and its base are with you? Not lost"}});
		if (const Entry& one = All[spot->entry]; one.state == State::Coming) {
			lines.push_back({{0, "It is safe here. You can take it out"}});
			lines.push_back({{0, one.to == Who() ? std::string("after you left the game and came back") : "after " + one.to + " left the game and came back"}});
		} else if (const std::string press = PadSign(); press.empty()) lines.push_back({{5, ask ? "Click it, then say what happened to it" : "Left click to take it into your inventory"}});
		else lines.push_back({{5, "Press " + press + (ask ? ", then say what happened to it" : " to take it into your inventory")}});
		const auto wide = [](const Line& line) {
			int sum = 0;
			for (const auto& piece : line) sum += Wide(piece.text, ExocetW, TipSize, TipSpace);
			return sum;
		};
		int width = 340;
		for (const auto& line : lines) width = (std::max)(width, wide(line));
		width += 2 * TipPad;
		const int height = static_cast<int>(lines.size()) * TipLine + 2 * TipPad + TipGap;
		// under the item, over it, or beside it: never on it, and not on the box of "Not sure" when there is room beside that
		int from = TipTop, to = At().tipBottom;
		if (const Page* page = OpenPage(); Tab == TabAsk && page != nullptr) {
			if (page->low && height <= At().tipBottom - (AskYHigh + AskH + 6)) from = AskYHigh + AskH + 6;
			if (!page->low && height <= AskYLow - 6 - TipTop) to = AskYLow - 6;
		}
		int x = left + (right - left) / 2 - width / 2, y = bottom + 6;
		if (y + height > to) y = top - 6 - height;
		if (y < from) {
			y = std::clamp((top + bottom - height) / 2, from, to - height);
			x = right + 6 + width <= At().tipRight ? right + 6 : left - 6 - width;
		}
		x = std::clamp(x, At().tipLeft, (std::max)(At().tipLeft, At().tipRight - width));
		Place("SkvTipBg", x, y, width, height);
		int down = y + TipPad;
		for (std::size_t i = 0; i < lines.size(); ++i, down += TipLine) {
			if (i == own) {
				Place("SkvTipCut", x, down + TipGap / 2 - 1, width, 2);
				down += TipGap;
			}
			int at = x + (width - wide(lines[i])) / 2;
			for (const auto& piece : lines[i]) {
				const auto c = static_cast<std::size_t>(piece.colour);
				if (used[c] >= TipPool[c]) continue;
				const std::string name = "SkvTip" + std::to_string(piece.colour) + "_" + std::to_string(used[c]++);
				const int         w    = Wide(piece.text, ExocetW, TipSize, TipSpace);
				Say(name, piece.text);
				if (lines[i].size() == 1) Place(name, x, down, width, TipLine);   // the text box puts it in the middle itself
				else Place(name, at, down, w, TipLine);
				at += w;
			}
		}
	}
	Show("SkvHov", spot != nullptr);
	Show("SkvTipBg", spot != nullptr);
	Show("SkvTipCut", spot != nullptr);
	for (std::size_t c = 0; c < TipUsed.size(); ++c) {
		for (int i = used[c]; i < TipUsed[c]; ++i) Show("SkvTip" + std::to_string(c) + "_" + std::to_string(i), false);
		TipUsed[c] = used[c];
	}
	const int over = SideAt(MouseX, MouseY);
	if (over >= 0) {
		const auto pages = SidePages();
		const int  n     = static_cast<int>(std::find(pages.begin(), pages.end(), over) - pages.begin()) - SideTop * At().sideCols;
		Place("SkvCHov", At().sideX + n % At().sideCols * SidePX + 6, At().sideY + n / At().sideCols * SidePY + 6, 138, 119);
	}
	Show("SkvCHov", over >= 0);
}

// ---- the row at the bottom: Vault, stash, Armory (vault_row.cpp); not with a controller ----
SkWindowRow::Start From {};   // where the player opened this window

void Icon(const std::string& name, bool on, int slot, const char* tip) {
	if (!on) {
		if (const auto it = Known.find(name); it == Known.end() || it->second.shown < 1) return;
		Place(name, Far, 0, SkWindowRow::Size, SkWindowRow::Size);
		Show(name, false);
		return;
	}
	Widget* w = Get(name);
	if (w == nullptr) return;
	if (w->shown != 1) {   // the layout parser drops click targets it does not know, so the click is bound here
		(void)widgets->setWidgetEnabled(Ctx, w->handle, true);
		(void)widgets->setWidgetEventMessage(Ctx, w->handle, D2RL::Widgets::EventKind::Click, "SkorbisVault", name.c_str());
	}
	if (w->text != tip) {
		(void)widgets->setTooltipText(Ctx, w->handle, tip);
		w->text = tip;
	}
	Place(name, SkWindowRow::X[slot - 1], SkWindowRow::Y, SkWindowRow::Size, SkWindowRow::Size);
	Show(name, true);
}
void DrawRow() {
	const auto at   = VaultButtonPlaces();
	const bool back = RowStill(From) && RowChest(From);
	Icon("SkvRowV", true, at.vault, back ? "Back to your stash" : "Close");
	Icon("SkvRowC", back || RowChest(From), at.chest, "Stash");
	Icon("SkvRowA", RowArmory(), at.armory, "Armory");
}

void Draw() {
	if (!OnPad.load()) DrawRow();
	if (Seen != Generation()) Build();
	Search();
	const Page* page = OpenPage();
	const bool five = TabCount() == Tabs;
	for (int t = 0; t < Tabs; ++t) {   // two sets of tabs: four wide ones, five narrow ones
		const std::string n = std::to_string(t);
		if (t < TabAsk) {
			Show("SkvTab" + n, !five);
			Show("SkvTabOn" + n, !five && t == Tab);
			Show("SkvTabTOn" + n, !five && t == Tab);
			Show("SkvTabT" + n, !five && t != Tab);
		}
		const std::string text = std::string(TabNames[t]) + (t == TabAsk ? " (" + std::to_string(Asked) + ")" : "");
		if (five) for (const char* part : {"SkvFive", "SkvFiveOn", "SkvFiveT", "SkvFiveTOn"}) Place(part + n, TabX + t * TabWidth(), TabY, TabWidth(), TabH);
		Show("SkvFive" + n, five);
		Show("SkvFiveOn" + n, five && t == Tab);
		Say("SkvFiveTOn" + n, five && t == Tab ? text : "");
		Say("SkvFiveT" + n, five && t != Tab ? text : "");
	}
	DrawAll();
	int cell = 0, count = 0;
	if (page != nullptr) for (const auto& s : page->spots) {
		if (cell >= Cells) break;
		const auto&       f    = All[s.entry].item.facts;
		const std::string n    = std::to_string(cell);
		const int         x = GX + s.x * Cell, y = GY + s.y * Cell, w = s.w * Cell - 2, h = s.h * Cell - 2;
		const std::string file = PictureOf(All[s.entry].item);
		Place("SkvT" + n, x, y, w, h);
		Show("SkvT" + n, true);
		if (!file.empty()) Picture("SkvP" + n, file, x, y, w, h);
		else Show("SkvP" + n, false);
		if ((f.quantity > 1 || file.empty()) && count < 48) {
			const std::string q = "SkvQ" + std::to_string(count++);
			Place(q, x, y + h - 40, w - 6, 36);
			Say(q, file.empty() ? Fit(WordsOf(All[s.entry].item).name, w - 8, 21) : std::to_string(f.quantity));
		}
		Place("SkvD" + n, x, y, w, h);
		Show("SkvD" + n, !Hit[s.entry]);
		++cell;
	}
	for (int i = cell; i < Cells; ++i) for (const char* part : {"SkvT", "SkvP", "SkvD"}) Show(part + std::to_string(i), false);
	for (int i = count; i < 48; ++i) Show("SkvQ" + std::to_string(i), false);

	const bool none = All.empty();
	const bool here = page == nullptr || (page->spots.empty() && page->gold == 0);
	Say("SkvEmpty", none ? "The vault is empty" : here ? std::string("Nothing in ") + TabNames[Tab] : page->spots.empty() ? "Only gold on this page" : "");
	Say("SkvEmpty2", none ? "Items the game can not keep, for example after you removed a mod," : "");
	Say("SkvEmpty3", none ? "come here by themselves. You can take them out again at any time." : "");

	std::vector<int> mine;
	for (std::size_t p = 0; p < Pages.size(); ++p) if (Pages[p].tab == Tab) mine.push_back(static_cast<int>(p));
	const auto at = std::find(mine.begin(), mine.end(), Open[static_cast<std::size_t>(Tab)]);
	Say("SkvPage", page == nullptr ? std::string("-") : Fit(page->name, 360 - (SkLargeFont::Room(150) - 150), 26) + "  -  " + std::to_string(at - mine.begin() + 1) + " / " + std::to_string(mine.size()));
	std::uint64_t gold = 0;
	for (const auto& one : Pages) gold += one.gold;
	const std::uint64_t shown = page != nullptr && page->gold > 0 ? page->gold : gold;
	Say("SkvGold", Number(shown));
	const std::string press = PadSign();
	if (OnPad.load()) Say("SkvPadHint", std::string("\xEE\x80\x93 ") + (Tab == TabAsk ? "Choose" : "Take Out") + "     \xEE\x80\x8B\xEE\x80\x8C Tab     \xEE\x80\x8D\xEE\x80\x8E Page     \xEE\x80\x94 Close Menu");
	Say("SkvGoldHint", shown == 0 ? "" : press.empty() ? "click: all that fits" : press + " all that fits");

	const bool typing = Typing.load();
	Say("SkvBoxG", Query.empty() && !typing ? "Search vault..." : "");
	std::string typed = Query;
	while (Wide(typed, ExocetW, 26, 2) > 380 && !typed.empty()) typed.erase(0, 1);
	Say("SkvBoxT", typing ? typed + "|" : typed);
	Show("SkvBoxX", !Query.empty());

	const auto pages = SidePages();
	SideTop = std::clamp(SideTop, 0, (std::max)(0, (static_cast<int>(pages.size()) + At().sideCols - 1) / At().sideCols - At().sideN / At().sideCols));
	bool framed = false;
	for (int i = 0; i < At().sideN; ++i) {
		const int         n    = SideTop * At().sideCols + i;
		const bool        used = n < static_cast<int>(pages.size());
		const std::string num  = std::to_string(i);
		if (!used) {
			Show("SkvCN" + num, false);
			Show("SkvCC" + num, false);
			continue;
		}
		const Page& one   = Pages[static_cast<std::size_t>(pages[static_cast<std::size_t>(n)])];
		const int   items = Searching() ? one.hits : static_cast<int>(one.spots.size());
		const std::string more = one.number > 1 ? " " + std::to_string(one.number) : "";
		Say("SkvCN" + num, Fit(one.side.who, 124 - Wide(more, ExocetW, 16, 2), 16) + more);   // 124 = about 140 on the screen: small letters come out wider than the table
		// a search shows pages of all tabs: say which one of the same name it is
		const std::string kind = !one.side.kind.empty() || !Searching() ? one.side.kind : one.tab == TabAsk ? "not sure" : one.tab == 2 ? "merc" : one.tab == 0 && one.side.who.find(' ') == std::string::npos ? "stash" : "";
		Say("SkvCC" + num, items == 0 && one.gold > 0 ? "gold" : !kind.empty() ? kind + ": " + std::to_string(items) : std::to_string(items) + (items == 1 ? " item" : " items"));
		if (pages[static_cast<std::size_t>(n)] == Open[static_cast<std::size_t>(Tab)]) {
			Place("SkvCur", At().sideX + i % At().sideCols * SidePX, At().sideY + i / At().sideCols * SidePY, SideCW, SideCH);
			framed = true;
		}
	}
	Show("SkvCur", framed);

	const bool say = !Message.empty() && Clock::now() < MessageUntil;
	InBox          = say && Tab == TabAsk && page != nullptr;
	DrawAsk();
	std::string first = say ? Message : std::string(), second;
	if (InBox) {   // on the page "Not sure" it takes the place of the two lines in the box and hides no item (1090 by the table = about 1395 of the box's 1455 on the screen)
		if (Wide(first, FormalW, 26, 0) > 1090) if (const auto cut = first.rfind(' ', first.size() / 2 + 8); cut != std::string::npos) {
			second = first.substr(cut + 1);
			first.resize(cut);
		}
		Place("SkvMsg", AskX, AskY(*page) + (second.empty() ? 117 : 90), AskW, 64);
		if (!second.empty()) Place("SkvMsg2", AskX, AskY(*page) + 141, AskW, 64);
	} else if (say) {   // two rows when one is not enough (1175 by the table = about 1500 of 1568 on the screen)
		if (Wide(first, FormalW, 26, 0) > 1175) if (const auto cut = first.rfind(' ', first.size() / 2 + 8); cut != std::string::npos) {
			second = first.substr(cut + 1);
			first.resize(cut);
		}
		const int high = second.empty() ? 64 : 116, top = 1402 - high;
		Place("SkvMsgBg", GX, top, Cols * Cell, high);
		Place("SkvMsg", GX, top, Cols * Cell, 64);
		if (!second.empty()) Place("SkvMsg2", GX, top + 52, Cols * Cell, 64);
	}
	if (!say) Message.clear();
	Say("SkvMsg", first);
	Say("SkvMsg2", second);
	Show("SkvMsgBg", say && !InBox);
	DrawTip();
}

void Tell(const std::string& text) {
	Message      = text;
	MessageUntil = Clock::now() + std::chrono::seconds(4);
}

// ---- mouse and keys: window thread -> UI thread -----------------------------------------------------------------------------------------------------------

struct Ev { int kind; float x, y; int arg; };   // 0 press, 1 move, 2 wheel, 3 character, 4 backspace, 5 end of typing, 6 escape while typing, 7 a controller button (VaultPad::Act)
std::mutex                EvLock;
std::vector<Ev>           Events;
std::atomic_bool          EvQueued {false}, PollQueued {false};
std::mutex                AreaLock;
D2RL::Widgets::ScreenRect Area {};

void __cdecl HandleEvents(const D2RL::PluginContext*, void*) noexcept;
void PadDo(VaultPad::Act act);
void Queue(int kind, float x, float y, int arg) {
	{
		std::lock_guard<std::mutex> guard(EvLock);
		if (kind == 1 && !Events.empty() && Events.back().kind == 1) Events.back() = {kind, x, y, arg};
		else Events.push_back({kind, x, y, arg});
	}
	if (!EvQueued.exchange(true) && threads->runOnUiThread(Ctx, HandleEvents, nullptr) != D2RL::Threads::Result::Success) EvQueued.store(false);
}

auto In(float x, float y, int left, int top, int width, int height) -> bool { return x >= left && x < left + width && y >= top && y < top + height; }
// 1 grid, 2 tabs, 3 arrow back, 4 arrow on, 5 gold, 6 search box, 7 page grid, 8 take all out; 0 = not ours
auto PartAt(float x, float y) -> int {
	if (In(x, y, GX, GY, Cols * Cell, Rows * Cell)) return 1;
	if (In(x, y, TabX, TabY, TabsWide, TabH)) return 2;
	if (In(x, y, At().arrowL, At().pageY, 64, 64)) return 3;
	if (In(x, y, At().arrowR, At().pageY, 64, 64)) return 4;
	if (In(x, y, GoldX, At().goldY, GoldW, GoldH)) return 5;
	if (In(x, y, At().boxX, At().boxY, BoxW, BoxH)) return 6;
	if (In(x, y, At().sideX, At().sideY, At().sideCols * SidePX, At().sideN / At().sideCols * SidePY)) return 7;
	if (In(x, y, At().allX, At().allY, AllW, AllH)) return 8;
	return 0;
}

auto TextWanted() noexcept -> bool { return Active.load() && Typing.load(); }
auto OnInput(const SkInput& in) noexcept -> bool {
	if (!Active.load()) return false;
	if (Typing.load()) {
		if (in.kind == SkIn::Char) {
			if (in.arg >= 32 && in.arg < 127) Queue(3, 0, 0, in.arg);
			return true;
		}
#ifdef _WIN32
		if (in.kind == SkIn::KeyDown) {
			if (in.arg == VK_BACK) Queue(4, 0, 0, 0);
			else if (in.arg == VK_RETURN) Queue(5, 0, 0, 0);
			else if (in.arg == VK_ESCAPE) Queue(6, 0, 0, 0);
			return true;
		}
#endif
		if (in.kind == SkIn::KeyUp) return true;
		if (in.kind == SkIn::TextLost) {
			Queue(5, 0, 0, 0);
			return true;
		}
	}
	if (in.kind > SkIn::Wheel) return false;
	D2RL::Widgets::ScreenRect area;
	{
		std::lock_guard<std::mutex> guard(AreaLock);
		area = Area;
	}
	if (area.width <= 1) return false;
	const float scale = PanelW / area.width, x = (static_cast<float>(in.x) - area.x) * scale, y = (static_cast<float>(in.y) - area.y) * scale;
	const int   part  = PartAt(x, y);
	static bool swallowUp = false;
	switch (in.kind) {
	case SkIn::Move: Queue(1, x, y, 0); return false;
	case SkIn::Wheel:
		if (part != 1 && part != 7) return false;
		Queue(2, x, y, -in.arg);
		return true;
	case SkIn::LDown:
		if (in.own) return false;
		if (part == 0) {
			if (Typing.load()) Queue(5, 0, 0, 0);
			return false;
		}
		if (part == 6) Typing.store(true);   // at once, so the first key is not lost
		Queue(0, x, y, part);
		swallowUp = true;
		return true;
	case SkIn::LUp: {
		const bool swallow = swallowUp;
		swallowUp = false;
		return swallow;
	}
	default: return false;
	}
}

void Step(int by) {
	std::vector<int> mine;
	for (std::size_t p = 0; p < Pages.size(); ++p) if (Pages[p].tab == Tab) mine.push_back(static_cast<int>(p));
	if (mine.size() < 2) return;
	const auto at = std::find(mine.begin(), mine.end(), Open[static_cast<std::size_t>(Tab)]) - mine.begin();
	const auto n  = static_cast<std::ptrdiff_t>(mine.size());
	Open[static_cast<std::size_t>(Tab)] = mine[static_cast<std::size_t>(((at + by) % n + n) % n)];
}

// a click on the grid of "Not sure": an item is only picked, never taken out
void PressAsk(float x, float y) {
	const AskPart part = AskAt(x, y);
	switch (part) {
	case AskPart::Outside:
		if (const Spot* spot = SpotAt(x, y); spot != nullptr) {
			Picked = All[spot->entry].id;
			ForAll.clear();
		}
		break;
	case AskPart::Lost: case AskPart::Sold:
		if (!ForAll.empty()) Answered(ForAll, part == AskPart::Lost);
		else if (PickedSpot() != nullptr) Answered({Picked}, part == AskPart::Lost);
		else {
			Tell(OnPad.load() ? "Pick an item first, then say what happened to it." : "Click an item first, then say what happened to it.");
			break;
		}
		ForAll.clear();
		Picked = 0;   // a second click on the button must not answer for the next one
		break;
	case AskPart::All:
		if (!ForAll.empty()) ForAll.clear();
		else for (const auto& one : All) if (one.state == State::Waiting) ForAll.push_back(one.id);
		break;
	default: break;
	}
}

void Press(float x, float y, int part) {
	if (part != 6) Typing.store(false);
	if (part != 1) ForAll.clear();
	switch (part) {
	case 1:
		if (Tab == TabAsk) PressAsk(x, y);
		else if (const Spot* spot = SpotAt(x, y); spot != nullptr) TakeOut(All[spot->entry].id);
		else Tell("The vault is take out only: nothing can be put in.");
		break;
	case 2: Tab = std::clamp(static_cast<int>(x - TabX) / TabWidth(), 0, TabCount() - 1); SideTop = 0; break;
	case 3: Step(-1); break;
	case 4: Step(1); break;
	case 5: {
		const Page*   page = OpenPage();
		std::uint32_t id   = page != nullptr ? page->goldId : 0;
		if (id == 0) for (const auto& one : Pages) if (one.goldId != 0) { id = one.goldId; break; }
		if (id != 0) TakeOut(id);
		break;
	}
	case 8:
		if (auto list = AllOfThem(); !list.empty()) TakeAll(std::move(list));
		else Tell(Searching() ? "The search found nothing that can be taken out now." : "Nothing can be taken out now.");
		break;
	case 6: if (x >= At().boxX + BoxXx) { Query.clear(); Typing.store(false); } break;
	case 7:
		if (const int p = SideAt(x, y); p >= 0) {
			Tab = Pages[static_cast<std::size_t>(p)].tab;
			Open[static_cast<std::size_t>(Tab)] = p;
		}
		break;
	default: break;
	}
}

void __cdecl HandleEvents(const D2RL::PluginContext*, void*) noexcept {
	EvQueued.store(false);
	try {
		std::vector<Ev> now;
		{
			std::lock_guard<std::mutex> guard(EvLock);
			now.swap(Events);
		}
		if (!Active.load()) return;
		bool all = false;
		for (const auto& e : now) {
			all = all || e.kind != 1;
			switch (e.kind) {
			case 0: MouseX = e.x; MouseY = e.y; Press(e.x, e.y, e.arg); break;
			case 1: MouseX = e.x; MouseY = e.y; break;
			case 2: if (PartAt(e.x, e.y) == 7) SideTop += e.arg > 0 ? 1 : -1; else Step(e.arg > 0 ? 1 : -1); break;
			case 3: if (Query.size() < 40) Query.push_back(static_cast<char>(e.arg)); break;
			case 4: if (!Query.empty()) Query.pop_back(); break;
			case 5: Typing.store(false); break;
			case 6: Query.clear(); Typing.store(false); break;
			case 7: PadDo(static_cast<VaultPad::Act>(e.arg)); break;
			default: break;
			}
		}
		if (all) Draw();
		else DrawTip();
		SkTextSync();
	} catch (...) {
	}
}

auto __cdecl KeyFilter(const D2RL::PluginContext*, const D2RL::Input::KeyEvent*, void*) noexcept -> D2RL::Input::KeyEventResult {
	return TextWanted() ? D2RL::Input::KeyEventResult::Block : D2RL::Input::KeyEventResult::Continue;
}

// ---- with a controller: the pointer ----------------------------------------------------------------------------------------------------------------------------

std::atomic<float> StickX {0}, StickY {0};
std::mutex         PadLock;
VaultPad::Point    PadAt {};              // under PadLock; panel units

// UI thread: everything the D-pad can go to
auto PadTargets() -> std::vector<VaultPad::Point> {
	std::vector<VaultPad::Point> out;
	const auto add = [&](int x, int y, int w, int h) { out.push_back({static_cast<float>(x) + static_cast<float>(w) / 2, static_cast<float>(y) + static_cast<float>(h) / 2}); };
	add(At().allX, At().allY, AllW, AllH);
	for (int t = 0; t < TabCount(); ++t) add(TabX + t * TabWidth(), TabY, TabWidth(), TabH);
	if (const Page* page = OpenPage(); page != nullptr && Tab == TabAsk) {
		for (int b = 0; b < 2; ++b) add(AskX + AskBX + b * AskBStep, AskY(*page) + AskBY, AskBW, AskBH);
		add(AskX + AskAllX, AskY(*page) + AskAllY, AskAllW, AskAllH);
	}
	if (const Page* page = OpenPage(); page != nullptr) for (const auto& s : page->spots) add(GX + s.x * Cell, GY + s.y * Cell, s.w * Cell, s.h * Cell);
	add(At().arrowL, At().pageY, 64, 64);
	add(At().arrowR, At().pageY, 64, 64);
	add(GoldX, At().goldY, GoldW, GoldH);
	const int cells = (std::min)(static_cast<int>(SidePages().size()) - SideTop * At().sideCols, At().sideN);
	for (int i = 0; i < cells; ++i) add(At().sideX + i % At().sideCols * SidePX, At().sideY + i / At().sideCols * SidePY, SideCW, SideCH);
	return out;
}

// ---- the frame and the row, UI thread ----
SkPadRow::Row     Bar;
bool              BarOurs = false;        // the frame is there for our window
std::atomic_bool  RowOn {false};          // View leads back to the stash
std::atomic_bool  StashRow {false};       // the row over the stash is ours: the QoL Bundle has none
Clock::time_point OpenedAt {};
Clock::time_point LeftAt {};              // we left the frame for the stash that opens now
int               Keeps = 0;

void __cdecl Poll(const D2RL::PluginContext*, void*) noexcept;
auto StashThere() -> bool;
auto HoldsItem() -> bool;
auto ControllerNow() -> bool;
auto IsOpen(D2RL::Panels::RegistrationHandle panel) -> bool;
void Closed();
auto AnyOfTheGame() -> bool {   // a window of the game but the map
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.openStockPanels & ~(1ULL << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Automap))) != 0;
}
void BarDraw() {
	const bool     back  = RowStill(From) && RowChest(From);
	const unsigned there = SkPadRow::Bit(SkPadRow::Vault) | (back ? SkPadRow::Bit(SkPadRow::Stash) | (RowArmoryPad() ? SkPadRow::Bit(SkPadRow::Armory) : 0U) : 0U);
	BarOurs = true;
	RowOn.store(back);
	if (!Bar.Framed()) Bar.Frame(true);
	Bar.Draw(SkPadRow::Vault, there, SkPadRow::Right::Pages);
}
// The game takes its frame away a moment after its own windows have closed: looked at often in the first half second, so that nobody sees it go
void __cdecl BarKeep(const D2RL::PluginContext*, void*) noexcept {
	try {
		if (!IsOpen(PadPanel) || --Keeps < 0) return;
		if (!Bar.Framed()) BarDraw();
		(void)threads->runOnUiThreadAfter(Ctx, 15, BarKeep, nullptr);
	} catch (...) {
	}
}
void BarGone(bool frame) {   // frame = nobody else needs it
	RowOn.store(false);
	if (!std::exchange(BarOurs, false)) return;
	Bar.Hide();
	if (frame) Bar.Frame(false);
}
auto PadOpen() -> bool {   // From is known. It has the whole frame, so the game's windows go
	if (HoldsItem()) {
		Vault::Tell("Vault: put the item in your hand down first.");
		return false;
	}
	if (const auto r = Panels->openPanel(Ctx, PadPanel); r != D2RL::Panels::Result::Success) {
		Log("window: it does not open with a controller, result " + std::to_string(static_cast<unsigned>(r)) + ". Is the data mod installed?");
		return false;
	}
	if (D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceCloseStockPanelFieldEnd)) for (const auto one : {D2RL::Panels::StockPanel::Stash, D2RL::Panels::StockPanel::PlayerInventory}) (void)Panels->closeStockPanel(Ctx, one);
	LeftAt   = {};
	OpenedAt = Clock::now();
	StashRow.store(false);
	BarDraw();
	Keeps = 40;
	(void)threads->runOnUiThreadAfter(Ctx, 15, BarKeep, nullptr);
	return true;
}
void PadLeave(bool frame) {
	(void)Panels->closePanel(Ctx, PadPanel);
	if (!IsOpen(PadPanel)) Closed();
	BarGone(frame && !AnyOfTheGame());
}
void PadToStash() {
	const auto from = From;
	PadLeave(false);
	if (RowBack(from)) LeftAt = Clock::now(); else Bar.Frame(false);
}
void __cdecl PadFromStash(const D2RL::PluginContext*, void*) noexcept {   // View over the stash
	try {
		if (!StashRow.load() || !StashThere()) return;
		From = RowStart();
		if (PadOpen()) Poll(Ctx, nullptr);   // filled at once
	} catch (...) {
	}
}
void BarClosed() {   // our window is closed: ten times a second
	BarGone(!AnyOfTheGame());
	if (LeftAt != Clock::time_point {}) {   // the stash should be there by now, then the frame is the game's again
		if (AnyOfTheGame()) LeftAt = {};
		else if (Clock::now() - LeftAt > std::chrono::milliseconds(900)) {
			LeftAt = {};
			Bar.Frame(false);
			Log("window: the stash did not open again");
		}
	}
	if (const bool row = !RowArmoryPad() && RowWindowOn() && ControllerNow() && StashThere(); row) {
		Bar.Draw(SkPadRow::Stash, SkPadRow::Bit(SkPadRow::Stash) | SkPadRow::Bit(SkPadRow::Vault), SkPadRow::Right::Game);
		StashRow.store(true);
	} else if (StashRow.exchange(false)) Bar.Hide();
}

// UI thread. The search box needs a keyboard, so A does nothing on it.
void PadDo(VaultPad::Act act) {
	using VaultPad::Act;
	VaultPad::Point at;
	{
		std::lock_guard<std::mutex> guard(PadLock);
		at = PadAt;
	}
	switch (act) {
	case Act::Close: PadLeave(true); return;
	case Act::Window: PadToStash(); return;
	case Act::TabBack: Tab = (Tab + TabCount() - 1) % TabCount(); SideTop = 0; ForAll.clear(); break;
	case Act::TabOn: Tab = (Tab + 1) % TabCount(); SideTop = 0; ForAll.clear(); break;
	case Act::PageBack: Step(-1); break;
	case Act::PageOn: Step(1); break;
	case Act::Press: if (const int part = PartAt(at.x, at.y); part != 0 && part != 6) Press(at.x, at.y, part); break;
	case Act::Up: case Act::Down: case Act::Left: case Act::Right: {
		// more pages than the side shows: up on the first row and down on the last one scroll it
		if (const int row = (static_cast<int>(at.y) - At().sideY) / SidePY, rows = static_cast<int>(SidePages().size() + At().sideCols - 1) / At().sideCols; PartAt(at.x, at.y) == 7) {
			if (act == Act::Down && row == At().sideN / At().sideCols - 1 && SideTop + At().sideN / At().sideCols < rows) { ++SideTop; break; }
			if (act == Act::Up && row == 0 && SideTop > 0) { --SideTop; break; }
		}
		if (const Page* page = OpenPage(); page != nullptr && Tab == TabAsk) {
			const float top = static_cast<float>(AskY(*page));
			at = VaultPad::JumpedAsk(at, act, PadTargets(), {AskX + AskBX + AskBW / 2.0F, top + AskBY + AskBH / 2.0F}, {AskX + AskAllX + AskAllW / 2.0F, top + AskAllY + AskAllH / 2.0F}, static_cast<float>(At().sideX));
		} else at = VaultPad::Jumped(at, act, PadTargets());
		std::lock_guard<std::mutex> guard(PadLock);
		PadAt = at;
		break;
	}
	default: break;
	}
	MouseX = at.x;
	MouseY = at.y;
}

auto __cdecl OnPadInput(const D2RL::PluginContext*, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult {
	using namespace D2RL::Input;
	static_assert(static_cast<std::uint32_t>(ControllerButton::A) == 0x1000 && static_cast<std::uint32_t>(ControllerButton::B) == 0x2000 && static_cast<std::uint32_t>(ControllerButton::DPadRight) == 8
		&& static_cast<std::uint32_t>(ControllerButton::LeftBumper) == 0x100 && static_cast<std::uint32_t>(ControllerButton::RightTrigger) == 0x800 && static_cast<std::uint32_t>(ControllerButton::Start) == 0x10);
	if (event == nullptr || event->device != InputDevice::Controller) return InputEventResult::Native;
	static std::atomic_bool taken {false};   // View went down over the stash or here: its release is ours too
	if (event->kind != InputEventKind::Axis && event->code == VaultPad::View && event->kind != InputEventKind::Down && (event->kind == InputEventKind::Repeat ? taken.load() : taken.exchange(false))) return InputEventResult::Consume;
	if (!Active.load() || !OnPad.load()) {
		StickX.store(0);
		StickY.store(0);
		if (event->kind != InputEventKind::Down || event->code != VaultPad::View || (event->remap != 0 && event->remap != event->code) || !StashRow.load()) return InputEventResult::Native;
		taken.store(true);
		(void)threads->runOnUiThread(Ctx, PadFromStash, nullptr);
		return InputEventResult::Consume;
	}
	if (event->kind == InputEventKind::Axis) {
		if (event->code == static_cast<std::uint32_t>(ControllerAxis::LeftStick)) {
			StickX.store(event->axisX);
			StickY.store(event->axisY);
		}
		return InputEventResult::Consume;
	}
	const auto act = VaultPad::ActOf(event->code, RowOn.load());
	if (act == VaultPad::Act::Game) return InputEventResult::Native;
	if (act == VaultPad::Act::Window && event->kind == InputEventKind::Down) taken.store(true);
	if (event->kind == InputEventKind::Down && act != VaultPad::Act::Swallow) Queue(7, 0, 0, static_cast<int>(act));
	return InputEventResult::Consume;
}

// overlay thread, every frame: the stick moves the pointer, and the pointer itself
void PadFrame(const D2RL::Overlay::Frame& frame) {
	if (!Active.load() || !OnPad.load()) return;
	D2RL::Widgets::ScreenRect area;
	{
		std::lock_guard<std::mutex> guard(AreaLock);
		area = Area;
	}
	if (area.width <= 1) return;
	VaultPad::Point before, now;
	{
		std::lock_guard<std::mutex> guard(PadLock);
		before = PadAt;
		now    = PadAt = VaultPad::Moved(PadAt, StickX.load(), StickY.load(), frame.deltaTimeSeconds, {0, 0, static_cast<float>(At().sideX + At().sideCols * SidePX), 1713});
	}
	if (now.x != before.x || now.y != before.y) Queue(1, now.x, now.y, 0);
	const float scale = area.width / PanelW, x = area.x + now.x * scale, y = area.y + now.y * scale;
	const auto  bar   = [&](float left, float top, float right, float bottom, D2RL::Overlay::Color color) {
		const D2RL::Overlay::FilledRectangleRequest box {D2RL::Overlay::FilledRectangleRequestSize, 0, frame.canvas, {x + left * scale, y + top * scale, x + right * scale, y + bottom * scale}, color, 0.0F, 0};
		(void)Overlay->drawFilledRectangle(Ctx, &box);
	};
	const D2RL::Overlay::Color black {0, 0, 0, 0.9F}, gold {0.95F, 0.82F, 0.45F, 1};   // a cross with a gap in the middle
	for (const auto& [l, t, r, b] : {std::array<float, 4> {-30, -3, -8, 3}, {8, -3, 30, 3}, {-3, -30, 3, -8}, {-3, 8, 3, 30}}) {
		bar(l - 3, t - 3, r + 3, b + 3, black);
		bar(l, t, r, b, gold);
	}
}

auto ControllerNow() -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return PadPanel != D2RL::Panels::InvalidHandle && Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.flags & D2RL::Panels::UiControllerInput) != 0;
}

// during the load; what fails here leaves the window for mouse and keyboard as it is
void PadInit() {
	D2RL::Panels::PanelRegistration own {};
	own.structSize = D2RL::Panels::PanelRegistrationSize;
	own.flags      = D2RL::Panels::PanelFlags::CloseOnEscape;
	own.localId    = "VaultPad";
	D2RL::Input::InputListenerRegistration pad {};
	pad.structSize = D2RL::Input::InputListenerRegistrationSize;
	pad.priority   = 60;
	pad.stage      = D2RL::Input::InputStage::First;
	pad.devices    = static_cast<std::uint32_t>(D2RL::Input::InputDeviceMask::Controller);
	pad.events     = static_cast<std::uint32_t>(D2RL::Input::InputEventMask::ControllerButton) | static_cast<std::uint32_t>(D2RL::Input::InputEventMask::ControllerAxis);
	pad.callback   = OnPadInput;
	D2RL::Input::ListenerHandle handle = D2RL::Input::InvalidListenerHandle;
	if (!D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceUnregisterNpcMenuEntryFieldEnd) || !D2RL::HasInputServiceField(Input, D2RL::InputServiceRegisterInputListenerFieldEnd)
		|| Panels->registerPanel(Ctx, &own, &PadPanel) != D2RL::Panels::Result::Success) {
		PadPanel = D2RL::Panels::InvalidHandle;
		return;
	}
	if (Input->registerInputListener(Ctx, &pad, &handle) == D2RL::Input::Result::Success) return;
	(void)Panels->unregisterPanel(Ctx, PadPanel);
	PadPanel = D2RL::Panels::InvalidHandle;
	Log("window: the loader took no controller listener, mouse and keyboard only");
}

// ---- open, closed: UI thread, about ten times a second --------------------------------------------------------------------------------------------------------

auto IsOpen(D2RL::Panels::RegistrationHandle panel) -> bool {
	D2RL::Panels::PanelInfo info {};
	info.structSize = D2RL::Panels::PanelInfoSize;
	return panel != D2RL::Panels::InvalidHandle && Panels->getPanelInfo(Ctx, panel, &info) == D2RL::Panels::Result::Success && info.presentationState == D2RL::Panels::PresentationState::Open;
}
auto IsOpen() -> bool { return IsOpen(Panel) || IsOpen(PadPanel); }

void Closed() {
	if (!Active.exchange(false)) return;
	TakeNoMore();
	Typing.store(false);
	SkTextSync();
	Query.clear();
	Forget();
}

void __cdecl Poll(const D2RL::PluginContext*, void*) noexcept {
	PollQueued.store(false);
	VaultButtonWatch();
	try {
		static std::string answer;
		const bool         open = IsOpen();
		if (!open) {
			Closed();
			BarClosed();
			return;
		}
		if (IsOpen(PadPanel)) {   // the game changed to mouse and keyboard: this window is not made for them, and the frame is gone with the controller
			static Clock::time_point since {};
			if (ControllerNow()) since = {};
			else if (since == Clock::time_point {}) since = Clock::now();
			else if (Clock::now() - since > std::chrono::milliseconds(300)) {
				since = {};
				Log("window: closed, the game changed to mouse and keyboard");
				PadLeave(true);
				return;
			}
			if (AnyOfTheGame() && Clock::now() - OpenedAt > std::chrono::milliseconds(500)) {   // a key opened one of the game's windows: the frame is the game's now
				Log("window: closed, the game opened a window of its own");
				PadLeave(false);
				return;
			}
			BarDraw();
		}
		if (!Active.load()) {   // just opened
			Forget();
			OnPad.store(!IsOpen(Panel));
			if (widgets->findPanel(Ctx, OnPad.load() ? PadName : PanelName, &Root) != D2RL::Widgets::Result::Success) return;
			if (!Watching) {
				Watching = InputOk && SkInputAdd(OnInput, TextWanted);
				if (!Watching) Log("window: no mouse, take items out with skvault take <number>");
			}
			AllAway();
			Message.clear();
			answer  = LastAnswer();
			MouseX = MouseY = -1;
			if (OnPad.load()) {   // the pointer begins on the first tab
				std::lock_guard<std::mutex> guard(PadLock);
				PadAt = {static_cast<float>(TabX + TabsWide / Tabs / 2), static_cast<float>(TabY + TabH / 2)};
			}
			Tab    = 0;
			Picked = 0;
			ForAll.clear();
			Build();
			for (int t = 0; t < Tabs && OpenPage() == nullptr; ++t) if (Open[static_cast<std::size_t>(t)] >= 0) Tab = t;   // the first tab with something in it
			SkLargeFont::Refresh(Ctx, Overlay);
			if (const Page* page = OpenPage(); OnPad.load() && page != nullptr && !page->spots.empty()) {   // with something in it on the first piece
				const auto& s = page->spots.front();
				std::lock_guard<std::mutex> guard(PadLock);
				MouseX = PadAt.x = static_cast<float>(GX + s.x * Cell) + static_cast<float>(s.w * Cell) / 2;
				MouseY = PadAt.y = static_cast<float>(GY + s.y * Cell) + static_cast<float>(s.h * Cell) / 2;
			}
			Active.store(true);
		}
		if (const Widget* bg = Get("SkvBg"); bg != nullptr) {
			D2RL::Widgets::ScreenRect rect {};
			if (widgets->getWidgetScreenRect(Ctx, bg->handle, &rect) == D2RL::Widgets::Result::Success) {
				std::lock_guard<std::mutex> guard(AreaLock);
				Area = rect;
			}
		}
		TakeNext();
		if (auto now = LastAnswer(); now != answer) {
			answer = now;
			if (!answer.empty()) Tell(answer);
		}
		Draw();
		SkTextSync();
	} catch (...) {
	}
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept {
	try {
		if (frame != nullptr) PadFrame(*frame);
	} catch (...) {
	}
	static auto last = Clock::now(), guest = last;
	const auto  now  = Clock::now();
	if (now - guest > std::chrono::seconds(5)) {   // the vault itself does nothing for a guest
		guest = now;
		(void)threads->runOnUiThread(context, [](const D2RL::PluginContext*, void*) noexcept { GuestLook(); }, nullptr);
	}
	if (now - last < std::chrono::milliseconds(100) || (Vault::Mode().empty() && !Active.load()) || PollQueued.exchange(true)) return;
	last = now;
	if (threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) PollQueued.store(false);
}

void __cdecl Toggle(const D2RL::PluginContext*, void*) noexcept {
	try {
		if (Panel == D2RL::Panels::InvalidHandle) return;
		if (Typing.load()) return;
		if (!IsOpen() && !Running()) {
			Vault::Tell("Vault: it opens only in your own game, a moment after its start.");
			return;
		}
		if (!IsOpen()) From = RowStart();   // the window takes the place of the stash, or of the Armory
		if (IsOpen(PadPanel)) { PadLeave(true); return; }
		if (!IsOpen(Panel) && ControllerNow()) { (void)PadOpen(); return; }
		if (const auto r = Panels->togglePanel(Ctx, Panel); r != D2RL::Panels::Result::Success) Log("window: it does not open, result " + std::to_string(static_cast<unsigned>(r)) + ". Is the data mod installed?");
	} catch (...) {
	}
}

// The stash and this window both stand on the left side. The loader closes the stash when it opens a window there (GameplayLeftSlot); should it
// still be open afterwards, we close it.
auto StashThere() -> bool {
	for (const char* name : {"BankExpansionLayout", "BankOriginalLayout"}) {
		WH handle = D2RL::Widgets::InvalidHandle;
		if (widgets->findPanel(Ctx, name, &handle) != D2RL::Widgets::Result::Success) continue;
		D2RL::Widgets::State state {};
		const bool there = widgets->getWidgetState(Ctx, handle, &state) == D2RL::Widgets::Result::Success && state.visible;
		(void)widgets->releaseHandle(Ctx, handle);
		if (there) return true;
	}
	return false;
}
auto HoldsItem() -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle   item   = D2RL::InvalidItemHandle;
	return Sv.inventory != nullptr && Sv.inventory->getLocalPlayer(Ctx, &player) == D2RL::Inventory::Result::Success
		&& Sv.inventory->getCursorItem(Ctx, player, &item) == D2RL::Inventory::Result::Success;
}
void __cdecl FromButton(const D2RL::PluginContext* context, void*) noexcept {
	try {
		if (IsOpen(Panel)) {   // its button in the inventory, once more
			if (!Typing.load()) VaultWindowRow("SkvRowV");
			return;
		}
		const bool stash = StashThere();
		if (stash && HoldsItem()) {
			Vault::Tell("Vault: put the item in your hand down first.");
			return;
		}
		Typing.store(false);
		Toggle(context, nullptr);
		if (!stash || !IsOpen() || !StashThere()) return;
		if (!D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceCloseStockPanelFieldEnd)) return;
		const auto closed = Panels->closeStockPanel(Ctx, D2RL::Panels::StockPanel::Stash);
		const bool gone   = !IsOpen();
		if (gone) (void)Panels->openPanel(Ctx, Panel);
		Log("window: the stash was still open beside it, closed (result " + std::to_string(static_cast<unsigned>(closed)) + (gone ? "), opened again" : ")"));
	} catch (...) {
	}
}

auto __cdecl OnKey(const D2RL::PluginContext*, const D2RL::Input::ActionEvent* event, void*) noexcept -> D2RL::Input::ActionResult {
	if (event == nullptr || event->kind != D2RL::Input::ActionEventKind::Pressed) return D2RL::Input::ActionResult::Ignored;
	VaultWindowToggle();
	return D2RL::Input::ActionResult::Handled;
}

}  // namespace

namespace Vault {

auto __cdecl RowWindowOn() noexcept -> bool { return Panel != D2RL::Panels::InvalidHandle && Running(); }
auto __cdecl RowWindowStart(SkWindowRow::Start* start) noexcept -> bool {
	if (start == nullptr || !IsOpen(Panel)) return false;
	*start = From;
	return true;
}
auto __cdecl RowWindowOpen(const SkWindowRow::Start* start) noexcept -> bool {
	if (start == nullptr || !RowWindowOn() || IsOpen()) return false;
	Closed();   // should it have gone a moment ago
	From = *start;
	if (ControllerNow()) {
		const bool opens = PadOpen();
		if (opens) Poll(Ctx, nullptr);   // filled at once
		return opens;
	}
	return Panels->openPanel(Ctx, Panel) == D2RL::Panels::Result::Success;
}

}  // namespace Vault

void VaultWindowRow(const char* part) noexcept {
	try {
		if (!IsOpen(Panel)) return;
		const std::string           what  = part;
		const bool                  still = RowStill(From), back = still && RowChest(From);
		const SkWindowRow::Start    from  = still ? From : SkWindowRow::Start {};
		if (what == "SkvRowA") {   // the loader closes this one for it: both stand on the left side
			const bool there = RowToArmory(from);
			Log(there ? "window: the Armory takes its place" : "window: the Armory does not open");
			if (!there) return;
		} else if (what != "SkvRowV" && what != "SkvRowC") return;
		if (IsOpen(Panel)) (void)Panels->closePanel(Ctx, Panel);
		if (!IsOpen(Panel)) Closed();
		if (what == "SkvRowC" || (what == "SkvRowV" && back)) (void)RowBack(from);
		if (what != "SkvRowA") Log(what == "SkvRowC" || back ? "window: back to the stash" : "window: closed with its button");
	} catch (...) {
	}
}

void VaultWindowToggle() noexcept { (void)threads->runOnUiThread(Ctx, Toggle, nullptr); }

void VaultWindowFromButton() noexcept { (void)threads->runOnUiThread(Ctx, FromButton, nullptr); }

void VaultWindowInit(const D2RL::PluginContext* context, bool inputOk) noexcept {
	using Query_ = D2RL::ServiceQueryResult;
	Ctx     = context;
	InputOk = inputOk;
	Bar.Init(context, widgets);
	try {
		if (context->QueryService(&Panels) != Query_::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceTogglePanelFieldEnd)
			|| context->QueryService(&Overlay) != Query_::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
			Log("window: off, this D2RLoader lacks a service it needs");
			return;
		}
		D2RL::Panels::PanelRegistration own {};
		own.structSize = D2RL::Panels::PanelRegistrationSize;
		own.flags      = D2RL::Panels::PanelFlags::CloseOnEscape | D2RL::Panels::PanelFlags::GameplayLeftSlot;
		own.localId    = "VaultPanel";
		if (const auto r = Panels->registerPanel(context, &own, &Panel); r != D2RL::Panels::Result::Success) {
			Panel = D2RL::Panels::InvalidHandle;
			Log("window: the loader did not take the panel, result " + std::to_string(static_cast<unsigned>(r)));
			return;
		}
		const D2RL::Overlay::CallbackRegistration frame {
			.structSize = D2RL::Overlay::CallbackRegistrationSize,
			.flags      = 0,
			.phase      = D2RL::Overlay::Phase::AfterGameUi,
			.priority   = -22,
			.callback   = OnFrame,
			.userData   = nullptr,
		};
		if (Overlay->registerFrameCallback(context, &frame, &FrameCb) != D2RL::Overlay::Result::Success) Log("window: no clock, it stays empty");
		if (context->QueryService(&Texts) != Query_::Success || !D2RL::HasLocalizationServiceField(Texts, D2RL::LocalizationServiceRequiredSize)) Texts = nullptr;
		if (context->QueryService(&Input) != Query_::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceRegisterKeyListenerFieldEnd)) {
			Input = nullptr;
			return;
		}
		const D2RL::Input::ActionRegistration action {
			.structSize       = D2RL::Input::ActionRegistrationSize,
			.flags            = 0,
			.logicalId        = "open_vault",
			.displayName      = "Vault",
			.category         = "Skorbis",
			.defaultPrimary   = {D2RL::Input::Key::V, D2RL::Input::Modifier::Shift},
			.defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None},
			.callback         = OnKey,
			.userData         = nullptr,
		};
		if (Input->registerAction(context, &action, &Hotkey) != D2RL::Input::Result::Success) Log("window: the hotkey could not be registered, use skvault open");
		const D2RL::Input::KeyListenerRegistration keys {D2RL::Input::KeyListenerRegistrationSize, 0, KeyFilter, nullptr};
		(void)Input->registerKeyListener(context, &keys, &KeyListener);
		PadInit();
	} catch (...) {
	}
}

void VaultWindowUnload() noexcept {
	Active.store(false);
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle) (void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
	if (Input != nullptr && Hotkey != D2RL::Input::InvalidHandle) (void)Input->unregisterAction(Ctx, Hotkey);
	if (Input != nullptr && KeyListener != D2RL::Input::InvalidKeyListenerHandle) (void)Input->unregisterKeyListener(Ctx, KeyListener);
}
