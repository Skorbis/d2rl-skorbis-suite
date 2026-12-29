// Skorbis QoL Bundle - the Charm Inventory with a controller. Part of charm_inventory.cpp.
//
// A window of its own (data mod: charmpad_<size>hd.json), its left half; the game's inventory stands at the right. There are two ways to it:
//   One tab ([charm_inventory] controller_one_tab, on at first): no tab of ours in the row. When the game's tab "Inventory" is open, our window opens beside it, once
//     each time the tab comes up. The game puts its inventory into the middle there, so we move that window to the right half, where it stands beside every other window,
//     and show the plate for two windows (data mod: controlleroverlayhd.json). When our window goes and the tab stays, the inventory goes back to the middle.
//   Own tab: the loader's controller route after the tab "Inventory". The loader takes a route only while the plugins load, so the way is chosen there and stays for
//     this start of the game. It is the way when the setting is off, when the size of the page is not known, when the loader lacks something the first way needs, and
//     when the first way did not work: then a small file beside our settings says so, and the next start has the tab again. Another version of the bundle, another
//     size or the setting switched off forgets that file.
// Nothing here runs by itself: the listener of charm_button.cpp wakes it up, then it looks at the windows ten times a second while ours is open. SDK only.

D2RL::Panels::RegistrationHandle PadPanel = D2RL::Panels::InvalidHandle;

using PadHandle = D2RL::Widgets::WidgetHandle;
using PadResult = D2RL::Widgets::Result;

struct OneTabState {
	enum class Phase { Idle, Settling, Shown, Gone, Done };
	bool        on       = false;   // this start of the game has the one tab
	bool        watch    = false;   // controller_one_tab = "watch": only look and write into the log, never close the window or give up (for a test)
	bool        gaveUp   = false;   // it did not work: no window by itself any more in this start
	bool        ticking  = false;
	bool        heldOff  = false;   // not again until the menu was closed
	bool        told     = false;   // the look after the opening is in the log
	bool        pointer  = false;   // the pointer went along with the inventory
	Phase       phase    = Phase::Idle;
	int         ms       = 0;       // since the phase began, counted in our own looks
	int         open     = 0;       // how long our window was open
	int         lost     = 0;       // so long the tab is not there
	int         looks    = 0;       // so many looks are left after the last word of the listener
	int         closing  = 0;       // tries left to close our window
	int         bad      = 0;       // openings in a row that failed
	int         brief    = 0;       // openings in this menu that lasted less than a second: 4 for each, 1 when the player only went on to another tab
	int         away     = 0;       // so long the whole menu is closed
	int         lines    = 0;
	std::string why;                // why it is this way
} OneTab;

auto ControllerNow(const D2RL::PluginContext* context) -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceUnregisterNpcMenuEntryFieldEnd) && Panels->getUiState(context, &state) == D2RL::Panels::Result::Success
		&& (state.flags & D2RL::Panels::UiControllerInput) != 0;
}

// ---- what is on the screen ---------------------------------------------------------------------------------------------------------------------------------

// A path has ONE handle for the whole plugin. So nothing is given back here: that would take the handle of the Armory's window away from the Armory (its parts were
// "missing" then), or the inventory's from the buttons. These are a dozen paths, always the same.
struct PadWidget {
	PadHandle h = D2RL::Widgets::InvalidHandle;
	PadWidget() = default;
	PadWidget(const PadWidget&) = delete;
	auto operator=(const PadWidget&) -> PadWidget& = delete;
	auto Root(const char* name) -> bool { return Widgets->findPanel(Ctx, name, &h) == PadResult::Success; }
	auto In(const PadWidget& parent, const char* name) -> bool { return Widgets->findWidget(Ctx, parent.h, name, &h) == PadResult::Success; }
	auto Visible() const -> bool {
		D2RL::Widgets::State state {};
		return h != D2RL::Widgets::InvalidHandle && Widgets->getWidgetState(Ctx, h, &state) == PadResult::Success && state.visible;
	}
};
constexpr const char* PadInventories[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};

