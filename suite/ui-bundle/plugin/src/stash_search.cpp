// Skorbis UI Bundle - module "Stash Navigation". Options > Extensions:
//   Shared Page Grid  3 x 11 page cells in the gap between Stash and Inventory,
//                     click = jump (Shared tab + page), wheel (Shift = a page) / scroll bar, right-click = note editor (text + 40
//                     colours). Number + note in the page colour (default = page-bar gold). Notes in [stash_notes]; once, the notes
//                     of Unique OC's plugin (stash-page-grid.toml, same folder) are imported.
//   Three search places, each off / items / pages / both (Skorbis 2026-12-08): the grid's box (default pages), the
//                     Personal tab bar (default items), the page bar arrow -> pop-up (default both + the page list). One result
//                     list for all three: "Pages" rows, then items grouped by page, match in the
//                     search colour (blue, orange or purple), bold + underlined, black 75 % background, the game's hover green, hover = item text.
//   Found item        dimming of the rest + a marker effect (orbit, starlight, embers) in the search colour.
//   Socketables + Materials (Skorbis): their slots are searched too (each on/off), groups "Socketables" /
//                     "Materials" first (or last) in the list, stacks with their count ("Ber Rune x3"), click = that tab + the
//                     slot marked. Count = item data +0x9C (advanced_stats.cpp SkorbisStackCount; the SDK's quantity says 1).
// The data mod (mod.js stashSearch()) adds the widgets to the stash panel (bankexpansionlayouthd.json); every position below =
// that function, in stash panel units (grid x 89 y 229, cell 98; 2560x1440 client: unit = 2/3 px, panel at client x 151, y -6).
// Item search = the item's tooltip text (ItemService::getItemTooltip), all words must match. Jump = dispatchUiAction
// "BankPanelMessage" SharedStashLeft / SharedStashRight + a real click on the tab. No engine hook: SDK 0.5.0 only, mouse +
// typing through sk_input.cpp (shared). Item sizes (dimming, orbit): compiled Items table (DataTableService).
// Design of the page grid, dimming, grouped results and the orbit marker: Unique OC's "Stash Page Grid" - rebuilt from our own
// spec, except the marker effects (selection_fx.cpp = his code, ported with credit); none of his art. Console "skstash".
// With a controller: stash_pad.inc (Personal tab bar and pop-up, no page grid).

#include "bundle.h"
#include "large_font.h"
#include "selection_fx.h"
#include "stash_light_api.h"
#include "search_colour.h"
#include "settings_model.h"
#include "colour_window.h"
#include "stash_pad_move.h"
#include "stash_pages.h"
#include "statbook_fontw.inc"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/shared_events.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
using WH = D2RL::Widgets::WidgetHandle;
constexpr WH None = D2RL::Widgets::InvalidHandle;
constexpr const char* Sect = "stash_navigation";
constexpr const char* NoteSect = "stash_notes";

// ---- geometry (= mod.js stashSearch, stash panel units) ----------------------------------------------------------------
constexpr float PanelW = 1750.0f;                                  // stash background width
constexpr int GX = 89, GY = 229, Cell = 98, GCols = 16, GRows = 12;
constexpr int QualN = 7;
// Shared Page Grid (mod.js SG): search box, 3 x 11 cells, scroll bar, results dropdown
constexpr int SgBoxX = 1745, SgBoxY = 184, SgBoxW = 465, SgBoxH = 70;
constexpr int SgX = 1745, SgY = 256, SgCW = 150, SgCH = 131, SgPX = 151, SgPY = 132, SgCols = 3, SgRows = 11, SgN = SgCols * SgRows;
constexpr int SgGrX = 2200, SgBottom = 1707, SgRowsN = 12, SgRowH = 51;
constexpr int SgAreaX0 = 1742, SgAreaY0 = 180, SgAreaX1 = 2213, SgAreaY1 = 1707;   // grid 6 units up (Skorbis: last row's bottom line = the stash frame line)
using Rgb = SkModel::Colour;
constexpr Rgb NoteGold {199, 179, 119}, NoteGrey {110, 110, 110};   // = the page bar; the number of an empty page without a note
constexpr int WX0 = 57, WX1 = 1217, LX0 = 79, LW = 1116;            // wide panel / its list
constexpr int BarX0 = 550, BarX1 = 1197, BarY0 = 1427, BarY1 = 1497; // Personal tab search field
constexpr int ResBottom = 1405, ResMinTop = 245;
// Shared tab pop-up: search box right ABOVE the page
// bar (as wide as the bar, sg_box look = sp_box), the result list grows UP from it (880, centred on the bar, 1116 when rows need it);
// nothing typed = "Pages with notes or items" as page cells (sp_cell 208 x 112, 4 columns, 4 rows visible (Skorbis), wheel scrolls)
constexpr int PBoxX0 = 544, PBoxX1 = 1207,   // edges = the page bar's outer gold frame line (stash art x 544 / 1206)
                     PBoxY0 = 1335, PBoxY1 = 1405, PBarCX = 875;
constexpr int PCW = 208, PCH = 112, PCPX = 214, PCPad = 15,   // 15 + 4 x 208 + 3 x 6 + 15 = 880 (same gap both sides)
                     PCPY = 118, PCCols = 4, PCRows = 4, PCN = PCCols * PCRows;
constexpr int BeltX0 = 641, BeltX1 = 1106, BeltY0 = 1398, BeltY1 = 1432;
constexpr int NavTX0 = 619, NavTX1 = 1134, NavTY0 = 1430, NavTY1 = 1494, NavArrow = 67;   // page bar text (StashNavigation 524,1417 + 95..610)
// page notes: the colour window with the page cell and the note in it (colour_window.h; mod.js CpBg, SsN...)
constexpr int NoteW = SkColour::Width, NoteH = SkColour::Height, NCellX = 500, NCellY = 338, NBoxX = 670, NBoxY = 384, NBoxW = 356, NBoxH = 70, NoteMax = 18;
constexpr int SlotsY = 1488;                                        // the row of Stash Buttons (inventory_slots.cpp StashY)
constexpr int TabX0 = 95, TabY0 = 156, TabW = 390, TabH = 72;       // BankTabs (mod.js STASH_FIELDS)
// result list (mod.js SL): rows 51, headings 42, all text Exocet 26 (headings 21); the grid's list opens to the LEFT over the stash
// (our panel - the inventory panel would draw over it on the right)
// preview pools (mod.js SlPv / SlPvH / SlPvU): 48 / 48 / 24 (fewer ran out on long uniques with many matches - Skorbis:
// Andariel's Visage + "an" lost the last line)
constexpr int PvTN = 48, PvHN = 48, PvUN = 24;
constexpr int SelIndent = 22;   // the marked item's row is indented this much (arrow in front)
constexpr int LRowsN = 16, LHeadN = 16, LUN = 32, LRowH = 51, LHeadH = 42, GListW = 880;
// list text pools (mod.js SL_COLOURS): 0..6 quality (normal, inferior, magic, rare, set, unique, crafted), then these
constexpr int XDet = 7, XSep = 8, XHlB = 9, XHlO = 10, XRed = 11, XGold = 12, XHlP = 13, XN = 14;
constexpr int XPoolN(int c) { return c == XDet ? 48 : (c == XHlB || c == XHlO || c == XHlP) ? 96 : c == XGold ? 40 : c == 0 ? 48 : c == 2 ? 40 : c == 5 ? 32 : c == 6 ? 48 : 24; }   // white / blue / gold: preview lines too

// dimming: a widget's colour is fixed, so each strength is a set of black layers on top of each other (mod.js DIM_ALPHA)
constexpr int DimLayers = 4, DimN = 160;
constexpr int DimAlpha[DimLayers] = {40, 50, 103, 175};
constexpr int DimMask[10] = {0, 0, 2, 3, 4, 6, 7, 8, 11, 15};   // per 10 %: 20, 30, 40, 52, 60, 69, 79, 87 % dark (bit = layer)

// ---- services -------------------------------------------------------------------------------------------------------------
const D2RL::PluginContext*     Ctx = nullptr;
const D2RL::InventoryService*  InvSvc = nullptr;
const D2RL::ItemService*       ItemSvc = nullptr;
const D2RL::DataTableService*  Tables = nullptr;
const D2RL::OverlayService*    Overlay = nullptr;
const D2RL::InputService*      Input = nullptr;
const D2RL::PanelService*      Panels = nullptr;   // which shared page is shown (1.4.2+)
D2RL::Overlay::CallbackHandle  FrameCb = D2RL::Overlay::InvalidCallbackHandle;
D2RL::Input::KeyListenerHandle KeyListener = D2RL::Input::InvalidKeyListenerHandle;

void Log(const std::string& s) { if (Ctx != nullptr) Ctx->LogInfo(("Stash Navigation: " + s).c_str()); }

// ---- settings -------------------------------------------------------------------------------------------------------------
// search modes: bit 1 = items, bit 2 = pages
constexpr int MItems = 1, MPages = 2;
auto ModeOf(const std::string& v) -> int { return v == "off" ? 0 : v == "items" ? MItems : v == "pages" ? MPages : MItems | MPages; }
struct Settings {
	bool gridOn = true, gridAllTabs = true, popOn = true, popPages = true, notesOnBar = true, personal = true, dim = true, orbit = true, itemText = true;
	SearchColour colour;   // matches, typed text, marked row, marker effect
	int gridMode = MItems | MPages, barMode = MItems | MPages, popMode = MItems | MPages, style = 0;   // style = SelFxStyle
	int minLetters = 2, dim10 = 7;   // dim strength in steps of 10 %
	bool soc = true, mat = true, advFirst = true;   // search the Socketables / Materials tabs, their groups first or last
	float speed = 1.0f;
} Cfg;
std::uint32_t CfgGen = 0xFFFFFFFF;
bool ListsOld = true;   // settings, notes, pages or items changed: the result lists are made again
void ReadCfg() {
	if (CfgGen == SkorbisCfgGeneration()) return;
	ListsOld = true;
	CfgGen = SkorbisCfgGeneration();
	Cfg.gridOn = SkorbisCfgBool(Sect, "page_grid", true);
	Cfg.gridAllTabs = SkorbisCfgBool(Sect, "grid_all_tabs", true);   // every tab by default (false = Shared tab only)
	Cfg.gridMode = ModeOf(SkorbisCfg(Sect, "grid_search", "both"));   // defaults (Skorbis): all three places Items + Pages
	Cfg.barMode = ModeOf(SkorbisCfg(Sect, "bar_search", "both"));
	Cfg.popOn = SkorbisCfgBool(Sect, "popup", true);
	Cfg.popMode = ModeOf(SkorbisCfg(Sect, "popup_search", "both"));
	Cfg.popPages = SkorbisCfgBool(Sect, "popup_pages", true);
	Cfg.colour = ReadSearchColour(Sect);
	const std::string st = SkorbisCfg(Sect, "marker_style", "orbit");
	Cfg.style = st == "starlight" ? 1 : st == "embers" ? 2 : 0;
	Cfg.notesOnBar = SkorbisCfgBool(Sect, "notes_on_bar", true);
	Cfg.personal = SkorbisCfgBool(Sect, "search_personal", true);
	Cfg.dim = SkorbisCfgBool(Sect, "dim", true);
	Cfg.dim10 = std::clamp(static_cast<int>(std::lround(SkorbisCfgFloat(Sect, "dim_strength", 70.0f) / 10.0f)), 2, 9);
	Cfg.orbit = SkorbisCfgBool(Sect, "marker", true);
	Cfg.speed = std::clamp(SkorbisCfgFloat(Sect, "marker_speed", 1.0f), 0.1f, 4.0f);
	Cfg.itemText = SkorbisCfgBool(Sect, "item_text", true);
	Cfg.minLetters = std::clamp(static_cast<int>(SkorbisCfgFloat(Sect, "min_letters", 2.0f)), 1, 4);
	Cfg.soc = SkorbisCfgBool(Sect, "search_socketables", true);   // both on, groups first
	Cfg.mat = SkorbisCfgBool(Sect, "search_materials", true);
	Cfg.advFirst = SkorbisCfg(Sect, "tab_groups", "first") != "last";
}

// ---- widgets ------------------------------------------------------------------------------------------------------------
// page numbers and notes: gold and grey as text, any other colour in letters that are pictures (LetterText)
struct Texts { std::vector<WH> gold, grey; std::size_t g = 0, y = 0; };
struct Letters { std::vector<WH> all; std::size_t n = 0; };
struct Widgets {
	bool ok = false;
	int found = 0, missing = 0;
	WH root = None, bg = None, grid = None, navText = None, sharedBox = None, basicBox = None;
	WH advMat = None;   // the Materials tab's slot container (visible = Materials tab)
	std::array<std::array<WH, DimN>, DimLayers> dim {};   // dark pieces per layer (stash grid or Socketables / Materials area, holes = matching items)
	WH belt = None, bar = None, barG = None, barX = None;
	std::array<WH, ColourCount> barT {};   // typed text per search colour
	// pop-up: box + its texts, page cells, current frame, hover tint, scroll bar, count text; cell text pools per colour
	WH pIn = None, pInG = None, pInX = None, pHint = None;
	std::array<WH, ColourCount> pInT {};
	std::array<WH, PCN> pCell {}, pCnt {};
	WH pCur = None, pHov = None, pGr = None, pKn = None;
	Texts pNum, pNote;
	Letters pLet;
	WH nHint = None, nLabel = None, nCell = None, nCur = None, nBox = None;
	Letters nLet;
	// Shared Page Grid
	WH gCatch = None, gBox = None, gBoxG = None, gBoxX = None, gCurF = None, gCurB = None, gHov = None, gGr = None, gKn = None;
	std::array<WH, ColourCount> gBoxT {};
	std::array<WH, SgN> gCell {}, gM {}, gFade {}, gCnt {};   // fade over empty pages, grey item count
	Texts gNum, gNote, gRow;   // numbers and notes in the cells, small notes, notes in the result list
	Letters gLet, rLet;
	// result list
	WH lHov = None, lHovT = None, lHovB = None, lHovL = None, lHovR = None, lGr = None, lKn = None, lNone = None;
	struct SelRow { WH bg = None, t = None, b = None, l = None, r = None, arrow = None; };   // the marked item's row (tint, 4 lines, arrow)
	std::array<SelRow, ColourCount> lSel {};
	std::array<WH, LHeadN> lHead {}, lDiv {};
	std::array<WH, LRowsN> lTip {};
	WH pvBg = None, pv = None;
	std::array<std::array<WH, PvHN>, ColourCount> pvH {};   // preview match pools per search colour
	std::array<std::array<WH, PvUN>, ColourCount> pvU {};   // their underlines
	std::array<std::array<WH, PvTN>, 8> pvP {};   // preview text pools: quality colours 0..6 + red (7)   // our preview box (item text of the hovered row; the game's tooltip did not show on short lists)
	// background pictures per width (1116, 880): 15 x 100 high + one each of 64..1 (a rectangle lets the stash grid take the hover)
	struct BgSet { std::array<WH, 15> h100 {}; std::array<WH, 7> bits {}; };
	std::array<BgSet, 2> lB {};
	std::array<std::array<WH, LUN>, ColourCount> lU {};   // underlines per search colour
	std::array<std::vector<WH>, XN> lP {};
	// an own search colour: typed text (bar, pop-up, grid), matches in the list and the preview, their underlines, the marked row (all pictures)
	Letters barLet, popLet, gridLet, mLet, pvLet, uLine, pvLine, rowPic;
} W;

// the controller's stash (stash_pad.inc)
enum PadModes { PadClosed = 0, PadOpen = 1, PadWaits = 2 };   // PadWaits: the next press on A goes one tab further
std::atomic<int>  PadMode {PadClosed};
std::atomic<bool> PadThere {false};   // the open stash is the controller's
void PadLookup();
void PadHide();
auto PadLift() -> int;
auto PadRefresh() -> bool;
// Where our stash for the mouse is, or would be, on the screen. The picture of the controller's stash begins 86, 78 further in and is 1660 wide (mod.js PAD.stash).
auto BgRect(D2RL::Widgets::ScreenRect& r) -> bool {
	if (widgets->getWidgetScreenRect(Ctx, W.bg, &r) != D2RL::Widgets::Result::Success) return false;
	if (PadThere.load()) {
		const float s = r.width / 1660.0f;
		r = {r.x - 86 * s, r.y - 78 * s, PanelW * s, 1713 * s};
	}
	return true;
}

struct Cache { int vis = -1; std::string text; D2RL::Widgets::Rect r {-99999, -99999, -1, -1}; Rgb tint = SkModel::AsDrawn; };
std::vector<Cache> Cached;
auto C(WH h) -> Cache& {
	const auto i = static_cast<std::size_t>(h & 0xFFFF);
	if (Cached.size() <= i) Cached.resize(i + 1);
	return Cached[i];
}
void Vis(WH h, bool on) {
	if (h == None) return;
	auto& c = C(h);
	if (c.vis == (on ? 1 : 0)) return;
	c.vis = on ? 1 : 0;
	(void)widgets->setWidgetVisible(Ctx, h, on);
}
void Text(WH h, const std::string& t) {
	if (h == None) return;
	auto& c = C(h);
	if (c.text == t) return;
	c.text = t;
	(void)widgets->setText(Ctx, h, t.c_str());
}
void Tip(WH h, const std::string& t) {
	if (h == None) return;
	auto& c = C(h);
	if (c.text == t) return;
	c.text = t;
	(void)widgets->setTooltipText(Ctx, h, t.c_str());
}
void Move(WH h, int x, int y, int w = 0, int hh = 0) {
	if (h == None) return;
	auto& c = C(h);
	if (c.r.x == x && c.r.y == y && c.r.width == w && c.r.height == hh) return;
	c.r = {x, y, w, hh};
	(void)widgets->setWidgetRect(Ctx, h, &c.r);
}
void Show(WH h, int x, int y, int w = 0, int hh = 0) { Move(h, x, y, w, hh); Vis(h, true); }
void ShowText(WH h, const std::string& t, int x, int y, int w, int hh) { Text(h, t); Show(h, x, y, w, hh); }

// a red picture of ours in a colour (widget_tint.h)
void Picture(WH h, const std::string& file, int x, int y, int w, int hh, const Rgb& tint) {
	if (h == None) return;
	auto& c = C(h);
	const bool moved = c.r.x != x || c.r.y != y || c.r.width != w || c.r.height != hh;
	if (moved || c.text != file) {
		c.r = {x, y, w, hh};
		(void)widgets->setWidgetRect(Ctx, h, &c.r);
		if (c.text != file) { c.text = file; (void)widgets->setImageSprite(Ctx, h, file.c_str(), &c.r); }
	}
	if (!(c.tint == tint)) { c.tint = tint; (void)SkTint(Ctx, widgets, h, tint.r, tint.g, tint.b); }
	Vis(h, true);
}

SkColour::Window Pick;   // the note window
auto Find(const char* name) -> WH {
	WH h = None;
	if (widgets->findWidget(Ctx, W.root, name, &h) != D2RL::Widgets::Result::Success) { ++W.missing; return None; }
	++W.found;
	return h;
}

