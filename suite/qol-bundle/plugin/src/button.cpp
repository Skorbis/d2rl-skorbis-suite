// Skorbis QoL Bundle - the deposit button in the player inventory or on the stash ([deposit] inventory_button, on at first).
//
// Two ButtonWidgets in one 98 x 98 root (child layout skorbis-qol-bundle/DepositButton, written by the D2RMM data mod):
//   stash closed -> DepositIdle  (muted, tooltip "Open your stash to deposit", a click does nothing)
//   stash open   -> DepositReady (open chest, tooltip "Deposit stash stackables", a click deposits)
// Each again smaller (DepositIdleFramed, DepositReadyFramed) for the frames of the UI Bundle; without both of them the normal ones stay.
// On the stash a second root (child layout skorbis-qol-bundle/DepositStash): always the open chest, plain or smaller for the UI Bundle's frames.
// Place: with the Skorbis UI Bundle the slot picked in Options > Extensions > Inventory Buttons or Stash Buttons (inventory_slots_api.h), at first slot 4 of the stash,
// without it slot 1 of the inventory, left of the gold box. Placed again whenever a panel opens or the stash view changes. SDK only.
// The frame callback here also tells the other buttons of the bundle that something about the slots changed, with Deposit switched off too.

#include "qol.h"
#include "first_places.h"
#include "inventory_slots_api.h"
#include "slot_button.h"
#include "stash_click.h"
#include "item_lock.h"
#include "armory.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