struct PadLook {
	std::uint64_t stock      = 0;      // the game's open windows without the map
	bool          controller = false, game = false, blocked = false;
	bool          inventory  = false;  // the player's inventory and no other window of the game
	bool          frame      = false;  // the frame of the controller's menu
	bool          row        = false;  // with the row of tabs, so LB and RB go on
	bool          armory     = false;  // the Armory's tab: the inventory stands beside it
	auto Alone() const -> bool { return controller && game && !blocked && inventory && !armory; }
	auto Tab() const -> bool { return Alone() && frame && row; }
};
auto PadSee() -> PadLook {
	PadLook now;
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success) return now;
	const auto bit = [](D2RL::Panels::StockPanel panel) { return 1ULL << static_cast<std::uint32_t>(panel); };
	now.stock      = state.openStockPanels & ~bit(D2RL::Panels::StockPanel::Automap);
	now.controller = (state.flags & D2RL::Panels::UiControllerInput) != 0;
	now.game       = state.mode == D2RL::Panels::UiMode::Game;
	now.blocked    = (state.flags & (D2RL::Panels::UiPauseMenuOpen | D2RL::Panels::UiNpcDialogOpen)) != 0;
	now.inventory  = now.stock == bit(D2RL::Panels::StockPanel::PlayerInventory);
	PadWidget overlay, back, row, armory;
	if (overlay.Root("ControllerOverlay") && overlay.Visible()) {
		now.frame = back.In(overlay, "Background") && back.Visible();
		now.row   = row.In(overlay, "UISwitcherTabs") && row.Visible();
	}
	now.armory = armory.Root("skorbis-qol-bundle/ArmoryPad") && armory.Visible();
	return now;
}
auto PadIsOpen() -> bool {
	D2RL::Panels::PanelInfo info {};
	info.structSize = D2RL::Panels::PanelInfoSize;
	return PadPanel != D2RL::Panels::InvalidHandle && Panels->getPanelInfo(Ctx, PadPanel, &info) == D2RL::Panels::Result::Success && info.presentationState == D2RL::Panels::PresentationState::Open;
}

using PadRect = D2RL::Widgets::ScreenRect;
auto PadRectOf(const char* panel, const char* part, PadRect* out) -> bool {
	PadWidget root, widget;
	return root.Root(panel) && root.Visible() && widget.In(root, part) && Widgets->getWidgetScreenRect(Ctx, widget.h, out) == PadResult::Success && out->width > 2 && out->height > 2;
}
auto PadInventoryCells(PadRect* out) -> bool {
	for (const char* one : PadInventories) if (PadRectOf(one, "grid", out)) return true;
	return false;
}
auto PadOurCells(PadRect* out) -> bool { return PadRectOf((std::string("skorbis-qol-bundle/CharmPad_") + Size.key).c_str(), "skorbis-qol-bundle/CharmGrid", out); }
auto PadText(const PadRect& r) -> std::string {
	char text[80];
	std::snprintf(text, sizeof(text), "%.0f, %.0f, %.0f x %.0f", static_cast<double>(r.x), static_cast<double>(r.y), static_cast<double>(r.width), static_cast<double>(r.height));
	return text;
}
auto PadMark() -> std::string {   // where the mark and the pointer are, with the cell: a moved grid must answer at the place that is seen
	D2RL::Widgets::UiFocus f {};
	f.structSize = D2RL::Widgets::UiFocusSize;
	if (Widgets->getUiFocus(Ctx, &f) != PadResult::Success) return "";
	const auto one = [](const D2RL::Widgets::FocusEntry& e) -> std::string {
		if ((e.flags & D2RL::Widgets::FocusPresent) == 0) return "nothing";
		std::string is = std::string(e.panelName) + " | " + e.widgetName;
		if ((e.flags & D2RL::Widgets::FocusItemSlot) != 0) is += " cell " + std::to_string(e.place.x) + "," + std::to_string(e.place.y) + (e.item == D2RL::InvalidUnitHandle ? " empty" : " item");
		return is;
	};
	return ", mark on " + one(f.focused) + ", pointer on " + one(f.hovered);
}
// for the log: everything one look at the game should tell
auto PadReport(const PadLook& now) -> std::string {
	const auto yes = [](bool b) { return b ? "yes" : "no"; };
	char       stock[24];
	std::snprintf(stock, sizeof(stock), "0x%llX", static_cast<unsigned long long>(now.stock));
	std::string text = std::string("game windows ") + stock + (now.inventory ? " (the inventory alone)" : "") + ", frame " + yes(now.frame) + ", row of tabs " + yes(now.row) + ", our window " + (PadIsOpen() ? "open" : "closed");
	PadWidget overlay, tabs, titles, back;
	PadRect   r {};
	if (overlay.Root("ControllerOverlay")) {
		text += std::string(", two titles ") + yes(titles.In(overlay, "Tabs") && titles.Visible());
		if (back.In(overlay, "Background") && Widgets->getWidgetScreenRect(Ctx, back.h, &r) == PadResult::Success) text += ", frame at " + PadText(r);
		std::uint32_t tab = 0;
		if (tabs.In(overlay, "UISwitcherTabs") && Widgets->getTabSelection(Ctx, tabs.h, &tab) == PadResult::Success) {
			PadWidget word;
			char      is[128] {};
			text += ", tab " + std::to_string(tab);
			if (word.In(tabs, ("Text" + std::to_string(tab)).c_str()) && Widgets->getText(Ctx, word.h, is, sizeof(is), nullptr) == PadResult::Success) text += std::string(" \"") + is + "\"";
		}
	}
	if (PadInventoryCells(&r)) text += ", inventory cells at " + PadText(r);
	for (const char* one : PadInventories) {
		PadWidget           panel;
		D2RL::Widgets::Rect at {};
		if (panel.Root(one) && panel.Visible() && Widgets->getWidgetRect(Ctx, panel.h, &at) == PadResult::Success) text += std::string(", ") + one + " x " + std::to_string(at.x);
	}
	if (PadOurCells(&r)) text += ", charm cells at " + PadText(r);
	text += PadMark();
	return text;
}
void PadLog(const std::string& text) { if (OneTab.lines++ < (OneTab.watch ? 1500 : 120)) Ctx->LogInfo(("Charm Inventory, controller: " + text + ".").c_str()); }

