// The Chronicle tab with a controller (part of chronicle_tab.cpp; rules without the game: chronicle_pad.h; widgets: mod.js padChronicle).
//   Focus    ChPadGo, a button over our whole plate that shows nothing, takes the game's focus. While it has it, the D-pad, the left stick and the
//            buttons are ours, and our own mark moves over the button rows, the places, the copies and the letters. To the right of the last
//            place the press goes to the game: it leads to the inventory. From there the game's own way to the left comes back.
//   A        a button: choose; a place: to its copies (with the item text); a copy: take it out; a letter: pick
//   X        on our side: name search (letters: delete); on an item of the inventory: put it in. The game would DROP the item with X on this tab,
//            so the game never gets X while the tab is open, whatever has the focus
//   With an item in the hand: A on our side or X anywhere puts it in
//   Y        All / Have / Missing (letters: space)     LB / RB   page, after the last one the next type     B   one step back, then the game closes
//   LT / RT are the stash tabs of the game (nothing while Stash Anywhere shows only this tab), Start and Select stay the game's too.
// Our button line lies over the game's while one of ours is meant. Thread: the listener only queues, everything else runs on the UI thread.
// With a jump of the stash search on its way (stash_pad.inc) the buttons are its own.

void Queue(int kind, float x, float y, int arg);
auto HoldsItem() -> bool;
auto Visible(WH h) -> bool;
using Pad_ = D2RL::Input::ControllerButton;
constexpr auto Bit(Pad_ b) -> std::uint32_t { return static_cast<std::uint32_t>(b); }

const D2RL::InputService* Input = nullptr;
D2RL::Input::ListenerHandle PadListener = D2RL::Input::InvalidListenerHandle;
std::atomic<bool> PadLive {false}, PadOurs {false}, PadNone {false}, PadOut {false}, PadBack {false};   // tab open with a controller / the focus is ours / nobody has it / right leads out / B is ours
std::atomic<int>  PadWay {0};                  // the direction that is held, a D-pad bit
Chronicle::Area   PadArea = Chronicle::Area::Places;
int  PadCell = 0, PadButtonAt = 0, PadCopy = 0, PadKey = 14;   // the mark: place of the page, button, copy, letter (14 = t)
bool PadPut = false;                           // an item was just put in: its place shows although the focus is in the inventory
Chronicle::PadFocus PadHas = Chronicle::PadFocus::None;
bool PadKnown = false;                         // the item with the focus has a place here
bool PadEmpty = false;                         // the mark went to the filter only because the page is empty
bool HandKnown = false;                        // the item in the hand has a place here
int  PadGrab = 0;                              // so many polls more our button is given the focus
bool CubeHidden = false;

auto PadButtons() -> std::vector<Chronicle::ButtonPlace> { return Chronicle::ButtonPlaces(Kind, OpenCat(), !Chronicle::Words(Query).empty()); }
auto PadView() -> const Chronicle::View& { return Views[static_cast<std::size_t>(Page)]; }
auto PadMark(const std::vector<StashPad::Spot>& all) -> const StashPad::Spot* {
	for (const auto& s : all) if (s.kind == (PadArea == Chronicle::Area::Buttons ? Chronicle::SpotButton : Chronicle::SpotPlace) && s.arg == (PadArea == Chronicle::Area::Buttons ? PadButtonAt : PadCell)) return &s;
	return nullptr;
}

