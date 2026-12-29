// Skorbis Safeguards Bundle - the "Extensions" tab in the game's Options window (next to Video / Audio / Gameplay / Controls).
//
// The data mod adds the 5th tab to settingspanelhd.json (SettingsPanelMessage:CheckChanges:SkorbisExtensionsPanel) and the page
// skorbisextensionspanelhd.json (the Safeguards data mod, mod.js optionsTabPage(); every position below = that function). Two views:
//   OVERVIEW  profile row (dropdown, "..." menu, "+", import, "?"), search box, then pooled slots: the bundle header (fold
//             triangle, name, the bundle's own check box = [bundle] enabled), one row per registered module (name, description,
//             check box = the module's on/off key, "Settings >"). Mouse wheel + scroll bar.
//   SETTINGS  the same profile row + search box on top (the profile can be seen and changed from both views), the
//             "Overview" button where the overview shows its count, then the tree (bundle, modules; the wheel scrolls it) on the left and the module's
//             settings on the right in the Options style: the game's check boxes, our own < value > and slider, colour swatches
//             + palette + Reset, section heads. The search box filters the overview there and the settings here.
// Search matches are blue, bold and underlined (ShowMatch), the typed text is blue, unsaved changes are purple.
// Changes are PENDING until Apply: Apply writes them to the tomls (one line each, every other line stays), Discard drops them,
// Default loads every default as pending. The game sends Apply / Discard only when its own sub-page has pending changes, so
// both are caught on the MOUSE PRESS (SDK input listener) while our tab is open; Default arrives as
// OptionsPanelMessage:ResetToDefaults and is consumed. Another tab or closing Options with pending changes shows a copy of the
// game's "Settings have changed" box; Apply / Discard there finish the action (the held-back CheckChanges is sent again).
// The game draws its Apply / Discard grey on our page, so gold copies lie over them while something is pending.
// PROFILES: named copies of the toml in Saved Games\Diablo II Resurrected\mods\<mod>\Skorbis\profiles (a D2RMM Install wipes
// the config folder). Pick one in the dropdown (loads as pending), "+" saves the current settings under a new name, "..." =
// rename / delete (2 clicks) / export to the clipboard / open the folder, the arrow imports a profile from the clipboard.
// Facts from the probes: table rows holding a control are hidden by the game -> fixed rects; the game's dropdown can't show
// runtime names, the carousel can't be read, getSliderValue returns float bits -> own controls.
// Mouse presses, drags, wheel and typing come from sk_input.cpp (shared code, SDK input listener + text session: D2RLoader
// 1.4.2+). On older loaders the page shows one line instead ("needs D2RLoader 1.4.2 or newer"). No engine hooks, no window hook.
// WHOSE SETTINGS: group 0 = the Skorbis UI Bundle through its service "extensions-settings" (ext_link.cpp, its toml = HostCfg);
// other bundles + plugins from their own toml (other_plugins.cpp, ext_link.cpp). The profile in use: our own toml (OwnCfg).
// An OLD UI Bundle (no service, its own tab on the same page): we stay out of the way, it runs the tab (TabMode::OldUi).
// Console "skext".

#include "large_font.h"
#include "safeguards.h"
#include "inventory_places.h"
#include "settings_model.h"
#include "colour_window.h"
#include "vault_pad.h"   // how a stick moves a pointer
#include "statbook_fontw.inc"   // ExocetW: label widths for the * marks

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/overlay.h>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <knownfolders.h>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

using namespace SkModel;