// ---- the inventory goes to the right ---------------------------------------------------------------------------------------------------------------------------
// Only its window is moved: grid, slots, belt, gold and buttons are children of it. The game keeps a place that was set: see PadToMiddle for when it is given back.

constexpr float PadPlateWide = 2880.0F, PadRightAt = -8.0F;   // the plate; the inventory beside another window begins 8 left of its middle ($ConsoleRightPanelRect)
constexpr int         PadPlateAway = -6000;   // where the data mod has it. "visible": false does not hide it there
constexpr const char* PadPlateName = "skorbis-qol-bundle/CharmTwoWindows";
struct {
	const char*         panel = nullptr;    // the window we moved, nullptr = nothing is moved
	D2RL::Widgets::Rect home {}, ours {};
	int                 again = 0;          // so often the game took it back
	bool                plate = false;      // the plate for two windows is shown
} PadMoved;

auto PadNear(float a, float b) -> bool { return a - b < 2 && b - a < 2; }
auto PadSame(int a, int b) -> bool { return a - b < 2 && b - a < 2; }
auto PadPlace(const D2RL::Widgets::Rect& r) -> std::string {
	char text[80];
	std::snprintf(text, sizeof(text), "%d, %d, %d x %d", r.x, r.y, r.width, r.height);
	return text;
}
// How far the window stands from its place beside another window, in its own units.
auto PadOff(const PadWidget& panel, float* off) -> bool {
	PadRect at {}, plate {};
	if (!PadRectOf("ControllerOverlay", "Background", &plate) || Widgets->getWidgetScreenRect(Ctx, panel.h, &at) != PadResult::Success) return false;
	const float unit = plate.width / PadPlateWide;
	*off = (plate.x + plate.width / 2 - at.x) / unit + PadRightAt;
	return true;
}
auto PadPlate(bool on) -> bool {
	PadWidget           overlay, plate;
	D2RL::Widgets::Rect at {};
	if (!overlay.Root("ControllerOverlay") || !plate.In(overlay, PadPlateName) || Widgets->getWidgetRect(Ctx, plate.h, &at) != PadResult::Success) return false;
	at.x = on ? 0 : PadPlateAway;
	if (Widgets->setWidgetRect(Ctx, plate.h, &at) != PadResult::Success) return false;
	PadMoved.plate = on;
	return true;
}
// Called at every look while our window is open. "" = fine, else what is wrong for good.
auto PadToRight() -> std::string {
	if (!PadMoved.plate && !PadPlate(true)) return "the plate for two windows is not there, the data mod is older";
	for (const char* one : PadInventories) {
		PadWidget           panel;
		D2RL::Widgets::Rect now {};
		float               off = 0;
		if (!panel.Root(one) || !panel.Visible()) continue;
		if (Widgets->getWidgetRect(Ctx, panel.h, &now) != PadResult::Success || !PadOff(panel, &off)) return "the place of the inventory can not be read";
		if (PadNear(off, 0)) return "";
		if (PadMoved.panel == one && PadSame(now.x, PadMoved.ours.x)) return "";   // our place, not on the screen yet. When it stays so, the look after half a second sees it
		if (PadMoved.panel == one && ++PadMoved.again > 5) return "the game puts the inventory back into the middle";
		if (PadMoved.panel != one) PadMoved.home = now;
		const D2RL::Widgets::Rect from = now;
		now.x += static_cast<int>(std::lround(off));
		const auto r = Widgets->setWidgetRect(Ctx, panel.h, &now);
		PadLog(std::string("the inventory ") + one + " from " + PadPlace(from) + " to " + PadPlace(now) + ", answer " + std::to_string(static_cast<unsigned>(r)) + (PadMoved.again > 0 ? ", again" : ""));
		if (r != PadResult::Success) return "the inventory can not be moved";
		PadMoved.panel = one;
		PadMoved.ours  = now;
		return "";
	}
	return "";
}
// The middle again, and the game's own plate. The game says "middle" when the tab opens and "right" when it closes, and nothing when the stash or another window opens.
// So the middle is only ours to set while the tab is still open: after that the right half is what the game wants. (When the place always says "right" and the game adds
// the way to the middle itself, ours would be too far off: then it is always given back.)
void PadToMiddle(const PadLook& now) {
	if (PadMoved.plate && !PadPlate(false)) PadMoved.plate = false;   // no menu, no plate
	const char* const one = std::exchange(PadMoved.panel, nullptr);
	PadMoved.again = 0;
	if (one == nullptr) return;
	PadWidget           panel;
	D2RL::Widgets::Rect at {};
	if (!panel.Root(one) || Widgets->getWidgetRect(Ctx, panel.h, &at) != PadResult::Success) return;
	const bool same   = PadSame(at.x, PadMoved.ours.x) && PadSame(at.y, PadMoved.ours.y) && PadSame(at.width, PadMoved.ours.width);
	const bool wanted = !(now.inventory && !now.armory && panel.Visible()) && !PadSame(PadMoved.home.x, static_cast<int>(PadRightAt));
	if (same && !wanted) (void)Widgets->setWidgetRect(Ctx, panel.h, &PadMoved.home);
	PadLog(std::string("the inventory at ") + PadPlace(at) + (!same ? ": the game has moved it already" : wanted ? ": it stays there, the tab is closed" : ", back to " + PadPlace(PadMoved.home)));
}

