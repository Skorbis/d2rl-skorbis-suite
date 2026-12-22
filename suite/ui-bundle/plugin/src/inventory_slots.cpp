// Skorbis UI Bundle - module "Inventory Buttons" ([inventory_slots]).
//
// 4 general button slots under the character inventory grid (98 x 98 at y 1526, x 126 / 256 / 812 / 942 in inventory art
// space; the gold box x 390..772 between them stays free). Options > Extensions: Slot 1..4 = None / any registered button
// feature; a button picked for a second slot moves there (the old slot becomes None - SkModel::Item::unique). Empty slot =
// nothing drawn. Decided with Skorbis 2026-12-09.
//
// The registry is shared: the UI bundle publishes the PluginCommunication service "inventory-slots" (inventory_slots_api.h);
// other plugins register their button there and place their OWN child layout with setWidgetRect. The UI
// bundle's own button goes through the same registry and is placed here:
// "ui.charm" = Charm Inventory (default slot 4, shown while our Charm Inventory module is on) - SkCharmBtn, click = our window.
// SDK only: PanelService child layout, WidgetService find / setWidgetRect / setWidgetVisible, PluginCommunicationService.
// Console "skslots": assignments, registered buttons, inventory panel + placed rects.

#include "bundle.h"
#include "inventory_slots_api.h"
#include "settings_model.h"

#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/plugin_communication.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace {

const char* const Sect = "inventory_slots";
constexpr const char* NoneValue = "none";
constexpr const char* SlotKeys[SkInvSlots::SlotCount] = {"slot1", "slot2", "slot3", "slot4"};
constexpr const char* SlotDefaults[SkInvSlots::SlotCount] = {"none", "none", "none", "ui.charm"};   // Charm Inventory button in slot 4
constexpr const char* SlotLabels[SkInvSlots::SlotCount] = {"Slot 1 (left, outer)", "Slot 2 (left, inner)", "Slot 3 (right, inner)", "Slot 4 (right, outer)"};
constexpr std::int32_t SlotX[SkInvSlots::SlotCount] = {126, 256, 812, 942};
constexpr std::int32_t SlotY = 1526, SlotSize = 98, TallH = 1713, TallDy = 206;
constexpr const char* MsgTarget = "SkorbisInvSlots";

using Clock = std::chrono::steady_clock;
using WH = D2RL::Widgets::WidgetHandle;
constexpr WH None = D2RL::Widgets::InvalidHandle;
const D2RL::PluginContext*               Ctx     = nullptr;
const D2RL::OverlayService*              Overlay = nullptr;
const D2RL::PanelService*                PanelSvc = nullptr;
const D2RL::PluginCommunicationService*  Comm    = nullptr;
D2RL::Overlay::CallbackHandle            FrameCb = D2RL::Overlay::InvalidCallbackHandle;

// ---- registry -----------------------------------------------------------------------------------------------------
struct Entry { std::string id, name; };
std::mutex          RegLock;
std::deque<Entry>   Registry;               // deque: the option texts keep their address
std::atomic<int>    RegCount {0};
std::atomic<std::uint32_t> RegGen {0};

auto ValidId(const char* id) -> bool {
	if (id == nullptr) return false;
	const std::size_t n = std::strlen(id);
	if (n == 0 || n > 63) return false;
	for (std::size_t i = 0; i < n; ++i) {
		const char c = id[i];
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) return false;
	}
	return true;
}

auto __cdecl RegisterButton(const char* id, const char* name) noexcept -> bool {
	if (!ValidId(id) || name == nullptr || name[0] == '\0' || std::strcmp(id, NoneValue) == 0) return false;
	std::lock_guard<std::mutex> g(RegLock);
	for (auto& e : Registry) if (e.id == id) { e.name = name; return true; }
	if (Registry.size() >= 16) return false;
	Registry.push_back({id, name});
	RegCount.store(static_cast<int>(Registry.size()));
	RegGen.fetch_add(1);
	return true;
}

// the default of a slot: slot 1 shows the first button another plugin registered, so it is there without a visit to the settings
auto SlotDefault(int s) noexcept -> const char* {
	if (s != 0) return SlotDefaults[s];
	std::lock_guard<std::mutex> g(RegLock);
	for (const auto& e : Registry) if (e.id.rfind("ui.", 0) != 0) return e.id.c_str();
	return SlotDefaults[s];
}

