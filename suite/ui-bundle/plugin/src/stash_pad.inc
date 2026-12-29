// The stash search with a controller (part of stash_search.cpp). The data mod puts the same widgets into the controller's stash, inside the box
// SkorbisStashPad that stands where our stash for the mouse would begin: so every place in stash_search.cpp stays right (BgRect does the rest).
// The page grid has no room there and stays away.
//   A button of the game lies on the search field (Personal tab) and on the page bar (Shared tab): the D-pad goes down to it from the cells. It opens
//   the list or the pop-up with letters to pick. While that is open, the buttons are ours:
//   D-pad / left stick   next letter, result or page (hold = again)       right stick   scrolls
//   A   picks             X   deletes a letter       Y   space            B   clears the text, then closes
// A result on another stash tab: the game changes the tab only by its own button. So the press on A reaches the game as LT or RT, that is one tab (LB and RB turn the shared pages).
// Is the tab further away, a line says so and A goes on.
// Thread: the listener only queues, everything else runs on the UI thread.

constexpr int KeysW = 880, KeysH = 300, KeysX = 15, KeysY = 14, KeyW = 80, KeyH = 52, KeyStepX = 85, KeyStepY = 57;   // = mod.js PAD.keys
constexpr const char* KeyRows = "1234567890qwertyuiopasdfghjkl'zxcvbnm-+%";
constexpr int KeyCols = 10, KeyN = 40;
constexpr const char* PadTarget = "SkorbisStashPad";

std::atomic<int>   PadStep {0};                               // the tab to go to with A, -1 left, 1 right, 0 none
std::atomic<int>   PadWay {0};                                // the direction that is held, a D-pad bit
std::atomic<float> PadScroll {0};
std::atomic<bool>  PadPicked {false};                         // the press on A that changes the tab waits for the UI thread: the tab can be the new one before that
long long          PadWaySince = 0;
std::uint32_t      PadOwned = 0;                              // listener only: buttons whose press the game did not get
D2RL::Input::ListenerHandle PadListener = D2RL::Input::InvalidListenerHandle;
struct { WH root = None, open = None, keys = None, on = None, help = None, next = None, nextText = None, line = None; } PW;

auto NowMs() -> long long;
auto PadNames() -> const char*;
long long PadWaitsSince = 0;

void PadLookup() {
	PW = {};
	const auto find = [](const char* name) {
		WH h = None;
		return widgets->findWidget(Ctx, W.root, name, &h) == D2RL::Widgets::Result::Success ? h : None;
	};
	PW.root = find(PadTarget);
	PadThere.store(PW.root != None);
	if (PW.root == None) return;   // the stash for mouse and keyboard
	PW.open = find("SkorbisStashPadOpen"); PW.keys = find("SkorbisStashPadKeys"); PW.on = find("SkorbisStashPadKeyOn");
	PW.help = find("SkorbisStashPadKeysHelp"); PW.next = find("SkorbisStashPadNext"); PW.nextText = find("SkorbisStashPadNextText"); PW.line = find("SkorbisStashPadLine");
	// the layout parser drops click targets that it does not know
	if (PW.open != None) (void)widgets->setWidgetEventMessage(Ctx, PW.open, D2RL::Widgets::EventKind::Click, PadTarget, "Open");
}

auto PadPlace() -> int { return Tab == 0 ? PBar : PPop; }
auto PadTyping() -> bool { return PlaceMode(PadPlace()) != 0; }
auto PadBase() -> int { return Tab == 0 ? ResBottom : PBoxY0 - 10; }                           // the letters end here
auto PadLift() -> int { return PadMode.load() == PadOpen && PadTyping() ? KeysH + 10 : 0; }   // so much higher end the lists
auto PadKeysArea() -> LArea { return {PadLift() > 0, PBarCX - KeysW / 2, PadBase() - KeysH, PBarCX + KeysW / 2, PadBase()}; }

static_assert(StashPad::Up == static_cast<int>(D2RL::Input::ControllerButton::DPadUp) && StashPad::Down == static_cast<int>(D2RL::Input::ControllerButton::DPadDown)
	&& StashPad::Left == static_cast<int>(D2RL::Input::ControllerButton::DPadLeft) && StashPad::Right == static_cast<int>(D2RL::Input::ControllerButton::DPadRight));
