// Skorbis UI Bundle - module "Floating Numbers" ([floating_numbers], console "skfloat").
//
// Look: bold numbers (drawn twice, 1 px apart) with a black outline and a soft dark halo, 36 px at 2560x1440 (54 layout units).
//   - Damage you + your merc / summons deal, above EVERY monster you hit, following it (hits + positions: float_native.cpp,
//     based on PyreFly's Floating Damage with his permission). White (every colour here is a setting, these are the defaults); a new best hit turns crafted orange (Diablo III rule: a hit
//     that is not tiny (small_hit_pct) is a candidate, it is "best" when it beats the record; the record shrinks 3 % per
//     second, the first 10 candidates only calibrate, 10 s without damage resets). Crits / deadly strikes: Diablo III yellow, Crushing Blow: unique gold (its own number).
//     simple_style "total" = one running total per monster that counts up and fades total_fade s after the last hit or the kill;
//     a crit makes it jump and turn yellow (Crushing Blow: gold) for a moment, a new best hit the same in orange.
//     "hits" = one number per hit with the Diablo III motion, measured from the game: it starts twice as big, shrinks at once, is thrown
//     up a little, falls and fades early. Crits and best hits 1.4x. A number looks for a free line once, when it starts, and keeps it.
//   - Small hits (under small_pct % of the monster's max life AND under small_hit_pct % of your best hit lately: thorns, auras, ticks;
//     never a crit or a Crushing Blow): hide_small = no number of their own
//     (they still count in the total and DPS); merge_small (hits mode) = one merged number per monster per second.
//   - On you: damage taken (red), life gained (green, one number per second), rising beside the player.
//   - DPS counter (rolling 5 s), off by default.
// Numbers inside an open window are skipped; a total whose box would overlap one already drawn this frame moves up a line.
// The module switches itself off when the native witnesses do not match the game (log + Extensions note say why).

#include "bundle.h"
#include "float_own.h"
#include "overlay_draw.h"
#include "settings_model.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/overlay.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

const char* const Sect = "floating_numbers";

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;
std::string                   OffNote;   // non-empty = the Extensions row is greyed with this reason

enum Kind : int { KHit = 0, KTaken, KLife };
// the colours, each a setting: the first three in the order of Kind
enum Col : int { CHit = 0, CTaken, CLife, CCrit, CCrush, CBig, CDps, ColCount };
const struct { const char* key; const char* def; } Cols[ColCount] = {
	{"hit_color", "235,235,235"}, {"taken_color", "220,40,40"}, {"life_color", "60,200,70"},   // white, red, green
	{"crit_color", "249,250,21"},      // Diablo III yellow = critical / deadly strike
	{"crushing_color", "199,179,119"}, // unique gold = Crushing Blow
	{"best_color", "255,168,0"},       // crafted orange = a new best hit
	{"dps_color", "255,255,255"}};
constexpr float NumberU = 54.0f;                                    // layout units (36 px at 2560x1440)
constexpr std::uint32_t TestUnit = 0xFFFFFFF0U;                     // "skfloat test" total at the cursor

struct Settings {
	bool  enabled = true, perHit = false, dps = false, merge = true, shortNums = false, hideSmall = true;
	float smallPct = 1.0f, smallHit = 5.0f, scale = 1.0f, duration = 0.65f, totalFade = 0.5f, dpsX = 30.0f, dpsY = 175.0f, playerY = 0.40f;
	std::uint32_t gen = 0;
	int font = 1;   // Fonts below
	std::uint32_t rgb[ColCount] {};   // 0xRRGGBB, order of Col
} Cfg;
struct FontFile { const char* key; const char* file; };
const FontFile Fonts[] = {{"plain", nullptr}, {"exocet", "data/hd/ui/fonts/exocetblizzardot-medium.otf"}, {"formal", "data/hd/ui/fonts/formal436bt.ttf"},
	{"blizzard", "data/hd/ui/fonts/blizzardglobal-v5_81.ttf"}};

