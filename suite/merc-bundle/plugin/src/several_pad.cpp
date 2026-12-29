// Skorbis Merc Bundle - several mercenaries with a controller: the bar in the mercenary window (part of several_mercs.cpp). UI thread.
//
//   "Merc 2 / 5 - Name" and two arrows, widgets of the data mod (d2rmm/mod.js controllerWindow) in the game's controller layout. They stand on
//   the screen from the start; here the text is written and the arrows get their clicks. The arrows are the game's own buttons: the D-pad or
//   the stick goes there and the game's own "select" button presses them. So no button of the game changes its meaning.
//   With a controller the window can not be filled again while it is open (several_mercs.cpp FillAgain), it closes and opens. Then the arrow
//   gets the focus back, or every step would begin at the weapon again.
// To dismiss, resurrect or hire: the NPC's menu (several_menu.cpp), it is the game's own and takes a controller.
// Mouse and keyboard: nothing of this runs, their window does not have these widgets.

#include "merc.h"
#include "several_texts.h"

#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

namespace Wid = D2RL::Widgets;

constexpr char          Target[] = "SkorbisMercPad", LeftName[] = "SkorbisMercPadLeft", RightName[] = "SkorbisMercPadRight";
constexpr std::uint32_t NoUnit   = 0xFFFFFFFFU;
constexpr std::uint64_t PaintEvery = 100, FocusAfter = 80, FocusUntil = 1500, FillEvery = 500;   // milliseconds

const D2RL::PluginContext*      Ctx     = nullptr;
const D2RL::WidgetService*      Widgets = nullptr;
const D2RL::PanelService*       Panels  = nullptr;

struct { Wid::WidgetHandle window = 0, bar = 0, text = 0, left = 0, right = 0; } W;
std::string   Painted;
std::uint64_t PaintedAt = 0, OpenedAt = 0, SteppedAt = 0, FilledAt = 0;   // OpenedAt: the window is open since then, 0 = closed
bool          FocusLeft = false;                                         // which arrow was pressed
bool          Bound     = false;                                         // since the window opened
std::uint32_t InWindow  = NoUnit;                                        // whose gear the open window read

auto Ms() -> std::uint64_t { return GetTickCount64(); }

auto Find(Wid::WidgetHandle parent, const char* name) -> Wid::WidgetHandle {
	Wid::WidgetHandle handle = Wid::InvalidHandle;
	return parent != Wid::InvalidHandle && Widgets->findWidget(Ctx, parent, name, &handle) == Wid::Result::Success ? handle : Wid::InvalidHandle;
}

// the game builds the window new whenever it likes: what we know is gone then
auto FindWidgets() -> bool {
	if (Wid::Rect rect {}; W.right != Wid::InvalidHandle && Widgets->getWidgetRect(Ctx, W.right, &rect) == Wid::Result::Success) return true;
	W = {};
	if (Widgets->findPanel(Ctx, "HirelingInventoryPanel", &W.window) != Wid::Result::Success) return false;
	W.bar   = Find(W.window, "SkorbisMercPad");
	W.text  = Find(W.bar, "SkorbisMercPadText");
	W.left  = Find(W.bar, LeftName);
	W.right = Find(W.bar, RightName);
	if (W.right == Wid::InvalidHandle || W.left == Wid::InvalidHandle || W.text == Wid::InvalidHandle) {
		W = {};
		return false;
	}
	return true;
}

// Every time the window opens: the game may have built it new, and the handles do not tell. The layout parser drops click targets it does not
// know, so the clicks are bound here.
void Bind() {
	(void)Widgets->setWidgetEventMessage(Ctx, W.left, Wid::EventKind::Click, Target, LeftName);
	(void)Widgets->setWidgetEventMessage(Ctx, W.right, Wid::EventKind::Click, Target, RightName);
	Painted.clear();
}

auto WindowOpen() -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.flags & D2RL::Panels::UiControllerInput) != 0
		&& (state.openStockPanels >> static_cast<unsigned>(D2RL::Panels::StockPanel::HirelingInventory) & 1) != 0;
}

void __cdecl Step(const D2RL::PluginContext*, void* user) noexcept { SeveralStep(static_cast<int>(reinterpret_cast<std::intptr_t>(user))); }
void __cdecl Fill(const D2RL::PluginContext*, void* user) noexcept { SeveralPick(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(user))); }