std::unordered_map<std::string, WH> SlotH;   // Socketables / Materials slot widgets by name
auto Lookup() -> bool {
	W = Widgets {};
	SlotH.clear();
	if (widgets->findPanel(Ctx, "BankExpansionLayout", &W.root) != D2RL::Widgets::Result::Success) return false;
	PadLookup();
	char n[32];
	auto f = [&](const char* fmt, int a, int b = 0) { std::snprintf(n, sizeof(n), fmt, a, b); return Find(n); };
	W.bg = Find("background"); W.grid = Find("grid"); W.navText = Find("CurrentSharedStashText");
	W.sharedBox = Find("SharedStashTabContainer"); W.basicBox = Find("basicstash_container");
	W.advMat = Find("advancedstash_materials");
	for (int l = 0; l < DimLayers; ++l) for (int i = 0; i < DimN; ++i) W.dim[static_cast<std::size_t>(l)][static_cast<std::size_t>(i)] = f("SsDim%d_%d", l, i);
	W.belt = Find("SsBelt"); W.bar = Find("SsBar"); W.barG = Find("SsBarG"); W.barX = Find("SsBarX");
	W.barT = {Find("SsBarTO"), Find("SsBarTB"), Find("SsBarTP")};
	W.pIn = Find("SsPIn"); W.pInG = Find("SsPInG"); W.pInX = Find("SsPInX"); W.pHint = Find("SsPHint");
	W.pInT = {Find("SsPInTO"), Find("SsPInTB"), Find("SsPInTP")};
	for (int i = 0; i < PCN; ++i) { W.pCell[static_cast<std::size_t>(i)] = f("SpCell%d", i); W.pCnt[static_cast<std::size_t>(i)] = f("SpCnt%d", i); }
	W.pCur = Find("SpCur"); W.pHov = Find("SsPHov"); W.pGr = Find("SpGr"); W.pKn = Find("SpKn");
	auto many = [&](std::vector<WH>& to, const char* fmt, int count) { for (int i = 0; i < count; ++i) to.push_back(f(fmt, i)); };
	many(W.pNum.gold, "SpNG%d", 16); many(W.pNote.gold, "SpSG%d", 16); many(W.pLet.all, "SpK%d", 272);
	Pick.Lookup(Ctx, widgets, Find);
	W.nCell = Find("SsNCell"); W.nCur = Find("SsNCur"); W.nBox = Find("SsNBox"); W.nHint = Find("SsNHint"); W.nLabel = Find("SsNLabel");
	many(W.nLet.all, "SsNK%d", 44);
	W.gCatch = Find("SgCatch"); W.gBox = Find("SgBox"); W.gBoxG = Find("SgBoxG"); W.gBoxX = Find("SgBoxX");
	W.gBoxT = {Find("SgBoxTO"), Find("SgBoxTB"), Find("SgBoxTP")};
	W.gCurF = Find("SgCurF"); W.gCurB = Find("SgCurB"); W.gHov = Find("SgHov"); W.gGr = Find("SgGr"); W.gKn = Find("SgKn");
	for (int i = 0; i < SgN; ++i) {
		const auto ii = static_cast<std::size_t>(i);
		W.gCell[ii] = f("SgCell%d", i); W.gM[ii] = f("SgM%d", i); W.gFade[ii] = f("SgFade%d", i); W.gCnt[ii] = f("SgCnt%d", i);
	}
	many(W.gNum.gold, "SgNG%d", 48); many(W.gNum.grey, "SgNY%d", 36); many(W.gNote.gold, "SgSG%d", 16); many(W.gRow.gold, "SgLG%d", 20);
	many(W.gLet.all, "SgK%d", 440); many(W.rLet.all, "SgLK%d", 288);
	W.lHov = Find("SlHov"); W.lHovT = Find("SlHovT"); W.lHovB = Find("SlHovB"); W.lHovL = Find("SlHovL"); W.lHovR = Find("SlHovR");
	static const char* ColKey[ColourCount] = {"O", "B", "P"};   // mod.js: orange, blue, purple
	auto fc = [&](const char* fmt, int c, int i = 0) { std::snprintf(n, sizeof(n), fmt, ColKey[c], i); return Find(n); };
	for (int c = 0; c < ColourCount; ++c) W.lSel[static_cast<std::size_t>(c)] = {fc("SlSel%s", c), fc("SlSel%sT", c), fc("SlSel%sB", c), fc("SlSel%sL", c), fc("SlSel%sR", c), fc("SlSel%sA", c)};
	W.lGr = Find("SlGr"); W.lKn = Find("SlKn"); W.lNone = Find("SlNone");
	for (int i = 0; i < LHeadN; ++i) { W.lHead[static_cast<std::size_t>(i)] = f("SlH%d", i); W.lDiv[static_cast<std::size_t>(i)] = f("SlDiv%d", i); }
	for (int i = 0; i < LRowsN; ++i) W.lTip[static_cast<std::size_t>(i)] = f("SlTip%d", i);
	W.pvBg = Find("SlPvBg"); W.pv = Find("SlPv");
	for (int c = 0; c < 8; ++c)
		for (int i = 0; i < PvTN; ++i) W.pvP[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = f("SlPv%d_%d", c, i);
	for (int c = 0; c < ColourCount; ++c) {
		for (int i = 0; i < PvHN; ++i) W.pvH[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = fc("SlPvH%s_%d", c, i);
		for (int i = 0; i < PvUN; ++i) W.pvU[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = fc("SlPvU%s_%d", c, i);
		for (int i = 0; i < LUN; ++i) W.lU[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = fc("SlU%s_%d", c, i);
	}
	for (int k = 0; k < 2; ++k) {
		const int bw = k == 0 ? 1116 : 880;
		auto& b = W.lB[static_cast<std::size_t>(k)];
		for (int i = 0; i < 15; ++i) b.h100[static_cast<std::size_t>(i)] = f("SlB%d_100_%d", bw, i);
		static const int Bits[7] = {64, 32, 16, 8, 4, 2, 1};
		for (int i = 0; i < 7; ++i) b.bits[static_cast<std::size_t>(i)] = f("SlB%d_%d", bw, Bits[i]);
	}
	for (int c = 0; c < XN; ++c)
		for (int k = 0; k < XPoolN(c); ++k) W.lP[static_cast<std::size_t>(c)].push_back(f("SlX%d_%d", c, k));
	many(W.barLet.all, "SsBarK%d", 32); many(W.popLet.all, "SsPInK%d", 32); many(W.gridLet.all, "SgBoxK%d", 32);
	many(W.mLet.all, "SlMK%d", 480); many(W.pvLet.all, "SlPvK%d", 288); many(W.uLine.all, "SlUK%d", 96); many(W.pvLine.all, "SlPvUK%d", 72); many(W.rowPic.all, "SlSelK%d", 12);
	W.ok = W.bg != None && W.grid != None && W.bar != None && W.gBox != None && W.gCell[SgN - 1] != None && W.gCnt[SgN - 1] != None && W.pLet.all.back() != None
		&& W.rLet.all.back() != None && W.nLet.all.back() != None && W.lB[1].bits[6] != None && W.lP[XN - 1].back() != None;
	return W.ok;
}

// ---- text widths (font tables x 1.3, like the stat book) --------------------------------------------------------------------
auto TextW(const std::string& t, const short* table, int pt) -> int {
	long sum = 0;
	for (unsigned char ch : t) sum += (ch >= 32 && ch < 127) ? table[ch - 32] : table[0];
	return static_cast<int>(sum * SkLargeFont::Pt(pt) * 1.3f / 1000.0f);
}
auto Fit(std::string t, int room, int pt, const short* table = FormalW) -> std::string {
	if (TextW(t, table, pt) <= room) return t;
	while (t.size() > 2 && TextW(t + "..", table, pt) > room) t.pop_back();
	return t + "..";
}

// ---- item sizes: compiled Items table (game thread, once) ---------------------------------------------------------------------
std::mutex SizeLock;
std::unordered_map<std::uint32_t, std::uint16_t> Sizes;   // code -> w | h << 8
std::atomic<int> SizeState {0};                             // 0 not loaded, 1 loading, 2 ready, 3 failed
std::string SizeInfo = "item sizes not loaded";

void __cdecl LoadSizes(const D2RL::PluginContext* context, void*) noexcept {
	D2RL::DataTables::TableView v {};
	v.structSize = D2RL::DataTables::TableViewSize;
	for (const auto bank : {D2RL::DataTables::Bank::Rotw, D2RL::DataTables::Bank::Lod, D2RL::DataTables::Bank::Classic}) {
		if (Tables->getTable(context, bank, D2RL::DataTables::TableId::Items, &v) == D2RL::DataTables::Result::Success && v.rows != nullptr && v.rowCount > 16) break;
		v.rows = nullptr;
	}
	if (v.rows == nullptr) { std::lock_guard<std::mutex> g(SizeLock); SizeInfo = "Items table not available"; SizeState = 3; return; }
	const auto* base = static_cast<const unsigned char*>(v.rows);
	auto row = [&](std::uint32_t i) { return base + static_cast<std::size_t>(i) * v.rowSize; };
	// weapons.txt rows 0..15 (vanilla): hax axe 2ax mpi wax lax bax btx gax gix wnd ywn bwn gwn clb scp
	static const std::uint8_t Wd[16] = {1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1};
	static const std::uint8_t Ht[16] = {3, 3, 3, 3, 3, 3, 3, 3, 4, 3, 2, 2, 2, 2, 3, 3};
	const std::uint32_t hax = D2RL::DataTables::MakeFourCC('h', 'a', 'x', ' '), axe = D2RL::DataTables::MakeFourCC('a', 'x', 'e', ' ');
	int codeOff = -1, wOff = -1, hOff = -1;
	for (std::uint32_t o = 0; o + 4 <= v.rowSize && codeOff < 0; ++o) {
		std::uint32_t a = 0, b = 0;
		std::memcpy(&a, row(0) + o, 4);
		std::memcpy(&b, row(1) + o, 4);
		if (a == hax && b == axe) codeOff = static_cast<int>(o);
	}
	for (std::uint32_t o = 0; o < v.rowSize && (wOff < 0 || hOff < 0); ++o) {
		bool w = wOff < 0, h = hOff < 0;
		for (std::uint32_t i = 0; i < 16 && (w || h); ++i) {
			if (row(i)[o] != Wd[i]) w = false;
			if (row(i)[o] != Ht[i]) h = false;
		}
		if (w) wOff = static_cast<int>(o);
		else if (h) hOff = static_cast<int>(o);
	}
	char line[200];
	std::snprintf(line, sizeof(line), "Items %u rows x %u: code @%d, invwidth @%d, invheight @%d", v.rowCount, v.rowSize, codeOff, wOff, hOff);
	std::unordered_map<std::uint32_t, std::uint16_t> m;
	if (codeOff >= 0 && wOff >= 0 && hOff >= 0) {
		for (std::uint32_t i = 0; i < v.rowCount; ++i) {
			std::uint32_t code = 0;
			std::memcpy(&code, row(i) + codeOff, 4);
			const std::uint8_t w = row(i)[wOff], h = row(i)[hOff];
			if (w >= 1 && w <= 4 && h >= 1 && h <= 4) m[code] = static_cast<std::uint16_t>(w | (h << 8));
		}
	}
	std::lock_guard<std::mutex> g(SizeLock);
	SizeInfo = std::string(line) + (m.empty() ? " - not found, 1x1 used" : " - ready (" + std::to_string(m.size()) + " codes)");
	Sizes = std::move(m);
	SizeState = 2;
}
void ItemSize(std::uint32_t code, int& w, int& h) {
	w = 1; h = 1;
	if (SizeState.load() == 0 && Tables != nullptr) {
		int expected = 0;
		if (SizeState.compare_exchange_strong(expected, 1) && threads->runOnGameThread(Ctx, LoadSizes, nullptr) != D2RL::Threads::Result::Success) SizeState = 0;
	}
	std::lock_guard<std::mutex> g(SizeLock);
	if (auto it = Sizes.find(code); it != Sizes.end()) { w = it->second & 0xFF; h = it->second >> 8; }
}

// ---- the index: every item of the personal stash and the shared pages -----------------------------------------------------------
struct Entry {
	D2RL::ItemHandle h = D2RL::InvalidItemHandle;
	bool shared = false;
	int page = 0;            // shared page 1..N, 0 = personal
	int x = 0, y = 0, w = 1, hh = 1, q = 0, sockets = 0;
	bool eth = false, plain = false;   // plain = normal / superior / low quality base item (row: base | Ethereal · Superior ... N Sockets)
	std::string name, base, tip, hay, grade;   // grade = "Superior", "Low Quality", "Crude", ... (plain items)
	int col = 0;                      // list colour (quality, or red for a name the tooltip draws red)
	int adv = 0, count = 0;           // 2 Socketables / 3 Materials (= the stash tab), stack size there (0 = unknown)
	int order = 0;                    // order inside the group (runes El..Zod, gems grade then colour, skulls grade)
	std::string slot;                 // the tab's slot widget (layout name) - for the marker
	std::uint64_t sign = 0;           // what the item is (Sign): the same handle with another sign is another item
	D2RL::Items::Quality quality = D2RL::Items::Quality::Normal;
	int read = 0, fails = 0;          // the item text: 0 not read yet, 1 from an earlier opening, 2 read
};
// Socketables / Materials items have no page; their groups sort before Personal (or after the last page)
constexpr int PageSoc = -2, PageMat = -1;
auto AdvOfCode(const char* c) -> int {   // runes rNN, gems g**, skulls sk* = Socketables; the rest (keys, organs, essences ...) Materials
	if (c[0] == 'r' && c[1] >= '0' && c[1] <= '9' && c[2] >= '0' && c[2] <= '9') return 2;
	if (c[0] == 'g' || (c[0] == 's' && c[1] == 'k')) return 2;
	return 3;
}
auto AdvOrder(const char* c) -> int {
	auto grade = [](char g) { return g == 'c' ? 0 : g == 'f' ? 1 : g == 's' || g == 'u' ? 2 : g == 'l' || g == 'z' ? 3 : g == 'p' ? 4 : 5; };
	if (c[0] == 'r' && c[1] >= '0' && c[1] <= '9') return (c[1] - '0') * 10 + (c[2] - '0');   // r01 El .. r33 Zod
	if (c[0] == 's' && c[1] == 'k') return 1000 + grade(c[2]);                                // skulls after the gems
	if (c[0] == 'g') return 100 + grade(c[1]) * 10 + static_cast<int>(std::string("vywgrbk").find(c[2]) + 1);   // grade, then amethyst topaz diamond emerald ruby sapphire skull
	return 0;   // Materials: by name
}
struct TipInfo { std::string name, base, tip, hay; int q = 0, col = -1; };
std::vector<Entry> Index;
std::vector<std::vector<int>> OnPage;      // page -> its items (places in Index); 0 = the personal stash
std::array<std::vector<int>, 4> OnAdv;     // the same for the tabs Socketables (2) and Materials (3)
std::vector<std::uint64_t> LastScan;       // every item with its place at the last look
int IndexMicros = 0, TipCalls = 0, TipsLeft = 0, TipsOld = 0;   // Left = items without a text yet, Old = texts from an earlier opening
std::size_t TipAt = 0;                     // where the reading goes on
auto ItemsOnAdv(int tab) -> const std::vector<int>& { return OnAdv[static_cast<std::size_t>(tab == 2 || tab == 3 ? tab : 0)]; }
auto ItemsOn(int page) -> const std::vector<int>& {
	static const std::vector<int> none;
	return page >= 0 && page < static_cast<int>(OnPage.size()) ? OnPage[static_cast<std::size_t>(page)] : none;
}

// D2R colour codes: U+E07E + code char (what getItemTooltip gives in 3.4), "\xC3\xBF" "c" + char (UTF-8 of 0xFF 'c' x), or the byte 0xFF 'c' x
auto StripCodes(const std::string& s) -> std::string {
	std::string o;
	o.reserve(s.size());
	for (std::size_t i = 0; i < s.size();) {
		const auto u = static_cast<unsigned char>(s[i]);
		if (u == 0xEE && i + 3 < s.size() && static_cast<unsigned char>(s[i + 1]) == 0x81 && static_cast<unsigned char>(s[i + 2]) == 0xBE) { i += 4; continue; }   // D2R 3.4: U+E07E + code
		if (u == 0xC3 && i + 3 < s.size() && static_cast<unsigned char>(s[i + 1]) == 0xBF && s[i + 2] == 'c') { i += 4; continue; }
		if (u == 0xFF && i + 2 < s.size() && s[i + 1] == 'c') { i += 3; continue; }
		o.push_back(s[i]);
		++i;
	}
	return o;
}
auto Lines(const std::string& s) -> std::vector<std::string> {
	std::vector<std::string> v;
	std::size_t a = 0;
	while (a <= s.size()) {
		std::size_t b = s.find('\n', a);
		if (b == std::string::npos) b = s.size();
		std::string l = s.substr(a, b - a);
		while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
		while (!l.empty() && l.front() == ' ') l.erase(l.begin());
		if (!l.empty()) v.push_back(l);
		a = b + 1;
	}
	return v;
}
auto Quality(D2RL::Items::Quality q) -> int {
	switch (q) {
		case D2RL::Items::Quality::Inferior: return 1;
		case D2RL::Items::Quality::Magic: return 2;
		case D2RL::Items::Quality::Rare: return 3;
		case D2RL::Items::Quality::Set: return 4;
		case D2RL::Items::Quality::Unique: return 5;
		case D2RL::Items::Quality::Crafted: return 6;
		default: return 0;
	}
}
// 3.4: getItemTooltip gives the lines bottom-up (name last), so they are reversed here.
auto MakeTip(D2RL::ItemHandle item, D2RL::Items::Quality quality) -> TipInfo {
	TipInfo t;
	std::string raw;
	if (ItemSvc != nullptr && D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceTooltipFieldEnd)) {
		std::vector<char> buf(2048);
		std::uint32_t need = 0;
		auto r = ItemSvc->getItemTooltip(Ctx, item, buf.data(), static_cast<std::uint32_t>(buf.size()), &need);
		if (r == D2RL::Items::Result::BufferTooSmall && need > buf.size() && need < 65536) {
			buf.resize(need);
			r = ItemSvc->getItemTooltip(Ctx, item, buf.data(), static_cast<std::uint32_t>(buf.size()), &need);
		}
		++TipCalls;
		if (r == D2RL::Items::Result::Success) raw = buf.data();
	}
	auto lines = Lines(StripCodes(raw));
	std::reverse(lines.begin(), lines.end());
	t.q = Quality(quality);
	bool runeword = false;
	if (ItemSvc != nullptr && D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceDetailsFieldEnd)) {
		D2RL::Items::ItemDetails d {};
		d.structSize = D2RL::Items::ItemDetailsSize;
		if (ItemSvc->getItemDetails(Ctx, item, &d, nullptr, 0) == D2RL::Items::Result::Success || d.statCount > 0) runeword = (d.flags & D2RL::Items::ItemDetailRuneword) != 0;
	}
	if (runeword) t.q = 5;
	if (!lines.empty()) t.name = lines[0];
	// " (99)" item-level suffix some mods add to the name line: dropped
	if (const auto p = t.name.rfind(" ("); p != std::string::npos && t.name.back() == ')' && p + 3 < t.name.size()
		&& std::all_of(t.name.begin() + static_cast<std::ptrdiff_t>(p) + 2, t.name.end() - 1, [](char ch) { return ch >= '0' && ch <= '9'; })) t.name.erase(p);
	const bool twoLines = runeword || t.q == 3 || t.q == 4 || t.q == 5 || t.q == 6;
	if (twoLines && lines.size() > 1) t.base = lines[1];
	// the tooltip for the hover: lines in reading order, colour codes kept (the game's tooltip draws them)
	{
		auto rl = Lines(raw);
		// a colour code holds over line breaks in the STORED order (bottom-up): give every line the code in force at its start
		// before the lines are turned round - else the blue of the property block lands on its last line only (fix,
		// Skorbis: preview affixes white, game tooltip blue). The name colour below reads the line's own codes.
		auto own = rl;
		{
			std::string inForce;
			for (auto& l : rl) {
				const std::string before = inForce;
				for (std::size_t i = 0; i < l.size();) {
					if (l.size() > i + 3 && l.compare(i, 3, "\xEE\x81\xBE") == 0) { inForce = l.substr(i, 4); i += 4; }
					else if (l.size() > i + 2 && static_cast<unsigned char>(l[i]) == 0xFF && l[i + 1] == 'c') { inForce = l.substr(i, 3); i += 3; }
					else if (l.size() > i + 3 && l.compare(i, 3, "\xC3\xBF" "c") == 0) { inForce = l.substr(i, 4); i += 4; }
					else ++i;
				}
				if (!before.empty()) l = before + l;   // the line's own codes come after it, so they still win
			}
		}
		std::reverse(rl.begin(), rl.end());
		std::reverse(own.begin(), own.end());
		for (const auto& l : rl) t.tip += (t.tip.empty() ? "" : "\n") + l;
		// the name line's colour code = the list colour (keys orange, quest items gold, shards red, ...); none = by quality
		if (!own.empty()) {
			// 3.4 puts several codes in front (shards: "L" then "1"): the LAST one before the text counts; "L" alone = keys
			const std::string& l0 = own[0];
			char code = 0;
			for (std::size_t i = 0;;) {
				if (l0.size() > i + 3 && l0.compare(i, 3, "\xEE\x81\xBE") == 0) { code = l0[i + 3]; i += 4; }
				else if (l0.size() > i + 2 && static_cast<unsigned char>(l0[i]) == 0xFF && l0[i + 1] == 'c') { code = l0[i + 2]; i += 3; }
				else if (l0.size() > i + 3 && l0.compare(i, 3, "\xC3\xBF" "c") == 0) { code = l0[i + 3]; i += 4; }
				else break;
			}
			switch (code) {
				case 'L': case 'J': t.col = 6; break;   // orange (keys; J = rune names)
				case '0': t.col = 0; break;        // white
				case '1': t.col = XRed; break;     // red
				case '2': case ':': t.col = 4; break;   // green (set)
				case '3': t.col = 2; break;        // blue (magic)
				case '4': case '7': t.col = 5; break;   // gold (unique, runeword)
				case '5': t.col = 1; break;        // grey
				case '8': t.col = 6; break;        // orange (crafted, keys)
				case '9': t.col = 3; break;        // yellow (rare)
				default: break;
			}
		}
	}
	std::string hay;
	for (const auto& l : lines) hay += SkModel::Lower(l) + "\n";
	t.hay = hay;
	return t;
}

auto __cdecl OnItem(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* it, void* user) noexcept -> D2RL::Inventory::IterationAction {
	if (it != nullptr) static_cast<std::vector<D2RL::Items::ItemInfo>*>(user)->push_back(*it);
	return D2RL::Inventory::IterationAction::Continue;
}
void Mix(std::uint64_t& h, std::uint64_t v) { h = (h ^ v) * 0x9E3779B97F4A7C15ULL; h ^= h >> 29; }
auto Sign(const D2RL::Items::ItemInfo& it) -> std::uint64_t {   // everything the item text comes from, not the place
	std::uint64_t h = it.handle;
	for (const std::uint64_t v : {static_cast<std::uint64_t>(it.code), static_cast<std::uint64_t>(it.runtimeId), static_cast<std::uint64_t>(it.quality), static_cast<std::uint64_t>(it.itemLevel),
			static_cast<std::uint64_t>(static_cast<std::uint32_t>(it.quantity)), static_cast<std::uint64_t>(static_cast<std::uint32_t>(it.qualityRecordId)), static_cast<std::uint64_t>(it.generationSeed),
			static_cast<std::uint64_t>(it.itemSeed), static_cast<std::uint64_t>(it.stateFlags), static_cast<std::uint64_t>(it.socketCount), static_cast<std::uint64_t>(it.socketedItemCount)}) Mix(h, v);
	for (const auto id : it.prefixIds) Mix(h, id);
	for (const auto id : it.suffixIds) Mix(h, id);
	return h;
}

// the texts of one item, from its tooltip
void ReadTip(Entry& e) {
	TipInfo t = MakeTip(e.h, e.quality);
	if (t.name.empty() && ++e.fails < 3) return;   // not now: asked again
	(e.read == 0 ? TipsLeft : TipsOld) -= 1;
	e.read = 2;
	if (t.name.empty()) return;
	e.q = t.q; e.name = std::move(t.name); e.base = std::move(t.base); e.tip = std::move(t.tip); e.hay = std::move(t.hay);
	e.grade.clear();
	e.col = t.col >= 0 ? t.col : e.q;
	e.plain = e.q != 5 && (e.quality == D2RL::Items::Quality::Normal || e.quality == D2RL::Items::Quality::Superior || e.quality == D2RL::Items::Quality::Inferior);   // runewords are named
	if (e.plain && e.base.empty()) {   // "Superior Thresher" -> Thresher | Superior
		for (const char* g : {"Superior ", "Low Quality ", "Crude ", "Cracked ", "Damaged "}) {
			const std::string gs = g;
			if (e.name.rfind(gs, 0) == 0) { e.grade = gs.substr(0, gs.size() - 1); e.name = e.name.substr(gs.size()); break; }
		}
	}
}
// A full stash has thousands of items, so their texts are read a few milliseconds at a time: the page that is shown first, then the items without a
// text, then those from an earlier opening again (another character can see another text). true = a list may look different now.
auto ReadTips(int shownPage) -> bool {
	if (TipsLeft <= 0 && TipsOld <= 0) return false;
	const int want = TipsLeft > 0 ? 0 : 1;
	const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(want == 0 ? 8 : 3);
	int asked = 0;
	const auto done = [&] { return ++asked % 4 == 0 && std::chrono::steady_clock::now() > until; };
	for (const int i : ItemsOn(shownPage)) if (auto& e = Index[static_cast<std::size_t>(i)]; e.read == want) { ReadTip(e); if (done()) return true; }
	for (std::size_t n = 0; n < Index.size() && (want == 0 ? TipsLeft : TipsOld) > 0; ++n) {
		if (TipAt >= Index.size()) TipAt = 0;
		if (auto& e = Index[TipAt++]; e.read == want) { ReadTip(e); if (done()) break; }
	}
	return asked > 0;
}

// Looks at every item of the stash. true = something is not as it was at the last look: only then the index is made again, and every item that is
// still the same keeps its texts.
auto BuildIndex() -> bool {
	const auto t0 = std::chrono::steady_clock::now();
	const auto took = [&] { IndexMicros = static_cast<int>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count()); };
	const auto clear = [] { const bool had = !Index.empty(); Index.clear(); OnPage.clear(); OnAdv = {}; LastScan.clear(); TipsLeft = TipsOld = 0; return had; };
	if (InvSvc == nullptr) return false;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (InvSvc->getLocalPlayer(Ctx, &player) != D2RL::Inventory::Result::Success) return clear();
	static std::vector<D2RL::Items::ItemInfo> list;   // keeps its room
	list.clear();
	const D2RL::Inventory::ItemFilter f {D2RL::Inventory::ItemFilterSize, 0,
		D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::PersonalStash) | D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::SharedStash), 0};
	(void)InvSvc->forEachInventoryItem(Ctx, player, &f, OnItem, &list);
	std::vector<std::uint64_t> scan;
	scan.reserve(list.size() * 2 + 1);
	scan.push_back(static_cast<std::uint64_t>(SizeState.load()));   // the item sizes come a moment later
	for (const auto& it : list) {
		const std::uint64_t sign = Sign(it);
		std::uint64_t place = static_cast<std::uint64_t>(it.container);
		for (const std::uint64_t v : {static_cast<std::uint64_t>(it.sharedStashPage), static_cast<std::uint64_t>(static_cast<std::uint32_t>(it.inventoryPage)),
				static_cast<std::uint64_t>(static_cast<std::uint32_t>(it.x)), static_cast<std::uint64_t>(static_cast<std::uint32_t>(it.y))}) Mix(place, v);
		if (it.container == D2RL::Items::ItemContainer::SharedStash && it.sharedStashPage == 0xFFFFFFFFu) Mix(place, static_cast<std::uint64_t>(static_cast<std::uint32_t>(SkorbisStackCount(it.runtimeId))));
		scan.push_back(sign);
		scan.push_back(place);
	}
	if (scan == LastScan) { took(); return false; }
	std::unordered_map<std::uint64_t, std::size_t> before;
	before.reserve(Index.size());
	for (std::size_t i = 0; i < Index.size(); ++i) before.emplace(Index[i].sign, i);
	std::vector<Entry> idx;
	idx.reserve(list.size());
	OnPage.clear();
	OnAdv = {};
	TipsLeft = TipsOld = 0;
	for (std::size_t n = 0; n < list.size(); ++n) {
		const auto& it = list[n];
		const std::uint64_t sign = scan[1 + n * 2];
		bool shared = it.container == D2RL::Items::ItemContainer::SharedStash;
		if (!shared && it.container != D2RL::Items::ItemContainer::PersonalStash) continue;
		const bool slot = shared && it.sharedStashPage == 0xFFFFFFFFu;   // Socketables / Materials slots (SharedStash, inventoryPage 4, no page, x = slot index)
		if (slot && it.inventoryPage != 4) continue;
		if (shared && !slot && it.sharedStashPage >= static_cast<std::uint32_t>(StashPages::Most)) continue;
		Entry e;
		if (const auto old = before.find(sign); old != before.end()) { e = std::move(Index[old->second]); before.erase(old); }
		e.h = it.handle;
		e.sign = sign;
		e.quality = it.quality;
		e.shared = shared && !slot;
		e.page = e.shared ? static_cast<int>(it.sharedStashPage) + 1 : 0;   // sharedStashPage starts at 0
		e.adv = 0;
		if (slot) {
			char code[5] = {static_cast<char>(it.code & 0xFF), static_cast<char>((it.code >> 8) & 0xFF), static_cast<char>((it.code >> 16) & 0xFF), static_cast<char>((it.code >> 24) & 0xFF), 0};
			for (int k = 3; k >= 0 && (code[k] == ' ' || code[k] == 0); --k) code[k] = 0;
			e.adv = AdvOfCode(code);
			e.page = e.adv == 2 ? PageSoc : PageMat;
			e.count = SkorbisStackCount(it.runtimeId);
			e.order = AdvOrder(code);
			e.slot = (e.adv == 2 && code[0] == 'r' ? "s_" : "") + std::string(code);   // runes: our s_rNN slots in the gems block (mod.js)
		} else { e.count = e.order = 0; e.slot.clear(); }
		e.x = it.x; e.y = it.y;
		ItemSize(it.code, e.w, e.hh);
		e.sockets = static_cast<int>(it.socketCount);
		e.eth = (it.stateFlags & D2RL::Items::ItemStateEthereal) != 0;
		if (e.read == 0) ++TipsLeft; else if (e.read == 1) ++TipsOld;
		const int at = static_cast<int>(idx.size());
		if (e.adv != 0) OnAdv[static_cast<std::size_t>(e.adv)].push_back(at);
		else {
			if (e.page >= static_cast<int>(OnPage.size())) OnPage.resize(static_cast<std::size_t>(e.page) + 1);
			OnPage[static_cast<std::size_t>(e.page)].push_back(at);
		}
		idx.push_back(std::move(e));
	}
	Index = std::move(idx);
	LastScan = std::move(scan);
	took();
	return true;
}