using PadSpot = StashPad::Spot;   // kind as in Hits, or a letter
auto PadSpots() -> std::vector<PadSpot> {
	std::vector<PadSpot> all;
	for (const auto& h : Hits) if (h.kind == 0 || h.kind == 2 || h.kind == 3) all.push_back({h.x0, h.y0, h.x1, h.y1, h.kind, h.arg});
	if (PadTyping()) {
		const int x = PBarCX - KeysW / 2 + KeysX, y = PadBase() - KeysH + KeysY;
		for (int i = 0; i < KeyN; ++i) {
			const int l = x + i % KeyCols * KeyStepX, t = y + i / KeyCols * KeyStepY;
			all.push_back({l, t, l + KeyW, t + KeyH, StashPad::Letter, KeyRows[i]});
		}
	}
	return all;
}
auto PadAt(const std::vector<PadSpot>& all) -> const PadSpot* { return StashPad::At(all, MouseX, MouseY); }
void PadGo(const PadSpot& s) {
	MouseX = StashPad::MidX(s);
	MouseY = StashPad::MidY(s);
}
auto PadTabOf(const PadSpot* s) -> int {   // the tab a spot leads to, -1 = none
	if (s == nullptr || s->kind == StashPad::Letter) return -1;
	if (s->kind != 0) return 1;
	if (s->arg < 0 || s->arg >= static_cast<int>(Index.size())) return -1;
	const auto& e = Index[static_cast<std::size_t>(s->arg)];
	return e.adv != 0 ? e.adv : e.shared ? 1 : 0;
}

void PadClose() {
	const bool waits = JumpTarget >= 0 && JumpTab(JumpTarget) != Tab;
	PadMode.store(waits ? PadWaits : PadClosed);
	PadWaitsSince = NowMs();
	PopupOpen = false;
	CloseLists();
	Typing.store(ONone);
	PadWay.store(0);
	PadScroll.store(0);
	MouseX = MouseY = -1;
}

void PadShow() {
	if (PW.open == None || PadMode.load() != PadClosed || Tab < 0 || Tab > 1) return;
	const bool can = Tab == 0 ? Cfg.barMode != 0 : Cfg.popOn && (Cfg.popMode != 0 || Cfg.popPages);
	if (!can) return;
	if (Tab == 1) PopupOpen = false;   // Press turns it over
	Press(0, 0, Tab == 0 ? 1 : 6, false);
	Pl[static_cast<std::size_t>(PadPlace())].open = true;
	PadMode.store(PadOpen);
	MouseX = static_cast<float>(PBarCX - 40);                              // the letter G; without letters the nearest page
	MouseY = static_cast<float>(PadBase() - KeysH + KeysY + 2 * KeyStepY + KeyH / 2);
}

// a step of the list or of the page cells; false = it was at its end
auto PadScrolled(int lines) -> bool {
	const auto p = static_cast<std::size_t>(PadPlace());
	int& at = PadPlace() == PPop && !ListOpen(PPop) ? PageScroll : Pl[p].scroll;
	const int before = at;
	at = (std::max)(0, at + lines);
	Refresh();   // brings it back when it is too far
	return at != before;
}

void PadMove(int way) {
	const auto all = PadSpots();
	const PadSpot* now = PadAt(all);
	if (now == nullptr) return;   // Refresh gives it a place
	const PadSpot* to = StashPad::Next(all, *now, way);
	// at the edge of the list: first the lines that are not shown yet
	const bool up = way == StashPad::Up, edge = (up || way == StashPad::Down) && now->kind != StashPad::Letter && (to == nullptr || to->kind == StashPad::Letter);
	if (edge && PadScrolled(up ? -1 : 1)) return;
	if (to != nullptr) PadGo(*to);
}

// after the lists are drawn: false = the pointer stood on nothing and has a new place, draw once more
auto PadRefresh() -> bool {
	if (PW.root == None) return true;
	const int mode = PadMode.load();
	if (mode == PadOpen && !PadPicked.load() && (Tab > 1 || Tab < 0 || (Tab == 1 && !PopupOpen) || (Tab == 0 && !Pl[PBar].open))) { PadClose(); return false; }
	if (mode == PadWaits && (JumpTarget < 0 || JumpTab(JumpTarget) == Tab)) PadMode.store(PadClosed);
	const bool open = PadMode.load() == PadOpen, waits = PadMode.load() == PadWaits;
	const bool keys = open && PadTyping();
	int step = 0;
	if (waits) step = ChronicleTabOnBar(JumpTab(JumpTarget)) > ChronicleTabOnBar(Tab) ? 1 : -1;
	bool fine = true;
	if (open) {
		const auto all = PadSpots();
		const PadSpot* at = PadAt(all);
		if (at == nullptr && !all.empty()) {
			const PadSpot* closest = StashPad::Closest(all, MouseX, MouseY);
			PadGo(*closest);
			at   = closest;
			fine = false;
		}
		if (const int to = PadTabOf(at); to >= 0 && to != Tab) step = ChronicleTabOnBar(to) > ChronicleTabOnBar(Tab) ? 1 : -1;
		if (keys && at != nullptr && at->kind == StashPad::Letter) Show(PW.on, at->x0 - (PBarCX - KeysW / 2), at->y0 - (PadBase() - KeysH), KeyW, KeyH); else Vis(PW.on, false);
	}
	PadStep.store(step);
	if (keys) {
		Text(PW.help, PadNames());
		Show(PW.keys, PBarCX - KeysW / 2, PadBase() - KeysH, KeysW, KeysH);
		Vis(PW.line, true);
	} else { Vis(PW.keys, false); Vis(PW.line, false); }
	if (waits) Text(PW.nextText, "The tab is further away: press again");
	Vis(PW.next, waits && NowMs() - PadWaitsSince > 300);   // mostly the game's button has done it by then
	return fine;
}