// ---- the mark stays in the inventory ------------------------------------------------------------------------------------------------------------------------
// The game gives the focus to what lies under its pointer. The inventory moves to the right when our window comes, so the pointer goes along with it.

PadRect PadCellsBefore {};
POINT   PadPointerBefore {};
bool    PadHasBefore = false;

auto PadGame() -> HWND {   // its window, when it is in front
	const HWND window  = GetForegroundWindow();
	DWORD      process = 0;
	return window != nullptr && GetWindowThreadProcessId(window, &process) != 0 && process == GetCurrentProcessId() ? window : nullptr;
}
void PadRemember() {
	const HWND window = PadGame();
	PadHasBefore = PadInventoryCells(&PadCellsBefore) && window != nullptr && GetCursorPos(&PadPointerBefore) != 0 && ScreenToClient(window, &PadPointerBefore) != 0;
}
void PadAlong() {
	const HWND window = PadGame();
	PadRect    now {};
	if (!PadHasBefore || window == nullptr || !PadInventoryCells(&now) || now.x - PadCellsBefore.x < 8) return;
	const float half = PadCellsBefore.width * 0.75F, middle = PadCellsBefore.x + PadCellsBefore.width / 2, x = static_cast<float>(PadPointerBefore.x);
	POINT to = PadPointerBefore;
	to.x += static_cast<LONG>(now.x - PadCellsBefore.x);
	to.y += static_cast<LONG>(now.y - PadCellsBefore.y);
	if (x < middle - half || x > middle + half) to = {static_cast<LONG>(now.x + now.width / 20), static_cast<LONG>(now.y + now.width / 20)};   // it was not in the inventory: the first cell
	RECT inside {};
	OneTab.pointer = true;
	if (GetClientRect(window, &inside) != 0 && PtInRect(&inside, to) != 0 && ClientToScreen(window, &to) != 0) (void)SetCursorPos(to.x, to.y);
}

