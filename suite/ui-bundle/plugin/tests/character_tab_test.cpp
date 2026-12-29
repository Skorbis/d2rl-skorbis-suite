// Offline test of the plugin side of the stat book in the controller's Character window (src/character_tab.inc): the real source against a small copy of
// the game. The copy does what was read or seen in the game: the focus goes to what lies under the pointer, the left stick has a place of its own that only
// comes to the pointer when the stick rests, an opened window takes the focus away for a moment, widgets keep their places over an opening.
// Build: cmake ... -DSKORBIS_TESTS=ON, target character_tab_test; run it, exit code 0 = all good.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#define SkorbisNowMs SkorbisRealMs
#include "../src/bundle.h"
#undef SkorbisNowMs
static std::uint64_t Clock = 100000;
static auto SkorbisNowMs() -> std::uint64_t { return Clock; }

static POINT Mouse {5, 5};
static bool  InFront = true;
static auto FakeFront() -> HWND { return InFront ? reinterpret_cast<HWND>(1) : nullptr; }
static auto FakeProcess(HWND, DWORD* p) -> DWORD { *p = GetCurrentProcessId(); return 1; }
static auto FakeClient(HWND, RECT* r) -> BOOL { *r = {0, 0, 2560, 1440}; return TRUE; }
static auto FakeSame(HWND, POINT*) -> BOOL { return TRUE; }
static auto FakeGet(POINT* p) -> BOOL { *p = Mouse; return TRUE; }
static int  Moves = 0;
static auto FakeSet(int x, int y) -> BOOL { Mouse = {x, y}; ++Moves; return TRUE; }
#define GetForegroundWindow FakeFront
#define GetWindowThreadProcessId FakeProcess
#define GetClientRect FakeClient
#define ClientToScreen FakeSame
#define ScreenToClient FakeSame
#define GetCursorPos FakeGet
#define SetCursorPos FakeSet
#include "../src/advanced_stats.cpp"

#include <functional>
#include <map>
#include <random>

static int Failed = 0, Checks = 0;
static std::string Doing;
#define CHECK(x) do { ++Checks; if (!(x)) { if (++Failed <= 25) std::printf("FAILED line %d: %s (%s)\n", __LINE__, #x, Doing.c_str()); } } while (0)

// ---- the rest of the bundle ------------------------------------------------------------------------------------------------------------------------
const D2RL::WidgetService*      widgets = nullptr;
const D2RL::ThreadService*      threads = nullptr;
const D2RL::SharedEventService* events  = nullptr;
static std::map<std::string, std::string> Settings;
static bool BundleOn = true, Listens = true;
auto SkorbisCfg(const char*, const char* key, const char* fallback) noexcept -> std::string { const auto it = Settings.find(key); return it != Settings.end() ? it->second : fallback; }
auto SkorbisCfgBool(const char*, const char* key, bool fallback) noexcept -> bool { const auto it = Settings.find(key); return it != Settings.end() ? it->second == "true" : fallback; }
auto SkorbisCfgSet(const char*, const char* key, const std::string& value, int) noexcept -> bool { Settings[key] = value; return true; }
auto SkorbisBundleOn() noexcept -> bool { return BundleOn; }
auto SkorbisStatTips(bool) noexcept -> bool { return false; }
auto NativePlayerUnit() noexcept -> void* { static int unit = 0; return &unit; }
auto NativeMercUnit(void*) noexcept -> void* { return nullptr; }
auto NativeItemUnit(std::uint32_t) noexcept -> void* { return nullptr; }
auto NativeStateEntries(std::int32_t, bool, std::int32_t&, std::uint32_t*, std::int32_t*, int) noexcept -> int { return 0; }
auto StatTipsBookTip(const std::string& title, const std::vector<StatBookTipPart>&, const std::string&) -> std::string { return title; }
auto StatTipsMercItems(int) -> std::vector<std::pair<std::string, int>> { return {}; }
auto SkInputAdd(SkInputHandler, SkTextWanted) noexcept -> bool { return true; }
void SkTextSync() noexcept {}
auto WikiPadListens() noexcept -> bool { return Listens; }

// ---- the game --------------------------------------------------------------------------------------------------------------------------------------------
using WR = D2RL::Widgets::Result;
struct Node { std::string path, name; int up = -1; CP::Rect r; bool vis = true, on = true, game = false; std::string text, tip; };
static std::vector<Node> Nodes;                                                          // handle = place + 1
static std::map<std::string, int> ByPath;
static std::multimap<std::string, int> ByName;
static std::vector<CP::Place> Home;
static constexpr float Scale = 0.6F, OriginX = 400, OriginY = 200;
static std::uint32_t Flags = D2RL::Panels::UiControllerInput;
static int Points = 0, Shift = 0;                                                        // Shift = the values change
static float OwnX = 0, OwnY = 0, PushX = 0, PushY = 0;                                    // the game's own place of the stick, its last push
static int   Focus = 0, OpenFor = 0, AdvOpened = 0, Drunk = 0, Spent = 0;
static bool  There = true;                                                               // the window's widgets exist
static bool  ForMouse = false;                                                           // the window is the one for the mouse: same name, mostly the same paths, nothing of ours

