// Options > Extensions with a controller (part of options_tab.cpp). The page works by mouse positions, so it gets a pointer of its own while a
// controller is used: it makes the same presses, drags and wheel steps as the mouse.
//   left stick   the pointer             right stick   scrolls
//   A            press, hold = drag       X / Y         Apply / Discard, only while something is changed (and on the question about it)
//   B            closes an open list or the question first, else the game's "back"
//   the colour window: X = OK, Y or B = Cancel
// Everything else (tabs, Default) stays the game's. Typing (search, profile names, number fields) needs a keyboard.
// The game's own buttons on the page (check boxes, "Settings", reset) get their click from us: the game's pointer does not move meanwhile.

namespace {

std::atomic<float> PadX {0}, PadY {0}, PadScroll {0};
std::atomic_bool   PadHeld {false};
std::mutex         PadLock;
VaultPad::Point    PadAt {-1, -1};   // under PadLock; window pixels, x < 0 = not placed yet
bool               PadThere = false;   // the loader took the listener

auto PadUsed() -> bool {
	static const D2RL::PanelService* panels = nullptr;
	static bool                      asked  = false;
	if (!asked) {
		asked = true;
		if (Ctx->QueryService(&panels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(panels, D2RL::PanelServiceUnregisterNpcMenuEntryFieldEnd)) panels = nullptr;
	}
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return PadThere && panels != nullptr && panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.flags & D2RL::Panels::UiControllerInput) != 0;
}

auto PadPlace() -> VaultPad::Point {
	std::lock_guard<std::mutex> guard(PadLock);
	return PadAt;
}

// UI thread: a button of the game under the pointer gets the click it would get from the mouse
void __cdecl PadClick(const D2RL::PluginContext* c, void*) noexcept {
	try {
		if (!Active.load() || BoxOpen.load() || PopupOpen.load()) return;
		const VaultPad::Point at = PadPlace();
		const auto press = [&](WH h, const char* what, int number) {
			D2RL::Widgets::State      state {};
			D2RL::Widgets::ScreenRect rect {};
			if (h == None || widgets->getWidgetState(c, h, &state) != D2RL::Widgets::Result::Success || !state.visible || !state.enabled
				|| widgets->getWidgetScreenRect(c, h, &rect) != D2RL::Widgets::Result::Success || !In(rect, at.x, at.y)) return false;
			// a check box: the page looks at its state, so it changes like from a click
			if (bool on = false; std::strstr(what, "Tog") != nullptr) {
				if (!Toggled(c, h, on)) return false;
				Toggle(c, h, !on);
			}
			char command[24];
			std::snprintf(command, sizeof(command), what, number);
			D2RL::SharedEvents::UiMessageEvent event {};
			event.structSize = D2RL::SharedEvents::UiMessageEventSize;
			event.target     = Target;
			event.command    = command;
			(void)OptionsTabOnUiMessage(c, &event);
			return true;
		};
		if (Settings) {
			for (int i = 0; i < Rows; ++i) if (press(W.row[static_cast<std::size_t>(i)].rst, "Rst%02d", i) || press(W.row[static_cast<std::size_t>(i)].tog, "Tog%02d", i)) return;
		} else {
			for (int i = 0; i < OvSlots; ++i) if (press(W.ov[static_cast<std::size_t>(i)].set, "Set%d", i) || press(W.ov[static_cast<std::size_t>(i)].tog, "OvTog%d", i)) return;
		}
	} catch (...) {
	}
}

auto PadMouse(SkIn kind, int arg = 0) -> bool {
	const VaultPad::Point at = PadPlace();
	return OnInput({kind, static_cast<long>(at.x), static_cast<long>(at.y), arg, kind == SkIn::Move && PadHeld.load(), false});
}

auto __cdecl OnPadInput(const D2RL::PluginContext* c, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult {
	using namespace D2RL::Input;
	if (event == nullptr || event->device != InputDevice::Controller) return InputEventResult::Native;
	const bool box = BoxOpen.load(), down = event->kind == InputEventKind::Down;
	if (!Active.load() && !box) {
		PadX.store(0);
		PadY.store(0);
		PadScroll.store(0);
		PadHeld.store(false);
		return InputEventResult::Native;
	}
	if (event->kind == InputEventKind::Axis) {
		if (event->code == static_cast<std::uint32_t>(ControllerAxis::LeftStick)) {
			PadX.store(event->axisX);
			PadY.store(event->axisY);
		} else if (event->code == static_cast<std::uint32_t>(ControllerAxis::RightStick)) PadScroll.store(event->axisY);
		else return InputEventResult::Native;
		return InputEventResult::Consume;
	}
	switch (static_cast<ControllerButton>(event->code)) {
	case ControllerButton::A:
		if (down) {
			PadHeld.store(true);
			if (!PadMouse(SkIn::LDown)) (void)threads->runOnUiThread(c, PadClick, nullptr);   // ours alone, or maybe a button of the game
		} else if (PadHeld.exchange(false)) (void)PadMouse(SkIn::LUp);
		return InputEventResult::Consume;
	case ControllerButton::X:
	case ControllerButton::Y: {
		if (PickOpen.load()) {
			if (down) Queue(event->code == static_cast<std::uint32_t>(ControllerButton::X) ? 14 : 13, 0, 0, 0);
			return InputEventResult::Consume;
		}
		if (!box && !GameBtnOn.load()) return InputEventResult::Native;   // nothing is changed: the game's button
		const bool apply = event->code == static_cast<std::uint32_t>(ControllerButton::X);
		if (down) Queue(box ? (apply ? 10 : 11) : (apply ? 8 : 9), 0, 0, 0);
		return InputEventResult::Consume;
	}
	case ControllerButton::B:
		if (box) {
			if (down) Queue(12, 0, 0, 0);
			return InputEventResult::Consume;
		}
		if (PickOpen.load()) {
			if (down) Queue(13, 0, 0, 0);
			return InputEventResult::Consume;
		}
		if (!PopupOpen.load() && !Typing.load()) return InputEventResult::Native;
		if (down) Queue(0, -1, -1, 0);   // as a press outside: closes the list, ends typing
		return InputEventResult::Consume;
	default: return box || PickOpen.load() ? InputEventResult::Consume : InputEventResult::Native;   // nothing goes on behind the question
	}
}

// overlay thread, every frame
void PadFrame(const D2RL::Overlay::Frame& frame) {
	if ((!Active.load() && !BoxOpen.load()) || !PadUsed()) return;
	D2RL::Widgets::ScreenRect page {};
	{
		std::lock_guard<std::mutex> guard(RectLock);
		page = PageRect;
	}
	if (page.width <= 1) return;
	const float scale = page.width / PageW;
	VaultPad::Point now;
	bool            moved = false;
	{
		std::lock_guard<std::mutex> guard(PadLock);
		if (PadAt.x < 0) PadAt = {page.x + page.width / 2, page.y + page.height / 2};
		// Moved counts in layout units; the whole window is its room, Apply and Discard stand below the page
		now   = VaultPad::Moved({PadAt.x / scale, PadAt.y / scale}, PadX.load(), PadY.load(), frame.deltaTimeSeconds, {0, 0, frame.screenWidth / scale, frame.screenHeight / scale});
		now   = {now.x * scale, now.y * scale};
		moved = std::fabs(now.x - PadAt.x) + std::fabs(now.y - PadAt.y) > 0.01F;
		if (moved) PadAt = now;
	}
	if (moved) (void)PadMouse(SkIn::Move);
	static float wait = 0;
	wait -= frame.deltaTimeSeconds;
	if (const float scroll = PadScroll.load(); std::fabs(scroll) > 0.5F && wait <= 0) {
		wait = 0.12F;
		(void)PadMouse(SkIn::Wheel, scroll > 0 ? 1 : -1);
	}
	const auto bar = [&](float left, float top, float right, float bottom, D2RL::Overlay::Color color) {
		const D2RL::Overlay::FilledRectangleRequest box {D2RL::Overlay::FilledRectangleRequestSize, 0, frame.canvas,
			{now.x + left * scale, now.y + top * scale, now.x + right * scale, now.y + bottom * scale}, color, 0.0F, 0};
		(void)Overlay->drawFilledRectangle(Ctx, &box);
	};
	for (const auto& [l, t, r, b] : {std::array<float, 4> {-30, -3, -8, 3}, {8, -3, 30, 3}, {-3, -30, 3, -8}, {-3, 8, 3, 30}}) {   // = the pointer of the vault
		bar(l - 3, t - 3, r + 3, b + 3, {0, 0, 0, 0.9F});
		bar(l, t, r, b, {0.95F, 0.82F, 0.45F, 1});
	}
}

void PadInit(const D2RL::PluginContext* context) {
	if (!InputOk || Input == nullptr || !D2RL::HasInputServiceField(Input, D2RL::InputServiceRegisterInputListenerFieldEnd)) return;
	D2RL::Input::InputListenerRegistration pad {};
	pad.structSize = D2RL::Input::InputListenerRegistrationSize;
	pad.priority   = 55;
	pad.stage      = D2RL::Input::InputStage::First;
	pad.devices    = static_cast<std::uint32_t>(D2RL::Input::InputDeviceMask::Controller);
	pad.events     = static_cast<std::uint32_t>(D2RL::Input::InputEventMask::ControllerButton) | static_cast<std::uint32_t>(D2RL::Input::InputEventMask::ControllerAxis);
	pad.callback   = OnPadInput;
	D2RL::Input::ListenerHandle handle = D2RL::Input::InvalidListenerHandle;
	PadThere = Input->registerInputListener(context, &pad, &handle) == D2RL::Input::Result::Success;
	if (!PadThere) Log("the loader took no controller listener, the page needs a mouse.");
}

}  // namespace