// ---- state -------------------------------------------------------------------------------------------------------------------
enum Owner { ONone = 0, OBar = 1, OGrid = 2, OPop = 3, ONote = 4 };
std::atomic<int> Typing {ONone};
bool PopupOpen = false, PopupPinned = false, PopupHush = false, Shown = false;   // Pinned: opened by a click (or used since), it stays; else the mouse opened it and it goes with the mouse. Hush: just closed by a click on the bar
int Tab = -1, CurPage = 0, Pages = 0;     // Tab 0 personal, 1 shared, 2 other
bool PagesExact = false;   // Pages is the real count, not a guess
// the three search places, each with its own text, list lines and scroll
enum PlaceId { PGrid = 0, PBar = 1, PPop = 2 };
struct LLine { int kind; int page; int res; };   // kind: 0 "Pages" heading, 1 page row, 2 group heading (page, 0 = personal), 3 item row, 4 "still reading" heading, 5 "only the first ones" heading (page = all of them)
auto IsHead(const LLine& l) -> bool { return l.kind != 1 && l.kind != 3; }
struct Place { std::string q; int scroll = 0; bool open = false; std::vector<LLine> lines; bool any = false; };
std::array<Place, 3> Pl;
int DimPlace = -1;                         // whose item search dims the grid / marks (the last one typed in)
auto PlaceOf(int owner) -> int { return owner == OGrid ? PGrid : owner == OBar ? PBar : owner == OPop ? PPop : -1; }
auto PlaceMode(int p) -> int { return p == PGrid ? Cfg.gridMode : p == PBar ? Cfg.barMode : Cfg.popOn ? Cfg.popMode : 0; }
int GridScroll = 0, PageScroll = 0, LastCur = -1;
struct Mark { bool on = false; D2RL::ItemHandle h = D2RL::InvalidItemHandle; bool shared = false; int page = 0, x = 0, y = 0, w = 1, hh = 1; } Marked;
int JumpTarget = -1, JumpTries = 0, JumpWaits = 0;   // -1 none, 0 personal, 1..N shared page, JumpSoc / JumpMat; tries = polls without a step forward
std::string JumpInfo = "none";
// scroll bars that the mouse can drag: 0 the page grid, 1 the open list or the page cells of the pop-up
struct ScrollBar : StashPages::Bar { int* at = nullptr; };
std::array<ScrollBar, 2> Bars {};
int DragBar = -1;
float DragGrab = 0;                                  // where the knob is held
std::atomic<bool> Dragging {false}, Jumping {false};   // for the input thread
constexpr int JumpSoc = 1000002, JumpMat = 1000003;
auto JumpTab(int t) -> int { return t == 0 ? 0 : t == JumpSoc ? 2 : t == JumpMat ? 3 : 1; }
struct Note { std::string text; Rgb colour = NoteGold; };
std::map<int, Note> Notes;
struct Editor { bool open = false, fresh = false; int page = 0, x = 0, y = 0; std::string text; } Ed;   // its colour: Pick.now

// hit areas of the last refresh (local units)
struct Hit { int x0, y0, x1, y1, kind, arg; };   // kind: 0 item row (arg = Index pos), 1 grid cell (page), 2 popup page (page), 3 page row (page)
std::vector<Hit> Hits;
float MouseX = -1, MouseY = -1;               // last mouse position (local units, UI thread copy)

// areas the window procedure needs (written on the UI thread)
struct LArea { bool on = false; int x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
struct Areas {
	D2RL::Widgets::ScreenRect bg {};
	bool open = false, grid = false, gridBox = false, bar = false, belt = false, nav = false, popup = false, pinned = false, note = false, escUse = false;   // nav = the page bar with its arrows is there
	int noteX = 0, noteY = 0;
	std::array<LArea, 3> list {};
	LArea pv {};    // the preview box
	std::array<bool, GCols * GRows> dim {};   // grid cells the search darkens
	float dimLight = 1.0f;                    // what is left of an effect there
	LArea keys {};  // the letters to pick with a controller
	LArea pop {};   // the pop-up's box + page cells (its result list is list[PPop])
} Ar;
std::mutex ArLock;
std::atomic<bool> DialogUp {false};   // a dialog of the game lies over the stash (gold): mouse and keys are the game's
auto PadKeysArea() -> LArea;   // stash_pad.inc

// marked item on screen (overlay)
struct MarkScreen {
	bool on = false; float l = 0, t = 0, r = 0, b = 0, unit = 1, gl = 0, gt = 0, gr = 0, gb = 0;   // g* = the stash grid
	std::vector<std::array<float, 4>> frames;   // the OTHER matching items (faint still frame, SelFxMatchFrame)
} MarkScr;
std::mutex MarkLock;
std::atomic<D2RL::ItemHandle> HoverItem {D2RL::InvalidItemHandle};   // stash item under the cursor (HoverUpdate, TipUp)

// the 40 colours a note could have once, saved as their number: never change them
constexpr Rgb OldColours[] = {
	{215, 215, 215}, {199, 179, 119}, {0, 255, 0}, {255, 255, 100}, {110, 110, 255}, {255, 168, 0}, {220, 90, 70}, {110, 110, 110},
	{255, 140, 140}, {255, 190, 120}, {255, 235, 160}, {180, 240, 140}, {140, 230, 200}, {150, 215, 255}, {180, 170, 255}, {230, 160, 255},
	{230, 60, 60}, {240, 130, 30}, {230, 200, 40}, {90, 200, 60}, {40, 190, 160}, {60, 150, 240}, {120, 100, 240}, {200, 80, 220},
	{150, 30, 30}, {160, 80, 20}, {150, 130, 30}, {40, 120, 40}, {20, 110, 100}, {30, 80, 160}, {70, 50, 150}, {120, 40, 130},
	{255, 255, 255}, {170, 170, 170}, {120, 120, 120}, {80, 80, 80}, {160, 130, 90}, {120, 95, 60}, {196, 156, 100}, {240, 220, 180}};
auto LoadNotes() -> void {
	Notes.clear();
	for (int p = 1; p <= StashPages::Most; ++p) {
		const std::string v = SkorbisCfg(NoteSect, ("page_" + std::to_string(p)).c_str(), "");
		if (v.empty()) continue;
		const auto bar = v.find('|');
		Note n;
		if (bar != std::string::npos) {   // "r,g,b|text"; older ones "number|text"
			const std::string colour = v.substr(0, bar);
			if (!SkModel::Rgb(colour, n.colour)) n.colour = OldColours[static_cast<std::size_t>(std::clamp(std::atoi(colour.c_str()), 0, static_cast<int>(std::size(OldColours)) - 1))];
			n.text = v.substr(bar + 1);
		}
		else n.text = v;
		if (!n.text.empty()) Notes[p] = n;
	}
}

// Once: the page notes + colours of Unique OC's Stash Page Grid (stash-page-grid.toml next to our toml: [stash_notes] tab_N =
// "text", [stash_colors] tab_N_color = "#RRGGBB") -> ours; pages that already have a note keep ours.
auto Hex(const std::string& v, int& r, int& g, int& b) -> bool {
	if (v.size() != 7 || v[0] != '#') return false;
	const long x = std::strtol(v.c_str() + 1, nullptr, 16);
	r = static_cast<int>((x >> 16) & 255); g = static_cast<int>((x >> 8) & 255); b = static_cast<int>(x & 255);
	return true;
}
std::string ImportInfo = "not run";
void ImportTheirNotes() {
	if (SkorbisCfg(Sect, "notes_imported", "") == "1") { ImportInfo = "done before"; return; }
#ifdef _WIN32
	if (Ctx == nullptr || Ctx->pluginConfigPath == nullptr) { ImportInfo = "no config path"; return; }
	std::wstring path = Ctx->pluginConfigPath;
	const auto slash = path.find_last_of(L"\\/");
	path = (slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1)) + L"stash-page-grid.toml";
	FILE* fp = nullptr;
	if (_wfopen_s(&fp, path.c_str(), L"rb") != 0 || fp == nullptr) { ImportInfo = "no stash-page-grid.toml"; (void)SkorbisCfgSet(Sect, "notes_imported", "1"); return; }
	std::string text;
	char buf[4096];
	for (std::size_t got; (got = std::fread(buf, 1, sizeof(buf), fp)) > 0;) text.append(buf, got);
	std::fclose(fp);
	std::map<int, std::string> notes;
	std::map<int, std::string> colours;
	std::string section;
	for (const auto& raw : Lines(text)) {
		if (raw.front() == '[') { section = raw.substr(1, raw.find(']') - 1); continue; }
		const auto eq = raw.find('=');
		if (eq == std::string::npos || raw.rfind("tab_", 0) != 0) continue;
		std::string key = raw.substr(0, eq), val = raw.substr(eq + 1);
		while (!key.empty() && key.back() == ' ') key.pop_back();
		while (!val.empty() && val.front() == ' ') val.erase(val.begin());
		if (val.size() >= 2 && val.front() == '"') val = val.substr(1, val.find('"', 1) - 1);
		const int page = std::atoi(key.c_str() + 4);
		if (page < 1 || page > StashPages::Most || val.empty()) continue;
		if (section == "stash_notes" && key.find('_', 4) == std::string::npos) notes[page] = val.substr(0, 18);
		else if (key.size() > 6 && key.compare(key.size() - 6, 6, "_color") == 0) colours[page] = val;
	}
	int n = 0;
	for (const auto& [page, note] : notes) {
		const std::string k = "page_" + std::to_string(page);
		if (!SkorbisCfg(NoteSect, k.c_str(), "").empty()) continue;
		Rgb c = NoteGold;
		if (auto it = colours.find(page); it != colours.end()) (void)Hex(it->second, c.r, c.g, c.b);
		(void)SkorbisCfgSet(NoteSect, k.c_str(), SkModel::RgbText(c) + "|" + note);
		++n;
	}
	(void)SkorbisCfgSet(Sect, "notes_imported", "1");
	ImportInfo = std::to_string(n) + " notes imported from stash-page-grid.toml";
	Log(ImportInfo);
#endif
}

auto Trimmed(const std::string& s) -> std::string {
	std::string q = SkModel::Lower(s);
	while (!q.empty() && q.front() == ' ') q.erase(q.begin());
	while (!q.empty() && q.back() == ' ') q.pop_back();
	return q;
}
auto Words(const std::string& s) -> std::vector<std::string> {
	std::vector<std::string> words;
	std::string cur;
	for (char ch : SkModel::Lower(s) + " ") {
		if (ch == ' ') { if (!cur.empty()) words.push_back(cur); cur.clear(); }
		else cur.push_back(ch);
	}
	return words;
}
auto ItemsActive(const std::string& s) -> bool {
	int letters = 0;
	for (char ch : s) letters += ch != ' ' ? 1 : 0;
	return letters >= Cfg.minLetters;
}
auto Matches(const Entry& e, const std::vector<std::string>& words) -> bool {
	for (const auto& w : words) if (e.hay.find(w) == std::string::npos) return false;
	return !words.empty();
}
// the place whose item search dims the grid and draws the marker (none when its text is too short)
auto DimWords() -> std::vector<std::string> {
	if (DimPlace < 0 || (PlaceMode(DimPlace) & MItems) == 0 || !ItemsActive(Pl[static_cast<std::size_t>(DimPlace)].q)) return {};
	return Words(Pl[static_cast<std::size_t>(DimPlace)].q);
}

constexpr std::size_t MostHits = 300;   // item rows in a list
// one place's list: "Pages" heading + page rows (both mode), then items grouped by page (Personal first)
void RunPlace(int p) {
	auto& P = Pl[static_cast<std::size_t>(p)];
	P.lines.clear();
	P.any = false;
	const int mode = PlaceMode(p);
	const std::string q = Trimmed(P.q);
	if (q.empty() || mode == 0) return;
	if (mode & MPages) {
		std::vector<int> pages;
		for (int n = 1; n <= Pages; ++n) {
			const auto it = Notes.find(n);
			if (std::to_string(n).find(q) != std::string::npos || (it != Notes.end() && SkModel::Lower(it->second.text).find(q) != std::string::npos)) pages.push_back(n);
		}
		if (!pages.empty() && (mode & MItems)) P.lines.push_back({0, 0, -1});
		for (int n : pages) P.lines.push_back({1, n, -1});
	}
	if ((mode & MItems) && ItemsActive(P.q)) {
		const auto words = Words(P.q);
		std::vector<int> res;
		for (int i = 0; i < static_cast<int>(Index.size()); ++i) {
			const auto& e = Index[static_cast<std::size_t>(i)];
			if (e.adv == 0 && !e.shared && !Cfg.personal) continue;
			if ((e.adv == 2 && !Cfg.soc) || (e.adv == 3 && !Cfg.mat)) continue;
			if (Matches(e, words)) res.push_back(i);
		}
		std::stable_sort(res.begin(), res.end(), [](int a, int b) {
			const auto& x = Index[static_cast<std::size_t>(a)];
			const auto& y = Index[static_cast<std::size_t>(b)];
			// Socketables (-2), Materials (-1) first (or after the last page), then Personal (0), then the shared pages
			auto key = [](int pg) { return pg < 0 && !Cfg.advFirst ? 1000000 + pg : pg; };
			if (x.page != y.page) return key(x.page) < key(y.page);
			if (x.page < 0) return x.order != y.order ? x.order < y.order : x.name < y.name;
			if (x.y != y.y) return x.y < y.y;
			return x.x < y.x;
		});
		const std::size_t all = res.size();
		if (all > MostHits) res.resize(MostHits);
		if (TipsLeft > 0) P.lines.push_back({4, 0, -1});
		int last = -1000;   // not -1 = PageMat (the Materials heading was missing when it came first)
		for (int r : res) {
			const int pg = Index[static_cast<std::size_t>(r)].page;
			if (pg != last) { P.lines.push_back({2, pg, -1}); last = pg; }
			P.lines.push_back({3, pg, r});
		}
		if (all > MostHits) P.lines.push_back({5, static_cast<int>(all), -1});
	}
	for (const auto& l : P.lines) if (l.kind == 1 || l.kind == 3) P.any = true;
	P.scroll = std::clamp(P.scroll, 0, (std::max)(0, static_cast<int>(P.lines.size()) - 1));
}
void RunAll(int but = -1) { for (int p = 0; p < 3; ++p) if (p != but) RunPlace(p); }

// ---- drawing ---------------------------------------------------------------------------------------------------------------------
auto Hovered(int x0, int y0, int x1, int y1) -> bool { return MouseX >= x0 && MouseX < x1 && MouseY >= y0 && MouseY < y1; }

constexpr int NumPt = 26, NoteSmallPt = 21;
// Exocet in game = the font table x 1.3 + a little letter spacing per character (without it "Page 19|" and "...9011" drew
// short by ~2 units a letter). A refit was tried (1.351 + 0.28 + 9 gap): long preview lines joined better, but short
// matches in the result rows got gaps ("Wes ter n") - Skorbis: back to this one.
constexpr int ExSp = 2;
auto ExW(const std::string& t) -> int { return TextW(t, ExocetW, NumPt) + ExSp * static_cast<int>(t.size()); }
auto ExFit(std::string t, int room) -> std::string {
	if (ExW(t) <= room) return t;
	while (t.size() > 2 && ExW(t + "..") > room) t.pop_back();
	return t + "..";
}

// items per shared page (the page grid shows it too)
auto PageItems(int page) -> int { return page >= 1 && page <= Pages ? static_cast<int>(ItemsOn(page).size()) : 0; }

auto GridShown() -> bool { return Cfg.gridOn && !ChronicleOnly() && !PadThere.load() && (Cfg.gridAllTabs || Tab == 1); }
// A text in letters that are pictures (tools/gen_note_letters.py: nl26_ / nl21_ + the character): the size, the place and the way between two letters
// are the ones of the game's own text at that point size. right = the room; centred, or from the left edge.
void LetterText(Letters& l, const Rgb& colour, int pt, bool centred, const std::string& t, int x, int y, int room, int high) {
	constexpr int Pad = 6, PictureHigh = 48;
	const float em = pt == NumPt ? 35.1f : 27.3f, gap = pt == NumPt ? 0.2f : 0.75f, step = SkLetterStep(pt);
	const auto  wide = [&](unsigned char ch) { return static_cast<float>(ExocetW[ch >= 32 && ch < 127 ? ch - 32 : 0]) * em / 1000.0f; };
	float at = static_cast<float>(x);
	if (centred) {
		float sum = -gap;
		for (unsigned char ch : t) sum += wide(ch) * step + gap;
		at += (static_cast<float>(room) - sum) / 2;
	}
	char file[40];
	for (unsigned char ch : t) {
		if (ch > 32 && ch < 127 && l.n < l.all.size()) {
			std::snprintf(file, sizeof(file), "PANEL\\Skorbis\\nl%d_%02x", pt, ch);
			Picture(l.all[l.n++], file, static_cast<int>(std::lround(at)) - Pad, y + high / 2 - PictureHigh / 2, static_cast<int>(wide(ch) + 0.999f) + 2 * Pad, PictureHigh, colour);
		}
		at += wide(ch) * step + gap;
	}
}
void LettersEnd(Letters& l) {
	for (std::size_t k = l.n; k < l.all.size(); ++k) Vis(l.all[k], false);
	l.n = 0;
}
void TextsEnd(Texts& t) {
	for (std::size_t k = t.g; k < t.gold.size(); ++k) Vis(t.gold[k], false);
	for (std::size_t k = t.y; k < t.grey.size(); ++k) Vis(t.grey[k], false);
	t.g = t.y = 0;
}
void NoteText(Texts& t, Letters& l, const Rgb& colour, int pt, bool centred, const std::string& s, int x, int y, int w, int h) {
	if (colour == NoteGold && t.g < t.gold.size()) ShowText(t.gold[t.g++], s, x, y, w, h);
	else if (colour == NoteGrey && t.y < t.grey.size()) ShowText(t.grey[t.y++], s, x, y, w, h);
	else LetterText(l, colour, pt, centred, s, x, y, w, h);
}
void RowNote(const Rgb& colour, const std::string& t, int x, int y) { NoteText(W.gRow, W.rLet, colour, NumPt, false, t, x, y, ExW(t) + 40, LRowH); }

// typed text of a search box: highlight colour + caret; placeholder grey until the first click
auto HlIx() -> std::size_t { return Cfg.colour.Box(); }
auto OwnLetters() -> bool { return Cfg.colour.Own() && W.rowPic.all.back() != None; }   // the pictures are there
void HideTyped(const std::array<WH, ColourCount>& t, Letters& l) { for (WH h : t) Vis(h, false); LettersEnd(l); }
// the matched text in letters, bold = a second copy 2 units right (not when the letters would run out)
void OwnMatch(Letters& l, const std::string& m, int x, int y) {
	LetterText(l, Cfg.colour.rgb, NumPt, false, m, x, y, 0, LRowH);
	if (l.n + 8 * m.size() < l.all.size()) LetterText(l, Cfg.colour.rgb, NumPt, false, m, x + 2, y, 0, LRowH);
}
void OwnLine(Letters& l, const char* name, int x, int y, int w, int h, const Rgb& colour) {   // name = the picture without its width
	SkPieces(x, w, [&](int at, int size) { if (l.n < l.all.size()) Picture(l.all[l.n++], name + std::to_string(size), at, y, size, h, colour); });
}
void SearchBox(WH g, const std::array<WH, ColourCount>& t, Letters& l, WH x, int owner, const std::string& q, const char* hint, int tx, int y, int tw, int h, int xx) {
	const bool typing = Typing.load() == owner;
	const WH on = t[HlIx()];
	for (WH o : t) if (o != on) Vis(o, false);
	if (q.empty() && !typing) { Text(g, hint); Show(g, tx, y, tw, h); Vis(on, false); LettersEnd(l); Vis(x, false); return; }
	Vis(g, false);
	const std::string shown = ExFit(q, tw - 20) + (typing ? "_" : "");
	if (OwnLetters()) { Vis(on, false); LetterText(l, Cfg.colour.rgb, NumPt, false, shown, tx, y, tw, h); }
	else ShowText(on, shown, tx, y, tw, h);
	LettersEnd(l);
	if (!q.empty()) Show(x, xx, y, 40, h); else Vis(x, false);
}
// placeholders + no-match texts: Skorbis 2026-12-08
auto Hint(int mode) -> const char* { return mode == MItems ? "Search Items..." : mode == MPages ? "Search Pages..." : "Search Stash..."; }