namespace {

auto PadUsed() -> bool;   // options_pad.inc: the player uses a controller now

using WH = D2RL::Widgets::WidgetHandle;
constexpr WH None = D2RL::Widgets::InvalidHandle;
constexpr const char* PageName = "SkorbisExtensionsPanel";
constexpr const char* Target   = "SkorbisExt";

// ---- geometry (= mod.js optionsTabPage) -------------------------------------------------------------------------
constexpr float PageW = 1730.0f;
constexpr int OvSlots = 13, OvY0 = 256, OvPitch = 70;   // overview slots (start under the search row)
constexpr int OvGap = 30, OvBottom = 1236;   // extra gap before every bundle header after the first; the footer sits at y 1250
constexpr int OvSearchX = 30, OvSearchY = 130, OvSearchW = 620, OvSearchH = 75;   // fallback only - RectSearch = the art's real rect
constexpr int PmX = 889, PmY = 92, PmW = 420, PmRowH = 44, PmRows = 4;          // the "..." profile menu
constexpr int DdX = 262, DdY = 30, DdW = 610, DdH = 56, DdListX = 264, DdListY = 88, DdRowH = 40, DdRows = 8;   // the Loot Filter's place
constexpr int BackX = 1308, BackY = 135, BackW = 359, BackH = 97;   // the settings view's "Overview" button (Btn_Dis_Ennable x 96/88)
constexpr int TrX = 30, TrY0 = 224, TrPitch = 46, TrW = 440;        // row 0 ("< Overview") is not shown: the bundle = y 270
constexpr int TrMods = 20, TrRows = 2 + TrMods;   // tree: < Overview, the bundle, up to 20 rows (modules, other group headers, plugins)
constexpr int TrGroups = 4;                       // group header widgets of the tree (TrGH0.. / TrGT0..), next to the first bundle's own row
constexpr int RowY0 = 350, RowPitch = 68, Rows = 13;
constexpr int SX = 1130, KnobRange = 408, KnobW = 63;   // the knob picture is 63 wide; at the end it stops 11 before the right arrow, as the game's
constexpr int PaneX = 500, PaneY = 260;
constexpr int ScrollKnobH = 60, ScrollKnobW = 26, ScrollMargin = 22;   // knob placed from the ScrollTrack rect
constexpr int BoxX = 238, BoxY = 372;                             // the game's ConfirmationModal frame (1254 x 540) centred in the page


// A red * after every setting that needs a restart of Diablo II (like the loader's settings) and the footer "* Changes require
// restarting D2R to take effect." whenever the footer has no message. The game's text boxes draw colour codes literally when a
// plugin sets their text, so the red parts are their own red text boxes (data mod OvStar*, PaneStar, RStar*, RLblR*, FootStar /
// FootNote). There is no text measuring in the SDK: the * goes at the label's x + its width in page units, measured from game
// screenshots (Exocet) for the labels that carry one. A label not in the table gets no * - a module with a restart setting adds
// its labels here.
auto SectionNeedsRestart(int s) -> bool { return SkModel::Sections()[static_cast<std::size_t>(s)].restart; }
auto SectionName(int s) -> const char* { return SkModel::Sections()[static_cast<std::size_t>(s)].name; }
struct LabelWidth { const char* text; int medium; int xlarge; int tree; };   // tree = the settings tree's font
constexpr LabelWidth LabelWidths[] = {
	{"Skorbis UI Bundle", 0, 489, 265},
};
// Labels not in the table: the Exocet advance widths (statbook_fontw.inc, per 1000 em) times a factor per font, measured from a game
// screenshot of the overview (2026-12-09: the 8 module names give 33.2..33.9 for medium; xlarge + tree from "Skorbis UI Bundle").
// Large Font Mode: a width measured at a normal size -> the width drawn now
auto Drawn(double width, int size) -> int { return static_cast<int>(width * SkLargeFont::Pt(size, SkLargeFont::PagePercent.load()) / size + 0.5); }
auto WidthOf(const std::string& t, bool xlarge, bool inTree = false) -> int {
	const int size = inTree ? 22 : (xlarge ? 40 : 26);
	for (const auto& l : LabelWidths) if (t == l.text) return Drawn(inTree ? l.tree : (xlarge ? l.xlarge : l.medium), size);
	int em = 0;
	for (const char ch : t) if (ch >= 32 && ch <= 126) em += ExocetW[ch - 32];
	const double k = inTree ? 0.0279 : (xlarge ? 0.0515 : 0.0335);
	return Drawn(em * k, size);
}

// ---- search match (blue, bold, underlined) ---------------------------------------------------------------------
enum Font : int { FSmall = 0, FMedium, FLarge, FXLarge };   // $SmallFontSize 22, $MediumFontSize 26, $LargeFontSize 38, $XLargeFontSize 40
constexpr double FontK[4] = {0.0279, 0.0335, 0.0489, 0.0515};   // as in WidthOf (large = xlarge x 38 / 40)
constexpr int    LineDy[4] = {12, 14, 19, 20};                  // the line under a match: units below the middle of its row
auto PartW(const std::string& t, Font f) -> int {
	int em = 0;
	for (const char ch : t) if (ch >= 32 && ch <= 126) em += ExocetW[ch - 32];
	constexpr int FontPt[4] = {22, 26, 38, 40};
	return Drawn(em * FontK[f], FontPt[f]);
}

// The orange *: a module whose part of the D2RMM data mod is missing (Section::dataPanel / dataWidget). Looked for each time the
// tab opens: 1 = panel found but not the widget (option unticked in D2RMM or an old data mod), 0 = there, -1 = panel not found
// (e.g. no HUD in the main menu) = no mark.
std::vector<int> DataState;
auto DataMissing(int s) -> bool { return s >= 0 && s < static_cast<int>(DataState.size()) && DataState[static_cast<std::size_t>(s)] == 1; }

const D2RL::PluginContext*     Ctx     = nullptr;
const D2RL::OverlayService*    Overlay = nullptr;
const D2RL::InputService*      Input   = nullptr;
D2RL::Overlay::CallbackHandle  FrameCb = D2RL::Overlay::InvalidCallbackHandle;
D2RL::Input::KeyListenerHandle KeyListener {};

std::atomic_bool Active {false}, PollQueued {false}, Typing {false}, PopupOpen {false}, BoxOpen {false}, Passthrough {false};
// The game's Apply / Discard look disabled while our tab has nothing pending, like the game's own tabs.
// GameBtnState = what we last showed (-1 unknown, 0 grey = the game's own look, 1 our gold copies on top).
std::atomic_bool GameBtnOn {true};
int GameBtnState = -1;

// ---- widgets (looked up once, when the tab is first opened) ----------------------------------------------------
struct RowW { WH head = None, line = None, lbl = None, lblP = None, tog = None, track = None, knob = None, num = None, prev = None, next = None, val = None, sw = None, col = None, rst = None, lblR = None, star = None, lblD = None, lblN = None, lblM = None; };
struct MatchW { WH m = None, mx = None, u = None; std::array<WH, 4> suf {}; };   // the parts of a text with a search match
struct Widgets {
	bool ok = false;
	std::array<MatchW, OvSlots> mHead {}, mName {}, mDesc {};   // overview: bundle header, module name, description / hit line
	std::array<MatchW, Rows> mRowHead {}, mRowLbl {};           // settings: section head, label
	WH ovSearchTyped = None;
	WH root = None, accept = None, deflt = None, cancel = None, save = None, del = None, applyOn = None, discardOn = None;
	WH profLbl = None, ddBox = None, ddText = None;
	WH profOpt = None, profAdd = None, profImp = None, profHelp = None, ovDivider = None, ovCount = None, ovSearchBg = None, ovSearchText = None;
	std::array<WH, PmRows> pmRow {}, pmRowT {};
	std::array<std::array<D2RL::Widgets::Rect, 13>, OvSlots> ovBase {};   // layout rects of each slot's widgets (y moved per line)
	std::array<int, OvSlots> ovShift {};                                   // how far its description stands to the right of its column
	std::array<int, OvSlots> ovY {};                                       // y each slot was last moved to
	struct Slot { WH tri = None, head = None, name = None, nameD = None, desc = None, descD = None, tog = None, set = None, note = None, line = None, nameP = None, nameR = None, descR = None; };
	std::array<Slot, OvSlots> ov {};
	WH boxDim = None, boxFrame = None, boxText = None, boxApply = None, boxDiscard = None;
	std::array<D2RL::Widgets::Rect, 5> boxRect {};   // layout rects (6000 units left of their place)
	WH ovBack = None, trHi = None, trTri = None, vdiv = None, paneTitle = None, paneLine = None;
	std::array<WH, 12> ovStar {}, trStar {}; WH ovStarH = None, paneStar = None, footStar = None, footNote = None;   // restart markers
	std::array<WH, TrGroups> trGH {}, trGT {};   // the tree's headers of the other groups + their triangles
	std::array<WH, 8> ovStarO {}, trStarO {}; WH footP = None, paneStarO = None, footStarO = None, footNoteO = None;           // data mod markers (orange)
	std::array<WH, TrRows> tr {}, trP {}, trR {}, trD {};
	std::array<RowW, Rows> row {};
	WH scroll = None, scrollTrack = None, ovTrack = None, foot = None;
	std::array<WH, DdRows> ddRow {}, ddRowT {};
	WH ddHi = None;
	int found = 0, missing = 0;
	std::vector<WH> all;   // every widget Find() found on our page (ShowNeedsLoader hides them all)
} W;

void Log(const std::string& s) { if (Ctx != nullptr) Ctx->LogInfo(("Extensions tab: " + s).c_str()); }
auto Find(const D2RL::PluginContext* c, const char* name) -> WH {
	WH h = None;
	if (widgets->findWidget(c, W.root, name, &h) != D2RL::Widgets::Result::Success) { ++W.missing; Log(std::string("missing widget ") + name); return None; }
	++W.found;
	W.all.push_back(h);
	return h;
}
void Vis(const D2RL::PluginContext* c, WH h, bool on) { if (h != None) (void)widgets->setWidgetVisible(c, h, on); }
void Text(const D2RL::PluginContext* c, WH h, const std::string& t) { if (h != None) (void)widgets->setText(c, h, t.c_str()); }
void Move(const D2RL::PluginContext* c, WH h, int x, int y, int w, int hh) {
	if (h == None) return;
	const D2RL::Widgets::Rect r {x, y, w, hh};
	(void)widgets->setWidgetRect(c, h, &r);
}
void Sprite(const D2RL::PluginContext* c, WH h, const char* file, int x, int y, int w, int hh) {
	if (h == None) return;
	const D2RL::Widgets::Rect r {x, y, w, hh};
	(void)widgets->setImageSprite(c, h, file, &r);
}
void Toggle(const D2RL::PluginContext* c, WH h, bool on) { if (h != None) (void)widgets->setToggleState(c, h, on); }
auto Toggled(const D2RL::PluginContext* c, WH h, bool& on) -> bool { return h != None && widgets->getToggleState(c, h, &on) == D2RL::Widgets::Result::Success; }
auto InR(float x, float y, int l, int t, int w, int h) -> bool { return x >= l && x <= l + w && y >= t && y <= t + h; }
auto RowY(int r) -> int { return RowY0 + r * RowPitch; }
// ---- state ------------------------------------------------------------------------------------------------------
std::map<std::string, std::string> Pending;   // "section\nkey" -> value
std::string LoadedProfile;                    // pending came from this profile ("" = manual)
bool        Settings = false;                 // false = overview, true = settings view
int         Sel = 0, Scroll = 0, PopupRow = -1, DragRow = -1;
bool        DdOpen = false, NameMode = false;
std::string Query, NameText, Footer;
std::vector<std::string> Profiles;            // shown in the dropdown after "Default"
std::vector<Item> Shown;
std::map<int, std::string> LastOn;           // module -> its last "on" value (for on/off keys that are not true / false)
// overview lines: -1 = UI bundle header, 0..SectionCount()-1 = module rows
std::vector<int> OvLines;
// overview search hits - line -(100 + s) = "+ N settings: ..." under module s
std::vector<int> OvHits;
std::vector<std::string> OvHitText;
bool        PmOpen = false;                  // the "..." menu
std::string RenameFrom;                      // NameMode for a rename (else: new profile)
std::chrono::steady_clock::time_point PmDeleteArmedAt {};
bool        PmDeleteArmed = false;
struct PRect { int x = 0, y = 0, w = 0, h = 0; };
PRect RectOpt, RectAdd, RectImp;             // the profile buttons in page units (ReadRects)
PRect RectSearch;                            // the overview search art (LootFilter_InputSlot, ~1000 wide) in page units
auto InSearch(float x, float y) -> bool {
	return RectSearch.w > 1 ? x >= RectSearch.x && x <= RectSearch.x + RectSearch.w && y >= RectSearch.y && y <= RectSearch.y + RectSearch.h
	                        : x >= OvSearchX && x <= OvSearchX + OvSearchW && y >= OvSearchY && y <= OvSearchY + OvSearchH;
}
int         OvScroll = 0;
bool        DragScroll = false;
std::string BoxTarget;                       // the CheckChanges target the box holds back ("Close" or a panel name)

// the search text in a shown text: position + length, at or after `from`; "color" also finds "colour" and the reverse
auto FindMatch(const std::string& t, std::size_t from, std::size_t& len) -> std::size_t {
	if (Query.find_first_not_of(' ') == std::string::npos || from >= t.size()) return std::string::npos;
	const std::string low = Lower(t);
	std::string q[3] = {Lower(Query), Lower(Query), Lower(Query)};
	for (std::size_t at = 0; (at = q[1].find("colour", at)) != std::string::npos;) q[1].replace(at, 6, "color");
	for (std::size_t at = 0; (at = q[2].find("color", at)) != std::string::npos; at += 6) if (q[2].compare(at, 6, "colour") != 0) q[2].replace(at, 5, "colour");
	for (const auto& one : q) {
		const std::size_t at = low.find(one, from);
		if (at != std::string::npos) { len = one.size(); return at; }
	}
	return std::string::npos;
}
void HideMatch(const D2RL::PluginContext* c, const MatchW& w) {
	for (WH h : {w.m, w.mx, w.u}) Vis(c, h, false);
	for (WH h : w.suf) Vis(c, h, false);
}
// a text whose box `main` stands at x, y: before the match | match | after it (suf = the rest's colour). No match = the plain text.
void ShowMatch(const D2RL::PluginContext* c, const MatchW& w, WH main, const std::string& t, int x, int y, int h, Font f, std::size_t suf = 0, std::size_t from = 0) {
	HideMatch(c, w);
	std::size_t len = 0;
	const std::size_t at = w.m == None ? std::string::npos : FindMatch(t, from, len);
	if (at == std::string::npos) { Text(c, main, t); Vis(c, main, true); return; }
	const std::string pre = t.substr(0, at), mid = t.substr(at, len);
	std::string post = t.substr(at + len);
	const int x1 = x + PartW(pre, f), wm = PartW(mid, f);
	const std::size_t sp = (std::min)(post.find_first_not_of(' '), post.size());   // the text box drops leading spaces: they move the rest instead
	const int x2 = x1 + wm + PartW(post.substr(0, sp), f);
	post.erase(0, sp);
	Text(c, main, pre); Vis(c, main, !pre.empty());
	Text(c, w.m, mid); Move(c, w.m, x1, y, wm + 60, h); Vis(c, w.m, true);
	Text(c, w.mx, mid); Move(c, w.mx, x1 + 2, y, wm + 60, h); Vis(c, w.mx, true);
	Move(c, w.u, x1, y + h / 2 + LineDy[f], (std::max)(wm, 2), 2); Vis(c, w.u, true);
	if (post.empty()) return;
	const WH r = w.suf[suf];
	Text(c, r, post); Move(c, r, x2, y, PartW(post, f) + 60, h); Vis(c, r, true);
}

auto PKey(const char* s, const char* k) -> std::string { return std::string(s) + "\n" + k; }
// an item of another plugin = "plugin.<id>.<section>\nkey" (the same table name in profile files)
auto IKey(const Item& it) -> std::string { return it.file[0] == '\0' ? PKey(it.section, it.key) : "plugin." + std::string(it.file) + "." + it.section + "\n" + it.key; }
// A "unique" choice the UI Bundle's file does not name has its default, but not when another slot in the file has that button (a file written by
// hand): then it counts as the empty one, as in the UI Bundle itself.
auto DefaultTaken(const Item& it) -> bool {
	if (it.unique == nullptr || it.file[0] != '\0' || std::strcmp(it.def, it.unique) == 0 || !HostCfgNames(it.def) || HostCfg(it.section, it.key, "") != "") return false;
	for (int s = 0; s < SkModel::SectionCount(); ++s) {
		if (SkModel::Sections()[static_cast<std::size_t>(s)].file[0] != '\0') continue;
		for (const Item& o : SkModel::Items(s)) {
			if (o.type != T::Enum || o.unique == nullptr || std::strcmp(o.unique, it.unique) != 0 || HostCfg(o.section, o.key, "") != it.def) continue;
			for (const auto& choice : o.options) if (std::strcmp(choice.value, it.def) == 0) return true;   // a button in a window it does not fit counts for nothing
		}
	}
	return false;
}
auto Saved(const Item& it) -> std::string {
	if (DefaultTaken(it)) return it.unique;
	const std::string v = it.file[0] == '\0' ? HostCfg(it.section, it.key, it.def) : OtherCfg(it.file, it.section, it.key, it.def);
	return it.type == T::Colour ? SkModel::OldName(v) : v;
}
auto GroupOf(int s) -> int { return s >= 0 && s < SkModel::SectionCount() ? SkModel::Sections()[static_cast<std::size_t>(s)].group : 0; }
auto IsOther(int s) -> bool { return GroupOf(s) == SkModel::GroupOther; }
auto CountGroup(int g) -> int { int n = 0; for (const auto& s : SkModel::Sections()) if (s.group == g) ++n; return n; }
// the groups in the order they are shown ("Other plugins" last), without empty ones; this bundle always
auto GroupOrder() -> std::vector<int> {
	std::vector<int> v;
	// group 0 = the bundle behind the settings service (UI Bundle): shown whenever it answered, else (no UI Bundle) not at all
	for (int g = 0; g < static_cast<int>(SkModel::Groups().size()); ++g) if ((g == 0 && ExtLinkConnected()) || CountGroup(g) > 0) v.push_back(g);
	std::stable_sort(v.begin(), v.end(), [](int a, int b) { return SkModel::GroupRank(a) < SkModel::GroupRank(b); });
	return v;
}
// list lines: s >= 0 a section, -1 - g the header of group g, -9.. unused, <= -100 a search hit line
auto HeadLine(int g) -> int { return g >= 8 ? -2 - g : -1 - g; }   // -9 stays free
auto IsHeader(int line) -> bool { return line < 0 && line > -100 && line != -9; }
auto LineGroup(int line) -> int { return line < -9 ? -2 - line : -1 - line; }
// the on/off boxes as items, so they go through the same Saved / Cur / SetItem as every setting (file "" = our own toml)
auto EnItem(const SkModel::Section& s) -> Item {
	Item it {SkModel::T::Bool, "", s.enSection, s.enKey, s.enDefault};
	it.file = s.file;
	return it;
}
auto BundleItem(int g) -> Item {
	Item it {SkModel::T::Bool, "", "bundle", "enabled", "true"};
	it.file = SkModel::Groups()[static_cast<std::size_t>(g)].file.c_str();
	return it;
}
// a module with an unsaved change: its on/off key or one of its settings is pending (name shown in purple)
auto SectionPending(int sct) -> bool {
	if (Pending.empty() || sct < 0 || sct >= SkModel::SectionCount()) return false;
	const auto& sec = SkModel::Sections()[static_cast<std::size_t>(sct)];
	if (sec.enKey[0] != '\0' && Pending.count(IKey(EnItem(sec))) > 0) return true;
	for (const auto& it : SkModel::Items(sct)) if (it.type != SkModel::T::Head && it.type != SkModel::T::Text && Pending.count(IKey(it)) > 0) return true;
	return false;
}
auto Cur(const Item& it) -> std::string {
	const auto p = Pending.find(IKey(it));
	return p != Pending.end() ? p->second : Saved(it);
}
auto CurNum(const Item& it) -> float {
	const std::string v = Cur(it);
	char* end = nullptr;
	const float f = std::strtof(v.c_str(), &end);
	return end == v.c_str() ? std::strtof(it.def, nullptr) : f;
}
void SetPending(const Item& it, const std::string& v) {
	if (Saved(it) == v) Pending.erase(IKey(it));   // back to the saved value
	else Pending[IKey(it)] = v;
	if (!SharedPagesIs(it.file)) LoadedProfile.clear();   // the loader's pages are in no profile
}
// a "unique" choice (Inventory Buttons, Stash Buttons: a button stands in one slot only) moves here: the other item of the same bundle that holds
// it, on whatever page, gets the empty value. The arrows go through all choices one by one, so an item that lost its value to one that only
// passed by gets it back: only from the item that is being changed right now, and only one, else a button would stand in two slots.
struct Taken { Item from; std::string by, value; };
std::vector<Taken> Took;   // the last change of such an item: empty or one
void SetItem(const Item& it, const std::string& v) {
	const std::string old = Cur(it);
	SetPending(it, v);
	if (it.type != T::Enum || it.unique == nullptr || v == old) return;
	const auto took = std::exchange(Took, {});
	if (!took.empty() && took[0].by == IKey(it) && took[0].value == old && Cur(took[0].from) == took[0].from.unique) SetPending(took[0].from, old);
	if (v == it.unique) return;
	for (int s = 0; s < SkModel::SectionCount(); ++s) {
		if (std::strcmp(SkModel::Sections()[static_cast<std::size_t>(s)].file, it.file) != 0) continue;
		for (const Item& o : SkModel::Items(s)) {
			if (o.type != T::Enum || o.unique == nullptr || std::strcmp(o.unique, it.unique) != 0 || IKey(o) == IKey(it) || Cur(o) != v) continue;
			SetPending(o, o.unique);
			if (Took.empty()) Took.push_back({o, IKey(it), v});
		}
	}
}
auto ModuleOn(int s) -> bool {
	const auto& e = SkModel::Sections()[static_cast<std::size_t>(s)];
	return e.enKey[0] == '\0' || Cur(EnItem(e)) != e.enOff;   // other plugins: no on/off key
}
auto BundleOn(int g = 0) -> bool { return g == SkModel::GroupOther || Cur(BundleItem(g)) == "true"; }
// a module that stands down although it is switched on (e.g. Charm Inventory while Dimentio's plugin is loaded): its reason, else nullptr
auto StandDown(int s) -> const char* {
	return SkModel::Note(s);   // local sections: their note(); the service bundle's: through the service
}
// a module name's colour: 1 purple = unsaved change, 2 grey = module or bundle off or standing down (its data mod part does not matter then),
// 3 red = its data mod part is missing, 0 normal
auto NameColour(int s) -> int {
	if (SectionPending(s)) return 1;
	if (IsOther(s)) return 0;   // other plugins: not switched by our bundle box
	if (!ModuleOn(s) || StandDown(s) != nullptr || !BundleOn(GroupOf(s))) return 2;
	return DataMissing(s) ? 3 : 0;
}
// the orange * + footer note: only for a module that is on (a module that is off does not need its data mod part)
auto WarnMissing(int s) -> bool { return DataMissing(s) && StandDown(s) == nullptr && ModuleOn(s) && BundleOn(GroupOf(s)); }
auto AnyWarn() -> bool { for (int s = 0; s < SkModel::SectionCount(); ++s) if (WarnMissing(s)) return true; return false; }
void SetModuleOn(int s, bool on) {
	const auto& e = SkModel::Sections()[static_cast<std::size_t>(s)];
	const std::string cur = Cur(EnItem(e));
	if (cur != e.enOff) LastOn[s] = cur;
	const auto last = LastOn.find(s);
	const std::string onValue = std::string(e.enOff) == "false" ? std::string("true") : (last != LastOn.end() ? last->second : std::string(e.enDefault));
	SetItem(EnItem(e), on ? onValue : std::string(e.enOff));
}
// the settings tree: row j -> a header line or a section; row 0 = -9 (never shown). Row 1 stays: the header of the group the first row below
// belongs to. The rows from 2 on scroll (wheel over the tree). A folded group (same state as in the overview) shows its header only.
int TrScroll = 0;
auto TreeAll() -> std::vector<int> {
	std::vector<int> v;
	for (int g : GroupOrder()) {
		v.push_back(HeadLine(g));
		if (SkModel::Groups()[static_cast<std::size_t>(g)].open) for (int s = 0; s < SectionCount(); ++s) if (GroupOf(s) == g) v.push_back(s);
	}
	return v;
}
auto MaxTrScroll() -> int { return (std::max)(0, static_cast<int>(TreeAll().size()) - 1 - TrMods); }
auto TreeLines() -> std::vector<int> {
	const auto all = TreeAll();
	std::vector<int> v {-9};
	if (all.empty()) return v;
	TrScroll = std::clamp(TrScroll, 0, MaxTrScroll());
	const std::size_t top = static_cast<std::size_t>(1 + TrScroll);
	int head = all[0];
	for (std::size_t j = 0; j < top && j < all.size(); ++j) if (all[j] < 0) head = all[j];
	v.push_back(head);
	for (std::size_t j = top; j < all.size() && v.size() < static_cast<std::size_t>(TrRows); ++j) v.push_back(all[j]);
	return v;
}
// a click on a header: folds or unfolds the group; its header stays in view
void TreeFold(int line) {
	auto& open = SkModel::Groups()[static_cast<std::size_t>(LineGroup(line))].open;
	open = !open;
	const auto all = TreeAll();
	for (std::size_t j = 0; j < all.size(); ++j) if (all[j] == line) TrScroll = (std::min)(TrScroll, static_cast<int>(j));
}
// scrolls the tree just as far as needed to show this section; its group unfolds
void TreeShow(int s) {
	SkModel::Groups()[static_cast<std::size_t>(GroupOf(s))].open = true;
	const auto all = TreeAll();
	for (std::size_t j = 1; j < all.size(); ++j) if (all[j] == s) {
		const int at = static_cast<int>(j) - 1;
		TrScroll = std::clamp(TrScroll, at - TrMods + 1, at);
		return;
	}
}
auto TreeRowOf(int s) -> int {
	const auto v = TreeLines();
	for (std::size_t j = 0; j < v.size(); ++j) if (v[j] == s) return static_cast<int>(j);
	return -1;
}
void BuildOvLines() {
	OvLines.clear();
	if (Query.empty() || Settings) {
		for (int g : GroupOrder()) {
			OvLines.push_back(HeadLine(g));
			if (SkModel::Groups()[static_cast<std::size_t>(g)].open) for (int s = 0; s < SectionCount(); ++s) if (GroupOf(s) == g) OvLines.push_back(s);
		}
		return;
	}
	// the overview search filters bundles, modules and their settings
	const std::string q = Lower(Query);
	auto has = [&](const std::string& t) { return Haystack(t).find(q) != std::string::npos; };
	std::vector<int> mods;
	OvHits.assign(static_cast<std::size_t>(SectionCount()), 0);
	OvHitText.assign(static_cast<std::size_t>(SectionCount()), std::string());
	for (int s = 0; s < SectionCount(); ++s) {
		std::string first, group;
		for (const auto& it : Items(s)) {
			if (it.type == T::Head) { group = it.label; continue; }
			if (it.type == T::Text) continue;
			if (!has(std::string(it.label) + " " + group + " " + it.key)) continue;
			if (std::string(it.label) == SectionName(s)) continue;   // the module's own on/off box is the module row itself
			if (OvHits[static_cast<std::size_t>(s)]++ == 0) first = std::string(SectionName(s)) + " > " + (group.empty() ? std::string(it.label) : group + ": " + it.label);
		}
		const int n = OvHits[static_cast<std::size_t>(s)];
		// the line runs to the page's right edge (500 .. 1660): too long = without the module's name (it stands right above), then cut
		const std::string count = "+ " + std::to_string(n) + (n == 1 ? " setting: " : " settings, first: ");
		const auto wide = [&](const std::string& t) { return PartW(count + t, FSmall) > 1150; };
		if (wide(first)) first.erase(0, first.find(" > ") + 3);
		if (wide(first)) { while (!first.empty() && wide(first + "...")) first.pop_back(); first += "..."; }
		OvHitText[static_cast<std::size_t>(s)] = n == 0 ? std::string() : count + first;
		if (has(std::string(SectionName(s)) + " " + Sections()[static_cast<std::size_t>(s)].desc) || n > 0) mods.push_back(s);
	}
	for (int g : GroupOrder()) {
		std::vector<int> in;
		for (int s : mods) if (GroupOf(s) == g) in.push_back(s);
		if (in.empty() && !has(SkModel::Groups()[static_cast<std::size_t>(g)].name)) continue;
		OvLines.push_back(HeadLine(g));
		for (int s : in) {
			OvLines.push_back(s);
			if (OvHits[static_cast<std::size_t>(s)] > 0) OvLines.push_back(-(100 + s));
		}
	}
}
// y of each shown line from OvScroll on; -1 = below the list (slot hidden)
auto OvLineY(int slot) -> int {
	int y = OvY0;
	for (int i = 0; i <= slot; ++i) {
		const int li = OvScroll + i;
		if (li >= static_cast<int>(OvLines.size())) return -1;
		if (i > 0 && IsHeader(OvLines[static_cast<std::size_t>(li)])) y += OvGap;
		if (i == slot) return y + OvPitch <= OvBottom ? y : -1;
		y += OvPitch;
	}
	return -1;
}
auto FitsFrom(int start) -> bool {
	int y = OvY0;
	for (int li = start, i = 0; li < static_cast<int>(OvLines.size()); ++li, ++i) {
		if (i >= OvSlots) return false;
		if (i > 0 && IsHeader(OvLines[static_cast<std::size_t>(li)])) y += OvGap;
		if (y + OvPitch > OvBottom) return false;
		y += OvPitch;
	}
	return true;
}
auto MaxOvScroll() -> int {
	for (int s = 0; s < static_cast<int>(OvLines.size()); ++s) if (FitsFrom(s)) return s;
	return 0;
}
auto OvSlotAt(float y) -> int {   // overview slot under a page y, -1 = none
	for (int i = 0; i < OvSlots; ++i) { const int ly = OvLineY(i); if (ly >= 0 && y >= ly && y < ly + OvPitch) return i; }
	return -1;
}
auto PendingLine() -> std::string {
	return std::to_string(Pending.size()) + (Pending.size() == 1 ? " unsaved change" : " unsaved changes") + (PadUsed() ? " - X / Square applies, Y / Triangle discards." : " - Apply keeps, Discard drops.");
}

// ---- profiles ---------------------------------------------------------------------------------------------------
// Saved Games\Diablo II Resurrected\mods\<mod>\Skorbis\profiles - survives a D2RMM Install (which wipes the config folder).
auto ConfigDir() -> std::filesystem::path {   // <game>\mods\<mod>\d2rloader\config
	if (Ctx == nullptr || Ctx->contextSize < offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) || Ctx->pluginConfigPath == nullptr) return {};
	return std::filesystem::path(Ctx->pluginConfigPath).parent_path();
}
auto ModName() -> std::wstring {
	if (Ctx != nullptr && Ctx->contextSize >= offsetof(D2RL::PluginContext, activeMod) + sizeof(void*) && Ctx->activeMod != nullptr && Ctx->activeMod[0] != 0) {
		const std::string m = Ctx->activeMod;
		return std::wstring(m.begin(), m.end());
	}
	const auto cfg = ConfigDir();
	return cfg.empty() ? std::wstring(L"Skorbis") : cfg.parent_path().parent_path().filename().wstring();
}
auto ProfileDir() -> std::filesystem::path {
	static std::filesystem::path cached;
	if (!cached.empty()) return cached;
	std::filesystem::path base;
#ifdef _WIN32
	PWSTR saved = nullptr;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_SavedGames, 0, nullptr, &saved)) && saved != nullptr) base = saved;
	if (saved != nullptr) CoTaskMemFree(saved);
