// Skorbis Safeguards Bundle - the Vault button: opens the window "Vault".
//
// It stands in a button slot of the Skorbis UI Bundle, on the stash (slot 1 at first) or in the inventory: Options > Extensions > Stash Buttons and
// Inventory Buttons (inventory_slots_api.h, version 2). Without the UI Bundle there are no slots, so there is no button.
// Two child layouts written by the data mod: skorbis-safeguards-bundle/VaultStash and VaultInv, both hidden until they have a slot. Each has the
// button and a smaller one for the frames of the UI Bundle; without that one the normal one is shown. Placed again whenever one of the windows opens.
// Mouse and keyboard only: the windows for a controller have no slots. SDK only.

#include "first_places.h"
#include "inventory_slots_api.h"
#include "safeguards.h"
#include "screen_notice.h"
#include "slot_button.h"
#include "vault.h"
#include "vault_row.h"

#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/plugin_communication.h>

#include <atomic>
#include <cstring>
#include <string>

namespace {

using Handle  = D2RL::Widgets::WidgetHandle;
using WResult = D2RL::Widgets::Result;

constexpr const char* ButtonId = "safeguards.vault";
constexpr const char* Target   = "SkorbisVault";
constexpr const char* Command  = "Open";

struct Place {
	std::uint32_t           window;
	D2RL::Panels::StockPanel stock;
	const char*             localId;
	const char*             root;
	const char*             plain;
	const char*             framed;      // the smaller one
	const char*             panels[2];   // nullptr = only one
};
constexpr Place Places[] = {
	{SkInvSlots::Stash, D2RL::Panels::StockPanel::Stash, "VaultStash", "skorbis-safeguards-bundle/VaultStash", "VaultStashPlain", "VaultStashFramed", {"BankExpansionLayout", nullptr}},
	{SkInvSlots::Inventory, D2RL::Panels::StockPanel::PlayerInventory, "VaultInv", "skorbis-safeguards-bundle/VaultInv", "VaultInvPlain", "VaultInvFramed", {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"}},
};

const D2RL::PluginContext*              Ctx   = nullptr;
const D2RL::PluginCommunicationService* Comm  = nullptr;
std::atomic<const SkInvSlots::Table*>   Slots {nullptr};
std::atomic<const char*>                Off {"the game has not started yet"};   // nullptr = the button is in the list of the slots
std::atomic_bool                        Queued {false}, NoLayout {false};
std::atomic_int                         Repeats {0};   // a window that just opened may still be building its widgets
std::atomic_int                         Settle {0};    // the same after a change between mouse and controller
const D2RL::PanelService*               PanelSvc = nullptr;
constexpr std::uint64_t                 Windows = 1ULL << static_cast<std::uint32_t>(Places[0].stock) | 1ULL << static_cast<std::uint32_t>(Places[1].stock);

// A widget handle that gives itself back.
struct Widget {
	Handle h = D2RL::Widgets::InvalidHandle;
	Widget() = default;
	Widget(const Widget&) = delete;
	auto operator=(const Widget&) -> Widget& = delete;
	~Widget() { if (h != D2RL::Widgets::InvalidHandle) (void)widgets->releaseHandle(Ctx, h); }
};

// UI thread, every plugin is loaded by then
void FindSlots() {
	if (Slots.load() != nullptr || Comm == nullptr) return;
	D2RL::PluginCommunication::AcquireServiceRequest rq {};
	rq.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	rq.providerPluginId = SkInvSlots::ProviderId;
	rq.name             = SkInvSlots::ServiceName;
	rq.minimumVersion   = SkInvSlots::Version;
	rq.minimumTableSize = sizeof(SkInvSlots::Table);
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	const char* off = "it needs the Skorbis UI Bundle of Skorbis Suite 0.2.0 or newer, which has the button slots";
	if (Comm->acquireService(Ctx, &rq, &got) == D2RL::PluginCommunication::Result::Success && got.table != nullptr) {
		const auto* const table = static_cast<const SkInvSlots::Table*>(got.table);
		off = nullptr;
		if (!SkFirst::Register(table, ButtonId, "Vault")) off = "the Skorbis UI Bundle did not take it";
		Slots.store(table);
	}
	if (Off.exchange(off) != off) Vault::Log(VaultButtonStatus());
}

void Show(Handle widget, bool shown) {
	(void)widgets->setWidgetVisible(Ctx, widget, shown);
	(void)widgets->setWidgetEnabled(Ctx, widget, shown);
}

void Apply(const Place& place, const char* name) {
	Widget panel, root, plain, framed;
	if (widgets->findPanel(Ctx, name, &panel.h) != WResult::Success) return;
	D2RL::Widgets::State state {};
	if (widgets->getWidgetState(Ctx, panel.h, &state) != WResult::Success || !state.visible) return;
	if (widgets->findWidget(Ctx, panel.h, place.root, &root.h) != WResult::Success || widgets->findWidget(Ctx, root.h, place.plain, &plain.h) != WResult::Success) {
		D2RL::Panels::UiState ui {};   // a controller's window never has it
		ui.structSize = D2RL::Panels::UiStateSize;
		if (Repeats.load() == 0 && Settle.load() == 0 && PanelSvc->getUiState(Ctx, &ui) == D2RL::Panels::Result::Success
			&& (ui.flags & D2RL::Panels::UiControllerInput) == 0 && !NoLayout.exchange(true)) Vault::Log("button: its part of the data mod is missing. Is the D2RMM mod \"Skorbis Safeguards Bundle\" the same version?");
		return;
	}
	NoLayout.store(false);
	const auto* const    slots = Slots.load();
	const int            slot  = slots != nullptr && Vault::Works() ? slots->slotIn(ButtonId, place.window) : 0;
	D2RL::Widgets::Rect  size {};
	SkInvSlots::SlotRect at {};
	if (slot < 1 || widgets->getWidgetRect(Ctx, panel.h, &size) != WResult::Success || !slots->slotRectIn(place.window, slot, size.width, size.height, &at)) {
		(void)SkSlotButton::Park(widgets, Ctx, root.h, std::initializer_list<const char*> {place.plain, place.framed});
		return;
	}
	const D2RL::Widgets::Rect rect {at.x, at.y, at.width, at.height};
	const bool                has   = widgets->findWidget(Ctx, root.h, place.framed, &framed.h) == WResult::Success;
	const bool                small = has && slots->framed(place.window);
	(void)widgets->setWidgetRect(Ctx, root.h, &rect);
	// the layout parser drops click targets it does not know, so the click is bound here
	(void)widgets->setWidgetEventMessage(Ctx, plain.h, D2RL::Widgets::EventKind::Click, Target, Command);
	Show(plain.h, !small);
	if (has) {
		(void)widgets->setWidgetEventMessage(Ctx, framed.h, D2RL::Widgets::EventKind::Click, Target, Command);
		Show(framed.h, small);
	}
	(void)widgets->setWidgetVisible(Ctx, root.h, true);
}

void Queue() noexcept;

void __cdecl ApplyOnUi(const D2RL::PluginContext*, void*) noexcept {
	Queued.store(false);
	try {
		FindSlots();
		if (const auto* const slots = Slots.load(); slots != nullptr) slots->setShown(ButtonId, Vault::Works());
		for (const auto& place : Places) for (const char* name : place.panels) if (name != nullptr) Apply(place, name);
	} catch (...) {
	}
	if (Repeats.load() > 0) {
		Repeats.fetch_sub(1);
		Queue();
	}
}

void Queue() noexcept {
	if (Queued.exchange(true)) return;
	if (threads->runOnUiThread(Ctx, ApplyOnUi, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

void __cdecl OnUiState(const D2RL::PluginContext*, const D2RL::Panels::UiStateEvent* event, void*) noexcept {
	if (event == nullptr || event->state == nullptr) return;
	if ((event->state->openStockPanels & Windows) == 0) return;
	Repeats.store(3);
	Queue();
}

// ---- an item in the hand: the stash can not close for the window then. The answer stands at the button, the stash lies over the chat. ---------

// UI thread: the root of the button in the first of the windows that is open and shows it
auto PlaceNow(D2RL::Widgets::ScreenRect& rect) noexcept -> bool {
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetWidgetScreenRectFieldEnd)) return false;
	for (const auto& place : Places) for (const char* name : place.panels) {
		Widget panel, root;
		D2RL::Widgets::State state {};
		if (name != nullptr && widgets->findPanel(Ctx, name, &panel.h) == WResult::Success && widgets->getWidgetState(Ctx, panel.h, &state) == WResult::Success && state.visible
			&& widgets->findWidget(Ctx, panel.h, place.root, &root.h) == WResult::Success && widgets->getWidgetState(Ctx, root.h, &state) == WResult::Success && state.visible
			&& widgets->getWidgetScreenRect(Ctx, root.h, &rect) == WResult::Success && rect.width > 0) return true;
	}
	return false;
}

auto GameNow(std::uint64_t& number) noexcept -> bool {
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	if (Vault::Sv.units == nullptr || Vault::Sv.units->getSessionInfo(Ctx, &session) != D2RL::Units::Result::Success || session.generation == 0) return false;
	number = session.generation;
	return true;
}

auto HandFull() noexcept -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle   item   = D2RL::InvalidItemHandle;
	return Vault::Sv.inventory != nullptr && Vault::Sv.inventory->getLocalPlayer(Ctx, &player) == D2RL::Inventory::Result::Success
		&& Vault::Sv.inventory->getCursorItem(Ctx, player, &item) == D2RL::Inventory::Result::Success;
}

void __cdecl Pressed(const D2RL::PluginContext*, void*) noexcept {
	D2RL::Panels::UiState ui {};
	ui.structSize = D2RL::Panels::UiStateSize;
	const bool stash = PanelSvc->getUiState(Ctx, &ui) == D2RL::Panels::Result::Success && (ui.openStockPanels & (1ULL << static_cast<std::uint32_t>(Places[0].stock))) != 0;
	if (stash && HandFull()) {
		static constexpr const char* Text = "Put the item in your hand down first.";
		if (SkNotice::Show(Text)) {
			Vault::Log(std::string("button: ") + Text);
			return;
		}
	}
	VaultWindowFromButton();   // looks for itself; its answers are chat lines
}

}  // namespace

// About ten times a second, any thread. A window that is open follows the settings, and a change between mouse and controller: the game builds the
// windows anew then, a moment later, so the button is placed again for a second.
void VaultButtonWatch() noexcept {
	static std::uint32_t generation = 0;
	static int           pad        = -1;
	const auto* const    slots      = Slots.load();
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (slots == nullptr || PanelSvc->getUiState(Ctx, &state) != D2RL::Panels::Result::Success) return;
	const std::uint32_t now     = slots->generation();
	const int           padNow  = (state.flags & D2RL::Panels::UiControllerInput) != 0 ? 1 : 0;
	const bool          changed = now != generation;
	if (padNow != pad && pad >= 0) Settle.store(10);
	generation = now;
	pad        = padNow;
	const bool settling = Settle.load() > 0;
	if (settling) Settle.fetch_sub(1);
	if ((changed || settling) && (state.openStockPanels & Windows) != 0) Queue();
}

auto VaultButtonStatus() -> std::string {
	if (const char* off = Off.load(); off != nullptr) return std::string("Vault button: none - ") + off + ".";
	const auto* const slots = Slots.load();
	for (const auto& place : Places) {
		const int slot = slots->slotIn(ButtonId, place.window);
		if (slot > 0) return std::string("Vault button: ") + (place.window == SkInvSlots::Stash ? "on the stash" : "in the inventory") + ", slot " + std::to_string(slot) + (NoLayout.load() ? ", but its part of the data mod is missing." : ".");
	}
	return "Vault button: it is in no slot, or the page of its slot is off (Options > Extensions > Stash Buttons, Inventory Buttons).";
}

auto VaultButtonOnUiMessage(const D2RL::SharedEvents::UiMessageEvent* event) noexcept -> bool {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr
		|| std::strcmp(event->target, Target) != 0) return false;
	if (std::strncmp(event->command, "SkvRow", 6) == 0) {   // later: the window closes, and this is still the click on its button
		const char* part = event->command[6] == 'A' ? "SkvRowA" : event->command[6] == 'C' ? "SkvRowC" : "SkvRowV";
		(void)threads->runOnUiThread(Ctx, [](const D2RL::PluginContext*, void* which) noexcept { VaultWindowRow(static_cast<const char*>(which)); }, const_cast<char*>(part));
	}
	if (std::strcmp(event->command, Command) == 0 && threads->runOnUiThread(Ctx, Pressed, nullptr) != D2RL::Threads::Result::Success) VaultWindowFromButton();
	return true;
}

auto VaultButtonPlaces() noexcept -> SkWindowRow::Places {
	const auto* const slots = Slots.load();
	const auto        slot  = [&](const char* id) { return slots != nullptr ? slots->slotIn(id, SkInvSlots::Stash) : 0; };
	return SkWindowRow::PlacesFor(slot(SkWindowRow::VaultButton), slot(SkWindowRow::ArmoryButton));
}

void VaultButtonUnload() noexcept { SkNotice::Unload(); }

void VaultButtonInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	const D2RL::PanelService*& panels = PanelSvc;
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceReleaseHandleFieldEnd) || context->QueryService(&panels) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasPanelServiceField(panels, D2RL::PanelServiceRegisterUiStateListenerFieldEnd)
		|| context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) {
		Off.store("this D2RLoader lacks a service it needs");
		return;
	}
	for (const auto& place : Places) {
		D2RL::Panels::ChildLayoutRegistration child {};
		child.structSize = D2RL::Panels::ChildLayoutRegistrationSize;
		child.flags      = D2RL::Panels::ChildLayoutFlags::KeyboardMouseOnly;
		child.stockPanel = place.stock;
		child.localId    = place.localId;
		D2RL::Panels::ChildLayoutHandle handle = D2RL::Panels::InvalidChildLayoutHandle;
		if (const auto r = panels->registerChildLayout(context, &child, &handle); r != D2RL::Panels::Result::Success)
			context->LogInfo(("Vault button: the loader did not take the layout " + std::string(place.localId) + ", result " + std::to_string(static_cast<unsigned>(r)) + ".").c_str());
	}
	D2RL::Panels::UiStateListener states {};
	states.structSize = D2RL::Panels::UiStateListenerSize;
	states.callback   = OnUiState;
	D2RL::Panels::UiStateListenerHandle handle = 0;
	if (panels->registerUiStateListener(context, &states, &handle) != D2RL::Panels::Result::Success) {
		Off.store("the loader did not take its listener");
		return;
	}
	SkNotice::Host host;
	host.context = context;
	host.panels  = PanelSvc;
	host.threads = threads;
	host.game    = GameNow;
	host.place   = PlaceNow;
	if (!SkNotice::Init(host)) context->LogInfo("Vault button: the loader took no overlay listener, its answers are only in the chat.");
	Queue();   // once the game's UI runs: into the UI Bundle's list, so the button is in the settings from the start
}