void ReadSettings() {
	Settings s;
	s.enabled   = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	s.perHit    = SkorbisCfg(Sect, "simple_style", "total") == "hits";
	s.scale     = SkorbisCfgFloat(Sect, "scale", 1.0f);
	const std::string font = SkorbisCfg(Sect, "font", "exocet");
	for (int i = 0; i < 4; ++i) if (font == Fonts[i].key) s.font = i;
	s.merge     = SkorbisCfgBool(Sect, "merge_small", true);
	s.hideSmall = SkorbisCfgBool(Sect, "hide_small", true);
	s.smallPct  = std::clamp(SkorbisCfgFloat(Sect, "small_pct", 1.0f), 1.0f, 10.0f);
	s.smallHit  = std::clamp(SkorbisCfgFloat(Sect, "small_hit_pct", 5.0f), 1.0f, 50.0f);
	s.shortNums = SkorbisCfgBool(Sect, "short_numbers", false);
	s.duration  = SkorbisCfgFloat(Sect, "hit_time", 0.65f);   // a new key: old files have the time of the old motion
	s.totalFade = SkorbisCfgFloat(Sect, "total_fade", 0.5f);
	s.dps       = SkorbisCfgBool(Sect, "dps", false);
	s.dpsX      = SkorbisCfgFloat(Sect, "dps_x", 30.0f);
	s.dpsY      = SkorbisCfgFloat(Sect, "dps_y", 175.0f);
	s.playerY   = SkorbisCfgFloat(Sect, "player_y", 0.40f);
	for (int i = 0; i < ColCount; ++i) {
		const SkModel::Colour c = SkModel::RgbOr(SkorbisCfg(Sect, Cols[i].key, Cols[i].def), Cols[i].def);
		s.rgb[i] = static_cast<std::uint32_t>(c.r) << 16 | static_cast<std::uint32_t>(c.g) << 8 | static_cast<std::uint32_t>(c.b);
	}
	if (!(s.smallPct >= 1.0f)) s.smallPct = 1.0f;
	if (s.scale < 0.3f) s.scale = 1.0f;
	if (!(s.duration >= 0.2f)) s.duration = 0.65f;
	s.gen = SkorbisCfgGeneration();
	Cfg = s;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	const char* s = Sect;
	const auto colour = [](const char* label, Col c) { return C(label, Sect, Cols[c].key, Cols[c].def); };
	return {
		H("Look"),
		[&] { Item i = E("Style", s, "simple_style", "total", {{"total", "Running total"}, {"hits", "One number per hit"}}); i.indent = true; return i; }(),
		[&] { Item i = E("Font", s, "font", "exocet", {{"exocet", "Exocet"}, {"formal", "Formal"}, {"blizzard", "Blizzard"}, {"plain", "Plain"}}); i.indent = true; return i; }(),
		N("Size", s, "scale", "1.0", 0.5f, 2.0f, 0.05f, U::Percent, true),
		N("Hit time", s, "hit_time", "0.65", 0.3f, 3.0f, 0.05f, U::Seconds, true),
		N("Total time", s, "total_fade", "0.5", 0.1f, 3.0f, 0.05f, U::Seconds, true),
		B("Short numbers (12.4K / 1.2M)", s, "short_numbers", "false", true),
		H("Colours"),
		colour("Damage", CHit), colour("Critical hit", CCrit), colour("Crushing Blow", CCrush), colour("New best hit", CBig),
		colour("Damage you take", CTaken), colour("Life you gain", CLife), colour("DPS counter", CDps),
		H("Small hits"),
		X("Small = below both, of the monster's life and of your best hit."),
		N("Below % of its life", s, "small_pct", "1", 1, 10, 1, U::Int, true),
		N("Below % of best hit", s, "small_hit_pct", "5", 1, 50, 1, U::Int, true),
		B("Hide small hits", s, "hide_small", "true", true),
		B("Merge small hits", s, "merge_small", "true", true),
		H("DPS counter"),
		B("Show DPS (last 5 s)", s, "dps", "false", true),
		N("X", s, "dps_x", "30", 0, 2000, 5, U::Px, true),
		N("Y", s, "dps_y", "175", 0, 1400, 5, U::Px, true),
		X("Console: skfloat = state,"), X("skfloat test = sample numbers at the cursor."),
		X("Based in part on PyreFly's Floating Damage (his permission)."),
	};
}
auto Note() -> const char* { return OffNote.empty() ? nullptr : OffNote.c_str(); }

using Clock = std::chrono::steady_clock;
auto Secs() -> double { return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }

// ---- mouse cursor in overlay canvas pixels (for "skfloat test") ----------------------------------------------------------
std::atomic<float> CurX {-1.0f}, CurY {-1.0f};
HWND GameWnd = nullptr;
BOOL CALLBACK FindGameWnd(HWND w, LPARAM found) {   // the biggest visible top-level window of our process
	DWORD pid = 0;
	GetWindowThreadProcessId(w, &pid);
	if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || GetWindow(w, GW_OWNER) != nullptr) return TRUE;
	auto* best = reinterpret_cast<HWND*>(found);
	RECT a {}, b {};
	GetWindowRect(w, &a);
	if (*best != nullptr) GetWindowRect(*best, &b);
	if (*best == nullptr || (a.right - a.left) * (a.bottom - a.top) > (b.right - b.left) * (b.bottom - b.top)) *best = w;
	return TRUE;
}
void ReadCursor(float canvasW, float canvasH) {
	static double nextFind = 0;
	if ((GameWnd == nullptr || !IsWindow(GameWnd)) && Secs() > nextFind) {
		nextFind = Secs() + 2.0;
		HWND w = nullptr;
		EnumWindows(FindGameWnd, reinterpret_cast<LPARAM>(&w));
		GameWnd = w;
	}
	POINT p {};
	RECT  c {};
	if (GameWnd != nullptr && GetCursorPos(&p) && ScreenToClient(GameWnd, &p) && GetClientRect(GameWnd, &c) && c.right > 0 && c.bottom > 0
		&& p.x >= 0 && p.y >= 0 && p.x < c.right && p.y < c.bottom) {
		CurX.store(static_cast<float>(p.x) * canvasW / static_cast<float>(c.right));
		CurY.store(static_cast<float>(p.y) * canvasH / static_cast<float>(c.bottom));
		return;
	}
	CurX.store(-1.0f); CurY.store(-1.0f);
}

// ---- open windows (UI thread looks, overlay thread reads) ------------------------------------------------------------------
// Every $LeftPanelAnchor / $RightPanelAnchor window of 3.4.95032; some only exist after their first open -> looked up again.
constexpr const char* LeftPanels[] = {"BankExpansionLayout", "BankOriginalLayout", "CharacterStatsPanel", "HirelingInventoryPanel",
	"HoradricCubeLayout", "VendorPanelLayout", "QuestLogPanelExpansion", "QuestLogPanelOriginal", "WaypointsPanelExpansion",
	"WaypointsPanelOriginal", "PartyPanel", "TradeLayout", "HireMenuPanel", "ImbueItemsPanel", "ScrollOfInifuss",
	"skorbis-safeguards-bundle/VaultPanel", "skorbis-safeguards-bundle/VaultPad"};   // the vault of the Safeguards Bundle, with its page grid
