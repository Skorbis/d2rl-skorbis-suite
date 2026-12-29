// The Armory with a controller, opened from the stash (part of armory_window.cpp): the row Stash / Armory / Vault, the View button and the frame (pad_row.h).
//   Stash    While the stash is open with a controller the row stands over it and View goes on to the Armory: ours opens in the place of the stash, the
//            inventory stays beside it. The game takes its frame away with the stash, so we open it again and close it when our window goes.
//   Armory   LB and RB stay on our pages (PadAlone: the frame is ours), B and Menu close everything, View goes on to the Vault, or back to the stash.
//   Vault    The Safeguards Bundle does the rest (vault_window.cpp), also the row over the stash when the Armory has no window for a controller.
//   Input    The place Row of the listener in first_clicks.cpp, only while the row stands over the stash, and until View is let go.

SkPadRow::Row    PadBar;
std::atomic_bool PadRowOn {false}, PadRowTook {false};     // the row stands over the stash; View went down there
bool             PadRowListens = false;
Clock::time_point PadOpenedAt {};
Clock::time_point PadLeftAt {};                              // we left the frame for the stash that opens now
int              PadKeeps = 0;

auto PadOthers() -> bool {   // a window of the game but the map and the inventory
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	const auto bit = [](D2RL::Panels::StockPanel panel) { return 1ULL << static_cast<std::uint32_t>(panel); };
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.openStockPanels & ~(bit(D2RL::Panels::StockPanel::Automap) | bit(D2RL::Panels::StockPanel::PlayerInventory))) != 0;
}
auto PadThere() -> unsigned {   // the windows View goes to
	return SkPadRow::Bit(SkPadRow::Stash) | SkPadRow::Bit(SkPadRow::Armory) | (RowVault() ? SkPadRow::Bit(SkPadRow::Vault) : 0U);
}
void PadBarDraw() {
	if (!PlateThere()) PadBar.Frame(true);
	PadBar.Draw(SkPadRow::Armory, RowStill(From) ? PadThere() : SkPadRow::Bit(SkPadRow::Armory), SkPadRow::Right::Inventory);
}
// The game takes its frame away a moment after the stash has closed: looked at often in the first half second, so that nobody sees it go
void __cdecl PadBarKeep(const D2RL::PluginContext*, void*) noexcept {
	try {
		if (!PadAlone || !IsOpen(PadPanel) || --PadKeeps < 0) return;
		if (!PlateThere()) PadBarDraw();
		(void)Threads->runOnUiThreadAfter(Ctx, 15, PadBarKeep, nullptr);
	} catch (...) {
	}
}
void PadAloneEnds(bool frame) {   // frame = nobody else needs it
	if (!std::exchange(PadAlone, false)) return;
	PadBar.Hide();
	if (frame && !PadOthers()) PadBar.Frame(false);
}
void PadOpen() {   // View over the stash, or the key
	if (!On() || IsOpen(PadPanel)) return;
	if (!PadBar.Usable()) { PadOut("Open your stash or your inventory once, then try again."); return; }
	if (HandFull()) { PadOut("Put the item in your hand down first."); return; }
	Closed();
	From = RowStart();
	if (StashThere()) {
		PadStash     = PadHere();
		PadStashOnly = StashChronicleOnly();
	}
	AtStash(Pad::Near(PadStash, PadHere()), PadStashOnly);
	PadAlone = true;                                          // before it opens: its first look asks
	if (const auto r = Panels->openPanel(Ctx, PadPanel); r != D2RL::Panels::Result::Success) {
		PadAlone = false;
		AtStash(false);
		Ctx->LogInfo(("Armory window: it does not open with a controller, result " + std::to_string(static_cast<unsigned>(r))).c_str());
		return;
	}
	if (StashThere()) (void)Panels->closeStockPanel(Ctx, D2RL::Panels::StockPanel::Stash);
	if (!InventoryThere()) (void)Panels->openStockPanel(Ctx, D2RL::Panels::StockPanel::PlayerInventory);
	PadLeftAt   = {};
	PadOpenedAt = Clock::now();
	PadRowOn.store(false);
	PadBarDraw();
	PadKeeps = 40;
	(void)Threads->runOnUiThreadAfter(Ctx, 15, PadBarKeep, nullptr);
}
void PadGoOn() {   // View in the Armory: to the vault, else back to the stash
	if (HandFull()) { PadSay("Put the item in your hand down first."); return; }
	const auto from = RowStill(From) ? From : SkWindowRow::Start {};
	if (from.from == SkWindowRow::Nowhere) return;
	const bool vault = RowVault() && RowToVault(from);          // it opens over this one and takes the frame
	(void)Panels->closePanel(Ctx, PadPanel);
	if (vault && InventoryThere()) (void)Panels->closeStockPanel(Ctx, D2RL::Panels::StockPanel::PlayerInventory);
	if (!IsOpen(PadPanel)) Closed();
	if (vault) { PadAlone = false; return; }                 // the row is the vault's now
	PadAloneEnds(false);
	if (RowBack(from)) PadLeftAt = Clock::now(); else PadBar.Frame(false);
}
void __cdecl Poll(const D2RL::PluginContext*, void*) noexcept;
void __cdecl PadFromStashOnUi(const D2RL::PluginContext*, void*) noexcept {
	try {
		if (StashThere()) PadOpen();
		if (PadAlone) Poll(Ctx, nullptr);                        // filled at once
	} catch (...) {
	}
}
auto __cdecl PadRowInput(const D2RL::PluginContext*, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult {
	using namespace D2RL::Input;
	if (event == nullptr || event->kind == InputEventKind::Axis || event->code != Pad::Select) return InputEventResult::Native;
	if (event->kind == InputEventKind::Repeat) return PadRowTook.load() ? InputEventResult::Consume : InputEventResult::Native;
	if (event->kind != InputEventKind::Down) return PadRowTook.exchange(false) ? InputEventResult::Consume : InputEventResult::Native;
	if (!PadRowOn.load() || (event->remap != 0 && event->remap != event->code)) return InputEventResult::Native;
	PadRowTook.store(true);
	(void)Threads->runOnUiThread(Ctx, PadFromStashOnUi, nullptr);
	return InputEventResult::Consume;
}

void PadRowPoll() {   // window open or closed: ten times a second
	const bool ours = IsOpen(PadPanel);
	if (PadAlone && ours && PadOthers() && Clock::now() - PadOpenedAt > std::chrono::milliseconds(500) && !HandFull()) {   // a key opened another window of the game: the frame is the game's now
		Ctx->LogInfo("Armory pad: closed, the game opened a window of its own");
		(void)Panels->closePanel(Ctx, PadPanel);
		PadAloneEnds(false);
		return;
	}
	if (PadAlone && ours) PadBarDraw();
	else if (PadAlone && !InventoryThere()) PadAloneEnds(true);   // closed in another way than with our buttons
	if (PadLeftAt != Clock::time_point {}) {   // the stash should be there by now, then the frame is the game's again
		if (StashThere() || ours) PadLeftAt = {};
		else if (Clock::now() - PadLeftAt > std::chrono::milliseconds(900)) {
			PadLeftAt = {};
			PadBar.Frame(false);
			Ctx->LogInfo("Armory pad: the stash did not open again");
		}
	}
	const bool row = PadOff.empty() && On() && !ours && StashThere() && ControllerNow() && PadBar.Ready();
	if (row) {
		if (!PadRowListens) PadRowListens = FirstClicks(Ctx, FirstClicksOf::Row, PadRowInput);
		PadBar.Draw(SkPadRow::Stash, PadRowListens ? PadThere() : SkPadRow::Bit(SkPadRow::Stash), SkPadRow::Right::Game);
	} else if (PadRowOn.load() && !PadAlone) PadBar.Hide();
	PadRowOn.store(row && PadRowListens);
	if (!row && PadRowListens && !PadRowTook.load()) PadRowListens = !FirstClicks(Ctx, FirstClicksOf::Row, nullptr);
}
