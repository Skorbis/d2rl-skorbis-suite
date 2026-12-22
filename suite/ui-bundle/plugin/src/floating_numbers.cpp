// Skorbis UI Bundle - module "Floating Numbers" ([floating_numbers], console "skfloat").
//
// Look: bold numbers (drawn twice, 1 px apart) with a black outline and a soft dark halo, 36 px at 2560x1440 (54 layout units).
//   - Damage you + your merc / summons deal, above EVERY monster you hit, following it (hits + positions: float_native.cpp,
//     based on PyreFly's Floating Damage with his permission). White; a new best hit turns crafted orange (Diablo III rule: a hit
//     of at least 1 % of the monster's max life is a candidate, it is "best" when it beats the record; the record shrinks 3 % per
//     second, the first 10 candidates only calibrate, 10 s without damage resets). Crits / deadly strikes: unique gold, 1.15x.
//     simple_style "total" = one running total per monster that counts up and fades total_fade s after the last hit or the kill;
//     "hits" = one number per hit with the Diablo III motion (pop 1.35x, shrink, rise, small random sideways spread).
//   - Small hits (under small_pct % of the monster's max life: thorns, auras, Chilling Armor): hide_small = no number of their own
//     (they still count in the total and DPS); merge_small (hits mode) = one merged number per monster per second.
//   - On you: damage taken (red), life gained (green, one number per second), rising beside the player.
//   - DPS counter (rolling 5 s), off by default.
// Numbers inside an open window are skipped; a number whose box would overlap one already drawn this frame moves up a line.
// The module switches itself off when the native witnesses do not match the game (log + Extensions note say why).

#include "bundle.h"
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
const std::uint32_t KindRgb[3] = {0xEBEBEB, 0xDC2828, 0x3CC846};   // white, red, green
constexpr std::uint32_t BigRgb  = 0xFFA800;                         // crafted orange = a new best hit
constexpr std::uint32_t CritRgb = 0xC7B377;                         // unique gold = critical / deadly strike
constexpr float NumberU = 54.0f;                                    // layout units (36 px at 2560x1440)
constexpr std::uint32_t TestUnit = 0xFFFFFFF0U;                     // "skfloat test" total at the cursor

struct Settings {
	bool  enabled = true, perHit = false, dps = false, merge = true, shortNums = false, hideSmall = true;
	float smallPct = 1.0f, scale = 1.0f, duration = 0.85f, totalFade = 0.5f, dpsX = 30.0f, dpsY = 175.0f, playerY = 0.40f;
	std::uint32_t gen = 0;
} Cfg;

void ReadSettings() {
	Settings s;
	s.enabled   = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	s.perHit    = SkorbisCfg(Sect, "simple_style", "total") == "hits";
	s.scale     = SkorbisCfgFloat(Sect, "scale", 1.0f);
	s.merge     = SkorbisCfgBool(Sect, "merge_small", true);
	s.hideSmall = SkorbisCfgBool(Sect, "hide_small", true);
	s.smallPct  = std::clamp(SkorbisCfgFloat(Sect, "small_pct", 1.0f), 1.0f, 10.0f);
	s.shortNums = SkorbisCfgBool(Sect, "short_numbers", false);
	s.duration  = SkorbisCfgFloat(Sect, "duration", 0.85f);
	s.totalFade = SkorbisCfgFloat(Sect, "total_fade", 0.5f);
	s.dps       = SkorbisCfgBool(Sect, "dps", false);
	s.dpsX      = SkorbisCfgFloat(Sect, "dps_x", 30.0f);
	s.dpsY      = SkorbisCfgFloat(Sect, "dps_y", 175.0f);
	s.playerY   = SkorbisCfgFloat(Sect, "player_y", 0.40f);
	if (!(s.smallPct >= 1.0f)) s.smallPct = 1.0f;
	if (s.scale < 0.3f) s.scale = 1.0f;
	if (s.duration < 0.2f) s.duration = 0.85f;
	s.gen = SkorbisCfgGeneration();
	Cfg = s;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	const char* s = Sect;
	return {
		H("Look"),
		[&] { Item i = E("Style", s, "simple_style", "total", {{"total", "Running total"}, {"hits", "One number per hit"}}); i.indent = true; return i; }(),
		N("Size", s, "scale", "1.0", 0.5f, 2.0f, 0.05f, U::Percent, true),
		N("Hit time", s, "duration", "0.85", 0.3f, 3.0f, 0.05f, U::Seconds, true),
		N("Total time", s, "total_fade", "0.5", 0.1f, 3.0f, 0.05f, U::Seconds, true),
		B("Short numbers (12.4K / 1.2M)", s, "short_numbers", "false", true),
		H("Small hits"),
		N("Limit % of life", s, "small_pct", "1", 1, 10, 1, U::Int, true),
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
	"WaypointsPanelOriginal", "PartyPanel", "TradeLayout", "HireMenuPanel", "ImbueItemsPanel", "ScrollOfInifuss"};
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
		CoverRetry = 30;   // ~1.5 s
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
	bool crit = false; float spread = 0; };
