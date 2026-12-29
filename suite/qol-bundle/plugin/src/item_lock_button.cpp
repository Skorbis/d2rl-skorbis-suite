// Skorbis QoL Bundle - the button of Lock (item_lock.cpp) in the player inventory or on the stash.
//
// One child layout for each of the two windows (D2RMM data mod): a 98 x 98 root skorbis-qol-bundle/LockButton or .../LockStash with one button for each
// mode, and each of them again a little smaller for the frames of the UI Bundle. One of the eight is shown. The tooltip belongs to the picture.
// Place: with the Skorbis UI Bundle the slot picked in Options > Extensions > Inventory Buttons or Stash Buttons (inventory_slots_api.h), at first slot 3
// of the inventory; without it slot 4 of the inventory: Deposit, Identify All and Stash Anywhere have the other three there.
// Not in the windows for a controller: there the two keys (Options > Controls > Skorbis) do it. SDK only.

#include "item_lock.h"
#include "first_places.h"
#include "inventory_slots_api.h"
#include "slot_button.h"

#include <atomic>
#include <cstring>
#include <mutex>

namespace {

using Handle  = D2RL::Widgets::WidgetHandle;
using WResult = D2RL::Widgets::Result;

constexpr int Modes = 4;   // SkLock::Mode is the index
struct Window { std::uint32_t slots; const char* panels[2]; D2RL::Panels::StockPanel stock; const char* localId; const char* root; const char* plain[Modes]; const char* framed[Modes]; };
constexpr Window Windows[] = {
	{SkInvSlots::Inventory, {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"}, D2RL::Panels::StockPanel::PlayerInventory, "LockButton", "skorbis-qol-bundle/LockButton",
		{"LockInvOpen", "LockInvGear", "LockInvCharms", "LockInvAll"}, {"LockInvOpenFramed", "LockInvGearFramed", "LockInvCharmsFramed", "LockInvAllFramed"}},
	{SkInvSlots::Stash, {"BankExpansionLayout", nullptr}, D2RL::Panels::StockPanel::Stash, "LockStash", "skorbis-qol-bundle/LockStash",
		{"LockStashOpen", "LockStashGear", "LockStashCharms", "LockStashAll"}, {"LockStashOpenFramed", "LockStashGearFramed", "LockStashCharmsFramed", "LockStashAllFramed"}},
};
constexpr const char*  Target     = "SkorbisQolLock";
constexpr const char*  Command    = "Next";
constexpr const char*  ButtonId   = "qol.lock";
constexpr const char*  ButtonNames[2] = {"Lock (off)", "Lock"};   // in the lists of the slots: it keeps its slot while it is off
constexpr std::int32_t TallHeight = 1713;   // the 10x6 inventory of the UI Bundle

const D2RL::PluginContext*              Ctx    = nullptr;
const D2RL::SharedEventService*         Events = nullptr;
const D2RL::PluginCommunicationService* Comm   = nullptr;
const SkInvSlots::Table*                Slots  = nullptr;   // UI thread. nullptr = no UI Bundle
bool                                    StashSlots = false; // the UI Bundle has slots on the stash too (version 2 of the service)

std::atomic_bool Ready {false}, Queued {false};
std::atomic_bool Missing {false};   // the open inventory has no button of ours in it: then no empty frame either
std::atomic_int  Repeats {0};   // a panel that just opened may still be building its widgets

std::mutex  StateLock;
std::string Off = "not started";   // empty = on

void SetOff(const std::string& why) {
	const std::lock_guard<std::mutex> guard(StateLock);
	Off = why;
}

auto Wanted() -> bool { return SkLock::On() && CfgBool(SkLock::Sect, "button", true); }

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
	Slots      = static_cast<const SkInvSlots::Table*>(got.table);
	StashSlots = got.serviceVersion >= 2 && got.tableSize >= sizeof(SkInvSlots::Table);
}

void Name() {   // UI thread; the same button again = only its name changes
	static int said = -1;
	const int  now  = Wanted() ? 1 : 0;
	if (Slots == nullptr || said == now) return;
	if (StashSlots) (void)SkFirst::Register(Slots, ButtonId, ButtonNames[now]);
	else (void)Slots->registerButton(ButtonId, ButtonNames[now]);
	said = now;
}

// where it stands in this window now, false = not here
auto RectFor(const Window& window, const D2RL::Widgets::Rect& panel, D2RL::Widgets::Rect& rect) -> bool {
	const bool inventory = window.slots == SkInvSlots::Inventory, tall = panel.height >= TallHeight - 2;
	if (Slots == nullptr) {
		rect = {942, tall ? 1526 : 1320, 98, 98};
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
	Widget panel, root;
	D2RL::Widgets::State state {};
	if (name == nullptr || Widgets->findPanel(Ctx, name, &panel.h) != WResult::Success || Widgets->getWidgetState(Ctx, panel.h, &state) != WResult::Success || !state.visible) return;
	Widget plain[Modes], framed[Modes];
	bool   complete = root.Find(panel.h, window.root);
	for (int i = 0; complete && i < Modes; ++i) complete = plain[i].Find(root.h, window.plain[i]);
	if (!complete) {
		if (Repeats.load() != 0 || window.slots != SkInvSlots::Inventory) return;
		Missing.store(true);
		SetOff("not in this window (a controller, or the D2RMM data mod \"Skorbis QoL Bundle\" is older or lacks the pictures). The keys work");
		return;
	}
	Missing.store(false);
	D2RL::Widgets::Rect size {}, rect {};
	const bool here = Wanted() && Widgets->getWidgetRect(Ctx, panel.h, &size) == WResult::Success && RectFor(window, size, rect);
	const int  look = static_cast<int>(SkLock::Now());
	if (here) (void)Widgets->setWidgetRect(Ctx, root.h, &rect);
	const bool small = here && StashSlots && Slots->framed(window.slots);
	for (int i = 0; i < Modes; ++i) {
		const bool has = framed[i].Find(root.h, window.framed[i]), now = here && i == look;
		// the layout parser drops click targets it does not know, so the click is bound here
		if (now) (void)Widgets->setWidgetEventMessage(Ctx, small && has ? framed[i].h : plain[i].h, D2RL::Widgets::EventKind::Click, Target, Command);
		Show(plain[i].h, now && !(small && has));
		if (has) Show(framed[i].h, now && small);
	}
	if (here) (void)Widgets->setWidgetVisible(Ctx, root.h, true);
	else (void)SkSlotButton::Park(Widgets, Ctx, root.h, std::initializer_list<const char*> {});   // its buttons are off already
	const bool somewhere = here || Slots == nullptr || Slots->slotOf(ButtonId) > 0 || (StashSlots && Slots->slotIn(ButtonId, SkInvSlots::Stash) > 0);
	SetOff(somewhere ? "" : "it is in no slot, or the page of its slot is off (Options > Extensions > Inventory Buttons, Stash Buttons)");
}

void Queue() noexcept;

void __cdecl ApplyOnUi(const D2RL::PluginContext*, void*) noexcept {
	Queued.store(false);
	try {
		JoinSlots();
		Name();
		for (const auto& window : Windows) for (const char* name : window.panels) Place(window, name);
		if (StashSlots) Slots->setShown(ButtonId, Wanted() && !Missing.load());
	} catch (...) {
		Ctx->LogInfo("Lock button: could not be placed.");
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

// a window opens: also the moment another character shows his own mode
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
	if (std::strcmp(event->command, Command) == 0 && Wanted() && !early) {
		if (SkLock::ShiftHeld()) (void)SkLock::SetMode(SkLock::Open, "button");
		else (void)SkLock::NextMode("button");
	}
	return D2RL::SharedEvents::UiMessageAction::Consume;
}

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	if (Widgets == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceRegisterUiStateListenerFieldEnd)
		|| context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)) {
		return "this D2RLoader lacks a service it needs. The keys work";
	}
	for (const auto& window : Windows) {
		D2RL::Panels::ChildLayoutRegistration child {};
		child.structSize = D2RL::Panels::ChildLayoutRegistrationSize;
		child.flags      = D2RL::Panels::ChildLayoutFlags::KeyboardMouseOnly;
		child.stockPanel = window.stock;
		child.localId    = window.localId;
		D2RL::Panels::ChildLayoutHandle handle = D2RL::Panels::InvalidChildLayoutHandle;
		if (Panels->registerChildLayout(context, &child, &handle) == D2RL::Panels::Result::Success) continue;
		if (window.slots == SkInvSlots::Inventory) return "the loader did not take its layout. The keys work";
		context->LogInfo("Lock button: the loader did not take the one for the stash.");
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
		return "the loader did not take its listeners. The keys work";
	}
	return nullptr;
}

}  // namespace