constexpr const char* RightPanels[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout", "SkillsTreePanel"};
constexpr int NumLeft = static_cast<int>(std::size(LeftPanels)), NumCover = NumLeft + static_cast<int>(std::size(RightPanels));
using WH = D2RL::Widgets::WidgetHandle;
constexpr WH None = D2RL::Widgets::InvalidHandle;
std::array<WH, NumCover> CoverHandles = [] { std::array<WH, NumCover> a {}; a.fill(None); return a; }();
WH   AdvHandle = None;   // AdvancedStatsPanel: counts only while CharacterStatsPanel is open (it keeps visible = true)
int  CoverRetry = 0;
struct Covers { std::vector<D2RL::Widgets::ScreenRect> rects; bool leftHalf = false, rightHalf = false; };
Covers OpenWindows;   // under Lock

auto Visible(const D2RL::PluginContext* context, WH h) -> bool {
	D2RL::Widgets::State st {};
	return h != None && widgets->getWidgetState(context, h, &st) == D2RL::Widgets::Result::Success && st.visible;
}
auto UsableRect(const D2RL::PluginContext* context, WH h, D2RL::Widgets::ScreenRect& r) -> bool {
	return widgets->getWidgetScreenRect(context, h, &r) == D2RL::Widgets::Result::Success && r.width > 20 && r.height > 20 && r.x > -1000 && r.y > -1000;
}
auto ReadCovers(const D2RL::PluginContext* context) -> Covers {
	if (CoverRetry-- <= 0) {
		CoverRetry = 1;   // every second look, ~0.1 s: a window that opens for the first time must not have numbers on it
		for (int i = 0; i < NumCover; ++i) {
			auto& h = CoverHandles[static_cast<std::size_t>(i)];
			const char* n = i < NumLeft ? LeftPanels[i] : RightPanels[i - NumLeft];
			if (h == None && widgets->findPanel(context, n, &h) != D2RL::Widgets::Result::Success) h = None;
		}
		if (AdvHandle == None && widgets->findPanel(context, "AdvancedStatsPanel", &AdvHandle) != D2RL::Widgets::Result::Success) AdvHandle = None;
	}
	Covers c;
	bool charOpen = false;
	for (int i = 0; i < NumCover; ++i) {
		const WH h = CoverHandles[static_cast<std::size_t>(i)];
		if (!Visible(context, h)) continue;
		if (i < NumLeft && std::strcmp(LeftPanels[i], "CharacterStatsPanel") == 0) charOpen = true;
		D2RL::Widgets::ScreenRect r {};
		if (UsableRect(context, h, r)) c.rects.push_back(r);
		else (i < NumLeft ? c.leftHalf : c.rightHalf) = true;
	}
	if (CharmInventoryOpen()) c.leftHalf = true;   // our charm window is a loader panel
	D2RL::Widgets::ScreenRect r {};
	if (charOpen && Visible(context, AdvHandle) && UsableRect(context, AdvHandle, r)) c.rects.push_back(r);
	return c;
}

// ---- events (any thread) -> state (overlay thread draws) ------------------------------------------------------------------
struct Pop { int kind; std::int64_t value; double born; float ax, ay; bool big = false; std::uint32_t unit = 0; float wx = 0, wy = 0;
	bool crit = false; float spread = 0, side = 0; int line = -1; bool crush = false; };   // side: thrown left / right (-1 .. 1); line: how far up it starts, -1 = not placed yet
struct Merge { std::int64_t sum = 0; double start = 0; float wx = 0, wy = 0; };
struct Total { std::uint32_t unit = 0; std::int64_t sum = 0; double lastHit = -100, pulse = -100; bool dead = false; float ax = -1, ay = -1;
	double flash = -100, crit = -100; float wx = 0, wy = 0; bool real = false; double born = 0; double crush = -100; };   // real: at least one hit above the small limit

std::mutex                                 Lock;
std::unordered_map<std::uint32_t, Merge>   Merges;   // small hits per monster, flushed every 1.0 s
std::unordered_map<std::uint32_t, Total>   Tots;     // one running total per monster
Total                                      TestTot;  // "skfloat test"
std::deque<Pop>                            Pops;
std::deque<std::pair<double, std::int64_t>> DpsWindow;
std::uint64_t                              Hits = 0, CritHits = 0, Deaths = 0;

// ---- Diablo III best-hit highlight ---------------------------------------------------------------------------------------
double BigRecord = 0, BigRecordAt = 0, BigLastDamage = -100;
int    BigCalib = 0;
std::uint64_t BigCount = 0;
// what a hit is worth right now: the best one lately (6 % less every second), so the small limit fits your damage on a boss too
double Usual = 0, UsualAt = 0;
auto TinyFor(std::int64_t v, double now) -> bool {
	Usual *= std::pow(0.94, now - UsualAt);
	UsualAt = now;
	const bool tiny = static_cast<double>(v) < Usual * Cfg.smallHit / 100.0;
	Usual = (std::max)(Usual, static_cast<double>(v));
	return tiny;
}
auto IsBigHit(std::int64_t v, bool tiny, double now) -> bool {
	if (now - BigLastDamage > 10.0) { BigRecord = 0; BigCalib = 0; }
	BigLastDamage = now;
	BigRecord *= std::pow(0.97, now - BigRecordAt);
	BigRecordAt = now;
	if (tiny) return false;
	if (static_cast<double>(v) <= BigRecord) { ++BigCalib; return false; }
	BigRecord = static_cast<double>(v);
	if (BigCalib++ < 10) return false;
	++BigCount;
	return true;
}

void AddPop(int kind, std::int64_t v, bool big = false, std::uint32_t unit = 0, float wx = 0, float wy = 0, bool crit = false, bool crush = false) {
	if (v <= 0) return;
	if (kind == KHit && !Cfg.perHit && unit != TestUnit) return;
	const float spread = static_cast<float>(std::rand() % 161 - 80);   // -80 .. +80 layout units
	const float side = static_cast<float>(std::rand() % 201 - 100) / 100.0f;
	Pops.push_back({kind, v, Secs(), CurX.load(), CurY.load(), big, unit, wx, wy, crit, spread, side, -1, crush});
	if (Pops.size() > 160) Pops.pop_front();
}

// A hit on any monster (float_native.cpp, game thread, its lock already released).
void OnHit(const SkF2Hit& h) noexcept {
	if (h.value <= 0) return;
	std::lock_guard<std::mutex> g(Lock);
	++Hits;
	if (h.crit) ++CritHits;
	const double now = Secs();
	Total& t = Tots[h.id];
	if (t.unit != h.id || t.dead || now - t.lastHit > Cfg.totalFade + 0.4) {
		t = Total {};
		t.unit = h.id; t.lastHit = t.pulse = t.born = now; t.wx = h.worldX; t.wy = h.worldY;
	}
	const bool tiny = !h.crush && TinyFor(h.value, now);
	const bool big = !h.crush && IsBigHit(h.value, tiny, now);   // a Crushing Blow is a share of the life, not a hit to beat
	const bool small = tiny && !big && !h.crit && h.maxLife > 0 && static_cast<double>(h.value) < static_cast<double>(h.maxLife) * Cfg.smallPct / 100.0;
	t.sum += h.value;
	if (!small || !Cfg.hideSmall) { t.lastHit = now; t.pulse = now; }   // hidden small hits don't keep a total alive
	if (!small) t.real = true;
	t.wx = h.worldX; t.wy = h.worldY;
	if (h.kill) t.dead = true;
	if (big) t.flash = now;
	if (h.crit && (!small || !Cfg.hideSmall)) t.crit = now;
	if (h.crush && (!small || !Cfg.hideSmall)) t.crush = now;
	DpsWindow.push_back({now, h.value});
	if (Tots.size() > 200)
		for (auto it = Tots.begin(); it != Tots.end();) it = now - it->second.lastHit > 3.0 ? Tots.erase(it) : std::next(it);
	if (small && Cfg.hideSmall) return;
	if (Cfg.merge && Cfg.perHit && small) {
		Merge& m = Merges[h.id];
		if (m.sum == 0) m.start = now;
		m.sum += h.value; m.wx = h.worldX; m.wy = h.worldY;
		return;
	}
	AddPop(KHit, h.value, big, h.id, h.worldX, h.worldY, h.crit, h.crush);
}

void FlushMerges(double now) {   // under Lock; merged small hits never show as crits
	for (auto it = Merges.begin(); it != Merges.end();) {
		if (it->second.sum > 0 && now - it->second.start >= 1.0) {
			AddPop(KHit, it->second.sum, false, it->first, it->second.wx, it->second.wy, false);
			it = Merges.erase(it);
		} else ++it;
	}
}

void __cdecl OnGameplay(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent* e, void*) noexcept {
	if (e == nullptr) return;
	F2SetPlayer(e->playerId, e->kind != D2RL::Lifecycle::GameplayEventKind::GameLeft);
	std::lock_guard<std::mutex> g(Lock);
	Tots.clear();
	Pops.clear();
	Merges.clear();
}

void __cdecl OnDeath(const D2RL::PluginContext*, const D2RL::Lifecycle::MonsterDeathEvent* e, void*) noexcept {
	if (e == nullptr) return;
	F2OnDeath(e->monster.id);   // the killing blow, when the monster vanished between two samples
	std::lock_guard<std::mutex> g(Lock);
	++Deaths;
	auto it = Tots.find(e->monster.id);
	if (it != Tots.end() && !it->second.dead) { it->second.dead = true; it->second.lastHit = Secs(); }
}

// one of the game's own fonts (setting "font"); Invalid = the loader's plain font
D2RL::Overlay::FontHandle NumberFont = D2RL::Overlay::InvalidFontHandle;
int    NumberFontIs = 0;   // which of Fonts it is
double FontTry = -100;
void PickFont(const D2RL::PluginContext* context) {
	if (NumberFontIs == Cfg.font) return;
	const double now = Secs();
	if (now - FontTry < 5) return;
	FontTry = now;
	if (NumberFont != D2RL::Overlay::InvalidFontHandle) (void)Overlay->releaseFont(context, NumberFont);
	NumberFont = D2RL::Overlay::InvalidFontHandle;
	NumberFontIs = 0;
	if (Fonts[Cfg.font].file == nullptr || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceMeasureStyledTextFieldEnd)) return;
	const D2RL::Overlay::FontDescription f {D2RL::Overlay::FontDescriptionSize, D2RL::Overlay::FontFlags::None, D2RL::Overlay::FontSource::ResourceFile, 0, Fonts[Cfg.font].file};
	const auto result = Overlay->createFont(context, &f, &NumberFont);
	if (result == D2RL::Overlay::Result::Success) NumberFontIs = Cfg.font;
	else { NumberFont = D2RL::Overlay::InvalidFontHandle; context->LogInfo(("Floating Numbers: font " + std::string(Fonts[Cfg.font].file) + " not loaded (result " + std::to_string(static_cast<unsigned>(result)) + ").").c_str()); }
}
auto NumberStyle(float size) -> D2RL::Overlay::TextStyle {
	D2RL::Overlay::TextStyle t {};
	t.structSize = D2RL::Overlay::TextStyleSize;
	t.size = size;
	t.alignment = D2RL::Overlay::TextAlignment::Left;
	t.color = SkDraw::Rgba(255, 255, 255);   // measuring counts only what can be seen
	return t;
}
// The loader measures styled text only on the UI thread, so every character is measured once there (at size 100) and the drawing adds them up.
struct Widths { D2RL::Overlay::FontHandle font = D2RL::Overlay::InvalidFontHandle; float wide[128] {}; float top = 0, bottom = 0; bool ok = false; } Glyphs;   // under Lock
void MeasureGlyphs(const D2RL::PluginContext* context) {   // UI thread, under Lock
	if (NumberFont == D2RL::Overlay::InvalidFontHandle || Glyphs.font == NumberFont) return;
	Glyphs = {};
	Glyphs.font = NumberFont;
	const auto style = NumberStyle(100);
	const auto bounds = [&](const char* text, D2RL::Overlay::Rect& b) {
		return Overlay->measureStyledText(context, NumberFont, text, static_cast<std::uint32_t>(std::strlen(text)), &style, &b) == D2RL::Overlay::Result::Success;
	};
	D2RL::Overlay::Rect zero {};
	Glyphs.ok = bounds("0", zero) && zero.bottom > zero.top;
	for (const char* c = "0123456789+-,.KMB"; *c != 0 && Glyphs.ok; ++c) {
		const char two[3] {*c, '0', 0};
		D2RL::Overlay::Rect b {};
		Glyphs.ok = bounds(two, b);
		Glyphs.wide[static_cast<int>(*c)] = b.right - zero.right;   // the step to the next character
	}
	Glyphs.top = zero.top;
	Glyphs.bottom = zero.bottom;
	char line[160];
	std::snprintf(line, sizeof(line), "Floating Numbers: font %s, digit 0 at size 100: %.1f - %.1f high, step %.1f%s", Fonts[NumberFontIs].key, zero.top, zero.bottom, Glyphs.wide[48], Glyphs.ok ? "." : " - not usable, plain font instead.");
	context->LogInfo(line);
}
auto NumberBounds(const char* text, float size, D2RL::Overlay::Rect& b) -> bool {   // false = plain font (none chosen, or not measured yet)
	if (NumberFont == D2RL::Overlay::InvalidFontHandle || Glyphs.font != NumberFont || !Glyphs.ok) return false;
	float w = 0;
	for (const char* c = text; *c != 0; ++c) w += Glyphs.wide[static_cast<unsigned char>(*c) & 127];
	b = {0, Glyphs.top * size / 100, w * size / 100, Glyphs.bottom * size / 100};
	return w > 0;
}
auto MeasureNumber(const SkDraw::Canvas& k, const char* text, float size, float& w, float& h) -> bool {
	D2RL::Overlay::Rect b {};
	if (!NumberBounds(text, size, b)) return SkDraw::Measure(k, text, size, w, h);
	w = b.right - b.left; h = b.bottom - b.top;
	return true;
}

