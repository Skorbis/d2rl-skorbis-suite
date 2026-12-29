// Skorbis QoL Bundle - Waypoint Wheel: the mouse wheel changes the act in the Waypoint window. Down = the next act, up = the one before.
//
// The game's own tabs do the work: the loader selects a tab the way a click does (WidgetService::setTabSelection). It refuses a tab that is not
// there or that the game has switched off, and the game does that with every act the character has not reached. So the wheel stops at both ends, with
// 4 acts as with 5. No hook, no address, no number of ours about places: the window is asked where it is, so the taller one of the data mod, the
// game's own and Large Font are all the same to us.
// Only the wheel over the open window is taken, everywhere else the game gets it as always. Nothing is sent to the host: host and guest are the same.
// The idea: scrollable-waypoints by Synpoo (Project-Resurrected d2r-tools, MIT, see CREDITS.md). Our own code.
#include "first_clicks.h"
#include "qol.h"
#include "settings_model.h"

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/widgets.h>

#include <atomic>
#include <cstdlib>

namespace {

namespace In  = D2RL::Input;
namespace Wid = D2RL::Widgets;

constexpr const char* Sect     = "waypoint_wheel";
constexpr const char* Panel[]  = {"WaypointsPanelExpansion", "WaypointsPanelOriginal"};   // 5 acts, 4 acts
constexpr int         MostActs = 5;

const D2RL::PluginContext* Ctx      = nullptr;
bool                       Listening = false;                      // there only while it is switched on
const char*                NotReady  = "Not started";              // nullptr = the loader has everything
std::atomic_uint           Turned {0};                             // for the log and "skqol status"

auto On() noexcept -> bool { return CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }

// the tab bar of the open window under the pointer, else InvalidHandle
auto TabsUnder(float x, float y) noexcept -> Wid::WidgetHandle {
	for (const char* name : Panel) {
		Wid::WidgetHandle panel = Wid::InvalidHandle, tabs = Wid::InvalidHandle;
		Wid::State        state {};
		Wid::ScreenRect   at {};
		if (Widgets->findPanel(Ctx, name, &panel) != Wid::Result::Success || Widgets->getWidgetState(Ctx, panel, &state) != Wid::Result::Success || !state.visible) continue;
		if (Widgets->getWidgetScreenRect(Ctx, panel, &at) != Wid::Result::Success || x < at.x || y < at.y || x >= at.x + at.width || y >= at.y + at.height) continue;
		if (Widgets->findWidget(Ctx, panel, "Tabs", &tabs) == Wid::Result::Success) return tabs;
	}
	return Wid::InvalidHandle;
}

// the pause menu or another page over the game: the wheel is not for the window below it
auto Covered() noexcept -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success || (state.flags & (D2RL::Panels::UiPauseMenuOpen | D2RL::Panels::UiBlocksWorldActions)) != 0;
}

// UI thread, before the game's windows
auto __cdecl OnWheel(const D2RL::PluginContext*, In::InputEvent* event, void*) noexcept -> In::InputEventResult {
	if (event == nullptr || event->kind != In::InputEventKind::Wheel || event->wheelSteps == 0 || Covered()) return In::InputEventResult::Native;
	const Wid::WidgetHandle tabs = TabsUnder(event->uiX, event->uiY);
	std::uint32_t           act  = 0;
	if (tabs == Wid::InvalidHandle || Widgets->getTabSelection(Ctx, tabs, &act) != Wid::Result::Success) return In::InputEventResult::Native;
	const bool down = event->wheelSteps < 0;
	for (int step = 0; step < std::abs(event->wheelSteps) && step < MostActs; ++step) {
		if (!down && act == 0) break;
		const std::uint32_t next = down ? act + 1 : act - 1;
		if (Widgets->setTabSelection(Ctx, tabs, next) != Wid::Result::Success) break;   // the last act, or the next one is not open yet
		act = next;
		Turned.fetch_add(1);
	}
	return In::InputEventResult::Consume;   // also at the ends: the wheel over this window belongs to the acts
}

void Listen(bool on) noexcept {
	if (on == Listening) return;
	const bool taken = FirstClicks(Ctx, FirstClicksOf::Wheel, on ? OnWheel : nullptr);
	Listening = on && taken;
	if (!taken) Ctx->LogInfo("Waypoint Wheel: off - D2RLoader did not take the listener for the mouse wheel.");
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("Wheel down = the next act, wheel up = the one before."),
		X("Only with the mouse over the open Waypoint window, and"),
		X("only acts your character can open."),
	};
}
auto Note() -> const char* { return NotReady; }

}  // namespace

void WaypointWheelSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Waypoint Wheel",
		.desc = "The wheel changes the act at a waypoint",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto WaypointWheelInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (!D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceSetTabSelectionFieldEnd) || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd)
) {
		NotReady = "Needs D2RLoader 1.4.2 or newer";
		return false;
	}
	NotReady = nullptr;
	WaypointWheelRefresh();
	return true;
}

void WaypointWheelRefresh() noexcept {
	if (NotReady == nullptr) Listen(On());
}

void WaypointWheelUnload() noexcept {
	if (NotReady != nullptr) return;
	Listen(false);
	NotReady = "Not started";
}

auto WaypointWheelStatus() -> std::string {
	if (NotReady != nullptr) return std::string("Waypoint Wheel: off - ") + NotReady;
	if (!On()) return "Waypoint Wheel: off";
	if (!Listening) return "Waypoint Wheel: off - D2RLoader did not take the listener for the mouse wheel";
	return "Waypoint Wheel: on, " + std::to_string(Turned.load()) + " times used";
}
