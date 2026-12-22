// Skorbis UI Bundle - module "Item Quantity" ([item_quantity] enabled).
//
// A small white number bottom-right on keys, quivers, tomes and throwing weapons in the inventory, the stash (personal +
// the shown shared page), the stash's Horadric Cube grid and the cube window; with equipped = true also on the two hand slots.
// The data mod (option "Item quantity numbers") adds a pool of text boxes to each grid widget (SkQtyI## inventory 24,
// SkQtyS## stash 40, SkQtyC## stash cube 16, SkQtyX## cube window 16) and SkQtyE00-01 beside the inventory's hand slots;
// the plugin fills and places them. The game draws
// them (game font, under tooltips and window art).
// SDK only (no hooks): UI thread every 150 ms - open windows (findPanel + visible), items (forEachInventoryItem), item sizes
// from the Items table (SkorbisItemSize, stash_search.cpp). Box rect in grid units: cell 98, bottom-right of the item.
// Console "skqty".

#include "bundle.h"
#include "settings_model.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/overlay.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

const char* const Sect = "item_quantity";

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
const D2RL::InventoryService* InvSvc  = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;

bool          Enabled = true;
bool          Equipped = false;   // also the hand slots (quivers, throwing weapons) - Skorbis 2026-12-08
std::uint32_t CfgGen  = 0xFFFFFFFF;
void ReadSettings() {
	if (CfgGen == SkorbisCfgGeneration()) return;
	CfgGen = SkorbisCfgGeneration();
	Enabled = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	Equipped = SkorbisCfgBool(Sect, "equipped", false);
}

auto Code3(std::uint32_t code) -> std::string {
	std::string s;
	for (int i = 0; i < 4; ++i) {
		const char c = static_cast<char>((code >> (8 * i)) & 0xFF);
		if (c != ' ' && c != 0) s += c;
	}
	return s;
}
// keys, quivers, tomes, throwing weapons (normal / exceptional / elite), Amazon javelins
auto QuantityItem(std::uint32_t code) -> bool {
	static const char* const List[] = {"key", "aqv", "cqv", "tbk", "ibk",
		"tkf", "tax", "bkf", "bal", "jav", "pil", "ssp", "glv", "tsp",
		"9tk", "9ta", "9bk", "9b8", "9ja", "9pi", "9s9", "9gl", "9ts",
		"7tk", "7ta", "7bk", "7b8", "7ja", "7pi", "7s7", "7gl", "7ts",
		"am5", "ama", "amf"};
	const std::string c = Code3(code);
	for (const char* l : List) if (c == l) return true;
	return false;
}

auto Visible(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle h) -> bool {
	D2RL::Widgets::State st {};
	return h != D2RL::Widgets::InvalidHandle && widgets->getWidgetState(context, h, &st) == D2RL::Widgets::Result::Success && st.visible;
}
auto Panel(const D2RL::PluginContext* context, const char* name) -> D2RL::Widgets::WidgetHandle {
	D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
	if (widgets->findPanel(context, name, &h) != D2RL::Widgets::Result::Success) return D2RL::Widgets::InvalidHandle;
	return Visible(context, h) ? h : D2RL::Widgets::InvalidHandle;
}
auto Child(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle parent, const char* name) -> D2RL::Widgets::WidgetHandle {
	D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
	if (parent == D2RL::Widgets::InvalidHandle || widgets->findWidget(context, parent, name, &h) != D2RL::Widgets::Result::Success) return D2RL::Widgets::InvalidHandle;
	return h;
}

struct QtyCell { int x, y, w, h, q; };
struct Grid {
	const char*                 name;
	const char*                 pool;
	D2RL::Items::ItemContainer  container;
	int                         page = -1;   // sharedStashPage filter (-1 = any)
	D2RL::Widgets::WidgetHandle handle = D2RL::Widgets::InvalidHandle;
	bool                        shown = false;
	std::vector<QtyCell>        cells {};
};
struct QtyCache { std::string text; D2RL::Widgets::Rect rect {}; };
std::unordered_map<std::string, QtyCache> Cache;
int  Rebuilds = 0;
bool MissingLogged = false;
std::string LastLog = "no poll yet";
std::string LastItems;   // skqty: every stack item with its SDK quantity and item-data count

