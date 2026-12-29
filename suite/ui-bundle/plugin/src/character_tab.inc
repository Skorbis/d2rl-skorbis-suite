// Advanced Stats in the Character window of the controller (part of advanced_stats.cpp; rules and places without the game: character_pad.h;
// widgets: mod.js padStatBook). Two looks, [advanced_stats] controller = "pages" or "column"; "off" = the game's window as it is.
//   Off      The layout holds everything of ours hidden. Only when every widget is found and the game's stand where we know them, something is moved. Off
//            in any way (setting, module, bundle, the mouse, window closed) = the game's go home, ours are hidden. Looked up anew at every opening.
//   Focus    SbPadGo, a button over the marked row that shows nothing, has the focus and carries the row's tooltip. The game gives the focus to what lies
//            under its pointer (not seen with a controller), so the pointer always goes along (TabPoint). A push of the stick that is the game's can
//            lead the pointer into the book, then the mark is where the pointer is.
//   Buttons  ActOf in character_pad.h. The controller listener is the one of wiki_pad.cpp (the loader has four for a plugin): StatBookPadInput. It only
//            queues, the rest runs on the UI thread. Clock = the frame callback of the stat book.
//   Values   the same rows as the window for the mouse, but an own filter and own lines, so the two never meet. "last" in the settings is only changed
//            here when the book is to open at the last filter.

namespace CP = CharPad;
using Ms = std::int64_t;
constexpr const char* TabPanel = "CharacterStatsPanel";
static_assert(CP::PageN == PageCount + 1 && CP::FilterN == PageCount + 2 && CP::GreyColour == CGrey);
static_assert(CP::PadUp == static_cast<std::uint32_t>(D2RL::Input::ControllerButton::DPadUp) && CP::PadDown == static_cast<std::uint32_t>(D2RL::Input::ControllerButton::DPadDown)
	&& CP::PadLeft == static_cast<std::uint32_t>(D2RL::Input::ControllerButton::DPadLeft) && CP::PadRight == static_cast<std::uint32_t>(D2RL::Input::ControllerButton::DPadRight)
	&& CP::PadSelect == static_cast<std::uint32_t>(D2RL::Input::ControllerButton::Select) && CP::PadA == static_cast<std::uint32_t>(D2RL::Input::ControllerButton::A)
	&& CP::PadLT == static_cast<std::uint32_t>(D2RL::Input::ControllerButton::LeftTrigger) && CP::PadRT == static_cast<std::uint32_t>(D2RL::Input::ControllerButton::RightTrigger));

auto TabMs() -> Ms { return static_cast<Ms>(SkorbisNowMs()); }

const D2RL::PanelService* TabPanels = nullptr;
std::string TabLacks;                              // the loader lacks this. empty = nothing

// listener <-> UI thread
struct TabDone { CP::Act act; int way; };
std::mutex           TabLock;                      // the next three
CP::Presses          TabPresses;
CP::Situation        TabNow;
std::vector<TabDone> TabQueue;
std::atomic<bool>    TabHandles {false}, TabPolls {false}, TabLeads {false}, TabLeadQueued {false}, TabFast {false}, TabGone {false};
std::atomic<float>   TabLeftX {0}, TabLeftY {0}, TabRightY {0};
std::atomic<Ms>      TabHurry {0}, TabUsed {0};   // look often until then; the controller was used the last time

// UI thread
struct TabWidget { WH h = None; CP::Rect r; bool game = false, picture = false, placed = false, texted = false; int vis = -1; std::string text; };
std::vector<TabWidget> TabW;                       // in the order of CP::Places
CP::State              TabS;
std::vector<Disp>      TabRows;
std::vector<CP::Line>  TabLines;
bool                   TabOn = false, TabSeen = false, TabInside = false, TabDirty = false, TabAway = false, TabKeep = false,
                       TabDetails = false, TabAdv = false;   // TabInside: the mark is ours. TabAway: something may not stand at home. TabKeep: the filter was changed.
                                                             // TabDetails stays from one opening to the next. TabAdv: the game says at the opening already that its Advanced Stats is there
std::string            TabBad;                     // why this opening stays the game's
const char*            TabCover = "";              // what lies over the window
CP::Where              TabHas = CP::Where::None;
bool                   TabOut = false;             // the player left the book: the pointer stands on a name of the game's, which takes no focus
std::string            TabFocusOn;
CP::Rect               TabPointed;                 // where the pointer was put
CP::Lead               TabLead;
CP::Scroller           TabScroll;
Ms                     TabFirst = 0;               // until then the pointer is led to the first plus button: the game gives it to nobody at an opening
Ms                     TabTry = 0;                 // until then a window that is not ours yet is looked at again
Ms                     TabGrab = 0, TabTook = 0, TabMoved = 0, TabValues = 0, TabTick = 0, TabHeldAt = 0, TabRestAt = 0, TabLed = 0;
int                    TabTries = 0, TabHeld = 0, TabFound = 0, TabMissing = 0, TabPoints = 0, TabAnswer = -1, TabMended = 0;
int                    TabTold = 0;                // lines in the log about the focus