void PadButton(int code) {
	using D2RL::Input::ControllerButton;
	if (code == static_cast<int>(ControllerButton::A)) PadPicked.store(false);
	if (PadMode.load() != PadOpen) {
		if (PadMode.load() == PadWaits && code != static_cast<int>(ControllerButton::A)) { JumpTarget = -1; PadMode.store(PadClosed); }
		return;
	}
	const auto p = PadPlace();
	std::string q = Pl[static_cast<std::size_t>(p)].q;
	switch (static_cast<ControllerButton>(code)) {
	case ControllerButton::DPadUp: case ControllerButton::DPadDown: case ControllerButton::DPadLeft: case ControllerButton::DPadRight: PadMove(code); break;
	case ControllerButton::A: {
		const auto all = PadSpots();
		const PadSpot* at = PadAt(all);
		if (at == nullptr) break;
		const PadSpot spot = *at;
		if (spot.kind == StashPad::Letter) { if (q.size() < 30) SetQ(p, q + static_cast<char>(spot.arg)); break; }
		if (spot.kind == 0) Jump(spot.arg); else JumpPage(spot.arg);
		PadClose();
		break;
	}
	case ControllerButton::X: if (!q.empty() && PadTyping()) { q.pop_back(); SetQ(p, q); Pl[static_cast<std::size_t>(p)].open = true; } break;
	case ControllerButton::Y: if (!q.empty() && q.size() < 30 && PadTyping()) SetQ(p, q + ' '); break;
	case ControllerButton::B:
		if (!q.empty()) { SetQ(p, ""); Marked.on = false; }
		else PadClose();
		break;
	default: break;
	}
}

// from Poll, about 7 times a second: what is held goes on
void PadPoll() {
	if (PadMode.load() != PadOpen) return;
	static int held = 0;
	const int way = PadWay.load();
	const long long now = NowMs();
	if (way != held) { held = way; PadWaySince = now; }
	else if (way != 0 && now - PadWaySince > 400) PadMove(way);
	static int turns = 0;   // held on: faster, a thousand pages have 250 rows
	if (const float s = PadScroll.load(); std::fabs(s) > 0.5F) {
		const int rows = ++turns <= 8 ? 1 : turns <= 20 ? 3 : 8;
		(void)PadScrolled(s > 0 ? -rows : rows);
	} else turns = 0;
}

auto PadNames() -> const char* {
	D2RL::Input::ControllerInfo info {};
	info.structSize = D2RL::Input::ControllerInfoSize;
	if (Input != nullptr && D2RL::HasInputServiceField(Input, D2RL::InputServiceGetControllerInfoFieldEnd) && Input->getControllerInfo(Ctx, &info) == D2RL::Input::Result::Success) {
		if (info.family == D2RL::Input::ControllerFamily::PlayStation) return "Cross  Pick     Square  Delete     Triangle  Space     Circle  Clear";
	}
	return "A  Pick       X  Delete       Y  Space       B  Clear / Close";
}

