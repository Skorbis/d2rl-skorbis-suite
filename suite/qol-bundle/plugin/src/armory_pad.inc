// The Armory window with a controller (part of armory_window.cpp; rules without the game: armory_pad.h; layout: mod.js armoryPad).
//   Row      It opens from the stash with View, or with its key, in the game's frame with the inventory beside it: armory_pad_row.inc. It is no tab of the game's
//            row of windows (Skorbis: it belongs to the stash).
//   Focus    SkaPadGo (with SkaPadGo2, so that a way the game holds has somewhere to go), a button over the whole plate that shows nothing, has the game's focus. While it has it (or nobody does), the D-pad, the left
//            stick and the buttons are ours and our own mark moves: at the edge the game would drink the potion of that way. From the last place on
//            the right we give the focus to the inventory ourselves; from there the game's own way to the left comes back.
//   Pointer  The game gives the focus to what lies under its pointer (not seen with a controller) in the next picture, so a focus alone does not last:
//            wherever we give it to, the pointer goes there too (PadPoint). Focus on nothing = nothing works any more, so it is always brought back.
//            The left stick has a place of its own in the game, that is why Lead (armory_pad.h) follows after every way in.
//   Buttons  armory_pad.h. X, LT and RT do the same while the inventory beside the window has the focus: with X the game would drop the item there.
//            While a question, the small menu or the window for a name is up every button is ours.
//   Input    the place Pad of the listener in first_clicks.cpp, only while the window is open and until the last button we took is let go. The listener
//            only queues, everything else runs on the UI thread. What moves items is Start and Answer of the mouse, there is no second way.
//   Stash    It opens in the place of the stash, or without one. The stash still counts as open while the player stands where it was open with a controller.

void PadPublish();
void PadAloneEnds(bool frame);   // the next three: armory_pad_row.inc
void PadRowPoll();
void PadGoOn();
void PadOpen();
auto __cdecl PadInput(const D2RL::PluginContext*, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult;

std::string                    PadOff = "not started";    // empty = with a controller its own window opens
bool                           PadListening = false;
Pad::Focus                     PadHas = Pad::Focus::None;
Pad::Side                      PadIsOn = Pad::Side::None;   // the same look: which window
std::string                    PadPanelOn, PadPartOn;     // the panel and the part with the focus
std::array<std::string, Pages> PadMarks;                  // the place with the mark, of each page
int                            PadGrab = 0;               // so many polls more our side is given the focus
unsigned                       PadAnswer = 0;             // the last answer to that
Clock::time_point              AskSince {}, PadTextUntil {};
std::string                    PadText;                   // a line of our own in the note
Clock::time_point              PadSince {}, PadCloseAt {};   // open since; then the game should have closed all
int                            PadDrawn = 0;              // ms of the first drawing
bool                           PadSeen = false;   // the line about this opening is in the log
Pad::Place                     PadStash;                  // where the stash was open. unit 0 = nowhere
bool                           PadStashOnly = false;      // with only the Chronicle tab
const D2RL::UnitService*       PadUnits = nullptr;
struct PadSpot { std::string panel, part; int column = -1, row = -1; };   // of the inventory; a cell only for "grid". panel empty = the one that is there
struct { std::vector<PadSpot> list; std::size_t next = 0; bool on = false, seen = false; } PadWayIn;   // tried one after the other. seen = the focus was there at once
PadSpot                        PadWentTo;                 // the place that was tried last
PadSpot                        PadBeside;                 // where the focus was in the inventory the last time
bool                           PadReturn = false;         // something is asked that was asked from there: it goes back afterwards

std::mutex      PadLock;                                  // the next three: the input listener reads them
Pad::Presses    PadPresses;
Pad::Situation  PadNow;
Pad::Lead       PadLead;                                  // UI thread: the pointer was put into the inventory and the game does not know that place yet
Pad::Glide      PadGlide;                                 // UI thread: our focus does not count, it only passes
std::atomic_bool PadLeads {false}, PadLedQueued {false};  // a push that we lead is held: PadFollow with every picture
Pad::Point      PadPush;                                  // the stick, from the last event
Pad::Watch      PadWatch;                                 // UI thread, as everything of the focus
struct PadDone { Pad::Act act; int way; Clock::time_point at; Pad::Over over; };   // over = what stood over the page when it was pressed
std::vector<PadDone> PadQueue;
std::atomic_bool     PadQueued {false}, PadPressed {false};   // PadPressed: the player did something since the window opened
std::atomic<std::int64_t> PadUsedAt {0};                  // when the controller was used the last time, ms. A mouse that only moves keeps the look for a controller: nobody may pull it back then
auto PadMs() -> std::int64_t { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count(); }
auto PadInUse() -> bool { return PadMs() - PadUsedAt.load() < 1000; }

auto PadMark() -> std::string& { return PadMarks[static_cast<std::size_t>(Now.page)]; }
int          PadMenu = -1;                                // the marked line of "Rename / Delete", -1 = closed
bool         PadAlone = false;                            // opened from the stash, not as a tab: armory_pad_row.inc
int          PadNameAt = 0;                                 // the marked place of the window for a name
Pad::Capital PadCapital = Pad::Capital::Auto;
auto PadOver() -> Pad::Over { return Now.ask != Ask::None ? Pad::Over::Question : Naming.Open() ? Pad::Over::Name : PadMenu >= 0 ? Pad::Over::Menu : Pad::Over::Nothing; }

Box         PadAt;                                        // where the mark stands, and whose text shows there: made with every drawing
std::string PadPart;
auto PadAsking() -> bool { return !Pad::ItemsShow(PadOver()); }
auto MarkShows() -> bool { return PadHas == Pad::Focus::Ours && PadOver() == Pad::Over::Nothing; }   // the mark can be seen
auto PadUnder() -> std::string { return MarkShows() ? PadPart : std::string(); }
auto PadPlace() -> Box { return PadAt; }
void PadFind(const View& view) {                          // the items of the page are known, a new look can have changed the places
	PadMark() = Pad::Keep(Now, view, PadMark());
	PadAt     = Pad::BoxOf(Now, view, PadMark(), Window);
	PadPart   = Pad::PartOf(PadMark(), PadAt, Spots);
}
void PadSay(const char* text) {
	PadText      = text;
	PadTextUntil = Clock::now() + std::chrono::seconds(6);
}
void PadSays(View& view) {
	Pad::Words(view);
	if (Clock::now() >= PadTextUntil) return;
	view.message = PadText;
	view.good    = true;
	Now.message  = true;
}
void PadOut(const char* text) { if (!IdentifyNotice(text)) Tell(text); }   // the window is not there to say it

// ---- the game's windows ------------------------------------------------------------------------------------------------------------------------------------

auto ControllerNow() -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.flags & D2RL::Panels::UiControllerInput) != 0;
}
auto InventoryThere() -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.openStockPanels >> static_cast<std::uint32_t>(D2RL::Panels::StockPanel::PlayerInventory) & 1) != 0;
}
auto PauseThere() -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.flags & D2RL::Panels::UiPauseMenuOpen) != 0;
}
auto PlateThere() -> bool {   // the frame round both windows
	WH                   root = D2RL::Widgets::InvalidHandle, widget = D2RL::Widgets::InvalidHandle;
	D2RL::Widgets::State panel {}, part {};
	if (Widgets->findPanel(Ctx, "ControllerOverlay", &root) != WR::Success) return false;
	const bool there = Widgets->getWidgetState(Ctx, root, &panel) == WR::Success && panel.visible && Widgets->findWidget(Ctx, root, "Background", &widget) == WR::Success
		&& Widgets->getWidgetState(Ctx, widget, &part) == WR::Success && part.visible;
	if (widget != D2RL::Widgets::InvalidHandle) (void)Widgets->releaseHandle(Ctx, widget);
	(void)Widgets->releaseHandle(Ctx, root);
	return there;
}
auto TheOne() -> D2RL::Panels::RegistrationHandle {
	if (IsOpen(PadPanel)) return PadPanel;
	if (IsOpen(Panel)) return Panel;
	return PadOff.empty() && ControllerNow() ? PadPanel : Panel;
}
auto PadMisfit(bool pad) -> bool {   // for 0.3 s now. The game closes the stash too when the player changes between mouse and controller
	static Clock::time_point since {};
	if (!PadOff.empty() || pad == ControllerNow() || (pad && HandFull())) { since = {}; return false; }
	if (since == Clock::time_point {}) since = Clock::now();
	if (Clock::now() - since < std::chrono::milliseconds(300)) return false;
	since = {};
	Ctx->LogInfo(pad ? "Armory window: closed, the game changed to mouse and keyboard" : "Armory window: closed, the game changed to the controller");
	return true;
}
void PadRefused(const char* why) {
	PadOff = why;
	Ctx->LogInfo(("Armory window: with a controller the one for the mouse opens (" + PadOff + ")").c_str());
}
auto PadStatus() -> std::string { return PadOff.empty() ? ", a window for the controller" : ", no window for the controller (" + PadOff + ")"; }