void TabSay(const std::string& s) { if (TabTold++ < 80) Log("controller: " + s); }
auto TabMode() -> CP::Look {
	if (!TabLacks.empty() || !ModuleOn()) return CP::Look::Off;
	const std::string look = SkorbisCfg(Sect, "controller", "pages");
	return look == "off" ? CP::Look::Off : look == "column" ? CP::Look::Column : CP::Look::Pages;
}
auto TabLookName(CP::Look l) -> const char* { return l == CP::Look::Pages ? "pages" : l == CP::Look::Column ? "column" : "off"; }
auto TabBook() -> bool { return TabS.look == CP::Look::Column || (TabS.look == CP::Look::Pages && TabS.page > 0); }
auto TabFilter() -> int { return TabS.look == CP::Look::Pages ? TabS.page - 1 : TabS.page == 0 ? FAll : TabS.page == CP::FilterN - 1 ? FCharm : TabS.page - 1; }
auto TabPageOf(int filter) -> int {   // look "column": the place of a filter of the window for the mouse; a section = its page
	if (filter == FCharm) return CP::FilterN - 1;
	if (filter >= 100 && filter - 100 < SecCount) return BookSections[filter - 100].page + 1;
	return filter >= 0 && filter < PageCount ? filter + 1 : 0;
}
auto TabPlaces() -> std::vector<CP::Place> { return CP::Places(TabS, ExocetW, FormalW); }
auto TabVisible(WH h) -> bool {
	D2RL::Widgets::State s {};
	return h != None && widgets->getWidgetState(Ctx, h, &s) == D2RL::Widgets::Result::Success && s.visible;
}
auto TabThere(WH h) -> bool {
	D2RL::Widgets::State s {};
	return h != None && widgets->getWidgetState(Ctx, h, &s) == D2RL::Widgets::Result::Success && s.visible && s.enabled;
}
auto TabPanelThere(const char* name) -> bool {
	WH h = None;
	return widgets->findPanel(Ctx, name, &h) == D2RL::Widgets::Result::Success && TabThere(h);
}

// ---- widgets -------------------------------------------------------------------------------------------------------------------------------
auto TabFind(WH root, const std::string& path) -> WH {   // "LeftSkillStats/Damage/..." step by step: the same names stand in both groups
	WH at = root;
	for (std::size_t from = 0; at != None;) {
		const auto end = path.find('/', from);
		WH next = None;
		if (widgets->findWidget(Ctx, at, path.substr(from, end == std::string::npos ? end : end - from).c_str(), &next) != D2RL::Widgets::Result::Success) return None;
		at = next;
		if (end == std::string::npos) return at;
		from = end + 1;
	}
	return None;
}
// The window for the mouse has the same name and mostly the same paths, and a handle is only a path: ask before anything is written.
auto TabOurs() -> bool {
	WH root = None, go = None;
	return widgets->findPanel(Ctx, TabPanel, &root) == D2RL::Widgets::Result::Success && widgets->findWidget(Ctx, root, "SbPadGo", &go) == D2RL::Widgets::Result::Success;
}
auto TabLookup(WH root, std::string& lacks) -> bool {   // all or nothing
	const auto all = CP::Places(CP::State {}, ExocetW, FormalW);
	TabW.assign(all.size(), {});
	TabFound = TabMissing = 0;
	for (std::size_t i = 0; i < all.size(); ++i) {
		auto& w = TabW[i];
		w.game    = all[i].game;
		w.picture = !all[i].hasText && all[i].r.w == 0 && all[i].r.h == 0;
		w.h       = TabFind(root, all[i].name);
		if (w.h == None) { if (TabMissing++ == 0) lacks = all[i].name; continue; }
		++TabFound;
	}
	return TabMissing == 0;
}
auto TabKnown(std::string& stranger) -> bool {
	int strange = 0;
	for (std::size_t i = 0; i < std::size(CP::Game); ++i) {
		D2RL::Widgets::Rect r {};
		if (widgets->getWidgetRect(Ctx, TabW[i].h, &r) == D2RL::Widgets::Result::Success && CP::Known(CP::Game[i], {r.x, r.y, r.width, r.height})) continue;
		if (++strange <= 6) stranger += (stranger.empty() ? "" : "; ") + std::string(CP::Game[i].path) + " at " + std::to_string(r.x) + ", " + std::to_string(r.y) + ", " + std::to_string(r.width) + " x " + std::to_string(r.height);
	}
	if (strange > 0) stranger = std::to_string(strange) + " (" + stranger + ")";
	return strange == 0;
}
auto TabPlace(TabWidget& w, const CP::Rect& to) -> bool {   // a picture keeps the size the game gave it
	if (w.placed && w.r == to) return true;
	D2RL::Widgets::Rect r {to.x, to.y, to.w, to.h};
	if (w.picture) {
		D2RL::Widgets::Rect now {};
		if (widgets->getWidgetRect(Ctx, w.h, &now) != D2RL::Widgets::Result::Success) return false;
		r.width  = now.width;
		r.height = now.height;
	}
	if (widgets->setWidgetRect(Ctx, w.h, &r) != D2RL::Widgets::Result::Success) return false;
	w.r      = to;
	w.placed = true;
	w.texted = false;                                       // the size of the letters is chosen for the text: set it again
	return true;
}
auto TabDraw() -> bool {   // everything where the state wants it. false = a widget is gone
	bool ok = true;
	const auto all = TabPlaces();
	if (all.size() != TabW.size() || !TabOurs()) return false;
	for (std::size_t i = 0; i < all.size(); ++i) {
		auto&       w = TabW[i];
		const auto& p = all[i];
		if (w.h == None) { ok = false; continue; }
		if (w.game) { ok = TabPlace(w, p.r) && ok; continue; }
		if (p.shown) {
			ok = TabPlace(w, p.r) && ok;
			if (p.hasText && (!w.texted || w.text != p.text)) { w.texted = widgets->setText(Ctx, w.h, p.text.c_str()) == D2RL::Widgets::Result::Success; w.text = p.text; }
		}
		if (w.vis != (p.shown ? 1 : 0)) {
			if (widgets->setWidgetVisible(Ctx, w.h, p.shown) == D2RL::Widgets::Result::Success) w.vis = p.shown ? 1 : 0; else ok = false;
		}
	}
	TabDirty = false;
	return ok;
}
auto TabIndex(const char* name) -> std::size_t {
	static const auto all = CP::Places(CP::State {}, ExocetW, FormalW);
	for (std::size_t i = 0; i < all.size(); ++i) if (all[i].name == name) return i;
	return all.size();
}
auto TabGo() -> TabWidget& { static const std::size_t at = TabIndex("SbPadGo"); return TabW[at]; }
void TabTip() {   // on SbPadGo: the text of the marked row while the details are on
	auto&       go = TabGo();
	const auto* l  = TabS.view.Marked();
	const std::string t = TabS.details && TabInside && l != nullptr && l->idx >= 0 && l->idx < static_cast<int>(TabRows.size()) ? TabRows[static_cast<std::size_t>(l->idx)].tip : "";
	if (go.texted && go.text == t) return;
	go.texted = widgets->setTooltipText(Ctx, go.h, t.c_str()) == D2RL::Widgets::Result::Success;
	go.text   = t;
}
void TabMend() {   // the game may write a place of its own again: a level gained, a point spent
	if (!TabOurs()) return;
	static const std::size_t bar = TabIndex("SbPadBar");
	D2RL::Widgets::Rect at {};
	if (!TabVisible(TabW[bar].h) || widgets->getWidgetRect(Ctx, TabW[bar].h, &at) != D2RL::Widgets::Result::Success || at.x != TabW[bar].r.x || at.y != TabW[bar].r.y) {   // one that always shows: the window was built anew
		for (auto& w : TabW) { w.placed = w.texted = false; w.vis = -1; }
		TabDirty = true;
		if (TabMended++ < 10) Log("controller: the game built the window anew, everything is placed again.");
		return;
	}
	for (std::size_t i = 0; i < std::size(CP::Game); ++i) {
		auto& w = TabW[i];
		D2RL::Widgets::Rect r {};
		if (!w.placed || widgets->getWidgetRect(Ctx, w.h, &r) != D2RL::Widgets::Result::Success) continue;
		if (r.x == w.r.x && r.y == w.r.y && (w.picture || (r.width == w.r.w && r.height == w.r.h))) continue;
		if (TabMended++ < 10) Log(std::string("controller: the game moved ") + CP::Game[i].path + ", put back.");
		w.placed = false;
		TabDirty = true;
	}
}

