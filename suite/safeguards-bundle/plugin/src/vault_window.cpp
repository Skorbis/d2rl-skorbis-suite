// Skorbis Safeguards Bundle - the vault window "Safeguarded Items" (see vault.h).
//
// Our own panel skorbis-safeguards-bundle/VaultPanel (data mod, vaultWindow() in mod.js) in the look of the Skorbis stash, beside the inventory.
// Opened by the hotkey "Safeguarded Items" (Options > Controls > Skorbis, no default key) or skvault open. Take out only:
//   tabs Stash / Character / Mercenary / Other, items in their old spots, a page per old page; the page grid at the side shows only pages that
//   hold something, the search box looks through all four tabs; a click takes an item into the inventory, a click on the gold what fits.
// SDK only: panel, widgets, input listener + text session. The item pictures are the game's own sprites (item_art.inc).

#include "safeguards.h"
#include "vault.h"

#include "item_art.inc"
#include "statbook_fontw.inc"

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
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
constexpr int PanelW = 1750, SideX = 1745, SideY = 256, SideCW = 150, SideCH = 131, SidePX = 151, SidePY = 132, SideCols = 3, SideN = 33;
constexpr int TabX = 95, TabY = 156, TabW = 390, TabH = 72, Tabs = 4;
constexpr int BoxX = 1745, BoxY = 184, BoxW = 465, BoxH = 70, BoxXx = 2160;
constexpr int GoldX = 560, GoldY = 1540, GoldW = 630, GoldH = 92, Far = -5000;
constexpr int TipSize = 30, TipSpace = 5, TipLine = 42, TipPad = 14, TipGap = 14, TipTop = 20, TipBottom = 1690, TipRight = 2205, TipColours = 9;
constexpr std::array<int, TipColours> TipPool {44, 12, 44, 44, 16, 16, 12, 6, 4};   // = TIP in mod.js: white, red, green, blue, gold, grey, orange, yellow, purple
constexpr const char* TabNames[Tabs] = {"Stash", "Character", "Mercenary", "Other"};

const D2RL::PluginContext*       Ctx     = nullptr;
const D2RL::PanelService*        Panels  = nullptr;
const D2RL::OverlayService*      Overlay = nullptr;
const D2RL::InputService*        Input   = nullptr;
D2RL::Panels::RegistrationHandle Panel   = D2RL::Panels::InvalidHandle;
D2RL::Overlay::CallbackHandle    FrameCb = D2RL::Overlay::InvalidCallbackHandle;
D2RL::Input::ActionHandle        Hotkey  = D2RL::Input::InvalidHandle;
D2RL::Input::KeyListenerHandle   KeyListener = D2RL::Input::InvalidKeyListenerHandle;
bool                             InputOk = false, Watching = false;
constexpr const char*            PanelName = "skorbis-safeguards-bundle/VaultPanel";

// ---- widgets: looked up when they are first needed, only changes are sent ------------------------------------------------------------------------