namespace {

using Handle  = D2RL::Widgets::WidgetHandle;
using WResult = D2RL::Widgets::Result;

constexpr const char* LocalId   = "DepositButton";
constexpr const char* RootName  = "skorbis-qol-bundle/DepositButton";
constexpr const char* IdleName  = "DepositIdle";
constexpr const char* ReadyName = "DepositReady";
constexpr const char* IdleFramed  = "DepositIdleFramed";
constexpr const char* ReadyFramed = "DepositReadyFramed";
constexpr const char* StashId     = "DepositStash";   // the one on the stash
constexpr const char* StashRoot   = "skorbis-qol-bundle/DepositStash";
constexpr const char* StashPlain  = "DepositStashPlain";
constexpr const char* StashFramed = "DepositStashFramed";
constexpr const char* StashPanel  = "BankExpansionLayout";
constexpr const char* PadId     = "DepositPad";   // the one in the controller's inventory: beside the gold box, never hidden
constexpr const char* PadRoot   = "skorbis-qol-bundle/DepositPad";
constexpr const char* PadIdle   = "DepositPadIdle";
constexpr const char* PadReady  = "DepositPadReady";
constexpr const char* Target    = "SkorbisQol";
constexpr const char* ButtonId  = "qol.deposit";
constexpr const char* Inventories[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};
constexpr std::int32_t TallHeight = 1713;   // the 10x6 inventory of the UI Bundle

const D2RL::PluginContext*              Ctx    = nullptr;
const D2RL::SharedEventService*         Events = nullptr;
const D2RL::OverlayService*             Overlay = nullptr;   // only as a clock
D2RL::Overlay::CallbackHandle           FrameCb = D2RL::Overlay::InvalidCallbackHandle;
const D2RL::PluginCommunicationService* Comm   = nullptr;
std::atomic<const SkInvSlots::Table*>   Slots {nullptr};    // nullptr = no UI Bundle: the button uses slot 1
bool                                    StashSlots = false; // the UI Bundle has slots on the stash too (version 2 of the service)

std::atomic_bool Works {false};    // the loader took the button; without it only the slots are watched for the others
std::atomic_bool Queued {false};
std::atomic_int  Repeats {0};   // a panel that just opened may still be building its widgets
std::atomic_int  Settle {0};    // the same after a change between mouse and controller

constexpr auto Bit(D2RL::Panels::StockPanel panel) -> std::uint64_t { return 1ULL << static_cast<std::uint32_t>(panel); }
constexpr std::uint64_t Windows = Bit(D2RL::Panels::StockPanel::PlayerInventory) | Bit(D2RL::Panels::StockPanel::Stash);
std::atomic_bool        ClicksFed {false};
SkStashClick::Watch     Clicks;   // fed by the windows' listener and, should that miss one, ten times a second

std::mutex  StateLock;
std::string OffReason;          // empty = on

// nullptr = the settings want the button
auto SettingOff() -> const char* {
	return !DepositOn() ? "Deposit is off" : !CfgBool("deposit", "inventory_button", true) ? "switched off in the settings" : nullptr;
}

void SetOff(const std::string& why) {   // "" = on; logs a change
	{
		std::lock_guard<std::mutex> guard(StateLock);
		if (OffReason == why) return;
		OffReason = why;
	}
	Ctx->LogInfo(ButtonStatus().c_str());
}

// A widget handle that gives itself back.
struct Widget {
	Handle h = D2RL::Widgets::InvalidHandle;
	Widget() = default;
	Widget(const Widget&) = delete;
	auto operator=(const Widget&) -> Widget& = delete;
	~Widget() { if (h != D2RL::Widgets::InvalidHandle) (void)Widgets->releaseHandle(Ctx, h); }
};

void FindSlots() {
	if (Slots.load() != nullptr || Comm == nullptr) return;
	D2RL::PluginCommunication::AcquireServiceRequest rq {};
	rq.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	rq.providerPluginId = SkInvSlots::ProviderId;
	rq.name             = SkInvSlots::ServiceName;
	rq.minimumVersion   = 1;
	rq.minimumTableSize = SkInvSlots::Version1Size;
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (Comm->acquireService(Ctx, &rq, &got) != D2RL::PluginCommunication::Result::Success || got.table == nullptr) return;
	const auto* const table = static_cast<const SkInvSlots::Table*>(got.table);
	StashSlots = got.serviceVersion >= 2 && got.tableSize >= sizeof(SkInvSlots::Table);
	if (!Works.load()) StashSlots = false;
	else if (StashSlots) (void)SkFirst::Register(table, ButtonId, "Deposit");
	else (void)table->registerButton(ButtonId, "Deposit");
	Slots.store(table);
}

auto RectFor(bool tall, D2RL::Widgets::Rect& rect) -> bool {
	const SkInvSlots::Table* const slots = Slots.load();
	if (slots == nullptr) {
		rect = {256, tall ? 1526 : 1320, 98, 98};
		return true;
	}
	SkInvSlots::SlotRect r {};
	const int slot = slots->slotOf(ButtonId);
	if (slot < 1 || !slots->slotRect(slot, tall, &r)) return false;
	rect = {r.x, r.y, r.width, r.height};
	return true;
}

void Show(Handle widget, bool shown) {
	(void)Widgets->setWidgetVisible(Ctx, widget, shown);
	(void)Widgets->setWidgetEnabled(Ctx, widget, shown);
}

void Queue() noexcept;

// false = this inventory is not the controller's
auto ApplyPad(Handle panel) -> bool {
	Widget root, idle, ready, gold;
	if (Widgets->findWidget(Ctx, panel, PadRoot, &root.h) != WResult::Success || Widgets->findWidget(Ctx, root.h, PadIdle, &idle.h) != WResult::Success
		|| Widgets->findWidget(Ctx, root.h, PadReady, &ready.h) != WResult::Success) return false;
	(void)Widgets->setWidgetEventMessage(Ctx, idle.h, D2RL::Widgets::EventKind::Click, Target, PadIdle);
	(void)Widgets->setWidgetEventMessage(Ctx, ready.h, D2RL::Widgets::EventKind::Click, Target, PadReady);
	D2RL::Widgets::Rect at {};
	if (Widgets->findWidget(Ctx, panel, "gold_button", &gold.h) == WResult::Success && Widgets->getWidgetRect(Ctx, gold.h, &at) == WResult::Success) {
		const D2RL::Widgets::Rect rect {at.x - 137, at.y + at.height / 2 - 49, 98, 98};
		(void)Widgets->setWidgetRect(Ctx, root.h, &rect);
	}
	// The D-pad goes to the muted one by name, so that one always stays; the bright one lies on it and does the same.
	const char* off = SettingOff();
	Show(ready.h, off == nullptr && StashTakesAll());
	SetOff(off == nullptr ? "" : off);
	return true;
}

void Apply() {
	for (const char* name : Inventories) {
		Widget panel, root, idle, ready, idleSmall, readySmall;
		if (Widgets->findPanel(Ctx, name, &panel.h) != WResult::Success) continue;
		D2RL::Widgets::State state {};
		if (Widgets->getWidgetState(Ctx, panel.h, &state) != WResult::Success || !state.visible) continue;
		if (ApplyPad(panel.h)) continue;
		if (Widgets->findWidget(Ctx, panel.h, RootName, &root.h) != WResult::Success || Widgets->findWidget(Ctx, root.h, IdleName, &idle.h) != WResult::Success
			|| Widgets->findWidget(Ctx, root.h, ReadyName, &ready.h) != WResult::Success) {
			if (Repeats.load() == 0 && Settle.load() == 0) SetOff("its D2RMM data mod \"Skorbis QoL Bundle\" is missing");
			continue;
		}
		if (const char* off = SettingOff(); off != nullptr) {
			(void)SkSlotButton::Park(Widgets, Ctx, root.h, std::initializer_list<const char*> {IdleName, ReadyName, IdleFramed, ReadyFramed});
			SetOff(off);
			continue;
		}
		D2RL::Widgets::Rect panelRect {}, rect {};
		const bool tall = Widgets->getWidgetRect(Ctx, panel.h, &panelRect) == WResult::Success && panelRect.height >= TallHeight - 2;
		if (!RectFor(tall, rect)) {
			(void)SkSlotButton::Park(Widgets, Ctx, root.h, std::initializer_list<const char*> {IdleName, ReadyName, IdleFramed, ReadyFramed});
			SetOff(StashSlots && Slots.load()->slotIn(ButtonId, SkInvSlots::Stash) > 0 ? "" : "it is in no slot, or the page of its slot is off (Options > Extensions > Inventory Buttons, Stash Buttons)");
			continue;
		}
		// the layout parser drops click targets it does not know, so the clicks are bound here
		(void)Widgets->setWidgetEventMessage(Ctx, idle.h, D2RL::Widgets::EventKind::Click, Target, IdleName);
		(void)Widgets->setWidgetEventMessage(Ctx, ready.h, D2RL::Widgets::EventKind::Click, Target, ReadyName);
		const bool hasIdle  = Widgets->findWidget(Ctx, root.h, IdleFramed, &idleSmall.h) == WResult::Success;
		const bool hasReady = Widgets->findWidget(Ctx, root.h, ReadyFramed, &readySmall.h) == WResult::Success;
		const bool open = StashTakesAll(), small = hasIdle && hasReady && StashSlots && Slots.load()->framed(SkInvSlots::Inventory);
		(void)Widgets->setWidgetRect(Ctx, root.h, &rect);
		Show(idle.h, !open && !small);
		Show(ready.h, open && !small);
		if (hasIdle) {
			(void)Widgets->setWidgetEventMessage(Ctx, idleSmall.h, D2RL::Widgets::EventKind::Click, Target, IdleName);
			Show(idleSmall.h, !open && small);
		}
		if (hasReady) {
			(void)Widgets->setWidgetEventMessage(Ctx, readySmall.h, D2RL::Widgets::EventKind::Click, Target, ReadyName);
			Show(readySmall.h, open && small);
		}
		(void)Widgets->setWidgetVisible(Ctx, root.h, true);
		SetOff("");
	}
}

// the one on the stash; not there with a controller, or with an older data mod
void ApplyStash() {
	Widget panel, root, plain, framed;
	if (Widgets->findPanel(Ctx, StashPanel, &panel.h) != WResult::Success) return;
	D2RL::Widgets::State state {};
	if (Widgets->getWidgetState(Ctx, panel.h, &state) != WResult::Success || !state.visible) return;
	if (Widgets->findWidget(Ctx, panel.h, StashRoot, &root.h) != WResult::Success || Widgets->findWidget(Ctx, root.h, StashPlain, &plain.h) != WResult::Success) return;
	const bool has = Widgets->findWidget(Ctx, root.h, StashFramed, &framed.h) == WResult::Success;
	D2RL::Widgets::Rect  size {};
	SkInvSlots::SlotRect at {};
	// only the Chronicle tab is open (Stash Anywhere): no deposit there, so no button
	const int slot = StashSlots && SettingOff() == nullptr && !StashChronicleOnly() ? Slots.load()->slotIn(ButtonId, SkInvSlots::Stash) : 0;
	if (slot < 1 || Widgets->getWidgetRect(Ctx, panel.h, &size) != WResult::Success || !Slots.load()->slotRectIn(SkInvSlots::Stash, slot, size.width, size.height, &at)) {
		(void)SkSlotButton::Park(Widgets, Ctx, root.h, std::initializer_list<const char*> {StashPlain, StashFramed});
		return;
	}
	(void)Widgets->setWidgetEventMessage(Ctx, plain.h, D2RL::Widgets::EventKind::Click, Target, ReadyName);
	const D2RL::Widgets::Rect rect {at.x, at.y, at.width, at.height};
	const bool small = has && Slots.load()->framed(SkInvSlots::Stash);
	(void)Widgets->setWidgetRect(Ctx, root.h, &rect);
	Show(plain.h, !small);
	if (has) {
		(void)Widgets->setWidgetEventMessage(Ctx, framed.h, D2RL::Widgets::EventKind::Click, Target, ReadyName);
		Show(framed.h, small);
	}
	(void)Widgets->setWidgetVisible(Ctx, root.h, true);
}

void __cdecl ApplyOnUi(const D2RL::PluginContext*, void*) noexcept {
	Queued.store(false);
	try {
		FindSlots();
		if (!Works.load()) return;
		// only the Chronicle tab is open: no button on the stash (ApplyStash), so no empty frame there. It has one place only, so no frame in the inventory is meant
		if (StashSlots) Slots.load()->setShown(ButtonId, SettingOff() == nullptr && !(StashChronicleOnly() && Slots.load()->slotIn(ButtonId, SkInvSlots::Stash) > 0));
		Apply();
		ApplyStash();
	} catch (...) {
		Ctx->LogInfo("Deposit button: could not be placed.");
	}
	if (Repeats.load() > 0) {
		Repeats.fetch_sub(1);
		Queue();
	}
}

void Queue() noexcept {
	if (Threads == nullptr || Queued.exchange(true)) return;
	if (Threads->runOnUiThread(Ctx, ApplyOnUi, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

void __cdecl OnUiState(const D2RL::PluginContext*, const D2RL::Panels::UiStateEvent* event, void*) noexcept {
	if (event == nullptr || event->state == nullptr) return;
	Clicks.See((event->state->openStockPanels & Bit(D2RL::Panels::StockPanel::Stash)) != 0, NowMs());
	if ((event->state->openStockPanels & Windows) == 0) return;
	Repeats.store(3);
	Queue();
}

// About ten times a second, any thread. A window that is open follows the settings, and a change between mouse and controller: the game builds the
// windows anew then, a moment later, so the button is placed again for a second. The other buttons in the slots look once when the slots changed and
// twice in that second (twice: a button that was not there in between tells the slots with the second look that it is back).
void __cdecl OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	static std::uint64_t last       = 0;
	static std::uint32_t generation = 0;
	static int           pad        = -1;
	const std::uint64_t  time       = NowMs();
	if (time - last < 100) return;
	last = time;
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success) return;
	Clicks.See((state.openStockPanels & Bit(D2RL::Panels::StockPanel::Stash)) != 0, time);
	const SkInvSlots::Table* const slots   = Slots.load();
	const std::uint32_t            now     = slots != nullptr ? slots->generation() : 0;
	const int                      padNow  = (state.flags & D2RL::Panels::UiControllerInput) != 0 ? 1 : 0;
	const bool                     changed = now != generation;
	if (padNow != pad && pad >= 0) Settle.store(10);
	generation = now;
	pad        = padNow;
	const bool settling = Settle.load() > 0;
	if (settling) Settle.fetch_sub(1);
	if ((state.openStockPanels & Windows) == 0) return;   // a window that opens places its buttons anyway
	if ((changed || settling) && Works.load()) Queue();
	if (!changed && !(settling && Settle.load() % 5 == 0)) return;
	IdentifyButtonRefresh();
	StashButtonRefresh();
	SkLock::ButtonRefresh();
	Armory::ButtonRefresh();
}

auto __cdecl OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr
		|| std::strcmp(event->target, Target) != 0) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	if ((std::strcmp(event->command, ReadyName) == 0 && StashTakesClicks()) || ((std::strcmp(event->command, PadIdle) == 0 || std::strcmp(event->command, PadReady) == 0) && SettingOff() == nullptr && StashTakesAll())) (void)DepositRequest("button");
	else if (std::strcmp(event->command, PadIdle) == 0 && SettingOff() == nullptr) StashSay("Open your stash first.");   // a controller: A on the muted button
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	if (!DepositReady()) return "Deposit is off";
	if (Widgets == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceRegisterUiStateListenerFieldEnd)
		|| context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)) {
		return "this D2RLoader lacks a service it needs";
	}
	D2RL::Panels::ChildLayoutRegistration child {};
	child.structSize = D2RL::Panels::ChildLayoutRegistrationSize;
	child.flags      = D2RL::Panels::ChildLayoutFlags::KeyboardMouseOnly;
	child.stockPanel = D2RL::Panels::StockPanel::PlayerInventory;
	child.localId    = LocalId;
	D2RL::Panels::ChildLayoutHandle childHandle = D2RL::Panels::InvalidChildLayoutHandle;
	if (Panels->registerChildLayout(context, &child, &childHandle) != D2RL::Panels::Result::Success) return "the loader did not take its layout";
	child.stockPanel = D2RL::Panels::StockPanel::Stash;
	child.localId    = StashId;
	if (Panels->registerChildLayout(context, &child, &childHandle) != D2RL::Panels::Result::Success) context->LogInfo("Deposit button: the loader did not take the one for the stash.");
	child.stockPanel = D2RL::Panels::StockPanel::PlayerInventory;
	child.flags   = D2RL::Panels::ChildLayoutFlags::ControllerOnly;
	child.localId = PadId;
	if (Panels->registerChildLayout(context, &child, &childHandle) != D2RL::Panels::Result::Success) context->LogInfo("Deposit button: the loader did not take the one for a controller.");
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