// Fill one pool: a text box per stack, the rest emptied and parked off the grid. Returns false when the pool is missing.
auto ApplyPool(const D2RL::PluginContext* context, const Grid& g) -> bool {
	if (g.handle == D2RL::Widgets::InvalidHandle) return true;
	char name[24];
	for (int i = 0; i < 64; ++i) {
		std::snprintf(name, sizeof(name), "%s%02d", g.pool, i);
		D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
		if (widgets->findWidget(context, g.handle, name, &h) != D2RL::Widgets::Result::Success) return i > 0;
		auto& c = Cache[name];
		// after a UI rebuild the box is back at its layout rect with no text under the same handle -> forget the cache
		if (!c.text.empty()) {
			D2RL::Widgets::Rect real {};
			if (widgets->getWidgetRect(context, h, &real) == D2RL::Widgets::Result::Success && (real.x != c.rect.x || real.y != c.rect.y)) {
				c = QtyCache {};
				c.rect = {-99999, -99999, 0, 0};
				++Rebuilds;
			}
		}
		std::string text;
		D2RL::Widgets::Rect r {-2000, 0, 90, 40};
		if (g.shown && Enabled && i < static_cast<int>(g.cells.size())) {
			const auto& q = g.cells[static_cast<std::size_t>(i)];
			text = std::to_string(q.q);
			r = {(q.x + q.w) * 98 - 96, (q.y + q.h) * 98 - 42, 90, 40};
		}
		if (text != c.text) { (void)widgets->setText(context, h, text.c_str()); c.text = text; }
		if (r.x != c.rect.x || r.y != c.rect.y) { (void)widgets->setWidgetRect(context, h, &r); c.rect = r; }
	}
	return true;
}

// Equipped: two text boxes beside the hand slots in the inventory panel (SkQtyE00 right arm, SkQtyE01 left arm), placed at the
// slot's bottom-right (the slot rect is in the panel's units, like the boxes).
void ApplyEquipped(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle inv, const int qty[2]) {
	if (inv == D2RL::Widgets::InvalidHandle) return;
	static const char* const Slots[2] = {"slot_right_arm", "slot_left_arm"};
	char name[16];
	for (int i = 0; i < 2; ++i) {
		std::snprintf(name, sizeof(name), "SkQtyE%02d", i);
		const auto h = Child(context, inv, name);
		if (h == D2RL::Widgets::InvalidHandle) return;   // old data mod: no boxes for the hands
		auto& c = Cache[name];
		std::string text;
		D2RL::Widgets::Rect r {-2000, 0, 90, 40}, slot {};
		const auto sh = Child(context, inv, Slots[i]);
		if (Enabled && Equipped && qty[i] > 0 && sh != D2RL::Widgets::InvalidHandle && widgets->getWidgetRect(context, sh, &slot) == D2RL::Widgets::Result::Success) {
			text = std::to_string(qty[i]);
			r = {slot.x + slot.width - 96, slot.y + slot.height - 42, 90, 40};
		}
		D2RL::Widgets::Rect real {};
		if (!c.text.empty() && widgets->getWidgetRect(context, h, &real) == D2RL::Widgets::Result::Success && (real.x != c.rect.x || real.y != c.rect.y)) {
			c = QtyCache {};
			c.rect = {-99999, -99999, 0, 0};
			++Rebuilds;
		}
		if (text != c.text) { (void)widgets->setText(context, h, text.c_str()); c.text = text; }
		if (r.x != c.rect.x || r.y != c.rect.y) { (void)widgets->setWidgetRect(context, h, &r); c.rect = r; }
	}
}