// ---- values ----------------------------------------------------------------------------------------------------------------------------------
void TabRead(bool fresh) {
	if (!TabBook()) { TabLines.clear(); TabS.message.clear(); TabS.view = {}; TabS.view.lines = &TabLines; TabDirty = true; return; }
	const int   filter = TabFilter();
	void* const player = PlayerUnit();
	Walk(false, nullptr, fresh);
	std::vector<CP::Line> lines;
	{
		struct Own {                                            // Rows belongs to the window for the mouse: ours only in here
			Own() { Rows.swap(TabRows); }
			~Own() { Rows.swap(TabRows); }
		} own;
		ReadValues(player, true, filter == FCharm, false);
		for (const auto& l : MakeLines(filter, "", false)) {
			if (l.head) { lines.push_back({true, -1, l.text, "", 0, false}); continue; }
			const auto& d = Rows[static_cast<std::size_t>(l.idx)];
			lines.push_back({false, l.idx, l.text, d.value, d.col, d.zero});
		}
	}
	std::string message;
	if (!UnitsOk()) message = "No values: this game version is not supported (see the loader log).";
	else if (filter == FCharm && PageCharms == 0) message = "No charms in the Charm Inventory.";
	else if (lines.empty()) message = filter == FCharm ? "The charms in the Charm Inventory give no stats." : "Every value here is 0.";
	if (!message.empty()) lines.clear();
	const auto same = [](const CP::Line& a, const CP::Line& b) { return a.head == b.head && a.idx == b.idx && a.text == b.text && a.value == b.value && a.colour == b.colour && a.zero == b.zero; };
	if (!fresh && message == TabS.message && lines.size() == TabLines.size() && std::equal(lines.begin(), lines.end(), TabLines.begin(), same)) return;
	TabLines     = std::move(lines);
	TabS.message = message;
	auto& v      = TabS.view;
	v.lines      = &TabLines;
	v.rows       = TabS.look == CP::Look::Column ? CP::LowRows : CP::BigRows;
	v.cols       = CP::Split(TabLines, TabS.look == CP::Look::Pages, v.rows);
	if (fresh) v.First(); else v.Keep();
	TabDirty = true;
}