// ---- the place of the stash --------------------------------------------------------------------------------------------------------------------------------

auto PadHere() -> Pad::Place {
	Pad::Place       here;
	D2RL::UnitHandle me = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo info {};
	info.structSize = D2RL::Units::UnitInfoSize;
	if (!GameNumber(here.game) || PadUnits == nullptr || PadUnits->getLocalPlayer(Ctx, &me) != D2RL::Units::Result::Success || PadUnits->getUnitInfo(Ctx, me, &info) != D2RL::Units::Result::Success) return {};
	here.unit  = me;
	here.x     = info.x;
	here.y     = info.y;
	here.level = info.levelId;
	return here;
}
void PadStashPoll() {   // open or closed: ten times a second
	static int only = 0;   // so many polls more a stash that had only the Chronicle tab counts as that: while it closes, it looks like the whole one for a moment
	if (StashThere()) {
		only = StashChronicleOnly() ? 4 : (std::max)(0, only - 1);
		if (!PadOff.empty() || !ControllerNow()) return;
		PadStash     = PadHere();
		PadStashOnly = only > 0;
		return;
	}
	only = 0;
	if (PadStash.unit != 0 && !Pad::Near(PadStash, PadHere())) {   // gone: coming back does not count
		PadStash = {};
		if (Open.load() && OnPad.load()) AtStash(false);
	}
}

// ---- the focus ---------------------------------------------------------------------------------------------------------------------------------------------