// ---- it did not work -------------------------------------------------------------------------------------------------------------------------------------------

auto PadFile() -> std::filesystem::path {
	if (Ctx->contextSize < offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) || Ctx->pluginConfigPath == nullptr) return {};
	return std::filesystem::path(Ctx->pluginConfigPath).parent_path() / "skorbis-charm-one-tab.txt";
}
auto PadFileWord() -> std::string { return std::string("no " SKORBIS_QOL_VERSION " ") + Size.key; }
auto PadFailedBefore(bool wanted) -> bool {   // load only
	const auto      path = PadFile();
	std::error_code error;
	if (path.empty() || !std::filesystem::exists(path, error)) return false;
	std::string line;
	{ std::ifstream file(path); std::getline(file, line); }
	if (wanted && line == PadFileWord()) return true;
	std::filesystem::remove(path, error);
	return false;
}
void PadGiveUp(const std::string& what) {
	OneTab.gaveUp = true;
	OneTab.why    = "one tab did not work: " + what;
	const auto path = PadFile();
	bool       kept = false;
	if (!path.empty()) {
		std::ofstream file(path, std::ios::trunc);
		file << PadFileWord() << "\n# The charms did not open beside the inventory with a controller, so they have a tab of their own. Delete this file to try again.\n";
		file.close();
		kept = file.good();
	}
	PadLog("given up, " + what + (kept ? ". The next start of the game has the tab \"Charm Inventory\" again" : ". The file that says so could not be written: the next start tries it again"));
	if (kept) Say(Ctx, "The Charm Inventory gets its own controller tab when you start the game again.");
}
void PadClose() {
	OneTab.closing = 5;
	if (PadIsOpen()) (void)Panels->closePanel(Ctx, PadPanel);
}
// sure = the same would happen every time
void PadFail(const std::string& what, bool sure) {
	PadLog("FAILED: " + what + (OneTab.watch ? " (only watching)" : ""));
	if (OneTab.watch) return;
	PadClose();
	OneTab.heldOff = true;
	OneTab.phase   = OneTabState::Phase::Done;
	OneTab.lost    = 0;
	if (++OneTab.bad >= 2 || sure) PadGiveUp(what);
}

// ---- the looks -------------------------------------------------------------------------------------------------------------------------------------------------

void PadTo(OneTabState::Phase phase) { OneTab.phase = phase; OneTab.ms = 0; OneTab.lost = 0; }