struct Widget { WH handle = D2RL::Widgets::InvalidHandle; int shown = -1; std::string text, file; D2RL::Widgets::Rect rect {Far, Far, -1, -1}; };
std::unordered_map<std::string, Widget> Known;
WH                                      Root = D2RL::Widgets::InvalidHandle;
int                                     Lost = 0;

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
	for (const char* start : {"SkvTip", "SkvHov", "SkvCHov", "SkvCur", "SkvMsg"}) if (name.rfind(start, 0) == 0) return true;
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
	}
}
void Say(const std::string& name, const std::string& text) {
	if (Widget* w = Get(name); w != nullptr && w->text != text) {
		(void)widgets->setText(Ctx, w->handle, text.c_str());
		w->text = text;
	}
	Show(name, !text.empty());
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
	return static_cast<int>(static_cast<float>(sum * size) * Stretch / 1000.0F) + spacing * static_cast<int>(text.size());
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

auto PictureOf(const Facts& f) -> std::string {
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
	for (const auto& base : SkArtBases) {
		if (std::strcmp(base.code, code) != 0) continue;
		return base.variants > 0 ? std::string(base.sprite) + std::to_string(f.graphic % base.variants + 1) : std::string(base.sprite);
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
struct Page { int tab = 0; std::string name; Names side; int number = 1; std::vector<Spot> spots; std::uint64_t gold = 0; std::uint32_t goldId = 0; int hits = 0; };

std::vector<Entry>       All;
std::vector<bool>        Hit;
std::vector<Page>        Pages;       // tab by tab
std::array<int, Tabs>    Open {-1, -1, -1, -1};   // the open page of every tab, index into Pages
int                      Tab = 0, SideTop = 0;
std::uint32_t            Seen = 0;
std::string              Query, SeenQuery, Message;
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

void Build() {
	const std::string openName = Open[static_cast<std::size_t>(Tab)] >= 0 && Open[static_cast<std::size_t>(Tab)] < static_cast<int>(Pages.size()) ? Pages[static_cast<std::size_t>(Open[static_cast<std::size_t>(Tab)])].name : std::string();
	Seen = Generation();
	All  = List();
	std::map<std::tuple<int, int, std::string, int>, std::pair<Names, std::vector<std::size_t>>> groups;   // tab, order, character, order -> name, items
	for (std::size_t i = 0; i < All.size(); ++i) {
		const auto& item = All[i].item;
		const auto& f    = item.facts;
		std::tuple<int, int, std::string, int> key;
		Names                                  name;
		if (f.merc != 0) { key = {2, 0, item.who, 0}; name = {item.who, ""}; }
		else switch (static_cast<Itm::ItemContainer>(f.container)) {
		case Itm::ItemContainer::PersonalStash: key = {0, 0, item.who, 0}; name = {item.who, ""}; break;
		case Itm::ItemContainer::SharedStash:   key = {0, 1, "", f.tab}; name = {"Shared " + std::to_string(f.tab + 1), ""}; break;
		case Itm::ItemContainer::Equipment: case Itm::ItemContainer::Belt: case Itm::ItemContainer::Cursor: key = {1, 0, item.who, 1}; name = {item.who, "worn"}; break;
		case Itm::ItemContainer::Inventory:     key = {1, 0, item.who, 0}; name = {item.who, ""}; break;
		case Itm::ItemContainer::CustomPage:    key = {1, 0, item.who, 2}; name = {item.who, "charms"}; break;
		case Itm::ItemContainer::Cube:          key = {1, 0, item.who, 3}; name = {item.who, "cube"}; break;
		default:                                key = {3, 0, item.who, 0}; name = {item.who, ""}; break;
		}
		auto& group = groups[key];
		group.first = name;
		group.second.push_back(i);
	}
	Pages.clear();
	for (const auto& [key, group] : groups) AddTo(Pages, std::get<0>(key), group.first, group.second);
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
auto SideAt(float x, float y) -> int {   // a page, -1 = none
	if (x < SideX || y < SideY) return -1;
	const int c = static_cast<int>(x - SideX) / SidePX, r = static_cast<int>(y - SideY) / SidePY, n = SideTop * SideCols + r * SideCols + c;
	const auto pages = SidePages();
	return c < SideCols && r < SideN / SideCols && n < static_cast<int>(pages.size()) ? pages[static_cast<std::size_t>(n)] : -1;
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

void DrawTip() {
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
		const std::size_t most = static_cast<std::size_t>((TipBottom - TipTop - 2 * TipPad - TipGap) / TipLine - 2);
		if (lines.size() > most) {
			lines.resize(most - 1);
			lines.push_back({{5, "..."}});
		}
		const std::size_t own = lines.size();
		lines.push_back({{5, "Was in: " + PlaceText(item.facts) + (item.facts.container == static_cast<std::uint32_t>(Itm::ItemContainer::SharedStash) && item.facts.merc == 0 ? "" : ", " + item.who)}});
		lines.push_back({{5, "Left click to take it into your inventory"}});
		const auto wide = [](const Line& line) {
			int sum = 0;
			for (const auto& piece : line) sum += Wide(piece.text, ExocetW, TipSize, TipSpace);
			return sum;
		};
		int width = 340;
		for (const auto& line : lines) width = (std::max)(width, wide(line));
		width += 2 * TipPad;
		const int height = static_cast<int>(lines.size()) * TipLine + 2 * TipPad + TipGap;
		// under the item, over it, or beside it: never on it
		int x = left + (right - left) / 2 - width / 2, y = bottom + 6;
		if (y + height > TipBottom) y = top - 6 - height;
		if (y < TipTop) {
			y = std::clamp((top + bottom - height) / 2, TipTop, TipBottom - height);
			x = right + 6 + width <= TipRight ? right + 6 : left - 6 - width;
		}
		x = std::clamp(x, 10, (std::max)(10, TipRight - width));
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
		const int  n     = static_cast<int>(std::find(pages.begin(), pages.end(), over) - pages.begin()) - SideTop * SideCols;
		Place("SkvCHov", SideX + n % SideCols * SidePX + 6, SideY + n / SideCols * SidePY + 6, 138, 119);
	}
	Show("SkvCHov", over >= 0);
}

void Draw() {
	if (Seen != Generation()) Build();
	Search();
	const Page* page = OpenPage();
	for (int t = 0; t < Tabs; ++t) {
		const std::string n = std::to_string(t);
		Show("SkvTabOn" + n, t == Tab);
		Show("SkvTabTOn" + n, t == Tab);
		Show("SkvTabT" + n, t != Tab);
	}
	int cell = 0, count = 0;
	if (page != nullptr) for (const auto& s : page->spots) {
		if (cell >= Cells) break;
		const auto&       f    = All[s.entry].item.facts;
		const std::string n    = std::to_string(cell);
		const int         x = GX + s.x * Cell, y = GY + s.y * Cell, w = s.w * Cell - 2, h = s.h * Cell - 2;
		const std::string file = PictureOf(f);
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
	Say("SkvPage", page == nullptr ? std::string("-") : Fit(page->name, 360, 26) + "  -  " + std::to_string(at - mine.begin() + 1) + " / " + std::to_string(mine.size()));
	std::uint64_t gold = 0;
	for (const auto& one : Pages) gold += one.gold;
	const std::uint64_t shown = page != nullptr && page->gold > 0 ? page->gold : gold;
	Say("SkvGold", Number(shown));
	Show("SkvGoldHint", shown > 0);

	const bool typing = Typing.load();
	Say("SkvBoxG", Query.empty() && !typing ? "Search vault..." : "");
	std::string typed = Query;
	while (Wide(typed, ExocetW, 26, 2) > 380 && !typed.empty()) typed.erase(0, 1);
	Say("SkvBoxT", typing ? typed + "|" : typed);
	Show("SkvBoxX", !Query.empty());

	const auto pages = SidePages();
	SideTop = std::clamp(SideTop, 0, (std::max)(0, (static_cast<int>(pages.size()) + SideCols - 1) / SideCols - SideN / SideCols));
	bool framed = false;
	for (int i = 0; i < SideN; ++i) {
		const int         n    = SideTop * SideCols + i;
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
		const std::string kind = !one.side.kind.empty() || !Searching() ? one.side.kind : one.tab == 2 ? "merc" : one.tab == 0 && one.side.who.find(' ') == std::string::npos ? "stash" : "";
		Say("SkvCC" + num, items == 0 && one.gold > 0 ? "gold" : !kind.empty() ? kind + ": " + std::to_string(items) : std::to_string(items) + (items == 1 ? " item" : " items"));
		if (pages[static_cast<std::size_t>(n)] == Open[static_cast<std::size_t>(Tab)]) {
			Place("SkvCur", SideX + i % SideCols * SidePX, SideY + i / SideCols * SidePY, SideCW, SideCH);
			framed = true;
		}
	}
	Show("SkvCur", framed);

	const bool say = !Message.empty() && Clock::now() < MessageUntil;
	if (say) {
		Place("SkvMsgBg", GX, 1338, Cols * Cell, 64);
		Place("SkvMsg", GX, 1338, Cols * Cell, 64);
		Say("SkvMsg", Message);
	} else Show("SkvMsg", false);
	Show("SkvMsgBg", say);
	DrawTip();
}

void Tell(const std::string& text) {
	Message      = text;
	MessageUntil = Clock::now() + std::chrono::seconds(4);
}

// ---- mouse and keys: window thread -> UI thread -----------------------------------------------------------------------------------------------------------

struct Ev { int kind; float x, y; int arg; };   // 0 press, 1 move, 2 wheel, 3 character, 4 backspace, 5 end of typing, 6 escape while typing
std::mutex                EvLock;
std::vector<Ev>           Events;
std::atomic_bool          EvQueued {false}, PollQueued {false};
std::mutex                AreaLock;
D2RL::Widgets::ScreenRect Area {};

void __cdecl HandleEvents(const D2RL::PluginContext*, void*) noexcept;
void Queue(int kind, float x, float y, int arg) {
	{
		std::lock_guard<std::mutex> guard(EvLock);
		if (kind == 1 && !Events.empty() && Events.back().kind == 1) Events.back() = {kind, x, y, arg};
		else Events.push_back({kind, x, y, arg});
	}
	if (!EvQueued.exchange(true) && threads->runOnUiThread(Ctx, HandleEvents, nullptr) != D2RL::Threads::Result::Success) EvQueued.store(false);
}

auto In(float x, float y, int left, int top, int width, int height) -> bool { return x >= left && x < left + width && y >= top && y < top + height; }
// 1 grid, 2 tabs, 3 arrow back, 4 arrow on, 5 gold, 6 search box, 7 page grid; 0 = not ours
auto PartAt(float x, float y) -> int {
	if (In(x, y, GX, GY, Cols * Cell, Rows * Cell)) return 1;
	if (In(x, y, TabX, TabY, Tabs * TabW, TabH)) return 2;
	if (In(x, y, 553, 1430, 64, 64)) return 3;
	if (In(x, y, 1136, 1430, 64, 64)) return 4;
	if (In(x, y, GoldX, GoldY, GoldW, GoldH)) return 5;
	if (In(x, y, BoxX, BoxY, BoxW, BoxH)) return 6;
	if (In(x, y, SideX, SideY, SideCols * SidePX, SideN / SideCols * SidePY)) return 7;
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

void Press(float x, float y, int part) {
	if (part != 6) Typing.store(false);
	switch (part) {
	case 1:
		if (const Spot* spot = SpotAt(x, y); spot != nullptr) TakeOut(All[spot->entry].id);
		else Tell("The vault is take out only: nothing can be put in.");
		break;
	case 2: Tab = std::clamp(static_cast<int>(x - TabX) / TabW, 0, Tabs - 1); SideTop = 0; break;
	case 3: Step(-1); break;
	case 4: Step(1); break;
	case 5: {
		const Page*   page = OpenPage();
		std::uint32_t id   = page != nullptr ? page->goldId : 0;
		if (id == 0) for (const auto& one : Pages) if (one.goldId != 0) { id = one.goldId; break; }
		if (id != 0) TakeOut(id);
		break;
	}
	case 6: if (x >= BoxXx) { Query.clear(); Typing.store(false); } break;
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

// ---- open, closed: UI thread, about ten times a second --------------------------------------------------------------------------------------------------------

auto IsOpen() -> bool {
	D2RL::Panels::PanelInfo info {};
	info.structSize = D2RL::Panels::PanelInfoSize;
	return Panel != D2RL::Panels::InvalidHandle && Panels->getPanelInfo(Ctx, Panel, &info) == D2RL::Panels::Result::Success && info.presentationState == D2RL::Panels::PresentationState::Open;
}

void __cdecl Poll(const D2RL::PluginContext*, void*) noexcept {
	PollQueued.store(false);
	try {
		static std::string answer;
		const bool         open = IsOpen();
		if (!open) {
			if (Active.exchange(false)) {
				Typing.store(false);
				SkTextSync();
				Query.clear();
				Forget();
			}
			return;
		}
		if (!Active.load()) {   // just opened
			Forget();
			if (widgets->findPanel(Ctx, PanelName, &Root) != D2RL::Widgets::Result::Success) return;
			if (!Watching) {
				Watching = InputOk && SkInputAdd(OnInput, TextWanted);
				if (!Watching) Log("window: no mouse, take items out with skvault take <number>");
			}
			Message.clear();
			answer  = LastAnswer();
			MouseX = MouseY = -1;
			Tab    = 0;
			Build();
			for (int t = 0; t < Tabs && OpenPage() == nullptr; ++t) if (Open[static_cast<std::size_t>(t)] >= 0) Tab = t;   // the first tab with something in it
			Active.store(true);
		}
		if (const Widget* bg = Get("SkvBg"); bg != nullptr) {
			D2RL::Widgets::ScreenRect rect {};
			if (widgets->getWidgetScreenRect(Ctx, bg->handle, &rect) == D2RL::Widgets::Result::Success) {
				std::lock_guard<std::mutex> guard(AreaLock);
				Area = rect;
			}
		}
		if (auto now = LastAnswer(); now != answer) {
			answer = now;
			if (!answer.empty()) Tell(answer);
		}
		Draw();
		SkTextSync();
	} catch (...) {
	}
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame*, void*) noexcept {
	static auto last = Clock::now();
	const auto  now  = Clock::now();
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
		if (const auto r = Panels->togglePanel(Ctx, Panel); r != D2RL::Panels::Result::Success) Log("window: it does not open, result " + std::to_string(static_cast<unsigned>(r)) + ". Is the data mod installed?");
	} catch (...) {
	}
}

auto __cdecl OnKey(const D2RL::PluginContext*, const D2RL::Input::ActionEvent* event, void*) noexcept -> D2RL::Input::ActionResult {
	if (event == nullptr || event->kind != D2RL::Input::ActionEventKind::Pressed) return D2RL::Input::ActionResult::Ignored;
	VaultWindowToggle();
	return D2RL::Input::ActionResult::Handled;
}

}  // namespace

void VaultWindowToggle() noexcept { (void)threads->runOnUiThread(Ctx, Toggle, nullptr); }

void VaultWindowInit(const D2RL::PluginContext* context, bool inputOk) noexcept {
	using Query_ = D2RL::ServiceQueryResult;
	Ctx     = context;
	InputOk = inputOk;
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
		if (context->QueryService(&Input) != Query_::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceRegisterKeyListenerFieldEnd)) {
			Input = nullptr;
			return;
		}
		const D2RL::Input::ActionRegistration action {
			.structSize       = D2RL::Input::ActionRegistrationSize,
			.flags            = 0,
			.logicalId        = "open_vault",
			.displayName      = "Safeguarded Items",
			.category         = "Skorbis",
			.defaultPrimary   = {D2RL::Input::Key::None, D2RL::Input::Modifier::None},
			.defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None},
			.callback         = OnKey,
			.userData         = nullptr,
		};
		if (Input->registerAction(context, &action, &Hotkey) != D2RL::Input::Result::Success) Log("window: the hotkey could not be registered, use skvault open");
		const D2RL::Input::KeyListenerRegistration keys {D2RL::Input::KeyListenerRegistrationSize, 0, KeyFilter, nullptr};
		(void)Input->registerKeyListener(context, &keys, &KeyListener);
	} catch (...) {
	}
}

void VaultWindowUnload() noexcept {
	Active.store(false);
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle) (void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
	if (Input != nullptr && Hotkey != D2RL::Input::InvalidHandle) (void)Input->unregisterAction(Ctx, Hotkey);
	if (Input != nullptr && KeyListener != D2RL::Input::InvalidKeyListenerHandle) (void)Input->unregisterKeyListener(Ctx, KeyListener);
}