auto PadFocusOn() -> std::string { return PadPanelOn.empty() ? "nothing" : PadPanelOn + " | " + PadPartOn; }
auto PadWho(const D2RL::Widgets::UiFocus& f) -> Pad::Focus {
	if ((f.focused.flags & D2RL::Widgets::FocusPresent) == 0) return Pad::Focus::None;
	if (std::strstr(f.focused.panelName, "ArmoryPad") != nullptr || std::strstr(f.focused.widgetName, "SkaPadGo") != nullptr) return Pad::Focus::Ours;
	return (f.focused.flags & D2RL::Widgets::FocusItemSlot) != 0 && f.focused.item != D2RL::InvalidUnitHandle ? Pad::Focus::Item : Pad::Focus::Other;
}
auto PadSide(const D2RL::Widgets::UiFocus& f) -> Pad::Side {
	const auto who = PadWho(f);
	if (who == Pad::Focus::None) return Pad::Side::None;
	if (who == Pad::Focus::Ours) return Pad::Side::Ours;
	const std::string_view panel = f.focused.panelName;
	return panel.rfind("PlayerInventory", 0) == 0 ? Pad::Side::Inventory : panel.rfind("ControllerOverlay", 0) == 0 ? Pad::Side::Tabs : Pad::Side::Else;
}
auto PadSpotOf(const D2RL::Widgets::UiFocus& f) -> PadSpot {   // the place in the inventory that has the focus
	const std::string part = f.focused.widgetName;
	const bool        cell = (part == "grid" || part.ends_with("/grid")) && (f.focused.flags & D2RL::Widgets::FocusItemSlot) != 0;
	return {f.focused.panelName, part.substr(part.rfind('/') + 1), cell ? static_cast<int>(f.focused.place.x) : -1, cell ? static_cast<int>(f.focused.place.y) : -1};
}
void PadReadFocus() {
	D2RL::Widgets::UiFocus f {};
	f.structSize = D2RL::Widgets::UiFocusSize;
	PadHas  = Pad::Focus::None;
	PadIsOn = Pad::Side::None;
	PadPanelOn.clear();
	PadPartOn.clear();
	if (Widgets->getUiFocus(Ctx, &f) != WR::Success || (f.focused.flags & D2RL::Widgets::FocusPresent) == 0) return;
	PadPanelOn = f.focused.panelName;
	PadPartOn  = f.focused.widgetName;
	PadHas  = PadWho(f);
	PadIsOn = PadSide(f);
	if (PadIsOn == Pad::Side::Ours && PadGlide.On(PadMs())) {   // on its way through
		PadHas  = Pad::Focus::Other;
		PadIsOn = Pad::Side::Inventory;
		return;
	}
	PadWatch.Seen(PadIsOn);
	if (PadIsOn != Pad::Side::Inventory) return;
	PadBeside = PadSpotOf(f);
}

// The game's window, when the pointer may be moved: ours is open, the controller is in use, the game is in front
auto PadGameWindow() -> HWND {
	if (!Open.load() || !OnPad.load() || !ControllerNow()) return nullptr;
	const HWND window  = GetForegroundWindow();
	DWORD      process = 0;
	if (window == nullptr || GetWindowThreadProcessId(window, &process) == 0 || process != GetCurrentProcessId()) return nullptr;
	return window;
}
auto PadAreaOf(WH widget, Pad::Area* out) -> bool {
	D2RL::Widgets::ScreenRect r {};
	if (widget == D2RL::Widgets::InvalidHandle || Widgets->getWidgetScreenRect(Ctx, widget, &r) != WR::Success || r.width < 2 || r.height < 2) return false;
	*out = {r.x, r.y, r.width, r.height};
	return true;
}
auto PadMove(const Pad::Point& at) -> bool {   // the only place that moves the pointer
	const HWND window = PadGameWindow();
	RECT       inside {};
	POINT      to {static_cast<LONG>(at.x), static_cast<LONG>(at.y)};
	return window != nullptr && GetClientRect(window, &inside) != 0 && PtInRect(&inside, to) != 0 && ClientToScreen(window, &to) != 0 && SetCursorPos(to.x, to.y) != 0;
}
// The only place that gives the focus: always with the pointer. false = neither of the two has changed
auto PadPoint(WH widget, const Pad::Point& at) -> bool {
	if (!PadMove(at)) return false;
	PadAnswer = static_cast<unsigned>(Widgets->focusWidget(Ctx, widget));
	return true;
}
auto PadPointer(Pad::Point* out) -> bool {   // where it is now
	const HWND window = PadGameWindow();
	POINT      at {};
	if (window == nullptr || GetCursorPos(&at) == 0 || ScreenToClient(window, &at) == 0) return false;
	*out = {static_cast<float>(at.x), static_cast<float>(at.y)};
	return true;
}
void PadTake() {   // to us
	const WH   go = Window.Handle("SkaPadGo");
	Pad::Area  area;
	Pad::Point now;
	if (!PadAreaOf(go, &area) || !PadPointer(&now)) return;
	if (PadHas == Pad::Focus::Ours && Pad::OnOurs(area, now)) return;
	if (!PadPoint(go, Pad::OurPoint(area))) return;
	PadLead.Clear();
	PadGlide.Clear();
	PadReadFocus();
}

