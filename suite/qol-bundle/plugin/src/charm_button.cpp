// Skorbis QoL Bundle - the button of the Charm Inventory (charm_inventory.cpp) in the player inventory.
//
// One child layout (D2RMM data mod): a 98 x 98 root skorbis-qol-bundle/SkCharmBtn with SkCharmBtnBtn and SkCharmBtnFramed, a smaller one for the frames of the
// UI Bundle. Place: with the Skorbis UI Bundle the slot picked in Options > Extensions > Inventory Buttons, at first slot 1 (first_places.h). The button's name
// there is "ui.charm" for ever: the players' settings have it. Without the UI Bundle own_places.h; no room = no button, the key opens the window.
// An older UI Bundle has a button of that name itself. It hides it while its own Charm Inventory is off, and ours is off while that one is on.
// Only the inventory of mouse and keyboard: with a controller the charms are a tab. SDK only.

#include "qol.h"
#include "first_places.h"
#include "inventory_slots_api.h"
#include "own_places.h"
#include "slot_button.h"

#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

#include <atomic>
#include <cstring>
#include <initializer_list>
#include <string>

namespace {

using Handle  = D2RL::Widgets::WidgetHandle;
using WResult = D2RL::Widgets::Result;

constexpr const char*  Inventories[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};
constexpr const char*  RootName   = "skorbis-qol-bundle/SkCharmBtn";
constexpr const char*  ButtonName = "SkCharmBtnBtn";
constexpr const char*  FramedName = "SkCharmBtnFramed";
constexpr const char*  Target     = "SkorbisQolCharm";
constexpr const char*  Command    = "Toggle";
constexpr const char*  ButtonId   = SkFirst::Charms;
constexpr std::int32_t TallHeight = 1713;   // the 10x6 inventory of the UI Bundle

const D2RL::PluginContext*              Ctx    = nullptr;
const D2RL::SharedEventService*         Events = nullptr;
const D2RL::PluginCommunicationService* Comm   = nullptr;
const SkInvSlots::Table*                Slots  = nullptr;   // UI thread, like the next one
bool                                    Frames = false;     // version 2 of the slots: they may have frames, and want to know whether the button is shown

std::atomic_bool Ready {false}, Queued {false}, Here {false}, NoPlace {false};
std::atomic_int  Repeats {0};   // a panel that just opened may still be building its widgets

struct Widget {   // gives its handle back
	Handle h = D2RL::Widgets::InvalidHandle;
	Widget() = default;
	Widget(const Widget&) = delete;
	auto operator=(const Widget&) -> Widget& = delete;
	~Widget() { if (h != D2RL::Widgets::InvalidHandle) (void)Widgets->releaseHandle(Ctx, h); }
	auto Find(Handle parent, const char* name) -> bool { return Widgets->findWidget(Ctx, parent, name, &h) == WResult::Success; }
};

void JoinSlots() {   // UI thread, every plugin is loaded by then
	if (Slots != nullptr || Comm == nullptr) return;
	D2RL::PluginCommunication::AcquireServiceRequest rq {};
	rq.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	rq.providerPluginId = SkInvSlots::ProviderId;
	rq.name             = SkInvSlots::ServiceName;
	rq.minimumVersion   = 1;
	rq.minimumTableSize = SkInvSlots::Version1Size;
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (Comm->acquireService(Ctx, &rq, &got) != D2RL::PluginCommunication::Result::Success || got.table == nullptr) return;
	Slots  = static_cast<const SkInvSlots::Table*>(got.table);
	Frames = got.serviceVersion >= 2 && got.tableSize >= sizeof(SkInvSlots::Table);
	if (Frames) (void)SkFirst::Register(Slots, ButtonId, "Charm Inventory");
	else (void)Slots->registerButton(ButtonId, "Charm Inventory");
}

auto RectFor(bool tall, D2RL::Widgets::Rect& rect) -> bool {
	if (Slots == nullptr) {
		const int x = SkOwnPlaces::Of(OwnButtonsShown()).charms;
		rect = {x, tall ? 1526 : 1320, 98, 98};
		return x != 0;
	}
	SkInvSlots::SlotRect r {};
	const int slot = Slots->slotOf(ButtonId);
	if (slot < 1 || !Slots->slotRect(slot, tall, &r)) return false;
	rect = {r.x, r.y, r.width, r.height};
	return true;
}

void Show(Handle widget, bool shown) {
	(void)Widgets->setWidgetVisible(Ctx, widget, shown);
	(void)Widgets->setWidgetEnabled(Ctx, widget, shown);
}

void Place(const char* inventory) {
	Widget panel, root, button, framed;
	D2RL::Widgets::State state {};
	if (Widgets->findPanel(Ctx, inventory, &panel.h) != WResult::Success || Widgets->getWidgetState(Ctx, panel.h, &state) != WResult::Success || !state.visible
		|| !root.Find(panel.h, RootName) || !button.Find(root.h, ButtonName)) return;
	Here.store(true);
	D2RL::Widgets::Rect size {}, rect {};
	const bool place = Widgets->getWidgetRect(Ctx, panel.h, &size) == WResult::Success && RectFor(size.height >= TallHeight - 2, rect);
	NoPlace.store(!place);
	const bool shown = place && CharmInventoryActive(), small = framed.Find(root.h, FramedName) && Frames && Slots->framed(SkInvSlots::Inventory);
	if (!shown) {
		(void)SkSlotButton::Park(Widgets, Ctx, root.h, std::initializer_list<const char*> {ButtonName, FramedName});
		return;
	}
	(void)Widgets->setWidgetRect(Ctx, root.h, &rect);
	// the layout parser drops click targets it does not know, so the click is bound here
	(void)Widgets->setWidgetEventMessage(Ctx, small ? framed.h : button.h, D2RL::Widgets::EventKind::Click, Target, Command);
	Show(button.h, !small);
	if (framed.h != D2RL::Widgets::InvalidHandle) Show(framed.h, small);
	(void)Widgets->setWidgetVisible(Ctx, root.h, true);
}

void Queue() noexcept;

void __cdecl ApplyOnUi(const D2RL::PluginContext*, void*) noexcept {
	Queued.store(false);
	try {
		JoinSlots();
		if (Frames) Slots->setShown(ButtonId, CharmInventoryActive());   // no button, then no frame either
		for (const char* name : Inventories) Place(name);
	} catch (...) {
		Ctx->LogInfo("Charm Inventory button: could not be placed.");
	}
	if (Repeats.load() > 0) {
		Repeats.fetch_sub(1);
		Queue();
	}
}

void Queue() noexcept {
	if (Queued.exchange(true)) return;
	if (Threads->runOnUiThread(Ctx, ApplyOnUi, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

void __cdecl OnUiState(const D2RL::PluginContext*, const D2RL::Panels::UiStateEvent* event, void*) noexcept {
	CharmInventoryWindows();   // with a controller the charms open beside the inventory
	if (event == nullptr || event->state == nullptr || (event->state->openStockPanels & (1ULL << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::PlayerInventory))) == 0) return;
	Repeats.store(3);
	Queue();
}

void __cdecl Toggle(const D2RL::PluginContext*, void*) noexcept { CharmInventoryToggle(); }
auto __cdecl OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr
		|| std::strcmp(event->target, Target) != 0) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	if (std::strcmp(event->command, Command) == 0) (void)Threads->runOnUiThread(Ctx, Toggle, nullptr);
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

}  // namespace

void CharmButtonInit(const D2RL::PluginContext* context) noexcept {   // in the load, also with the module off: then it only tells the slots so
	Ctx = context;
	if (Widgets == nullptr || Threads == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceRegisterUiStateListenerFieldEnd)
		|| context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)) {
		context->LogInfo("Charm Inventory button: off - this D2RLoader lacks a service it needs.");
		return;
	}
	if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
	D2RL::Panels::ChildLayoutRegistration child {};
	child.structSize = D2RL::Panels::ChildLayoutRegistrationSize;
	child.flags      = D2RL::Panels::ChildLayoutFlags::KeyboardMouseOnly;
	child.stockPanel = D2RL::Panels::StockPanel::PlayerInventory;
	child.localId    = "SkCharmBtn";
	D2RL::Panels::ChildLayoutHandle handle = D2RL::Panels::InvalidChildLayoutHandle;
	D2RL::SharedEvents::UiMessageListener clicks {};
	clicks.structSize = D2RL::SharedEvents::UiMessageListenerSize;
	clicks.callback   = OnUiMessage;
	D2RL::SharedEvents::ListenerHandle clickHandle = D2RL::SharedEvents::InvalidHandle;
	D2RL::Panels::UiStateListener states {};
	states.structSize = D2RL::Panels::UiStateListenerSize;
	states.callback   = OnUiState;
	D2RL::Panels::UiStateListenerHandle stateHandle = 0;
	if (Panels->registerChildLayout(context, &child, &handle) != D2RL::Panels::Result::Success
		|| Events->registerUiMessageListener(context, &clicks, &clickHandle) != D2RL::SharedEvents::Result::Success
		|| Panels->registerUiStateListener(context, &states, &stateHandle) != D2RL::Panels::Result::Success) {
		context->LogInfo("Charm Inventory button: the loader did not take it. The key works.");
		return;
	}
	Ready.store(true);
	Queue();   // joins the slots of the UI Bundle, so the button is in its settings from the start
}

auto CharmButtonListens() noexcept -> bool { return Ready.load(); }
void CharmButtonRefresh() noexcept { if (Ready.load()) Queue(); }   // another button of ours may have come or gone

auto CharmButtonStatus() -> std::string {
	if (!Ready.load()) return "off - this D2RLoader lacks a service it needs";
	if (!CharmInventoryActive()) return "off with the module";
	if (!Here.load()) return "not seen yet (the inventory was not open, or the D2RMM data mod \"Skorbis QoL Bundle\" is older)";
	return NoPlace.load() ? "no place for it: the key opens the window (with the UI Bundle: Options > Extensions > Inventory Buttons)" : "on";
}