// after every change: the mark stands on something that is there, and the chosen place is the one under it
void PadSync() {
	using enum Chronicle::Area;
	const int cells = static_cast<int>(PadView().cells.size()), buttons = static_cast<int>(PadButtons().size());
	PadButtonAt = std::clamp(PadButtonAt, 0, buttons - 1);
	PadCell = std::clamp(PadCell, 0, (std::max)(0, cells - 1));
	if (!PadOurs.load() && PadArea != Buttons) PadArea = Places;          // the focus went away: letters and copies close
	if (cells == 0 && (PadArea == Places || PadArea == List)) { PadArea = Buttons; PadButtonAt = Chronicle::KindN + static_cast<int>(Filter_); PadEmpty = true; }   // nothing on the page: the filter
	else if (cells > 0 && PadEmpty) { PadEmpty = false; if (PadArea == Buttons) PadArea = Places; }
	if (PadOurs.load()) PadPut = false;
	if (!PadPut) Chosen = PadOurs.load() && (PadArea == Places || PadArea == List) ? PadView().cells[static_cast<std::size_t>(PadCell)].place : -1;
	const int copies = Chosen < 0 ? 0 : static_cast<int>(Chronicle::CopiesOf(Copies, Chosen).size());
	if (PadArea == List && copies == 0) PadArea = Places;               // the last one was taken out
	PadCopy = PadArea == List ? std::clamp(PadCopy, 0, copies - 1) : 0;
	CopyScroll = std::clamp(CopyScroll, (std::max)(0, PadCopy - CopyRows + 1), PadCopy);
	bool out = false;
	if (PadArea == Places || PadArea == Buttons) {
		const auto all = Chronicle::PadSpots(PadButtons(), PadView());
		const auto* now = PadMark(all);
		out = now != nullptr && Chronicle::PadNext(all, *now, StashPad::Right) == nullptr;
	}
	PadOut.store(out);
	PadBack.store(PadArea == List || PadArea == Letters || !Query.empty());
}
void PadShowPlace(int place) {   // the mark goes to this place, if the page has it
	const auto& cells = PadView().cells;
	for (std::size_t i = 0; i < cells.size(); ++i) if (cells[i].place == place) PadCell = static_cast<int>(i);
	PadArea = Chronicle::Area::Places;
}