// ---- player life + open windows (UI thread, every 50 ms) -------------------------------------------------------------------
struct PlayerState { bool valid = false; std::int32_t life = 0, maxLife = 0; };
PlayerState Prev;
std::int64_t LifeAcc = 0;
double       AccStart = 0, LastPoll = 0;
std::atomic_bool PollQueued {false}, CoverUp {false};

void __cdecl PollUi(const D2RL::PluginContext* context, void*) noexcept {
	PollQueued.store(false);
	bool covered = false;   // pause menu / settings / loading screen: no numbers at all
	for (const char* cover : {"PauseLayout", "PauseLayoutGarden", "SettingsPanel", "LoadScreenPanel"}) {
		WH h = None;
		if (widgets->findPanel(context, cover, &h) == D2RL::Widgets::Result::Success && Visible(context, h)) covered = true;
	}
	CoverUp.store(covered);
	Covers c = ReadCovers(context);
	PlayerState p;
	p.valid = ReadPlayerStat(6, p.life) && ReadPlayerStat(7, p.maxLife);
	std::lock_guard<std::mutex> g(Lock);
	OpenWindows = std::move(c);
	MeasureGlyphs(context);
	if (!p.valid) { Prev = {}; return; }
	p.life >>= 8; p.maxLife >>= 8;
	const double now = Secs();
	if (Prev.valid && p.maxLife == Prev.maxLife) {
		const std::int32_t dl = p.life - Prev.life;
		if (dl < 0) AddPop(KTaken, -dl);
		if (dl > 0) LifeAcc += dl;
	}
	if (now - AccStart >= 1.0) {   // regen / potion ticks: one number per second
		if (LifeAcc > 0) AddPop(KLife, LifeAcc);
		LifeAcc = 0;
		AccStart = now;
	}
	Prev = p;
}