void SkLock::ButtonInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	try {
		if (const char* why = WhyNot(context); why != nullptr) {
			SetOff(why);
			return;
		}
		SetOff("");
	} catch (...) {
		return;
	}
	if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
	Ready.store(true);
}

void SkLock::ButtonRefresh() noexcept {
	if (Ready.load()) Queue();   // an open window shows the change at once. The first look joins the slots of the UI Bundle
}

auto SkLock::ButtonStatus() -> std::string {
	if (Ready.load() && !Wanted()) return "off - switched off in the settings";
	const std::lock_guard<std::mutex> guard(StateLock);
	return Off.empty() ? "on" : "off - " + Off;
}

auto SkLock::ButtonPoint(float& x, float& y) noexcept -> bool {
	if (!Ready.load() || !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceGetWidgetScreenRectFieldEnd)) return false;
	for (const auto& window : Windows) for (const char* name : window.panels) {
		Widget panel, root;
		D2RL::Widgets::State state {};
		D2RL::Widgets::ScreenRect rect {};
		if (name == nullptr || Widgets->findPanel(Ctx, name, &panel.h) != WResult::Success || Widgets->getWidgetState(Ctx, panel.h, &state) != WResult::Success || !state.visible
			|| !root.Find(panel.h, window.root) || Widgets->getWidgetState(Ctx, root.h, &state) != WResult::Success || !state.visible
			|| Widgets->getWidgetScreenRect(Ctx, root.h, &rect) != WResult::Success || rect.width <= 0) continue;
		x = rect.x + rect.width / 2;
		y = rect.y + rect.height / 2;
		return true;
	}
	return false;
}