// Into the inventory: the place where the focus was the last time, its cells, then the worn gear, until the game says that the focus is there and stays
void PadInside(const char* when) {
	static int told = 0;
	PadWayIn.on = false;
	if (told++ < 40) Ctx->LogInfo(("Armory pad: into the inventory at try " + std::to_string(PadWayIn.next) + " of " + std::to_string(PadWayIn.list.size()) + when + ", focus " + PadFocusOn()).c_str());
}
auto PadGoTo(const PadSpot& to) -> bool {   // pointer and focus to this place of the inventory. false = nothing has changed
	for (const char* panel : {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"}) {
		if (!to.panel.empty() && to.panel != panel) continue;
		WH        root = D2RL::Widgets::InvalidHandle, widget = D2RL::Widgets::InvalidHandle;
		bool      went = false;
		Pad::Area area;
		D2RL::Widgets::State state {};
		if (Widgets->findPanel(Ctx, panel, &root) != WR::Success) continue;
		if (Widgets->getWidgetState(Ctx, root, &state) == WR::Success && state.visible && Widgets->findWidget(Ctx, root, to.part.c_str(), &widget) == WR::Success) {
			if (PadAreaOf(widget, &area)) {
				const float mark = Whole.y + (static_cast<float>(PadAt.y) + static_cast<float>(PadAt.height) / 2) * Whole.width / static_cast<float>(PanelWidth);   // the first time: on the height of our mark
				const auto  at   = to.part != "grid" ? Pad::Middle(area) : to.column >= 0 ? Pad::CellAt(area, to.column, to.row) : Pad::CellAt(area, 0, Pad::RowAt(area, mark));
				went = PadPoint(widget, at);
				if (went) {
					std::lock_guard<std::mutex> guard(PadLock);
					PadLead.Put(PadPresses.Pushed());
					PadGlide.Clear();
				}
			}
			(void)Widgets->releaseHandle(Ctx, widget);
		}
		(void)Widgets->releaseHandle(Ctx, root);
		if (went) return true;
	}
	return false;
}
auto PadStick() -> Pad::Point {   // where the stick is now. The last event is not enough: with the game in the back the one of the middle can get lost
	D2RL::Input::ControllerState now {};
	now.structSize = D2RL::Input::ControllerStateSize;
	if (Input == nullptr || !D2RL::HasInputServiceField(Input, D2RL::InputServiceGetControllerStateFieldEnd) || Input->getControllerState(Ctx, D2RL::Input::ControllerView::Device, &now) != D2RL::Input::Result::Success) return PadPush;
	if ((now.valid & static_cast<std::uint32_t>(D2RL::Input::ControllerValue::LeftStick)) == 0) return {};   // no controller any more
	return {now.leftX, now.leftY};
}
void PadFollow() {   // with every picture while a push that we lead is held
	static int told = 0;
	RECT       inside {};
	Pad::Point now, to;
	const HWND window = PadGameWindow();
	if (!PadLead.On() || window == nullptr || GetClientRect(window, &inside) == 0 || !PadPointer(&now)) { PadLeads.store(false); return; }
	if (PadWayIn.on || PadOver() != Pad::Over::Nothing || PauseThere()) return;   // the way in is looked at first
	const auto stick = PadStick();
	const auto pushed = [](const Pad::Point& at) { return at.x * at.x + at.y * at.y >= 0.0025F; };
	if (PadLead.Rests(pushed(stick), pushed(PadPush), PadMs())) PadLeads.store(false);
	if (!PadLead.Step(stick.x, stick.y, now, static_cast<float>(inside.bottom), PadMs(), &to)) return;
	to = {std::clamp(to.x, 0.0F, static_cast<float>(inside.right - 1)), std::clamp(to.y, 0.0F, static_cast<float>(inside.bottom - 1))};
	if (!PadMove(to)) return;
	PadReadFocus();
	if (PadIsOn != Pad::Side::Ours) return;
	PadLead.Clear();   // she went out to us with it
	PadLeads.store(false);
	{
		std::lock_guard<std::mutex> guard(PadLock);
		PadNow.focus = PadHas;
	}
	if (told++ < 40) Ctx->LogInfo("Armory pad: the stick led out of the inventory, to the Armory");
}
void __cdecl PadFollowOnUi(const D2RL::PluginContext*, void*) noexcept {
	PadLedQueued.store(false);
	try {
		PadFollow();
	} catch (...) {
	}
}
void PadFrame() {   // every picture, not the UI thread
	if (PadLeads.load() && !PadLedQueued.exchange(true) && Threads->runOnUiThread(Ctx, PadFollowOnUi, nullptr) != D2RL::Threads::Result::Success) PadLedQueued.store(false);
}
void PadWayInOn() {
	auto&       way  = PadWayIn;
	const char* why  = "none of them took the focus";
	way.seen = false;
	while (way.on && way.next < way.list.size()) {
		if (PadGameWindow() == nullptr) { why = "the pointer can not be moved now"; break; }
		PadWentTo = way.list[way.next++];
		if (!PadGoTo(PadWentTo)) continue;
		PadReadFocus();
		way.seen = PadIsOn == Pad::Side::Inventory;
		return;   // the pointer counts from the next picture on: PadPoll looks if the focus is there then
	}
	if (!std::exchange(way.on, false)) return;
	static int told = 0;
	if (told++ < 40) Ctx->LogInfo(("Armory pad: not into the inventory, " + std::string(why) + " (" + std::to_string(way.next) + " of " + std::to_string(way.list.size()) + " tried, last answer " + std::to_string(PadAnswer) + ", focus " + PadFocusOn() + ")").c_str());
	PadTake();
}
void PadEnter() {
	PadWayIn = {};
	if (!PadBeside.part.empty()) PadWayIn.list.push_back(PadBeside);
	for (const char* part : {"grid", "slot_right_arm", "slot_head"}) PadWayIn.list.push_back({"", part});
	PadWayIn.on = true;
	PadWayInOn();
}
void PadBack() {   // the focus is on nothing
	static int told = 0;
	const bool beside = PadWatch.Beside() && InventoryThere();
	if (told++ < 40) Ctx->LogInfo((std::string("Armory pad: the focus was on nothing, back to ") + (beside ? "the inventory" : "the Armory")).c_str());
	if (beside) PadEnter(); else PadTake();
}
void PadAsked(bool asks) {   // something came up or went: the game's own item text would lie over it, so pointer and focus come to us as long as it is there
	if (asks) {
		if (PadIsOn != Pad::Side::Inventory && !PadWayIn.on) return;
		PadWayIn.on = false;
		PadReturn   = true;
		PadTake();
	} else if (std::exchange(PadReturn, false) && InventoryThere()) PadEnter();
}

// ---- drawing -----------------------------------------------------------------------------------------------------------------------------------------------

void PadDraw(const View& view) {
	const auto over = PadOver();
	Pad::Draw(over == Pad::Over::Name ? Pad::NameSpots()[static_cast<std::size_t>(PadNameAt)].at : MarkShows() ? PadAt : Box {}, Pad::LineFor(Now, view, PadHas, HandFull(), over, PadAlone), Window);
	Pad::DrawMenu(over == Pad::Over::Menu ? PadMenu : -1, view.tabs[static_cast<std::size_t>(Now.picked)].name, Window);
	Pad::DrawKeys(over == Pad::Over::Name, Pad::IsBig(PadCapital, Naming.text), Window);
}

// ---- open, closed ------------------------------------------------------------------------------------------------------------------------------------------

void PadCloseAll() {   // the inventory beside it too
	if (HandFull()) { PadSay("Put the item in your hand down first."); return; }
	(void)Panels->closePanel(Ctx, PadPanel);
	if (InventoryThere()) (void)Panels->closeStockPanel(Ctx, D2RL::Panels::StockPanel::PlayerInventory);
	PadAloneEnds(true);
}
void PadToggle() {   // the key or the console with a controller
	if (IsOpen(PadPanel)) PadCloseAll(); else PadOpen();
}
auto PadListen() -> bool {
	if (PadListening) return true;
	D2RL::Input::ControllerState now {};   // the player can be walking: the game must see that stick go back
	now.structSize = D2RL::Input::ControllerStateSize;
	if (Input != nullptr && D2RL::HasInputServiceField(Input, D2RL::InputServiceGetControllerStateFieldEnd) && Input->getControllerState(Ctx, D2RL::Input::ControllerView::Effective, &now) == D2RL::Input::Result::Success) {
		std::lock_guard<std::mutex> guard(PadLock);
		PadPresses.Begin(now.leftX * now.leftX + now.leftY * now.leftY, now.rightX * now.rightX + now.rightY * now.rightY, now.leftTrigger, now.rightTrigger);
	}
	return PadListening = FirstClicks(Ctx, FirstClicksOf::Pad, PadInput);
}

void PadAlways() {   // window open or closed: ten times a second, before anything else
	PadStashPoll();
	PadRowPoll();
	if (IsOpen(PadPanel) && !On() && !HandFull()) PadCloseAll();   // switched off while it was open: the inventory beside it goes too
	if (PadCloseAt != Clock::time_point {}) {   // B was pressed: the game closes a tab and the inventory beside it. Mostly it did that by now
		const bool ours = IsOpen(PadPanel), beside = InventoryThere();
		if (!ours && !beside) PadCloseAt = {};
		else if (Clock::now() >= PadCloseAt) {
			PadCloseAt = {};
			if (!HandFull()) {
				Ctx->LogInfo((std::string("Armory pad: after B the game left open:") + (ours ? " the Armory" : "") + (beside ? " the inventory" : "") + ". Closed").c_str());
				PadCloseAll();
			}
		}
	}
}

// ---- buttons -----------------------------------------------------------------------------------------------------------------------------------------------

void PadNameStep(int way, bool held) {
	const auto& spot = Pad::NameSpots()[static_cast<std::size_t>(PadNameAt)];
	if (spot.kind == Pad::NameSpot::Slider && (way == Pad::Left || way == Pad::Right)) {
		const int by = held ? 8 : 1;
		Naming.Wheel(static_cast<float>(spot.at.x + spot.at.width / 2), static_cast<float>(spot.at.y + spot.at.height / 2), way == Pad::Left ? by : -by);
	} else PadNameAt = Pad::NameNext(PadNameAt, way);
}
void PadNaming() {   // the window for a name was asked for
	if (!Naming.Open()) return;
	PadCapital = Pad::Capital::Auto;
	PadNameAt    = Naming.saves ? Pad::NameSpotOf(Pad::NameSpot::Button, 2) : Pad::NameSpotOf(Pad::NameSpot::Letter, 'g');   // a new build: A saves it as it is
}
void PadPick() {
	const auto& spot = Pad::NameSpots()[static_cast<std::size_t>(PadNameAt)];
	if (spot.kind == Pad::NameSpot::Letter) Naming.Type(Pad::KeyOf(spot.arg, Pad::IsBig(PadCapital, Naming.text)));
	else if (spot.kind != Pad::NameSpot::Slider) {
		const auto button = Naming.Press(static_cast<float>(spot.at.x + spot.at.width / 2), static_cast<float>(spot.at.y + spot.at.height / 2));
		if (button != RenameWindow::Button::None) Named(button == RenameWindow::Button::Save);
	}
}

void PadStep(int way, bool held) {
	if (PadOver() == Pad::Over::Name) { PadNameStep(way, held); return; }
	if (PadOver() == Pad::Over::Menu) { if (way == Pad::Up || way == Pad::Down) PadMenu = way == Pad::Down ? 1 : 0; return; }
	const std::string to = Pad::Next(Now, Seen(), PadMark(), way);
	if (to == Pad::ToInventory) { if (!held) PadEnter(); return; }   // a held way ends at the edge
	if (to.empty()) return;
	PadMark() = to;
	if (to.rfind("SkmMer", 0) == 0) Press(to);   // a portrait is picked by going there
}

void PadDo(const PadDone& done) {
	using Pad::Act;
	PadGrab     = 0;
	PadWayIn.on = false;
	if (done.act == Act::GameCloses) { PadCloseAt = done.at + std::chrono::milliseconds(Pad::CloseWait); return; }
	if (done.over != PadOver()) return;                 // pressed before the question came up, or before it went
	if (done.over != Pad::Over::Nothing && done.act != Act::Step && done.at - AskSince < std::chrono::milliseconds(Pad::AskWait)) return;
	if (PadHas == Pad::Focus::None && done.over == Pad::Over::Nothing) PadBack();   // any button of ours brings it back at once, and does what it does
	const View view = Seen();
	const auto turn = [](int by) { if (const int to = static_cast<int>(Now.page) + by; to >= 0 && to < Pages) Turn(by); };   // pressed before the last page came: nothing
	switch (done.act) {
	case Act::Step:      PadStep(done.way, false); break;
	case Act::TakeFocus: break;                         // done above
	case Act::BuildBack: Press("SkaTab" + std::to_string((Now.picked + Builds - 1) % Builds)); PadTextUntil = {}; break;
	case Act::BuildNext: Press("SkaTab" + std::to_string((Now.picked + 1) % Builds)); PadTextUntil = {}; break;
	case Act::PageBack:  turn(-1); break;
	case Act::PageNext:  turn(1); break;
	case Act::Equip:     Start(Ask::Wear); break;       // not possible = the note says why
	case Act::Save:
		if (view.picked != Now.picked) break;
		Start(Ask::Save);                                   // an empty tab: the window for its name
		PadNaming();
		break;
	case Act::Menu:
		if (view.picked != Now.picked || !view.tabs[static_cast<std::size_t>(Now.picked)].used) break;
		if (view.tabs[static_cast<std::size_t>(Now.picked)].readable) PadMenu = 0; else Start(Ask::Delete);
		break;
	case Act::Choose:
		if (std::exchange(PadMenu, -1) == 0) { StartNaming(Now.picked); PadNaming(); } else Start(Ask::Delete);
		break;
	case Act::Back:      PadMenu = -1; break;
	case Act::Yes:       Answer(true); break;
	case Act::No:        Answer(false); break;
	case Act::Pick:      PadPick(); break;
	case Act::Rub:       Naming.Type(0); break;
	case Act::Space:     Naming.Type(' '); break;
	case Act::Shift:     PadCapital = Pad::IsBig(PadCapital, Naming.text) ? Pad::Capital::Small : Pad::Capital::Big; break;
	case Act::Cancel:    Named(false); break;
	case Act::Switch:
		if (Now.page == Page::Gear) Now.set ^= 1;
		else if (Now.page == Page::Skills) { if (*Pad::TurnOf(Now, view) != 0) PadPoints = !PadPoints; }
		else if (Now.page == Page::Inventory) { if (*Pad::TurnOf(Now, view) != 0) Press("SkaIgn"); }
		else if (const auto mercs = Pad::MercsNow(Now, view); Now.page == Page::Mercenaries && mercs.count > 1) Press(Pad::Portrait((mercs.pick + 1) % mercs.count));
		break;
	case Act::Close:     PadCloseAll(); break;          // as a tab only with an item in the hand: it says why not
	case Act::Window:    PadGoOn(); break;
	default: break;
	}
}

void PadPublish() {
	static auto last = Pad::Over::Nothing;
	const auto  over = PadOver();
	const bool  other = over != std::exchange(last, over);
	if (other) AskSince = Clock::now();
	if (Open.load() && OnPad.load() && other) PadAsked(over != Pad::Over::Nothing);
	const bool hand = HandFull();
	const bool paused = PauseThere();   // its buttons are the game's
	std::lock_guard<std::mutex> guard(PadLock);
	PadNow = {Open.load() && OnPad.load() && !paused, over, hand, Now.page, PadHas, PadAlone && PadIsOn != Pad::Side::Else};   // something small of the game has the focus: B is for that
	if (!PadNow.open || other) PadPresses.Stop();     // a held way does not go on in there
}

void __cdecl PadHandle(const D2RL::PluginContext*, void*) noexcept {
	PadQueued.store(false);
	try {
		std::vector<PadDone> now;
		{
			std::lock_guard<std::mutex> guard(PadLock);
			now.swap(PadQueue);
		}
		for (const auto& one : now) {
			if (!Open.load() || !OnPad.load() || !IsOpen(PadPanel)) {
				if (one.act == Pad::Act::GameCloses) PadCloseAt = one.at + std::chrono::milliseconds(Pad::CloseWait);   // the game was faster: the inventory is looked at too
				continue;
			}
			PadReadFocus();
			PadDo(one);
			PadPublish();
		}
		if (now.empty() || !Open.load() || !IsOpen(PadPanel)) return;
		DrawAll();
	} catch (...) {
	}
}

auto __cdecl PadInput(const D2RL::PluginContext*, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult {
	using namespace D2RL::Input;
	constexpr auto bit = [](ControllerButton b) { return static_cast<std::uint32_t>(b); };
	static_assert(Pad::Up == bit(ControllerButton::DPadUp) && Pad::Down == bit(ControllerButton::DPadDown) && Pad::Left == bit(ControllerButton::DPadLeft) && Pad::Right == bit(ControllerButton::DPadRight)
		&& Pad::Start == bit(ControllerButton::Start) && Pad::Select == bit(ControllerButton::Select) && Pad::StickL == bit(ControllerButton::LeftStick) && Pad::StickR == bit(ControllerButton::RightStick)
		&& Pad::LB == bit(ControllerButton::LeftBumper) && Pad::RB == bit(ControllerButton::RightBumper) && Pad::LT == bit(ControllerButton::LeftTrigger) && Pad::RT == bit(ControllerButton::RightTrigger)
		&& Pad::A == bit(ControllerButton::A) && Pad::B == bit(ControllerButton::B) && Pad::X == bit(ControllerButton::X) && Pad::Y == bit(ControllerButton::Y));
	if (event == nullptr) return InputEventResult::Native;
	try {
		Pad::Presses::Answer answer;
		// Who has the focus right now: the last look is up to 0.1 s old, and a second quick press would go to the game (this is the UI thread too)
		D2RL::Widgets::UiFocus focus {};
		focus.structSize = D2RL::Widgets::UiFocusSize;
		const bool looked = (event->kind == InputEventKind::Down || event->kind == InputEventKind::Repeat) && Open.load() && OnPad.load() && Widgets->getUiFocus(Ctx, &focus) == WR::Success;
		const bool glides = looked && PadGlide.On(PadMs()) && PadSide(focus) == Pad::Side::Ours;
		if (looked && !glides) PadWatch.Seen(PadSide(focus));
		{
			std::lock_guard<std::mutex> guard(PadLock);
			if (looked) PadNow.focus = PadWho(focus);
			if (PadNow.open && (event->kind == InputEventKind::Down || (event->kind == InputEventKind::Axis && event->axisX * event->axisX + event->axisY * event->axisY > 0.36F))) PadPressed.store(true);
			if (event->kind != InputEventKind::Axis || event->axisX * event->axisX + event->axisY * event->axisY >= 0.16F || PadPresses.Pushed()) PadUsedAt.store(PadMs());   // with the stick on its way back, not one that only trembles
			switch (event->kind) {
			case InputEventKind::Axis:
				switch (static_cast<ControllerAxis>(event->code)) {
				case ControllerAxis::LeftStick:    answer = PadPresses.Stick(event->axisX, event->axisY, PadNow, PadLead.On()); break;
				case ControllerAxis::RightStick:   answer.ours = PadPresses.RightStick(event->axisX, event->axisY, PadNow); break;
				case ControllerAxis::LeftTrigger:  answer.ours = PadPresses.Trigger(false, event->axisX, PadNow); break;
				case ControllerAxis::RightTrigger: answer.ours = PadPresses.Trigger(true, event->axisX, PadNow); break;
				default: break;
				}
				break;
			case InputEventKind::Down:   answer = PadPresses.Press(Pad::Presses::Kind::Down, event->code, event->remap, PadNow, glides); break;
			case InputEventKind::Repeat: answer = PadPresses.Press(Pad::Presses::Kind::Repeat, event->code, 0, PadNow); break;
			case InputEventKind::Up:     answer = PadPresses.Press(Pad::Presses::Kind::Up, event->code, 0, PadNow); break;
			case InputEventKind::Cancel: answer = PadPresses.Press(Pad::Presses::Kind::Cancel, event->code, 0, PadNow); break;
			default: break;
			}
			if (glides) PadNow.focus = Pad::Focus::Other;   // for the stick
			if (answer.act != Pad::Act::Nothing) PadQueue.push_back({answer.act, answer.way, Clock::now(), PadNow.over});
		}
		if (event->kind == InputEventKind::Axis && static_cast<ControllerAxis>(event->code) == ControllerAxis::LeftStick) {
			PadPush = {event->axisX, event->axisY};
			const bool rest = event->axisX == 0 && event->axisY == 0;
			static int led = 0, over = 0;
			if (PadLead.On() && rest && !answer.ours) {   // the game takes the pointer's place over with this one
				PadLead.Clear();
				if (over++ < 40) Ctx->LogInfo("Armory pad: the stick is at rest, the game goes on from the place in the inventory");
			} else if (PadLead.Push(event->axisX, event->axisY) && answer.ours && !PadLeads.exchange(true)) {
				PadLead.Begin();
				if (led++ < 40) Ctx->LogInfo("Armory pad: a push of the stick right after the way in, the Armory leads the pointer");
			}
			if (rest) PadLeads.store(false);
		}
		if (event->kind == InputEventKind::Down && !answer.ours && !glides && (event->code & Pad::Ways) != 0 && PadLead.On()) {
			const auto from = looked && PadWho(focus) != Pad::Focus::None ? PadSpotOf(focus) : PadBeside;   // the ten times a second are too slow for two quick presses
			if (Pad::LeadsOut(event->code, from.part, from.column)) PadGlide.Clear(); else PadGlide.Begin(PadMs());   // out for good: the Armory has her at once
		}
		if (glides && event->kind == InputEventKind::Down && answer.ours && answer.act == Pad::Act::Nothing) {
			static int told = 0;
			if (told++ < 40) Ctx->LogInfo("Armory pad: a press while the game's pointer passes the Armory does nothing");
		}
		if (event->kind == InputEventKind::Down) PadWatch.Pressed(!answer.ours && (event->code & Pad::Ways) == 0);
		if (answer.act != Pad::Act::Nothing && !PadQueued.exchange(true) && Threads->runOnUiThread(Ctx, PadHandle, nullptr) != D2RL::Threads::Result::Success) PadQueued.store(false);
		return answer.ours ? InputEventResult::Consume : InputEventResult::Native;
	} catch (...) {
		return InputEventResult::Native;
	}
}

// ---- ten times a second ------------------------------------------------------------------------------------------------------------------------------------

auto PadFresh() -> bool {   // the window was just opened. false = nobody could use it
	if (!PadListen()) {
		PadRefused("the loader took no listener for it");
		(void)Panels->closePanel(Ctx, PadPanel);
		return false;
	}
	PadSince     = Clock::now();
	PadSeen      = false;
	PadGrab      = 12;   // a good second long, but only until the player does something: what the game does at the opening takes the focus away once more
	PadWayIn.on  = false;
	PadReturn    = false;
	PadLead.Clear();
	PadGlide.Clear();
	PadLeads.store(false);
	PadWatch     = {};
	PadMenu      = -1;
	PadTextUntil = {};
	PadPressed.store(false);
	AtStash(Pad::Near(PadStash, PadHere()), PadStashOnly);
	return true;
}

void PadLook() {   // half a second after the opening: is the frame of the game there?
	PadSeen = true;
	char line[400];
	std::snprintf(line, sizeof(line), "Armory window: ArmoryPad opened %s at %.0f, %.0f, %.0f x %.0f, first drawing %d parts in %d ms. Plate %s, inventory %s, focus %s, stash %s", PadAlone ? "from the stash" : "as a tab",
		static_cast<double>(Whole.x), static_cast<double>(Whole.y), static_cast<double>(Whole.width), static_cast<double>(Whole.height), static_cast<int>(Window.Count()), PadDrawn, PlateThere() ? "shown" : "NOT shown",
		InventoryThere() ? "open" : "NOT open", PadFocusOn().c_str(), PadStash.unit == 0 ? "not remembered" : PadStashOnly ? "remembered, only the Chronicle tab" : "remembered");
	Ctx->LogInfo(line);
}

void PadPoll() {
	static int               held = 0;
	static Clock::time_point since {};
	if (PadPressed.load()) PadGrab = 0;
	PadReadFocus();
	if (PadIsOn == Pad::Side::Ours) PadLead.Clear();   // she has left it
	bool pushed = false, holds = false;
	{
		std::lock_guard<std::mutex> guard(PadLock);
		pushed = PadPresses.Pushed();
		holds  = PadPresses.GameHolds();
	}
	if (PadWayIn.on) {
		if (PadIsOn == Pad::Side::Inventory) PadInside(PadWayIn.seen ? "" : ", a moment later"); else PadWayInOn();
	} else if (PadGrab > 0) { --PadGrab; PadTake(); }
	else if (!PauseThere() && PadCloseAt == Clock::time_point {}) switch (PadWatch.Look(PadIsOn, PadAsking(), pushed || !PadInUse(), holds)) {
	case Pad::Watch::Do::Back: PadBack(); break;
	case Pad::Watch::Do::Take: PadTake(); break;
	default: if (PadHas == Pad::Focus::Ours && PadInUse()) PadTake(); break;   // the game led back by itself: is its pointer here too?
	}
	int way = 0;
	{
		std::lock_guard<std::mutex> guard(PadLock);
		if ((PadHas == Pad::Focus::Ours || PadOver() != Pad::Over::Nothing) && !PadWayIn.on) way = PadPresses.Way();
	}
	if (way != held) { held = way; since = Clock::now(); }
	else if (way != 0 && Clock::now() - since > std::chrono::milliseconds(400)) PadStep(way, true);
	PadPublish();
}

void PadClosed() {   // the window is closed: ten times a second
	PadMenu = -1;
	PadLead.Clear();
	PadLeads.store(false);
	if (!PadListening) return;
	PadPublish();
	bool holds = false;
	{
		std::lock_guard<std::mutex> guard(PadLock);
		holds = PadPresses.Holds();
	}
	if (!holds) PadListening = !FirstClicks(Ctx, FirstClicksOf::Pad, nullptr);   // the place is given back
}

void PadCommand() {   // skqol armory pad: what a look at the game can not tell
	PadReadFocus();
	const std::string line = std::string("Armory pad: ") + (!IsOpen() ? "closed" : IsOpen(PadPanel) ? "open" : "the window for the mouse is open") + PadStatus() + ", controller " + (ControllerNow() ? "yes" : "no") + ", plate " + (PlateThere() ? "shown" : "not shown")
		+ ", inventory " + (InventoryThere() ? "open" : "closed") + ", focus " + PadFocusOn() + ", mark " + (PadMark().empty() ? std::string("none") : PadMark()) + ", stash " + (PadStash.unit == 0 ? "not remembered" : "remembered");
	Ctx->WriteConsoleMessage(line.c_str());
	Ctx->LogInfo(line.c_str());
}

// ---- start and end -----------------------------------------------------------------------------------------------------------------------------------------

auto PadLayout() -> bool {   // a window whose layout is missing would open nothing. The game reads no file for us this early, so the
	std::error_code       error;   // mod's folder is looked at. A mod packed into one file can not be looked into: then it counts as there
	const wchar_t* const  mod = Ctx->modDirectory;
	if (mod == nullptr || mod[0] == 0) return true;
	const std::filesystem::path folder(mod);
	const std::filesystem::path name = folder.has_filename() ? folder.filename() : folder.parent_path().filename(), data = name.extension() == L".mpq" ? folder : folder / (name.wstring() + L".mpq");
	if (!std::filesystem::is_directory(data, error)) return true;
	return std::filesystem::exists(data / L"data/global/ui/layouts/skorbis-qol-bundle/armorypadhd.json", error) || error;
}
void PadInit() {   // during the load. What fails here only leaves the window for the mouse
	if (!D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceGetUiFocusFieldEnd) || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceCloseStockPanelFieldEnd)
		|| Ctx->QueryService(&PadUnits) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(PadUnits, D2RL::UnitServiceGetLocalPlayerFieldEnd)) { PadRefused("this D2RLoader lacks a service it needs"); return; }
	if (!PadLayout()) { PadRefused("its layout is not there: the D2RMM option \"Armory window\" is off or the data mod is older"); return; }
	D2RL::Panels::PanelRegistration panel {};
	panel.structSize = D2RL::Panels::PanelRegistrationSize;
	panel.flags      = D2RL::Panels::PanelFlags::CloseOnEscape | D2RL::Panels::PanelFlags::GameplayLeftSlot;
	panel.localId    = "ArmoryPad";
	if (Panels->registerPanel(Ctx, &panel, &PadPanel) != D2RL::Panels::Result::Success) {
		PadPanel = D2RL::Panels::InvalidHandle;
		PadRefused("the loader did not take the panel");
		return;
	}
	PadOff.clear();
}
void PadUnload() {
	if (std::exchange(PadListening, false)) (void)FirstClicks(Ctx, FirstClicksOf::Pad, nullptr);
}