#endif
	if (base.empty()) { const auto cfg = ConfigDir(); return cfg.empty() ? cfg : cfg / L"profiles"; }
	cached = base / L"Diablo II Resurrected" / L"mods" / ModName() / L"Skorbis" / L"profiles";
	return cached;
}
auto SafeName(const std::string& n) -> bool {
	if (n.empty() || n.size() > 24 || n == "Default" || n == "Custom") return false;
	for (char ch : n) if (!(std::isalnum(static_cast<unsigned char>(ch)) || ch == ' ' || ch == '\'' || ch == '-' || ch == '_')) return false;
	return n.front() != ' ' && n.back() != ' ';
}
void ListProfiles() {
	Profiles.clear();
	std::error_code ec;
	const auto dir = ProfileDir();
	if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return;
	try {
		for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
			if (!e.is_regular_file(ec) || e.path().extension() != L".toml") continue;
			const std::wstring wn = e.path().stem().wstring();
			if (std::any_of(wn.begin(), wn.end(), [](wchar_t ch) { return ch > 126; })) continue;   // ASCII names only
			std::string n; for (wchar_t ch : wn) n.push_back(static_cast<char>(ch));   // ASCII only (checked above)
			if (SafeName(n)) Profiles.push_back(n);
		}
	} catch (...) {}
	std::sort(Profiles.begin(), Profiles.end());
	if (Profiles.size() > static_cast<std::size_t>(DdRows - 1)) Profiles.resize(DdRows - 1);
}
auto Trim(std::string s) -> std::string {
	while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
	std::size_t a = 0;
	while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
	return s.substr(a);
}
// tiny toml reader for a profile file: [section] + key = value (quotes and comments stripped)
auto ReadProfile(const std::string& name) -> std::map<std::string, std::string> {
	std::map<std::string, std::string> out;
	std::ifstream f;
	try { f.open(ProfileDir() / std::filesystem::path(name + ".toml")); } catch (...) { return out; }
	std::string line, sec;
	while (std::getline(f, line)) {
		bool q = false;
		for (std::size_t i = 0; i < line.size(); ++i) { if (line[i] == '"') q = !q; else if (line[i] == '#' && !q) { line.resize(i); break; } }
		line = Trim(line);
		if (line.empty()) continue;
		if (line.front() == '[' && line.back() == ']') { sec = Trim(line.substr(1, line.size() - 2)); continue; }
		const auto eq = line.find('=');
		if (eq == std::string::npos) continue;
		std::string k = Trim(line.substr(0, eq)), v = Trim(line.substr(eq + 1));
		if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
		out[sec + "\n" + k] = v;
	}
	return out;
}
// every keyed item of every section
auto AllItems() -> std::vector<Item> {
	std::vector<Item> v;
	for (int s = 0; s < SectionCount(); ++s) for (auto& it : Items(s)) if (it.key[0] != 0) v.push_back(it);
	return v;
}
void LoadProfile(const std::string& name) {
	Pending.clear();
	Took.clear();
	const bool deflt = name == "Default";
	auto vals = deflt ? std::map<std::string, std::string> {} : ReadProfile(name);
	if (!deflt) {   // the button slots: a profile from before the first places of today does not know every button (inventory_places.h)
		const auto key = [](int p) { return PKey(SkPlaces::Sects[p / SkPlaces::Slots], SkPlaces::Keys[p % SkPlaces::Slots]); };
		SkPlaces::Lines lines;
		for (int p = 0; p < SkPlaces::Count; ++p) if (const auto f = vals.find(key(p)); f != vals.end()) lines[static_cast<std::size_t>(p)] = f->second;
		const auto mark = vals.find(PKey(SkFirst::MarkSection, SkFirst::MarkKey));
		lines = SkPlaces::Profile(lines, mark != vals.end() && mark->second == SkFirst::Mark);
		for (int p = 0; p < SkPlaces::Count; ++p) if (const auto& line = lines[static_cast<std::size_t>(p)]; line) vals[key(p)] = *line;
	}
	for (const auto& it : AllItems()) {
		const auto f = vals.find(IKey(it));
		if (it.file[0] != '\0') {   // other plugins (Skorbis 2026-12-09): never their [d2rl] match keys; Default only when the default is known
			if (!it.profile) continue;
			if (deflt ? !it.known : f == vals.end()) continue;   // a profile without the plugin leaves its values alone
		}
		SetItem(it, f == vals.end() ? std::string(it.def) : it.type == T::Colour ? SkModel::OldName(f->second) : f->second);
	}
	for (int g : GroupOrder()) {   // the bundle boxes; a profile without another bundle leaves that bundle alone
		if (g == SkModel::GroupOther) continue;
		const Item it = BundleItem(g);
		const auto f = vals.find(IKey(it));
		if (g == 0 || deflt || f != vals.end()) SetItem(it, f != vals.end() ? f->second : std::string("true"));
	}
	// the modules' own on/off boxes (they are no items): Default = on, a profile = its value (missing = default)
	for (const auto& s : Sections()) {
		if (s.enKey[0] == '\0') continue;
		const Item it = EnItem(s);
		const auto f = vals.find(IKey(it));
		if (s.file[0] == '\0' || deflt || f != vals.end()) SetItem(it, f != vals.end() ? f->second : std::string(s.enDefault));
	}
	Took.clear();
	LoadedProfile = name;
	Footer = Pending.empty() ? "\"" + name + "\" has the same values as now - Apply to use it by name." : "\"" + name + "\" loaded - Apply to use it, Discard to go back.";
}
// no profile was ever picked: is every setting still at its first value?
auto AllDefault() -> bool {
	static bool                                  is = false;
	static std::chrono::steady_clock::time_point at {};
	const auto now = std::chrono::steady_clock::now();
	if (at != std::chrono::steady_clock::time_point {} && now - at < std::chrono::seconds(1)) return is;   // asked with every look of the page
	at = now;
	is = true;
	const auto look = [](const Item& it) { is = is && Saved(it) == (it.type == T::Colour ? SkModel::OldName(it.def) : std::string(it.def)); };
	for (const auto& it : AllItems()) if (is && (it.file[0] == '\0' || (it.profile && it.known))) look(it);
	for (const auto& s : Sections()) if (is && s.enKey[0] != '\0') is = Saved(EnItem(s)) == s.enDefault;
	for (const int g : GroupOrder()) if (is && g != SkModel::GroupOther) is = Saved(BundleItem(g)) == "true";
	return is;
}
auto ShownProfile() -> std::string {
	if (!LoadedProfile.empty()) return LoadedProfile + (Pending.empty() ? "" : " *");
	std::string p = OwnCfg("extensions", "profile", "");
	if (p.empty()) p = AllDefault() ? "Default" : "Custom";
	return Pending.empty() ? p : p + " *";
}

// ---- apply / discard --------------------------------------------------------------------------------------------
void ApplyPending() {
	if (Pending.empty()) {   // a picked profile with the same values as now still becomes the one in use
		if (!LoadedProfile.empty()) { (void)OwnCfgSet("extensions", "profile", LoadedProfile == "Default" ? std::string("Default") : LoadedProfile); Footer = "Now using \"" + LoadedProfile + "\"."; LoadedProfile.clear(); return; }
		Footer = "Nothing to apply.";
		return;
	}
	std::vector<bool> touched(static_cast<std::size_t>(SectionCount()), false);
	const auto all = AllItems();
	std::map<std::string, Item> others;   // pending keys of other plugins + bundles -> their item (own file)
	for (const auto& it : all) if (it.file[0] != '\0') others[IKey(it)] = it;
	for (const auto& s : Sections()) if (s.file[0] != '\0' && s.enKey[0] != '\0') others[IKey(EnItem(s))] = EnItem(s);
	for (int g : GroupOrder()) if (!SkModel::Groups()[static_cast<std::size_t>(g)].file.empty()) others[IKey(BundleItem(g))] = BundleItem(g);
	int n = 0;
	std::size_t gone = 0, pages = 0;   // rows whose file could not be read again since the change; the number of shared pages
	std::string pagesWhy;
	for (const auto& [k, v] : Pending) {
		if (const auto o = others.find(k); o != others.end()) {
			const Item& it = o->second;
			if (SharedPagesIs(it.file)) {
				++pages;
				if (pagesWhy = SharedPagesSet(v); pagesWhy.empty()) ++n;
				continue;
			}
			if (!OtherCfgSet(it.file, it.section, it.key, v, it.quoted)) { Log(std::string("could not write ") + it.file + ".toml " + it.key); continue; }
			++n;
			continue;
		}
		if (k.rfind("plugin.", 0) == 0) {   // another file's setting (IKey): never into the UI Bundle's
			++gone;
			if (k.rfind(std::string("plugin.") + SharedPagesFile + ".", 0) == 0) pagesWhy = "the setting can not be changed any more, look at its page.";
			Log("not written, its row is not in the list any more: " + k.substr(0, k.find('\n')) + " " + k.substr(k.find('\n') + 1));
			continue;
		}
		const auto nl = k.find('\n');
		const std::string s = k.substr(0, nl), key = k.substr(nl + 1);
		if (!HostCfgSet(s.c_str(), key.c_str(), v)) { Log("could not write " + s + "." + key); continue; }
		++n;
		if (s == "bundle") touched.assign(touched.size(), true);   // the bundle box switches every module
		for (const auto& it : all) if (s == it.section && key == it.key) touched[static_cast<std::size_t>(it.sect)] = true;
	}
	if (!LoadedProfile.empty() || Pending.size() > pages + gone) (void)OwnCfgSet("extensions", "profile", LoadedProfile);   // "Default" shows as Default; manual changes = "" = Custom
	Pending.clear();
	Took.clear();
	LoadedProfile.clear();
	// the service bundle re-reads its toml and applies (SkModel::Applied -> the service's applied())
	for (int s = 0; s < SectionCount(); ++s) if (touched[static_cast<std::size_t>(s)]) SkModel::Applied(s);
	char b[96];
	std::snprintf(b, sizeof(b), "Applied %d change%s.", n, n == 1 ? "" : "s");
	Footer = !pagesWhy.empty() ? "Shared stash pages not changed: " + pagesWhy : gone > 0 ? std::string(b) + " " + std::to_string(gone) + " not written: no longer in the list." : std::string(b);
	Log(Footer);
}
void Discard() {
	const std::size_t n = Pending.size();
	Pending.clear();
	Took.clear();
	LoadedProfile.clear();
	Footer = n == 0 ? "Nothing to discard." : "Changes discarded.";
}