void PadOpen(const PadLook& before) {
	PadLog("the tab \"Inventory\" is open, before: " + PadReport(before));
	const auto r = Panels->openPanel(Ctx, PadPanel);
	PadLog("openPanel answered " + std::to_string(static_cast<unsigned>(r)) + ", right after: " + PadReport(PadSee()));
	if (r == D2RL::Panels::Result::Success) {
		PadTo(OneTabState::Phase::Shown);
		OneTab.open = 0;
		OneTab.told = false;
		if (!PadSee().Tab()) return;   // the frame is gone: the next look says so
		if (const std::string wrong = PadToRight(); !wrong.empty()) PadFail(wrong, true);
	} else if (r == D2RL::Panels::Result::Unsupported) {   // a corpse has no page. That is no fault of this way
		PadClose();
		PadTo(OneTabState::Phase::Done);
	} else {
		PadClose();
		PadTo(OneTabState::Phase::Done);
		PadFail("openPanel answered " + std::to_string(static_cast<unsigned>(r)), false);
	}
}
// Our window is closed, or closes now, and nothing was wrong. on = the menu is still there, so the player went on with LB / RB: that may be quick, and often.
void PadEnd(bool tab, bool on) {
	if (OneTab.open < 1000 && (OneTab.brief += on && !tab ? 1 : 4) >= 12) {   // whatever does that, it is not a loop
		OneTab.heldOff = true;
		PadLog("too many short openings, not again until the menu was closed");
	}
	PadTo(tab ? OneTabState::Phase::Done : OneTabState::Phase::Idle);
}
void PadShown(const PadLook& now, int passed) {
	OneTab.open += passed;
	if (!PadIsOpen()) { PadTo(OneTabState::Phase::Gone); return; }
	OneTab.lost = now.Tab() ? 0 : OneTab.lost + passed;
	if (OneTab.lost >= 300 && now.Alone()) {   // the inventory without its frame or its tabs: B and RB do nothing there
		const bool frame = now.frame;
		OneTab.lost = 0;
		if (OneTab.watch && OneTab.told) return;
		PadLog("the look: " + PadReport(now));
		OneTab.told = true;
		PadFail(frame ? "the row of tabs went away" : "the frame went away", true);
		if (!OneTab.watch) (void)Panels->closeStockPanel(Ctx, D2RL::Panels::StockPanel::PlayerInventory);
		return;
	}
	if (OneTab.lost >= 100 && !now.Alone()) {   // another tab, another window, the mouse, the end of the game
		PadLog("closed with the tab, after " + std::to_string(OneTab.open) + " ms");
		PadClose();
		PadEnd(false, now.frame);
		return;
	}
	if (now.Tab()) {
		if (const std::string wrong = PadToRight(); !wrong.empty() && (!OneTab.watch || !OneTab.told)) {
			PadFail(wrong, true);
			if (!OneTab.watch) return;
		}
		if (!OneTab.pointer && OneTab.open <= 400) PadAlong();
		if (OneTab.watch) {   // for the test: every step of the mark and the pointer
			static std::string last;
			if (std::string mark = PadMark(); mark != last) { PadLog("seen" + mark); last = std::move(mark); }
		}
	}
	if (OneTab.told || OneTab.open < 500 || !now.Tab()) return;
	OneTab.told = true;
	PadLog("half a second later: " + PadReport(now));
	PadRect theirs {}, ours {};
	if (PadInventoryCells(&theirs) && PadOurCells(&ours) && ours.x + ours.width > theirs.x + 4 && theirs.x + theirs.width > ours.x + 4) PadFail("the inventory stayed in the middle, the charms lie over it", true);
}
void PadStep(int passed) {
	using Phase = OneTabState::Phase;
	const PadLook now = PadSee();
	const bool    may = !OneTab.gaveUp && !OneTab.heldOff && BundleOn();
	OneTab.ms += passed;
	OneTab.away = now.frame || now.inventory ? 0 : OneTab.away + passed;
	if (OneTab.away >= 300) { OneTab.heldOff = false; OneTab.brief = 0; }   // the menu is closed, not only for a moment
	if (OneTab.closing > 0 && OneTab.phase != Phase::Shown) {
		--OneTab.closing;
		if (PadIsOpen()) (void)Panels->closePanel(Ctx, PadPanel); else OneTab.closing = 0;
	}
	switch (OneTab.phase) {
	case Phase::Idle:
		if (!now.Tab() || !may || PadIsOpen()) break;
		PadTo(Phase::Settling);
		OneTab.pointer = false;
		PadRemember();
		(void)PadToRight();   // at once, so that the look for one window is not seen first. Right as well for every other window that may come
		break;
	case Phase::Settling:   // another window may come with it: the stash, the mercenary, the Armory
		if (!now.Tab() || !may) PadTo(Phase::Idle);
		else if (OneTab.ms >= 50) PadOpen(now);
		break;
	case Phase::Shown: PadShown(now, passed); if (OneTab.open >= 1000) OneTab.bad = OneTab.brief = 0; break;
	case Phase::Gone:   // it closed. By the player, with the tab, or did the game not want it?
		if (!now.Tab()) { if ((OneTab.lost += passed) >= 100) PadEnd(false, now.frame); break; }
		OneTab.lost = 0;
		if (OneTab.ms < 300) break;
		if (OneTab.open < 1000) PadFail("the window was closed after " + std::to_string(OneTab.open) + " ms, the tab is still open", false);
		if (OneTab.phase == Phase::Gone) PadEnd(true, now.frame);
		break;
	case Phase::Done:   // until the tab was left
		OneTab.lost = now.Tab() ? 0 : OneTab.lost + passed;
		if (OneTab.lost >= 100) PadTo(Phase::Idle);
		break;
	}
	if ((PadMoved.panel != nullptr || PadMoved.plate) && ((OneTab.phase != Phase::Shown && OneTab.phase != Phase::Settling) || !now.Tab() || (OneTab.phase == Phase::Shown && !PadIsOpen()))) PadToMiddle(PadSee());
}