static auto Panel() -> int { return ByPath.at(TabPanel); }
static auto Hidden(const std::string& name) -> bool { return ForMouse && name.rfind("SbPad", 0) == 0; }
static auto Alive(WH h) -> bool { return h > 0 && h <= Nodes.size() && !Hidden(Nodes[h - 1].name) && (There || Nodes[h - 1].path.rfind(TabPanel, 0) != 0); }
static auto Node_(const std::string& name) -> Node& { return Nodes[static_cast<std::size_t>(ByPath.at(std::string(TabPanel) + "/" + name))]; }
static auto Add(const std::string& path, const CP::Rect& r, bool vis) -> int {
	if (const auto it = ByPath.find(path); it != ByPath.end()) return it->second;
	const auto cut = path.rfind('/');
	const int  up  = cut == std::string::npos ? -1 : Add(path.substr(0, cut), {}, true);
	Node n;
	n.path = path; n.name = cut == std::string::npos ? path : path.substr(cut + 1); n.up = up; n.r = r; n.vis = vis;
	Nodes.push_back(n);
	const int at = static_cast<int>(Nodes.size()) - 1;
	ByPath[path] = at;
	ByName.insert({n.name, at});
	return at;
}
static void Build() {   // as the layout has it
	Nodes.clear(); ByPath.clear(); ByName.clear();
	Home = CP::Places(CP::State {}, ExocetW, FormalW);
	Add(TabPanel, {0, 0, 2740, 1416}, false);
	for (const auto& p : Home) {
		CP::Rect r = p.r;
		if (r.w == 0 && r.h == 0) { r.w = 107; r.h = 104; }                                   // a picture: the game gives it its size
		Nodes[static_cast<std::size_t>(Add(std::string(TabPanel) + "/" + p.name, r, p.game))].game = p.game;
	}
	for (const auto& m : CP::Game) if (m.as == CP::As::Name && m.of != CP::Of::Plus && m.of != CP::Of::Points) Add(std::string(TabPanel) + "/" + m.path + "/Tooltip", {-1, -1, 0, 0}, true);   // -1 = fills its parent
	for (const char* n : {"AdvancedStatsPanel", "ConfirmationModal", "SettingsPanel"}) Add(n, {}, false);
}
static auto OnScreen(int at, CP::Rect& out) -> bool {   // in units of the window, false = hidden
	bool vis = true;
	const Node* n = &Nodes[static_cast<std::size_t>(at)];
	if (n->r.x == -1 && n->r.w == 0) { vis = n->vis; at = n->up; n = &Nodes[static_cast<std::size_t>(at)]; }
	out = n->r;
	for (int i = at; i >= 0; i = Nodes[static_cast<std::size_t>(i)].up) {
		vis = vis && Nodes[static_cast<std::size_t>(i)].vis;
		if (i != at) { out.x += Nodes[static_cast<std::size_t>(i)].r.x; out.y += Nodes[static_cast<std::size_t>(i)].r.y; }
	}
	return vis;
}
static auto UnderMouse() -> int {
	const float x = (static_cast<float>(Mouse.x) - OriginX) / Scale, y = (static_cast<float>(Mouse.y) - OriginY) / Scale;
	int found = 0;
	for (int i = 0; i < static_cast<int>(Nodes.size()); ++i) {
		const auto& name = Nodes[static_cast<std::size_t>(i)].name;
		if (name != "SbPadGo" && name != "Tooltip" && !name.ends_with("PointButton")) continue;
		CP::Rect r;
		if (OnScreen(i, r) && x >= static_cast<float>(r.x) && y >= static_cast<float>(r.y) && x < static_cast<float>(r.x + r.w) && y < static_cast<float>(r.y + r.h)) found = i + 1;
	}
	return found;
}
static std::vector<std::pair<D2RL::Threads::Callback, void*>>  Jobs;

