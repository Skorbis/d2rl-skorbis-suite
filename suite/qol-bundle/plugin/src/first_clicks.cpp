// Skorbis QoL Bundle - one input listener for the clicks, the wheel and the controller of several modules (first_clicks.h). SDK only.
#include "first_clicks.h"

#include <D2RLPlugin/api.h>

#include <array>
#include <atomic>
#include <mutex>
#include <utility>

namespace {

namespace In = D2RL::Input;

constexpr auto                                 Many = static_cast<std::size_t>(FirstClicksOf::Count);
std::array<std::atomic<FirstClickFn>, Many>    Callbacks {};
std::mutex                                     Lock;
const D2RL::InputService*                      Service = nullptr;
In::ListenerHandle                             Handle  = In::InvalidListenerHandle;

// a module that took the button down knows it, and takes its release too
auto __cdecl OnEvent(const D2RL::PluginContext* context, In::InputEvent* event, void*) noexcept -> In::InputEventResult {
	if (event == nullptr) return In::InputEventResult::Native;
	if (event->device == In::InputDevice::Controller) {
		for (const auto who : {FirstClicksOf::Pad, FirstClicksOf::Row})
			if (const auto pad = Callbacks[static_cast<std::size_t>(who)].load(); pad != nullptr && pad(context, event, nullptr) == In::InputEventResult::Consume) return In::InputEventResult::Consume;
		return In::InputEventResult::Native;
	}
	const bool wheel = event->kind == In::InputEventKind::Wheel;
	for (std::size_t i = 0; i < Many; ++i) {
		if (i == static_cast<std::size_t>(FirstClicksOf::Pad) || i == static_cast<std::size_t>(FirstClicksOf::Row) || (i == static_cast<std::size_t>(FirstClicksOf::Wheel)) != wheel) continue;
		if (const auto callback = Callbacks[i].load(); callback != nullptr && callback(context, event, nullptr) == In::InputEventResult::Consume) return In::InputEventResult::Consume;
	}
	return In::InputEventResult::Native;
}

}  // namespace

auto FirstClicks(const D2RL::PluginContext* context, FirstClicksOf who, FirstClickFn callback) noexcept -> bool {
	In::ListenerHandle old = In::InvalidListenerHandle;
	{
		const std::lock_guard<std::mutex> hold(Lock);
		Callbacks[static_cast<std::size_t>(who)].store(callback);
		bool any = false;
		for (const auto& one : Callbacks) any = any || one.load() != nullptr;
		if (any && Handle == In::InvalidListenerHandle) {
			In::InputListenerRegistration listener {};
			listener.structSize = In::InputListenerRegistrationSize;
			listener.priority   = -10;   // a list of Stash Navigation over the stacks takes its own clicks first
			listener.stage      = In::InputStage::First;
			listener.devices    = static_cast<std::uint32_t>(In::InputDeviceMask::Mouse) | static_cast<std::uint32_t>(In::InputDeviceMask::Controller);
			listener.events     = static_cast<std::uint32_t>(In::InputEventMask::MouseButton) | static_cast<std::uint32_t>(In::InputEventMask::Wheel)
				| static_cast<std::uint32_t>(In::InputEventMask::ControllerButton) | static_cast<std::uint32_t>(In::InputEventMask::ControllerAxis);
			listener.callback   = OnEvent;
			if (context->QueryService(&Service) != D2RL::ServiceQueryResult::Success || !D2RL::HasInputServiceField(Service, D2RL::InputServiceUnregisterListenerFieldEnd)
				|| Service->registerInputListener(context, &listener, &Handle) != In::Result::Success) {
				Handle = In::InvalidListenerHandle;
				Callbacks[static_cast<std::size_t>(who)].store(nullptr);
				return false;
			}
		} else if (!any) old = std::exchange(Handle, In::InvalidListenerHandle);
	}
	if (old != In::InvalidListenerHandle) (void)Service->unregisterListener(context, old);   // it waits for a running callback: not under the lock
	return true;
}