// ---- drawing --------------------------------------------------------------------------------------------------------------
auto Fmt(std::int64_t v, const char* prefix) -> std::string {
	char raw[32];
	const std::int64_t av = v < 0 ? -v : v;
	if (Cfg.shortNums && av >= 10000) {
		const double d = static_cast<double>(av);
		if (av >= 1000000000) std::snprintf(raw, sizeof(raw), "%.1fB", d / 1e9);
		else if (av >= 1000000) std::snprintf(raw, sizeof(raw), "%.1fM", d / 1e6);
		else std::snprintf(raw, sizeof(raw), "%.1fK", d / 1e3);
		return std::string(prefix) + raw;
	}
	std::snprintf(raw, sizeof(raw), "%lld", static_cast<long long>(av));
	std::string digits(raw), out;
	for (std::size_t i = 0; i < digits.size(); ++i) {
		if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
		out += digits[i];
	}
	return std::string(prefix) + out;
}

// Soft dark halo (two rings of faint black copies), black outline (8 copies), bold = the colour drawn twice 1 px apart.
void Number(const SkDraw::Canvas& k, float cx, float cy, const std::string& text, float size, std::uint32_t rgb, float a, float u) {
	if (a <= 0.01f) return;
	if (D2RL::Overlay::Rect b {}; NumberBounds(text.c_str(), size, b)) {
		const D2RL::Overlay::Point at {cx - (b.left + b.right) / 2, cy - (b.top + b.bottom) / 2};
		const float px = (std::max)(1.0f, 3.0f * u);
		auto t = NumberStyle(size);
		const auto draw = [&](D2RL::Overlay::Color c, float edge, float edgeAlpha) {
			t.color = c; t.outlineWidth = edge; t.outlineColor = SkDraw::Rgba(0, 0, 0, edgeAlpha);
			(void)k.ov->drawStyledText(k.ctx, k.c, NumberFont, text.c_str(), static_cast<std::uint32_t>(text.size()), &at, &t);
		};
		draw(SkDraw::Rgba(0, 0, 0, a * 0.25f), 3.0f * px, a * 0.25f);   // the soft dark halo
		draw(SkDraw::Rgb(rgb, a), 1.3f * px, a);
		return;
	}
	float w = 0, h = 0;
	if (!SkDraw::Measure(k, text.c_str(), size, w, h)) { w = size * 0.55f * static_cast<float>(text.size()); h = size; }
	const float x = cx - w / 2, y = cy - h / 2;
	const float px = (std::max)(1.0f, 3.0f * u);   // 2 px at 2560x1440
	for (float r : {3.5f * px, 2.25f * px})
		for (int i = 0; i < 12; ++i) {
			const float t = static_cast<float>(i) / 12.0f * 6.2832f;
			SkDraw::Text(k, x + std::cos(t) * r, y + std::sin(t) * r, text.c_str(), size, SkDraw::Rgba(0, 0, 0, a * 0.10f));
		}
	for (int dx = -1; dx <= 1; ++dx)
		for (int dy = -1; dy <= 1; ++dy)
			if (dx != 0 || dy != 0) SkDraw::Text(k, x + dx * px, y + dy * px, text.c_str(), size, SkDraw::Rgba(0, 0, 0, a));
	SkDraw::Text(k, x + px * 0.5f, y, text.c_str(), size, SkDraw::Rgba(0, 0, 0, a));
	const auto col = SkDraw::Rgb(rgb, a);
	SkDraw::Text(k, x, y, text.c_str(), size, col);
	SkDraw::Text(k, x + (std::max)(1.0f, px * 0.5f), y, text.c_str(), size, col);
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept {
	if (frame == nullptr) return;
	if (Cfg.gen != SkorbisCfgGeneration()) ReadSettings();
	if (!Cfg.enabled) return;
	ReadCursor(frame->screenWidth, frame->screenHeight);
	const double now = Secs();
	if (now - LastPoll > 0.05 && !PollQueued.exchange(true)) {
		LastPoll = now;
		if (threads->runOnUiThread(context, PollUi, nullptr) != D2RL::Threads::Result::Success) PollQueued.store(false);
	}
	F2Pump();
	if (CoverUp.load()) return;
	struct ClipGuard { void* t; ~ClipGuard() { F2EndFrame(t); } } clip {F2BeginFrame(frame->screenWidth, frame->screenHeight)};
	const SkDraw::Canvas k {context, Overlay, frame->canvas};
	const float W = frame->screenWidth, Hh = frame->screenHeight;
	const float uu = Hh / 2160.0f;   // layout unit -> pixels
	const float size = NumberU * uu * Cfg.scale;
	std::lock_guard<std::mutex> g(Lock);
	PickFont(context);
	auto covered = [&](float x, float y) {
		if ((OpenWindows.leftHalf && x < W / 2) || (OpenWindows.rightHalf && x >= W / 2)) return true;
		for (const auto& r : OpenWindows.rects)
			if (x >= r.x && x <= r.x + r.width && y >= r.y && y <= r.y + r.height) return true;
		return false;
	};
	// screen point above a monster (its latest tracked position, else where it was hit); head height ~130 units
	auto above = [&](std::uint32_t unit, float wx, float wy, float& x, float& y) -> bool {
		float px = wx, py = wy;
		if (unit != 0) (void)F2Position(unit, px, py);
		if (!F2Project(px, py, x, y)) return false;
		y -= 130.0f * uu;
		return x > -100 && y > -100 && x < W + 100 && y < Hh + 100;
	};
	// a number whose box would overlap one already drawn this frame moves up one line (up to 6); false = inside a window
	struct Box { float x0, y0, x1, y1; };
	std::vector<Box> drawn;
	auto place = [&](float x, float& y, const std::string& text, float sz) -> bool {
		if (covered(x, y)) return false;
		float w = 0, h = 0;
		if (!MeasureNumber(k, text.c_str(), sz, w, h)) { w = sz * 0.55f * static_cast<float>(text.size()); h = sz; }
		const float padX = 6.0f * uu, line = h * 0.95f;
		for (int tries = 0; tries < 7; ++tries) {
			const Box b {x - w / 2 - padX, y - h / 2, x + w / 2 + padX, y + h / 2};
			bool hit = false;
			for (const auto& d : drawn)
				if (b.x0 < d.x1 && d.x0 < b.x1 && b.y0 < d.y1 && d.y0 < b.y1) { hit = true; break; }
			if (!hit || tries == 6) { drawn.push_back(b); return !covered(x, y); }
			y -= line;
		}
		return true;
	};
	auto drawTotal = [&](const Total& t, float x, float y) {
		const double since = now - t.lastHit;
		const float fade = since < Cfg.totalFade ? 1.0f : static_cast<float>(1.0 - (since - Cfg.totalFade) / 0.35);
		if (fade <= 0) return;
		const bool flash = now - t.flash < 0.4;   // a new best hit: bigger + orange for 0.4 s
		const bool crush = !flash && now - t.crush < 0.4 && t.crush >= t.crit - 0.02;   // a Crushing Blow: gold for 0.4 s, also with a crit in the same hit
		const bool crit = !flash && !crush && now - t.crit < 0.4;   // a crit: yellow for 0.4 s
		const float pulse = (std::max)(1.0f + 0.15f * static_cast<float>(std::exp(-(now - t.pulse) / 0.12)),
			1.0f + 0.70f * static_cast<float>(std::exp(-(now - (std::max)({t.flash, t.crit, t.crush})) / 0.12)));   // both start with a big jump
		const std::string txt = Fmt(t.sum, "");   // no sign on damage: + and - are for what happens to you
		if (!place(x, y, txt, size * 1.3f)) return;   // always the same box size, so nothing hops; a big jump may cover a neighbour for a moment
		Number(k, x, y, txt, size * pulse * (flash ? 1.15f : 1.0f), Cfg.rgb[flash ? CBig : crush ? CCrush : crit ? CCrit : CHit], fade, uu);
	};
	if (!Cfg.perHit) {
		// oldest total first: an older total keeps its place and the newcomer moves
		std::vector<std::pair<double, std::uint32_t>> order;
		order.reserve(Tots.size());
		for (const auto& [id, t] : Tots) order.push_back({t.born, id});
		std::sort(order.begin(), order.end());
		for (const auto& [bornAt, id] : order) {
			const Total& t = Tots[id];
			if (t.sum <= 0 || (Cfg.hideSmall && !t.real)) continue;
			float x = 0, y = 0;
			if (above(t.dead ? 0 : id, t.wx, t.wy, x, y)) drawTotal(t, x, y);
		}
	}
	if (TestTot.sum > 0 && TestTot.ax >= 0)
		drawTotal(TestTot, std::clamp(TestTot.ax, 140.0f * uu, W - 140.0f * uu), (std::max)(TestTot.ay - 90.0f * uu, 70.0f * uu));
	FlushMerges(now);
	// single numbers
	static SkOwn::Side own;   // this thread only
	float ownX = 0, ownY = 0;
	const bool  ownSeen = F2Player(ownX, ownY) && F2Project(ownX, ownY, ownX, ownY);
	const float plX = W / 2 + own.Follow(ownSeen, ownX, W, uu, now), plY = Hh * Cfg.playerY;   // beside the character, also when a window moves him aside
	int laneTaken = 0, laneGain = 0;
	// one number per hit: where it is (without its line) t s after it started; false = not on the screen
	auto hitAt = [&](const Pop& p, double t, float& x, float& y) -> bool {
		if (p.unit == TestUnit) { x = p.ax; y = p.ay - 90.0f * uu; }
		else if (!above(p.unit, p.wx, p.wy, x, y)) return false;
		const float s = static_cast<float>(t) / Cfg.duration * 0.65f;   // the path is the same for every hit time
		x += (p.spread * 0.6f + p.side * 150.0f * s) * uu;
		y -= (280.0f * s - 625.0f * s * s) * uu;   // up about 30 units, then it falls
		return true;
	};
	auto hitSize = [&](const Pop& p) { return size * (p.big || p.crit || p.crush ? 1.4f : 1.0f); };
	auto hitBox = [&](const Pop& p, float x, float y) -> Box {
		const std::string text = Fmt(p.value, "");
		const float sz = hitSize(p);
		float w = 0, h = 0;
		if (!MeasureNumber(k, text.c_str(), sz, w, h)) { w = sz * 0.55f * static_cast<float>(text.size()); h = sz; }
		return {x - w / 2 - 6.0f * uu, y - h / 2, x + w / 2 + 6.0f * uu, y + h / 2};
	};
	auto lineOf = [&](const Pop& p) { return static_cast<float>((std::max)(p.line, 0)) * size * 0.95f; };
	std::vector<Box> live;   // the numbers that are on the screen, only read when a new one looks for its line
	if (std::any_of(Pops.begin(), Pops.end(), [](const Pop& p) { return p.kind == KHit && p.line < 0; }))
		for (const auto& p : Pops) {
			float x = 0, y = 0;
			if (p.kind == KHit && p.line >= 0 && now - p.born < Cfg.duration * 0.8 && hitAt(p, now - p.born, x, y)) live.push_back(hitBox(p, x, y - lineOf(p)));
		}
	for (auto it = Pops.begin(); it != Pops.end();) {
		const float t = static_cast<float>((now - it->born) / (it->kind == KHit ? Cfg.duration : 0.85f));
		if (t >= 1.0f) { it = Pops.erase(it); continue; }
		if (it->kind == KHit) {   // Diablo III motion
			const double since = now - it->born;
			float x = 0, y = 0;
			if (!hitAt(*it, since, x, y)) { ++it; continue; }
			if (it->line < 0) {   // new: the first free line, up to 6 up
				for (it->line = 0; it->line < 6; ++it->line) {
					const Box b = hitBox(*it, x, y - lineOf(*it));
					if (std::none_of(live.begin(), live.end(), [&](const Box& d) { return b.x0 < d.x1 && d.x0 < b.x1 && b.y0 < d.y1 && d.y0 < b.y1; })) break;
				}
				live.push_back(hitBox(*it, x, y - lineOf(*it)));
			}
			y -= lineOf(*it);
			const float s = static_cast<float>(since);
			const float jump = s < 0.11f ? 2.0f - 1.1f * (s / 0.11f) : (s < 0.20f ? 0.9f + 0.1f * ((s - 0.11f) / 0.09f) : 1.0f);   // a bit too small, then right
			const float alpha = t < 0.385f ? 1.0f : 1.0f - (t - 0.385f) / 0.615f;
			if (!covered(x, y)) Number(k, x, y, Fmt(it->value, ""), hitSize(*it) * jump, Cfg.rgb[it->big ? CBig : it->crush ? CCrush : it->crit ? CCrit : CHit], alpha, uu);
			++it;
			continue;
		}
		const float a = t < 0.7f ? 1.0f : 1.0f - (t - 0.7f) / 0.3f;
		float x = 0, y = 0;
		std::string text;
		if (it->kind == KTaken) { x = plX - 80.0f * uu; y = plY - 90.0f * t * uu - (laneTaken++ % 3) * size * 0.9f; text = Fmt(it->value, "-"); }
		else { x = plX + 80.0f * uu; y = plY - 90.0f * t * uu - (laneGain++ % 3) * size * 0.9f; text = Fmt(it->value, "+"); }
		if (!covered(x, y)) Number(k, x, y, text, size, Cfg.rgb[it->kind], a, uu);
		++it;
	}
	// DPS counter (rolling 5 s)
	while (!DpsWindow.empty() && now - DpsWindow.front().first > 5.0) DpsWindow.pop_front();
	if (Cfg.dps && Prev.valid) {   // only in a game, not over the main menu
		std::int64_t sum = 0;
		for (const auto& d : DpsWindow) sum += d.second;
		SkDraw::ShadowText(k, Cfg.dpsX, Cfg.dpsY, Fmt(sum / 5, "DPS ").c_str(), 34.0f * uu * Cfg.scale, SkDraw::Rgb(Cfg.rgb[CDps]), (std::max)(1.0f, 1.5f * uu));
	}
}

void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	char line[360];
	{
		std::lock_guard<std::mutex> g(Lock);
		std::snprintf(line, sizeof(line), "skfloat %s: %s, %s, dps %s; hits %llu (crits %llu), deaths %llu, totals %zu; player life %d/%d; best hits %llu (record %.0f)",
			SKORBIS_BUNDLE_VERSION, Cfg.enabled ? "on" : "off", Cfg.perHit ? "one number per hit" : "running total", Cfg.dps ? "on" : "off",
			static_cast<unsigned long long>(Hits), static_cast<unsigned long long>(CritHits), static_cast<unsigned long long>(Deaths), Tots.size(),
			Prev.life, Prev.maxLife, static_cast<unsigned long long>(BigCount), BigRecord);
	}
	const std::string native = "skfloat " + F2StatusLine();
	for (const char* l : {static_cast<const char*>(line), native.c_str()}) { context->WriteConsoleMessage(l); context->LogInfo(l); }
}