static void Services() {
	static D2RL::PluginContext ctx {};
	static D2RL::WidgetService w {};
	static D2RL::ThreadService t {};
	static D2RL::PanelService  p {};
	static D2RL::InputService  in {};
	static D2RL::StatService   st {};
	w.serviceSize = sizeof(w); w.serviceVersion = D2RL::WidgetService::AbiVersion;
	w.findPanel = [](const D2RL::PluginContext*, const char* name, WH* h) noexcept -> WR {
		const auto it = ByPath.find(name);
		if (it == ByPath.end() || (!There && it->second == Panel())) return WR::NotFound;
		*h = static_cast<WH>(it->second + 1);
		return WR::Success;
	};
	w.findWidget = [](const D2RL::PluginContext*, WH up, const char* name, WH* h) noexcept -> WR {
		if (!Alive(up)) return WR::StaleHandle;
		if (Hidden(name)) return WR::NotFound;
		const auto range = ByName.equal_range(name);
		for (auto it = range.first; it != range.second; ++it) for (int i = Nodes[static_cast<std::size_t>(it->second)].up; i >= 0; i = Nodes[static_cast<std::size_t>(i)].up)
			if (static_cast<WH>(i + 1) == up) { *h = static_cast<WH>(it->second + 1); return WR::Success; }
		return WR::NotFound;
	};
	w.getWidgetRect = [](const D2RL::PluginContext*, WH h, D2RL::Widgets::Rect* r) noexcept -> WR {
		if (!Alive(h)) return WR::StaleHandle;
		const auto& n = Nodes[h - 1].r;
		*r = {n.x, n.y, n.w, n.h};
		return WR::Success;
	};
	w.setWidgetRect = [](const D2RL::PluginContext*, WH h, const D2RL::Widgets::Rect* r) noexcept -> WR {
		if (!Alive(h)) return WR::StaleHandle;
		if (r->width < 0 || r->height < 0) return WR::InvalidArgument;
		Nodes[h - 1].r = {r->x, r->y, r->width, r->height};
		return WR::Success;
	};
	w.setWidgetVisible = [](const D2RL::PluginContext*, WH h, bool on) noexcept -> WR {
		if (!Alive(h)) return WR::StaleHandle;
		CHECK(!Nodes[h - 1].game);                                                             // the game shows and hides its own
		Nodes[h - 1].vis = on;
		return WR::Success;
	};
	w.setText = [](const D2RL::PluginContext*, WH h, const char* text) noexcept -> WR {
		if (!Alive(h)) return WR::StaleHandle;
		CHECK(!Nodes[h - 1].game);                                                             // and writes its own texts
		Nodes[h - 1].text = text;
		return WR::Success;
	};
	w.setTooltipText = [](const D2RL::PluginContext*, WH h, const char* text) noexcept -> WR {
		if (!Alive(h)) return WR::StaleHandle;
		CHECK(Nodes[h - 1].name == "SbPadGo");
		Nodes[h - 1].tip = text;
		return WR::Success;
	};
	w.getWidgetState = [](const D2RL::PluginContext*, WH h, D2RL::Widgets::State* s) noexcept -> WR {
		if (!Alive(h)) return WR::StaleHandle;
		*s = {Nodes[h - 1].vis, Nodes[h - 1].on, false};
		return WR::Success;
	};
	w.focusWidget = [](const D2RL::PluginContext*, WH h) noexcept -> WR { if (!Alive(h)) return WR::StaleHandle; Focus = static_cast<int>(h); return WR::Success; };
	w.getWidgetScreenRect = [](const D2RL::PluginContext*, WH h, D2RL::Widgets::ScreenRect* r) noexcept -> WR {
		if (!Alive(h)) return WR::StaleHandle;
		CP::Rect u;
		(void)OnScreen(static_cast<int>(h) - 1, u);
		*r = {OriginX + static_cast<float>(u.x) * Scale, OriginY + static_cast<float>(u.y) * Scale, static_cast<float>(u.w) * Scale, static_cast<float>(u.h) * Scale};
		return WR::Success;
	};
	w.getUiFocus = [](const D2RL::PluginContext*, D2RL::Widgets::UiFocus* f) noexcept -> WR {
		const auto size = f->structSize;
		*f = {};
		f->structSize = size;
		if (Focus == 0 || !Alive(static_cast<WH>(Focus)) || Nodes[static_cast<std::size_t>(Focus - 1)].name == "Tooltip") return WR::Success;   // seen in the game: a name shows its tooltip, but the focus is on nothing
		f->focused.flags = D2RL::Widgets::FocusPresent;
		std::snprintf(f->focused.panelName, sizeof(f->focused.panelName), "%s", TabPanel);
		std::snprintf(f->focused.widgetName, sizeof(f->focused.widgetName), "%s", Nodes[static_cast<std::size_t>(Focus - 1)].path.substr(std::strlen(TabPanel) + 1).c_str());
		return WR::Success;
	};
	w.getGlyphText = [](const D2RL::PluginContext*, D2RL::Input::ControllerButton, char*, std::uint32_t, std::uint32_t*) noexcept -> WR { return WR::Unavailable; };
	t.serviceSize = sizeof(t); t.serviceVersion = D2RL::ThreadService::AbiVersion;
	t.runOnUiThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback fn, void* user) noexcept -> D2RL::Threads::Result { Jobs.push_back({fn, user}); return D2RL::Threads::Result::Success; };
	p.serviceSize = sizeof(p); p.serviceVersion = D2RL::PanelService::AbiVersion;
	p.getUiState = [](const D2RL::PluginContext*, D2RL::Panels::UiState* s) noexcept -> D2RL::Panels::Result { s->flags = Flags; return D2RL::Panels::Result::Success; };
	in.serviceSize = sizeof(in); in.serviceVersion = D2RL::InputService::AbiVersion;
	in.getControllerState = [](const D2RL::PluginContext*, D2RL::Input::ControllerView, D2RL::Input::ControllerState*) noexcept -> D2RL::Input::Result { return D2RL::Input::Result::Unavailable; };
	st.serviceSize = sizeof(st); st.serviceVersion = D2RL::StatService::AbiVersion;
	st.readUnitStat = [](const D2RL::PluginContext*, D2RL::Native::Unit*, std::uint32_t stat, std::uint32_t layer, D2RL::Stats::ValueKind, std::int32_t* v) noexcept -> D2RL::Stats::Result {
		*v = stat == 4 ? Points : layer == 0 ? static_cast<int>(stat * 7 % 5 == 0 ? 0 : stat) + Shift : (stat == 107 && layer < 60 && layer % 9 == 0 ? 3 : 0);
		return D2RL::Stats::Result::Success;
	};
	Ctx = &ctx; widgets = &w; threads = &t; TabPanels = &p; Input = &in; StatSvc = &st;
	TabS.view.lines = &TabLines;
}