// ---- filling the page -------------------------------------------------------------------------------------------
// the room for a label up to what stands behind it: the check box, the left arrow, the number in front of the slider, the colour (the game's text box does not cut)
constexpr int FoundGap = 14;
auto LabelRoom(const Item& it) -> int {
	const int end = it.type == T::Bool ? 1336 : it.type == T::Colour ? SX : it.type == T::Enum ? SX - 60 : SX - 90 - (std::max)(PartW(NumText(it, it.min), FMedium), PartW(NumText(it, it.max), FMedium));
	return end - FoundGap - (it.indent ? 580 : 540) - (it.restart ? 20 : 0);   // 20 = the red * and its gap
}
// A setting found by the search: "Heading: Setting". Too long = the heading is cut, then left out; the setting's own name is what tells the rows apart
auto FoundName(const std::string& heading, const std::string& label, int room) -> std::string {
	const auto fits = [room](const std::string& t) { return PartW(t, FMedium) <= room; };
	if (!heading.empty()) {
		if (fits(heading + ": " + label)) return heading + ": " + label;
		for (std::size_t n = heading.size() - 1; n >= 3; --n) {
			if (heading[n - 1] == ' ') continue;
			if (const std::string t = heading.substr(0, n) + "...: " + label; fits(t)) return t;
		}
	}
	if (PartW(label, FMedium) <= room + FoundGap) return label;   // as on its own page
	std::string cut = label;
	while (!cut.empty() && !fits(cut + "...")) cut.pop_back();
	return cut + "...";
}
void BuildShown() {
	Shown.clear();
	if (Query.empty()) {
		Shown = Items(Sel);
		if (const char* why = StandDown(Sel)) {   // the reason as a red row on top, the settings below it grey (they can still be changed)
			Item row = X("");
			row.sect = Sel;
			row.shown = std::string("\x01") + why;
			Shown.insert(Shown.begin(), row);
		}
		return;
	}
	const std::string q = Lower(Query);
	for (int s = 0; s < SectionCount(); ++s) {
		bool head = false;
		std::string group;
		for (auto it : Items(s)) {
			if (it.type == T::Head) { group = it.label; continue; }
			if (it.type == T::Text) continue;
			const std::string hay = Haystack(std::string(it.label) + " " + group + " " + SectionName(s) + " " + it.key);
			if (hay.find(q) == std::string::npos) continue;
			if (!head) { Shown.push_back(H(SectionName(s))); Shown.back().sect = s; head = true; }
			it.shown = !group.empty() && std::string(it.label) == "Colour" ? FoundName("", group, LabelRoom(it)) : FoundName(group, it.label, LabelRoom(it));
			Shown.push_back(it);
		}
	}
}
}  // namespace
#include "options_colour.inc"
namespace {

auto MaxScroll() -> int { return (std::max)(0, static_cast<int>(Shown.size()) - Rows); }

void FillRow(const D2RL::PluginContext* c, int r) {
	const RowW& w = W.row[static_cast<std::size_t>(r)];
	for (WH h : {w.head, w.line, w.lbl, w.lblP, w.tog, w.track, w.knob, w.num, w.prev, w.next, w.val, w.sw, w.col, w.rst, w.lblR, w.star, w.lblD, w.lblN, w.lblM}) Vis(c, h, false);
	const MatchW &mh = W.mRowHead[static_cast<std::size_t>(r)], &ml = W.mRowLbl[static_cast<std::size_t>(r)];
	HideMatch(c, mh); HideMatch(c, ml);
	const int idx = Scroll + r;
	if (!Settings || idx >= static_cast<int>(Shown.size())) return;
	const Item& it = Shown[static_cast<std::size_t>(idx)];
	const int y = RowY(r);
	if (it.type == T::Head) { ShowMatch(c, mh, w.head, it.label, 520, y, RowPitch, FLarge); Vis(c, w.line, true); return; }
	const int lx = it.indent ? 580 : 540;
	// help text ends at the sliders' right arrow (~x 1575): the game wraps at the box width, wider text ran under the scroll bar
	Move(c, w.lbl, lx, y, it.type == T::Text ? 1035 : (it.type == T::Num ? SX - 270 - lx : SX - 80 - lx), RowPitch);
	// a label that starts with \x01 is a red note (RLblR); a restart setting gets the red RStar after its label
	const std::string label = it.shown.empty() ? std::string(it.label) : it.shown;
	const bool red = !label.empty() && label[0] == '\x01';
	if (red) { Move(c, w.lblR, lx, y, 1035, RowPitch); Text(c, w.lblR, label.substr(1)); Vis(c, w.lblR, true); }
	else if (it.type == T::Text && w.lblN != None && w.lblM != None) {   // help text: its own boxes, full lines keep their size in Large Font Mode
		const WH h = StandDown(it.sect) != nullptr ? w.lblM : w.lblN;
		Move(c, h, lx, y, 1035, RowPitch); Text(c, h, label); Vis(c, h, true);
	}
	else {   // a setting with an unsaved change: its label in purple (RLblP, same rect)
		const bool changed = it.type != T::Text && Pending.count(IKey(it)) > 0;
		if (changed) Move(c, w.lblP, lx, y, it.type == T::Num ? SX - 270 - lx : SX - 80 - lx, RowPitch);
		const bool grey = !changed && StandDown(it.sect) != nullptr;
		if (grey) Move(c, w.lblD, lx, y, it.type == T::Text ? 1035 : (it.type == T::Num ? SX - 270 - lx : SX - 80 - lx), RowPitch);
		ShowMatch(c, ml, changed ? w.lblP : (grey ? w.lblD : w.lbl), label, lx, y, RowPitch, FMedium, changed ? 1 : (grey ? 2 : 0));
	}
	if (it.restart) {
		const int wd = WidthOf(label, false);
		if (wd > 0) { Move(c, w.star, lx + wd + 4, y, 40, RowPitch); Vis(c, w.star, true); }
	}
	const std::string v = Cur(it);
	switch (it.type) {
	case T::Bool:
		Toggle(c, w.tog, v == "true"); Vis(c, w.tog, true);
		break;
	case T::Enum: {
		std::string shown = v;
		if (it.unique != nullptr) for (const auto& o : it.options) if (std::strcmp(o.value, it.unique) == 0) shown = o.shown;   // a value that is no choice here counts as the empty one
		for (const auto& o : it.options) if (v == o.value) shown = o.shown;
		Text(c, w.val, shown);
		for (WH h : {w.prev, w.next, w.val}) Vis(c, h, true);
		break;
	}
	case T::Num: {
		const float x = std::clamp(CurNum(it), it.min, it.max);
		const float t = it.max > it.min ? (x - it.min) / (it.max - it.min) : 0.0f;
		Move(c, w.knob, SX + static_cast<int>(t * KnobRange), y + 14, KnobW, 44);
		Text(c, w.num, NumText(it, x));
		for (WH h : {w.track, w.knob, w.num, w.prev, w.next}) Vis(c, h, true);
		break;
	}
	case T::Colour: {
		const SkModel::Colour rgb = SkModel::RgbOr(v, it.def);
		Sprite(c, w.sw, "PANEL\\SkorbisSafeguards\\set_sw", SX, y + 14, 80, 40);
		(void)SkTint(c, widgets, w.sw, rgb.r, rgb.g, rgb.b);
		Text(c, w.col, v);
		Vis(c, w.sw, true); Vis(c, w.col, true);
		Vis(c, w.rst, v != it.def);
		break;
	}
	default: break;
	}
}

void PlacePopups(const D2RL::PluginContext* c) {
	const int n = static_cast<int>(Profiles.size()) + 1;
	for (int i = 0; i < DdRows; ++i) {
		const bool on = DdOpen && i < n;
		// closed popups wait 6000 units left of the page - hidden images still take the clicks of the widgets under them
		const int x = on ? DdListX : DdListX - 6000, y = DdListY + i * DdRowH;
		Move(c, W.ddRow[i], x, y, 606, DdRowH); Move(c, W.ddRowT[i], x, y, 606, DdRowH);
		Vis(c, W.ddRow[i], on); Vis(c, W.ddRowT[i], on);
		if (on) Text(c, W.ddRowT[i], i == 0 ? std::string("Default") : Profiles[static_cast<std::size_t>(i - 1)]);
	}
	int selRow = 0;
	const std::string cur = OwnCfg("extensions", "profile", "");
	for (int i = 0; i < n - 1; ++i) if (cur == Profiles[static_cast<std::size_t>(i)]) selRow = i + 1;
	Vis(c, W.ddHi, DdOpen);
	Move(c, W.ddHi, DdOpen ? DdListX : DdListX - 6000, DdListY + selRow * DdRowH, 606, DdRowH);
	PickPlace(c);
	// the "..." menu (4 rows) - waits 6000 units left while closed
	const char* pm[PmRows] = {"Rename profile", "Delete profile", "Export to clipboard", "Open profile folder"};
	for (int i = 0; i < PmRows; ++i) {
		const int x = PmOpen ? PmX : PmX - 6000, y = PmY + i * PmRowH;
		Move(c, W.pmRow[static_cast<std::size_t>(i)], x, y, PmW, PmRowH); Move(c, W.pmRowT[static_cast<std::size_t>(i)], x + 20, y, PmW - 20, PmRowH);
		Vis(c, W.pmRow[static_cast<std::size_t>(i)], PmOpen); Vis(c, W.pmRowT[static_cast<std::size_t>(i)], PmOpen);
		if (PmOpen) Text(c, W.pmRowT[static_cast<std::size_t>(i)], i == 1 && PmDeleteArmed ? std::string(PadUsed() ? "Press again to delete" : "Click again to delete") : std::string(pm[i]));
	}
	PopupOpen.store(DdOpen || PickOpen.load() || PmOpen);
}

// a name that is longer than its column (Friendly Auras in Town, names of other plugins): its description begins that much later, behind the marks *
constexpr int NameX = 90, StarW = 16, NameGap = 14;   // StarW = the letters of a *, its text box is wider
auto DescShift(int line, int descX) -> int {
	if (line < 0) return 0;
	const bool restart = SectionNeedsRestart(line);
	int end = NameX + WidthOf(SectionName(line), false);
	if (WarnMissing(line)) end += 4 + (restart ? 22 : 0) + StarW;   // as in PlaceStars
	else if (restart) end += 4 + StarW;
	return (std::max)(0, end + NameGap - descX);
}
// a reason that would run into the check box is cut at a word: the module's own page says it in full. So is a long description of another plugin
auto Fitting(const std::string& t, int room) -> std::string {
	if (PartW(t, FSmall) <= room) return t;
	std::string cut = t;
	while (!cut.empty() && PartW(cut + " ...", FSmall) > room) {
		const std::size_t sp = cut.find_last_of(' ');
		cut.resize(sp == std::string::npos ? cut.size() - 1 : sp);
	}
	return cut + " ...";
}

// one overview slot: bundle header / module row / search hit line. Texts are set here every time (the game rebuilds the page's widgets).
void FillSlot(const D2RL::PluginContext* c, int i) {
	auto& w = W.ov[static_cast<std::size_t>(i)];
	for (WH h : {w.tri, w.head, w.name, w.nameD, w.desc, w.descD, w.tog, w.set, w.note, w.line, w.nameP, w.nameR, w.descR}) Vis(c, h, false);
	const MatchW &mh = W.mHead[static_cast<std::size_t>(i)], &mn = W.mName[static_cast<std::size_t>(i)], &md = W.mDesc[static_cast<std::size_t>(i)];
	HideMatch(c, mh); HideMatch(c, mn); HideMatch(c, md);
	const int li = OvScroll + i;
	const int y = Settings ? -1 : OvLineY(i);
	int descX = W.ovBase[static_cast<std::size_t>(i)][4].x > 0 ? static_cast<int>(W.ovBase[static_cast<std::size_t>(i)][4].x) : 500;   // 500, more to the right in Large Font Mode
	if (Settings || li >= static_cast<int>(OvLines.size()) || y < 0) {   // unused: a hidden button still takes clicks, so box + Settings wait 6000 units left
		const auto &t = W.ovBase[static_cast<std::size_t>(i)][6], &b = W.ovBase[static_cast<std::size_t>(i)][7];
		Move(c, w.tog, static_cast<int>(t.x) - 6000, static_cast<int>(t.y), static_cast<int>(t.width), static_cast<int>(t.height));
		Move(c, w.set, static_cast<int>(b.x) - 6000, static_cast<int>(b.y), static_cast<int>(b.width), static_cast<int>(b.height));
		W.ovY[static_cast<std::size_t>(i)] = -6000;   // = put back when the slot is used again
		return;
	}
	const int line = OvLines[static_cast<std::size_t>(li)];
	// the slot's widgets follow the line's y (gaps before bundle headers); moved only when it changes. The remembered y is not
	// enough - the game rebuilds the page's widgets at their layout rects (same panel handle), so the head widget's real rect decides.
	const int base = OvY0 + i * OvPitch;
	bool placed = W.ovY[static_cast<std::size_t>(i)] == y;
	if (placed && w.head != None) {
		D2RL::Widgets::Rect now {};
		const auto& r0 = W.ovBase[static_cast<std::size_t>(i)][1];
		if (widgets->getWidgetRect(c, w.head, &now) == D2RL::Widgets::Result::Success && static_cast<int>(now.y) != static_cast<int>(r0.y) - base + y) placed = false;
	}
	if (!placed) {
		const WH hs[] = {w.tri, w.head, w.name, w.nameD, w.desc, w.descD, w.tog, w.set, w.note, w.line, w.nameP, w.nameR, w.descR};
		for (int k = 0; k < 13; ++k) {
			if (hs[k] == None || k == 0) continue;   // the triangle is placed by Sprite below
			const auto& r = W.ovBase[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)];
			const D2RL::Widgets::Rect at {r.x, r.y - base + y, r.width, r.height};
			(void)widgets->setWidgetRect(c, hs[k], &at);
		}
		W.ovY[static_cast<std::size_t>(i)] = y;
	}
	const int shift = DescShift(line, descX);
	if (shift != 0 || W.ovShift[static_cast<std::size_t>(i)] != 0) {   // every time while it is moved: the game puts rebuilt widgets at their layout place
		const std::pair<WH, std::size_t> hs[] = {{w.desc, 4}, {w.descD, 5}, {w.descR, 12}};
		for (const auto& [h, k] : hs) {
			if (h == None) continue;
			const auto& r = W.ovBase[static_cast<std::size_t>(i)][k];
			const D2RL::Widgets::Rect at {r.x + shift, r.y - base + y, r.width - shift, r.height};
			(void)widgets->setWidgetRect(c, h, &at);
		}
		W.ovShift[static_cast<std::size_t>(i)] = shift;
		descX += shift;
	}
	if (line <= -100) {   // "+ N settings: ..." under a module found by the search (click = its settings, filtered)
		const std::string& t = OvHitText[static_cast<std::size_t>(-line - 100)];
		// "+ 1 setting: Module > Group: Label": the match is looked for in the setting's own name
		const std::size_t gt = t.find(" > "), from = gt != std::string::npos ? gt + 3 : t.find(": ") + 2;
		ShowMatch(c, md, w.descD, t, descX, y, 72, FSmall, 0, from);
		return;
	}
	auto en = [&](WH h, bool on) { if (h != None) (void)widgets->setWidgetEnabled(c, h, on); };
	if (line == HeadLine(SkModel::GroupOther)) {   // the "Other plugins" header (no box: they are not switched by us)
		Sprite(c, w.tri, SkModel::Groups()[SkModel::GroupOther].open ? "PANEL\\SkorbisSafeguards\\ext_tri_o" : "PANEL\\SkorbisSafeguards\\ext_tri_c", 40, y + 26, 24, 24);
		Vis(c, w.tri, true);
		ShowMatch(c, mh, w.head, "Other plugins", 80, y, 72, FXLarge);
		Text(c, w.note, "From their own toml");
		Vis(c, w.note, true);
		Vis(c, w.line, true);
		return;
	}
	if (line < 0) {   // a bundle header
		const int g = LineGroup(line);
		const auto& group = SkModel::Groups()[static_cast<std::size_t>(g)];
		Sprite(c, w.tri, group.open ? "PANEL\\SkorbisSafeguards\\ext_tri_o" : "PANEL\\SkorbisSafeguards\\ext_tri_c", 40, y + 26, 24, 24);
		Vis(c, w.tri, true);
		ShowMatch(c, mh, w.head, group.name, 80, y, 72, FXLarge);
		Text(c, w.note, BundleOn(g) ? "Enabled" : "Disabled");
		Vis(c, w.note, true);
		Toggle(c, w.tog, BundleOn(g));
		Vis(c, w.tog, true);
		Vis(c, w.line, true);
		return;
	}
	// a module may grey its row with a reason (box + Settings stay usable)
	const auto& sec = Sections()[static_cast<std::size_t>(line)];
	const char* standDown = StandDown(line);
	if (sec.group == SkModel::GroupOther) {   // another plugin: name, "author - version - description", Settings > (no on/off box)
		const bool changed = NameColour(line) == 1;
		ShowMatch(c, mn, changed ? w.nameP : w.name, sec.name, 90, y, 72, FMedium, changed ? 1 : 0);
		const int set = W.ovBase[static_cast<std::size_t>(i)][7].x;
		ShowMatch(c, md, w.desc, Fitting(sec.desc, (set > 0 ? set : 1405) - descX - NameGap), descX, y, 72, FSmall);   // there is no check box, so it may go on to "Settings >"
		en(w.set, true);
		Vis(c, w.set, true);
		return;
	}
	const bool on = BundleOn(sec.group) && standDown == nullptr;
	// colours: purple = unsaved change, grey = module (or bundle) off, red = its data mod part is missing, else normal
	const int col = NameColour(line);
	const bool grey = !on || col == 2;
	const WH nm = col == 1 ? w.nameP : (grey ? w.nameD : (col == 3 ? w.nameR : w.name));
	ShowMatch(c, mn, nm, sec.name, 90, y, 72, FMedium, col == 1 ? 1 : (grey ? 2 : (col == 3 ? 3 : 0)));
	// switched on and still not running: the reason in red, as on the module's own page
	const int box = W.ovBase[static_cast<std::size_t>(i)][6].x;
	const std::string reason = standDown != nullptr ? Fitting(standDown, (box > 0 ? box : 1180) - descX - NameGap) : std::string();
	if (standDown != nullptr && w.descR != None && BundleOn(sec.group) && ModuleOn(line)) { Text(c, w.descR, reason); Vis(c, w.descR, true); }
	else ShowMatch(c, md, grey ? w.descD : w.desc, standDown != nullptr ? reason : std::string(sec.desc), descX, y, 72, FSmall);
	en(w.set, BundleOn(sec.group));   // module boxes stay enabled: a bundle that is off makes Poll ignore and undo their clicks
	Toggle(c, w.tog, ModuleOn(line));
	Vis(c, w.tog, true); Vis(c, w.set, true);
}

// the shared scroll bar (overview + settings view): knob centred in the ScrollTrack groove, travel = the track's height
struct Track { float x = 0, y = 0, w = 0, h = 0; bool ok = false; };
Track TrackRect;   // page units, read in ReadRects
// The groove that is shown is read every time the knob is placed (the overview and the settings view have their own groove).
void ReadTrack(const D2RL::PluginContext* c) {
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetWidgetScreenRectFieldEnd) || W.root == None) return;
	const WH track = W.ovTrack != None ? W.ovTrack : W.scrollTrack;   // the overview's groove in both views (under the profile row)
	D2RL::Widgets::ScreenRect p {}, t {};
	if (track == None || widgets->getWidgetScreenRect(c, W.root, &p) != D2RL::Widgets::Result::Success || p.width <= 1) return;
	if (widgets->getWidgetScreenRect(c, track, &t) != D2RL::Widgets::Result::Success || t.height <= 1) return;
	const float k = PageW / p.width;
	TrackRect = {(t.x - p.x) * k, (t.y - p.y) * k, t.width * k, t.height * k, true};
}
void PlaceKnob(const D2RL::PluginContext* c, int pos, int max) {
	const bool bar = max > 0;
	Vis(c, W.scroll, bar); Vis(c, W.scrollTrack, bar && W.ovTrack == None); Vis(c, W.ovTrack, bar);
	if (!bar) return;
	ReadTrack(c);
	const Track t = TrackRect;
	const float x = t.ok ? t.x + t.w / 2 - ScrollKnobW / 2.0f : 1684.0f;
	const float top = t.ok ? t.y + ScrollMargin : static_cast<float>(RowY0);
	const float travel = t.ok ? t.h - 2 * ScrollMargin - ScrollKnobH : static_cast<float>(Rows * RowPitch - ScrollKnobH);
	Move(c, W.scroll, static_cast<int>(x), static_cast<int>(top + travel * pos / max), ScrollKnobW, ScrollKnobH);
}

// The game draws its Apply / Discard grey (disabledFrame 2) on our page and ignores their enabled flag for the look
// (setWidgetEnabled works and sticks, nothing changes on screen). So while something is pending our copies SkxApplyOn /
// SkxDiscardOn (data mod, frame 0 = gold) lie over the game's buttons; otherwise they wait 6000 units left.
D2RL::Widgets::ScreenRect PageRectUi {}, ApplyRectUi {}, DiscardRectUi {};   // UI-thread copies (ReadRects)
int GameBtnLogs = 0;
void SetGameButtons(const D2RL::PluginContext* c, bool on) {
	GameBtnOn.store(on);
	const auto& p = PageRectUi;
	const bool ok = p.width > 1 && ApplyRectUi.width > 1 && DiscardRectUi.width > 1;
	const int want = on && ok ? 1 : 0;
	static D2RL::Widgets::ScreenRect lastA {}, lastD {};
	const bool moved = std::memcmp(&lastA, &ApplyRectUi, sizeof(lastA)) != 0 || std::memcmp(&lastD, &DiscardRectUi, sizeof(lastD)) != 0;
	if (GameBtnState == want && !(want == 1 && moved)) return;
	GameBtnState = want; lastA = ApplyRectUi; lastD = DiscardRectUi;
	const float k = ok ? PageW / p.width : 1.0f;
	const std::pair<WH, const D2RL::Widgets::ScreenRect*> b[] = {{W.applyOn, &ApplyRectUi}, {W.discardOn, &DiscardRectUi}};
	for (const auto& [h, r] : b) {
		if (h == None) continue;
		if (want == 1) Move(c, h, static_cast<int>((r->x - p.x) * k), static_cast<int>((r->y - p.y) * k), static_cast<int>(r->width * k), static_cast<int>(r->height * k));
		else Move(c, h, -6000, 1400, 10, 10);
		Vis(c, h, want == 1);
	}
	if (GameBtnLogs < 6) {
		++GameBtnLogs;
		char t[200];
		std::snprintf(t, sizeof(t), "game Apply / Discard look: %s (Apply at page %d,%d %dx%d)", want == 1 ? "enabled (our copies on top)" : "disabled",
			static_cast<int>((ApplyRectUi.x - p.x) * k), static_cast<int>((ApplyRectUi.y - p.y) * k), static_cast<int>(ApplyRectUi.width * k), static_cast<int>(ApplyRectUi.height * k));
		Log(t);
	}
}
// leaving our tab (another tab, Options closed): the game's tabs need Apply / Discard again (UI thread)
void __cdecl RestoreGameButtons(const D2RL::PluginContext* c, void*) noexcept {
	SkTextSync();   // left while a box was typed in: the loader gives the keys back to the game, else Escape does nothing in the pause menu
	if (Active.load() || !W.ok) return;
	SetGameButtons(c, false);
}