struct Merge { std::int64_t sum = 0; double start = 0; float wx = 0, wy = 0; };
struct Total { std::uint32_t unit = 0; std::int64_t sum = 0; double lastHit = -100, pulse = -100; bool dead = false; float ax = -1, ay = -1;
	double flash = -100; float wx = 0, wy = 0; bool real = false; double born = 0; };   // real: at least one hit above the small limit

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
auto IsBigHit(std::int64_t v, std::int64_t maxLife, double now) -> bool {
	if (now - BigLastDamage > 10.0) { BigRecord = 0; BigCalib = 0; }
	BigLastDamage = now;
	BigRecord *= std::pow(0.97, now - BigRecordAt);
	BigRecordAt = now;
	if (maxLife > 0 && static_cast<double>(v) < static_cast<double>(maxLife) * 0.01) return false;
	if (static_cast<double>(v) <= BigRecord) { ++BigCalib; return false; }
	BigRecord = static_cast<double>(v);
	if (BigCalib++ < 10) return false;
	++BigCount;
	return true;
}

void AddPop(int kind, std::int64_t v, bool big = false, std::uint32_t unit = 0, float wx = 0, float wy = 0, bool crit = false) {
	if (v <= 0) return;
	if (kind == KHit && !Cfg.perHit && unit != TestUnit) return;
	const float spread = static_cast<float>(std::rand() % 161 - 80);   // -80 .. +80 layout units
	Pops.push_back({kind, v, Secs(), CurX.load(), CurY.load(), big, unit, wx, wy, crit, spread});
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
	const bool big = IsBigHit(h.value, h.maxLife, now);
	const bool small = !big && h.maxLife > 0 && static_cast<double>(h.value) < static_cast<double>(h.maxLife) * Cfg.smallPct / 100.0;
	t.sum += h.value;
	if (!small || !Cfg.hideSmall) { t.lastHit = now; t.pulse = now; }   // hidden small hits don't keep a total alive
	if (!small) t.real = true;
	t.wx = h.worldX; t.wy = h.worldY;
	if (h.kill) t.dead = true;
	if (big) t.flash = now;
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
	AddPop(KHit, h.value, big, h.id, h.worldX, h.worldY, h.crit);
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
		if (!SkDraw::Measure(k, text.c_str(), sz, w, h)) { w = sz * 0.55f * static_cast<float>(text.size()); h = sz; }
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
		const float pulse = 1.0f + 0.15f * static_cast<float>(std::exp(-(now - t.pulse) / 0.12));
		const bool flash = now - t.flash < 0.4;   // a new best hit: bigger + orange for 0.4 s
		const std::string txt = Fmt(t.sum, "+");
		if (!place(x, y, txt, size * 1.3f)) return;   // box at the largest pulse size, so nothing jumps
		Number(k, x, y, txt, size * pulse * (flash ? 1.15f : 1.0f), flash ? BigRgb : KindRgb[KHit], fade, uu);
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
	const float plX = W / 2, plY = Hh * Cfg.playerY;
	int laneTaken = 0, laneGain = 0;
	for (auto it = Pops.begin(); it != Pops.end();) {
		const float t = static_cast<float>((now - it->born) / Cfg.duration);
		if (t >= 1.0f) { it = Pops.erase(it); continue; }
		const float a = t < 0.7f ? 1.0f : 1.0f - (t - 0.7f) / 0.3f;
		float x = 0, y = 0;
		if (it->kind == KHit) {   // Diablo III motion: pop, shrink, rise, random spread
			if (it->unit == TestUnit) { x = it->ax; y = it->ay - 90.0f * uu; }
			else if (!above(it->unit, it->wx, it->wy, x, y)) { ++it; continue; }
			x += it->spread * uu; y -= 160.0f * t * uu;
			const std::string text = Fmt(it->value, "+");
			const float pop = t < 0.12f ? 1.35f - 0.35f * (t / 0.12f) : 1.0f - 0.15f * (t - 0.12f) / 0.88f;
			const float mul = it->big ? 1.2f : (it->crit ? 1.15f : 1.0f);
			if (place(x, y, text, size * mul * 1.2f))
				Number(k, x, y, text, size * mul * pop, it->big ? BigRgb : (it->crit ? CritRgb : KindRgb[KHit]), a, uu);
			++it;
			continue;
		}
		std::string text;
		if (it->kind == KTaken) { x = plX - 80.0f * uu; y = plY - 90.0f * t * uu - (laneTaken++ % 3) * size * 0.9f; text = Fmt(it->value, "-"); }
		else { x = plX + 80.0f * uu; y = plY - 90.0f * t * uu - (laneGain++ % 3) * size * 0.9f; text = Fmt(it->value, "+"); }
		if (!covered(x, y)) Number(k, x, y, text, size, KindRgb[it->kind], a, uu);
		++it;
	}
	// DPS counter (rolling 5 s)
	while (!DpsWindow.empty() && now - DpsWindow.front().first > 5.0) DpsWindow.pop_front();
	if (Cfg.dps) {
		std::int64_t sum = 0;
		for (const auto& d : DpsWindow) sum += d.second;
		SkDraw::ShadowText(k, Cfg.dpsX, Cfg.dpsY, Fmt(sum / 5, "DPS ").c_str(), 34.0f * uu * Cfg.scale, SkDraw::Rgba(255, 255, 255), (std::max)(1.0f, 1.5f * uu));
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
		for (std::int64_t v : {420, 828, 1200}) {
			TestTot.sum += v;
			if (Cfg.perHit) AddPop(KHit, v, v == 1200, TestUnit);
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
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