// slot of an id from the toml (lowest slot wins when a hand-edited toml names it twice); 0 = none / module or bundle off
auto __cdecl SlotOf(const char* id) noexcept -> int {
	if (id == nullptr || !SkorbisBundleOn() || !SkorbisCfgBool(Sect, "enabled", true)) return 0;
	for (int s = 0; s < SkInvSlots::SlotCount; ++s)
		if (SkorbisCfg(Sect, SlotKeys[s], SlotDefault(s)) == id) return s + 1;
	return 0;
}

auto __cdecl SlotRectFn(int slot, bool tall, SkInvSlots::SlotRect* rect) noexcept -> bool {
	if (rect == nullptr || slot < 1 || slot > SkInvSlots::SlotCount) return false;
	*rect = {SlotX[slot - 1], SlotY - (tall ? 0 : TallDy), SlotSize, SlotSize};
	return true;
}

auto __cdecl Generation() noexcept -> std::uint32_t {
	return SkorbisCfgGeneration() * 1024u + RegGen.load();
}

const SkInvSlots::Table Api {sizeof(SkInvSlots::Table), RegisterButton, SlotOf, SlotRectFn, Generation};
bool Published = false;

// ---- our own buttons (child layouts of the stock player inventory, written by the data mod) ---------------------------
struct Own { const char* id; const char* name; const char* localId; const char* root; const char* button; const char* command; };
constexpr Own OwnButtons[] = {
	{"ui.charm", "Charm Inventory", "SkCharmBtn", "skorbis-ui-bundle/SkCharmBtn", "SkCharmBtnBtn", "Charm"},   // opens our window (charm_inventory.cpp)
};
constexpr int OwnCount = static_cast<int>(sizeof(OwnButtons) / sizeof(OwnButtons[0]));
std::array<bool, OwnCount> ChildOk {};

constexpr const char* InvPanels[2] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};
std::array<WH, 2> InvH {None, None};
std::array<std::array<WH, OwnCount>, 2> RootH {};
std::array<int, 2> PlacedGen {-1, -1};      // generation placed into that panel (-1 = not since it opened)
std::atomic<bool> PollQueued {false};
Clock::time_point LastPoll {};
std::mutex LogLock;
std::string LastPlaced = "nothing placed yet";

void Drop(WH& h) {
	if (h != None) (void)widgets->releaseHandle(Ctx, h);
	h = None;
}

auto Visible(const D2RL::PluginContext* c, WH& h) -> bool {
	D2RL::Widgets::State st {};
	const auto r = widgets->getWidgetState(c, h, &st);
	if (r == D2RL::Widgets::Result::StaleHandle) { Drop(h); return false; }
	return r == D2RL::Widgets::Result::Success && st.visible;
}

