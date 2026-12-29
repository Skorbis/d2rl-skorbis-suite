// Skorbis QoL Bundle - auto deposit, setting [deposit] auto_deposit, off at first:
//   stash_open    the normal deposit (deposit.cpp) starts by itself when the stash opens. The cube is left alone: what lies in
//                 there is usually wanted there.
//   after_pickup  an item picked up from the ground goes on into the stash, wherever the player is. The host moves it inside one
//                 item transaction (all or nothing), so it never touches the cursor and no click can drop it. A full stack or a
//                 refused move = the item stays in the inventory. Single player and the TCP/IP host only.

#include "cube_tools.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace {

namespace Act = D2RL::ItemInteractions;
namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;

const D2RL::PluginContext*          Ctx       = nullptr;
const D2RL::ItemInteractionService* Actions   = nullptr;
const D2RL::ItemService*            ItemSvc   = nullptr;
const D2RL::InventoryService*       Inventory = nullptr;
const D2RL::UnitService*            Units     = nullptr;

enum class Mode { Off, StashOpen, AfterPickup };
std::atomic<Mode> Current {Mode::Off};
bool              PickupReady = false;
bool              StashWasOpen = false;   // UI thread

struct Picked { D2RL::UnitHandle item, player; };
std::mutex          Lock;
std::vector<Picked> Pending;             // picked up, not yet dealt with (it may still be on the cursor)
std::atomic_int     Moved {0};

// ---- when the stash opens ------------------------------------------------------------------------------------------------------

void __cdecl OnUiState(const D2RL::PluginContext*, const D2RL::Panels::UiStateEvent*, void*) noexcept {
	const bool open = StashOpen();
	if (open && !StashWasOpen && Current.load() == Mode::StashOpen) (void)DepositRequest("auto");
	StashWasOpen = open;
}

// ---- right after picking up (game thread of the host) ------------------------------------------------------------------------------

// true = done with this item (moved, or it stays for good), false = still on the cursor, look again when it moves
auto Deposit(D2RL::PlayerHandle player, const Picked& p) -> bool {
	D2RL::UnitHandle local = D2RL::InvalidUnitHandle;
	if (Units->handleFromPlayer(Ctx, player, &local) != D2RL::Units::Result::Success || local != p.player) return true;   // another player's item
	D2RL::ItemHandle item = D2RL::InvalidItemHandle;
	if (Units->toItemHandle(Ctx, p.item, &item) != D2RL::Units::Result::Success) return true;
	Itm::ItemInfo info {};
	info.structSize = Itm::ItemInfoSize;
	if (ItemSvc->getItemInfo(Ctx, item, &info) != Itm::Result::Success) return true;
	if (info.container == Itm::ItemContainer::Cursor) return false;
	if (DepositStopped()) return true;       // its counts were wrong once: nothing moves until the next start
	if (StashChronicleOnly()) return true;   // Stash Anywhere shows only the Chronicle tab: no stacks go into that stash
	std::uint32_t classId = 0;
	const bool inCube = info.container == Itm::ItemContainer::Cube && SkCube::PickedIntoCube(p.item);   // Cube Tools: the inventory was full
	if ((info.container != Itm::ItemContainer::Inventory && !inCube) || Inventory->getAdvancedStashClass(Ctx, p.item, &classId) != Inv::Result::Success) return true;
	if (BeltRefillKeeps(p.player, info.code)) return true;   // the belt comes first
	Inv::AdvancedStashEntry entry {};
	if (DepositRoom(p.player, classId, entry) < static_cast<std::uint32_t>((std::max)(info.quantity, 1))) return true;   // full: it stays in the inventory
	Itm::ExistingItemOperation op {};
	op.structSize       = Itm::ExistingItemOperationSize;
	op.kind             = Itm::ExistingItemOperationKind::Place;
	op.item             = item;
	op.place            = {};
	op.place.structSize = Itm::ItemPlaceSize;
	op.place.owner      = p.player;
	op.place.container  = Itm::ItemContainer::AdvancedStash;
	const Itm::ExistingItemTransaction tx {Itm::ExistingItemTransactionSize, 0, player, 1, 0, &op};
	Itm::ExistingItemTransactionResult result {};
	result.structSize = Itm::ExistingItemTransactionResultSize;
	const auto r = ItemSvc->executeExistingItemTransaction(Ctx, &tx, &result);
	char line[160];
	if (r == Itm::Result::Success) std::snprintf(line, sizeof(line), "Auto deposit: item class %u picked up -> stash, %u there before (%d since the start).", classId, entry.count, ++Moved);
	else std::snprintf(line, sizeof(line), "Auto deposit: item class %u stays in the %s (result %u).", classId, inCube ? "cube" : "inventory", static_cast<unsigned>(r));
	Ctx->LogInfo(line);
	return true;
}