auto SkfloatCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	SkorbisCfgReload();
	ReadSettings();
	const std::string arg = command->args != nullptr ? std::string(command->args, command->argsLength) : "";
	if (arg.rfind("test", 0) == 0) {   // sample numbers at the cursor: a 3-hit total (or 3 numbers) + numbers on you
		std::lock_guard<std::mutex> g(Lock);
		const double now = Secs();
		TestTot = Total {};
		TestTot.unit = TestUnit; TestTot.pulse = TestTot.born = now; TestTot.ax = CurX.load(); TestTot.ay = CurY.load(); TestTot.real = true;
		for (std::int64_t v : {420, 828, 1650, 1200}) {   // white, yellow (crit), gold (Crushing Blow), orange (best hit)
			TestTot.sum += v;
			if (Cfg.perHit) AddPop(KHit, v, v == 1200, TestUnit, 0, 0, v == 828, v == 1650);
			DpsWindow.push_back({now, v});
		}
		if (Cfg.perHit) TestTot.sum = 0;
		TestTot.lastHit = now + 2.0;   // keep the sample up for ~2.5 s
		AddPop(KTaken, 137); AddPop(KLife, 58);
	}
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

}  // namespace

auto FloatingNumbersInit(const D2RL::PluginContext* context) noexcept -> bool {
	SkModel::RegisterSection({
		.name = "Floating Numbers",
		.desc = "Damage numbers over monsters, on you, DPS",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.note = Note,
	});
	Ctx = context;
	ReadSettings();
	if (!F2NativeInit(context)) {
		OffNote = "Off: this game version is not supported (see the log)";
		context->LogInfo("Floating Numbers: OFF - the native witnesses do not match this game. Other modules are not affected.");
		return false;
	}
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		OffNote = "Off: no overlay service";
		context->LogInfo("Floating Numbers: no overlay service - off.");
		return false;
	}
	const D2RL::Overlay::CallbackRegistration reg {
		.structSize = D2RL::Overlay::CallbackRegistrationSize,
		.flags      = 0,
		.phase      = D2RL::Overlay::Phase::AfterGameUi,
		.priority   = 20,
		.callback   = OnFrame,
		.userData   = nullptr,
	};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		OffNote = "Off: overlay callback refused";
		context->LogInfo("Floating Numbers: overlay callback refused - off.");
		return false;
	}
	F2SetSink(OnHit);
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success && lifecycle != nullptr) {
		D2RL::Lifecycle::ListenerHandle handle {};
		const D2RL::Lifecycle::MonsterDeathListener death {.structSize = D2RL::Lifecycle::MonsterDeathListenerSize, .flags = 0, .callback = OnDeath, .userData = nullptr};
		(void)lifecycle->registerMonsterDeathListener(context, &death, &handle);
		for (auto kind : {D2RL::Lifecycle::GameplayEventKind::GameJoined, D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady,
			D2RL::Lifecycle::GameplayEventKind::GameLeft}) {
			const D2RL::Lifecycle::GameplayEventListener l {.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .flags = 0, .kind = kind,
				.reserved = 0, .callback = OnGameplay, .userData = nullptr};
			(void)lifecycle->registerGameplayEventListener(context, &l, &handle);
		}
	}
	if (!context->RegisterConsoleCommand("skfloat", SkfloatCommand, "Skorbis: floating numbers state; 'skfloat test' shows sample numbers; re-reads the toml."))
		context->LogInfo("Console command skfloat could not be registered.");
	char line[160];
	std::snprintf(line, sizeof(line), "Floating Numbers %s (%s, dps %s).", Cfg.enabled ? "on" : "registered, off",
		Cfg.perHit ? "one number per hit" : "running total", Cfg.dps ? "on" : "off");
	context->LogInfo(line);
	return true;
}

void FloatingNumbersUnload() noexcept {
	F2SetSink(nullptr);
	F2SetPlayer(0, false);
	if (Overlay != nullptr && Ctx != nullptr && NumberFont != D2RL::Overlay::InvalidFontHandle) (void)Overlay->releaseFont(Ctx, NumberFont);
	NumberFont = D2RL::Overlay::InvalidFontHandle;
	NumberFontIs = 0;
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