auto StashTakesClicks() noexcept -> bool { return !ClicksFed.load() || Clicks.Takes(NowMs()); }   // nobody tells when the stash opens: every click counts, as without this

void ButtonRefresh() noexcept {
	if (Works.load()) Queue();   // an open inventory shows the change at once
}

void ButtonUnload() noexcept {
	if (FrameCb != D2RL::Overlay::InvalidCallbackHandle) (void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
	FrameCb = D2RL::Overlay::InvalidCallbackHandle;
}

auto ButtonStatus() -> std::string {
	if (const char* off = SettingOff(); off != nullptr) return std::string("Deposit button: off - ") + off;
	std::lock_guard<std::mutex> guard(StateLock);
	return OffReason.empty() ? "Deposit button: on" : "Deposit button: off - " + OffReason;
}

void ButtonInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
	if (D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd) && context->QueryService(&Overlay) == D2RL::ServiceQueryResult::Success && D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		const D2RL::Overlay::CallbackRegistration frame {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, 0, OnFrame, nullptr};
		if (Overlay->registerFrameCallback(context, &frame, &FrameCb) != D2RL::Overlay::Result::Success) FrameCb = D2RL::Overlay::InvalidCallbackHandle;
		else ClicksFed.store(true);
	}
	if (const char* why = WhyNot(context); why != nullptr) OffReason = why;
	else {
		Works.store(true);
		ClicksFed.store(true);
	}
	// once the game's UI runs every plugin is loaded: join the UI Bundle's slots, so the button is in its menu from the start
	Queue();
}