// the red * after the restart labels of the overview (bundle header, restart modules), the tree and the pane title
void PlaceStars(const D2RL::PluginContext* c) {
	std::size_t used = 0;
	bool header = false;
	for (int i = 0; i < OvSlots && !Settings; ++i) {
		const int li = OvScroll + i, y = OvLineY(i);
		if (li >= static_cast<int>(OvLines.size()) || y < 0) continue;
		const int line = OvLines[static_cast<std::size_t>(li)];
		if (line == -1 && !header) { Move(c, W.ovStarH, 80 + WidthOf("Skorbis UI Bundle", true) + 4, y, 44, 72); header = true; continue; }
		if (line < 0 || !SectionNeedsRestart(line) || used >= W.ovStar.size()) continue;
		const int wd = WidthOf(SectionName(line), false);
		if (wd <= 0) continue;
		Move(c, W.ovStar[used], 90 + wd + 4, y, 40, 72);
		Vis(c, W.ovStar[used], true);
		++used;
	}
	Vis(c, W.ovStarH, header);
	for (std::size_t k = used; k < W.ovStar.size(); ++k) Vis(c, W.ovStar[k], false);
	// the settings tree: Skorbis UI Bundle (row 1, x 76, while it is the group at the top) and the restart modules (x 100)
	std::size_t t = 0;
	auto treeStar = [&](int row, int x, const char* label) {
		const int wd = WidthOf(label, false, true);
		if (!Settings || wd <= 0 || t >= W.trStar.size()) return;
		Move(c, W.trStar[t], x + wd + 3, TrY0 + row * TrPitch, 30, 44);
		Vis(c, W.trStar[t], true);
		++t;
	};
	if (const auto top = TreeLines(); ExtLinkConnected() && top.size() > 1 && top[1] == HeadLine(0)) treeStar(1, 76, "Skorbis UI Bundle");   // the service bundle's row (row 1 when it is there)
	for (int sct = 0; sct < SectionCount(); ++sct) { const int row = TreeRowOf(sct); if (row >= 2 && SectionNeedsRestart(sct)) treeStar(row, 100, SectionName(sct)); }
	for (std::size_t k = t; k < W.trStar.size(); ++k) Vis(c, W.trStar[k], false);
	const bool pane = Settings && Query.empty() && Sel < SectionCount() && SectionNeedsRestart(Sel) && WidthOf(SectionName(Sel), true) > 0;
	if (pane) Move(c, W.paneStar, 520 + WidthOf(SectionName(Sel), true) + 4, PaneY, 44, 80);
	Vis(c, W.paneStar, pane);

	// the orange * (data mod part missing): after the name, or after the red * when the module has both
	std::size_t o = 0;
	for (int i = 0; i < OvSlots && !Settings; ++i) {
		const int li = OvScroll + i, y = OvLineY(i);
		if (li >= static_cast<int>(OvLines.size()) || y < 0) continue;
		const int line = OvLines[static_cast<std::size_t>(li)];
		if (line < 0 || !WarnMissing(line) || o >= W.ovStarO.size()) continue;
		Move(c, W.ovStarO[o], 90 + WidthOf(SectionName(line), false) + 4 + (SectionNeedsRestart(line) ? 22 : 0), y, 40, 72);
		Vis(c, W.ovStarO[o], true);
		++o;
	}
	for (std::size_t k = o; k < W.ovStarO.size(); ++k) Vis(c, W.ovStarO[k], false);
	std::size_t to = 0;
	for (int sct = 0; Settings && sct < SectionCount() && to < W.trStarO.size(); ++sct) {
		if (!WarnMissing(sct) || TreeRowOf(sct) < 2) continue;
		Move(c, W.trStarO[to], 100 + WidthOf(SectionName(sct), false, true) + 3 + (SectionNeedsRestart(sct) ? 16 : 0), TrY0 + TreeRowOf(sct) * TrPitch, 30, 44);
		Vis(c, W.trStarO[to], true);
		++to;
	}
	for (std::size_t k = to; k < W.trStarO.size(); ++k) Vis(c, W.trStarO[k], false);
	const bool paneO = Settings && Query.empty() && Sel < SectionCount() && WarnMissing(Sel);
	if (paneO) Move(c, W.paneStarO, 520 + WidthOf(SectionName(Sel), true) + 4 + (SectionNeedsRestart(Sel) ? 30 : 0), PaneY, 44, 80);
	Vis(c, W.paneStarO, paneO);
}

// one widget of each module's data mod part (UI thread, each time the tab opens); handles are given back at once
void ProbeDataMod(const D2RL::PluginContext* c) {
	DataState.assign(static_cast<std::size_t>(SectionCount()), -1);
	if (PadUsed()) return;   // the controller's windows are others: their parts say nothing about the data mod
	for (int s = 0; s < SectionCount(); ++s) {
		const auto& sec = Sections()[static_cast<std::size_t>(s)];
		if (sec.dataPanel == nullptr || sec.dataWidget == nullptr) { DataState[static_cast<std::size_t>(s)] = 0; continue; }
		WH p = None, w = None;
		const std::string names = sec.dataPanel;
		for (std::size_t at = 0; at <= names.size() && p == None;) {
			const std::size_t bar = names.find('|', at);
			const std::string one = names.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
			if (widgets->findPanel(c, one.c_str(), &p) != D2RL::Widgets::Result::Success) p = None;
			if (bar == std::string::npos) break;
			at = bar + 1;
		}
		if (p == None) continue;
		const auto r = widgets->findWidget(c, p, sec.dataWidget, &w);
		DataState[static_cast<std::size_t>(s)] = r == D2RL::Widgets::Result::Success ? 0 : (r == D2RL::Widgets::Result::NotFound ? 1 : -1);
		if (D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceReleaseHandleFieldEnd)) {
			if (w != None) (void)widgets->releaseHandle(c, w);
			(void)widgets->releaseHandle(c, p);
		}
	}
}

// the text in the search box: typed text blue, the empty box's hint grey
void SearchText(const D2RL::PluginContext* c) {
	const bool typing = Typing.load() && !NameMode, typed = typing || !Query.empty();
	Text(c, W.ovSearchTyped, typing ? Query + "_" : Query); Text(c, W.ovSearchText, "Search extensions...");
	Vis(c, W.ovSearchTyped, typed); Vis(c, W.ovSearchText, !typed);
}
void Refresh(const D2RL::PluginContext* c) {
	if (!W.ok) return;
	SetGameButtons(c, (!Pending.empty() || !LoadedProfile.empty()) && !BoxOpen.load());
	// the profile row + the search box: both views; the count is the overview's, "Overview" the settings view's
	for (WH h : {W.profLbl, W.ddBox, W.ddText, W.profOpt, W.profAdd, W.profImp, W.profHelp, W.ovDivider, W.ovSearchBg}) Vis(c, h, true);
	Vis(c, W.ovCount, !Settings); Vis(c, W.ovBack, Settings && !BoxOpen.load() && PopupRow < 0);   // a button draws over the box dimming - hidden while the box or the colour window is up
	BuildOvLines();
	OvScroll = std::clamp(OvScroll, 0, MaxOvScroll());
	for (int i = 0; i < OvSlots; ++i) FillSlot(c, i);
	Text(c, W.ddText, NameMode ? NameText + "_" : ShownProfile());
	for (WH h : {W.trTri, W.vdiv, W.paneTitle, W.paneLine}) Vis(c, h, Settings);
	SearchText(c);
	if (!Settings) {
		int mods = 0;
		for (int l : OvLines) if (l >= 0) ++mods;
		const int others = CountGroup(SkModel::GroupOther) - 1, ours = SectionCount() - others - 1;   // 1 = the loader's shared stash pages, no plugin
		const int bundles = static_cast<int>(GroupOrder().size()) - 1;
		Text(c, W.ovCount, Query.empty() ? std::to_string(bundles) + (bundles == 1 ? " bundle - " : " bundles - ") + std::to_string(ours) + (ours == 1 ? " module" : " modules")
				+ (others > 0 ? " - " + std::to_string(others) + (others == 1 ? " plugin" : " plugins") : std::string())
			: (OvLines.empty() ? std::string("nothing found") : std::to_string(mods) + (mods == 1 ? " module found" : " modules found")));
	}
	const auto tree = TreeLines();
	for (int j = 0; j < TrRows; ++j) {
		Vis(c, W.tr[static_cast<std::size_t>(j)], Settings && j == 1);   // row 0 stays hidden; rows 2+ are set below
		Vis(c, W.trP[static_cast<std::size_t>(j)], false); Vis(c, W.trR[static_cast<std::size_t>(j)], false); Vis(c, W.trD[static_cast<std::size_t>(j)], false);
	}
	Vis(c, W.trHi, Settings && Query.empty());
	// tree row 1 = the first group's header (the page's text is "Skorbis UI Bundle"; without the UI Bundle another bundle comes first)
	const auto triangle = [](int line) { return SkModel::Groups()[static_cast<std::size_t>(LineGroup(line))].open ? "PANEL\\SkorbisSafeguards\\ext_tri_o" : "PANEL\\SkorbisSafeguards\\ext_tri_c"; };
	if (Settings && tree.size() > 1 && tree[1] < 0) {
		Text(c, W.tr[1], SkModel::Groups()[static_cast<std::size_t>(LineGroup(tree[1]))].name);
		Sprite(c, W.trTri, triangle(tree[1]), 40, TrY0 + TrPitch + 8, 24, 24);
	}
	for (std::size_t k = 0; k < TrGroups; ++k) { Vis(c, W.trGH[k], false); Vis(c, W.trGT[k], false); }
	if (Settings) {
		std::size_t head = 0;   // next free header widget pair
		for (std::size_t j = 2; j < tree.size(); ++j) {   // the same name colours as the overview (purple / red copies TrP## / TrR## over the row)
			const int s = tree[j];
			if (s < 0) {   // another group's header (gold, like the first bundle's row)
				if (head >= TrGroups) continue;
				const WH h = W.trGH[head], t = W.trGT[head];
				++head;
				Text(c, h, SkModel::Groups()[static_cast<std::size_t>(LineGroup(s))].name);
				Move(c, h, 76, TrY0 + static_cast<int>(j) * TrPitch, 440 - 76 + 30, 44); Vis(c, h, true);
				Sprite(c, t, triangle(s), 40, TrY0 + static_cast<int>(j) * TrPitch + 10, 24, 24); Vis(c, t, true);
				continue;
			}
			const int col = NameColour(s);   // 0 normal, 1 purple, 2 grey, 3 red
			const WH show = col == 1 ? W.trP[j] : (col == 2 ? W.trD[j] : (col == 3 ? W.trR[j] : W.tr[j]));
			Text(c, show, SectionName(s));
			Vis(c, W.tr[j], col == 0); Vis(c, W.trP[j], col == 1); Vis(c, W.trD[j], col == 2); Vis(c, W.trR[j], col == 3);
		}
		const int at = TreeRowOf(Sel);   // -1 = scrolled away
		Vis(c, W.trHi, Query.empty() && at > 0);
		if (Query.empty() && at > 0) Move(c, W.trHi, TrX, TrY0 + at * TrPitch, TrW, 44);
		BuildShown();
		Scroll = std::clamp(Scroll, 0, MaxScroll());
		if (Query.empty()) Text(c, W.paneTitle, Sel < SectionCount() ? SectionName(Sel) : "");
		else {
			int hits = 0;
			for (const auto& it : Shown) if (it.type != T::Head) ++hits;
			Text(c, W.paneTitle, std::to_string(hits) + " found");
		}
	}
	for (int r = 0; r < Rows; ++r) FillRow(c, r);
	PlaceStars(c);
	if (Settings) PlaceKnob(c, Scroll, MaxScroll());
	else PlaceKnob(c, OvScroll, MaxOvScroll());
	PlacePopups(c);
	// the box widgets wait 6000 units left of the page (a hidden widget still eats the clicks under it) and move in when shown
	const bool box = BoxOpen.load();
	const WH b[] = {W.boxDim, W.boxFrame, W.boxText, W.boxApply, W.boxDiscard};
	for (int i = 0; i < 5; ++i) {
		const auto& r = W.boxRect[static_cast<std::size_t>(i)];
		if (b[i] == None) continue;
		const D2RL::Widgets::Rect at {r.x + (box ? 6000 : 0), r.y, r.width, r.height};
		(void)widgets->setWidgetRect(c, b[i], &at);
		Vis(c, b[i], box);
	}
	const std::string message = !Footer.empty() ? Footer : (Pending.empty() ? std::string() : PendingLine());
	const bool pendingLine = Footer.empty() && !Pending.empty();   // "N unsaved changes" in purple (FootP)
	Text(c, pendingLine ? W.footP : W.foot, message); Text(c, pendingLine ? W.foot : W.footP, "");
	Vis(c, W.footStar, message.empty()); Vis(c, W.footNote, message.empty());   // the restart footer when there is no message
	Vis(c, W.footStarO, message.empty() && AnyWarn()); Vis(c, W.footNoteO, message.empty() && AnyWarn());   // right half
}

// ---- lookups + binding ------------------------------------------------------------------------------------------
auto Lookup(const D2RL::PluginContext* c) -> bool {
	WH root = None;
	if (widgets->findPanel(c, PageName, &root) != D2RL::Widgets::Result::Success) return false;
	if (W.ok && root == W.root) return true;
	W = {};
	W.root = root;
	RectSearch = {};   // new widgets start at the layout rect - centre them again
	char n[24];
	auto f = [&](const char* fmt, int i) { std::snprintf(n, sizeof(n), fmt, i); return Find(c, n); };
	W.profLbl = Find(c, "OvProfLbl"); W.ddBox = Find(c, "DdBox"); W.ddText = Find(c, "DdText");
	W.profOpt = Find(c, "ProfOpt"); W.profAdd = Find(c, "ProfAdd"); W.profImp = Find(c, "ProfImp"); W.profHelp = Find(c, "ProfHelp");
	W.ovDivider = Find(c, "OvDivider"); W.ovCount = Find(c, "OvCount"); W.ovSearchBg = Find(c, "OvSearchBg"); W.ovSearchText = Find(c, "OvSearchText"); W.ovSearchTyped = Find(c, "OvSearchTyped");
	auto match = [&](const std::string& name, int colours) {
		MatchW m;
		m.m = Find(c, (name + "M").c_str()); m.mx = Find(c, (name + "Mx").c_str()); m.u = Find(c, (name + "U").c_str());
		for (int k = 0; k < colours; ++k) m.suf[static_cast<std::size_t>(k)] = Find(c, (name + "S" + std::to_string(k)).c_str());
		return m;
	};
	for (int i = 0; i < PmRows; ++i) { W.pmRow[static_cast<std::size_t>(i)] = f("PmRow%d", i); W.pmRowT[static_cast<std::size_t>(i)] = f("PmRowT%d", i); }
	for (int i = 0; i < OvSlots; ++i) {
		auto& o = W.ov[static_cast<std::size_t>(i)];
		o.tri = f("OvTri%d", i); o.head = f("OvHead%d", i); o.name = f("OvName%d", i); o.nameD = f("OvNameD%d", i);
		o.desc = f("OvDesc%d", i); o.descD = f("OvDescD%d", i); o.tog = f("OvTog%d", i); o.set = f("OvSet%d", i); o.note = f("OvNote%d", i);
		o.line = f("OvLine%d", i); o.nameP = f("OvNameP%d", i); o.nameR = f("OvNameR%d", i); o.descR = f("OvDescR%d", i);
		const WH hs[] = {o.tri, o.head, o.name, o.nameD, o.desc, o.descD, o.tog, o.set, o.note, o.line, o.nameP, o.nameR, o.descR};
		for (int k = 0; k < 13; ++k) if (hs[k] != None) (void)widgets->getWidgetRect(c, hs[k], &W.ovBase[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)]);
		W.ovY[static_cast<std::size_t>(i)] = OvY0 + i * OvPitch;
		const std::string no = std::to_string(i);
		W.mHead[static_cast<std::size_t>(i)] = match("OvHead" + no, 1);
		W.mName[static_cast<std::size_t>(i)] = match("OvName" + no, 4);
		W.mDesc[static_cast<std::size_t>(i)] = match("OvDesc" + no, 1);
	}
	W.boxDim = Find(c, "BoxDim"); W.boxFrame = Find(c, "BoxFrame"); W.boxText = Find(c, "BoxText");
	W.boxApply = Find(c, "BoxApply"); W.boxDiscard = Find(c, "BoxDiscard");
	{
		const WH b[] = {W.boxDim, W.boxFrame, W.boxText, W.boxApply, W.boxDiscard};
		for (int i = 0; i < 5; ++i) if (b[i] != None) (void)widgets->getWidgetRect(c, b[i], &W.boxRect[static_cast<std::size_t>(i)]);
	}
	W.ovBack = Find(c, "OvBack"); W.trHi = Find(c, "TrHi"); W.trTri = Find(c, "TrTri");
	W.vdiv = Find(c, "VDiv");
	W.paneTitle = Find(c, "PaneTitle"); W.paneLine = Find(c, "PaneLine");
	for (int i = 0; i < TrRows; ++i) { W.tr[static_cast<std::size_t>(i)] = f("Tr%d", i); W.trP[static_cast<std::size_t>(i)] = f("TrP%d", i); W.trR[static_cast<std::size_t>(i)] = f("TrR%d", i); W.trD[static_cast<std::size_t>(i)] = f("TrD%d", i); }
	for (int r = 0; r < Rows; ++r) {
		auto& w = W.row[static_cast<std::size_t>(r)];
		auto g = [&](const char* p) { std::snprintf(n, sizeof(n), "%s%02d", p, r); return Find(c, n); };
		w.head = g("RHead"); w.line = g("RLine"); w.lbl = g("RLbl"); w.tog = g("RTog"); w.track = g("RTrack"); w.knob = g("RKnob");
		w.num = g("RNum"); w.prev = g("RPrev"); w.next = g("RNext"); w.val = g("RVal"); w.sw = g("RSw"); w.col = g("RCol"); w.rst = g("RRst");
		w.lblR = g("RLblR"); w.star = g("RStar"); w.lblP = g("RLblP"); w.lblD = g("RLblD"); w.lblN = g("RLblN"); w.lblM = g("RLblM");
		std::snprintf(n, sizeof(n), "%02d", r);
		const std::string no = n;
		W.mRowHead[static_cast<std::size_t>(r)] = match("RHead" + no, 1);
		W.mRowLbl[static_cast<std::size_t>(r)] = match("RLbl" + no, 3);
	}
	for (int i = 0; i < static_cast<int>(W.ovStar.size()); ++i) { W.ovStar[static_cast<std::size_t>(i)] = f("OvStar%d", i); W.trStar[static_cast<std::size_t>(i)] = f("TrStar%d", i); }
	for (int i = 0; i < TrGroups; ++i) { W.trGH[static_cast<std::size_t>(i)] = f("TrGH%d", i); W.trGT[static_cast<std::size_t>(i)] = f("TrGT%d", i); }
	W.ovStarH = Find(c, "OvStarH"); W.paneStar = Find(c, "PaneStar"); W.footStar = Find(c, "FootStar"); W.footNote = Find(c, "FootNote");
	for (std::size_t i = 0; i < W.ovStarO.size(); ++i) { W.ovStarO[i] = f("OvStarO%d", static_cast<int>(i)); W.trStarO[i] = f("TrStarO%d", static_cast<int>(i)); }
	W.footP = Find(c, "FootP"); W.paneStarO = Find(c, "PaneStarO"); W.footStarO = Find(c, "FootStarO"); W.footNoteO = Find(c, "FootNoteO");
	W.scroll = Find(c, "RScroll"); W.scrollTrack = Find(c, "ScrollTrack"); W.ovTrack = Find(c, "OvTrack"); W.foot = Find(c, "Foot");
	for (int i = 0; i < DdRows; ++i) { W.ddRow[i] = f("DdRow%d", i); W.ddRowT[i] = f("DdRowT%d", i); }
	W.ddHi = Find(c, "DdHi");
	PickLookup(c);
	W.applyOn = Find(c, "SkxApplyOn"); W.discardOn = Find(c, "SkxDiscardOn");
	WH s = None, h = None;
	if (widgets->findPanel(c, "SettingsPanel", &s) == D2RL::Widgets::Result::Success) {
		if (widgets->findWidget(c, s, "AcceptButton", &h) == D2RL::Widgets::Result::Success) W.accept = h;
		if (widgets->findWidget(c, s, "DefaultButton", &h) == D2RL::Widgets::Result::Success) W.deflt = h;
		if (widgets->findWidget(c, s, "CancelButton", &h) == D2RL::Widgets::Result::Success) W.cancel = h;
	}
	W.ok = true;
	char line[160];
	std::snprintf(line, sizeof(line), "%d widgets found, %d missing (handle budget: 16384 per plugin).", W.found, W.missing);
	Log(line);
	return true;
}

