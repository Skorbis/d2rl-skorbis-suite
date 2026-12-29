// Skorbis QoL Bundle - the button of Stash Anywhere (stash_anywhere.cpp) in the player inventory.
//
// One child layout (D2RMM data mod): a 98 x 98 root skorbis-qol-bundle/StashButton with eight buttons in it, one of them shown. As for Deposit:
// StashInv (lid closed, muted) while the stash is closed, StashInvOpen (lid open, bright) while it is open. The same two again with the orange portal
// (StashInvGold, StashInvGoldOpen) for a character that has the Town Portal reward of the Chronicle switched on: the game keeps that switch as a
// state on the player. All four again smaller (...Framed) for the frames of the UI Bundle. An older data mod has fewer or none: then the large one,
// the blue one, or only the key.
// Place: with the Skorbis UI Bundle the slot picked in Options > Extensions > Inventory Buttons (inventory_slots_api.h), at first slot 4; without it
// slot 3, right of the gold. Only the inventory, not the stash; not in the windows for a controller. SDK only.

#include "qol.h"
#include "first_places.h"
#include "inventory_slots_api.h"
#include "slot_button.h"

#include <atomic>
#include <cstring>
#include <string>

namespace {

using Handle  = D2RL::Widgets::WidgetHandle;
using WResult = D2RL::Widgets::Result;

constexpr const char*  Inventories[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};
constexpr const char*  RootName   = "skorbis-qol-bundle/StashButton";
constexpr const char*  Names[]    = {"StashInv", "StashInvOpen", "StashInvGold", "StashInvGoldOpen", "StashInvFramed", "StashInvOpenFramed", "StashInvGoldFramed", "StashInvGoldOpenFramed"};
constexpr std::size_t  Looks      = 8;     // + 1 = lid open, + 2 = the portal of the reward, + 4 = smaller, for a frame
constexpr std::uint32_t PortalReward = 220;   // states.txt "chronicleportal" (SetChronicleCosmeticsCommand names it too)
constexpr const char*  Target     = "SkorbisQolStash";
constexpr const char*  Command    = "Toggle";
constexpr const char*  ButtonId   = "qol.stash";
constexpr std::int32_t TallHeight = 1713;   // the 10x6 inventory of the UI Bundle

const D2RL::PluginContext*              Ctx    = nullptr;
const D2RL::SharedEventService*         Events = nullptr;
const D2RL::PluginCommunicationService* Comm   = nullptr;
const D2RL::UnitService*                Units  = nullptr;   // these two only for the colour of the portal, nullptr = always blue
const D2RL::StatService*                Stats  = nullptr;
const SkInvSlots::Table*                Slots  = nullptr;   // UI thread, like the next one
bool                                    Frames = false;     // version 2 of the slots: they may have frames, and want to know whether the button is shown

std::atomic_bool Ready {false}, Queued {false}, Here {false}, NoSlot {false};
std::atomic_bool NoArt {false};   // the data mod has the layout, but no button in it: its pictures are missing
std::atomic_int  Repeats {0};   // a panel that just opened may still be building its widgets

auto OrangePortal() -> bool {   // UI thread
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	bool             on     = false;
	return Units != nullptr && Stats != nullptr && Units->getLocalPlayer(Ctx, &player) == D2RL::Units::Result::Success
		&& Stats->hasState(Ctx, player, PortalReward, &on) == D2RL::Stats::Result::Success && on;
}

auto Wanted() -> bool { return StashAnywhereOn() && CfgBool("stash_anywhere", "button", true); }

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
	Slots = static_cast<const SkInvSlots::Table*>(got.table);
	Frames = got.serviceVersion >= 2 && got.tableSize >= sizeof(SkInvSlots::Table);
	if (Frames) (void)SkFirst::Register(Slots, ButtonId, "Stash Anywhere");
	else (void)Slots->registerButton(ButtonId, "Stash Anywhere");
}

