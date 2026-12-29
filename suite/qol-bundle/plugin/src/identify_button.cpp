// Skorbis QoL Bundle - the button of Identify All (mass_identify.cpp) in the player inventory or on the stash.
//
// One child layout for each of the two windows (D2RMM data mod): a 98 x 98 root skorbis-qol-bundle/IdentifyButton or .../IdentifyStash with the
// button in it and a second, smaller one for the frames of the UI Bundle (...Framed); without that one the normal one is shown.
// Place: with the Skorbis UI Bundle the slot picked in Options > Extensions > Inventory Buttons or Stash Buttons (inventory_slots_api.h), at first
// slot 2 of the inventory; without it slot 1, left of the deposit button. Placed again whenever a panel opens or the stash view changes.
// Not in the windows for a controller: there the hotkey can have a controller button. SDK only.

#include "identify.h"
#include "first_places.h"
#include "inventory_slots_api.h"
#include "slot_button.h"

#include <atomic>
#include <cstring>
#include <mutex>
#include <string>

namespace {

using Handle  = D2RL::Widgets::WidgetHandle;
using WResult = D2RL::Widgets::Result;

struct Window { std::uint32_t slots; const char* panels[2]; D2RL::Panels::StockPanel stock; const char* localId; const char* root; const char* button; const char* framed; };
constexpr Window Windows[] = {
	{SkInvSlots::Inventory, {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"}, D2RL::Panels::StockPanel::PlayerInventory, "IdentifyButton",
		"skorbis-qol-bundle/IdentifyButton", "IdentifyInv", "IdentifyInvFramed"},
	{SkInvSlots::Stash, {"BankExpansionLayout", nullptr}, D2RL::Panels::StockPanel::Stash, "IdentifyStash", "skorbis-qol-bundle/IdentifyStash", "IdentifyStashPlain", "IdentifyStashFramed"},
};
constexpr const char*  Target     = "SkorbisQolIdentify";
constexpr const char*  Command    = "Identify";
constexpr const char*  ButtonId   = "qol.identify";
constexpr std::int32_t TallHeight = 1713;   // the 10x6 inventory of the UI Bundle

const D2RL::PluginContext*              Ctx    = nullptr;
const D2RL::SharedEventService*         Events = nullptr;
const D2RL::PluginCommunicationService* Comm   = nullptr;
const SkInvSlots::Table*                Slots  = nullptr;   // nullptr = no UI Bundle: slot 1 of the inventory
bool                                    StashSlots = false; // the UI Bundle has slots on the stash too (version 2 of the service)

std::atomic_bool Ready {false};
std::atomic_bool Queued {false};
std::atomic_int  Repeats {0};   // a panel that just opened may still be building its widgets

std::mutex  StateLock;
std::string Off = "not started";   // empty = on

void SetOff(const std::string& why) {
	std::lock_guard<std::mutex> guard(StateLock);
	Off = why;
}

auto Wanted() -> bool { return MassIdentifyOn() && CfgBool("mass_identify", "button", true); }

// A widget handle that gives itself back.
struct Widget {
	Handle h = D2RL::Widgets::InvalidHandle;
	Widget() = default;
	Widget(const Widget&) = delete;
	auto operator=(const Widget&) -> Widget& = delete;
	~Widget() { if (h != D2RL::Widgets::InvalidHandle) (void)Widgets->releaseHandle(Ctx, h); }
	auto Find(Handle parent, const char* name) -> bool { return Widgets->findWidget(Ctx, parent, name, &h) == WResult::Success; }
};

void FindSlots() {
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
	Slots = static_cast<const SkInvSlots::Table*>(got.table);
	StashSlots = got.serviceVersion >= 2 && got.tableSize >= sizeof(SkInvSlots::Table);
	if (StashSlots) (void)SkFirst::Register(Slots, ButtonId, "Identify All");
	else (void)Slots->registerButton(ButtonId, "Identify All");
}

// where it stands in this window now, false = not here
auto RectFor(const Window& window, const D2RL::Widgets::Rect& panel, D2RL::Widgets::Rect& rect) -> bool {
	const bool inventory = window.slots == SkInvSlots::Inventory, tall = panel.height >= TallHeight - 2;
	if (Slots == nullptr) {
		rect = {126, tall ? 1526 : 1320, 98, 98};
		return inventory;
	}
	SkInvSlots::SlotRect r {};
	const int  slot  = StashSlots ? Slots->slotIn(ButtonId, window.slots) : inventory ? Slots->slotOf(ButtonId) : 0;
	const bool found = slot > 0 && (StashSlots ? Slots->slotRectIn(window.slots, slot, panel.width, panel.height, &r) : Slots->slotRect(slot, tall, &r));
	rect = {r.x, r.y, r.width, r.height};
	return found;
}

void Show(Handle widget, bool shown) {
	(void)Widgets->setWidgetVisible(Ctx, widget, shown);
	(void)Widgets->setWidgetEnabled(Ctx, widget, shown);
}

void Place(const Window& window, const char* name) {
	Widget panel, root, button, framed;
	D2RL::Widgets::State state {};
	if (name == nullptr || Widgets->findPanel(Ctx, name, &panel.h) != WResult::Success || Widgets->getWidgetState(Ctx, panel.h, &state) != WResult::Success || !state.visible) return;
	if (!root.Find(panel.h, window.root) || !button.Find(root.h, window.button)) {
		if (Repeats.load() == 0 && window.slots == SkInvSlots::Inventory) SetOff("not in this window (a controller, or an older D2RMM data mod \"Skorbis QoL Bundle\")");
		return;
	}
	D2RL::Widgets::Rect size {}, rect {};
	const bool here = Wanted() && Widgets->getWidgetRect(Ctx, panel.h, &size) == WResult::Success && RectFor(window, size, rect);
	if (here) {
		const bool has = framed.Find(root.h, window.framed), small = has && StashSlots && Slots->framed(window.slots);
		// the layout parser drops click targets it does not know, so the clicks are bound here
		(void)Widgets->setWidgetEventMessage(Ctx, button.h, D2RL::Widgets::EventKind::Click, Target, Command);
		if (has) (void)Widgets->setWidgetEventMessage(Ctx, framed.h, D2RL::Widgets::EventKind::Click, Target, Command);
		(void)Widgets->setWidgetRect(Ctx, root.h, &rect);
		Show(button.h, !small);
		if (has) Show(framed.h, small);
		(void)Widgets->setWidgetVisible(Ctx, root.h, true);
	} else (void)SkSlotButton::Park(Widgets, Ctx, root.h, std::initializer_list<const char*> {window.button, window.framed});
	const bool somewhere = here || Slots == nullptr || Slots->slotOf(ButtonId) > 0 || (StashSlots && Slots->slotIn(ButtonId, SkInvSlots::Stash) > 0);
	SetOff(somewhere ? "" : "it is in no slot, or the page of its slot is off (Options > Extensions > Inventory Buttons, Stash Buttons)");
}

void Queue() noexcept;

void __cdecl ApplyOnUi(const D2RL::PluginContext*, void*) noexcept {
	Queued.store(false);
	try {
		FindSlots();
		if (StashSlots) Slots->setShown(ButtonId, Wanted());
		for (const auto& window : Windows) for (const char* name : window.panels) Place(window, name);
	} catch (...) {
		Ctx->LogInfo("Identify button: could not be placed.");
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
	if (event == nullptr || event->state == nullptr) return;
	std::uint64_t ours = 0;
	for (const auto& window : Windows) ours |= 1ULL << static_cast<std::uint32_t>(window.stock);
	if ((event->state->openStockPanels & ours) == 0) return;
	Repeats.store(3);
	Queue();
}

auto __cdecl OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr
		|| std::strcmp(event->target, Target) != 0) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	const bool early = StashSlots && Slots->slotIn(ButtonId, SkInvSlots::Stash) > 0 && !StashTakesClicks();   // the second half of a double click (stash_click.h)
	if (std::strcmp(event->command, Command) == 0 && Wanted() && !early) (void)MassIdentifyRequest("button");
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	if (Widgets == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceRegisterUiStateListenerFieldEnd)
		|| context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)) {
		return "this D2RLoader lacks a service it needs";
	}
	for (const auto& window : Windows) {
		D2RL::Panels::ChildLayoutRegistration child {};
		child.structSize = D2RL::Panels::ChildLayoutRegistrationSize;
		child.flags      = D2RL::Panels::ChildLayoutFlags::KeyboardMouseOnly;
		child.stockPanel = window.stock;
		child.localId    = window.localId;
		D2RL::Panels::ChildLayoutHandle handle = D2RL::Panels::InvalidChildLayoutHandle;
		if (Panels->registerChildLayout(context, &child, &handle) == D2RL::Panels::Result::Success) continue;
		if (window.slots == SkInvSlots::Inventory) return "the loader did not take its layout";
		context->LogInfo("Identify button: the loader did not take the one for the stash.");
	}
	D2RL::SharedEvents::UiMessageListener clicks {};
	clicks.structSize = D2RL::SharedEvents::UiMessageListenerSize;
	clicks.callback   = OnUiMessage;
	D2RL::SharedEvents::ListenerHandle clickHandle = D2RL::SharedEvents::InvalidHandle;
	D2RL::Panels::UiStateListener states {};
	states.structSize = D2RL::Panels::UiStateListenerSize;
	states.callback   = OnUiState;
	D2RL::Panels::UiStateListenerHandle stateHandle = 0;
	if (Events->registerUiMessageListener(context, &clicks, &clickHandle) != D2RL::SharedEvents::Result::Success
		|| Panels->registerUiStateListener(context, &states, &stateHandle) != D2RL::Panels::Result::Success) {
		return "the loader did not take its listeners";
	}
	return nullptr;
}

}  // namespace