void Bind(const D2RL::PluginContext* c) {
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceSetWidgetEventMessageFieldEnd)) return;
	char n[24];
	auto bind = [&](WH h, const char* cmd) { if (h != None) (void)widgets->setWidgetEventMessage(c, h, D2RL::Widgets::EventKind::Click, Target, cmd); };
	for (int i = 0; i < OvSlots; ++i) {
		std::snprintf(n, sizeof(n), "Set%d", i); bind(W.ov[static_cast<std::size_t>(i)].set, n);
		std::snprintf(n, sizeof(n), "OvTog%d", i); bind(W.ov[static_cast<std::size_t>(i)].tog, n);
	}
	for (int r = 0; r < Rows; ++r) {
		const auto& w = W.row[static_cast<std::size_t>(r)];
		std::snprintf(n, sizeof(n), "Rst%02d", r); bind(w.rst, n);
		std::snprintf(n, sizeof(n), "Tog%02d", r); bind(w.tog, n);
	}
}

// ---- the mouse + keys (window procedure): Apply / Discard + our own controls ------------------------------------
struct Ev { int kind; float x, y; int arg; };   // 0 press, 1 move, 2 release, 3 wheel, 4 char, 5 backspace, 6 return, 7 escape, 8 Apply, 9 Discard,
                                                // 10 box Apply, 11 box Discard, 12 box Escape, 13 colour window Cancel, 14 its OK, 15 its next field
std::mutex       EvLock;
std::vector<Ev>  Events;
std::atomic_bool EvQueued {false};
std::mutex       RectLock;
D2RL::Widgets::ScreenRect PageRect {}, ApplyRect {}, DiscardRect {}, BoxApplyRect {}, BoxDiscardRect {};
void __cdecl HandleEvents(const D2RL::PluginContext* c, void*) noexcept;

void Queue(int kind, float x, float y, int arg) {
	{
		std::lock_guard<std::mutex> g(EvLock);
		if (kind == 1 && !Events.empty() && Events.back().kind == 1) Events.back() = {kind, x, y, arg};   // only the last place counts
		else if (Events.size() < 256) Events.push_back({kind, x, y, arg});
	}
	if (Ctx != nullptr && !EvQueued.exchange(true) && threads->runOnUiThread(Ctx, HandleEvents, nullptr) != D2RL::Threads::Result::Success) EvQueued.store(false);
}

// the page and the game's Apply / Discard in window pixels (= getWidgetScreenRect)
void ReadRects(const D2RL::PluginContext* c) {
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetWidgetScreenRectFieldEnd)) return;
	D2RL::Widgets::ScreenRect p {}, a {}, d {}, ba {}, bd {}, t {};
	(void)widgets->getWidgetScreenRect(c, W.root, &p);
	if (W.accept != None) (void)widgets->getWidgetScreenRect(c, W.accept, &a);
	if (W.cancel != None) (void)widgets->getWidgetScreenRect(c, W.cancel, &d);
	if (W.boxApply != None) (void)widgets->getWidgetScreenRect(c, W.boxApply, &ba);
	if (W.boxDiscard != None) (void)widgets->getWidgetScreenRect(c, W.boxDiscard, &bd);
	// the scroll groove's real place in page units
	const WH track = W.ovTrack != None ? W.ovTrack : W.scrollTrack;
	if (track != None && widgets->getWidgetScreenRect(c, track, &t) == D2RL::Widgets::Result::Success && p.width > 1 && t.height > 1) {
		const float k = PageW / p.width;
		TrackRect = {(t.x - p.x) * k, (t.y - p.y) * k, t.width * k, t.height * k, true};
	}
	PageRectUi = p; ApplyRectUi = a; DiscardRectUi = d;
	if (p.width > 1) {   // the Loot-Filter buttons' real size (their sprites) in page units
		const float k = PageW / p.width;
		auto pr = [&](WH h, PRect& out) {
			D2RL::Widgets::ScreenRect r {};
			if (h != None && widgets->getWidgetScreenRect(c, h, &r) == D2RL::Widgets::Result::Success && r.width > 1)
				out = {static_cast<int>((r.x - p.x) * k), static_cast<int>((r.y - p.y) * k), static_cast<int>(r.width * k), static_cast<int>(r.height * k)};
		};
		pr(W.profOpt, RectOpt); pr(W.profAdd, RectAdd); pr(W.profImp, RectImp);
		const PRect old = RectSearch;
		pr(W.ovSearchBg, RectSearch);
		D2RL::Widgets::Rect cur {};   // also when the game rebuilt the text box at its layout rect
		const bool textOff = W.ovSearchText != None && widgets->getWidgetRect(c, W.ovSearchText, &cur) == D2RL::Widgets::Result::Success
			&& RectSearch.w > 1 && (cur.x != RectSearch.x + 64 || cur.y != RectSearch.y);
		if (RectSearch.w > 1 && (textOff || old.x != RectSearch.x || old.y != RectSearch.y || old.w != RectSearch.w || old.h != RectSearch.h)) {
			// text + count vertically centred on the art (clear of its frame), the whole art is the click area
			for (WH h : {W.ovSearchText, W.ovSearchTyped}) Move(c, h, RectSearch.x + 64, RectSearch.y, (std::max)(RectSearch.w - 128, 100), RectSearch.h);
			Move(c, W.ovCount, 900, RectSearch.y, 760, RectSearch.h);
			Log("search box " + std::to_string(RectSearch.x) + "," + std::to_string(RectSearch.y) + " " + std::to_string(RectSearch.w) + "x" + std::to_string(RectSearch.h));
		}
	}
	std::lock_guard<std::mutex> g(RectLock);
	PageRect = p; ApplyRect = a; DiscardRect = d; BoxApplyRect = ba; BoxDiscardRect = bd;
}

#ifdef _WIN32
std::atomic_bool Dragging {false}, SwallowUp {false};   // window thread, with a controller also the overlay thread
auto In(const D2RL::Widgets::ScreenRect& r, float x, float y) -> bool { return r.width > 1 && x >= r.x && x <= r.x + r.width && y >= r.y && y <= r.y + r.height; }

auto TextWanted() noexcept -> bool { return BoxOpen.load() || (Active.load() && (Typing.load() || PickOpen.load())); }
// wnd_hook.cpp calls this before the game gets the event; true = the game does not get it
auto OnInput(const SkInput& in) noexcept -> bool {
	const float x = static_cast<float>(in.x), y = static_cast<float>(in.y);
	if (BoxOpen.load()) {   // the "Settings have changed" box is modal - only its two buttons and Escape / Return
		if (in.kind == SkIn::KeyDown) {
			if (in.arg == VK_ESCAPE) Queue(12, 0, 0, 0);
			else if (in.arg == VK_RETURN) Queue(10, 0, 0, 0);
			return true;
		}
		if (in.kind != SkIn::LDown && in.kind != SkIn::Move) return true;
		if (in.kind == SkIn::LDown) {
			D2RL::Widgets::ScreenRect ba {}, bd {};
			{ std::lock_guard<std::mutex> g(RectLock); ba = BoxApplyRect; bd = BoxDiscardRect; }
			if (In(ba, x, y)) Queue(10, 0, 0, 0);
			else if (In(bd, x, y)) Queue(11, 0, 0, 0);
			return true;
		}
	}
	if (Active.load() && PickOpen.load()) {   // the colour window is modal as well
		switch (in.kind) {
		case SkIn::KeyDown:
			if (in.arg == VK_ESCAPE) Queue(13, 0, 0, 0);
			else if (in.arg == VK_RETURN) Queue(14, 0, 0, 0);
			else if (in.arg == VK_BACK) Queue(5, 0, 0, 0);
			else if (in.arg == VK_TAB) Queue(15, 0, 0, 0);
			return true;
		case SkIn::Char: if (in.arg >= '0' && in.arg <= '9') Queue(4, 0, 0, in.arg); return true;
		case SkIn::LDown:
		case SkIn::Wheel:
		case SkIn::Move: {
			D2RL::Widgets::ScreenRect pr {};
			{ std::lock_guard<std::mutex> g(RectLock); pr = PageRect; }
			const float s = pr.width > 1 ? PageW / pr.width : 1.0f, ux = (x - pr.x) * s, uy = (y - pr.y) * s;
			if (in.kind == SkIn::Move) {
				if (Dragging && !in.left) { Dragging = false; Queue(2, 0, 0, 0); }
				Queue(1, ux, uy, 0);
				return false;
			}
			if (in.kind == SkIn::Wheel) { Queue(3, ux, uy, in.arg > 0 ? -1 : 1); return true; }
			SwallowUp = true;
			if (In(pr, x, y)) { Dragging = true; Queue(0, ux, uy, 0); }
			return true;
		}
		case SkIn::LUp:
			if (Dragging.exchange(false)) Queue(2, 0, 0, 0);
			SwallowUp = false;
			return true;
		default: return true;
		}
	}
	if (Active.load()) {
		if (Typing.load()) {
			if (in.kind == SkIn::Char) { if (in.arg >= 32 && in.arg < 127) Queue(4, 0, 0, in.arg); return true; }
			if (in.kind == SkIn::KeyDown) {
				if (in.arg == VK_BACK) Queue(5, 0, 0, 0);
				else if (in.arg == VK_RETURN) Queue(6, 0, 0, 0);
				else if (in.arg == VK_ESCAPE) Queue(7, 0, 0, 0);
				return true;
			}
			if (in.kind == SkIn::KeyUp) return true;
			if (in.kind == SkIn::TextLost) { Queue(0, -1, -1, 0); return true; }
		}
		D2RL::Widgets::ScreenRect pr {}, ar {}, dr {};
		{ std::lock_guard<std::mutex> g(RectLock); pr = PageRect; ar = ApplyRect; dr = DiscardRect; }
		const float s = pr.width > 1 ? PageW / pr.width : 1.0f;
		if (in.kind == SkIn::Wheel) {
			if (In(pr, x, y)) {
				Queue(3, (x - pr.x) * s, (y - pr.y) * s, in.arg > 0 ? -1 : 1);
				return true;
			}
		} else if (in.kind == SkIn::LDown) {
			// while they show disabled (nothing pending) a press on them does nothing
			if (In(ar, x, y)) { if (GameBtnOn.load()) Queue(8, 0, 0, 0); SwallowUp = true; return true; }
			if (In(dr, x, y)) { if (GameBtnOn.load()) Queue(9, 0, 0, 0); SwallowUp = true; return true; }
			if (In(pr, x, y)) {
				Dragging = true;
				Queue(0, (x - pr.x) * s, (y - pr.y) * s, 0);
				if (PopupOpen.load()) { SwallowUp = true; return true; }   // a press on an open list / palette is ours alone
			} else if (Typing.load() || PopupOpen.load()) Queue(0, -1, -1, 0);   // outside: closes the popup / ends typing
		} else if (in.kind == SkIn::Move && Dragging) {
			if (in.left) Queue(1, (x - pr.x) * s, (y - pr.y) * s, 0);
			else { Dragging = false; Queue(2, 0, 0, 0); }
		} else if (in.kind == SkIn::LUp) {
			if (Dragging) { Dragging = false; Queue(2, 0, 0, 0); }
			if (SwallowUp) { SwallowUp = false; return true; }
		}
	}
	return false;
}

#endif

void WatchMouse() {
#ifdef _WIN32
	if (!SkInputAdd(OnInput, TextWanted)) Log("could not watch the mouse - Apply / Discard, sliders and the dropdown will not react.");
#endif
}

// the other plugins' values for a profile file: [plugin.<id>.<section>] tables (not their [d2rl] match keys)
auto PluginProfileText() -> std::string {
	std::string out, last;
	std::vector<Item> all;   // per section: its on/off box first, then its settings; a bundle's own box before its modules
	for (int g : GroupOrder()) {
		if (g == 0) continue;
		if (g != SkModel::GroupOther) all.push_back(BundleItem(g));
		for (int s = 0; s < SectionCount(); ++s) {
			if (GroupOf(s) != g) continue;
			if (const auto& sec = Sections()[static_cast<std::size_t>(s)]; sec.enKey[0] != '\0') all.push_back(EnItem(sec));
			for (const auto& it : Items(s)) if (it.key[0] != 0) all.push_back(it);
		}
	}
	for (const auto& it : all) {
		if (it.file[0] == '\0' || !it.profile || it.type == T::Head || it.type == T::Text) continue;
		const std::string sec = "plugin." + std::string(it.file) + "." + it.section;
		if (sec != last) { out += "\n[" + sec + "]\n"; last = sec; }
		const std::string v = Saved(it);
		out += std::string(it.key) + " = " + (it.quoted ? "\"" + v + "\"" : v) + "\n";
	}
	return out;
}

// The service bundle's settings in use as toml text (the top level of a profile file), for "+" and the export: its settings file as it
// is + every key it does not have (= its default), so a profile is always complete. "" = no service bundle (a profile then holds the
// other plugins only) or no file yet and nothing to add.
auto SettingsText() -> std::string {
	if (!ExtLinkConnected()) return {};
	HostCfgReload();
	std::string text = HostCfgText();
	const auto have = SkTomlRead(text);
	auto add = [&](const char* section, const char* key, const std::string& value) {
		const auto s = have.find(section);
		if (s == have.end() || s->second.count(key) == 0) text = SkTomlSet(text, section, key, value, -1);
	};
	add("bundle", "enabled", HostCfg("bundle", "enabled", "true"));
	for (const auto& s : Sections()) if (s.enKey[0] != '\0' && s.file[0] == '\0') add(s.enSection, s.enKey, HostCfg(s.enSection, s.enKey, s.enDefault));
	for (const auto& it : AllItems()) if (it.file[0] == '\0') add(it.section, it.key, Saved(it));
	const std::size_t first = text.find_first_not_of('\n');
	text.erase(0, first == std::string::npos ? text.size() : first);
	if (!text.empty() && text.back() != '\n') text += '\n';
	return text;
}
void SaveProfile(const D2RL::PluginContext*, const std::string& name) {
	if (!SafeName(name)) { Footer = "Name: letters, digits, space ' - _ (up to 24), not Default / Custom."; return; }
	if (!Pending.empty()) ApplyPending();
	std::error_code ec;
	std::filesystem::create_directories(ProfileDir(), ec);
	const std::string text = SettingsText() + PluginProfileText();
	if (text.empty()) { Footer = "Nothing to save - no settings found."; return; }
	std::ofstream f(ProfileDir() / std::filesystem::path(name + ".toml"), std::ios::binary | std::ios::trunc);
	f << text;
	if (!f.good()) { Footer = "Could not write the profile."; return; }
	f.close();
	(void)OwnCfgSet("extensions", "profile", name);
	ListProfiles();
	Footer = "Saved profile \"" + name + "\".";
	Log(Footer);
}