auto RectFor(bool tall, D2RL::Widgets::Rect& rect) -> bool {
	if (Slots == nullptr) {
		rect = {812, tall ? 1526 : 1320, 98, 98};
		return true;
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
	Widget panel, root, buttons[Looks];
	D2RL::Widgets::State state {};
	if (Widgets->findPanel(Ctx, inventory, &panel.h) != WResult::Success || Widgets->getWidgetState(Ctx, panel.h, &state) != WResult::Success || !state.visible
		|| !root.Find(panel.h, RootName)) return;
	NoArt.store(!buttons[0].Find(root.h, Names[0]));
	if (NoArt.load()) return;
	Here.store(true);
	D2RL::Widgets::Rect size {}, rect {};
	const bool slot = Widgets->getWidgetRect(Ctx, panel.h, &size) == WResult::Success && RectFor(size.height >= TallHeight - 2, rect);
	NoSlot.store(!slot);
	const bool shown = slot && Wanted();
	bool       found[Looks] {true};
	for (std::size_t i = 1; i < Looks; ++i) found[i] = buttons[i].Find(root.h, Names[i]);
	std::size_t look = (shown && StashOpen() ? 1U : 0U) + (shown && OrangePortal() ? 2U : 0U) + (shown && Frames && Slots->framed(SkInvSlots::Inventory) ? 4U : 0U);
	if (!found[look]) look &= 3U;   // an older data mod
	if (!found[look]) look &= 1U;
	if (!found[look]) look = 0;
	if (shown) (void)Widgets->setWidgetRect(Ctx, root.h, &rect);
	for (std::size_t i = 0; i < Looks; ++i) {
		if (!found[i]) continue;
		// the layout parser drops click targets it does not know, so the click is bound here
		if (shown && i == look) (void)Widgets->setWidgetEventMessage(Ctx, buttons[i].h, D2RL::Widgets::EventKind::Click, Target, Command);
		Show(buttons[i].h, shown && i == look);
	}
	if (shown) (void)Widgets->setWidgetVisible(Ctx, root.h, true);
	else (void)SkSlotButton::Park(Widgets, Ctx, root.h, std::initializer_list<const char*> {});   // its buttons are off already
}

void Queue() noexcept;

void __cdecl ApplyOnUi(const D2RL::PluginContext*, void*) noexcept {
	Queued.store(false);
	try {
		JoinSlots();
		if (Frames) Slots->setShown(ButtonId, Wanted() && !NoArt.load());   // no button, then no frame either
		for (const char* name : Inventories) Place(name);
	} catch (...) {
		Ctx->LogInfo("Stash button: could not be placed.");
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
	if (event == nullptr || event->state == nullptr || (event->state->openStockPanels & (1ULL << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::PlayerInventory))) == 0) return;
	Repeats.store(3);
	Queue();
}

auto __cdecl OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr
		|| std::strcmp(event->target, Target) != 0) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	if (std::strcmp(event->command, Command) == 0 && Wanted()) (void)StashAnywhereRequest("button");
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

}  // namespace

void StashButtonInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (Widgets == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceRegisterUiStateListenerFieldEnd)
		|| context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)) return;
	if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
	if (context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetLocalPlayerFieldEnd)) Units = nullptr;
	if (context->QueryService(&Stats) != D2RL::ServiceQueryResult::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceHasStateFieldEnd)) Stats = nullptr;
	D2RL::Panels::ChildLayoutRegistration child {};
	child.structSize = D2RL::Panels::ChildLayoutRegistrationSize;
	child.flags      = D2RL::Panels::ChildLayoutFlags::KeyboardMouseOnly;
	child.stockPanel = D2RL::Panels::StockPanel::PlayerInventory;
	child.localId    = "StashButton";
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
		context->LogInfo("Stash button: the loader did not take it. The key works.");
		return;
	}
	Ready.store(true);   // the first look (StashAnywhereRefresh) joins the slots of the UI Bundle, so the button is in its settings from the start
}

void StashButtonRefresh() noexcept {
	if (Ready.load()) Queue();   // an open window shows the change at once
}

auto StashButtonHere() noexcept -> bool { return Ready.load(); }

auto StashButtonStatus() -> std::string {
	if (!Ready.load()) return "off - this D2RLoader lacks a service it needs";
	if (!Wanted()) return "off - switched off in the settings";
	if (!Here.load()) return "not seen yet (the inventory was not open, or the D2RMM data mod \"Skorbis QoL Bundle\" is older)";
	return NoSlot.load() ? "off - it is in no slot, or that page is off (Options > Extensions > Inventory Buttons)" : "on";
}