// ---- the result list (one for all three places) -------------------------------------------------------------------------------
// colour pools: quality 0..6, detail grey, separator, highlight blue / orange, red, gold, highlight purple
std::array<int, XN> XNext {};
int HeadNext = 0, UNext = 0, TipNext = 0;
void XText(int c, const std::string& t, int x, int y, int h = LRowH) {
	c = std::clamp(c, 0, XN - 1);
	auto& v = W.lP[static_cast<std::size_t>(c)];
	auto& n = XNext[static_cast<std::size_t>(c)];
	if (n >= static_cast<int>(v.size())) return;
	ShowText(v[static_cast<std::size_t>(n++)], t, x, y, ExW(t) + 40, h);
}
void XEnd() {
	for (int c = 0; c < XN; ++c)
		for (int k = XNext[static_cast<std::size_t>(c)]; k < static_cast<int>(W.lP[static_cast<std::size_t>(c)].size()); ++k) Vis(W.lP[static_cast<std::size_t>(c)][static_cast<std::size_t>(k)], false);
	for (int k = HeadNext; k < LHeadN; ++k) { Vis(W.lHead[static_cast<std::size_t>(k)], false); Vis(W.lDiv[static_cast<std::size_t>(k)], false); }
	for (int k = UNext; k < LUN; ++k) for (auto& u : W.lU) Vis(u[static_cast<std::size_t>(k)], false);
	for (int k = TipNext; k < LRowsN; ++k) Vis(W.lTip[static_cast<std::size_t>(k)], false);
	LettersEnd(W.mLet);
	LettersEnd(W.uLine);
}
// the matched part: highlight colour, bold (a second copy 2 units right), underlined
void Match(const std::string& m, int x, int y) {
	const int under = y + LRowH / 2 + SkLargeFont::Room(14);
	if (OwnLetters()) OwnMatch(W.mLet, m, x, y);
	else {
		const int c = HlIx() == ColourOrange ? XHlO : HlIx() == ColourPurple ? XHlP : XHlB;
		XText(c, m, x, y);
		XText(c, m, x + 2, y);
	}
	if (Cfg.colour.Own()) OwnLine(W.uLine, "PANEL\\Skorbis\\sl_ln_", x, under, ExW(m) - ExSp, 2, Cfg.colour.rgb);
	else if (UNext < LUN) {
		const auto k = static_cast<std::size_t>(UNext++);
		for (std::size_t i = 0; i < ColourCount; ++i) if (i != HlIx()) Vis(W.lU[i][k], false);
		Show(W.lU[HlIx()][k], x, under, ExW(m) - ExSp, 2);
	}
}
// text with its first match of any word highlighted; returns x after it
auto Seg(int c, const std::string& t, int x, int y, const std::vector<std::string>& words) -> int {
	const std::string low = SkModel::Lower(t);
	std::size_t at = std::string::npos, len = 0;
	for (const auto& w : words) {
		const auto i = low.find(w);
		if (i != std::string::npos && (at == std::string::npos || i < at || (i == at && w.size() > len))) { at = i; len = w.size(); }
	}
	if (at == std::string::npos) { XText(c, t, x, y); return x + ExW(t); }
	const std::string a = t.substr(0, at), m = t.substr(at, len), b = t.substr(at + len);
	if (!a.empty()) XText(c, a, x, y);
	x += ExW(a);
	Match(m, x, y);
	x += ExW(m);
	if (!b.empty()) XText(c, b, x, y);
	return x + ExW(b);
}
// a page note in its colour, match highlighted
auto NoteSeg(const Rgb& col, const std::string& t, int x, int y, const std::string& q) -> int {
	const auto i = q.empty() ? std::string::npos : SkModel::Lower(t).find(q);
	if (i == std::string::npos) { RowNote(col, t, x, y); return x + ExW(t); }
	const std::string a = t.substr(0, i), m = t.substr(i, q.size()), b = t.substr(i + q.size());
	if (!a.empty()) RowNote(col, a, x, y);
	x += ExW(a);
	Match(m, x, y);
	x += ExW(m);
	if (!b.empty()) RowNote(col, b, x, y);
	return x + ExW(b);
}

auto Sockets(int n) -> std::string { return n <= 0 ? "" : std::to_string(n) + (n == 1 ? " Socket" : " Sockets"); }
// item row: named "name | Ethereal · N Sockets ........ base"; plain "base | Ethereal · Superior ........ N Sockets"
void ItemRow(const Entry& e, int x0, int y, int w, const std::vector<std::string>& words) {
	std::string det, right;
	auto add = [&](const std::string& s) { if (!s.empty()) det += (det.empty() ? "" : " \xC2\xB7 ") + s; };
	if (e.eth) add("Ethereal");
	if (e.plain) { add(e.grade); right = Sockets(e.sockets); }
	else { add(Sockets(e.sockets)); right = e.base; }
	const int x1 = x0 + w - 20;
	const int rw = right.empty() ? 0 : ExW(right);
	const int room = x1 - rw - (right.empty() ? 0 : 30) - (x0 + 16);
	std::string name = e.name;
	const int sepW = ExW(" | ");
	if (ExW(name) + (det.empty() ? 0 : sepW + ExW(det)) > room) det.clear();
	name = ExFit(name, room);
	int x = Seg(e.col, name, x0 + 16, y, words);
	if (e.count > 1) { XText(XDet, "x" + std::to_string(e.count), x + 12, y); x += 12 + ExW("x" + std::to_string(e.count)); }   // "Ber Rune x3"
	if (!det.empty()) {
		XText(XSep, "|", x + 10, y);
		x = Seg(XDet, det, x + sepW, y, words);
	}
	if (!right.empty()) (void)Seg(XDet, right, x1 - rw, y, words);
}
void PageRow(int n, int x0, int y, int w, const std::string& q) {
	const std::string num = std::to_string(n);
	const auto mi = num.find(q);
	int x = x0 + 16;
	if (mi == std::string::npos) { XText(XGold, "Page " + num, x, y); x += ExW("Page " + num); }
	else {
		const std::string pre = "Page " + num.substr(0, mi), post = num.substr(mi + q.size());
		XText(XGold, pre, x, y); x += ExW(pre);
		Match(num.substr(mi, q.size()), x, y); x += ExW(num.substr(mi, q.size()));
		if (!post.empty()) { XText(XGold, post, x, y); x += ExW(post); }
	}
	const auto note = Notes.find(n);
	if (note == Notes.end()) return;
	XText(XSep, "|", x + 10, y);
	x += ExW(" | ");
	(void)NoteSeg(note->second.colour, ExFit(note->second.text, x0 + w - 20 - x), x, y, q);
}

// draws place p's list in x..x+w from y (down) or ending at y (up); returns {top, bottom}; nothing drawn = {0, 0}
struct Span { int top = 0, bottom = 0; };
// the black 75 % background of a list: 100-high pieces, then the bits of the rest (exact height, no overlap); set -1 = hide all
void ListBg(int set, int x, int y, int h) {
	for (int k = 0; k < 2; ++k) {
		auto& b = W.lB[static_cast<std::size_t>(k)];
		int yy = y, left = k == set ? h : 0;
		for (WH piece : b.h100) { if (left >= 100) { Show(piece, x, yy); yy += 100; left -= 100; } else Vis(piece, false); }
		static const int Bits[7] = {64, 32, 16, 8, 4, 2, 1};
		for (int i = 0; i < 7; ++i) {
			WH piece = b.bits[static_cast<std::size_t>(i)];
			if (left >= Bits[i]) { Show(piece, x, yy); yy += Bits[i]; left -= Bits[i]; } else Vis(piece, false);
		}
	}
}
// preview of the hovered item row: its tooltip text (colour codes kept) in a black 75 % box beside the list
struct PvReq { bool on = false; int res = -1, rowY = 0, x0 = 0, x1 = 0, side = 1, place = 0; } Pv;   // side -1 = left of the list
constexpr int PvLine = 34, PvPad = 24;   // line height (normal look), padding
// colour codes for a TextBox: 3.4 tooltips give U+E07E + code, which a TextBox prints as text -> classic "ÿc" + code
auto PvText(const std::string& s) -> std::string {
	std::string o;
	o.reserve(s.size());
	for (std::size_t i = 0; i < s.size();) {
		if (i + 3 < s.size() && s.compare(i, 3, "\xEE\x81\xBE") == 0) { o += "\xC3\xBF" "c"; o.push_back(s[i + 3]); i += 4; continue; }
		o.push_back(s[i++]);
	}
	return o;
}
// colour code -> list colour (pools: 0..6 quality, XRed); -1 = unknown, keep the current one
auto CodeCol(char code) -> int {
	switch (code) {
		case 'L': case '8': case 'J': return 6;    // orange (keys, crafted; J = rune names)
		case '0': return 0;              // white
		case '1': return XRed;           // red
		case '2': case ':': return 4;    // green (set)
		case '3': return 2;              // blue (magic, values)
		case '4': case '7': return 5;    // gold (unique, runeword)
		case '5': return 1;              // grey
		case '9': return 3;              // yellow (rare)
		default: return -1;
	}
}
// one tooltip line -> (colour, text) pieces; col = the colour in force before the line
auto CodeSegs(const std::string& l, int col) -> std::vector<std::pair<int, std::string>> {
	std::vector<std::pair<int, std::string>> v;
	std::string cur;
	for (std::size_t i = 0; i < l.size();) {
		char code = 0;
		std::size_t n = 0;
		if (i + 3 < l.size() && l.compare(i, 3, "\xEE\x81\xBE") == 0) { code = l[i + 3]; n = 4; }
		else if (i + 2 < l.size() && static_cast<unsigned char>(l[i]) == 0xFF && l[i + 1] == 'c') { code = l[i + 2]; n = 3; }
		else if (i + 3 < l.size() && l.compare(i, 3, "\xC3\xBF" "c") == 0) { code = l[i + 3]; n = 4; }
		if (n == 0) { cur.push_back(l[i++]); continue; }
		if (!cur.empty()) { v.push_back({col, cur}); cur.clear(); }
		if (const int c = CodeCol(code); c >= 0) col = c;
		i += n;
	}
	v.push_back({col, cur});
	return v;
}
LArea PvArea;   // the preview box (panel units) while shown
LArea PopR;   // the pop-up's box + page cells: clicks, wheel, cursor filter (its result list is lists[PPop])
void DrawPreview() {
	int hn = 0, un = 0;   // match pieces + underlines used (the highlight colour's pools)
	auto hideFrom = [&](const std::array<int, 8>& pn) {
		for (std::size_t c = 0; c < 8; ++c) for (int i = pn[c]; i < PvTN; ++i) Vis(W.pvP[c][static_cast<std::size_t>(i)], false);
		for (std::size_t c = 0; c < ColourCount; ++c) {
			for (int i = c == HlIx() ? hn : 0; i < PvHN; ++i) Vis(W.pvH[c][static_cast<std::size_t>(i)], false);
			for (int i = c == HlIx() ? un : 0; i < PvUN; ++i) Vis(W.pvU[c][static_cast<std::size_t>(i)], false);
		}
		LettersEnd(W.pvLet);
		LettersEnd(W.pvLine);
	};
	PvArea = {};
	if (!Pv.on || !Cfg.itemText || Pv.res < 0 || Pv.res >= static_cast<int>(Index.size()) || Index[static_cast<std::size_t>(Pv.res)].tip.empty()) {
		Vis(W.pvBg, false); Vis(W.pv, false);
		hideFrom({});
		return;
	}
	const int PvLineH = SkLargeFont::Room(PvLine);
	const auto& e = Index[static_cast<std::size_t>(Pv.res)];
	const auto raw = Lines(e.tip);
	std::vector<std::string> lines;
	for (const auto& l : raw) lines.push_back(StripCodes(l));
	int tw = 0;
	for (const auto& l : lines) tw = (std::max)(tw, ExW(l));
	const int pw = tw + 2 * PvPad, ph = static_cast<int>(lines.size()) * PvLineH + 2 * PvPad;
	int px = Pv.side < 0 ? Pv.x0 - pw - 8 : Pv.x1 + 8;
	const bool pad = PadThere.load();
	const int right = pad ? 1655 : 1745;
	if (Pv.side > 0 && px + pw > right) px = right - pw;   // stays in the stash panel (the inventory panel would cover it)
	px = (std::max)(px, pad ? 94 : 4);
	const LArea letters = PadKeysArea();   // it ends above them
	const int py = std::clamp(Pv.rowY + LRowH / 2 - ph / 2, 160, (std::max)(160, (letters.on ? letters.y0 - 4 : pad ? 1555 : SgBottom) - ph));
	Show(W.pvBg, px, py, pw, ph);
	PvArea = {true, px, py, px + pw, py + ph};
	Vis(W.pv, false);
	// a TextBox prints colour codes as text: each line is drawn in pieces from the preview's colour pools, centred
	std::array<int, 8> pn {};
	int col = 0;
	const auto words = Words(Pl[static_cast<std::size_t>(std::clamp(Pv.place, 0, 2))].q);
	for (std::size_t i = 0; i < raw.size(); ++i) {
		int x = px + (pw - ExW(lines[i])) / 2;
		const int y = py + PvPad + static_cast<int>(i) * PvLineH - (LRowH - PvLineH) / 2;
		for (const auto& [c, t] : CodeSegs(raw[i], col)) {
			col = c;
			if (!t.empty()) {
				const auto k = static_cast<std::size_t>(c == XRed ? 7 : std::clamp(c, 0, 6));
				// the searched words inside the preview: highlight colour, bold (2nd copy 2 units right), underlined - as the rows
				const std::string low = SkModel::Lower(t);
				std::size_t from = 0;
				while (from < t.size()) {
					std::size_t at = std::string::npos, len = 0;
					for (const auto& w : words) {
						const auto i2 = w.empty() ? std::string::npos : low.find(w, from);
						if (i2 != std::string::npos && (at == std::string::npos || i2 < at || (i2 == at && w.size() > len))) { at = i2; len = w.size(); }
					}
					const std::string a = t.substr(from, (at == std::string::npos ? t.size() : at) - from);
					if (!a.empty()) {
						if (pn[k] < PvTN) ShowText(W.pvP[k][static_cast<std::size_t>(pn[k]++)], a, x, y, ExW(a) + 40, LRowH);
						x += ExW(a);
					}
					if (at == std::string::npos) break;
					const std::string m = t.substr(at, len);
					auto& hp = W.pvH[HlIx()];
					if (OwnLetters()) OwnMatch(W.pvLet, m, x, y);
					else for (int b = 0; b < 2; ++b) if (hn < PvHN) ShowText(hp[static_cast<std::size_t>(hn++)], m, x + 2 * b, y, ExW(m) + 40, LRowH);
					if (Cfg.colour.Own()) OwnLine(W.pvLine, "PANEL\\Skorbis\\sl_ln_", x, y + LRowH / 2 + SkLargeFont::Room(14), ExW(m) - ExSp, 2, Cfg.colour.rgb);
					else if (un < PvUN) {
						const auto u = static_cast<std::size_t>(un++);
						Show(W.pvU[HlIx()][u], x, y + LRowH / 2 + SkLargeFont::Room(14), ExW(m) - ExSp, 2);
					}
					x += ExW(m);
					from = at + len;
				}
			}
		}
	}
	hideFrom(pn);
}
// the marked item's row: hide every colour's pieces (but keep's)
void HideSel(std::size_t keep = ColourCount) {
	for (std::size_t c = 0; c < ColourCount; ++c) if (c != keep) for (WH h : {W.lSel[c].bg, W.lSel[c].t, W.lSel[c].b, W.lSel[c].l, W.lSel[c].r, W.lSel[c].arrow}) Vis(h, false);
	if (keep == ColourCount) LettersEnd(W.rowPic);
}
void OwnRow(int x, int y, int w) {   // the same in an own colour: dark area, four lines, arrow
	const auto deep = [&](float power, float most) {   // like the three hand made rows: darker and stronger
		const auto one = [&](int v) { return static_cast<int>(std::lround(std::pow(static_cast<float>(v) / 255.0f, power) * most)); };
		return Rgb {one(Cfg.colour.rgb.r), one(Cfg.colour.rgb.g), one(Cfg.colour.rgb.b)};
	};
	const Rgb dark = deep(1.8f, 48), line = deep(1.5f, 112);
	OwnLine(W.rowPic, "PANEL\\Skorbis\\sl_row_", x + 2, y, w - 4, LRowH, dark);
	OwnLine(W.rowPic, "PANEL\\Skorbis\\sl_ln_", x + 2, y, w - 4, 2, line);
	OwnLine(W.rowPic, "PANEL\\Skorbis\\sl_ln_", x + 2, y + LRowH - 2, w - 4, 2, line);
	const auto one = [&](const char* file, int l, int t, int wide, int high, const Rgb& c) { if (W.rowPic.n < W.rowPic.all.size()) Picture(W.rowPic.all[W.rowPic.n++], file, l, t, wide, high, c); };
	one("PANEL\\Skorbis\\sl_ln_v", x + 2, y, 2, LRowH, line);
	one("PANEL\\Skorbis\\sl_ln_v", x + w - 4, y, 2, LRowH, line);
	one("PANEL\\Skorbis\\sl_sel_arrow_r", x + 12, y + LRowH / 2 - 8, 10, 16, Cfg.colour.rgb);
}
auto DrawList(int p, int x0, int y, int w, int yLimit, bool up) -> Span {
	auto& P = Pl[static_cast<std::size_t>(p)];
	const auto& lines = P.lines;
	const std::string q = Trimmed(P.q);
	const auto words = Words(P.q);
	auto hOf = [](const LLine& l) { return IsHead(l) ? LHeadH : LRowH; };
	// how many lines fit from the scroll position (rows and headings each have their own widget count)
	const int room = up ? y - yLimit : yLimit - y;
	auto fitFrom = [&](int s) {
		int h = 8, rows = 0, heads = 0, n = 0;
		for (int li = s; li < static_cast<int>(lines.size()); ++li) {
			const auto& l = lines[static_cast<std::size_t>(li)];
			const bool head = IsHead(l);
			if (h + hOf(l) > room || (head ? heads >= LHeadN : rows >= LRowsN)) break;
			h += hOf(l); (head ? heads : rows)++; ++n;
		}
		return std::pair<int, int>(n, h);
	};
	int maxScroll = 0;
	while (maxScroll < static_cast<int>(lines.size()) && fitFrom(maxScroll).first < static_cast<int>(lines.size()) - maxScroll) ++maxScroll;
	P.scroll = std::clamp(P.scroll, 0, maxScroll);
	auto [count, height] = fitFrom(P.scroll);
	if (lines.empty()) height = LRowH + 8;
	const int top = up ? y - height : y;
	ListBg(w >= 1000 ? 0 : 1, x0, top, height);
	if (lines.empty()) {
		const int mode = PlaceMode(p);
		ShowText(W.lNone, (mode & MItems) && !ItemsActive(P.q) && mode != (MItems | MPages) ? "Type " + std::to_string(Cfg.minLetters) + (Cfg.minLetters == 1 ? " character or more" : " characters or more")
			: mode == MPages ? "No pages or notes matches" : mode == MItems ? "No items in stash matches" : "No matches found in stash", x0 + 16, top + 4, w - 32, LRowH);
	} else Vis(W.lNone, false);
	int yy = top + 4;
	bool hov = false, selShown = false;
	for (int li = P.scroll; li < P.scroll + count; ++li) {
		const auto& l = lines[static_cast<std::size_t>(li)];
		if (IsHead(l)) {
			const auto k = static_cast<std::size_t>(HeadNext++);
			ShowText(W.lHead[k], l.kind == 4 && TipsLeft <= 0 ? std::string("All items are read: move off the list to see all")
				: l.kind == 4 ? "Still reading: " + std::to_string(Index.size() - static_cast<std::size_t>((std::max)(TipsLeft, 0))) + " of " + std::to_string(Index.size()) + " items"
				: l.kind == 5 ? "The first " + std::to_string(MostHits) + " of " + std::to_string(l.page) + ", type more" : l.kind == 0 ? "Pages" : l.page == PageSoc ? "Socketables" : l.page == PageMat ? "Materials" : l.page == 0 ? "Personal" : "Shared " + std::to_string(l.page), x0 + 14, yy, w - 28, LHeadH - 4);
			Show(W.lDiv[k], x0 + 12, yy + LHeadH - 4, w - 24 - (maxScroll > 0 ? 14 : 0), 2);
			yy += LHeadH;
			continue;
		}
		const int rw = w - (maxScroll > 0 ? 14 : 0);
		// the marked item's row = tint + small arrow in the search colour, indented; it wins over the hover green
		const bool sel = l.kind == 3 && Marked.on && Index[static_cast<std::size_t>(l.res)].h == Marked.h;
		if (sel && Cfg.colour.Own()) {
			selShown = true;
			W.rowPic.n = 0;
			HideSel();
			OwnRow(x0, yy, rw);
			LettersEnd(W.rowPic);
		} else if (sel) {
			selShown = true;
			LettersEnd(W.rowPic);
			const auto& S = W.lSel[HlIx()];
			HideSel(HlIx());
			Show(S.bg, x0 + 2, yy, rw - 4, LRowH);
			Show(S.t, x0 + 2, yy, rw - 4, 2); Show(S.b, x0 + 2, yy + LRowH - 2, rw - 4, 2);
			Show(S.l, x0 + 2, yy, 2, LRowH); Show(S.r, x0 + rw - 4, yy, 2, LRowH);
			Show(S.arrow, x0 + 12, yy + LRowH / 2 - 8);
		}
		if (!hov && !sel && Hovered(x0, yy, x0 + rw, yy + LRowH)) {
			hov = true;
			Show(W.lHov, x0 + 2, yy, rw - 4, LRowH);
			Show(W.lHovT, x0 + 2, yy, rw - 4, 2); Show(W.lHovB, x0 + 2, yy + LRowH - 2, rw - 4, 2);
			Show(W.lHovL, x0 + 2, yy, 2, LRowH); Show(W.lHovR, x0 + rw - 4, yy, 2, LRowH);
		}
		if (l.kind == 1) { PageRow(l.page, x0, yy, rw, q); Hits.push_back({x0, yy, x0 + rw, yy + LRowH, 3, l.page}); }
		else {
			const auto& e = Index[static_cast<std::size_t>(l.res)];
			ItemRow(e, sel ? x0 + SelIndent : x0, yy, sel ? rw - SelIndent : rw, words);
			if (Hovered(x0, yy, x0 + rw, yy + LRowH)) Pv = {true, l.res, yy, x0, x0 + w, p == PGrid ? -1 : 1, p};
			Hits.push_back({x0, yy, x0 + rw, yy + LRowH, 0, l.res});
		}
		yy += LRowH;
	}
	if (!hov) for (WH h : {W.lHov, W.lHovT, W.lHovB, W.lHovL, W.lHovR}) Vis(h, false);
	if (!selShown) HideSel();
	if (maxScroll > 0) {
		const int gy0 = top + 4, gy1 = top + height - 4, kh = (std::max)(30, (gy1 - gy0) * count / static_cast<int>(lines.size()));
		Show(W.lGr, x0 + w - 12, gy0, 6, gy1 - gy0);
		Bars[1] = {{x0 + w - 14, x0 + w, gy0, gy1, kh, maxScroll}, &P.scroll};
		Show(W.lKn, x0 + w - 12, StashPages::Knob(Bars[1], P.scroll), 6, kh);
	} else { Vis(W.lGr, false); Vis(W.lKn, false); }
	return {top, top + height};
}
void HideList() {
	for (WH h : {W.lHov, W.lHovT, W.lHovB, W.lHovL, W.lHovR, W.lGr, W.lKn, W.lNone}) Vis(h, false);
	HideSel();
	ListBg(-1, 0, 0, 0);
}