// place our own roots into the open inventory panel p
void Place(const D2RL::PluginContext* c, int p) {
	D2RL::Widgets::Rect pr {};
	const bool tall = widgets->getWidgetRect(c, InvH[static_cast<std::size_t>(p)], &pr) == D2RL::Widgets::Result::Success && pr.height >= TallH - 2;
	std::string log = std::string(InvPanels[p]) + (tall ? " (tall 1713)" : " (vanilla height)") + ":";
	bool allFound = true;
	for (int i = 0; i < OwnCount; ++i) {
		WH& h = RootH[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)];
		if (h == None && widgets->findWidget(c, InvH[static_cast<std::size_t>(p)], OwnButtons[i].root, &h) != D2RL::Widgets::Result::Success) h = None;
		if (h == None) { log += std::string(" ") + OwnButtons[i].id + " not found;"; allFound = false; continue; }
		// the click: bound through the SDK (a layout onClickMessage with our own target never reaches the listener)
		WH btn = None;
		if (widgets->findWidget(c, h, OwnButtons[i].button, &btn) == D2RL::Widgets::Result::Success) {
			(void)widgets->setWidgetEventMessage(c, btn, D2RL::Widgets::EventKind::Click, MsgTarget, OwnButtons[i].command);
			Drop(btn);
		}
		// the charm button only while our Charm Inventory module is on
		const int slot = (std::strcmp(OwnButtons[i].id, "ui.charm") != 0 || CharmInventoryActive()) ? SlotOf(OwnButtons[i].id) : 0;
		SkInvSlots::SlotRect r {};
		if (slot > 0 && SlotRectFn(slot, tall, &r)) {
			const D2RL::Widgets::Rect wr {r.x, r.y, r.width, r.height};
			const auto a = widgets->setWidgetRect(c, h, &wr);
			const auto b = widgets->setWidgetVisible(c, h, true);
			if (a == D2RL::Widgets::Result::StaleHandle || b == D2RL::Widgets::Result::StaleHandle) { Drop(h); allFound = false; continue; }
			char t[160];
			std::snprintf(t, sizeof(t), " %s slot %d at %d,%d (rect %u / visible %u);", OwnButtons[i].id, slot, r.x, r.y, static_cast<unsigned>(a), static_cast<unsigned>(b));
			log += t;
		} else {
			if (widgets->setWidgetVisible(c, h, false) == D2RL::Widgets::Result::StaleHandle) { Drop(h); allFound = false; continue; }
			log += std::string(" ") + OwnButtons[i].id + " hidden;";
		}
	}
	// a root not found yet (the layout still loading) -> try again next poll
	PlacedGen[static_cast<std::size_t>(p)] = allFound ? static_cast<int>(Generation() & 0x7fffffff) : -1;
	std::lock_guard<std::mutex> g(LogLock);
	LastPlaced = log;
}

void __cdecl PollUi(const D2RL::PluginContext* c, void*) noexcept {
	PollQueued.store(false);
	for (int p = 0; p < 2; ++p) {
		WH& inv = InvH[static_cast<std::size_t>(p)];
		if (inv == None && widgets->findPanel(c, InvPanels[p], &inv) != D2RL::Widgets::Result::Success) inv = None;
		if (inv == None || !Visible(c, inv)) {
			if (inv == None) for (auto& h : RootH[static_cast<std::size_t>(p)]) Drop(h);
			PlacedGen[static_cast<std::size_t>(p)] = -1;   // placed again when it opens (the game may rebuild the panel)
			continue;
		}
		if (PlacedGen[static_cast<std::size_t>(p)] != static_cast<int>(Generation() & 0x7fffffff)) Place(c, p);
	}
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept {
	if (frame == nullptr) return;
	const auto now = Clock::now();
	if (now - LastPoll > std::chrono::milliseconds(50) && !PollQueued.exchange(true)) {
		LastPoll = now;
		if (threads->runOnUiThread(context, PollUi, nullptr) != D2RL::Threads::Result::Success) PollQueued.store(false);
	}
}

// ---- settings ---------------------------------------------------------------------------------------------------
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Opt> opts {{NoneValue, "None"}};
	{
		std::lock_guard<std::mutex> g(RegLock);
		for (const auto& e : Registry) opts.push_back({e.id.c_str(), e.name.c_str()});
	}
	std::vector<Item> v;
	for (int s = 0; s < SkInvSlots::SlotCount; ++s) {
		Item i = E(SlotLabels[s], Sect, SlotKeys[s], SlotDefault(s), opts);
		i.unique = NoneValue;
		v.push_back(i);
	}
	v.push_back(X("A button can only be in one slot:"));
	v.push_back(X("picking it in a second slot moves it there."));
	v.push_back(X("Empty slots show nothing. Slots 2 + 3 sit next to the gold box."));
	return v;
}

// ---- console ------------------------------------------------------------------------------------------------
void __cdecl LogNow(const D2RL::PluginContext* c, void*) noexcept {
	char line[512];
	std::string slots;
	for (int s = 0; s < SkInvSlots::SlotCount; ++s) slots += std::string(s ? ", " : "") + std::to_string(s + 1) + "=" + SkorbisCfg(Sect, SlotKeys[s], SlotDefault(s));
	std::string reg;
	{
		std::lock_guard<std::mutex> g(RegLock);
		for (const auto& e : Registry) reg += (reg.empty() ? "" : ", ") + e.id + " \"" + e.name + "\"";
	}
	std::string placed;
	{
		std::lock_guard<std::mutex> g(LogLock);
		placed = LastPlaced;
	}
	std::snprintf(line, sizeof(line), "Inventory Buttons %s (service %s): %s | buttons: %s",
		SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn() ? "on" : "off", Published ? "published" : "NOT published", slots.c_str(), reg.c_str());
	c->WriteConsoleMessage(line);
	c->LogInfo(line);
	std::snprintf(line, sizeof(line), "  child layouts: %s | last placed: %s", ChildOk[0] ? "registered" : "NOT registered", placed.c_str());
	c->WriteConsoleMessage(line);
	c->LogInfo(line);
}

