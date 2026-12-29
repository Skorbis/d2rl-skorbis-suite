// Skorbis QoL Bundle - the real input of the player at this PC (player_input.h). Reads only, takes nothing away from the game.
#include "player_input.h"
#include "qol.h"

#include <array>
#include <atomic>
#include <cmath>
#include <limits>

#include <D2RLPlugin/input.h>

namespace {

namespace In = D2RL::Input;

constexpr std::uint64_t Moment = 400;    // ms from the press to the command on the host
constexpr std::uint64_t Later  = 1000;   // ms after the arrival: what is still held then is meant
constexpr std::uint64_t Fresh  = 100;    // ms until the state of the loader must know a press
constexpr float         Stick  = 0.25f;

const D2RL::PluginContext* Ctx = nullptr;
const D2RL::InputService*  Input = nullptr;
In::ListenerHandle         Listener = In::InvalidListenerHandle;
int                        Tried = 0;   // 1 = works, -1 = does not

// one place per key (Windows code) and, from 256 on, per mouse button; all in NowMs()
constexpr std::size_t Buttons = 256, Places = Buttons + 8, StickPlace = Places;
std::array<std::atomic<std::uint64_t>, Places + 1> Since {};   // down since, 0 = up
std::atomic<std::uint64_t>                         LastAt {0};    // the last press
std::atomic<std::size_t>                           LastWhat {0};

// keys nobody walks with
auto Quiet(std::uint32_t key) noexcept -> bool {
	switch (key) {
		case 0x09: case 0x0D: case 0x10: case 0x11: case 0x12: case 0x14: case 0x1B: case 0x2C: case 0x5B: case 0x5C: return true;   // Tab, Enter, Shift, Ctrl, Alt, Caps, Esc, Print, Windows
		default: return key >= 0xA0 && key <= 0xA5;   // Shift, Ctrl, Alt, left and right
	}
}
void Down(std::size_t place, std::uint64_t now) noexcept {
	Since[place].store(now);
	LastWhat.store(place);
	LastAt.store(now);
}
auto State(In::InputState& state) noexcept -> bool {
	state = {};
	state.structSize = In::InputStateSize;
	return Input->getInputState(Ctx, &state) == In::Result::Success;
}

// UI thread, after the game's windows, before the game's own keys: a click in the inventory does not come here
auto __cdecl OnInput(const D2RL::PluginContext*, In::InputEvent* event, void*) noexcept -> In::InputEventResult {
	if (event == nullptr) return In::InputEventResult::Native;
	const bool        mouse = event->device == In::InputDevice::Mouse;
	const std::size_t place = mouse ? Buttons + event->code : event->code;
	if (place >= Places || (!mouse && (place >= Buttons || Quiet(event->code)))) return In::InputEventResult::Native;
	if (event->kind == In::InputEventKind::Up || event->kind == In::InputEventKind::Cancel) {
		Since[place].store(0);
	} else if (event->kind == In::InputEventKind::Down) {
		if (In::InputState state; !mouse && State(state) && (state.flags & static_cast<std::uint32_t>(In::InputStateFlags::TextHasKeys)) != 0) return In::InputEventResult::Native;   // he types
		Down(place, NowMs());
	}
	return In::InputEventResult::Native;
}

auto Name(std::size_t place) -> std::string {
	if (place == StickPlace) return "left stick";
	return place >= Buttons ? "mouse button " + std::to_string(place - Buttons) : "key " + std::to_string(place);
}

}  // namespace

void PlayerInputLook() noexcept {
	if (Tried <= 0) return;
	In::ControllerState pad {};
	pad.structSize = In::ControllerStateSize;
	const bool tilted = Input->getControllerState(Ctx, In::ControllerView::Effective, &pad) == In::Result::Success
		&& (pad.valid & static_cast<std::uint32_t>(In::ControllerValue::LeftStick)) != 0 && std::hypot(pad.leftX, pad.leftY) > Stick;
	if (!tilted) Since[StickPlace].store(0);
	else if (Since[StickPlace].load() == 0) Down(StickPlace, NowMs());
	// a release over one of the game's windows does not come to the listener
	In::InputState state {};
	if (!State(state)) return;
	for (std::size_t i = 0; i < Places; ++i) {
		auto at = Since[i].load();
		if (at == 0 || NowMs() - at < Fresh) continue;
		const bool held = i < Buttons ? In::IsKeyHeld(state, static_cast<std::uint32_t>(i)) : i > Buttons && (state.mouseButtons & (1U << (i - Buttons - 1))) != 0;
		if (!held) (void)Since[i].compare_exchange_strong(at, 0);
	}
}

auto PlayerInputNow(std::uint64_t since) -> std::string {
	if (Tried <= 0) return "";
	const auto last = LastAt.load();
	if (last > since && NowMs() - last <= Moment) return Name(LastWhat.load());
	for (std::size_t i = 0; i < Since.size(); ++i) {
		const auto at = Since[i].load();
		if (at != 0 && (at > since || NowMs() - since >= Later)) return Name(i) + " held";
	}
	return "";
}

auto PlayerInputInit(const D2RL::PluginContext* context) noexcept -> bool {
	if (Tried != 0) return Tried > 0;
	Tried = -1;
	Ctx   = context;
	if (context->QueryService(&Input) != D2RL::ServiceQueryResult::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceUnregisterListenerFieldEnd)) return false;
	In::InputListenerRegistration listener {};
	listener.structSize = In::InputListenerRegistrationSize;
	listener.priority   = std::numeric_limits<std::int32_t>::min();   // what another plugin takes for itself is no command to the character
	listener.stage      = In::InputStage::Unhandled;
	listener.devices    = static_cast<std::uint32_t>(In::InputDeviceMask::Keyboard) | static_cast<std::uint32_t>(In::InputDeviceMask::Mouse);
	listener.events     = static_cast<std::uint32_t>(In::InputEventMask::Key) | static_cast<std::uint32_t>(In::InputEventMask::MouseButton);
	listener.callback   = OnInput;
	if (Input->registerInputListener(context, &listener, &Listener) != In::Result::Success) return false;
	Tried = 1;
	return true;
}

void PlayerInputUnload() noexcept {
	if (Listener != In::InvalidListenerHandle) (void)Input->unregisterListener(Ctx, Listener);
	Listener = In::InvalidListenerHandle;
	Tried    = -1;
}