void __cdecl Work(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<Picked> work;
		{
			std::lock_guard<std::mutex> guard(Lock);
			work.swap(Pending);
		}
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		if (work.empty() || Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success) return;
		for (const auto& p : work) {
			if (Deposit(player, p)) continue;
			std::lock_guard<std::mutex> guard(Lock);
			Pending.push_back(p);
		}
	} catch (...) {
		Ctx->LogInfo("Auto deposit: an item could not be handled - it stays where it is.");
	}
}

void __cdecl OnItemChange(const D2RL::PluginContext*, const Act::ItemChangeEvent* event, void*) noexcept {
	if (event == nullptr || Current.load() != Mode::AfterPickup) return;
	try {
		std::lock_guard<std::mutex> guard(Lock);
		if (event->kind == Act::ItemChangeKind::PickedUp) {
			std::uint32_t classId = 0;
			if (!DepositWants(event->code) || Inventory->getAdvancedStashClass(Ctx, event->item, &classId) != Inv::Result::Success) return;
			if (Pending.size() >= 64) Pending.erase(Pending.begin());
			Pending.push_back({event->item, event->player});
		} else if (std::none_of(Pending.begin(), Pending.end(), [&](const Picked& p) { return p.item == event->item; })) {
			return;   // a move of an item we are not waiting for
		}
	} catch (...) {
		return;
	}
	// Not inside the game's own item change: in the next game update. One call for each change and no "queued" flag: the loader throws the call away
	// when the game ends, and the flag would stay.
	(void)Threads->runOnGameThread(Ctx, Work, nullptr);
}

}  // namespace

void AutoDepositRefresh() noexcept {
	const std::string value = CfgText("deposit", "auto_deposit", "off");
	const Mode mode = !DepositOn() ? Mode::Off : value == "stash_open" ? Mode::StashOpen : value == "after_pickup" ? Mode::AfterPickup : Mode::Off;
	if (Current.exchange(mode) != mode) {
		std::lock_guard<std::mutex> guard(Lock);
		Pending.clear();
	}
}

void AutoDepositWholeStash() noexcept { if (Current.load() == Mode::StashOpen) (void)DepositRequest("auto"); }   // says nothing when the stash is not open

auto AutoDepositStatus() -> std::string {
	if (DepositStopped()) return "Auto deposit: STOPPED until the next start, as Deposit";
	switch (Current.load()) {
	case Mode::StashOpen:   return "Auto deposit: on - when the stash opens";
	case Mode::AfterPickup: return PickupReady ? "Auto deposit: on - right after picking up" : "Auto deposit: off - this D2RLoader lacks a service it needs";
	default:                return DepositOn() ? "Auto deposit: off - switched off in the settings" : "Auto deposit: off - Deposit is off";
	}
}

void AutoDepositInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (!DepositReady()) return;
	D2RL::Panels::UiStateListener states {};
	states.structSize = D2RL::Panels::UiStateListenerSize;
	states.callback   = OnUiState;
	D2RL::Panels::UiStateListenerHandle stateHandle = 0;
	if (!D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceRegisterUiStateListenerFieldEnd)
		|| Panels->registerUiStateListener(context, &states, &stateHandle) != D2RL::Panels::Result::Success) context->LogInfo("Auto deposit: the loader did not take the stash listener.");
	if (context->QueryService(&Actions) == D2RL::ServiceQueryResult::Success && D2RL::HasItemInteractionServiceField(Actions, D2RL::ItemInteractionServiceItemChangeFieldEnd)
		&& context->QueryService(&ItemSvc) == D2RL::ServiceQueryResult::Success && D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)
		&& context->QueryService(&Inventory) == D2RL::ServiceQueryResult::Success && context->QueryService(&Units) == D2RL::ServiceQueryResult::Success) {
		Act::ItemChangeListener listener {};
		listener.structSize = Act::ItemChangeListenerSize;
		listener.callback   = OnItemChange;
		listener.kindMask   = (1U << static_cast<std::uint32_t>(Act::ItemChangeKind::PickedUp)) | (1U << static_cast<std::uint32_t>(Act::ItemChangeKind::Moved));
		listener.sideMask   = 1U << static_cast<std::uint32_t>(Act::ItemSide::Host);
		Act::ListenerHandle handle = Act::InvalidHandle;
		PickupReady = Actions->registerItemChangeListener(context, &listener, &handle) == Act::Result::Success;
	}
	AutoDepositRefresh();
}