void PadReadFocus() {
	D2RL::Widgets::UiFocus f {};
	f.structSize = D2RL::Widgets::UiFocusSize;
	PadHas = Chronicle::PadFocus::None;
	PadKnown = false;
	if (widgets->getUiFocus(Ctx, &f) == D2RL::Widgets::Result::Success && (f.focused.flags & D2RL::Widgets::FocusPresent) != 0) {
		const std::string_view name = f.focused.widgetName;
		PadHas = name.ends_with("ChPadGo") ? Chronicle::PadFocus::Ours : Chronicle::PadFocus::Other;
		if ((f.focused.flags & D2RL::Widgets::FocusItemSlot) != 0 && f.focused.item != D2RL::InvalidUnitHandle) {
			PadHas = Chronicle::PadFocus::Item;
			D2RL::Items::ItemInfo info {};
			info.structSize = D2RL::Items::ItemInfoSize;
			PadKnown = ItemSvc->getItemInfoForUnit(Ctx, f.focused.item, &info) == D2RL::Items::Result::Success && info.container == ItemContainer::Inventory && PlaceOfItem(info) >= 0;
		}
	}
	PadOurs.store(PadHas == Chronicle::PadFocus::Ours);
	PadNone.store(PadHas == Chronicle::PadFocus::None);
}
void PadTake() { if (W.padGo != None && widgets->focusWidget(Ctx, W.padGo) == D2RL::Widgets::Result::Success) PadReadFocus(); }
// The stick has no press that the game could lead to the right: the game's pointer goes to the first cell of the inventory, the focus follows it.
void PadLeave() {
	WH panel = None, grid = None;
	for (const char* name : {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"})
		if (grid == None && widgets->findPanel(Ctx, name, &panel) == D2RL::Widgets::Result::Success && Visible(panel)) (void)widgets->findWidget(Ctx, panel, "grid", &grid);
	D2RL::Widgets::ScreenRect r {};
	const HWND window = GetForegroundWindow();
	DWORD process = 0;
	(void)GetWindowThreadProcessId(window, &process);
	if (grid == None || process != GetCurrentProcessId() || widgets->getWidgetScreenRect(Ctx, grid, &r) != D2RL::Widgets::Result::Success || r.width < 10) return;
	POINT at {static_cast<LONG>(r.x + r.width / 20), static_cast<LONG>(r.y + r.width / 20)};   // ten cells
	if (ClientToScreen(window, &at) != 0) (void)SetCursorPos(at.x, at.y);
}

// ---- drawing ---------------------------------------------------------------------------------------------------------------------
void PadDraw() {   // everything below the search line, our mark, the letters, the button line
	using enum Chronicle::Area;
	const bool ours = PadOurs.load(), open = Chosen >= 0;
	const auto copies = Chronicle::CopiesOf(Copies, Chosen);
	Vis(W.foot, false);
	Place(W.infoBack, PadBoxX, PadBoxY, PadBoxW, PadBoxH); Vis(W.infoBack, true);
	Place(W.padLine, PadBoxX + PadLineX, PadBoxY + 14, 2, PadBoxH - 28); Vis(W.padLine, open);
	const bool set = open && Chronicle::Entries[Chosen].kind == Chronicle::KSet;
	for (const WH h : {W.nameU, W.nameS}) { Place(h, PadTextX, PadTitleY, PadTextW, TitleH); Vis(h, open && (h == W.nameS) == set); }
	Place(W.info, PadTextX, PadInfoY, PadTextW, InfoH);
	if (open) { Text(set ? W.nameS : W.nameU, NameOf(Chosen)); Text(W.info, InfoOf(Chosen, static_cast<int>(copies.size()))); }
	Vis(W.info, open);
	const bool note = !Note.empty() && Clock::now() - NoteAt < std::chrono::seconds(8);
	for (const WH h : {W.hint, W.note}) { if (open) Place(h, PadTextX, PadNoteY, PadTextW, PadNoteH); else Place(h, PadTextX, PadBoxY, PadBoxW - 2 * (PadTextX - PadBoxX), PadBoxH); }
	if (note) Text(W.note, Note);
	Vis(W.note, note);
	Text(W.hint, open ? "" : "Press " + std::string(Chronicle::SignX) + " on an item in your inventory to put it in.");
	Vis(W.hint, !note && !open);
	const Kept* under = nullptr;
	for (int i = 0; i < CopyRows; ++i) {
		const WH h = W.row[static_cast<std::size_t>(i)];
		const std::size_t at = static_cast<std::size_t>(CopyScroll + i);
		const bool on = open && at < copies.size();
		Place(h, PadCopyX + BoxPad, PadCopyY + CopyH * i, PadCopyW - 2 * BoxPad, CopyH);
		if (on) Text(h, RowText(copies[at]));
		Vis(h, on);
		if (on && PadArea == List && static_cast<int>(at) == PadCopy) { under = KeptOf(copies[at]); Place(W.hov, PadCopyX, PadCopyY + CopyH * i, PadCopyW, CopyH); }
	}
	Vis(W.hov, under != nullptr);
	DrawTip(under);

	const auto buttons = PadButtons();
	const bool onButton = ours && PadArea == Buttons;
	if (onButton) { const auto& b = buttons[static_cast<std::size_t>(PadButtonAt)]; Place(W.padOn, b.x - 2 * EdgeW, b.y - 2 * EdgeW, b.w + 4 * EdgeW, b.h + 4 * EdgeW); }
	Vis(W.padOn, onButton);
	const bool keys = ours && PadArea == Letters;
	if (keys) Place(W.padKeyOn, KeyX + PadKey % KeyCols * KeyStepX, KeyY + PadKey / KeyCols * KeyStepY, KeyW, KeyH);
	Vis(W.padKeys, keys);
	const std::string text = Chronicle::PadLine({PadHas, PadArea, static_cast<int>(copies.size()), !Query.empty(), Holding.load() ? HandKnown : PadKnown, Holding.load(), Only.load()});
	if (!text.empty()) Text(W.padHint, text);
	Vis(W.padBar, !text.empty());
	Vis(W.padHint, !text.empty());
	Vis(W.padGo, true);
}

// ---- buttons ---------------------------------------------------------------------------------------------------------------------
void PadPutHand() {
	if (Clock::now() - SentAt < std::chrono::milliseconds(700)) return;
	PadPut = false;
	if (const int place = PutHand(); place >= 0) { PadPut = true; PadShowPlace(place); }
}
void PadPutIn() {   // X somewhere else than on our side
	if (HoldsItem()) { PadPutHand(); return; }
	D2RL::Widgets::UiFocus f {};
	f.structSize = D2RL::Widgets::UiFocusSize;
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	if (widgets->getUiFocus(Ctx, &f) != D2RL::Widgets::Result::Success || (f.focused.flags & D2RL::Widgets::FocusItemSlot) == 0 || f.focused.item == D2RL::InvalidUnitHandle
		|| ItemSvc->getItemInfoForUnit(Ctx, f.focused.item, &info) != D2RL::Items::Result::Success) return;   // nothing under the focus
	if (Clock::now() - SentAt < std::chrono::milliseconds(700)) return;   // a second press at once: another item can have come under the focus
	PadPut = false;
	if (info.container != ItemContainer::Inventory) { Say("Only an item in your inventory can be put in."); return; }
	const int place = PlaceOfItem(info);
	if (place < 0) { Say("This item has no place in the Chronicle."); return; }
	PutIn(info, place);
	if (Chosen == place) { PadPut = true; PadShowPlace(place); }
}
void PadTurn(int step) {   // LB, RB
	if (!Chronicle::Words(Query).empty()) { Page = std::clamp(Page + step, 0, static_cast<int>(Views.size()) - 1); }
	else if (Page + step >= 0 && Page + step < static_cast<int>(Views.size())) Page += step;
	else {
		const auto g = Chronicle::NextGroup({Kind, OpenCat(), OpenType()}, step);
		Kind = g.kind;
		Cat[static_cast<std::size_t>(Kind)] = g.cat;
		if (g.type >= 0) Type[static_cast<std::size_t>(g.cat)] = g.type;
		Page = 0;
		BuildViews();
		if (step < 0) Page = static_cast<int>(Views.size()) - 1;
	}
	PadCell = 0;
	PadArea = Chronicle::Area::Places;
	PadPut = false;
}
void PadStep(int way) {
	using enum Chronicle::Area;
	if (PadArea == Letters) {
		const int to = Chronicle::NextKey(PadKey, way);
		if (to >= 0) PadKey = to;
		else if (!PadView().cells.empty()) { PadArea = Places; PadCell = 0; }   // up and out: to the items that were found
	} else if (PadArea == List) {
		if (way == StashPad::Up) PadCopy = (std::max)(0, PadCopy - 1); else if (way == StashPad::Down) ++PadCopy;   // PadSync ends it
	} else {
		const auto all = Chronicle::PadSpots(PadButtons(), PadView());
		const auto* now = PadMark(all);
		const auto* to = now == nullptr ? nullptr : Chronicle::PadNext(all, *now, way);
		if (to == nullptr) return;
		PadArea = to->kind == Chronicle::SpotButton ? Buttons : Places;
		(PadArea == Buttons ? PadButtonAt : PadCell) = to->arg;
	}
}
void PadPress(int code, bool stick) {   // UI thread
	using enum Chronicle::Area;
	const auto button = static_cast<Pad_>(code);
	if (button == Pad_::LeftBumper || button == Pad_::RightBumper) { if (PadArea != Letters && PadArea != List) PadTurn(button == Pad_::RightBumper ? 1 : -1); return; }
	if (!PadOurs.load()) { if (button == Pad_::X) PadPutIn(); else if (PadNone.load()) PadTake(); return; }
	Note.clear();
	switch (button) {
	case Pad_::DPadUp: case Pad_::DPadDown: case Pad_::DPadLeft: case Pad_::DPadRight:
		if (stick && button == Pad_::DPadRight && PadOut.load()) {
			PadLeave();
			PadWay.store(0);
		} else PadStep(code);
		break;
	case Pad_::A:
		if (PadArea != Letters && HoldsItem()) PadPutHand();
		else if (PadArea == Letters) { if (Query.size() < 40) { Query.push_back(Chronicle::PadKeys[PadKey]); Page = PadCell = 0; } }
		else if (PadArea == Buttons) {
			const auto b = PadButtons()[static_cast<std::size_t>(PadButtonAt)];
			PushButton(b.act, b.arg);
			BuildViews();
			const auto now = PadButtons();   // the same button in the new rows
			for (std::size_t i = 0; i < now.size(); ++i) if (now[i].act == b.act && now[i].arg == b.arg) PadButtonAt = static_cast<int>(i);
			PadCell = 0;
		} else if (PadArea == Places) { if (Chosen >= 0 && !Chronicle::CopiesOf(Copies, Chosen).empty()) { PadArea = List; PadCopy = CopyScroll = 0; } }
		else {
			if (Clock::now() - SentAt < std::chrono::milliseconds(700)) return;   // pressed twice: the list moved up, it would take the next copy too
			const auto copies = Chronicle::CopiesOf(Copies, Chosen);
			if (static_cast<std::size_t>(PadCopy) < copies.size()) if (const Kept* k = KeptOf(copies[static_cast<std::size_t>(PadCopy)]); k != nullptr) TakeOut(*k);
		}
		break;
	case Pad_::X:
		if (HoldsItem()) PadPutHand();
		else if (PadArea == Letters) { Chronicle::DropLast(Query); Page = PadCell = 0; }
		else if (PadArea != List) PadArea = Letters;
		break;
	case Pad_::Y:
		if (PadArea == Letters) { if (!Query.empty() && Query.size() < 40) Query.push_back(' '); }
		else if (PadArea != List) {
			const int place = Chosen;
			Filter_ = static_cast<Chronicle::Filter>((static_cast<int>(Filter_) + 1) % FilterN);
			Page = 0;
			BuildViews();
			if (PadArea == Places) for (std::size_t v = 0; v < Views.size(); ++v) for (const auto& c : Views[v].cells) if (c.place == place) { Page = static_cast<int>(v); PadShowPlace(place); }
		}
		break;
	case Pad_::B:
		if (PadArea == List) PadArea = Places;
		else if (!Query.empty()) { Query.clear(); Page = PadCell = 0; }
		else if (PadArea == Letters) PadArea = Places;
		break;
	default: break;
	}
}

auto __cdecl OnPadInput(const D2RL::PluginContext*, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult {
	using namespace D2RL::Input;
	static std::uint32_t owned = 0;           // buttons whose press the game did not get
	static bool was = false, rest = false;    // rest = the stick came here pushed: first it must come back to the middle
	static int stick = 0;
	static float last = 0;                    // how far it was pushed before
	if (event == nullptr || event->device != InputDevice::Controller) return InputEventResult::Native;
	const bool live = PadLive.load() && !Covered.load() && !StashSearchPadBusy(), ours = live && PadOurs.load();
	if (event->kind == InputEventKind::Axis) {
		if (event->code != static_cast<std::uint32_t>(ControllerAxis::LeftStick)) return InputEventResult::Native;
		const float x = event->axisX, y = event->axisY, push = x * x + y * y;
		if (ours && !was) rest = last >= 0.16F;
		was = ours;
		last = push;
		if (!ours) { stick = 0; return InputEventResult::Native; }
		if (push < 0.16F) rest = false;
		int way = 0;
		if (!rest && push > (stick != 0 ? 0.16F : 0.36F)) way = std::fabs(x) > std::fabs(y) ? (x > 0 ? StashPad::Right : StashPad::Left) : (y > 0 ? StashPad::Up : StashPad::Down);
		if (way != stick) {
			stick = way;
			PadWay.store(way);
			try { if (way != 0) Queue(10, 1, 0, way); } catch (...) {}
		}
		return InputEventResult::Consume;
	}
	const std::uint32_t code = event->code;
	constexpr std::uint32_t Ways = 0x000F;    // the four of the D-pad
	if (event->kind == InputEventKind::Repeat) return (owned & code) != 0 ? InputEventResult::Consume : InputEventResult::Native;
	if (event->kind != InputEventKind::Down) {
		if ((code & Ways) != 0 && PadWay.load() == static_cast<int>(code)) PadWay.store(0);
		if ((owned & code) == 0) return InputEventResult::Native;
		owned &= ~code;
		return InputEventResult::Consume;
	}
	// only the Chronicle tab is open here: LT and RT, also as what another plugin made of a button, change no tab
	constexpr std::uint32_t Turn = Bit(Pad_::LeftTrigger) | Bit(Pad_::RightTrigger);
	if (Only.load() && ((code | event->remap) & Turn) != 0) { owned |= code; return InputEventResult::Consume; }
	if (!live || (event->remap != 0 && event->remap != code)) return InputEventResult::Native;   // the loader fills in the button itself
	constexpr std::uint32_t Any = Bit(Pad_::X) | Bit(Pad_::LeftBumper) | Bit(Pad_::RightBumper);
	constexpr std::uint32_t Mine = Any | Ways | Bit(Pad_::A) | Bit(Pad_::B) | Bit(Pad_::Y) | Bit(Pad_::LeftStick) | Bit(Pad_::RightStick);
	constexpr std::uint32_t Lost = Any | Bit(Pad_::DPadUp) | Bit(Pad_::DPadDown) | Bit(Pad_::DPadLeft) | Bit(Pad_::A) | Bit(Pad_::Y);   // nobody has the focus: ours takes it
	if ((code & (ours ? Mine : PadNone.load() ? Lost : Any)) == 0) return InputEventResult::Native;
	if (code == Bit(Pad_::B) && !PadBack.load()) return InputEventResult::Native;            // the game closes the stash
	if (code == Bit(Pad_::DPadRight) && PadOut.load()) return InputEventResult::Native;      // the game leads to the inventory
	if (ours && (code & Ways) != 0) PadWay.store(static_cast<int>(code));
	owned |= code;
	try { Queue(10, 0, 0, static_cast<int>(code)); } catch (...) {}
	return InputEventResult::Consume;
}

// from Poll, ten times a second: the focus, the way that is held, the cube under our plate
void PadPoll(bool on) {
	static int held = 0;
	static Clock::time_point since {};
	static bool was = false;
	const bool live = Pad && Shown && on;
	if (live && !was) { PadGrab = 12; PadArea = Chronicle::Area::Places; PadCell = 0; PadPut = false; }
	was = live;
	// The cube of the tabs Socketables and Materials stands under our plate: its cells must not take the focus.
	if (Pad && W.cube != None) {
		if (Shown && Visible(W.cube)) { (void)widgets->setWidgetVisible(Ctx, W.cube, false); CubeHidden = true; }
		else if (!Shown && CubeHidden) { CubeHidden = false; if (std::uint32_t tab = 0; widgets->getTabSelection(Ctx, W.tabs, &tab) == D2RL::Widgets::Result::Success && tab > static_cast<std::uint32_t>(TabIndex)) (void)widgets->setWidgetVisible(Ctx, W.cube, true); }
	}
	if (!live) { PadLive.store(false); PadOurs.store(false); PadNone.store(false); PadWay.store(0); return; }
	PadReadFocus();
	PadLive.store(true);
	if (PadGrab > 0) {   // a good second long: a stash that opens on this tab lets go of the focus once more
		--PadGrab;
		if (PadHas == Chronicle::PadFocus::None) PadTake();
		else if (PadHas != Chronicle::PadFocus::Ours) PadGrab = 0;
	}
	const int way = PadOurs.load() ? PadWay.load() : 0;
	if (way != held) { held = way; since = Clock::now(); }
	else if (way != 0 && Clock::now() - since > std::chrono::milliseconds(400) && !(way == StashPad::Right && PadOut.load())) PadStep(way);
}

void PadStart() {
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetUiFocusFieldEnd) || Ctx->QueryService(&Input) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasInputServiceField(Input, D2RL::InputServiceRegisterInputListenerFieldEnd)) { Input = nullptr; Log("no controller service - with a controller the tab can only be looked at."); return; }
	D2RL::Input::InputListenerRegistration pad {};
	pad.structSize = D2RL::Input::InputListenerRegistrationSize;
	pad.priority   = 40;                              // after the stash search (50)
	pad.stage      = D2RL::Input::InputStage::First;
	pad.devices    = static_cast<std::uint32_t>(D2RL::Input::InputDeviceMask::Controller);
	pad.events     = static_cast<std::uint32_t>(D2RL::Input::InputEventMask::ControllerButton) | static_cast<std::uint32_t>(D2RL::Input::InputEventMask::ControllerAxis);
	pad.callback   = OnPadInput;
	if (Input->registerInputListener(Ctx, &pad, &PadListener) != D2RL::Input::Result::Success) { PadListener = D2RL::Input::InvalidListenerHandle; Log("the loader took no controller listener."); }
}
void PadStop() {
	if (Input != nullptr && PadListener != D2RL::Input::InvalidListenerHandle && D2RL::HasInputServiceField(Input, D2RL::InputServiceUnregisterListenerFieldEnd)) (void)Input->unregisterListener(Ctx, PadListener);
	PadListener = D2RL::Input::InvalidListenerHandle;
}