void IdentifyButtonRefresh() noexcept {
	if (Ready.load()) Queue();   // an open window shows the change at once
}

auto IdentifyButtonStatus() -> std::string {
	if (Ready.load() && !Wanted()) return "off - switched off in the settings";
	std::lock_guard<std::mutex> guard(StateLock);
	return Off.empty() ? "on" : "off - " + Off;
}

auto IdentifyButtonPlace(D2RL::Widgets::ScreenRect& rect) noexcept -> bool {
	if (!Ready.load() || !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceGetWidgetScreenRectFieldEnd)) return false;
	for (const auto& window : Windows) for (const char* name : window.panels) {
		Widget panel, root;
		D2RL::Widgets::State state {};
		if (name != nullptr && Widgets->findPanel(Ctx, name, &panel.h) == WResult::Success && Widgets->getWidgetState(Ctx, panel.h, &state) == WResult::Success && state.visible
			&& root.Find(panel.h, window.root) && Widgets->getWidgetState(Ctx, root.h, &state) == WResult::Success && state.visible
			&& Widgets->getWidgetScreenRect(Ctx, root.h, &rect) == WResult::Success && rect.width > 0) return true;
	}
	return false;
}

void IdentifyButtonInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (const char* why = WhyNot(context); why != nullptr) {
		SetOff(why);
		return;
	}
	SetOff("");
	if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
	Ready.store(true);   // the first look (MassIdentifyRefresh) joins the slots of the UI Bundle: once the game's UI runs every plugin is loaded
}