static void Run() { auto now = std::move(Jobs); Jobs.clear(); for (const auto& [fn, user] : now) fn(Ctx, user); }
static void Open(bool on) {
	if (There) Nodes[static_cast<std::size_t>(Panel())].vis = Nodes[static_cast<std::size_t>(Panel())].on = on;
	OpenFor = 0;
	if (!on) Focus = 0;
}
static auto IsOpen() -> bool { return There && Nodes[static_cast<std::size_t>(Panel())].vis; }
static auto Plus(int i) -> Node& { static const char* const names[] {"LevelUpInfo/StrengthPointButton", "LevelUpInfo/DexPointButton", "LevelUpInfo/VitalityPointButton", "LevelUpInfo/EnergyPointButton"}; return Node_(names[i]); }
static void PointTo(const Node& n) {
	CP::Rect r;
	(void)OnScreen(ByPath.at(n.path), r);
	Mouse = {static_cast<LONG>(OriginX + static_cast<float>(r.x + r.w / 2) * Scale), static_cast<LONG>(OriginY + static_cast<float>(r.y + r.h / 2) * Scale)};
	OwnX = static_cast<float>(Mouse.x); OwnY = static_cast<float>(Mouse.y);
}
static void Picture() {   // one of the game
	Clock += 16;
	if (There) for (int i = 0; i < 4; ++i) Plus(i).vis = Points > 0;
	if (PushX != 0 || PushY != 0) {
		OwnX = std::clamp(OwnX + PushX * 17, 0.0F, 2559.0F);
		OwnY = std::clamp(OwnY - PushY * 17, 0.0F, 1439.0F);
		if (IsOpen()) Mouse = {static_cast<LONG>(OwnX), static_cast<LONG>(OwnY)};
	}
	if (IsOpen() && ++OpenFor < 12) { Mouse = {5, 5}; OwnX = OwnY = 5; }                          // seen in the game: at an opening nobody has the focus, with points too
	Focus = IsOpen() ? UnderMouse() : 0;
	TabFrame();
	Run();
}
static void Wait(int ms) { for (int i = 0; i < ms; i += 16) Picture(); }
static auto Event(D2RL::Input::InputEventKind kind, std::uint32_t code, float x = 0, float y = 0) -> bool {   // true = the game got it
	D2RL::Input::InputEvent e {};
	e.device = D2RL::Input::InputDevice::Controller;
	e.kind = kind; e.code = code; e.axisX = x; e.axisY = y;
	e.remap = kind == D2RL::Input::InputEventKind::Down ? code : 0;
	return !StatBookPadInput(&e);
}
static std::uint32_t GameDown = 0;                                                       // what the game holds
static void Down(std::uint32_t b) {
	if (!Event(D2RL::Input::InputEventKind::Down, b)) { Run(); return; }
	GameDown |= b;
	if (b == CP::PadSelect && IsOpen()) { ++AdvOpened; Nodes[static_cast<std::size_t>(ByPath.at("AdvancedStatsPanel"))].vis = true; }
	if (b == CP::PadB) Open(false);
	if ((b & CP::PadWays) != 0) {
		int at = -1;
		for (int i = 0; IsOpen() && i < 4; ++i) if (Focus != 0 && &Nodes[static_cast<std::size_t>(Focus - 1)] == &Plus(i)) at = i;
		if (at < 0) ++Drunk;
		else if (b == CP::PadDown && at < 3) PointTo(Plus(at + 1));
		else if (b == CP::PadUp && at > 0) PointTo(Plus(at - 1));
	}
	if (b == CP::PadA && Focus != 0 && Nodes[static_cast<std::size_t>(Focus - 1)].name.ends_with("PointButton")) ++Spent;
}
static void Up(std::uint32_t b) { const bool got = Event(D2RL::Input::InputEventKind::Up, b); CHECK(got == ((GameDown & b) != 0)); GameDown &= ~b; Run(); }
static void Press(std::uint32_t b, int ms = 200) { Down(b); Wait(48); Up(b); Wait(ms); }
static void Stick(float x, float y) {
	if (!Event(D2RL::Input::InputEventKind::Axis, 0, x, y)) { Run(); return; }
	PushX = x; PushY = y;
	if (x == 0 && y == 0) { OwnX = static_cast<float>(Mouse.x); OwnY = static_cast<float>(Mouse.y); }
}
static void Right(float y) { (void)Event(D2RL::Input::InputEventKind::Axis, 1, 0, y); Run(); }

// ---- what must be true ---------------------------------------------------------------------------------------------------------------------------------------
static auto AtHome() -> bool {   // the window of the game, nothing of ours
	for (const auto& p : Home) {
		const auto& n = Node_(p.name);
		if (p.game ? n.r.x != p.r.x || n.r.y != p.r.y || (p.r.w + p.r.h != 0 && (n.r.w != p.r.w || n.r.h != p.r.h)) : n.vis) { Doing += " <" + p.name + ">"; return false; }
	}
	return true;
}
static auto InPlace() -> bool {   // the whole window of ours
	for (const auto& p : TabPlaces()) {
		const auto& n = Node_(p.name);
		if (!p.game && n.vis != p.shown) { Doing += " <" + p.name + ">"; return false; }
		if ((p.game || p.shown) && (n.r.x != p.r.x || n.r.y != p.r.y)) { Doing += " <" + p.name + ">"; return false; }
		if (p.shown && p.hasText && !p.game && n.text != p.text) { Doing += " <" + p.name + ">"; return false; }
	}
	return true;
}
static auto On() -> std::string { return Focus == 0 ? "" : Nodes[static_cast<std::size_t>(Focus - 1)].path.substr(std::strlen(TabPanel) + 1); }
static auto InMark() -> bool {   // the focus is on our button, the pointer in the marked row
	const auto r = TabMarkRect();
	const float x = (static_cast<float>(Mouse.x) - OriginX) / Scale, y = (static_cast<float>(Mouse.y) - OriginY) / Scale;
	return On() == "SbPadGo" && Node_("SbPadGo").r.x == r.x && Node_("SbPadGo").r.y == r.y && x >= static_cast<float>(r.x) && x < static_cast<float>(r.x + r.w) && y >= static_cast<float>(r.y) && y < static_cast<float>(r.y + r.h);
}
static void NewWindow(bool mouse) {   // the game builds the open window anew: the places of its layout, hidden what is hidden there
	ForMouse = mouse;
	for (const auto& p : Home) {
		auto& n = Node_(p.name);
		if (p.game) n.r = {p.r.x + (mouse ? 1000 : 0), p.r.y + (mouse ? 7 : 0), p.r.w + p.r.h == 0 ? 107 : p.r.w, p.r.w + p.r.h == 0 ? 104 : p.r.h};
		else { n.r = p.r; n.vis = false; n.text.clear(); }
	}
}
static auto MouseWindowWhole() -> bool {
	for (const auto& p : Home) if (p.game) { const auto& n = Node_(p.name); if (n.r.x != p.r.x + 1000 || n.r.y != p.r.y + 7) { Doing += " <" + p.name + ">"; return false; } }
	return true;
}
static void Fresh(const char* look, int points) {
	if (ForMouse) NewWindow(false);
	Open(false); Wait(400);
	Settings = {{"controller", look}};
	Points = points; Shift = 0; BundleOn = Listens = InFront = There = true; Flags = D2RL::Panels::UiControllerInput;
	for (const char* n : {"AdvancedStatsPanel", "ConfirmationModal", "SettingsPanel"}) Nodes[static_cast<std::size_t>(ByPath.at(n))].vis = false;
	Stick(0, 0); Right(0);
	Open(true); Wait(1500);
}