void Paint(const SeenMercs& seen) {
	const int  count = static_cast<int>(seen.all.size()), most = SeveralMaximum();
	const auto shown = std::find_if(seen.all.begin(), seen.all.end(), [&](const SeenMerc& merc) { return merc.unit == seen.shown; });
	const bool on    = SeveralLive() && shown != seen.all.end() && (most > 0 || count > 1);
	std::string text;
	if (on) {
		const std::string name = SeveralCardName(seen.shown);
		text = Txt::Fill(name.empty() ? Txt::BarNumber : shown->dead ? Txt::BarNumberDead : Txt::BarNumberName,
			{std::to_string(shown - seen.all.begin() + 1), std::to_string(most > 0 ? most : count), name});
	}
	const std::string paint = (on ? "on " : "off ") + text;
	if (paint == Painted) return;
	(void)Widgets->setText(Ctx, W.text, text.c_str());
	(void)Widgets->setWidgetVisible(Ctx, W.bar, on);
	Painted = paint;
}

auto __cdecl OnClick(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	using Action = D2RL::SharedEvents::UiMessageAction;
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr
		|| std::strcmp(event->target, Target) != 0) return Action::Continue;
	const bool left = std::strcmp(event->command, LeftName) == 0;
	if (left || std::strcmp(event->command, RightName) == 0) {
		FocusLeft = left;
		SteppedAt = Ms();
		OpenedAt  = 0;   // the focus waits for the window that opens now
		(void)Threads->runOnUiThread(context, Step, reinterpret_cast<void*>(static_cast<std::intptr_t>(left ? -1 : 1)));   // not in the middle of the click
	}
	return Action::Consume;
}

}  // namespace

void SeveralPadStart(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	using Query = D2RL::ServiceQueryResult;
	const D2RL::WidgetService*      widgets = nullptr;
	const D2RL::SharedEventService* events  = nullptr;
	if (context->QueryService(&Panels) != Query::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceUnregisterNpcMenuEntryFieldEnd)
		|| context->QueryService(&widgets) != Query::Success || !D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceSetWidgetEventMessageFieldEnd)
		|| context->QueryService(&events) != Query::Success || !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize)) return;
	D2RL::SharedEvents::UiMessageListener clicks {};
	clicks.structSize = D2RL::SharedEvents::UiMessageListenerSize;
	clicks.callback   = OnClick;
	D2RL::SharedEvents::ListenerHandle handle = D2RL::SharedEvents::InvalidHandle;
	if (events->registerUiMessageListener(context, &clicks, &handle) != D2RL::SharedEvents::Result::Success) {
		context->LogInfo("Mercenary window with a controller: the loader took no listener, the two arrows do nothing.");
		return;
	}
	Widgets = widgets;
}

// every frame; without a controller it ends at once
void SeveralPadFrame() {
	if (Widgets == nullptr) return;
	if (!WindowOpen()) {
		OpenedAt = 0;
		Bound    = false;
		InWindow = NoUnit;
		return;
	}
	const std::uint64_t now = Ms();
	if (OpenedAt == 0) {
		OpenedAt  = now;
		PaintedAt = 0;
		Bound     = false;
	}
	if (now - PaintedAt < PaintEvery || !FindWidgets()) return;
	PaintedAt = now;
	if (!Bound) Bind();
	Bound = true;
	const SeenMercs seen = SeveralLive() ? SeveralSeen() : SeenMercs {};
	SeveralCardsAsk(1000);
	Paint(seen);
	// the window reads the gear once, when it opens. Somebody else now (the shown one died, or left): fill it again
	if (InWindow != NoUnit && seen.shown != NoUnit && InWindow != seen.shown && now - SteppedAt > FillEvery && now - FilledAt > FillEvery) {
		FilledAt = now;
		(void)Threads->runOnUiThread(Ctx, Fill, reinterpret_cast<void*>(static_cast<std::uintptr_t>(seen.shown)));
	}
	InWindow = seen.shown;
	if (SteppedAt == 0 || now - OpenedAt < FocusAfter) return;   // the game sets its own first focus before that
	if (now - SteppedAt > FocusUntil || Widgets->focusWidget(Ctx, FocusLeft ? W.left : W.right) == Wid::Result::Success) SteppedAt = 0;
}