std::vector<std::array<int, 4>> GridMatches;   // matching items on the shown grid except the marked one (cells x, y, w, h)
bool MarkOnGrid = false;
std::array<bool, GCols * GRows> GridDim {};   // the cells darkened now
auto ListOpen(int p) -> bool { return Pl[static_cast<std::size_t>(p)].open && !Trimmed(Pl[static_cast<std::size_t>(p)].q).empty() && PlaceMode(p) != 0; }

std::size_t DimNext = 0;   // dark pieces placed in this pass
void DimPiece(int x, int y, int w, int h) {
	if (w <= 0 || h <= 0 || DimNext >= static_cast<std::size_t>(DimN)) return;
	for (int l = 0; l < DimLayers; ++l) {
		const WH p = W.dim[static_cast<std::size_t>(l)][DimNext];
		if (DimMask[Cfg.dim10] & (1 << l)) Show(p, x, y, w, h); else Vis(p, false);
	}
	++DimNext;
}
void DimEnd() {
	for (auto& layer : W.dim) for (std::size_t i = DimNext; i < layer.size(); ++i) Vis(layer[i], false);
}
// what is left of the light on a darkened item
auto DimLight() -> float {
	float light = 1.0f;
	for (int l = 0; l < DimLayers; ++l) if (DimMask[Cfg.dim10] & (1 << l)) light *= 1.0f - static_cast<float>(DimAlpha[l]) / 255.0f;
	return light;
}

auto ShownPage() -> int { return Tab == 0 ? 0 : Tab == 1 && CurPage > 0 ? CurPage : -1; }   // for ItemsOn
void DrawGrid() {
	// which items are on the shown grid (Personal tab = personal stash, Shared tab = the current page)
	std::array<bool, GCols * GRows> dim {};
	bool markShown = false;
	GridMatches.clear();
	const bool gridShown = Tab == 0 || Tab == 1;
	if (gridShown) {
		const auto words = DimWords();
		const bool active = Cfg.dim && !words.empty();
		// Skorbis 2026-12-08: the WHOLE page darkens - empty cells too - except the matching items
		if (active) dim.fill(true);
		for (const int i : ItemsOn(ShownPage())) {
			const auto& e = Index[static_cast<std::size_t>(i)];
			if (Marked.on && e.h == Marked.h) { markShown = true; Marked.x = e.x; Marked.y = e.y; Marked.w = e.w; Marked.hh = e.hh; }
			if (!active || !Matches(e, words)) continue;
			if (!(Marked.on && e.h == Marked.h)) GridMatches.push_back({e.x, e.y, e.w, e.hh});
			for (int yy = e.y; yy < e.y + e.hh && yy < GRows; ++yy)
				for (int xx = e.x; xx < e.x + e.w && xx < GCols; ++xx)
					if (xx >= 0 && yy >= 0) dim[static_cast<std::size_t>(yy * GCols + xx)] = false;
		}
	}
	// the page stays dark WHILE searching - also with a result list open (the list's own
	// background lies above the dim cells)
	for (int y = 0; y < GRows; ++y)
		for (int x = 0; x < GCols;) {   // one piece per run of dark cells
			int n = 0;
			while (x + n < GCols && dim[static_cast<std::size_t>(y * GCols + x + n)]) ++n;
			DimPiece(GX + x * Cell, GY + y * Cell, n * Cell, Cell);
			x += n + 1;
		}
	// no dark fill under the marked item - the stash grid lines stay visible
	MarkOnGrid = markShown;
	GridDim = dim;
}

// a Socketables / Materials slot on screen: the slot widget of the tab (layout name; runes = our s_rNN, else rNN)
auto Visible(WH h) -> bool;
auto SlotRect(const std::string& slot, D2RL::Widgets::ScreenRect& r) -> bool {
	for (const std::string& nm : {slot, slot.rfind("s_", 0) == 0 ? slot.substr(2) : std::string()}) {
		if (nm.empty()) continue;
		auto it = SlotH.find(nm);
		if (it == SlotH.end()) {
			WH h = None;
			if (widgets->findWidget(Ctx, W.root, nm.c_str(), &h) != D2RL::Widgets::Result::Success) h = None;
			it = SlotH.emplace(nm, h).first;
		}
		if (it->second == None || !Visible(it->second)) continue;
		if (widgets->getWidgetScreenRect(Ctx, it->second, &r) == D2RL::Widgets::Result::Success && r.width > 1) return true;
	}
	return false;
}
void AdvMarks(MarkScreen& ms, const std::array<LArea, 3>& lists) {
	D2RL::Widgets::ScreenRect bg {};
	{ std::lock_guard<std::mutex> g(ArLock); bg = Ar.bg; }
	if (bg.width <= 1) return;
	const float s = bg.width / PanelW;
	const auto words = DimWords();
	const bool frames = Cfg.dim && !words.empty();
	auto covered = [&](const D2RL::Widgets::ScreenRect& r) {   // in panel units, like the grid's check
		const int l = static_cast<int>((r.x - bg.x) / s), t = static_cast<int>((r.y - bg.y) / s);
		const int rr = l + static_cast<int>(r.width / s), b = t + static_cast<int>(r.height / s);
		auto hit = [&](const LArea& a) { return a.on && l < a.x1 && rr > a.x0 && t < a.y1 && b > a.y0; };
		for (const auto& a : lists) if (hit(a)) return true;
		return hit(PvArea);
	};
	bool any = false;
	for (const int i : ItemsOnAdv(Tab)) {
		const auto& e = Index[static_cast<std::size_t>(i)];
		const bool marked = Marked.on && e.h == Marked.h;
		if (!marked && !(frames && Matches(e, words))) continue;
		D2RL::Widgets::ScreenRect r {};
		if (!SlotRect(e.slot, r) || covered(r)) continue;
		any = true;
		if (marked) { ms.on = true; ms.l = r.x; ms.t = r.y; ms.r = r.x + r.width; ms.b = r.y + r.height; }
		else ms.frames.push_back({r.x, r.y, r.x + r.width, r.y + r.height});
	}
	if (any) { ms.gl = bg.x; ms.gt = bg.y; ms.gr = bg.x + bg.width; ms.gb = bg.y + bg.height; ms.unit = s; }   // clip = the stash panel
}

// on the Socketables / Materials tab the whole slot area darkens while searching, except the matching
// slots - dark pieces laid in bands around the slot rects (panel units). Area = the tab's inner stone field (measured from a
// shot).
constexpr int AdvX0 = 83, AdvY0 = 223, AdvX1 = 1660, AdvY1 = 728;   // measured on the slot pitch
void AdvDim() {
	const auto words = DimWords();
	D2RL::Widgets::ScreenRect bg {};
	if ((Tab == 2 || Tab == 3) && Cfg.dim && !words.empty() && BgRect(bg) && bg.width > 1) {
		const float s = bg.width / PanelW;
		// every edge on a whole pixel (at 2560 x 1440 one unit = 2/3 px -> multiples of 3)
		int step = 1;
		const int steps = SkLargeFont::TextPercent.load() > 100 ? 6 : 12;   // Large Font Mode: only every 11th unit is a whole pixel, too coarse for the slots
		for (int k = 1; k <= steps; ++k) if (std::fabs(k * s - std::round(k * s)) < 0.02f) { step = k; break; }
		auto sn = [&](int u) { return static_cast<int>(std::lround(static_cast<double>(u) / step)) * step; };
		const int ax0 = sn(AdvX0), ay0 = sn(AdvY0), ax1 = sn(AdvX1), ay1 = sn(AdvY1);
		auto piece = [](int x0, int y0, int x1, int y1) { DimPiece(x0, y0, x1 - x0, y1 - y0); };
		// one dark cell per slot that does not match (= the grid's cells), the
		// stone around the slots in tall strips (bands around ALL slots, merged down) - every join lies on a slot edge
		std::vector<std::array<int, 4>> slots;
		for (const int i : ItemsOnAdv(Tab)) {
			const auto& e = Index[static_cast<std::size_t>(i)];
			D2RL::Widgets::ScreenRect r {};
			if (!SlotRect(e.slot, r)) continue;
			const int l = std::clamp(sn(static_cast<int>(std::lround((r.x - bg.x) / s))), ax0, ax1), t = std::clamp(sn(static_cast<int>(std::lround((r.y - bg.y) / s))), ay0, ay1);
			const int rr = std::clamp(sn(static_cast<int>(std::lround((r.x + r.width - bg.x) / s))), ax0, ax1), b = std::clamp(sn(static_cast<int>(std::lround((r.y + r.height - bg.y) / s))), ay0, ay1);
			if (rr <= l || b <= t) continue;
			slots.push_back({l, t, rr, b});
			if (!Matches(e, words)) piece(l, t, rr, b);
		}
		std::vector<int> ys {ay0, ay1};
		for (const auto& h : slots) { ys.push_back(h[1]); ys.push_back(h[3]); }
		std::sort(ys.begin(), ys.end());
		ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
		std::map<std::pair<int, int>, std::pair<int, int>> open;   // x range -> {top, bottom} of a strip still growing down
		auto flush = [&](int yNow) {
			for (auto it = open.begin(); it != open.end();) {
				if (it->second.second != yNow) { piece(it->first.first, it->second.first, it->first.second, it->second.second); it = open.erase(it); }
				else ++it;
			}
		};
		for (std::size_t k = 0; k + 1 < ys.size(); ++k) {
			const int ya = ys[k], yb = ys[k + 1];
			flush(ya);
			std::vector<std::pair<int, int>> xs;
			for (const auto& h : slots) if (h[1] <= ya && h[3] >= yb) xs.emplace_back(h[0], h[2]);
			std::sort(xs.begin(), xs.end());
			int cur = ax0;
			auto gap = [&](int x0, int x1) {
				if (x1 <= x0) return;
				auto it = open.find({x0, x1});
				if (it != open.end() && it->second.second == ya) it->second.second = yb; else open[{x0, x1}] = {ya, yb};
			};
			for (const auto& [l, r] : xs) { gap(cur, l); cur = (std::max)(cur, r); }
			gap(cur, ax1);
		}
		flush(ay1 + 1);
	}
}

// the stash item under the cursor (shown grid page or Socketables / Materials slot) - for TipUp()
void HoverUpdate() {
	D2RL::ItemHandle h = D2RL::InvalidItemHandle;
	const int mx = static_cast<int>(MouseX), my = static_cast<int>(MouseY);
	if (Tab == 0 || Tab == 1) {
		for (const int i : ItemsOn(ShownPage())) {
			const auto& e = Index[static_cast<std::size_t>(i)];
			const int l = GX + e.x * Cell, t = GY + e.y * Cell;
			if (mx >= l && mx < l + e.w * Cell && my >= t && my < t + e.hh * Cell) { h = e.h; break; }
		}
	} else if (Tab == 2 || Tab == 3) {
		D2RL::Widgets::ScreenRect bg {};
		if (BgRect(bg) && bg.width > 1) {
			const float s = bg.width / PanelW;
			for (const int i : ItemsOnAdv(Tab)) {
				const auto& e = Index[static_cast<std::size_t>(i)];
				D2RL::Widgets::ScreenRect r {};
				if (!SlotRect(e.slot, r)) continue;
				const float l = (r.x - bg.x) / s, t = (r.y - bg.y) / s;
				if (MouseX >= l && MouseX < l + r.width / s && MouseY >= t && MouseY < t + r.height / s) { h = e.h; break; }
			}
		}
	}
	HoverItem.store(h);
}

// the overlay's marker + match frames: after the lists and the preview are placed (the overlay draws above all widgets, so an
// item under a list / preview / note editor / pop-up gets no effect)
void PublishMarks(const std::array<LArea, 3>& lists) {
	MarkScreen ms;
	D2RL::Widgets::ScreenRect gr {};
	const bool canDraw = !Ed.open && (MarkOnGrid || !GridMatches.empty());
	if (canDraw && widgets->getWidgetScreenRect(Ctx, W.grid, &gr) == D2RL::Widgets::Result::Success && gr.width > 0) {
		const float cell = gr.width / GCols;
		auto covered = [&](int x, int y, int w, int h) {
			const int l = GX + x * Cell, t = GY + y * Cell, r = l + w * Cell, b = t + h * Cell;
			auto hit = [&](const LArea& a) { return a.on && l < a.x1 && r > a.x0 && t < a.y1 && b > a.y0; };
			for (const auto& a : lists) if (hit(a)) return true;
			return hit(PvArea) || hit(PopR);   // the small pop-up covers only its own box + cells
		};
		ms.gl = gr.x; ms.gt = gr.y; ms.gr = gr.x + gr.width; ms.gb = gr.y + gr.height; ms.unit = cell / Cell;
		if (MarkOnGrid && !covered(Marked.x, Marked.y, Marked.w, Marked.hh)) {
			ms.on = true;
			ms.l = gr.x + Marked.x * cell; ms.t = gr.y + Marked.y * cell; ms.r = gr.x + (Marked.x + Marked.w) * cell; ms.b = gr.y + (Marked.y + Marked.hh) * cell;
		}
		for (const auto& m : GridMatches)
			if (!covered(m[0], m[1], m[2], m[3]))
				ms.frames.push_back({gr.x + m[0] * cell, gr.y + m[1] * cell, gr.x + (m[0] + m[2]) * cell, gr.y + (m[1] + m[3]) * cell});
	}
	if (Tab >= 2 && !Ed.open) AdvMarks(ms, lists);   // Socketables / Materials slot marker + match frames
	std::lock_guard<std::mutex> g(MarkLock);
	MarkScr = std::move(ms);
}

void DrawBar() {
	const bool on = Cfg.barMode != 0 && Tab == 0;
	Vis(W.bar, on);
	if (!on) { Vis(W.barG, false); HideTyped(W.barT, W.barLet); Vis(W.barX, false); return; }
	Show(W.bar, 528, 1413);
	SearchBox(W.barG, W.barT, W.barLet, W.barX, OBar, Pl[PBar].q, Hint(Cfg.barMode), 585, PadThere.load() ? 1421 : 1433, 540, 58, 1136);
}

// the width a list line needs to show in full (ItemRow / PageRow without cutting)
auto RowNeed(const LLine& l) -> int {
	if (l.kind == 1) {
		int w = 16 + ExW("Page " + std::to_string(l.page)) + 20;
		if (const auto n = Notes.find(l.page); n != Notes.end()) w += ExW(" | ") + ExW(n->second.text);
		return w;
	}
	if (l.kind != 3 || l.res < 0 || l.res >= static_cast<int>(Index.size())) return 0;
	const auto& e = Index[static_cast<std::size_t>(l.res)];
	std::string det, right;
	auto add = [&](const std::string& t) { if (!t.empty()) det += (det.empty() ? "" : " \xC2\xB7 ") + t; };
	if (e.eth) add("Ethereal");
	if (e.plain) { add(e.grade); right = Sockets(e.sockets); }
	else { add(Sockets(e.sockets)); right = e.base; }
	return 16 + ExW(e.name) + (det.empty() ? 0 : ExW(" | ") + ExW(det)) + (right.empty() ? 0 : 30 + ExW(right)) + 20 + 14;   // + scroll bar room
}
LArea DrawPersonalResults() {   // Personal tab: the list opens upward from the bar
	if (Cfg.barMode == 0 || Tab != 0 || !ListOpen(PBar)) return {};
	// centred on the Personal search box; when the rows need more room it grows wider on BOTH sides (the
	// background art comes in 880 and 1116 wide)
	int need = 0;
	for (const auto& l : Pl[PBar].lines) need = (std::max)(need, RowNeed(l));
	const int w = need <= GListW ? GListW : LW;
	const int x0 = (BarX0 + BarX1) / 2 - w / 2;
	const auto s = DrawList(PBar, x0, ResBottom - PadLift(), w, ResMinTop, true);
	return {true, x0, s.top, x0 + w, s.bottom};
}

// ---- Shared tab pop-up (Skorbis' pick) ------------------------------------------------------------------------------------------------
// belt arrow on the page bar -> search box right above the bar; typed = the result list grows UP from the box (Items + Pages);
// nothing typed = "Pages with notes or items" as page cells (number + note in the page colour, grey item count), click = jump,
// right-click = note, wheel = scroll
void HideCells() {
	for (WH h : {W.pHint, W.pCur, W.pHov, W.pGr, W.pKn}) Vis(h, false);
	for (WH h : W.pCell) Vis(h, false);
	for (WH h : W.pCnt) Vis(h, false);
}
void HidePopup() {
	for (WH h : {W.pIn, W.pInG, W.pInX}) Vis(h, false);
	HideTyped(W.pInT, W.popLet);
	HideCells();
	TextsEnd(W.pNum); TextsEnd(W.pNote); LettersEnd(W.pLet);
	PopR = {};
}
LArea DrawPopup() {
	const bool on = Cfg.popOn && Tab == 1 && PopupOpen;
	if (!on) { HidePopup(); return {}; }
	PopR = {};
	int base = PBoxY1;   // the list / cells end here (no search box = right above the page bar)
	if (Cfg.popMode != 0) {
		Show(W.pIn, PBoxX0, PBoxY0);
		SearchBox(W.pInG, W.pInT, W.popLet, W.pInX, OPop, Pl[PPop].q, Hint(Cfg.popMode), PBoxX0 + 18, PBoxY0, PBoxX1 - PBoxX0 - 78, PBoxY1 - PBoxY0, PBoxX1 - 50);
		PopR = {true, PBoxX0, PBoxY0, PBoxX1, PBoxY1};
		base = PBoxY0 - 10;
	} else { for (WH h : {W.pIn, W.pInG, W.pInX}) Vis(h, false); HideTyped(W.pInT, W.popLet); }
	base -= PadLift();
	LArea la;
	if (Cfg.popMode != 0 && ListOpen(PPop)) {
		// A: the result list, centred on the page bar like the Personal list (1116 when a row needs it)
		HideCells();
		int need = 0;
		for (const auto& l : Pl[PPop].lines) need = (std::max)(need, RowNeed(l));
		const int w = need <= GListW ? GListW : LW;
		const int x0 = PBarCX - w / 2;
		const auto s = DrawList(PPop, x0, base, w, ResMinTop, true);
		la = {true, x0, s.top, x0 + w, s.bottom};
	} else if (Cfg.popPages) {
		// B2: pages with a note or with items, in page order
		for (WH h : {W.lHov, W.lHovT, W.lHovB, W.lHovL, W.lHovR, W.lGr, W.lKn}) Vis(h, false);
		HideSel();
		std::vector<int> pages;
		for (int n = 1; n <= Pages; ++n) if (PageItems(n) > 0 || Notes.count(n) != 0) pages.push_back(n);
		const int total = static_cast<int>(pages.size());
		const int totalRows = (total + PCCols - 1) / PCCols;
		const int rows = std::clamp(totalRows, 1, PCRows);
		const int maxScroll = (std::max)(0, totalRows - PCRows);
		PageScroll = std::clamp(PageScroll, 0, maxScroll);
		const int x0 = PBarCX - GListW / 2;
		const int body = total > 0 ? rows * PCPY - (PCPY - PCH) : LRowH;
		const int h = 4 + LHeadH + 6 + body + 10;
		const int y0 = base - h, cy0 = y0 + 4 + LHeadH + 6;
		ListBg(1, x0, y0, h);
		const auto hk = static_cast<std::size_t>(HeadNext++);
		const std::string of = std::to_string(total) + " of " + std::to_string(Pages);
		const auto wide = [](const std::string& t) { return TextW(t, ExocetW, 21) + (ExSp + 1) * static_cast<int>(t.size()); };
		const int ofW = (std::max)(190, wide(of) + 12);   // three digits, Large Font Mode
		const std::string title = "Pages with notes or items";
		ShowText(W.lHead[hk], 14 + wide(title) + 10 + ofW + 24 <= GListW ? title : "Notes or items", x0 + 14, y0 + 4, GListW - 30 - ofW, LHeadH - 4);
		Show(W.lDiv[hk], x0 + 12, y0 + LHeadH, GListW - 24, 2);
		ShowText(W.pHint, of, x0 + GListW - 24 - ofW, y0 + 4, ofW, LHeadH - 4);
		if (total == 0) ShowText(W.lNone, "No pages with notes or items yet", x0 + 16, cy0, GListW - 32, LRowH); else Vis(W.lNone, false);
		bool curShown = false, hovShown = false;
		for (int i = 0; i < PCN; ++i) {
			const auto ii = static_cast<std::size_t>(i);
			const int idx = PageScroll * PCCols + i;
			if (i >= rows * PCCols || idx >= total) { Vis(W.pCell[ii], false); Vis(W.pCnt[ii], false); continue; }
			const int n = pages[static_cast<std::size_t>(idx)];
			const int x = x0 + PCPad + (i % PCCols) * PCPX, y = cy0 + (i / PCCols) * PCPY;
			Show(W.pCell[ii], x, y);
			if (n == CurPage) { Show(W.pCur, x, y); curShown = true; }
			else if (!hovShown && !Ed.open && Hovered(x, y, x + PCW, y + PCH)) { Show(W.pHov, x + 6, y + 6, PCW - 12, PCH - 12); hovShown = true; }
			const auto note = Notes.find(n);
			const bool hasNote = note != Notes.end(), hasCnt = PageItems(n) > 0;
			const Rgb col = hasNote ? note->second.colour : NoteGold;
			// number, note, item count stacked in the middle of the cell
			int ty = y + (PCH - (34 + (hasNote ? 32 : 0) + (hasCnt ? 30 : 0) + (hasNote || hasCnt ? 0 : 6))) / 2 - 2;
			NoteText(W.pNum, W.pLet, col, NumPt, true, std::to_string(n), x, ty, PCW, 40);
			ty += 34;
			if (hasNote) { NoteText(W.pNote, W.pLet, col, NoteSmallPt, true, Fit(note->second.text, PCW - 20, NoteSmallPt, ExocetW), x, ty, PCW, 36); ty += 32; }
			const int c = PageItems(n);
			if (hasCnt) ShowText(W.pCnt[ii], std::to_string(c) + (c == 1 ? " item" : " items"), x, ty, PCW, 32); else Vis(W.pCnt[ii], false);
			Hits.push_back({x, y, x + PCW, y + PCH, 2, n});
		}
		if (!curShown) Vis(W.pCur, false);
		if (!hovShown) Vis(W.pHov, false);
		if (maxScroll > 0) {
			const int gy0 = cy0, gy1 = cy0 + body, kh = (std::max)(30, (gy1 - gy0) * PCRows / totalRows);
			Show(W.pGr, x0 + GListW - 11, gy0, 6, gy1 - gy0);   // inside the right gap
			Bars[1] = {{x0 + GListW - 14, x0 + GListW, gy0, gy1, kh, maxScroll}, &PageScroll};
			Show(W.pKn, x0 + GListW - 11, StashPages::Knob(Bars[1], PageScroll), 6, kh);
		} else { Vis(W.pGr, false); Vis(W.pKn, false); }
		la = {true, x0, y0, x0 + GListW, base};
	} else HideCells();
	TextsEnd(W.pNum); TextsEnd(W.pNote); LettersEnd(W.pLet);
	return la;
}