static void TestPages() {
	Doing = "pages";
	Fresh("pages", 0);
	CHECK(TabOn && TabS.page == 0 && InPlace() && !TabInside && Node_("SbPadBar").vis && Moves == 0);
	CHECK(Node_("SbPadHint").text == "LT RT Page     B Close Menu");
	Press(CP::PadRT);
	CHECK(TabS.page == 1 && TabInside && InMark() && InPlace() && Node_("DamageBG_L").r.x == CP::Away && Node_("StrengthTitle").r.x == 73);
	CHECK(Node_("SbPadHint").text.find("A Details") != std::string::npos && Node_("SbPadGo").tip.empty());
	Press(CP::PadDown); Press(CP::PadDown);
	CHECK(InMark() && TabS.view.mark.row == 3);
	Press(CP::PadA);
	CHECK(!Node_("SbPadGo").tip.empty() && Node_("SbPadHint").text.find("A Hide Details") != std::string::npos);
	const auto tip = Node_("SbPadGo").tip;
	Press(CP::PadDown);
	CHECK(InMark() && Node_("SbPadGo").tip == TabRows[static_cast<std::size_t>(TabS.view.Marked()->idx)].tip);
	(void)tip;
	Down(CP::PadDown); Wait(1200); Up(CP::PadDown); Wait(200);                                    // held: goes on
	CHECK(TabS.view.mark.row > 9 && InMark());
	Press(CP::PadRight); CHECK(TabS.view.mark.col == 1 && InMark());
	Down(CP::PadLeft); Wait(1500); Up(CP::PadLeft); Wait(100);                                    // held: ends at the edge
	CHECK(TabS.view.mark.col == 0 && InMark());
	Press(CP::PadLeft);
	CHECK(!TabInside && On().ends_with("Title/Tooltip"));                                        // no points: a name of the game's
	Press(CP::PadRight); CHECK(InMark());
	const int drunk = Drunk;
	Press(CP::PadLeft);
	for (int i = 0; i < 4; ++i) Press(CP::PadUp);
	for (const char* name : {"DexTitle/Tooltip", "VitalityTitle/Tooltip", "EnergyTitle/Tooltip", "EnergyTitle/Tooltip"}) { Press(CP::PadDown); CHECK(On() == name); }
	Press(CP::PadLeft); CHECK(On() == "EnergyTitle/Tooltip");
	Down(CP::PadUp); Wait(1800); Up(CP::PadUp); CHECK(On() == "StrengthTitle/Tooltip" && !TabInside);
	Press(CP::PadRight); CHECK(InMark());
	for (int i = 0; i < 12; ++i) Press(CP::PadUp);
	Down(CP::PadLeft); Wait(1500); Up(CP::PadLeft); CHECK(On() == "StrengthTitle/Tooltip");      // out and still held: it stays there
	Press(CP::PadRight); CHECK(InMark());
	Stick(-1, 0); Wait(1500); Stick(0, 0); Wait(100); CHECK(On() == "StrengthTitle/Tooltip");
	Press(CP::PadRight); CHECK(InMark());
	for (int i = 0; i < 9; ++i) Press(CP::PadRT);
	CHECK(TabS.page == 6 && InMark());
	for (int i = 0; i < 9; ++i) Press(CP::PadLT);
	CHECK(TabS.page == 0 && !TabInside && On().empty() && InPlace() && Drunk == drunk);
	const int adv = AdvOpened;
	Press(CP::PadSelect); CHECK(AdvOpened == adv);
	Press(CP::PadRT); CHECK(TabS.details && !Node_("SbPadGo").tip.empty());
	Press(CP::PadA); CHECK(Node_("SbPadGo").tip.empty());
	Press(CP::PadB); CHECK(!TabOn && AtHome());
	Open(true); Wait(1500);
	CHECK(TabOn && TabS.page == 0 && InPlace());                                                 // always Stats at first

	Doing = "off, points";
	const int moves = Moves;
	Fresh("off", 5);
	CHECK(On().empty() && Moves == moves && AtHome());                                           // the game's own way
	Doing = "points, the stick at once";
	for (const char* look : {"pages", "column"}) {
		Fresh(look, 5);
		CHECK(On() == "LevelUpInfo/StrengthPointButton" && !TabInside && InPlace());
		Open(false); Wait(400); Open(true); Wait(300);
		Stick(0.4F, 0); Wait(100); Stick(0, 0);
		const auto at = Mouse;
		Wait(1500); CHECK(Mouse.x == at.x && Mouse.y == at.y);                                 // the player moved it: it is not taken back
	}
	Doing = "pages, points";
	Fresh("pages", 5);
	CHECK(On() == "LevelUpInfo/StrengthPointButton" && Node_("SbPadHint").text.find("Hold: Spend") != std::string::npos);
	Press(CP::PadDown); CHECK(On() == "LevelUpInfo/DexPointButton");
	Press(CP::PadA); CHECK(Spent == 1);
	Press(CP::PadRT); CHECK(InMark());
	Press(CP::PadLeft); CHECK(On() == "LevelUpInfo/StrengthPointButton" && !TabInside);
	Press(CP::PadDown); CHECK(On() == "LevelUpInfo/DexPointButton");
	Press(CP::PadA); CHECK(Spent == 2);
	Press(CP::PadLeft); CHECK(On() == "LevelUpInfo/DexPointButton");
	Press(CP::PadRight); CHECK(InMark());
	Press(CP::PadLT); CHECK(TabS.page == 0 && On() == "LevelUpInfo/StrengthPointButton");
}
static void TestStickWays() {
	Doing = "stick";
	Fresh("pages", 5);
	Press(CP::PadRT);
	Stick(0, -1); Wait(48); Stick(0, 0); Wait(100);                                              // one push = one row
	CHECK(TabS.view.mark.row == 2 && InMark());
	Stick(0, -1); Wait(1000); Stick(0, 0); Wait(100);
	CHECK(TabS.view.mark.row > 6 && InMark());
	Stick(-1, 0); Wait(600);                                                                     // out: the push that is held does nothing more
	CHECK(!TabInside && On().ends_with("PointButton"));
	Stick(0, 0); Wait(100);
	const auto at = Mouse;
	Stick(0, 0.3F); Picture(); Picture();
	CHECK(std::abs(Mouse.x - at.x) < 3 && std::abs(Mouse.y - at.y) < 40);                        // the next push goes on from there
	Stick(0, 0); Wait(300);
	for (int i = 0; i < 4 && !TabInside; ++i) { PointTo(Plus(1)); Wait(32); Stick(1, 0); Wait(700); Stick(0, 0); Wait(300); }   // the pointer comes in
	CHECK(TabInside && InMark());
	Press(CP::PadLeft); if (TabInside) Press(CP::PadLeft);                                       // out by the D-pad: the game does not know the place, we lead
	CHECK(!TabInside && On().ends_with("PointButton"));
	const auto from = Mouse;
	Stick(0.6F, 0); Wait(48);
	CHECK(TabPresses.Stick() == CP::Presses::Owner::Led && std::abs(Mouse.y - from.y) < 3 && Mouse.x >= from.x && Mouse.x < from.x + 200);
	Wait(1000); Stick(0, 0); Wait(300);
	CHECK(Mouse.x > from.x + 200);
	Fresh("column", 0);
	Right(-1); Wait(1000); Right(0); Wait(200);
	CHECK(TabS.view.scroll > 10 && InMark() && InPlace());
	Right(1); Wait(3000); Right(0); Wait(200);
	CHECK(TabS.view.scroll == 0 && InMark());
}
static void TestColumn() {
	Doing = "column";
	Fresh("column", 0);
	CHECK(TabOn && TabInside && InMark() && InPlace() && TabS.page == 0 && Node_("SbPadPickText").text == "All Stats");
	Press(CP::PadRT); CHECK(TabS.page == 1 && Node_("SbPadPickText").text == BookPages[0] && InMark());
	for (int i = 0; i < 9; ++i) Press(CP::PadRT);
	CHECK(TabS.page == 7 && Node_("SbPadPickText").text == "Charm Inventory" && TabLines.empty() && Node_("SbPadMsg").vis && !Node_("SbPadGo").vis);
	Press(CP::PadLeft); CHECK(!TabInside && On().ends_with("Title/Tooltip"));                   // an empty page has a way out
	Press(CP::PadB);
	CHECK(AtHome() && Settings.count("last") == 0);                                              // the last filter of the other window stays
	Fresh("column", 0);
	Settings["open_at"] = "last"; Settings["last"] = "fire_skills"; Open(false); Wait(300); Open(true); Wait(1500);
	Press(CP::PadRT); const int page = TabS.page; Press(CP::PadB);
	CHECK(Settings["last"] == FilterKey(page == 7 ? FCharm : page - 1));
	Open(true); Wait(1500); CHECK(TabS.page == page);
	Doing = "column, points";
	Fresh("column", 5);
	CHECK(TabOn && !TabInside && On() == "LevelUpInfo/StrengthPointButton");
	Press(CP::PadRight); CHECK(InMark());
	Press(CP::PadLeft); CHECK(On().ends_with("PointButton") && !TabInside);
	Settings["hide_zero"] = "true"; Wait(400);
	for (const auto& l : TabLines) CHECK(!l.zero);
}
// Attack Damage and Attack Rating with a weapon in each hand: two values in one cell. The game writes them, so only their places can make room.
// Letters: 28 as usual, 32 in Large Font Mode; a digit is 0.7 of its size high. The cell goes from its dark line to its edge (pad_st_one: 262 to 546).
static void TestTwoValues() {
	const auto ink = [](const std::string& name, const char* text, int size) {   // drawn round the middle of its place, whatever its height
		const auto& r = Node_(name).r;
		const int w = CP::Wide(text, ExocetW, size), h = size * 4 / 3 * 7 / 10;
		return CP::Rect {r.x + r.w / 2 - w / 2, r.y + r.h / 2 - h / 2, w, h};
	};
	const auto apart = [](const CP::Rect& a, const CP::Rect& b) { return a.x + a.w + 8 <= b.x || b.x + b.w + 8 <= a.x || a.y + a.h + 8 <= b.y || b.y + b.h + 8 <= a.y; };
	for (const char* look : {"column", "pages", "off"}) {
		Doing = std::string("two values, ") + look;
		Fresh(look, 0);
		const bool column = std::string(look) == "column";
		const int  from = column ? 262 : 488, to = column ? 546 : 985;
		const auto inside = [&](const CP::Rect& r) { return r.x >= from && r.x + r.w <= to && r.y >= 0 && r.y + r.h <= 84; };   // 84 = the height of the group
		for (const std::string side : {"LeftSkillStats/", "RightSkillStats/"}) for (const std::string row : {"Damage/AttackDamageStat", "Rating/AttackRatingStat"}) for (const int size : {28, 32}) {
			const std::string value = side + row;
			for (const auto& [a, b] : {std::pair {"736-1654", "195-906"}, {"8888-8888", "8888-8888"}, {"2778", "2838"}, {"12400", "13100"}}) {
				if (!column && size == 32) continue;                                                // the game's own places
				const auto top = ink(value + "Top", a, size), bottom = ink(value + "Bottom", b, size);
				CHECK(inside(top) && inside(bottom) && apart(top, bottom));
				if (column) CHECK(top.y < bottom.y);                                                 // the order of the window for the mouse
			}
			CHECK(inside(ink(value, "12345-23456", size)));
			CHECK(Node_(value).r.y == 42 && Node_(value).r.x == (column ? 274 : 490));               // one value stays where it was
		}
	}
}
static void TestOff() {
	for (const char* look : {"pages", "column"}) for (int way = 0; way < 9; ++way) for (const int turns : {0, 2}) {
		Doing = std::string("off ") + look + " " + std::to_string(way) + " " + std::to_string(turns);
		Fresh(look, turns);
		for (int i = 0; i < turns; ++i) Press(CP::PadRT);
		Press(CP::PadDown);
		CHECK(TabOn && InPlace());
		Down(CP::PadLT);                                                                          // held while it ends: the end is ours as well (Up checks)
		switch (way) {
		case 0: Settings["controller"] = "off"; break;
		case 1: Settings["enabled"] = "false"; break;
		case 2: BundleOn = false; break;
		case 3: Flags = 0; break;
		case 4: Open(false); break;
		case 5: Settings["controller"] = std::string(look) == "pages" ? "column" : "pages"; break;
		case 6: There = false; break;                                                          // the game ends with the window open: nothing can be put back
		case 7: InFront = false; break;
		default: Nodes[static_cast<std::size_t>(ByPath.at("ConfirmationModal"))].vis = true; break;
		}
		Wait(400);
		Up(CP::PadLT);
		if (way < 5) {
			CHECK(!TabOn && AtHome());
			if (way < 4) { const int adv = AdvOpened; Press(CP::PadSelect); CHECK(AdvOpened == adv + 1); }   // the game's Advanced Stats opens as before
		} else if (way == 5) CHECK(TabOn && InPlace());
		else if (way == 6) {
			CHECK(!TabOn && !AtHome());
			There = true; Settings["controller"] = "off"; Open(false); Wait(300); Open(true); Wait(400);
			CHECK(!TabOn && AtHome());                                                                 // the next opening puts it back
			Settings["controller"] = look; Wait(400); CHECK(TabOn && InPlace());
			There = false; Wait(300); There = true; Open(false); Wait(300); Open(true); Wait(400);
			CHECK(TabOn && InPlace());                                                                 // or takes it as it is
		} else if (way == 7) {
			const int moves = Moves;
			Press(CP::PadRT); Press(CP::PadDown);
			CHECK(Moves == moves && TabOn);
		} else {
			const int moves = Moves, drunk = Drunk;
			Press(CP::PadDown); CHECK(Drunk == drunk + 1 && Moves == moves);                            // under a question everything is the game's
			Nodes[static_cast<std::size_t>(ByPath.at("ConfirmationModal"))].vis = false; Wait(200);
			Press(CP::PadRT); CHECK(InMark());
		}
	}
	for (const char* look : {"pages", "column"}) for (const int late : {0, 1, 2, 3}) {              // the mouse is used: the game says it and builds the other window, one before the other
		Doing = std::string("mouse window ") + look + " " + std::to_string(late);
		Fresh(look, 0);
		Press(CP::PadRT);
		CHECK(TabOn);
		if (late == 0) { Flags = 0; NewWindow(true); }
		else if (late == 1) { Flags = 0; Wait(100); CHECK(!TabOn); NewWindow(true); }
		else if (late == 2) { NewWindow(true); Wait(300); Flags = 0; }
		else { NewWindow(true); Open(false); }
		CHECK(MouseWindowWhole());
		Wait(500);
		CHECK(!TabOn && MouseWindowWhole());
		if (late == 3) Open(true);
		Wait(500); CHECK(MouseWindowWhole());
		Flags = D2RL::Panels::UiControllerInput; Wait(500);                                         // and back: the window comes a moment later
		CHECK(!TabOn && TabBad.empty() && MouseWindowWhole());
		NewWindow(false); Wait(400);
		CHECK(TabOn && InPlace());
	}
	Doing = "built anew under the same handles";
	Fresh("pages", 0); Press(CP::PadRT); Press(CP::PadA); NewWindow(false); Node_("SbPadGo").tip.clear(); Wait(500);
	CHECK(TabOn && InPlace() && InMark() && !Node_("SbPadGo").tip.empty());
	Press(CP::PadA);
	Doing = "no listener";
	Fresh("pages", 0); Open(false); Wait(300); Listens = false; Open(true); Wait(300);
	CHECK(!TabOn && AtHome());
	Doing = "a widget missing";
	for (const char* name : {"SbPadGo", "SbPadHint", "SbPadVGr19", "ManaTitle"}) {
		Fresh("pages", 0); Open(false); Wait(300);
		const auto save = ByName;
		ByName.erase(name);
		Open(true); Wait(1500);
		CHECK(!TabOn && TabMissing > 0 && AtHome());
		ByName = save;
	}
	Doing = "a stranger";
	Fresh("pages", 0); Open(false); Wait(300);
	Node_("HPTitle").r.x += 5; Open(true); Wait(1500);
	CHECK(!TabOn && !TabBad.empty());
	Node_("HPTitle").r.x -= 5; CHECK(AtHome());
	Doing = "the game writes a place again";
	Fresh("column", 3);
	Node_("DexTitle").r = {73, 560, 497, 102}; Plus(2).r.x = 753; Wait(400);
	CHECK(InPlace());
	Node_("DexTitle").r.x = 77; Settings["controller"] = "off"; Wait(160);                         // and we go off before anybody looked again
	CHECK(!TabOn && AtHome());
	Doing = "the game's Advanced Stats";
	Fresh("off", 0);
	const int adv = AdvOpened;
	Press(CP::PadSelect); CHECK(AdvOpened == adv + 1 && !TabOn);
	Settings["controller"] = "pages"; Wait(400); CHECK(!TabOn && AtHome());                      // not under the game's Advanced Stats
	Nodes[static_cast<std::size_t>(ByPath.at("AdvancedStatsPanel"))].vis = false; Wait(400); CHECK(TabOn && InPlace());
}
static void TestMonkey() {   // everything at random
	std::mt19937 random(11);
	const auto roll = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
	Fresh("pages", 2);
	std::uint32_t held = 0;
	bool stick = false;
	for (int i = 0; i < 25000; ++i) {
		Doing = "monkey " + std::to_string(i);
		const std::uint32_t b = 1U << roll(16);
		switch (roll(12)) {
		case 0: case 1: case 2: case 3: if ((held & b) == 0 && b != CP::PadB) { Down(b); held |= b; } break;
		case 4: case 5: case 6: for (std::uint32_t one = 1; one <= 0x8000; one <<= 1) if ((held & one) != 0) Up(one); held = 0; break;
		case 7: Stick(static_cast<float>(roll(21) - 10) / 10, static_cast<float>(roll(21) - 10) / 10); stick = true; break;
		case 8: Stick(0, 0); stick = false; break;
		case 9: Right(static_cast<float>(roll(3) - 1)); break;
		case 10: if (roll(12) == 0) Open(!IsOpen()); if (roll(20) == 0) Points = roll(2) * 3; if (roll(10) == 0) Shift = roll(3); break;
		default:
			if (roll(12) != 0) break;
			switch (roll(4)) {
			case 0: { static const char* const looks[] {"pages", "column", "off"}; Settings["controller"] = looks[roll(3)]; break; }
			case 1: Flags = roll(3) == 0 ? 0U : D2RL::Panels::UiControllerInput; break;
			case 2: Nodes[static_cast<std::size_t>(ByPath.at("ConfirmationModal"))].vis = roll(3) == 0; break;
			default: Settings["hide_zero"] = roll(2) == 0 ? "true" : "false"; break;
			}
		}
		Nodes[static_cast<std::size_t>(ByPath.at("AdvancedStatsPanel"))].vis = false;
		Wait(16 * (1 + roll(14)));
		if (roll(25) == 0) {   // hands off: then everything must be right
			for (std::uint32_t one = 1; one <= 0x8000; one <<= 1) if ((held & one) != 0) Up(one);
			held = 0;
			Stick(0, 0); Right(0); stick = false;
			Wait(450);
			CHECK(GameDown == 0);
			const bool want = IsOpen() && Settings["controller"] != "off" && Flags != 0;
			CHECK(TabOn == want);
			if (!TabOn) CHECK(AtHome());
			else {
				CHECK(InPlace());
				if (TabInside && TabLive() && TabS.view.Marked() != nullptr) { if (!InMark()) { Press(CP::PadUp); Wait(300); } CHECK(!TabInside || TabS.view.Marked() == nullptr || InMark()); }
				CHECK(!TabInside || TabBook());
			}
		}
	}
	(void)stick;
}

int main() {
	Build();
	Services();
	TestPages();
	TestStickWays();
	TestColumn();
	TestTwoValues();
	TestOff();
	TestMonkey();
	std::printf("%d checks, %d failed\n", Checks, Failed);
	return Failed == 0 ? 0 : 1;
}