auto CollectAll(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	if (item != nullptr) static_cast<std::vector<D2RL::Items::ItemInfo>*>(user)->push_back(*item);
	return D2RL::Inventory::IterationAction::Continue;
}

void __cdecl Poll(const D2RL::PluginContext* context, void*) noexcept {
	ReadSettings();
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (InvSvc == nullptr || InvSvc->getLocalPlayer(context, &player) != D2RL::Inventory::Result::Success) { LastLog = "no local player"; return; }
	std::vector<Grid> grids;
	auto add = [&](D2RL::Widgets::WidgetHandle g, const char* name, const char* pool, D2RL::Items::ItemContainer c, bool shown, int page = -1) {
		if (g == D2RL::Widgets::InvalidHandle) return;
		Grid grid {name, pool, c, page, g};
		grid.shown = shown && Visible(context, g);
		grids.push_back(grid);
	};
	D2RL::Widgets::WidgetHandle inv = Panel(context, "PlayerInventoryExpansionLayout");
	if (inv == D2RL::Widgets::InvalidHandle) inv = Panel(context, "PlayerInventoryOriginalLayout");
	add(Child(context, inv, "grid"), "inventory", "SkQtyI", D2RL::Items::ItemContainer::Inventory, true);
	int sharedPage = -1;
	if (const auto bank = Panel(context, "BankExpansionLayout"); bank != D2RL::Widgets::InvalidHandle) {
		const bool shared = Visible(context, Child(context, bank, "SharedStashTabContainer"));
		if (shared) {
			char buf[128] {};
			std::uint32_t need = 0;
			const auto txt = Child(context, bank, "CurrentSharedStashText");
			if (txt != D2RL::Widgets::InvalidHandle && widgets->getText(context, txt, buf, sizeof(buf), &need) == D2RL::Widgets::Result::Success)
				for (const char* p = buf; *p != 0; ++p) if (*p >= '0' && *p <= '9') { sharedPage = std::atoi(p); break; }
		}
		// the grids keep their own visible flag on every tab - the game hides their PARENT container instead
		const auto basicBox = Child(context, bank, "basicstash_container");
		const auto cubeBox  = Child(context, bank, "advancedstash_horadriccube");
		const bool basic = basicBox == D2RL::Widgets::InvalidHandle || Visible(context, basicBox);
		const bool cube  = cubeBox == D2RL::Widgets::InvalidHandle || Visible(context, cubeBox);
		add(Child(context, bank, "grid"), shared ? "shared stash" : "personal stash", "SkQtyS",
			shared ? D2RL::Items::ItemContainer::SharedStash : D2RL::Items::ItemContainer::PersonalStash, basic && (!shared || sharedPage > 0),
			shared ? sharedPage - 1 : -1);   // sharedStashPage of shared page N = N - 1
		add(Child(context, bank, "horadriccube_grid"), "stash cube", "SkQtyC", D2RL::Items::ItemContainer::Cube, cube);
	}
	add(Child(context, Panel(context, "HoradricCubeLayout"), "grid"), "cube", "SkQtyX", D2RL::Items::ItemContainer::Cube, true);

	bool any = false;
	for (const auto& g : grids) any = any || g.shown;
	int eqQty[2] = {0, 0};   // right arm (body location 4), left arm (5)
	if (any && Enabled) {
		std::vector<D2RL::Items::ItemInfo> all;
		const D2RL::Inventory::ItemFilter filter {
			.structSize    = sizeof(D2RL::Inventory::ItemFilter),
			.flags         = 0,
			.containerMask = D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Inventory) | D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Cube)
				| D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::PersonalStash) | D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::SharedStash)
				| (Equipped ? D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Equipment) : 0U),
			.reserved      = 0,
		};
		InvSvc->forEachInventoryItem(context, player, &filter, CollectAll, &all);
		LastItems.clear();
		for (const auto& it : all) {
			if (!QuantityItem(it.code)) continue;
			// the SDK's quantity is 0 for shared-stash items: then item stat 70 (quantity)
			const int sdk = it.quantity, stat = sdk > 0 ? 0 : SkorbisItemQuantity(it.runtimeId);
			const int qty = sdk > 0 ? sdk : stat;
			if (LastItems.size() < 400) LastItems += " " + Code3(it.code) + " sdk " + std::to_string(sdk) + " stat70 " + std::to_string(stat) + ";";
			if (qty <= 0) continue;
			if (it.container == D2RL::Items::ItemContainer::Equipment) {
				if (it.bodyLocation == 4 || it.bodyLocation == 5) eqQty[it.bodyLocation - 4] = qty;
				continue;
			}
			for (auto& g : grids) {
				if (!g.shown || g.container != it.container) continue;
				if (g.page >= 0 && static_cast<int>(it.sharedStashPage) != g.page) continue;
				int w = 1, h = 1;
				SkorbisItemSize(it.code, w, h);
				g.cells.push_back({it.x, it.y, w, h, qty});
				break;
			}
		}
	}
	std::string log;
	for (const auto& g : grids) {
		if (!ApplyPool(context, g) && !MissingLogged) {
			MissingLogged = true;
			context->LogInfo("Item Quantity: SkQty text boxes not in the grids - switch on \"Item quantity numbers\" in the D2RMM data mod.");
		}
		if (g.shown) log += std::string(log.empty() ? "" : ", ") + g.name + " " + std::to_string(g.cells.size());
	}
	ApplyEquipped(context, inv, eqQty);
	if (Equipped && (eqQty[0] > 0 || eqQty[1] > 0)) log += ", hands " + std::to_string(eqQty[0]) + "/" + std::to_string(eqQty[1]);
	LastLog = (log.empty() ? std::string("no item window open") : "stacks: " + log) + (sharedPage > 0 ? ", shared page " + std::to_string(sharedPage) : "");
}