// ---- Shared Page Grid ---------------------------------------------------------------------------------------------------------
// a note in the cell: full size, else smaller, else cut with "..."
void CellNote(const Rgb& colour, const std::string& note, int x, int y) {
	const int room = SgCW - 14;
	if (TextW(note, ExocetW, NumPt) <= room) { NoteText(W.gNum, W.gLet, colour, NumPt, true, note, x, y, SgCW, 44); return; }
	NoteText(W.gNote, W.gLet, colour, NoteSmallPt, true, Fit(note, room, NoteSmallPt, ExocetW), x, y + 2, SgCW, 40);
}

constexpr int NumY = 28, NoteY = 62;   // number / note text in a page cell (cell-relative, units)
// The part under the grid that keeps clicks from the ground. Hidden it still takes them, so it is switched off and goes away from the window too: the
// gap beside the stash is the game's then, as without us (a click on the stash chest there counts).
void Catch(bool on) {
	if (W.gCatch == None) return;
	if (on) Move(W.gCatch, SgAreaX0, SgAreaY0, SgAreaX1 - SgAreaX0, SgAreaY1 - SgAreaY0);
	else Move(W.gCatch, -6000, SgAreaY0, 1, 1);
	if (C(W.gCatch).vis != (on ? 1 : 0)) (void)widgets->setWidgetEnabled(Ctx, W.gCatch, on);
	Vis(W.gCatch, on);
}
void HideGrid() {
	Catch(false);
	for (WH h : {W.gBox, W.gBoxG, W.gBoxX, W.gCurF, W.gCurB, W.gHov, W.gGr, W.gKn}) Vis(h, false);
	HideTyped(W.gBoxT, W.gridLet);
	for (WH h : W.gCell) Vis(h, false);
	for (WH h : W.gFade) Vis(h, false);
	for (WH h : W.gCnt) Vis(h, false);
	for (WH h : W.gM) Vis(h, false);
	TextsEnd(W.gNum); TextsEnd(W.gNote); LettersEnd(W.gLet);
}

LArea DrawPageGrid() {
	if (!GridShown()) { HideGrid(); return {}; }
	Catch(true);
	if (Cfg.gridMode != 0) {
		Show(W.gBox, SgBoxX, SgBoxY);
		SearchBox(W.gBoxG, W.gBoxT, W.gridLet, W.gBoxX, OGrid, Pl[PGrid].q, Hint(Cfg.gridMode), SgBoxX + 18, SgBoxY, 400, SgBoxH, SgBoxX + SgBoxW - 46);
	} else { for (WH h : {W.gBox, W.gBoxG, W.gBoxX}) Vis(h, false); HideTyped(W.gBoxT, W.gridLet); }
	// cells
	const int totalRows = (Pages + SgCols - 1) / SgCols;
	const int maxScroll = (std::max)(0, totalRows - SgRows);
	// while a jump runs the grid already frames the TARGET (else it bounces: old page framed first, then the target)
	const int cur = JumpTarget > 0 && JumpTarget < JumpSoc ? JumpTarget : (Tab == 1 ? CurPage : 0);
	if (cur > 0 && cur != LastCur) {   // the shown page changed (jump, arrows): scroll it into view
		const int row = (cur - 1) / SgCols;
		if (row < GridScroll) GridScroll = row;
		else if (row >= GridScroll + SgRows) GridScroll = row - SgRows + 1;
	}
	LastCur = cur;
	GridScroll = std::clamp(GridScroll, 0, maxScroll);
	// pages with a hit in the grid's search: gold frame (pages and items both count)
	std::vector<int> hitPages;
	for (const auto& l : Pl[PGrid].lines) if (l.kind == 1 || l.kind == 3) hitPages.push_back(l.page);
	const bool listOn = ListOpen(PGrid) && !PopupOpen;   // one list at a time (shared widgets)
	bool curShown = false, hovShown = false;
	for (int i = 0; i < SgN; ++i) {
		const int r = i / SgCols, c = i % SgCols, n = (GridScroll + r) * SgCols + c + 1;
		const auto ii = static_cast<std::size_t>(i);
		if (n > Pages) { for (WH h : {W.gCell[ii], W.gM[ii], W.gFade[ii], W.gCnt[ii]}) Vis(h, false); continue; }
		const int x = SgX + c * SgPX, y = SgY + r * SgPY;
		Show(W.gCell[ii], x, y);
		if (n == cur) { Show(W.gCurF, x + 6, y + 6, SgCW - 12, SgCH - 12); Show(W.gCurB, x, y); curShown = true; }
		const bool match = std::find(hitPages.begin(), hitPages.end(), n) != hitPages.end();
		if (match && n != cur) Show(W.gM[ii], x, y); else Vis(W.gM[ii], false);
		if (n != cur && !Ed.open && !listOn && Hovered(x, y, x + SgCW, y + SgCH)) { Show(W.gHov, x + 6, y + 6, SgCW - 12, SgCH - 12); hovShown = true; }
		// number, note, grey item count stacked in the middle; a page with no items and no
		// note fades out and shows its number in grey
		const auto note = Notes.find(n);
		const bool hasNote = note != Notes.end();
		const int cnt = PageItems(n);
		const Rgb col = hasNote ? note->second.colour : cnt > 0 ? NoteGold : NoteGrey;
		if (!hasNote && cnt == 0) Show(W.gFade[ii], x + 4, y + 4, SgCW - 8, SgCH - 8); else Vis(W.gFade[ii], false);
		const int total = 34 + (hasNote ? 32 : 0) + (cnt > 0 ? 28 : 0);
		int ty = y + (SgCH - total) / 2;
		NoteText(W.gNum, W.gLet, col, NumPt, true, std::to_string(n), x, ty + 17 - 22, SgCW, 44);
		ty += 34;
		if (hasNote) { CellNote(col, note->second.text, x, ty + 16 - 22); ty += 32; }
		if (cnt > 0) ShowText(W.gCnt[ii], std::to_string(cnt) + (cnt == 1 ? " item" : " items"), x, ty, SgCW, 28); else Vis(W.gCnt[ii], false);
		if (!listOn) Hits.push_back({(std::max)(x, 0), y, x + SgCW, y + SgCH, 1, n});
	}
	if (!curShown) { Vis(W.gCurF, false); Vis(W.gCurB, false); }
	if (!hovShown) Vis(W.gHov, false);
	// scroll bar: thin groove + gold knob
	if (maxScroll > 0) {
		const int gy0 = SgY, gy1 = SgBottom, kh = (std::max)(40, (gy1 - gy0) * SgRows / totalRows);
		Show(W.gGr, SgGrX, gy0, 10, gy1 - gy0);
		Bars[0] = {{SgX + 2 * SgPX + SgCW, SgAreaX1, gy0, gy1, kh, maxScroll}, &GridScroll};
		Show(W.gKn, SgGrX + 2, StashPages::Knob(Bars[0], GridScroll), 6, kh);
	} else { Vis(W.gGr, false); Vis(W.gKn, false); }
	TextsEnd(W.gNum); TextsEnd(W.gNote); LettersEnd(W.gLet);
	// results: under the box, opening to the LEFT (right edge = the box's right edge)
	if (!listOn) return {};
	// Skorbis 2026-12-08: the list starts at the page grid's left edge and runs right, over the Inventory if needed
	// 1116 wide when a row needs it (880 dropped "Ethereal - 3 Sockets" beside long base names)
	const int x0 = SgBoxX;
	int need = 0;
	for (const auto& l : Pl[PGrid].lines) need = (std::max)(need, RowNeed(l));
	const int w = need <= GListW ? GListW : LW;
	const auto s = DrawList(PGrid, x0, SgBoxY + SgBoxH, w, SgBottom, false);
	return {true, x0, s.top, x0 + w, s.bottom};
}

void DrawEditor() {
	if (!Ed.open) {
		for (WH h : {W.nHint, W.nLabel, W.nCell, W.nCur, W.nBox}) Vis(h, false);
		LettersEnd(W.nLet);
		Pick.Place(false, 0, 0);
		return;
	}
	const int ex = Ed.x, ey = Ed.y;
	if (Ed.fresh || !Pick.shown) Pick.Place(true, ex, ey);
	Ed.fresh = false;
	Pick.Text(SkColour::Title, "Page " + std::to_string(Ed.page) + " note");
	// the page cell as it will look in the grid, the field of the note; the text shows its end (the caret side) when it is long
	Show(W.nCell, ex + NCellX, ey + NCellY); Show(W.nCur, ex + NCellX, ey + NCellY);
	ShowText(W.nLabel, "Note", ex + NBoxX, ey + NCellY + 4, 300, 42);
	Show(W.nBox, ex + NBoxX, ey + NBoxY);
	const bool typing = Typing.load() == ONote && Pick.field < 0;
	if (Ed.text.empty() && !typing) Show(W.nHint, ex + NBoxX + 14, ey + NBoxY, NBoxW - 28, NBoxH); else Vis(W.nHint, false);
	std::string shown = Ed.text + (typing ? "_" : "");
	while (shown.size() > 3 && ExW(".." + shown) > NBoxW - 28) shown.erase(shown.begin());
	if (shown.size() < Ed.text.size() + (typing ? 1 : 0)) shown = ".." + shown;
	LetterText(W.nLet, Pick.now, NumPt, false, shown, ex + NBoxX + 14, ey + NBoxY, NBoxW - 28, NBoxH);
	const int cx = ex + NCellX, cy = ey + NCellY;
	LetterText(W.nLet, Pick.now, NumPt, true, std::to_string(Ed.page), cx, cy + (Ed.text.empty() ? (SgCH - 44) / 2 : NumY), SgCW, 44);
	if (const int room = SgCW - 14; TextW(Ed.text, ExocetW, NumPt) <= room) LetterText(W.nLet, Pick.now, NumPt, true, Ed.text, cx, cy + NoteY, SgCW, 44);
	else LetterText(W.nLet, Pick.now, NoteSmallPt, true, Fit(Ed.text, room, NoteSmallPt, ExocetW), cx, cy + NoteY + 2, SgCW, 40);
	LettersEnd(W.nLet);
}

// page bar text: "Page 12 / 99" (+ " - note")
std::string NavBase;
void DrawNavText() {
	if (W.navText == None || Tab != 1) return;
	char buf[160] = {};
	std::uint32_t need = 0;
	if (widgets->getText(Ctx, W.navText, buf, sizeof(buf), &need) != D2RL::Widgets::Result::Success) return;
	std::string t = buf;
	const auto dash = t.find(" - ");
	if (dash != std::string::npos) t = t.substr(0, dash);
	NavBase = t;
	std::string want = t;
	if (JumpTarget > 0 && JumpTarget < JumpSoc && JumpTarget != CurPage) want += " - to " + std::to_string(JumpTarget);
	else if (Cfg.notesOnBar) if (auto it = Notes.find(CurPage); it != Notes.end()) {   // as much of the note as fits between the arrows
		const int room = NavTX1 - NavTX0 - 10 - TextW(t + " - ", ExocetW, NumPt);
		std::string note = Fit(it->second.text, room, NumPt, ExocetW);
		if (note != it->second.text) while (note.size() > 3 && note[note.size() - 3] == ' ') note.erase(note.size() - 3, 1);   // "Eighteen .." -> "Eighteen.."
		want += " - " + note;
	}
	if (want != buf) { C(W.navText).text.clear(); Text(W.navText, want); }
}

void Refresh() {
	if (!W.ok) return;
	Hits.clear();
	Bars = {};
	XNext.fill(0);
	HeadNext = UNext = TipNext = 0;
	Pv = {};
	DimNext = 0;
	DrawGrid();
	AdvDim();
	DimEnd();
	HoverUpdate();
	DrawBar();
	const bool belt = Cfg.popOn && (Cfg.popMode != 0 || Cfg.popPages) && Tab == 1;
	if (belt) Show(W.belt, 641, PadThere.load() ? 1403 : 1407); else Vis(W.belt, false);
	std::array<LArea, 3> lists {};
	bool listShown = false;
	lists[PBar] = DrawPersonalResults();   // Personal tab only
	lists[PPop] = DrawPopup();             // Shared tab only (hides itself elsewhere)
	// the grid's hits go after the lists' (a list row over a cell wins)
	lists[PGrid] = DrawPageGrid();
	for (const auto& l : lists) listShown = listShown || l.on;
	if (!listShown) HideList();
	XEnd();
	TextsEnd(W.gRow); LettersEnd(W.rLet);
	DrawPreview();
	DrawEditor();
	PublishMarks(lists);
	DrawNavText();
	static bool again = false;
	if (!PadRefresh() && !again) {
		again = true;
		Refresh();
		again = false;
		return;
	}
	std::lock_guard<std::mutex> g(ArLock);
	Jumping.store(JumpTarget >= 0);
	Dragging.store(DragBar >= 0);
	Ar.grid = GridShown();
	Ar.gridBox = GridShown() && Cfg.gridMode != 0;
	Ar.bar = Cfg.barMode != 0 && Tab == 0;
	Ar.belt = belt;
	Ar.nav = Tab == 1 && CurPage > 0;
	Ar.popup = belt && PopupOpen;
	Ar.pinned = Ar.popup && PopupPinned;
	Ar.pop = PopR;
	Ar.keys = PadKeysArea();
	Ar.pv = PvArea;
	Ar.dim = GridDim;
	Ar.dimLight = DimLight();
	Ar.list = lists;
	Ar.note = Ed.open; Ar.noteX = Ed.x; Ar.noteY = Ed.y;
	bool anyQ = false;
	for (const auto& p : Pl) anyQ = anyQ || !p.q.empty();
	Ar.escUse = Ed.open || Typing.load() != ONone || anyQ || (PopupOpen && PopupPinned);
}

void HideAll() {
	DimNext = 0;
	DimEnd();
	for (WH h : {W.belt, W.bar, W.barG, W.barX}) Vis(h, false);
	HideTyped(W.barT, W.barLet);
	HidePopup();
	HideGrid();
	PadHide();
	HideList();
	Pv = {};
	DrawPreview();
	XNext.fill(0);
	HeadNext = UNext = TipNext = 0;
	XEnd();
	TextsEnd(W.gRow); LettersEnd(W.rLet);
	Ed.open = false;
	DrawEditor();
	{ std::lock_guard<std::mutex> g(MarkLock); MarkScr = {}; }
	std::lock_guard<std::mutex> g(ArLock);
	Ar = Areas {};
}

// ---- jumping --------------------------------------------------------------------------------------------------------------------
void Dispatch(const char* target, const char* command, const char* text = nullptr) {
	const D2RL::Widgets::UiAction a {D2RL::Widgets::UiActionSize, 0, target, command, text};
	(void)widgets->dispatchUiAction(Ctx, &a);
}
#ifdef _WIN32
HWND GameWnd() {
	struct F { HWND w = nullptr; } f;
	EnumWindows([](HWND w, LPARAM p) -> BOOL {
		DWORD pid = 0;
		GetWindowThreadProcessId(w, &pid);
		if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || GetWindow(w, GW_OWNER) != nullptr) return TRUE;
		reinterpret_cast<F*>(p)->w = w;
		return FALSE;
	}, reinterpret_cast<LPARAM>(&f));
	return f.w;
}
#endif
// Switching the stash tab: "BankPanelMessage" "SelectTab" with a text argument does nothing (tested; the tab bar
// sends an index, not text) and a posted WM_LBUTTONDOWN is ignored (the game reads the real cursor). So a REAL click
// on the tab: cursor to the tab, SendInput down + up, the cursor goes back as soon as the tab has switched (fast polls while a
// jump runs; at the latest after 250 ms).
#ifdef _WIN32
POINT RestoreCursor {};
bool RestorePending = false;
std::chrono::steady_clock::time_point JumpTabClickAt {};
std::chrono::steady_clock::time_point RestoreAt {};
#endif
std::atomic<bool> FastPoll {false};   // a jump runs: poll every ~25 ms
void SelectTab(int tab) {
	if (ChronicleOnly()) return;
#ifdef _WIN32
	D2RL::Widgets::ScreenRect r {};
	{ std::lock_guard<std::mutex> g(ArLock); r = Ar.bg; }
	if (r.width <= 1) return;
	const float s = r.width / PanelW;
	POINT p {static_cast<LONG>(r.x + (TabX0 + ChronicleTabWidth(TabW) * ChronicleTabOnBar(tab) + ChronicleTabWidth(TabW) / 2) * s), static_cast<LONG>(r.y + (TabY0 + TabH / 2) * s)};
	const POINT client = p;
	HWND w = GameWnd();
	if (w == nullptr || !ClientToScreen(w, &p)) return;
	if (!RestorePending) { GetCursorPos(&RestoreCursor); RestorePending = true; }
	RestoreAt = std::chrono::steady_clock::now();
	SetCursorPos(p.x, p.y);
	INPUT in[2] {};
	in[0].type = in[1].type = INPUT_MOUSE;
	in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
	in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
	// marked, so OnInput knows it is OUR tab click (it closed the result list as "a click outside" - Skorbis)
	in[0].mi.dwExtraInfo = in[1].mi.dwExtraInfo = SkOwnClickTag;
	SkOwnClick(client.x, client.y);
	JumpTabClickAt = std::chrono::steady_clock::now();
	SendInput(2, in, sizeof(INPUT));
#endif
}
void RestoreMouse(bool force) {
#ifdef _WIN32
	if (RestorePending && (force || std::chrono::steady_clock::now() - RestoreAt > std::chrono::milliseconds(250))) {
		SetCursorPos(RestoreCursor.x, RestoreCursor.y);
		RestorePending = false;
	}
#else
	(void)force;
#endif
}
std::chrono::steady_clock::time_point JumpStartAt {};
int JumpLogged = -1, JumpSent = 0, JumpFollows = -1, PagesRound = -1;   // Follows: the shown page changes at once with a turn (1) or later (0); Round: see StashPages::Way
long long JumpTurnUs = 0;
void StartJump(int page) { JumpTarget = ChronicleOnly() ? -1 : page; JumpTries = 0; JumpWaits = 0; JumpStartAt = std::chrono::steady_clock::now(); JumpLogged = 0; JumpSent = 0; JumpFollows = -1; JumpTurnUs = 0; }
void StopJump() { JumpTarget = -1; JumpWaits = 0; }
// how long a jump took (log and "skstash"), to find the slow part (Skorbis: "make the clicks happen faster")
void JumpDone(const std::string& how) {
	if (JumpLogged != 0) return;
	JumpLogged = 1;
	const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - JumpStartAt).count();
	JumpInfo = how + " in " + std::to_string(ms) + " ms, " + std::to_string(JumpSent) + " turns";
	if (JumpSent > 0) JumpInfo += " of " + std::to_string(JumpTurnUs / JumpSent) + " us" + (JumpFollows == 1 ? "" : ", the page follows later") + (PagesRound == 1 ? ", the ends are joined" : PagesRound == 0 ? ", the ends are not joined" : "");
	Log("jump " + JumpInfo);
}
// the shared page that is shown now, 0 = none
auto PageNow() -> int {
	if (Panels == nullptr) return CurPage;
	D2RL::Panels::ContainerView view {};
	view.structSize = D2RL::Panels::ContainerViewSize;
	if (Panels->getContainerView(Ctx, &view) != D2RL::Panels::Result::Success || view.kind != D2RL::Panels::ContainerKind::SharedStash) return CurPage;
	return static_cast<int>(view.page) + 1;
}
// The game turns the shared pages one by one (each turn fills the grid again), there is no message with a page number. So a long way goes in
// portions of a few milliseconds, one per poll, and the page bar counts along; from the first page back to the last one it is one turn.
void TurnPages() {
	constexpr int Blind = 40;   // turns per poll when the shown page follows later
	static int left = 0;        // the page the last portion ended on
	const auto t0 = std::chrono::steady_clock::now();
	int here = PageNow();
	if (JumpSent > 0 && JumpFollows == 1 && here != left) {   // the player turned a page meanwhile (an arrow, a key, LB / RB): he wants to stay here
		JumpDone("to page " + std::to_string(JumpTarget) + " ended by a page turn on page " + std::to_string(here));
		StopJump();
		CurPage = here;
		return;
	}
	if (JumpSent > 2 * Pages + 200) { JumpDone("to page " + std::to_string(JumpTarget) + " gave up on page " + std::to_string(here)); StopJump(); return; }
	const int from = here;
	for (int n = 0; here != JumpTarget && std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(8); ++n) {
		// the first turn shows if the page changes at once: only then an end can be tried
		const int way = StashPages::Way(here, JumpTarget, Pages, JumpFollows == 1 && PagesExact ? PagesRound : 0);
		Dispatch("BankPanelMessage", way > 0 ? "SharedStashRight" : "SharedStashLeft");
		++JumpSent;
		if (JumpFollows == 0) {
			here += way;   // where it will be
			if (n + 1 >= Blind) break;
			continue;
		}
		const int next = PageNow();
		const bool end = StashPages::OverEnd(here, way, Pages);
		if (next == here) {
			if (JumpFollows == 1 && end) { PagesRound = 0; continue; }   // stands still at the end: straight from here
			if (JumpFollows == -1) JumpFollows = 0;
			break;
		}
		JumpFollows = 1;
		if (end) PagesRound = 1;
		here = next;
	}
	JumpTurnUs += std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
	if (JumpFollows == 0) { JumpWaits = 2; return; }   // ~50 ms for the page to follow
	if (here != from) JumpTries = 0;
	CurPage = left = here;
}
void StepJump() {
	if (ChronicleOnly()) JumpTarget = -1;
	if (JumpTarget < 0) return;
	const int wantTab = JumpTab(JumpTarget);
	if (JumpWaits > 0) { --JumpWaits; return; }
	if (++JumpTries > 40) { Log("jump to page " + std::to_string(JumpTarget) + " gave up (tab " + std::to_string(Tab) + ", page " + std::to_string(CurPage) + ")"); StopJump(); return; }
	if (Tab != wantTab && PadThere.load()) { JumpTries = 0; return; }   // with a controller the game's own button changes the tab (stash_pad.inc)
	if (Tab != wantTab) { if (JumpTries == 1 || JumpTries % 12 == 0) SelectTab(wantTab); return; }   // click once, again only if it did not take
	if (wantTab == 1 && CurPage > 0) {
		static int before = 0;
		if (JumpSent == 0) before = CurPage;
		else if (CurPage != before) { before = CurPage; JumpTries = 0; }   // it goes on
		if (PageNow() != JumpTarget) TurnPages();
		if (JumpTarget < 0 || PageNow() != JumpTarget) return;
		CurPage = JumpTarget;
	}
	if (wantTab != 1 || CurPage == JumpTarget) { StopJump(); JumpDone(wantTab == 0 ? "to Personal" : wantTab == 1 ? "to page " + std::to_string(CurPage) : "to the tab"); }
}

// ---- input ----------------------------------------------------------------------------------------------------------------------
struct Ev { int kind; float x, y; int arg; };   // 0 press, 1 right press, 2 move, 3 wheel, 4 char, 5 backspace, 6 return, 7 escape, 8 outside press, 9 the keys are gone, 10 a button of the controller, 12 the left button is up, 13 Tab in the note window, 11 the controller opens the search, 14 a press that ends a jump, 15 the wheel with Shift: a page of rows, 16 the wheel over the page bar
std::mutex EvLock;
std::vector<Ev> Events;
std::atomic<bool> EvQueued {false};
std::atomic<bool> Active {false};
std::atomic<bool> OnBarName {false}, OnPopup {false};   // the mouse is on the name in the page bar; on the bar, the pop-up or between them
void __cdecl HandleEvents(const D2RL::PluginContext*, void*) noexcept;
void Queue(int kind, float x, float y, int arg) {
	{
		std::lock_guard<std::mutex> g(EvLock);
		if (kind == 2 && !Events.empty() && Events.back().kind == 2) Events.back() = {kind, x, y, arg};
		else Events.push_back({kind, x, y, arg});
	}
	if (!EvQueued.exchange(true) && threads->runOnUiThread(Ctx, HandleEvents, nullptr) != D2RL::Threads::Result::Success) EvQueued.store(false);
}