// ---- focus and pointer -------------------------------------------------------------------------------------------------------------------------
void TabReadFocus() {
	D2RL::Widgets::UiFocus f {};
	f.structSize = D2RL::Widgets::UiFocusSize;
	TabHas = CP::Where::None;
	TabFocusOn.clear();
	if (widgets->getUiFocus(Ctx, &f) != D2RL::Widgets::Result::Success || (f.focused.flags & D2RL::Widgets::FocusPresent) == 0) return;
	const std::string_view name = f.focused.widgetName;
	TabFocusOn = std::string(f.focused.panelName) + " | " + f.focused.widgetName;
	if (std::string_view(f.focused.panelName) != TabPanel) return;   // the row of tabs: nobody here has it
	TabHas = name.ends_with("SbPadGo") ? CP::Where::Ours : name.ends_with("PointButton") ? CP::Where::Plus : CP::Where::Game;
}
auto TabWhere() -> CP::Where {
	if (TabInside) return CP::Where::Ours;
	return TabHas == CP::Where::Plus || TabHas == CP::Where::Game ? TabHas : TabOut ? CP::Where::Game : CP::Where::None;
}
#ifdef _WIN32
auto TabWindow() -> HWND {   // the pointer may only be moved while the game is in front
	const HWND window  = GetForegroundWindow();
	DWORD      process = 0;
	return window != nullptr && GetWindowThreadProcessId(window, &process) != 0 && process == GetCurrentProcessId() ? window : nullptr;
}
auto TabMove(const CP::Point& at) -> bool {   // the only place that moves it
	const HWND window = TabWindow();
	RECT       inside {};
	POINT      to {std::lround(at.x), std::lround(at.y)};
	return window != nullptr && GetClientRect(window, &inside) != 0 && PtInRect(&inside, to) != 0 && ClientToScreen(window, &to) != 0 && SetCursorPos(to.x, to.y) != 0;
}
auto TabPointer(CP::Point* out, float* height = nullptr) -> bool {
	const HWND window = TabWindow();
	POINT      at {};
	RECT       inside {};
	if (window == nullptr || GetCursorPos(&at) == 0 || ScreenToClient(window, &at) == 0 || GetClientRect(window, &inside) == 0) return false;
	*out = {static_cast<float>(at.x), static_cast<float>(at.y)};
	if (height != nullptr) *height = static_cast<float>(inside.bottom);
	return true;
}
#else
auto TabMove(const CP::Point&) -> bool { return false; }
auto TabPointer(CP::Point*, float* = nullptr) -> bool { return false; }
#endif
struct TabScale { float x = 0, y = 0, scale = 0; };   // units of the window -> pixels
auto TabFrameOf() -> TabScale {   // from a text whose place and width we know
	static const std::size_t at = TabIndex("StrengthTitle");
	const auto& w = TabW[at];
	D2RL::Widgets::ScreenRect r {};
	if (!w.placed || w.r.w <= 0 || widgets->getWidgetScreenRect(Ctx, w.h, &r) != D2RL::Widgets::Result::Success || r.width < 10) return {};
	const float scale = r.width / static_cast<float>(w.r.w);
	return {r.x - static_cast<float>(w.r.x) * scale, r.y - static_cast<float>(w.r.y) * scale, scale};
}
// Pointer and focus together. widget None = only the pointer. false = nothing has changed
auto TabPoint(float x, float y, WH widget) -> bool {
	const auto f = TabFrameOf();
	if (f.scale <= 0 || !TabMove({f.x + x * f.scale, f.y + y * f.scale})) return false;
	TabAnswer = widget != None ? static_cast<int>(widgets->focusWidget(Ctx, widget)) : -1;
	std::lock_guard<std::mutex> guard(TabLock);
	TabPresses.Put();
	return true;
}
auto TabMarkRect() -> CP::Rect { return TabS.view.Marked() != nullptr ? CP::RowRect(TabS.look, TabS.view, TabS.view.mark.col, TabS.view.mark.row) : CP::Rect {}; }
void TabTake() {   // to the marked row
	TabTook = TabMs();
	if (TabS.view.Marked() == nullptr) return;              // an empty page: the mark is ours all the same, a button on the left leads out
	const auto r = TabMarkRect();
	if (!TabPoint(static_cast<float>(r.x + r.w / 2), static_cast<float>(r.y + r.h / 2), TabGo().h)) return;
	TabPointed = r;
	TabReadFocus();
}
void TabRedraw() {
	TabS.ours = TabInside;
	if (!TabOurs()) return;
	TabS.hint = CP::HintLine(TabS.look, TabWhere(), TabBook() && TabS.view.Most() > 0, TabS.details, TabS.signs);
	(void)TabDraw();
	TabTip();
}
void TabEnter(const char* how) {
	if (!TabBook()) return;
	if (!TabInside) TabSay(std::string("the focus goes to the book (") + how + "), it was on " + (TabFocusOn.empty() ? "nothing" : TabFocusOn) + ".");
	TabInside = true;
	TabOut = false;
	TabS.view.ScrollBy(0);                                  // the mark is on a row that is seen
	TabRedraw();
	TabTake();
}
auto TabPlus() -> std::vector<std::string> {   // the plus buttons that are there
	std::vector<std::string> there;
	std::int32_t points = 0;
	TabPoints = SkorbisPlayerStat(4, points) ? points : -1;   // statpts; -1 = can not be read
	if (TabPoints == 0) return there;
	WH root = None, group = None;
	if (widgets->findPanel(Ctx, TabPanel, &root) != D2RL::Widgets::Result::Success || widgets->findWidget(Ctx, root, "LevelUpInfo", &group) != D2RL::Widgets::Result::Success || !TabVisible(group)) return there;
	for (std::size_t i = 0; i < std::size(CP::Game); ++i) if (CP::Game[i].of == CP::Of::Plus && TabVisible(TabW[i].h)) there.push_back(CP::Game[i].path);
	return there;
}
auto TabToGame(const CP::Moved& to) -> bool {   // pointer and focus to a plus button or a name of the game
	const auto& w = TabW[static_cast<std::size_t>(&to - CP::Game)];
	const bool  button = to.of == CP::Of::Plus;
	WH          widget = button ? w.h : None;
	if (!button && widgets->findWidget(Ctx, w.h, "Tooltip", &widget) != D2RL::Widgets::Result::Success) widget = None;
	return TabPoint(static_cast<float>(w.r.x + (button ? 53 : w.r.w / 2)), static_cast<float>(CP::MiddleOf(to, TabS.look, true)), widget);
}
void TabName(int way) {   // up or down on the game's values, the focus is where the pointer is
	CP::Point  at;
	const auto f = TabFrameOf();
	if (TabWhere() != CP::Where::Game || !TabBook() || f.scale <= 0 || !TabPointer(&at)) return;
	if (const auto* to = CP::NextName(TabS.look, static_cast<int>(std::lround((at.y - f.y) / f.scale)), way); to != nullptr && TabToGame(*to)) TabReadFocus();
}
void TabLeave(int y, bool calm) {   // y = the height it leaves at. Out of the book: a plus button, else a value of the game (calm: a place where nothing is, the page Stats has values everywhere)
	const auto  plus = TabPlus();
	const auto* to   = plus.empty() && calm ? nullptr : CP::LeaveTo(TabS.look, y, plus);
	TabInside = false;
	TabOut    = true;
	TabDirty  = true;
	const bool went = to != nullptr ? TabToGame(*to) : TabPoint(CP::Calm.x, CP::Calm.y, None);
	TabReadFocus();
	TabSay(std::string("out of the book, to ") + (to != nullptr ? to->path : "a place where nothing is") + (went ? "" : " (the pointer can not be moved now)") + ", points " + std::to_string(TabPoints) + ".");
}