void PadTick(int after) noexcept;
template <int Passed> void __cdecl PadTurn(const D2RL::PluginContext*, void*) noexcept {
	OneTab.ticking = false;
	try { PadStep(Passed); } catch (...) {}
	using Phase = OneTabState::Phase;
	if (OneTab.looks > 0) --OneTab.looks;
	if (OneTab.phase == Phase::Shown && OneTab.open >= 1000 && OneTab.lost == 0) PadTick(100);
	else if (OneTab.looks > 0 || OneTab.closing > 0 || OneTab.phase == Phase::Shown || OneTab.phase == Phase::Settling || OneTab.phase == Phase::Gone) PadTick(50);
}
void PadTick(int after) noexcept {
	if (std::exchange(OneTab.ticking, true)) return;
	const auto r = after == 0 ? Threads->runOnUiThread(Ctx, PadTurn<0>, nullptr) : Threads->runOnUiThreadAfter(Ctx, static_cast<std::uint32_t>(after), after == 100 ? PadTurn<100> : PadTurn<50>, nullptr);
	if (r != D2RL::Threads::Result::Success) OneTab.ticking = false;
}
void PadKick() noexcept {   // a window opened or closed. Nothing is done inside the listener
	OneTab.looks = 12;
	PadTick(0);
}

// ---- the key, the console and the button ----------------------------------------------------------------------------------------------------------------------
// With a controller the window for the mouse stands alone at the side, and B does not close it. So it comes only over the open inventory, and only when there
// is no window for the controller in this start.
auto HireListOpen() noexcept -> bool {   // the game's list of mercenaries and the one of the Merc Bundle: our window would lie on it
	if (Widgets == nullptr) return false;
	for (const char* const name : {"HireMenuPanel", "skorbis-merc-bundle/MercList"}) {
		PadHandle            list = D2RL::Widgets::InvalidHandle;
		D2RL::Widgets::State state {};
		if (Widgets->findPanel(Ctx, name, &list) == PadResult::Success && Widgets->getWidgetState(Ctx, list, &state) == PadResult::Success && state.visible != 0) return true;
	}
	return false;
}
auto ToggleWindow(const D2RL::PluginContext* c) noexcept -> D2RL::Panels::Result {
	try {
		if (!PanelOpen(c) && HireListOpen()) return D2RL::Panels::Result::Success;
		if (!ControllerNow(c) || PanelOpen(c)) return Panels->togglePanel(c, Panel);
		if (PadPanel != D2RL::Panels::InvalidHandle && !OneTab.gaveUp) {
			Say(c, PadIsOpen() ? "The Charm Inventory is open already." : OneTab.on && PadSee().Tab() ? "Close the menu, then open the Inventory again." : OneTab.on ? "With a controller: open the Inventory." : "With a controller: open the tab \"Charm Inventory\".");
			return D2RL::Panels::Result::Success;
		}
		if (PadSee().Tab()) return Panels->togglePanel(c, Panel);
		Say(c, "With a controller: open the Inventory, then press the key.");
		return D2RL::Panels::Result::Success;
	} catch (...) { return D2RL::Panels::Result::Unavailable; }
}
void ToggleNow(const D2RL::PluginContext* context) noexcept {   // UI thread
	if (!Active || !FeaturesOn) return;
	const auto r = ToggleWindow(context);
	if (r != D2RL::Panels::Result::Success) {
		char line[120];
		std::snprintf(line, sizeof(line), "Charm Inventory: togglePanel failed (result %u).", static_cast<unsigned>(r));
		context->LogInfo(line);
	}
}
auto PadWay() -> std::string {
	if (PadPanel == D2RL::Panels::InvalidHandle) return "no window";
	const std::string way = OneTab.gaveUp ? "no window by itself" : OneTab.on ? (OneTab.watch ? "one tab (only watching)" : "one tab") : "a tab of its own";
	return way + (OneTab.why.empty() ? "" : " (" + OneTab.why + ")") + (PadIsOpen() ? ", OPEN" : "");
}