auto In(float x, float y, int x0, int y0, int x1, int y1) -> bool { return x >= x0 && x < x1 && y >= y0 && y < y1; }

#ifdef _WIN32
// which of our areas is at (x, y); 0 = none
auto AreaAt(const Areas& a, float x, float y) -> int {
	if (a.note && In(x, y, a.noteX, a.noteY, a.noteX + NoteW, a.noteY + NoteH)) return 5;
	for (const auto& l : a.list) if (l.on && In(x, y, l.x0, l.y0, l.x1, l.y1)) return 4;
	if (a.popup && a.pop.on && In(x, y, a.pop.x0, a.pop.y0, a.pop.x1, a.pop.y1)) return 3;
	if (a.grid && In(x, y, SgAreaX0, SgAreaY0, SgAreaX1, SgAreaY1)) return 2;
	if (a.bar && In(x, y, BarX0, BarY0, BarX1, BarY1)) return 1;
	if (a.belt && (In(x, y, BeltX0, BeltY0, BeltX1, BeltY1) || In(x, y, NavTX0, NavTY0, NavTX1, NavTY1))) return 6;
	return 0;
}
// Our widgets do not stop the stash grid's item hover, so the GAME's tooltip of the item UNDER a list row showed (seen in
// game). The game reads the real cursor (a swallowed WM_MOUSEMOVE changed nothing - tested) and the SDK cannot block the
// hover, so the game's GetCursorPos is filtered (sk_input.cpp): over our list / pop-up / note editor the game sees the cursor
// on the panel's title strip (no item there).
constexpr float HoverFakeX = 0.5F, HoverFakeY = 40.F;      // the stand-in position: panel width share, panel units from the top
auto CursorFilter(long& cx, long& cy) noexcept -> bool {
	if (!Active.load() || PadThere.load() || DialogUp.load()) return false;
	Areas a;
	{ std::lock_guard<std::mutex> g(ArLock); a = Ar; }
	if (!a.open || a.bg.width <= 1) return false;
	const float s = PanelW / a.bg.width;
	const int area = AreaAt(a, (static_cast<float>(cx) - a.bg.x) * s, (static_cast<float>(cy) - a.bg.y) * s);
	if (area < 3 || area > 5) return false;
	cx = static_cast<long>(a.bg.x + a.bg.width * HoverFakeX);
	cy = static_cast<long>(a.bg.y + HoverFakeY / s);
	return true;
}
auto TextWanted() noexcept -> bool { return Active.load() && Typing.load() != ONone; }
auto OnInput(const SkInput& in) noexcept -> bool {
	if (!Active.load() || DialogUp.load()) return false;
	Areas a;
	{ std::lock_guard<std::mutex> g(ArLock); a = Ar; }
	const int typing = Typing.load();
	if (typing != ONone) {
		if (in.kind == SkIn::Char) { if (in.arg >= 32 && in.arg < 127) Queue(4, 0, 0, in.arg); return true; }
		if (in.kind == SkIn::KeyDown) {
			if (in.arg == VK_BACK) Queue(5, 0, 0, 0);
			else if (in.arg == VK_RETURN) Queue(6, 0, 0, 0);
			else if (in.arg == VK_ESCAPE) Queue(7, 0, 0, 0);
			else if (in.arg == VK_TAB && a.note) Queue(13, 0, 0, 0);
			return true;
		}
		if (in.kind == SkIn::KeyUp) return true;
		if (in.kind == SkIn::TextLost) { Queue(9, 0, 0, 0); return true; }
	} else if (in.kind == SkIn::KeyDown && in.arg == VK_ESCAPE && a.escUse) { Queue(7, 0, 0, 0); return true; }
	else if (in.kind == SkIn::KeyUp && in.arg == VK_ESCAPE && a.escUse) return true;
	if (in.kind > SkIn::Wheel || PadThere.load()) return false;   // mouse and wheel from here
	if (a.bg.width <= 1) return false;
	const float s = PanelW / a.bg.width;
	const float x = (in.x - a.bg.x) * s, y = (in.y - a.bg.y) * s;
	const int area = AreaAt(a, x, y);
	const bool inPanel = x >= 0 && x <= PanelW && y >= 0 && y <= a.bg.height * s;
	static bool swallowUp = false, swallowRUp = false;
	switch (in.kind) {
		case SkIn::Move:
			OnBarName.store(area == 6 && !in.left);
			OnPopup.store((area >= 3 && area <= 6 && area != 5) || (a.nav && In(x, y, NavTX0 - NavArrow, BeltY0 - 12, NavTX1 + NavArrow, NavTY1)));
			if (OnBarName.load() && !a.popup) FastPoll.store(true);
			if (area != 0 || a.note || a.grid || a.popup || a.list[0].on || a.list[1].on || a.list[2].on) Queue(2, x, y, in.left ? 1 : 0); return false;
		case SkIn::Wheel:
			if (a.nav && (area == 0 || area == 6) && In(x, y, NavTX0 - NavArrow, NavTY0, NavTX1 + NavArrow, NavTY1)) { Queue(16, x, y, -in.arg); return true; }   // over the page bar: turns the pages
			if (area < 2 || area > 5) return false;
			Queue(in.shift ? 15 : 3, x, y, -in.arg);   // a fast wheel = one event with several steps
			return true;
		case SkIn::LUp: { if (in.own) return false; if (a.note || Dragging.load()) Queue(12, 0, 0, 0); const bool sw = swallowUp; swallowUp = false; return sw; }
		case SkIn::RUp: { const bool sw = swallowRUp; swallowRUp = false; return sw; }
		case SkIn::LDown:
			if (in.own) return false;   // our own tab click (jump): the game takes it, lists stay
			if (area == 0 && Jumping.load()) Queue(14, 0, 0, 0);
			// grid search box: typing starts NOW (window thread), so a key pressed right after the click is not lost
			if (area == 2 && a.gridBox && In(x, y, SgBoxX, SgBoxY, SgBoxX + SgBoxW, SgBoxY + SgBoxH) && !a.note) Typing.store(OGrid);
			if (area != 0) { Queue(0, x, y, area); swallowUp = true; return true; }
			if (a.popup && !a.pinned && typing == ONone && !a.note) {   // it goes with the mouse: the click is the game's, on the arrows it stays
				if (!OnPopup.load()) Queue(8, x, y, 0);
				return false;
			}
			if (a.note || a.popup) { Queue(8, x, y, 0); swallowUp = inPanel; return inPanel; }   // closes them; no item picked up by that click
			// arg 1 = the press is on the stash item grid (Skorbis picking an item up keeps the result list open)
			if (a.list[0].on || a.list[1].on || typing != ONone) Queue(8, x, y, In(x, y, GX, GY, GX + GCols * Cell, GY + GRows * Cell) ? 1 : 0);
			return false;
		case SkIn::RDown:
			if (area != 0) { Queue(1, x, y, area); swallowRUp = true; return true; }
			return false;
		default: return false;
	}
}
#endif

// a place's text changed: new list from the top; an item search drops the old mark
void SetQ(int p, const std::string& q) {
	auto& P = Pl[static_cast<std::size_t>(p)];
	if (q == P.q) return;
	P.q = q;
	P.scroll = 0;
	P.open = true;
	if (PlaceMode(p) & MItems) { Marked.on = false; DimPlace = p; }
	RunPlace(p);
}
void ClearQ(int p) { SetQ(p, ""); Pl[static_cast<std::size_t>(p)].open = false; }

void OpenEditor(int page, int area) {
	Ed.open = Ed.fresh = true;
	Ed.page = page;
	const auto it = Notes.find(page);
	Ed.text = it != Notes.end() ? it->second.text : "";
	Pick.Start(it != Notes.end() ? it->second.colour : NoteGold);
	if (area == 2) { Ed.x = SgAreaX0 - NoteW - 4; Ed.y = std::clamp(static_cast<int>(MouseY) - 120, SgAreaY0, SgAreaY1 - NoteH); }
	else { Ed.x = (WX0 + WX1) / 2 - NoteW / 2; Ed.y = 560; }
	Ed.y = (std::min)(Ed.y, SlotsY - 8 - NoteH);   // the buttons of other plugins on the stash are drawn over everything of ours
	Typing.store(ONote);
}
void SaveNote(bool clear) {
	const std::string key = "page_" + std::to_string(Ed.page);
	std::string text = clear ? "" : Ed.text;
	while (!text.empty() && text.back() == ' ') text.pop_back();
	(void)SkorbisCfgSet(NoteSect, key.c_str(), text.empty() ? "" : SkModel::RgbText(Pick.now) + "|" + text);
	if (text.empty()) Notes.erase(Ed.page); else Notes[Ed.page] = {text, Pick.now};
	ListsOld = true;
	Ed.open = false;
	Typing.store(ONone);
}

void CloseLists() { for (auto& p : Pl) p.open = false; }
void Jump(int res) {
	if (res < 0 || res >= static_cast<int>(Index.size())) return;
	const auto& e = Index[static_cast<std::size_t>(res)];
	Marked = {true, e.h, e.shared, e.page, e.x, e.y, e.w, e.hh};
	StartJump(e.adv == 2 ? JumpSoc : e.adv == 3 ? JumpMat : e.shared ? e.page : 0);
	StepJump(); FastPoll.store(true);   // first step at once (it waited for the next slow poll, up to 150 ms)
	PopupOpen = false;
	// the result list stays open after an item click (its row shows the mark); Esc / x / a click elsewhere close it
	Typing.store(ONone);
}
void JumpPage(int page) {
	StartJump(page);
	StepJump(); FastPoll.store(true);
	Marked.on = Marked.on && Marked.page == page;
	PopupOpen = false;
	CloseLists();
	Typing.store(ONone);
}
// the first row of a place's list (Enter)
void JumpFirst(int p) {
	for (const auto& l : Pl[static_cast<std::size_t>(p)].lines) {
		if (l.kind == 1) { JumpPage(l.page); return; }
		if (l.kind == 3) { Jump(l.res); return; }
	}
	Typing.store(ONone);
}
// typing starts in a place: its list opens, the other lists close
void StartTyping(int owner) {
	const int p = PlaceOf(owner);
	for (int k = 0; k < 3; ++k) Pl[static_cast<std::size_t>(k)].open = k == p;
	Typing.store(owner);
}

// the scroll bar under the mouse goes along with it; the page grid's rows, the lines of a list
void DragTo(float y) {
	if (DragBar < 0) return;
	const auto& b = Bars[static_cast<std::size_t>(DragBar)];
	if (b.at == nullptr) { DragBar = -1; return; }   // the list is closed
	*b.at = StashPages::PosAt(b, y - DragGrab);
}
auto PressBar(float x, float y, int area) -> bool {
	const int i = area == 2 ? 0 : area == 3 || area == 4 ? 1 : -1;
	if (i < 0) return false;
	const auto& b = Bars[static_cast<std::size_t>(i)];
	if (b.at == nullptr || !In(x, y, b.x0, b.y0, b.x1, b.y1)) return false;
	const float knob = static_cast<float>(StashPages::Knob(b, *b.at)), high = static_cast<float>(b.high);
	DragBar = i;
	DragGrab = y >= knob && y < knob + high ? y - knob : high / 2;   // beside the knob: it comes to the mouse
	DragTo(y);
	return true;
}

// the page cells start at the row of the current page (if it is listed)
void ScrollToPage() {
	int row = 0;
	for (int n = 1; n < CurPage && n <= Pages; ++n) if (Notes.count(n) != 0 || PageItems(n) > 0) ++row;
	PageScroll = (std::max)(0, row / PCCols - 1);
}
// The pop-up opens when the mouse rests on the name in the page bar, and goes when it leaves both, like the potions over the belt. A click keeps it open.
void HoverPopup() {
	using namespace std::chrono;
	static auto nameSince = steady_clock::now(), lastOn = nameSince;
	const auto  now = steady_clock::now();
	if (!OnBarName.load()) { nameSince = now; PopupHush = false; }
	if (OnPopup.load()) lastOn = now;
	if (Tab != 1 || !Ar.belt || PadThere.load() || DialogUp.load()) return;
	if (!PopupOpen) {
		if (PopupHush || Ed.open || Typing.load() != ONone || now - nameSince < milliseconds(120)) return;
		PopupOpen   = true;
		PopupPinned = false;
		ScrollToPage();
		if (Cfg.popMode == 0) { Pl[PGrid].open = false; Pl[PPop].open = true; }
		return;
	}
	if (Ed.open || Typing.load() != ONone || DragBar >= 0 || !Pl[PPop].q.empty()) PopupPinned = true;
	if (!PopupPinned && now - lastOn > milliseconds(250)) PopupOpen = false;
}

void Press(float x, float y, int area, bool right) {
	MouseX = x; MouseY = y;
	if (!right) StopJump();   // a jump that still runs: the player wants something else (another page starts its own)
	if (area == 5) {   // note editor
		const int button = Pick.Press(x - static_cast<float>(Ed.x), y - static_cast<float>(Ed.y));
		if (button == 1) { Ed.open = false; Typing.store(ONone); return; }
		if (button >= 0) { SaveNote(button == 0); return; }
		Typing.store(ONote);
		return;
	}
	if (Ed.open) { Ed.open = false; Typing.store(ONone); }
	if (!right && PressBar(x, y, area)) return;
	// search boxes first (a list may lie under the grid's box edge)
	if (area == 1) {   // Personal tab bar
		if (!Pl[PBar].q.empty() && x >= 1126) ClearQ(PBar);
		StartTyping(OBar);
		return;
	}
	if (area == 2 && Cfg.gridMode != 0 && In(x, y, SgBoxX, SgBoxY, SgBoxX + SgBoxW, SgBoxY + SgBoxH)) {
		if (!Pl[PGrid].q.empty() && x >= SgBoxX + SgBoxW - 56) ClearQ(PGrid);
		PopupOpen = false;
		StartTyping(OGrid);
		return;
	}
	if (area == 3 && Cfg.popMode != 0 && In(x, y, PBoxX0, PBoxY0, PBoxX1, PBoxY1)) {
		if (!Pl[PPop].q.empty() && x >= PBoxX1 - 60) { ClearQ(PPop); Pl[PPop].open = true; }
		StartTyping(OPop);
		return;
	}
	for (const auto& h : Hits) {
		if (!In(x, y, h.x0, h.y0, h.x1, h.y1)) continue;
		if (right) { if (h.kind == 1 || h.kind == 2 || h.kind == 3) OpenEditor(h.arg, h.kind == 2 ? 3 : 2); return; }
		if (h.kind == 0) { Jump(h.arg); return; }
		JumpPage(h.arg);
		return;
	}
	if (right) return;
	switch (area) {
		case 2: case 4: if (Typing.load() == OGrid || Typing.load() == OBar) Typing.store(ONone); return;
		case 3: Typing.store(ONone); return;
		case 6:
			// a click keeps it open and the box is ready for typing; one more closes it
			if (!PopupOpen) ScrollToPage();
			PopupOpen = PopupHush = PopupOpen && PopupPinned;
			PopupOpen = PopupPinned = !PopupOpen;
			if (PopupOpen) {
				if (Cfg.popMode != 0) StartTyping(OPop); else { Pl[PGrid].open = false; Pl[PPop].open = true; }
			} else Typing.store(ONone);
			return;
		default: return;
	}
}

#include "stash_pad.inc"

void __cdecl HandleEvents(const D2RL::PluginContext*, void*) noexcept {
	EvQueued.store(false);
	std::vector<Ev> evs;
	{ std::lock_guard<std::mutex> g(EvLock); evs.swap(Events); }
	if (!Active.load() || !W.ok) return;
	for (const auto& e : evs) {
		switch (e.kind) {
			case 0: Press(e.x, e.y, e.arg, false); break;
			case 1: Press(e.x, e.y, e.arg, true); break;
			case 2:
				MouseX = e.x; MouseY = e.y;
				if (e.arg == 0) { Pick.drag = -1; DragBar = -1; }
				DragTo(e.y);
				if (Ed.open) Pick.Hover(e.x - static_cast<float>(Ed.x), e.y - static_cast<float>(Ed.y));
				break;
			case 16: {   // a page for each step, from where a turn that still runs will end; it stops at the first and the last page
				if (Tab != 1 || CurPage <= 0 || e.arg == 0) break;
				const int from = JumpTarget > 0 ? JumpTarget : CurPage, to = std::clamp(from + e.arg, 1, (std::max)(Pages, 1));
				const bool open = PopupOpen;
				if (to != from) JumpPage(to);
				PopupOpen = open;   // the mouse is still there
				if (open) ScrollToPage();
				break;
			}
			case 15:
			case 3: {
				if (e.arg == 0) break;
				if (Ed.open && In(e.x, e.y, Ed.x, Ed.y, Ed.x + NoteW, Ed.y + NoteH)) { Pick.Wheel(e.x - static_cast<float>(Ed.x), e.y - static_cast<float>(Ed.y), e.arg); break; }
				Areas a;
				{ std::lock_guard<std::mutex> g(ArLock); a = Ar; }
				int lp = -1;
				for (int k = 0; k < 3; ++k) {
					const auto& l = a.list[static_cast<std::size_t>(k)];
					if (l.on && In(e.x, e.y, l.x0, l.y0, l.x1, l.y1)) lp = k;
				}
				const auto go = [&](int& at, int page) { at = (std::max)(0, at + e.arg * (e.kind == 15 ? page : 1)); };
				if (lp == PPop && PopupOpen && !ListOpen(PPop)) go(PageScroll, PCRows);   // pop-up page cells
				else if (lp >= 0) go(Pl[static_cast<std::size_t>(lp)].scroll, LRowsN - 4);
				else if (In(e.x, e.y, SgAreaX0, SgAreaY0, SgAreaX1, SgAreaY1)) go(GridScroll, SgRows - 1);
				else if (PopupOpen) go(PageScroll, PCRows);
				break;
			}
			case 4: {
				const int t = Typing.load();
				const int p = PlaceOf(t);
				if (t == ONote && Pick.field >= 0) Pick.Type(e.arg);
				else if (t == ONote) { if (Ed.text.size() < NoteMax) Ed.text.push_back(static_cast<char>(e.arg)); }
				else if (p >= 0 && Pl[static_cast<std::size_t>(p)].q.size() < 30) SetQ(p, Pl[static_cast<std::size_t>(p)].q + static_cast<char>(e.arg));
				break;
			}
			case 5: {
				const int t = Typing.load();
				const int p = PlaceOf(t);
				if (t == ONote && Pick.field >= 0) Pick.Type(0);
				else if (t == ONote) { if (!Ed.text.empty()) Ed.text.pop_back(); }
				else if (p >= 0 && !Pl[static_cast<std::size_t>(p)].q.empty()) SetQ(p, Pl[static_cast<std::size_t>(p)].q.substr(0, Pl[static_cast<std::size_t>(p)].q.size() - 1));
				break;
			}
			case 6: {
				const int t = Typing.load();
				const int p = PlaceOf(t);
				if (t == ONote) SaveNote(false);
				else if (p >= 0) JumpFirst(p);
				else Typing.store(ONone);
				break;
			}
			case 7: {
				const int t = Typing.load();
				const int p = PlaceOf(t);
				bool anyQ = false;
				for (const auto& pl : Pl) anyQ = anyQ || !pl.q.empty();
				if (Ed.open) { Ed.open = false; Typing.store(ONone); }
				else if (p == PPop && Pl[PPop].q.empty()) { PopupOpen = false; Typing.store(ONone); }   // empty box = Esc closes the pop-up
				else if (p >= 0) { ClearQ(p); Typing.store(ONone); if (p == DimPlace) Marked.on = false; if (p == PPop) Pl[PPop].open = true; }
				else if (PopupOpen) PopupOpen = false;
				else if (anyQ) { for (int k = 0; k < 3; ++k) ClearQ(k); Marked.on = false; }
				break;
			}
			case 8:   // a press outside our areas
				if (Ed.open) { Ed.open = false; Typing.store(ONone); }
				else if (PopupOpen) { PopupOpen = false; Typing.store(ONone); }
				else if (e.arg == 1) Typing.store(ONone);   // item pickup on the stash grid: the list stays
				else { CloseLists(); Typing.store(ONone); }
				break;
			case 9: Typing.store(ONone); break;   // texts and lists stay
			case 10: PadButton(e.arg); Refresh(); break;   // the next press goes by what stands there then
			case 11: PadShow(); break;
			case 12: Pick.drag = -1; DragBar = -1; break;
			case 14: StopJump(); break;
			case 13: if (Ed.open) Pick.Field(Pick.field >= 2 ? -1 : Pick.field + 1); break;   // the note, R, G, B, the note
			default: break;
		}
	}
	Refresh();
	SkTextSync();
}

auto __cdecl KeyFilter(const D2RL::PluginContext*, const D2RL::Input::KeyEvent* e, void*) noexcept -> D2RL::Input::KeyEventResult {
	if (!Active.load() || DialogUp.load()) return D2RL::Input::KeyEventResult::Continue;
	if (Typing.load() != ONone) return D2RL::Input::KeyEventResult::Block;
#ifdef _WIN32
	bool esc = false;
	{ std::lock_guard<std::mutex> g(ArLock); esc = Ar.escUse; }
	if (esc && e != nullptr && e->virtualKey == VK_ESCAPE) return D2RL::Input::KeyEventResult::Block;
#else
	(void)e;
#endif
	return D2RL::Input::KeyEventResult::Continue;
}

// ---- poll -------------------------------------------------------------------------------------------------------------------------
auto ModuleOn() -> bool { return SkorbisBundleOn() && SkorbisCfgBool(Sect, "enabled", true); }
auto Visible(WH h) -> bool {
	D2RL::Widgets::State st {};
	return h != None && widgets->getWidgetState(Ctx, h, &st) == D2RL::Widgets::Result::Success && st.visible;
}

auto CountSharedTabs() -> int {   // 0 = this loader cannot say, or not yet
	if (InvSvc == nullptr || !D2RL::HasInventoryServiceField(InvSvc, static_cast<std::uint32_t>(offsetof(D2RL::InventoryService, getContainerInfo) + sizeof(D2RL::Inventory::GetContainerInfoFn)))) return 0;
	bool sure = true;
	const int n = StashPages::Count([&](int page) {
		D2RL::Items::ItemPlace place {};
		place.structSize = D2RL::Items::ItemPlaceSize;
		place.container = D2RL::Items::ItemContainer::SharedStash;
		place.page = static_cast<std::uint32_t>(page);
		D2RL::Inventory::ContainerInfo info {};
		info.structSize = D2RL::Inventory::ContainerInfoSize;
		const auto res = InvSvc->getContainerInfo(Ctx, &place, &info);
		if (res != D2RL::Inventory::Result::Success && res != D2RL::Inventory::Result::NotFound) sure = false;
		return res == D2RL::Inventory::Result::Success;
	});
	if (!sure || n <= 0) return 0;
	static int told = 0;
	if (told != n) { told = n; Log("the shared stash has " + std::to_string(n) + " pages"); }
	return n;
}