// ---- on and off ----------------------------------------------------------------------------------------------------------------------------------
void TabPublish(bool live) {
	std::lock_guard<std::mutex> guard(TabLock);
	TabNow = {live, TabOn && TabBook(), TabOn && TabBook() && TabS.view.Most() > 0, TabWhere()};
	if (!live) TabPresses.Stop();
	TabFast.store(TabOn);
}
void TabHome() {   // the game's go home, ours are hidden
	TabS         = {};
	TabS.view.lines = &TabLines;
	TabLines.clear();
	TabInside    = TabOut = false;
	TabFirst     = 0;
	for (auto& w : TabW) if (w.game) w.placed = false;      // every one, also what the game wrote since the last look
	const bool ok = TabDraw();
	if (!TabW.empty() && TabOurs()) (void)widgets->setTooltipText(Ctx, TabGo().h, "");
	TabAway = !ok;
}
void TabOff(const char* why) {
	if (!TabOn) return;
	TabOn = false;
	if (TabKeep && SkorbisCfg(Sect, "open_at", "all") == "last") (void)SkorbisCfgSet(Sect, "last", FilterKey(TabFilter()));
	TabKeep = false;
	TabHome();
	TabLeads.store(false);
	TabRightY.store(0);
	TabPublish(false);
	Log(std::string("controller: the tab is the game's again (") + why + (!TabAway ? ")." : TabOurs() ? "; not everything could be put back, the next opening does it)." : "; the window is gone already, nothing was touched)."));
}
void TabSigns() {
	const auto sign = [](D2RL::Input::ControllerButton b, const char* fallback) -> std::string {
		char t[128] {};
		std::uint32_t need = 0;
		return widgets->getGlyphText(Ctx, b, t, sizeof(t), &need) == D2RL::Widgets::Result::Success && t[0] != 0 ? t : fallback;
	};
	using B = D2RL::Input::ControllerButton;
	const CP::Signs now {sign(B::LeftTrigger, "LT"), sign(B::RightTrigger, "RT"), sign(B::RightStick, "RS"), sign(B::A, "A"), sign(B::B, "B")};
	auto& s = TabS.signs;
	if (now.lt != s.lt || now.rt != s.rt || now.rs != s.rs || now.a != s.a || now.b != s.b) { s = now; TabDirty = true; }
}
void TabStart(WH root, CP::Look look, const char* when) {
	std::string what;
	const bool again = TabMs() < TabTry;                    // the game builds the window for the controller a moment after it says so
	if (again && !TabOurs()) return;
	if (!TabLookup(root, what)) {
		if (again) return;
		TabBad = std::to_string(TabMissing) + " of " + std::to_string(TabMissing + TabFound) + " widgets are missing, the first is " + what;
		static int told = 0;
		if (told++ < 3) Log("controller: the tab stays the game's, " + TabBad + ". Is the data mod's \"Character window\" on and as new as the plugin?");
		return;
	}
	if (!TabKnown(what)) {
		if (again) return;
		TabBad = "widgets of the game stand somewhere else: " + what;
		Log("controller: the tab stays the game's, " + TabBad + ".");
		return;
	}
	TabS      = {};
	TabS.look = look;
	TabS.details = TabDetails;
	if (look == CP::Look::Column) {
		const std::string at = SkorbisCfg(Sect, "open_at", "all");
		TabS.page = TabPageOf(FilterFromKey(at == "last" ? SkorbisCfg(Sect, "last", "all") : at));
	}
	TabS.filter = FilterName(TabFilter());
	TabOn = TabAway = true;
	TabKeep = false;
	TabTries = TabHeld = 0;
	TabPointed = {};
	TabMoved = 0;
	TabSigns();
	TabRead(true);
	TabReadFocus();
	const auto plus = TabPlus();
	TabInside = look == CP::Look::Column && plus.empty() && TabPoints <= 0;   // with points the focus stays on the plus buttons, also when they are not there yet
	TabGrab   = TabInside ? TabMs() + 1000 : 0;             // the game takes the focus away once more right after the opening
	TabFirst  = !TabInside && TabPoints != 0 ? TabMs() + 1000 : 0;
	TabValues = TabTick = TabMs();
	TabRedraw();
	if (TabInside) TabTake();
	Log(std::string("controller: tab ") + when + ", look " + TabLookName(look) + ", " + (look == CP::Look::Column ? "filter " + TabS.filter : std::string("page ") + CP::PageNames[TabS.page]) + ", " + std::to_string(TabFound)
		+ " widgets, " + std::to_string(TabLines.size()) + " lines, points " + std::to_string(TabPoints) + ", focus on " + (TabFocusOn.empty() ? "nothing" : TabFocusOn) + ".");
}