// ---- during the load ------------------------------------------------------------------------------------------------------------------------------------------------

auto RegisterRoute() -> std::string {   // the tab of its own
	const D2RL::Panels::ControllerRouteRegistration route {D2RL::Panels::ControllerRouteRegistrationSize, D2RL::Panels::ControllerRouteFlags::PairWithPlayerInventory, PadPanel,
		D2RL::Panels::ControllerRoutePlacement::AfterPlayerInventory, 0, "@d2r:skCharmInventory"};
	D2RL::Panels::ControllerRouteHandle handle = D2RL::Panels::InvalidControllerRouteHandle;
	const auto r = Panels->registerControllerRoute(Ctx, &route, &handle);
	if (r == D2RL::Panels::Result::Success) return "controller tab ok";
	(void)Panels->unregisterPanel(Ctx, PadPanel);
	PadPanel = D2RL::Panels::InvalidHandle;
	return "no controller tab (route " + std::to_string(static_cast<unsigned>(r)) + ")";
}
// What fails here only takes the controller's window away.
auto RegisterPad(const D2RL::PluginContext* context) -> std::string {
	const std::string id = std::string("CharmPad_") + Size.key;
	D2RL::Panels::PanelRegistration pr {};
	pr.structSize = D2RL::Panels::PanelRegistrationSize;
	pr.flags      = D2RL::Panels::PanelFlags::CloseOnEscape | D2RL::Panels::PanelFlags::GameplayLeftSlot;
	pr.localId    = id.c_str();
	if (const auto r = Panels->registerPanel(context, &pr, &PadPanel); r != D2RL::Panels::Result::Success) {
		PadPanel = D2RL::Panels::InvalidHandle;
		return "no controller tab (registerPanel " + std::to_string(static_cast<unsigned>(r)) + ")";
	}
	const D2RL::Panels::PlayerPageGridBinding bind {D2RL::Panels::PlayerPageGridBindingSize, 0, PadPanel, Page, "skorbis-qol-bundle/CharmGrid"};
	if (const auto r = Panels->bindPlayerPageGrid(context, &bind); r != D2RL::Panels::Result::Success) {
		(void)Panels->unregisterPanel(context, PadPanel);
		PadPanel = D2RL::Panels::InvalidHandle;
		return "no controller tab (grid " + std::to_string(static_cast<unsigned>(r)) + ")";
	}
	OneTab.watch      = CfgText(Sect, "controller_one_tab", "true") == "watch";
	const bool wanted = OneTab.watch || CfgBool(Sect, "controller_one_tab", true);
	const bool failed = PadFailedBefore(wanted && !OneTab.watch);
	if (!wanted) OneTab.why = "controller_one_tab is off";
	else if (TakeOnly) OneTab.why = "the size is not known";
	else if (failed) OneTab.why = "one tab did not work in an earlier start";
	else if (!D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceUnregisterNpcMenuEntryFieldEnd) || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRunOnUiThreadAfterFieldEnd)
		|| !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceSetTabSelectionFieldEnd)) OneTab.why = "this D2RLoader lacks a service it needs";
	else {
		OneTab.on = true;
		return "controller: one tab with the inventory";
	}
	return RegisterRoute() + ": " + OneTab.why;
}
void PadAfterListener(bool listens) {   // still in the load: a tab of its own can only be had here
	if (!OneTab.on || listens) return;
	OneTab.on  = false;
	OneTab.why = "the loader did not take the listener for the windows";
	Ctx->LogInfo(("Charm Inventory: " + RegisterRoute() + ": " + OneTab.why + ".").c_str());
}