// ---- the profile row's "..." menu, import / export (clipboard), rename, open folder ---------------------------------------
auto ShownName() -> std::string { return OwnCfg("extensions", "profile", ""); }
auto ClipboardText() -> std::string {
	std::string out;
#ifdef _WIN32
	if (!OpenClipboard(nullptr)) return out;
	if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
		if (const auto* w = static_cast<const wchar_t*>(GlobalLock(h))) {
			const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
			if (n > 1 && n < 512 * 1024) { out.assign(static_cast<std::size_t>(n), '\0'); WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), n, nullptr, nullptr); out.resize(static_cast<std::size_t>(n - 1)); }
			GlobalUnlock(h);
		}
	}
	CloseClipboard();
#endif
	return out;
}
auto SetClipboardText(const std::string& t) -> bool {
#ifdef _WIN32
	const int n = MultiByteToWideChar(CP_UTF8, 0, t.c_str(), -1, nullptr, 0);
	if (n <= 0 || !OpenClipboard(nullptr)) return false;
	EmptyClipboard();
	bool ok = false;
	if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(n) * sizeof(wchar_t))) {
		if (auto* w = static_cast<wchar_t*>(GlobalLock(g))) { MultiByteToWideChar(CP_UTF8, 0, t.c_str(), -1, w, n); GlobalUnlock(g); ok = SetClipboardData(CF_UNICODETEXT, g) != nullptr; }
		if (!ok) GlobalFree(g);
	}
	CloseClipboard();
	return ok;
#else
	(void)t; return false;
#endif
}
// a clipboard toml counts as a profile when at least one of its keys is one of ours
auto LooksLikeProfile(const std::string& text) -> int {
	std::set<std::string> ours;
	for (const auto& it : AllItems()) ours.insert(IKey(it));
	int n = 0;
	std::string sec, line;
	std::size_t pos = 0;
	while (pos <= text.size()) {
		const std::size_t e = text.find('\n', pos);
		line = Trim(text.substr(pos, e == std::string::npos ? std::string::npos : e - pos));
		pos = e == std::string::npos ? text.size() + 1 : e + 1;
		if (line.empty() || line[0] == '#') continue;
		if (line.front() == '[' && line.back() == ']') { sec = Trim(line.substr(1, line.size() - 2)); continue; }
		const auto eq = line.find('=');
		if (eq != std::string::npos && ours.count(sec + "\n" + Trim(line.substr(0, eq)))) ++n;
	}
	return n;
}
void ImportProfile(const D2RL::PluginContext*) {
	const std::string t = ClipboardText();
	const int keys = t.empty() ? 0 : LooksLikeProfile(t);
	if (keys == 0) { Footer = "The clipboard holds no Skorbis profile (copy one with ... > Export first)."; return; }
	std::string name = "Imported";
	ListProfiles();
	for (int i = 2; std::find(Profiles.begin(), Profiles.end(), name) != Profiles.end() && i < 100; ++i) name = "Imported " + std::to_string(i);
	std::error_code ec;
	std::filesystem::create_directories(ProfileDir(), ec);
	std::ofstream f(ProfileDir() / std::filesystem::path(name + ".toml"), std::ios::binary | std::ios::trunc);
	f << t;
	if (!f.good()) { Footer = "Could not write the imported profile."; return; }
	f.close();
	ListProfiles();
	Footer = "Imported \"" + name + "\" (" + std::to_string(keys) + (keys == 1 ? " setting" : " settings") + ") - pick it in the list, then Apply.";
	Log(Footer);
}
void RenameProfile(const std::string& to) {
	const std::string from = RenameFrom;
	if (!SafeName(to)) { Footer = "Name: letters, digits, space ' - _ (up to 24), not Default / Custom."; return; }
	std::error_code ec;
	std::filesystem::rename(ProfileDir() / std::filesystem::path(from + ".toml"), ProfileDir() / std::filesystem::path(to + ".toml"), ec);
	if (ec) { Footer = "Could not rename \"" + from + "\"."; return; }
	if (ShownName() == from) (void)OwnCfgSet("extensions", "profile", to);
	ListProfiles();
	Footer = "Renamed \"" + from + "\" to \"" + to + "\".";
	Log(Footer);
}
void ProfileMenu(const D2RL::PluginContext*, int row, bool deleteArmed) {
	const std::string p = ShownName();
	const bool saved = SafeName(p) && std::filesystem::exists(ProfileDir() / std::filesystem::path(p + ".toml"));
	switch (row) {
	case 0:   // rename
		if (!saved) { Footer = "Pick a saved profile first (Default / Custom can't be renamed)."; return; }
		RenameFrom = p; NameMode = true; NameText = p; Typing.store(true);
		Footer = "Type the new name for \"" + p + "\" - Return renames, Escape cancels.";
		return;
	case 1: {   // delete (second click)
		if (!saved) { Footer = "Pick a saved profile first (Default / Custom can't be deleted)."; return; }
		if (!deleteArmed) return;
		std::error_code ec;
		std::filesystem::remove(ProfileDir() / std::filesystem::path(p + ".toml"), ec);
		(void)OwnCfgSet("extensions", "profile", "");
		ListProfiles();
		Footer = ec ? "Could not delete \"" + p + "\"." : "Deleted profile \"" + p + "\".";
		Log(Footer);
		return;
	}
	case 2: {   // export: the saved profile file, or the settings in use for Default / Custom
		std::string t;
		if (saved) { std::ifstream f(ProfileDir() / std::filesystem::path(p + ".toml"), std::ios::binary); t.assign(std::istreambuf_iterator<char>(f), {}); }
		else t = SettingsText() + PluginProfileText();
		Footer = !t.empty() && SetClipboardText(t) ? "Copied \"" + (p.empty() ? std::string("Custom") : p) + "\" to the clipboard - share it, import it with the arrow." : "Could not copy to the clipboard.";
		return;
	}
	case 3: {   // open the folder
#ifdef _WIN32
		std::error_code ec;
		std::filesystem::create_directories(ProfileDir(), ec);
		ShellExecuteW(nullptr, L"open", ProfileDir().wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
		Footer = "Opened the profile folder.";
#endif
		return;
	}
	default: return;
	}
}

void EndTyping(const D2RL::PluginContext* c, bool commit) {
	Typing.store(false);
	if (NameMode) {
		NameMode = false;
		if (commit && !RenameFrom.empty()) RenameProfile(NameText);
		else if (commit) SaveProfile(c, NameText);
		else Footer = RenameFrom.empty() ? "Save cancelled." : "Rename cancelled.";
		RenameFrom.clear();
	}
	Refresh(c);
}

// < > on a row (handled on the mouse press - the bound arrow clicks do not arrive for > because the value text / the hidden
// Reset button lie over it in the page)
void Step(int idx, int dir) {
	if (idx < 0 || idx >= static_cast<int>(Shown.size())) return;
	const Item& it = Shown[static_cast<std::size_t>(idx)];
	if (it.type == T::Enum) {
		const int n = static_cast<int>(it.options.size());
		if (n == 0) return;
		int at = 0;
		const std::string v = Cur(it);
		for (int i = 0; i < n; ++i) if (v == it.options[static_cast<std::size_t>(i)].value) at = i;
		SetItem(it, it.options[static_cast<std::size_t>((at + dir + n) % n)].value);
	} else if (it.type == T::Num) {
		SetItem(it, NumStore(it, std::clamp(CurNum(it) + dir * it.step, it.min, it.max)));
	}
}

void Press(const D2RL::PluginContext* c, float x, float y) {
	const bool outside = x < 0;
	if (Typing.load()) {
		const bool inBox = !outside && (NameMode ? InR(x, y, DdX, DdY, DdW, DdH) : InSearch(x, y));
		if (inBox) return;
		if (NameMode) EndTyping(c, !NameText.empty() && !outside);
		else {   // the search: only its cursor goes. Refresh hides and shows every check box and "Settings >", and the game's click on one of them, which has just begun, would be lost
			Typing.store(false);
			SearchText(c);
		}
	}
	if (PmOpen) {   // the "..." menu
		const int row = !outside && InR(x, y, PmX, PmY, PmW, PmRows * PmRowH) ? static_cast<int>((y - PmY) / PmRowH) : -1;
		if (row == 1 && !PmDeleteArmed) { PmDeleteArmed = true; PmDeleteArmedAt = std::chrono::steady_clock::now(); Refresh(c); return; }
		PmOpen = false;
		const bool armed = PmDeleteArmed && std::chrono::steady_clock::now() - PmDeleteArmedAt < std::chrono::seconds(8);
		PmDeleteArmed = false;
		if (row >= 0) ProfileMenu(c, row, armed);
		Refresh(c);
		return;
	}
	if (DdOpen) {
		DdOpen = false;
		const int n = static_cast<int>(Profiles.size()) + 1;
		if (!outside && InR(x, y, DdListX, DdListY, 606, n * DdRowH)) {
			const int i = std::clamp(static_cast<int>((y - DdListY) / DdRowH), 0, n - 1);
			LoadProfile(i == 0 ? std::string("Default") : Profiles[static_cast<std::size_t>(i - 1)]);
		}
		Refresh(c);
		return;
	}
	if (PopupRow >= 0) { PickPress(c, x, y); return; }
	if (outside) return;
	// the scroll groove (both views): press = jump there, then drag
	if (TrackRect.ok && InR(x, y, static_cast<int>(TrackRect.x) - 10, static_cast<int>(TrackRect.y), static_cast<int>(TrackRect.w) + 20, static_cast<int>(TrackRect.h))
		&& (Settings ? MaxScroll() : MaxOvScroll()) > 0) {
		DragScroll = true;
		Queue(1, x, y, 0);
		return;
	}
	// the profile row (both views): dropdown + the Loot-Filter buttons ("?" only has its hover tooltip), then the shared search box
	if (InR(x, y, DdX, DdY, DdW, DdH)) { ListProfiles(); DdOpen = true; Footer.clear(); Refresh(c); return; }
	auto hit = [&](const PRect& r) { return r.w > 1 && InR(x, y, r.x, r.y, r.w, r.h); };
	if (hit(RectOpt)) { PmOpen = true; PmDeleteArmed = false; Footer.clear(); Refresh(c); return; }
	if (hit(RectAdd)) { RenameFrom.clear(); NameMode = true; NameText.clear(); Typing.store(true); Footer = "Type a name for the new profile - Return saves, Escape cancels."; Refresh(c); return; }
	if (hit(RectImp)) { ImportProfile(c); Refresh(c); return; }
	if (InSearch(x, y)) { NameMode = false; Typing.store(true); Refresh(c); return; }
	if (!Settings) {
		const int slot = OvSlotAt(y);
		if (slot >= 0 && x >= 30 && x < 1150) {
			const int li = OvScroll + slot;
			const int line = li < static_cast<int>(OvLines.size()) ? OvLines[static_cast<std::size_t>(li)] : -9;
			if (IsHeader(line)) {   // a header's name / triangle folds its group
				auto& open = SkModel::Groups()[static_cast<std::size_t>(LineGroup(line))].open;
				open = !open;
				Footer.clear();
				Refresh(c);
			}
			else if (line <= -100) { Sel = -line - 100; TreeShow(Sel); Settings = true; Scroll = 0; Footer.clear(); Refresh(c); }   // a settings hit line opens the filtered settings
		}
		return;
	}
	// "Overview" (back to the overview; the search text stays - one box for both views)
	if (InR(x, y, BackX, BackY, BackW, BackH)) { Settings = false; Footer.clear(); Refresh(c); return; }
	if (InR(x, y, TrX, TrY0 + TrPitch, TrW, (TrRows - 1) * TrPitch)) {
		const int j = static_cast<int>((y - TrY0) / TrPitch);
		const auto tree = TreeLines();
		const int line = j >= 0 && j < static_cast<int>(tree.size()) ? tree[static_cast<std::size_t>(j)] : -9;
		if (IsHeader(line)) TreeFold(line);
		else if (line >= 0) { Sel = line; Scroll = 0; Query.clear(); }
		Footer.clear();
		Refresh(c);
		return;
	}
	if (x < PaneX) return;
	for (int r = 0; r < Rows; ++r) {
		const int idx = Scroll + r;
		if (idx >= static_cast<int>(Shown.size())) break;
		const Item& it = Shown[static_cast<std::size_t>(idx)];
		const int ry = RowY(r);
		if (it.type == T::Enum || it.type == T::Num) {
			if (InR(x, y, SX - 66, ry + 8, 62, 56)) { Step(idx, -1); Footer.clear(); Refresh(c); return; }
			if (InR(x, y, SX + 476, ry + 8, 62, 56)) { Step(idx, +1); Footer.clear(); Refresh(c); return; }
		}
		if (it.type == T::Num && InR(x, y, SX - 4, ry + 4, KnobRange + KnobW + 10, 60)) { DragRow = r; Queue(1, x, y, 0); return; }
		if (it.type == T::Colour && InR(x, y, SX, ry + 10, 400, 50)) { PickStart(c, idx); return; }   // the box or its numbers
	}
}

void DragKnob(const D2RL::PluginContext* c, float y) {
	const Track t = TrackRect;
	const int max = Settings ? MaxScroll() : MaxOvScroll();
	if (!t.ok || max <= 0) return;
	const float travel = t.h - 2 * ScrollMargin - ScrollKnobH;
	const float f = std::clamp((y - (t.y + ScrollMargin + ScrollKnobH / 2.0f)) / (travel > 1 ? travel : 1), 0.0f, 1.0f);
	const int pos = static_cast<int>(std::lround(f * max));
	int& cur = Settings ? Scroll : OvScroll;
	if (pos == cur) return;
	cur = pos;
	PopupRow = -1;
	Refresh(c);
}

void Drag(const D2RL::PluginContext* c, float x) {
	const int idx = Scroll + DragRow;
	if (DragRow < 0 || idx >= static_cast<int>(Shown.size())) return;
	const Item& it = Shown[static_cast<std::size_t>(idx)];
	if (it.type != T::Num) return;
	const float t = std::clamp((x - SX - KnobW / 2.0f) / KnobRange, 0.0f, 1.0f);
	const float v = std::clamp(std::round((it.min + t * (it.max - it.min)) / it.step) * it.step, it.min, it.max);
	SetItem(it, NumStore(it, v));
	Footer.clear();
	FillRow(c, DragRow);
	Text(c, W.foot, ""); Text(c, W.footP, Pending.empty() ? std::string() : PendingLine());   // slider drag: the purple pending line
	Text(c, W.ddText, ShownProfile());
	SetGameButtons(c, !Pending.empty() || !LoadedProfile.empty());
}

// ---- the "Settings have changed" box -----------------------------------------------------------------------------
void ShowBox(const D2RL::PluginContext* c, const std::string& target) {
	BoxTarget = target;
	DdOpen = false; PopupRow = -1; DragRow = -1; DragScroll = false; PmOpen = false;
	if (Typing.load()) { Typing.store(false); NameMode = false; }
	Text(c, W.boxText, "Settings have changed. Would you like to apply the changes or discard them?");
	BoxOpen.store(true);
	ReadRects(c);
	Refresh(c);
	ReadRects(c);   // the buttons' screen rects exist once they are visible
	Log("box shown for " + target);
}
// Apply / Discard on the box: finish what the user started - send the held-back CheckChanges again (passed through once)
void FinishBox(const D2RL::PluginContext* c, bool apply) {
	if (apply) ApplyPending(); else Discard();
	BoxOpen.store(false);
	Refresh(c);
	const std::string target = BoxTarget;
	BoxTarget.clear();
	Passthrough.store(true);
	const D2RL::Widgets::UiAction a {D2RL::Widgets::UiActionSize, 0, "SettingsPanelMessage", "CheckChanges", target.c_str()};
	const auto r = widgets->dispatchUiAction(c, &a);
	if (r != D2RL::Widgets::Result::Success) Passthrough.store(false);
	Log(std::string(apply ? "box Apply" : "box Discard") + " -> CheckChanges:" + target + " sent (result " + std::to_string(static_cast<unsigned>(r)) + ")");
}
// Escape on the box: stay on our tab - our own CheckChanges is sent again (page stays up; the game's tab bar keeps its highlight on
// the clicked tab, the SDK can't move it).
void CancelBox(const D2RL::PluginContext* c) {
	BoxOpen.store(false);
	const bool tab = BoxTarget != "Close";
	BoxTarget.clear();
	Footer = "Changes kept - Apply keeps, Discard drops.";
	Refresh(c);
	if (!tab) return;
	// (the game ignores posted clicks, so the tab bar highlight stays on the clicked tab; our page stays up)
	Passthrough.store(true);
	const D2RL::Widgets::UiAction a {D2RL::Widgets::UiActionSize, 0, "SettingsPanelMessage", "CheckChanges", PageName};
	if (widgets->dispatchUiAction(c, &a) != D2RL::Widgets::Result::Success) Passthrough.store(false);
	Log("box Escape -> CheckChanges:" + std::string(PageName) + " sent");
}

void __cdecl HandleEvents(const D2RL::PluginContext* c, void*) noexcept {
	EvQueued.store(false);
	std::vector<Ev> evs;
	{ std::lock_guard<std::mutex> g(EvLock); evs.swap(Events); }
	if (!Active.load() || !W.ok) return;
	for (const auto& e : evs) {
		switch (e.kind) {
		case 0: Press(c, e.x, e.y); break;
		case 1: if (PopupRow >= 0) Pick.Hover(e.x - PickX, e.y - PickY); else if (DragScroll) DragKnob(c, e.y); else if (DragRow >= 0) Drag(c, e.x); break;
		case 2: DragScroll = false; Pick.drag = -1; if (DragRow >= 0) { DragRow = -1; Refresh(c); } break;
		case 3:
			if (PopupRow >= 0) Pick.Wheel(e.x - PickX, e.y - PickY, e.arg);
			else if (Settings && !DdOpen && e.x >= PaneX) { Scroll = std::clamp(Scroll + e.arg * 3, 0, MaxScroll()); PopupRow = -1; Refresh(c); }
			else if (Settings && !DdOpen && e.x >= 0) { TrScroll = std::clamp(TrScroll + e.arg * 3, 0, MaxTrScroll()); Refresh(c); }
			else if (!Settings && !DdOpen) { OvScroll = std::clamp(OvScroll + e.arg, 0, MaxOvScroll()); Refresh(c); }
			break;
		case 10: if (BoxOpen.load()) FinishBox(c, true); break;
		case 11: if (BoxOpen.load()) FinishBox(c, false); break;
		case 12: if (BoxOpen.load()) CancelBox(c); break;
		case 13: PickEnd(c, false); break;
		case 14: PickEnd(c, true); break;
		case 15: if (PopupRow >= 0) Pick.Field((Pick.field + 1) % 3); break;
		case 4:
			if (PopupRow >= 0) { Pick.Type(e.arg); break; }
			if (NameMode) { if (NameText.size() < 24) NameText.push_back(static_cast<char>(e.arg)); }
			else if (Query.size() < 40) { Query.push_back(static_cast<char>(e.arg)); Scroll = 0; OvScroll = 0; }
			Refresh(c);
			break;
		case 5:
			if (PopupRow >= 0) { Pick.Type(0); break; }
			if (NameMode) { if (!NameText.empty()) NameText.pop_back(); }
			else if (!Query.empty()) { Query.pop_back(); Scroll = 0; OvScroll = 0; }
			Refresh(c);
			break;
		case 6: EndTyping(c, true); break;
		case 7: if (!NameMode) Query.clear(); EndTyping(c, false); break;
		case 8: ApplyPending(); Refresh(c); break;
		case 9: Discard(); Refresh(c); break;
		default: break;
		}
	}
	SkTextSync();
}

// ---- clicks from the bound buttons --------------------------------------------------------------------------------
void Click(const D2RL::PluginContext* c, const std::string& cmd) {
	Footer.clear();
	if (cmd.rfind("Set", 0) == 0) {
		const int li = OvScroll + std::atoi(cmd.c_str() + 3);   // slot -> overview line -> module
		if (li < 0 || li >= static_cast<int>(OvLines.size()) || OvLines[static_cast<std::size_t>(li)] < 0) { Refresh(c); return; }
		Sel = OvLines[static_cast<std::size_t>(li)];
		TreeShow(Sel);
		Settings = true; Scroll = 0; Query.clear(); DdOpen = false;
	} else if (cmd.size() >= 5) {
		const std::string kind = cmd.substr(0, cmd.size() - 2);
		const int idx = Scroll + std::atoi(cmd.c_str() + cmd.size() - 2);
		if (Settings && idx >= 0 && idx < static_cast<int>(Shown.size())) {
			const Item& it = Shown[static_cast<std::size_t>(idx)];
			if (kind == "Rst" && it.type == T::Colour) {
				SetItem(it, it.def);
			}
		}
	}
	Refresh(c);
}

// UI thread, ~every 100 ms while our tab is open (and after a check box click): the game's check boxes, closing.
void __cdecl Poll(const D2RL::PluginContext* c, void*) noexcept {
	PollQueued.store(false);
	SkTextSync();
	if (!Active.load() || !W.ok) return;
	D2RL::Widgets::State st {};
	if (widgets->getWidgetState(c, W.root, &st) != D2RL::Widgets::Result::Success || !st.visible) {
		Active.store(false);
		Typing.store(false);
		PopupOpen.store(false); PickOpen.store(false);
		BoxOpen.store(false);
		DdOpen = false; PopupRow = -1; DragRow = -1; NameMode = false; DragScroll = false;
		SetGameButtons(c, false);   // our copies go (the page is hidden anyway)
		return;
	}
	ReadRects(c);
	SetGameButtons(c, (!Pending.empty() || !LoadedProfile.empty()) && !BoxOpen.load());   // the game may reset them - corrected when they differ
	bool changed = false;
	if (BoxOpen.load()) return;
	if (!Settings) {
		for (int slot = 0; slot < OvSlots; ++slot) {
			const int li = OvScroll + slot;
			if (li >= static_cast<int>(OvLines.size())) break;
			const int i = OvLines[static_cast<std::size_t>(li)];
			bool t = false;
			if (i == HeadLine(SkModel::GroupOther) || IsOther(i)) continue;   // other plugins have no box
			if (IsHeader(i)) {   // a bundle's own box
				const int g = LineGroup(i);
				if (!Toggled(c, W.ov[static_cast<std::size_t>(slot)].tog, t) || t == BundleOn(g)) continue;
				SetItem(BundleItem(g), t ? "true" : "false");
				changed = true;
				continue;
			}
			const bool on = i >= 0 && ModuleOn(i);
			if (!Toggled(c, W.ov[static_cast<std::size_t>(slot)].tog, t) || t == on) continue;
			if (i < 0) continue;   // a search hit line has no box
			if (!BundleOn(GroupOf(i))) { Footer = "The bundle is off - tick its box first."; changed = true; continue; }   // undone by Refresh
			SetModuleOn(i, t);
			changed = true;
		}
	} else {
		for (int r = 0; r < Rows; ++r) {
			const int idx = Scroll + r;
			if (idx >= static_cast<int>(Shown.size()) || Shown[static_cast<std::size_t>(idx)].type != T::Bool) continue;
			const Item& it = Shown[static_cast<std::size_t>(idx)];
			bool t = false;
			if (!Toggled(c, W.row[static_cast<std::size_t>(r)].tog, t) || t == (Cur(it) == "true")) continue;
			SetItem(it, t ? "true" : "false");
			changed = true;
		}
	}
	if (changed) { Footer.clear(); Refresh(c); }
}

void PadFrame(const D2RL::Overlay::Frame& frame);   // options_pad.inc

void __cdecl OnFrame(const D2RL::PluginContext* c, const D2RL::Overlay::Frame* frame, void*) noexcept {
	if (frame == nullptr) return;
	try {
		PadFrame(*frame);
	} catch (...) {
	}
	if (!Active.load()) return;
	static auto last = std::chrono::steady_clock::now();
	const auto now = std::chrono::steady_clock::now();
	if (now - last < std::chrono::milliseconds(100) || PollQueued.exchange(true)) return;
	last = now;
	if (threads->runOnUiThread(c, Poll, nullptr) != D2RL::Threads::Result::Success) PollQueued.store(false);
}

// D2RLoader older than 1.4.2 (no SDK input listener / text session): the page shows one line, nothing else (the data mod still
// adds the tab - it can not know the loader). The Plugin Settings Guard works on every loader.
constexpr const char* NeedsLoaderText = "Options > Extensions needs D2RLoader 1.4.2 or newer.";
void ShowNeedsLoader(const D2RL::PluginContext* c) {
	// every widget of the page off (the layout shows many by default: rows, tree, palette, lists), then the one line
	for (WH h : W.all) Vis(c, h, false);
	const WH line = W.ov[0].head;
	Move(c, line, 80, OvY0, 1600, 72);
	Text(c, line, NeedsLoaderText);
	Vis(c, line, true);
}

// Large Font Mode was switched while the game runs: the places read at the first open are those of the other look
void LargeFontChanged() {
	const bool large = SkLargeFont::PagePercent.load() > 100;
	for (std::size_t i = 0; i < W.ovBase.size(); ++i) {   // = d2rmm/mod.js (description, its dim and red copies, check box)
		for (const std::size_t k : {std::size_t {4}, std::size_t {5}, std::size_t {12}}) { W.ovBase[i][k].x = large ? 520 : 500; W.ovBase[i][k].width = large ? 735 : 660; }
		W.ovBase[i][6].x = large ? 1264 : 1180;
		W.ovY[i] = -9999;   // placed again
	}
}

std::atomic<int> Mode {-1};   // TabMode once decided (first UI message), -1 = not yet
bool InputOk = false;          // OptionsTabInit: SDK input listener + text session there (D2RLoader 1.4.2+)

// UI thread: our tab was just selected.
void __cdecl Opened(const D2RL::PluginContext* c, void*) noexcept {
	const bool known = W.ok;
	const int  before = SkLargeFont::PagePercent.load();
	SkLargeFont::Refresh(c, Overlay);
	if (!Lookup(c)) { Log("page not found - is the Skorbis Safeguards Bundle data mod installed (ticked in D2RMM)?"); return; }
	if (known && before != SkLargeFont::PagePercent.load()) LargeFontChanged();
	if (Mode.load() == static_cast<int>(TabMode::NoInput)) {
		ShowNeedsLoader(c);
		static bool told = false;
		if (!told) { told = true; Log(std::string(NeedsLoaderText) + " (this loader has no SDK input listener) - the page shows only that line."); }
		return;
	}
	WatchMouse();
	HostCfgReload();
	// other plugins - the first open registers their pages (every plugin is loaded by now), later opens re-read their files
	if (OtherPluginsScan()) { SkModel::SortSections(); Sel = 0; Settings = false; }
	Bind(c);
	ListProfiles();
	ReadRects(c);
	DdOpen = false; PopupRow = -1; DragRow = -1; NameMode = false; DragScroll = false; PmOpen = false; PmDeleteArmed = false;
	BoxOpen.store(false);
	Typing.store(false);
	Footer.clear();
	GameBtnState = -1;   // the game may have changed them on its own tabs
	ProbeDataMod(c);
	Active.store(true);
	Refresh(c);
}

void __cdecl ShowBoxLater(const D2RL::PluginContext* c, void* p) noexcept {
	auto* t = static_cast<std::string*>(p);
	if (Active.load() && W.ok) ShowBox(c, *t);
	delete t;
}

void __cdecl ShowDefaults(const D2RL::PluginContext* c, void*) noexcept {
	LoadProfile("Default");
	Footer = Pending.empty() ? "Everything is already at its default." : "Defaults loaded - Apply to use them, Discard to go back.";
	Refresh(c);
}

void __cdecl ClickLater(const D2RL::PluginContext* c, void* p) noexcept {
	auto* s = static_cast<std::string*>(p);
	Click(c, *s);
	delete s;
}

auto __cdecl KeyFilter(const D2RL::PluginContext*, const D2RL::Input::KeyEvent*, void*) noexcept -> D2RL::Input::KeyEventResult {
	return (Active.load() && (Typing.load() || PickOpen.load())) || BoxOpen.load() ? D2RL::Input::KeyEventResult::Block : D2RL::Input::KeyEventResult::Continue;
}

auto SkextCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	char line[300];
	std::snprintf(line, sizeof(line), "skext %s: tab %s, view %s, %d widgets (%d missing), %zu pending, %zu profiles in %s",
		SKORBIS_SAFEGUARDS_VERSION, Active.load() ? "open" : "closed", Settings ? "settings" : "overview", W.found, W.missing, Pending.size(),
		Profiles.size(), ProfileDir().string().c_str());
	command->plugin->WriteConsoleMessage(line);
	Log(line);
	const int m = Mode.load();
	const std::string state = std::string("skext mode: ") + (m < 0 ? "not decided yet (no UI message so far)" : m == static_cast<int>(TabMode::Full) ? "full"
		: m == static_cast<int>(TabMode::NoInput) ? "needs D2RLoader 1.4.2 (one line on the page)" : "standing down for an old UI Bundle")
		+ " | " + ExtLinkStatus() + " | " + SkInputStatus() + " | profile in use: \"" + OwnCfg("extensions", "profile", "") + "\"";
	command->plugin->WriteConsoleMessage(state.c_str());
	Log(state);
	const std::string pages = "skext " + SharedPagesStatus();
	command->plugin->WriteConsoleMessage(pages.c_str());
	Log(pages);
	std::string data = "skext data mod parts (when the tab last opened):";
	for (int s = 0; s < SectionCount(); ++s) {
		const int v = s < static_cast<int>(DataState.size()) ? DataState[static_cast<std::size_t>(s)] : -1;
		data += std::string(" ") + SectionName(s) + "=" + (v == 1 ? "MISSING" : (v == 0 ? "ok" : "?"));
	}
	command->plugin->WriteConsoleMessage(data.c_str());
	Log(data);
	return D2RL::ConsoleCommandResult::Handled;
}

}  // namespace