// ---- buttons ---------------------------------------------------------------------------------------------------------------------------------------
void TabTurn(int step) {
	const int to = CP::Turn(TabS.page, step, TabS.look);
	if (to == TabS.page) return;
	const auto from = TabMarkRect();
	TabS.page   = to;
	TabS.filter = FilterName(TabFilter());
	TabKeep     = TabS.look == CP::Look::Column;
	TabRead(true);
	if (TabBook()) { TabGrab = TabMs() + 300; TabEnter("LT, RT"); return; }
	TabRedraw();
	TabLeave(from.y + from.h / 2, true);
}
void TabStep(int way, bool held) {
	if (!TabInside) return;
	if (TabS.view.Step(way)) { TabRedraw(); TabTake(); return; }
	const auto from = TabMarkRect();
	if (!held) TabLeave(from.y + from.h / 2, false);                             // a held way ends at the edge
}
void TabDo(const TabDone& d) {
	TabGrab  = TabFirst = 0;
	TabTries = 0;
	switch (d.act) {
	case CP::Act::Back:    TabTurn(-1); break;
	case CP::Act::Next:    TabTurn(1); break;
	case CP::Act::Take:    TabEnter("D-pad"); break;
	case CP::Act::Step:    TabStep(d.way, false); break;
	case CP::Act::Name:    TabName(d.way); break;
	case CP::Act::Details: if (TabInside) { TabS.details = TabDetails = !TabDetails; TabRedraw(); } break;
	default: break;
	}
}
auto TabLive() -> bool { return TabOn && TabCover[0] == 0; }
void __cdecl TabHandle(const D2RL::PluginContext*, void*) noexcept {
	TabHandles.store(false);
	try {
		std::vector<TabDone> now;
		{ std::lock_guard<std::mutex> guard(TabLock); now.swap(TabQueue); }
		if (!TabLive() || TabGone.load() || !TabPanelThere(TabPanel)) return;
		TabReadFocus();
		for (const auto& d : now) TabDo(d);
		if (TabDirty) TabRedraw();
		TabPublish(true);
	} catch (...) {}
}
auto TabInput(const D2RL::Input::InputEvent& e) -> bool {   // the listener. true = the game does not get it
	using namespace D2RL::Input;
	using Kind = CP::Presses::Kind;
	CP::Presses::Answer answer;
	{
		std::lock_guard<std::mutex> guard(TabLock);
		if (TabNow.live && (e.kind != InputEventKind::Axis || e.axisX * e.axisX + e.axisY * e.axisY > 0.0025F)) TabUsed.store(TabMs());
		switch (e.kind) {
		case InputEventKind::Axis:
			switch (static_cast<ControllerAxis>(e.code)) {
			case ControllerAxis::LeftStick:
				TabLeftX.store(e.axisX);
				TabLeftY.store(e.axisY);
				answer = TabPresses.Stick(e.axisX, e.axisY, TabNow);
				TabLeads.store(TabPresses.Stick() == CP::Presses::Owner::Led);
				break;
			case ControllerAxis::RightStick:
				answer.ours = TabPresses.RightStick(e.axisX, e.axisY, TabNow);
				TabRightY.store(TabPresses.Scrolls() ? e.axisY : 0);
				break;
			case ControllerAxis::LeftTrigger:  answer.ours = TabPresses.Trigger(false, e.axisX, TabNow); break;
			case ControllerAxis::RightTrigger: answer.ours = TabPresses.Trigger(true, e.axisX, TabNow); break;
			default: break;
			}
			break;
		case InputEventKind::Down:   answer = TabPresses.Press(Kind::Down, e.code, e.remap, TabNow); break;
		case InputEventKind::Repeat: answer = TabPresses.Press(Kind::Repeat, e.code, 0, TabNow); break;
		case InputEventKind::Up:
		case InputEventKind::Cancel: answer = TabPresses.Press(Kind::Up, e.code, 0, TabNow); break;
		default: break;
		}
		if (answer.act != CP::Act::Game && answer.act != CP::Act::Nothing && TabQueue.size() < 16) TabQueue.push_back({answer.act, answer.way});
	}
	if (answer.act != CP::Act::Game && answer.act != CP::Act::Nothing && !TabHandles.exchange(true) && threads->runOnUiThread(Ctx, TabHandle, nullptr) != D2RL::Threads::Result::Success) TabHandles.store(false);
	return answer.ours;
}