auto __cdecl OnPadInput(const D2RL::PluginContext*, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult {
	using namespace D2RL::Input;
	if (event == nullptr || event->device != InputDevice::Controller) return InputEventResult::Native;
	const int mode = Active.load() ? PadMode.load() : PadClosed;
	if (event->kind == InputEventKind::Axis) {
		static int stick = 0;   // listener only: the way of the left stick
		if (mode != PadOpen) { stick = 0; return InputEventResult::Native; }
		if (event->code == static_cast<std::uint32_t>(ControllerAxis::LeftStick)) {
			const float x = event->axisX, y = event->axisY;
			int way = 0;
			if (x * x + y * y > (stick != 0 ? 0.16F : 0.36F))
				way = static_cast<int>(std::fabs(x) > std::fabs(y) ? (x > 0 ? ControllerButton::DPadRight : ControllerButton::DPadLeft) : (y > 0 ? ControllerButton::DPadUp : ControllerButton::DPadDown));
			if (way != stick) {
				stick = way;
				PadWay.store(way);
				if (way != 0) Queue(10, 0, 0, way);
			}
		} else if (event->code == static_cast<std::uint32_t>(ControllerAxis::RightStick)) PadScroll.store(event->axisY);
		return InputEventResult::Consume;
	}
	const std::uint32_t code = event->code;
	constexpr std::uint32_t Ways = 0x000F;   // the four of the D-pad
	if (event->kind == InputEventKind::Repeat) return (PadOwned & code) != 0 ? InputEventResult::Consume : InputEventResult::Native;
	if (event->kind != InputEventKind::Down) {
		// the game gets the end of a press exactly when it got the press
		if ((code & Ways) != 0 && PadWay.load() == static_cast<int>(code)) PadWay.store(0);
		if ((PadOwned & code) == 0) return InputEventResult::Native;
		PadOwned &= ~code;
		return InputEventResult::Consume;
	}
	if (mode == PadClosed) {
		// he turns a page or changes the tab himself: a jump that still runs ends
		constexpr std::uint32_t Turns = static_cast<std::uint32_t>(ControllerButton::LeftBumper) | static_cast<std::uint32_t>(ControllerButton::RightBumper)
			| static_cast<std::uint32_t>(ControllerButton::LeftTrigger) | static_cast<std::uint32_t>(ControllerButton::RightTrigger);
		if ((code & Turns) != 0 && Active.load() && Jumping.load()) Queue(14, 0, 0, 0);
		return InputEventResult::Native;
	}
	if (code == static_cast<std::uint32_t>(ControllerButton::Start) || code == static_cast<std::uint32_t>(ControllerButton::Select)) return InputEventResult::Native;
	if (code == static_cast<std::uint32_t>(ControllerButton::A)) PadPicked.store(PadStep.load() != 0);
	Queue(10, 0, 0, static_cast<int>(code));
	if (code == static_cast<std::uint32_t>(ControllerButton::A)) {
		if (const int step = PadStep.load(); step != 0) {   // one stash tab further, by the game's own button
			event->remap = static_cast<std::uint32_t>(step > 0 ? ControllerButton::RightTrigger : ControllerButton::LeftTrigger);
			return InputEventResult::Native;
		}
	} else if (mode == PadWaits && code != static_cast<std::uint32_t>(ControllerButton::B)) return InputEventResult::Native;   // any other button: no jump, and it does what it always does
	if ((code & Ways) != 0) PadWay.store(static_cast<int>(code));
	PadOwned |= code;
	return InputEventResult::Consume;
}

void PadStart(const D2RL::PluginContext* context) {
	if (Input == nullptr || !D2RL::HasInputServiceField(Input, D2RL::InputServiceRegisterInputListenerFieldEnd)) return;
	D2RL::Input::InputListenerRegistration pad {};
	pad.structSize = D2RL::Input::InputListenerRegistrationSize;
	pad.priority   = 50;
	pad.stage      = D2RL::Input::InputStage::First;   // the only stage that can turn a button into another one
	pad.devices    = static_cast<std::uint32_t>(D2RL::Input::InputDeviceMask::Controller);
	pad.events     = static_cast<std::uint32_t>(D2RL::Input::InputEventMask::ControllerButton) | static_cast<std::uint32_t>(D2RL::Input::InputEventMask::ControllerAxis);
	pad.callback   = OnPadInput;
	if (Input->registerInputListener(context, &pad, &PadListener) != D2RL::Input::Result::Success) {
		PadListener = D2RL::Input::InvalidListenerHandle;
		Log("the loader took no controller listener, the search needs mouse and keyboard.");
	}
}

void PadStop() {
	if (Input != nullptr && PadListener != D2RL::Input::InvalidListenerHandle && D2RL::HasInputServiceField(Input, D2RL::InputServiceUnregisterListenerFieldEnd)) (void)Input->unregisterListener(Ctx, PadListener);
	PadListener = D2RL::Input::InvalidListenerHandle;
}

void PadHide() {
	PadMode.store(PadClosed);
	Vis(PW.keys, false);
	Vis(PW.line, false);
	Vis(PW.next, false);
}