// Called first by main.cpp for every UI message; true = consume it.
auto OptionsTabOnUiMessage(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event) noexcept -> bool {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr) return false;
	const char* t = event->target;
	const char* m = event->command;
	// the first UI message decides the mode (every plugin is loaded by then): service bundle, old UI Bundle, loader
	if (Mode.load() < 0) Mode.store(static_cast<int>(ExtLinkDecide(InputOk)));
	if (Mode.load() == static_cast<int>(TabMode::OldUi)) return false;   // the old UI Bundle runs the tab
	if (Mode.load() == static_cast<int>(TabMode::NoInput)) {             // only the "needs 1.4.2" line on our page
		if (std::strcmp(t, "SettingsPanelMessage") == 0 && std::strcmp(m, "CheckChanges") == 0 && event->text != nullptr && std::strcmp(event->text, PageName) == 0)
			(void)threads->runOnUiThread(context, Opened, nullptr);
		return false;
	}
	if (std::strcmp(t, "SettingsPanelMessage") == 0 && std::strcmp(m, "CheckChanges") == 0) {
		const bool ours = event->text != nullptr && std::strcmp(event->text, PageName) == 0;
		if (Passthrough.exchange(false)) {   // our own replay after Apply / Discard on the box
			if (ours) { (void)threads->runOnUiThread(context, Opened, nullptr); return false; }
			Active.store(false); Typing.store(false); PopupOpen.store(false); PickOpen.store(false); BoxOpen.store(false);
			(void)threads->runOnUiThread(context, RestoreGameButtons, nullptr);
			return false;
		}
		if (ours) { (void)threads->runOnUiThread(context, Opened, nullptr); return false; }
		// another tab or closing Options (X / Escape) with pending changes -> the game's own
		// "Settings have changed" box; the message is held back and sent again after Apply / Discard.
		if (Active.load() && !Pending.empty()) {
			if (!BoxOpen.load()) (void)threads->runOnUiThread(context, ShowBoxLater, new std::string(event->text != nullptr ? event->text : "Close"));
			return true;
		}
		const bool was = Active.exchange(false);
		Typing.store(false);
		PopupOpen.store(false); PickOpen.store(false);
		if (was) (void)threads->runOnUiThread(context, RestoreGameButtons, nullptr);
		return false;
	}
	if (std::strcmp(t, Target) == 0) {
		const std::string cmd = m;
		if (cmd.rfind("Tog", 0) == 0 || cmd.rfind("OvTog", 0) == 0) (void)threads->runOnUiThread(context, Poll, nullptr);   // check boxes: polled
		else (void)threads->runOnUiThread(context, ClickLater, new std::string(cmd));
		return true;
	}
	if (Active.load() && std::strcmp(t, "OptionsPanelMessage") == 0 && std::strcmp(m, "ResetToDefaults") == 0) {
		(void)threads->runOnUiThread(context, ShowDefaults, nullptr);
		return true;
	}
	return false;
}

#include "options_pad.inc"

auto OptionsTabInit(const D2RL::PluginContext* context, bool inputOk) noexcept -> bool {
	Ctx = context;
	InputOk = inputOk;
	if (context->QueryService(&Overlay) == D2RL::ServiceQueryResult::Success && D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		const D2RL::Overlay::CallbackRegistration cb {
			.structSize = D2RL::Overlay::CallbackRegistrationSize,
			.flags      = 0,
			.phase      = D2RL::Overlay::Phase::AfterGameUi,
			.priority   = -21,
			.callback   = OnFrame,
			.userData   = nullptr,
		};
		if (Overlay->registerFrameCallback(context, &cb, &FrameCb) != D2RL::Overlay::Result::Success) Log("no overlay clock - check boxes will not react.");
	}
	if (context->QueryService(&Input) == D2RL::ServiceQueryResult::Success && D2RL::HasInputServiceField(Input, D2RL::InputServiceRegisterKeyListenerFieldEnd)) {
		const D2RL::Input::KeyListenerRegistration kl {D2RL::Input::KeyListenerRegistrationSize, 0, KeyFilter, nullptr};
		if (Input->registerKeyListener(context, &kl, &KeyListener) != D2RL::Input::Result::Success) Log("key listener could not be registered - hotkeys may fire while typing.");
	}
	PadInit(context);
	if (!context->RegisterConsoleCommand("skext", SkextCommand, "Skorbis: Extensions tab state (skext)."))
		context->LogInfo("Console command skext could not be registered.");
	Log(inputOk ? "on (Options > Extensions; console skext)." : "this D2RLoader has no SDK input listener: the page will say it needs D2RLoader 1.4.2 or newer (console skext).");
	return true;
}

void OptionsTabUnload() noexcept {
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle) (void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
	if (Input != nullptr && KeyListener != D2RL::Input::InvalidKeyListenerHandle) (void)Input->unregisterKeyListener(Ctx, KeyListener);
}