// ---- the clock --------------------------------------------------------------------------------------------------------------------------------------
auto TabCovered(std::uint32_t flags) -> const char* {   // something lies over the window: nothing is ours then
	if ((flags & (D2RL::Panels::UiChatOpen | D2RL::Panels::UiTextEntryActive)) != 0) return "a text box";
	if ((flags & (D2RL::Panels::UiNpcDialogOpen | D2RL::Panels::UiPauseMenuOpen)) != 0) return "a menu";
	for (const char* name : {"SettingsPanel", "D2RLoaderSettingsPanel", "ConfirmationModal", "DismissableModal", "TextInputModal", "DropGoldModal", "ButtonBindingModal", "ControllerReconnectPanel", "YouDiedModal",
		"PauseLayout", "PauseLayoutGarden", "skorbis-ingame-wiki/SkorbisWiki"}) if (TabPanelThere(name)) return name;
	return "";
}
void TabFollow(Ms now) {   // a push of the stick that is not ours to step with: the mark is where the pointer is
	bool moves = false;
	{ std::lock_guard<std::mutex> guard(TabLock); moves = TabPresses.Moves(); }
	if (moves) { TabMoved = now; TabFirst = 0; }
	const bool under = now - TabMoved < 150;                // the last picture of a push counts too
	if (under && TabBook()) {
		CP::Point at;
		const auto f = TabFrameOf();
		if (f.scale <= 0 || !TabPointer(&at)) return;
		const auto on = CP::At(TabS.look, TabS.view, (at.x - f.x) / f.scale, (at.y - f.y) / f.scale);
		if (on.in) {
			if (!TabInside) TabSay("the stick led into the book.");
			if (!TabInside || TabS.view.mark != on.mark) {
				TabInside = true;
				TabOut = false;
				TabS.view.mark = on.mark;
				TabRedraw();
				TabAnswer = static_cast<int>(widgets->focusWidget(Ctx, TabGo().h));   // the pointer is on it already
			}
			TabPointed = TabMarkRect();
		} else if (TabInside) { TabInside = false; TabOut = TabDirty = true; TabSay("the stick led out of the book."); }
		return;
	}
	if (!TabInside) {
		if (now < TabFirst && TabHas != CP::Where::Plus && now - TabTook >= 100) {
			TabTook = now;
			if (const auto plus = TabPlus(); !plus.empty()) if (const auto* to = CP::LeaveTo(TabS.look, 0, plus); to != nullptr && TabToGame(*to)) TabReadFocus();   // the topmost
		}
		static int seen = 0;                                    // the game itself led to our button. For a moment only when its pointer just passes
		seen = TabHas == CP::Where::Ours && TabBook() ? seen + 1 : 0;
		if (seen >= 8) { seen = 0; TabEnter("the game led here"); }
		return;
	}
	const bool lost = TabHas != CP::Where::Ours, moved = TabMarkRect() != TabPointed;
	if (now - TabTook < (moved ? 0 : 100) || (!lost && !moved)) return;
	if (now < TabGrab || moved) TabTake();
	else if (now - TabUsed.load() < 1000 && TabTries < 5) { ++TabTries; TabTake(); }   // not when the mouse took the pointer away
}
void TabHolds(Ms now) {   // the way that is held, the right stick
	int way = 0;
	{ std::lock_guard<std::mutex> guard(TabLock); way = TabPresses.Way(); }
	const float right = TabRightY.load();
	if (way != 0 || right != 0 || TabLeads.load()) {                           // the end of a press can get lost while the game is in the back
		D2RL::Input::ControllerState s {};
		s.structSize = D2RL::Input::ControllerStateSize;
		const bool read = Input != nullptr && D2RL::HasInputServiceField(Input, D2RL::InputServiceGetControllerStateFieldEnd) && Input->getControllerState(Ctx, D2RL::Input::ControllerView::Device, &s) == D2RL::Input::Result::Success;
		const bool rest = read && (s.held & CP::PadWays) == 0 && s.leftX * s.leftX + s.leftY * s.leftY < 0.0025F && s.rightY * s.rightY < 0.0025F;
		if (!rest) TabRestAt = now;
		else if (now - TabRestAt > 200) { std::lock_guard<std::mutex> guard(TabLock); TabPresses.Stop(); TabRightY.store(0); TabLeads.store(false); way = 0; }
	} else TabRestAt = now;
	if (way != TabHeld) { TabHeld = way; TabHeldAt = now + 400; }
	else if (way != 0 && now >= TabHeldAt) {
		TabHeldAt = now + (TabInside ? 80 : 200);
		if (TabInside) TabStep(way, true); else if (way == StashPad::Up || way == StashPad::Down) TabName(way);   // the left that led out may still be held
	}
	const int rows = TabScroll.Rows(right, static_cast<int>((std::min)(now - TabTick, Ms {100})));
	if (rows == 0 || !TabBook()) return;
	const int before = TabS.view.scroll;
	TabS.view.ScrollBy(rows);
	if (TabS.view.scroll != before) { TabGrab = 0; TabDirty = true; }
}
void TabPoll() {
	const auto look = TabMode();
	const Ms   now  = TabMs();
	WH root = None;
	const bool open = TabLacks.empty() && widgets->findPanel(Ctx, TabPanel, &root) == D2RL::Widgets::Result::Success && TabThere(root);
	if (!open) {
		if (TabOn) TabOff("closed");
		TabSeen = false;
		TabBad.clear();
		return;
	}
	const bool first = !std::exchange(TabSeen, true);
	D2RL::Panels::UiState ui {};
	ui.structSize = D2RL::Panels::UiStateSize;
	const bool pad = TabPanels->getUiState(Ctx, &ui) == D2RL::Panels::Result::Success && (ui.flags & D2RL::Panels::UiControllerInput) != 0;
	static bool padWas = false;
	if (first || pad != padWas) { TabTry = now + 1000; TabBad.clear(); }
	padWas = pad;
	if (TabOn && !TabOurs()) TabOff("another window");
	if (look == CP::Look::Off || !pad) {
		if (TabOn) TabOff(pad ? "switched off" : "mouse and keyboard");
		else if (first && pad && TabAway) {                     // left behind by a window that was gone before it could be put back
			std::string what;
			if (TabLookup(root, what)) TabHome();
		}
		return;
	}
	if (first) TabAdv = TabPanelThere("AdvancedStatsPanel");   // it can say so long after it was closed
	const bool was = TabOn;
	if (TabOn && TabS.look != look) TabOff("another look");
	if (!TabOn) {
		if (!TabBad.empty()) return;
		if (!WikiPadListens()) {
			TabBad = "the loader took no controller listener";
			Log("controller: the tab stays the game's, " + TabBad + ".");
			return;
		}
		if (!was && !TabAdv && TabPanelThere("AdvancedStatsPanel")) return;   // switched on under the game's own Advanced Stats: when that is closed
		TabStart(root, look, first ? "open" : "switched on");
		if (!TabOn) return;
	}
	const char* cover = TabCovered(ui.flags);
	if ((cover[0] == 0) != (TabCover[0] == 0)) TabSay(cover[0] == 0 ? "nothing over the tab any more." : std::string("over the tab: ") + cover + ".");
	TabCover = cover;
	TabReadFocus();
	const auto where = TabWhere();
	if (TabLive()) {
		TabHolds(now);
		TabFollow(now);
	}
	TabTick = now;
	if (now - TabValues >= 250) {
		TabValues = now;
		TabRead(false);
		TabMend();
		TabSigns();
	}
	static auto shown = CP::Where::None;
	if (TabDirty || where != shown || TabWhere() != shown) TabRedraw(); else TabTip();
	shown = TabWhere();
	TabPublish(TabLive());
}
void __cdecl TabPollUi(const D2RL::PluginContext*, void*) noexcept {
	TabPolls.store(false);
	if (TabGone.load()) return;
	try { TabPoll(); } catch (...) {}
}
void __cdecl TabLeadUi(const D2RL::PluginContext*, void*) noexcept {   // every picture while we lead a push
	TabLeadQueued.store(false);
	if (TabGone.load() || !TabLive() || !TabLeads.load()) return;
	CP::Point at, to;
	float     height = 0;
	const Ms  now = TabMs();
	if (now - TabLed > 200) TabLead.Stop();                 // another push
	TabLed = now;
	if (TabPointer(&at, &height) && TabLead.Step(TabLeftX.load(), TabLeftY.load(), at, height, now, &to)) (void)TabMove(to);
}
void TabFrame() {   // every picture, not the UI thread
	if (TabGone.load() || !TabLacks.empty()) return;
	static Ms last = 0;
	const Ms  now  = TabMs();
	if (TabLeads.load() && !TabLeadQueued.exchange(true) && threads->runOnUiThread(Ctx, TabLeadUi, nullptr) != D2RL::Threads::Result::Success) TabLeadQueued.store(false);
	if (now - last < (TabFast.load() || now < TabHurry.load() ? 30 : 150) || TabPolls.exchange(true)) return;
	last = now;
	if (threads->runOnUiThread(Ctx, TabPollUi, nullptr) != D2RL::Threads::Result::Success) TabPolls.store(false);
}