std::atomic_bool Queued {false};
std::chrono::steady_clock::time_point LastPoll {};

void __cdecl PollQueued(const D2RL::PluginContext* context, void* user) noexcept {
	Queued.store(false);
	Poll(context, user);
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame*, void*) noexcept {
	const auto now = std::chrono::steady_clock::now();
	if (now - LastPoll < std::chrono::milliseconds(150) || Queued.exchange(true)) return;
	LastPoll = now;
	if (threads->runOnUiThread(context, PollQueued, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	const std::string line = std::string("skqty: ") + (Enabled ? "on" : "off") + ", " + LastLog + ", UI rebuilds " + std::to_string(Rebuilds);
	context->LogInfo(line.c_str());
	context->LogInfo(("  items:" + (LastItems.empty() ? std::string(" none") : LastItems)).c_str());
}

auto SkqtyCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {B("On equipped weapons", Sect, "equipped", "false"),
		X("Stack numbers on keys, quivers, tomes"), X("and throwing weapons: inventory, stash, cube.")};
}

}  // namespace

auto ItemQuantityInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Item Quantity",
		.desc = "Stack numbers",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.dataPanel = "PlayerInventoryExpansionLayout|PlayerInventoryOriginalLayout",
		.dataWidget = "SkQtyI00",
	});
	ReadSettings();
	if (context->QueryService(&InvSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(InvSvc, D2RL::InventoryServiceRequiredSize)) {
		context->LogInfo("Item Quantity: no inventory service - off.");
		return false;
	}
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		context->LogInfo("Item Quantity: no overlay service (used as the update clock) - off.");
		return false;
	}
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, -11, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		context->LogInfo("Item Quantity: overlay callback refused - off.");
		return false;
	}
	if (!context->RegisterConsoleCommand("skqty", SkqtyCommand, "Skorbis: Item Quantity state (open grids, stacks found)."))
		context->LogInfo("Item Quantity: console command skqty could not be registered.");
	context->LogInfo("Item Quantity on (console skqty).");
	return true;
}

void ItemQuantityUnload() noexcept {
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