auto SkslotsCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	SkorbisCfgReload();
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

void __cdecl CharmClicked(const D2RL::PluginContext* c, void*) noexcept { CharmInventoryToggle(c); }

}  // namespace

auto InventorySlotsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	for (const auto& o : OwnButtons) (void)RegisterButton(o.id, o.name);
	SkModel::RegisterSection({
		.name = "Inventory Buttons",
		.desc = "4 button slots under the inventory grid",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.dataPanel = "PlayerInventoryExpansionLayout|PlayerInventoryOriginalLayout",
		.dataWidget = "skorbis-ui-bundle/SkCharmBtn",
	});
	// the shared registry for other plugins
	if (context->QueryService(&Comm) == D2RL::ServiceQueryResult::Success && D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) {
		D2RL::PluginCommunication::PublishServiceRequest rq {};
		rq.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
		rq.name           = SkInvSlots::ServiceName;
		rq.serviceVersion = SkInvSlots::Version;
		rq.tableSize      = sizeof(SkInvSlots::Table);
		rq.table          = &Api;
		Published = Comm->publishService(context, &rq) == D2RL::PluginCommunication::Result::Success;
	}
	if (!Published) context->LogInfo("Inventory Buttons: service inventory-slots NOT published (other plugins cannot use the slots).");
	// our own child layouts (load time only)
	if (context->QueryService(&PanelSvc) == D2RL::ServiceQueryResult::Success && D2RL::HasPanelServiceField(PanelSvc, D2RL::PanelServiceRegisterChildLayoutFieldEnd)) {
		for (int i = 0; i < OwnCount; ++i) {
			D2RL::Panels::ChildLayoutRegistration cr {};
			cr.structSize = D2RL::Panels::ChildLayoutRegistrationSize;
			cr.flags      = D2RL::Panels::ChildLayoutFlags::None;
			cr.stockPanel = D2RL::Panels::StockPanel::PlayerInventory;
			cr.localId    = OwnButtons[i].localId;
			D2RL::Panels::ChildLayoutHandle h = D2RL::Panels::InvalidChildLayoutHandle;
			const auto r = PanelSvc->registerChildLayout(context, &cr, &h);
			ChildOk[static_cast<std::size_t>(i)] = r == D2RL::Panels::Result::Success;
			if (!ChildOk[static_cast<std::size_t>(i)]) {
				char t[160];
				std::snprintf(t, sizeof(t), "Inventory Buttons: child layout %s refused (%u).", OwnButtons[i].localId, static_cast<unsigned>(r));
				context->LogInfo(t);
			}
		}
	}
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)
		|| !D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceReleaseHandleFieldEnd)) {
		context->LogInfo("Inventory Buttons: needs the overlay service + setWidgetRect / releaseHandle - own buttons off.");
		return Published;
	}
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, -5, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		context->LogInfo("Inventory Buttons: overlay callback refused - own buttons off.");
		return Published;
	}
	if (!context->RegisterConsoleCommand("skslots", SkslotsCommand, "Skorbis: Inventory Buttons state (re-reads the toml)."))
		context->LogInfo("Inventory Buttons: console command skslots could not be registered.");
	context->LogInfo("Inventory Buttons on (console skslots).");
	return true;
}

// UI messages of our buttons (any thread): true = ours, consumed
auto InventorySlotsOnUiMessage(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event) noexcept -> bool {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr) return false;
	if (std::strcmp(event->target, MsgTarget) != 0) return false;
	if (std::strcmp(event->command, OwnButtons[0].command) == 0) (void)threads->runOnUiThread(context, CharmClicked, nullptr);
	return true;
}

void InventorySlotsUnload() noexcept {
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