// ---- start, end, console ------------------------------------------------------------------------------------------------------------------------------
void TabInit() {
	TabS.view.lines = &TabLines;
	if (Ctx->QueryService(&TabPanels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(TabPanels, D2RL::PanelServiceGetUiStateFieldEnd)) TabLacks = "the state of the windows";
	else if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetGlyphTextFieldEnd)) TabLacks = "the focus and the signs of the buttons";
	if (!TabLacks.empty()) Log("controller: the Character window stays the game's, this D2RLoader lacks " + TabLacks + ".");
}
void TabUnload() noexcept {
	TabGone.store(true);
	try { if (TabOn) TabOff("the plugin ends"); } catch (...) {}
}
auto TabStatus(bool more) -> std::vector<std::string> {
	std::vector<std::string> out;
	const auto look = TabMode();
	out.push_back(std::string("skbook controller: tab ") + (TabSeen ? "open" : "closed") + ", " + (TabOn ? "ours" : "the game's") + ", look " + TabLookName(look)
		+ (TabOn ? std::string(", ") + (TabS.look == CP::Look::Column ? "filter " + TabS.filter : std::string("page ") + CP::PageNames[TabS.page]) + ", " + (TabInside ? "in the book" : "not in the book") + ", focus on " + (TabFocusOn.empty() ? "nothing" : TabFocusOn) : std::string())
		+ ", widgets " + std::to_string(TabFound) + " (" + std::to_string(TabMissing) + " missing)" + (TabLacks.empty() ? "" : ", the loader lacks " + TabLacks) + (TabBad.empty() ? "" : ", " + TabBad));
	if (!more) return out;
	const auto& v = TabS.view;
	const auto  f = TabOn ? TabFrameOf() : TabScale {};
	char line[400];
	std::snprintf(line, sizeof(line), "skbook controller: listener %s, over it: %s, %zu lines, columns %d + %d, mark %d / %d, scroll %d of %d, details %s, points %d, last focus answer %d, put back %d times, window at %.0f, %.0f, scale %.3f",
		WikiPadListens() ? "yes" : "NO", TabCover[0] != 0 ? TabCover : "nothing", TabLines.size(), v.Size(0), v.Size(1), v.mark.col, v.mark.row, v.scroll, v.Most(), TabS.details ? "on" : "off", TabPoints, TabAnswer, TabMended,
		static_cast<double>(f.x), static_cast<double>(f.y), static_cast<double>(f.scale));
	out.push_back(line);
	if (const auto* l = v.Marked(); l != nullptr) out.push_back("skbook controller: marked: " + l->text + " = " + l->value);
	return out;
}