void ReadTabAndPage() {
	const bool basic = Visible(W.basicBox), shared = Visible(W.sharedBox);
	Tab = ChronicleTabNow(!basic ? (Visible(W.advMat) ? 3 : 2) : shared ? 1 : 0);   // 2 Socketables, 3 Materials, 4 Chronicle
	CurPage = 0;
	if (Tab == 1 && W.navText != None) {
		char buf[160] = {};
		std::uint32_t need = 0;
		if (widgets->getText(Ctx, W.navText, buf, sizeof(buf), &need) == D2RL::Widgets::Result::Success) {
			int nums[2] = {0, 0}, k = 0;
			for (const char* q = buf; *q != 0 && k < 2; ++q) {
				if (*q >= '0' && *q <= '9') { nums[k++] = std::atoi(q); while (q[1] >= '0' && q[1] <= '9') ++q; }
			}
			CurPage = nums[0];
			if (nums[1] > 0 && (nums[1] != Pages || !PagesExact)) {   // remembered for the next start (rail before the Shared tab was opened)
				Pages = nums[1];
				PagesExact = true;
				if (SkorbisCfg(Sect, "pages_seen", "") != std::to_string(Pages)) (void)SkorbisCfgSet(Sect, "pages_seen", std::to_string(Pages));
			}
		}
	}
	if (PagesExact) return;
	// The Shared tab was not open yet, so its page text is empty. D2RLoader 1.4.2+: ask for every shared tab, the first missing one ends
	// the count. Older loaders: a guess (last count seen, highest page with an item), made again on every read - the items load after
	// the first one.
	if (const int n = CountSharedTabs(); n > 0) { Pages = n; PagesExact = true; return; }
	Pages = (std::max)(3, std::atoi(SkorbisCfg(Sect, "pages_seen", SkorbisCfg("stash_search", "pages_seen", "0").c_str()).c_str()));
	Pages = (std::max)(Pages, static_cast<int>(OnPage.size()) - 1);
}

std::chrono::steady_clock::time_point LastIndex {};
bool WasOpen = false;
bool PutAway = false;   // off: the parts of the stash that is open now are hidden
// The game shows all our parts when it builds the stash, "visible: false" in the layout or not. Put away while the stash is still closed, they do not
// flash up at the first opening, with this module on or off. Once per stash the game builds: a new game, Large Font Mode, mouse <-> controller.
// The handles stay good when it builds a new one, so a part nobody sees (SlPv) gets a place of our own: gone = a new stash.
WH Ready = None, ReadyMark = None;
constexpr D2RL::Widgets::Rect MarkRect {3, 5, 7, 11};
auto MarkStands() -> bool {
	D2RL::Widgets::Rect r {};
	return widgets->getWidgetRect(Ctx, ReadyMark, &r) == D2RL::Widgets::Result::Success && r.x == MarkRect.x && r.y == MarkRect.y && r.width == MarkRect.width && r.height == MarkRect.height;
}
auto NewStash(WH panel) -> bool { return panel != Ready || (ReadyMark != None && !MarkStands()); }
void SetReady(WH panel) {
	Ready = panel;
	ReadyMark = W.ok ? W.pv : None;
	if (ReadyMark == None) return;
	(void)widgets->setWidgetRect(Ctx, ReadyMark, &MarkRect);
	if (!MarkStands()) ReadyMark = None;   // does not work here: only a new panel counts
}
void GetReady(WH panel) {
	if (!NewStash(panel)) return;
	Cached.clear();
	if (Lookup()) { HideAll(); Log("parts put away before the stash opens"); }
	SetReady(panel);
}
void Opened() {
	SkLargeFont::Refresh(Ctx, Overlay);
	Cached.clear();
	if (!Lookup()) { Log("widgets not found (" + std::to_string(W.missing) + " missing) - is the data mod's \"Stash search\" on?"); return; }
#ifdef _WIN32
	if (!SkInputAdd(OnInput, TextWanted)) Log("could not watch the mouse - clicks, wheel and typing will not react.");
	if (SkCursorHook(StashSearchCursor) == 0) Log("the game's item tooltip can show under our lists: " + SkCursorStatus());
	else Log(SkCursorStatus());
#endif
	for (auto& e : Index) if (e.read == 2) { e.read = 1; e.fails = 0; ++TipsOld; }   // the texts stay until they are read again
	PagesExact = false;   // another character can have another number
	ListsOld = true;
	DragBar = -1;
	ImportTheirNotes();
	LoadNotes();
	for (auto& p : Pl) p = Place {};
	DimPlace = -1;
	PopupOpen = false; OnBarName.store(false); OnPopup.store(false); Ed.open = false; Marked.on = false; JumpTarget = -1; Typing.store(ONone); PadMode.store(PadClosed);
	PageScroll = 0; LastCur = -1;
	MouseX = MouseY = -1;
	LastIndex = {};
	Active.store(true);
	Shown = true;
	Log("open: " + std::to_string(W.found) + " widgets (" + std::to_string(W.missing) + " missing)");
}

// The list with rows under the mouse (with a controller: under the pointer), -1 = none. New texts do not change it: a click must hit the row it was meant for.
auto ListUnderMouse() -> int {
	std::lock_guard<std::mutex> g(ArLock);
	for (int p = 0; p < 3; ++p) {
		const auto& l = Ar.list[static_cast<std::size_t>(p)];
		if (l.on && ListOpen(p) && Pl[static_cast<std::size_t>(p)].any && In(MouseX, MouseY, l.x0, l.y0, l.x1, l.y1)) return p;
	}
	return -1;
}

void Poll() {
	RestoreMouse(false);
	ReadCfg();
	const bool on = ModuleOn();
	WH panel = None;
	const bool there = widgets->findPanel(Ctx, "BankExpansionLayout", &panel) == D2RL::Widgets::Result::Success, vis = there && Visible(panel);
	if (!vis || !on) {
		RestoreMouse(true);
		JumpTarget = -1;
		FastPoll.store(false);
		if (Active.load()) { Active.store(false); Typing.store(ONone); }
		PadMode.store(PadClosed);
		if (!there) Ready = ReadyMark = None;
		else if (!vis) GetReady(panel);
		// off: once more per opening, and again when the game changed the open stash (mouse <-> controller)
		if (!vis) PutAway = false;
		else {
			if (NewStash(panel)) PutAway = false;
			if (!PutAway) { Cached.clear(); if (Lookup()) HideAll(); SetReady(panel); PutAway = true; }
		}
		if (Shown && !vis) { std::lock_guard<std::mutex> g(MarkLock); MarkScr = {}; }
		Shown = Shown && vis;
		std::lock_guard<std::mutex> g(ArLock);
		Ar = Areas {};
		return;
	}
	PutAway = false;
	if (!Active.load()) Opened();
	if (!Active.load() || !W.ok) return;
	bool dialog = false;
	for (const char* name : {"DropGoldModal", "ConfirmationModal", "TextInputModal"}) {
		WH h = None;
		dialog = dialog || (widgets->findPanel(Ctx, name, &h) == D2RL::Widgets::Result::Success && Visible(h));
	}
	DialogUp.store(dialog);
	if (dialog) Typing.store(ONone);
	{
		D2RL::Widgets::ScreenRect r {};
		if (BgRect(r)) { std::lock_guard<std::mutex> g(ArLock); Ar.bg = r; Ar.open = true; }
		// mouse and controller have a stash of their own: the game changed it for the other one while it is open
		else if (D2RL::Widgets::State st {}; widgets->getWidgetState(Ctx, W.bg, &st) != D2RL::Widgets::Result::Success) { Active.store(false); Typing.store(ONone); PadMode.store(PadClosed); return; }
	}
	ReadTabAndPage();
	if (JumpTarget < 0 || Tab == JumpTab(JumpTarget)) RestoreMouse(true);   // the tab switched: cursor back at once
	const auto now = std::chrono::steady_clock::now();
	static int  pagesBefore = 0;
	static auto lastLists = now;
	bool looked = false;
	// once a second; a look that takes long (a very full stash) comes less often, so it never needs more than about 3 % of the time
	if (now - LastIndex > std::clamp(std::chrono::microseconds(static_cast<long long>(IndexMicros) * 35), std::chrono::microseconds(1000000), std::chrono::microseconds(5000000))) {
		looked = BuildIndex();
		LastIndex = now;
	}
	static bool readMore = false;
	readMore = ReadTips(ShownPage()) || readMore;
	const bool must = looked || ListsOld || Pages != pagesBefore;   // the lists hold places in the index
	const int  held = must || !readMore ? -1 : ListUnderMouse();
	if (must || (readMore && ((TipsLeft <= 0 && held < 0) || now - lastLists > std::chrono::milliseconds(300)))) {
		RunAll(held);
		ListsOld = false;
		readMore = held >= 0;   // this one comes when the mouse is off it
		pagesBefore = Pages;
		lastLists = now;
	}
	if (Marked.on && looked) {   // the marked item moved or is gone: drop the mark
		bool found = false;
		for (const auto& e : Index) if (e.h == Marked.h) { found = true; Marked.page = e.page; Marked.shared = e.shared; break; }
		if (!found) Marked.on = false;
	}
	if (Tab != 1) PopupOpen = false;
	HoverPopup();
	PadPoll();
	StepJump();
#ifdef _WIN32
	const bool hover = OnBarName.load() ? !PopupOpen && !PopupHush : PopupOpen && !PopupPinned;
	FastPoll.store(JumpTarget >= 0 || RestorePending || TipsLeft > 0 || hover);
#else
	FastPoll.store(JumpTarget >= 0 || TipsLeft > 0);
#endif
	Refresh();
}

std::atomic<bool> PollQueued {false};
void __cdecl PollUi(const D2RL::PluginContext*, void*) noexcept { PollQueued.store(false); Poll(); SkTextSync(); }

// the overlay draws above everything - also above the game's item tooltip, so the match frames / marker
// crossed it. A tooltip listener (adds nothing) tells when the game shows one; while it is up, no effect is drawn.
// Up = the listener ran in the last 200 ms, or its item is still the one under the cursor (Poll: HoverItem).
std::atomic<long long> TipAtMs {0};
std::atomic<D2RL::ItemHandle> TipItem {D2RL::InvalidItemHandle};
D2RL::SharedEvents::ListenerHandle TipListener = D2RL::SharedEvents::InvalidHandle;
auto NowMs() -> long long { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void __cdecl OnTooltip(const D2RL::PluginContext*, D2RL::SharedEvents::ItemTooltipEvent* e, void*) noexcept {
	TipAtMs.store(NowMs());
	TipItem.store(e != nullptr ? e->item : D2RL::InvalidItemHandle);
}
auto TipUp() -> bool {
	if (NowMs() - TipAtMs.load() < 200) return true;
	const auto t = TipItem.load();
	return t != D2RL::InvalidItemHandle && t == HoverItem.load();
}

// ---- found-item effect (overlay; selection_fx.cpp) ---------------------------------------------------------------------------------------------------------
void DrawOrbit(const D2RL::Overlay::Frame* frame) {
	MarkScreen m;
	{ std::lock_guard<std::mutex> g(MarkLock); m = MarkScr; }
	// the effect's clock starts when an item gets marked (or the mark moves)
	static float lastL = -1, lastT = -1;
	static auto start = std::chrono::steady_clock::now();
	if (TipUp()) return;   // never over the game's item tooltip
	for (const auto& f : m.frames) SelFxMatchFrame(Ctx, Overlay, frame->canvas, f[0], f[1], f[2], f[3]);
	if (!m.on || !Cfg.orbit) { lastL = lastT = -1; return; }
	if (m.l != lastL || m.t != lastT) { lastL = m.l; lastT = m.t; start = std::chrono::steady_clock::now(); }
	SelFxBox box;
	box.style = static_cast<SelFxStyle>(std::clamp(Cfg.style, 0, 2));
	box.colour = Cfg.colour.kind;
	box.own = Cfg.colour.rgb;
	box.l = m.l; box.t = m.t; box.r = m.r; box.b = m.b;
	box.gl = m.gl; box.gt = m.gt; box.gr = m.gr; box.gb = m.gb;
	box.elapsedMs = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
	box.speed = Cfg.speed;
	SelFxPaint(Ctx, Overlay, frame->canvas, box);
}

void __cdecl OnFrame(const D2RL::PluginContext* c, const D2RL::Overlay::Frame* frame, void*) noexcept {
	if (frame == nullptr) return;
	DrawOrbit(frame);
	static auto last = std::chrono::steady_clock::now();
	const auto now = std::chrono::steady_clock::now();
	if (now - last < std::chrono::milliseconds(FastPoll.load() ? 25 : Active.load() ? 150 : 250) || PollQueued.exchange(true)) return;
	last = now;
	if (threads->runOnUiThread(c, PollUi, nullptr) != D2RL::Threads::Result::Success) PollQueued.store(false);
}

// ---- console ------------------------------------------------------------------------------------------------------------------------
auto SkstashCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	std::string sizes;
	{ std::lock_guard<std::mutex> g(SizeLock); sizes = SizeInfo; }
	int shared = 0, minPage = 9999, maxPage = 0;
	for (const auto& e : Index) if (e.shared) { ++shared; minPage = (std::min)(minPage, e.page); maxPage = (std::max)(maxPage, e.page); }
	char line[1200];
	std::snprintf(line, sizeof(line), "skstash %s: %s, tab %d page %d/%d, last jump: %s, %zu items (%d shared, pages %d..%d), look at the items %d us (%d tooltips read, %d missing, %d to check), search grid[%d] \"%s\" %zu / bar[%d] \"%s\" %zu / pop[%d] \"%s\" %zu lines, mark %s (style %d, colour %d), jump %d, notes %zu (import: %s), grid scroll %d, grid %s, %d widgets (%d missing); %s",
		SKORBIS_BUNDLE_VERSION, Active.load() ? "open" : "closed", Tab, CurPage, Pages, JumpInfo.c_str(), Index.size(), shared, shared ? minPage : 0, maxPage, IndexMicros, TipCalls, TipsLeft, TipsOld,
		Cfg.gridMode, Pl[PGrid].q.c_str(), Pl[PGrid].lines.size(), Cfg.barMode, Pl[PBar].q.c_str(), Pl[PBar].lines.size(), Cfg.popOn ? Cfg.popMode : -1, Pl[PPop].q.c_str(), Pl[PPop].lines.size(),
		Marked.on ? "on" : "off", Cfg.style, static_cast<int>(Cfg.colour.kind), JumpTarget, Notes.size(), ImportInfo.c_str(), GridScroll, Cfg.gridOn ? "on" : "off",
		W.found, W.missing, sizes.c_str());
	command->plugin->WriteConsoleMessage(line);
	Log(line);
	return D2RL::ConsoleCommandResult::Handled;
}

auto Modes() -> std::vector<SkModel::Opt> { return {{"off", "Off"}, {"items", "Items"}, {"pages", "Pages"}, {"both", "Items + Pages"}}; }
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		H("Shared Page Grid"),
		B("Page grid between Stash and Inventory", Sect, "page_grid", "true"),
		B("Show it on every stash tab", Sect, "grid_all_tabs", "true", true),
		B("Page note on the page bar", Sect, "notes_on_bar", "true"),
		E("Grid search box", Sect, "grid_search", "both", Modes()),
		X("Right-click a page = note + colour."),
		H("Personal Tab Search"),
		E("Search box", Sect, "bar_search", "both", Modes()),
		H("Page Pop-up (arrow on the page bar)"),
		B("Pop-up", Sect, "popup", "true"),
		E("Pop-up search", Sect, "popup_search", "both", Modes()),
		B("Page cells while nothing is typed", Sect, "popup_pages", "true", true),
		H("Search Results"),
		SkModel::C("Search colour", Sect, "highlight", "130,197,255", false),
		B("Search the personal stash too", Sect, "search_personal", "true"),
		B("Search the Socketables tab", Sect, "search_socketables", "true"),
		B("Search the Materials tab", Sect, "search_materials", "true"),
		E("Socketables + Materials", Sect, "tab_groups", "first", {{"first", "First"}, {"last", "Last"}}),
		N("Min. search letters", Sect, "min_letters", "2", 1, 4, 1, U::Int),
		B("Item text when hovering a result", Sect, "item_text", "true"),
		B("Dim items that do not match", Sect, "dim", "true"),
		N("Dim strength", Sect, "dim_strength", "70", 20, 90, 10, U::Pct100, true),
		B("Mark the found item", Sect, "marker", "true"),
		E("Mark effect", Sect, "marker_style", "orbit", {{"orbit", "Orbit"}, {"starlight", "Starlight"}, {"embers", "Embers"}}),
		N("Effect speed", Sect, "marker_speed", "1.0", 0.25f, 3.0f, 0.25f, U::Raw, true),
		X("Page grid design + marker effects: Unique OC."),
	};
}

void ApplyNow() noexcept { CfgGen = 0xFFFFFFFF; }

// Service "stash-light" (stash_light_api.h): how bright another plugin's effect over the stash may be (the QoL Bundle's Perfect Items)
auto __cdecl StashLight(float l, float t, float r, float b) noexcept -> float {
	std::lock_guard<std::mutex> g(ArLock);
	if (!Ar.open || Ar.bg.width <= 1) return 1.0f;
	const float s = Ar.bg.width / PanelW;   // panel unit -> overlay pixel
	auto hit = [&](const LArea& a) {
		return a.on && l < Ar.bg.x + a.x1 * s && r > Ar.bg.x + a.x0 * s && t < Ar.bg.y + a.y1 * s && b > Ar.bg.y + a.y0 * s;
	};
	for (const auto& a : Ar.list) if (hit(a)) return 0.0f;
	if (hit(Ar.pv) || hit(Ar.pop) || hit(Ar.keys) || hit({Ar.note, Ar.noteX, Ar.noteY, Ar.noteX + NoteW, Ar.noteY + NoteH})) return 0.0f;
	// the grid cell under the rect's centre
	const float cx = (((l + r) * 0.5f - Ar.bg.x) / s - GX) / Cell, cy = (((t + b) * 0.5f - Ar.bg.y) / s - GY) / Cell;
	if (cx < 0 || cy < 0 || cx >= GCols || cy >= GRows) return 1.0f;
	return Ar.dim[static_cast<std::size_t>(static_cast<int>(cy) * GCols + static_cast<int>(cx))] ? Ar.dimLight : 1.0f;
}
const SkStashLight::Table LightApi {sizeof(SkStashLight::Table), StashLight};
void PublishLight(const D2RL::PluginContext* context) {
	const D2RL::PluginCommunicationService* comm = nullptr;
	D2RL::PluginCommunication::PublishServiceRequest rq {};
	rq.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
	rq.name           = SkStashLight::ServiceName;
	rq.serviceVersion = SkStashLight::Version;
	rq.tableSize      = sizeof(SkStashLight::Table);
	rq.table          = &LightApi;
	if (context->QueryService(&comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)
		|| comm->publishService(context, &rq) != D2RL::PluginCommunication::Result::Success) Log("service stash-light NOT published - effects of other plugins may cover the search.");
}

}  // namespace

auto StashSearchCovers(long x, long y) noexcept -> bool {
#ifdef _WIN32
	return CursorFilter(x, y);   // x, y are copies: only the answer counts
#else
	(void)x; (void)y;
	return false;
#endif
}
auto SkorbisTextW(const std::string& text, int pt) -> int { return TextW(text, ExocetW, pt) + ExSp * static_cast<int>(text.size()); }
auto SkorbisTipBox(const D2RL::Items::ItemInfo& item) -> SkTipBox {
	SkTipBox box;
	const auto raw = Lines(MakeTip(item.handle, item.quality).tip);
	std::vector<int> wide;
	for (const auto& l : raw) { wide.push_back(ExW(StripCodes(l))); box.w = (std::max)(box.w, wide.back()); }
	int col = 0;
	for (std::size_t i = 0; i < raw.size(); ++i) {
		int x = (box.w - wide[i]) / 2;
		auto& line = box.lines.emplace_back();
		for (const auto& [c, t] : CodeSegs(raw[i], col)) {
			col = c;
			if (t.empty()) continue;
			const int w = ExW(t);
			line.push_back({c == XRed ? 7 : std::clamp(c, 0, 6), x, w, t});
			x += w;
		}
	}
	return box;
}
auto StashSearchPadBusy() noexcept -> bool { return Active.load() && PadMode.load() != PadClosed; }
auto StashSearchTyping(bool stop) noexcept -> bool {
	const bool was = Active.load() && Typing.load() != ONone;
	if (stop) Typing.store(ONone);
	return was;
}
auto StashSearchCursor(long& x, long& y) noexcept -> bool {
#ifdef _WIN32
	if (CursorFilter(x, y)) return true;
#endif
	return ChronicleCursor(x, y);
}

void SkorbisItemSize(std::uint32_t code, int& w, int& h) noexcept { ItemSize(code, w, h); }

auto StashSearchInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Stash Navigation",
		.desc = "Search Items, Search Pages + Notes",
		.enSection = Sect,
		.enKey = "enabled",
		.apply = ApplyNow,
		.items = Items,
		.dataPanel = "BankExpansionLayout",
		.dataWidget = "SsBar",
	});
	if (context->QueryService(&InvSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(InvSvc, D2RL::InventoryServiceRequiredSize)) InvSvc = nullptr;
	if (context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)) ItemSvc = nullptr;
	if (context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceRequiredSize)) Tables = nullptr;
	if (context->QueryService(&Panels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(Panels, static_cast<std::uint32_t>(offsetof(D2RL::PanelService, getContainerView) + sizeof(D2RL::Panels::GetContainerViewFn)))) Panels = nullptr;
	if (InvSvc == nullptr || ItemSvc == nullptr) Log("no Inventory/Item service - search finds nothing.");
	if (context->QueryService(&Overlay) == D2RL::ServiceQueryResult::Success && D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		const D2RL::Overlay::CallbackRegistration cb {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, -23, OnFrame, nullptr};
		if (Overlay->registerFrameCallback(context, &cb, &FrameCb) != D2RL::Overlay::Result::Success) { Log("no overlay clock - stash search stays off."); return false; }
	} else { Log("no OverlayService - stash search stays off."); return false; }
	if (context->QueryService(&Input) == D2RL::ServiceQueryResult::Success && D2RL::HasInputServiceField(Input, D2RL::InputServiceRegisterKeyListenerFieldEnd)) {
		const D2RL::Input::KeyListenerRegistration kl {D2RL::Input::KeyListenerRegistrationSize, 0, KeyFilter, nullptr};
		if (Input->registerKeyListener(context, &kl, &KeyListener) != D2RL::Input::Result::Success) Log("key listener could not be registered - hotkeys may fire while typing.");
	}
	PadStart(context);
	{
		D2RL::SharedEvents::ItemTooltipListener tl {};
		tl.structSize = D2RL::SharedEvents::ItemTooltipListenerSize;
		tl.callback = OnTooltip;
		if (events == nullptr || events->registerItemTooltipListener(context, &tl, &TipListener) != D2RL::SharedEvents::Result::Success)
			Log("no tooltip listener - match frames may cross the game's item tooltip.");
	}
	if (!context->RegisterConsoleCommand("skstash", SkstashCommand, "Skorbis: Stash Navigation state (stash, search, notes)."))
		Log("console command skstash could not be registered.");
	PublishLight(context);
	Log("on (console skstash).");
	return true;
}

auto StashSearchOnUiMessage(const D2RL::SharedEvents::UiMessageEvent* event) noexcept -> bool {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || std::strcmp(event->target, PadTarget) != 0) return false;
	if (Active.load()) Queue(11, 0, 0, 0);
	return true;
}

void StashSearchUnload() noexcept {
	if (events != nullptr && TipListener != D2RL::SharedEvents::InvalidHandle) (void)events->unregisterItemTooltipListener(Ctx, TipListener);
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle) (void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
	if (Input != nullptr && KeyListener != D2RL::Input::InvalidKeyListenerHandle) (void)Input->unregisterKeyListener(Ctx, KeyListener);
	PadStop();
	Active.store(false);
}
