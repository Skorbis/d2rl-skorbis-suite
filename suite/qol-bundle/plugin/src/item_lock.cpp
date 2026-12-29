// Skorbis QoL Bundle - Lock: worn gear and charms stay where they are. SDK only, no hook, no address.
//
// Four modes, kept for each character: open, worn gear, charms, both. A button (item_lock_button.cpp), two keys (Controls > Skorbis, none at first) and
// the console command "sklock" change them.
//
// What is locked: what the PLAYER wears, both weapon sets, and every charm in the inventory or on a plugin's page (the charm page of the Charm
// Inventory). Not the mercenary's gear, and no charm in the cube, the stash or the hand. Nothing is remembered about single items: a charm that comes
// into the inventory is locked from then on.
//
// How: everything the player does with an item is a command from his game to the host, and it names the item by its number. OnSend looks at these commands
// before they leave (NetworkService::wrapOutgoingClientCommandSet) and stops one that would take a locked item away. So a guest in somebody else's game
// is protected too, and it does not matter if a click, a key or a controller button did it, or another plugin through the loader.
// The game's own side of a stopped command, read in 3.4.95032: it does not move the item before the host answers. It marks the item as "on its way" for
// 12 frames (half a second without a click on it), plays the sound of the item, and the mark ends by itself. Nothing waits for the answer.
//
// Two things send no such command, so clicks on charms are looked at before the game has them (ItemInteractionService, which knows no clicks on worn
// items): a click on a plugin's page together with every click with Ctrl, Alt or Shift, because a plugin may answer those itself (the Charm Inventory
// moves a charm that way), and any click while the trade window is open.
//
// Trading is different: the game then moves things on the player's own side at once, without a command, a worn item too. Only the offer (0x2B) and the
// accept (0x2C, it names every item of the player that lies somewhere else than at the start) go to the host. See "the trade window" below.
// The Charm Inventory's hotkey moves a charm on the host without a click: it asks us (ItemLockCharmStays). So does the Chronicle tab of the UI Bundle
// (its service "item-lock", item_lock_api.h).
// The Armory (armory.cpp) is let through on purpose: its Equip is one item transaction of the loader on the host, no command of the player, so nothing here
// sees it. The lock itself stays as it is, and it is about places, so the new gear is locked at once.
// A plain click on a charm in the inventory goes to the game: it may be the target of an identify scroll, and that is allowed.

#include "item_lock.h"
#include "item_lock_api.h"
#include "screen_notice.h"
#include "settings_model.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/console.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/plugin_data.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace {

namespace Act  = D2RL::ItemInteractions;
namespace Cmd  = D2RL::ClientCommands;
namespace Data = D2RL::PluginData;
namespace In   = D2RL::Input;
namespace Inv  = D2RL::Inventory;
namespace Itm  = D2RL::Items;
namespace Net  = D2RL::Network;
namespace Unt  = D2RL::Units;

using SkLock::Mode;

const D2RL::PluginContext*          Ctx       = nullptr;
const D2RL::NetworkService*         Network   = nullptr;
const D2RL::InventoryService*       Inventory = nullptr;
const D2RL::ItemService*            ItemSvc   = nullptr;
const D2RL::UnitService*            Units     = nullptr;
const D2RL::ItemInteractionService* Actions   = nullptr;
const D2RL::PluginDataService*      Store     = nullptr;
const D2RL::InputService*           Input     = nullptr;
const D2RL::ChatCommandService*     Chat      = nullptr;   // nullptr = the lines only in the log
const char*                         NotReady  = "Not started";

Net::OutgoingClientCommandWrapperHandle Wrapper  = Net::InvalidOutgoingClientCommandWrapperHandle;   // these three only while it is switched on
Act::ListenerHandle                     Clicks   = Act::InvalidHandle;
D2RL::Panels::UiStateListenerHandle     Windows  = 0;   // the trade window opens and closes
const char*                             Trouble  = nullptr;   // switched on, but the loader did not take one of them
In::ActionHandle                        NextKey  = In::InvalidHandle, OpenKey = In::InvalidHandle;
std::atomic<std::uint32_t>              Refusals {0};
std::atomic_bool                        LogAll {false};       // "sklock log"

// ---- the answers -----------------------------------------------------------------------------------------------------------------------------------

struct Line { std::string text; bool button = false; D2RL::Overlay::Point at {}; bool point = false; };
std::mutex SayLock;
Line       Said;   // the newest one only

// UI thread, a moment later: not in the middle of a command. A window on the left lies over the chat: then the text stands on the screen.
void __cdecl SayOnUi(const D2RL::PluginContext*, void*) noexcept {
	try {
		Line line;
		{
			const std::lock_guard<std::mutex> guard(SayLock);
			std::swap(line, Said);
		}
		if (line.text.empty()) return;
		if (line.button) line.point = SkLock::ButtonPoint(line.at.x, line.at.y);
		if (SkNotice::Show(line.text, line.point ? &line.at : nullptr, true)) {
			if (line.point) return;
			const std::lock_guard<std::mutex> guard(SkNotice::Lock);
			SkNotice::Shown.anchored = false;   // at the top, not at the Identify button
		} else if (Chat != nullptr) (void)Chat->postLocalLine(Ctx, line.text.c_str());
	} catch (...) {
	}
}
void Say(Line line) {
	Ctx->LogInfo(line.text.c_str());
	{
		const std::lock_guard<std::mutex> guard(SayLock);
		Said = std::move(line);
	}
	(void)Threads->runOnUiThread(Ctx, SayOnUi, nullptr);
}

// One line for a held key or many clicks, not one for each.
enum class Why { Gear, Charm, Withheld };
void Refused(Why why) {   // UI thread
	static std::uint64_t last = 0;
	static Why           lastWhy = Why::Gear;
	Refusals.fetch_add(1);
	const std::uint64_t now = NowMs();
	if (last != 0 && lastWhy == why && now - last < 2500) return;
	last    = now;
	lastWhy = why;
	Line line;
	line.text = why == Why::Gear ? "Your gear is locked. Open the lock first." : why == Why::Charm ? "Your charms are locked. Open the lock first."
		: "The other player does not see your locked item. Take it out of the trade window again.";
	In::InputState state {};
	state.structSize = In::InputStateSize;
	D2RL::Panels::UiState ui {};
	ui.structSize = D2RL::Panels::UiStateSize;
	const bool pad = Panels->getUiState(Ctx, &ui) == D2RL::Panels::Result::Success && (ui.flags & D2RL::Panels::UiControllerInput) != 0;   // then the pointer stands anywhere
	line.point = !pad && Input->getInputState(Ctx, &state) == In::Result::Success;
	if (line.point) line.at = {static_cast<float>(state.pointerX), static_cast<float>(state.pointerY)};
	Say(std::move(line));
}

// ---- the mode of the character -------------------------------------------------------------------------------------------------------------------------
//
// The loader's data store "Shared" holds it, one value for each name: that one works for a guest as well. A deleted character may get a new one with the
// same name: another class or a lower level than at the last click is a new character, and his lock is open. So the value is read again in every game.

struct Value { std::uint8_t version, mode, cls, level; };
struct Who { char name[Unt::MaxPlayerNameBytes]; std::uint32_t cls, level; std::uint64_t game; };

std::mutex KeepLock;
Who        Last {};              // the character Kept belongs to, an empty name = none
Mode       Kept = SkLock::Open;

auto Me(Who& who) noexcept -> bool {
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	Unt::PlayerInfo  info {};
	info.structSize = Unt::PlayerInfoSize;
	if (Units->getLocalPlayer(Ctx, &unit) != Unt::Result::Success || Units->getPlayerInfo(Ctx, unit, &info) != Unt::Result::Success || info.name[0] == '\0') return false;
	std::memcpy(who.name, info.name, sizeof(who.name));
	who.name[sizeof(who.name) - 1] = '\0';
	who.cls   = info.classId;
	who.level = info.level;
	who.game  = 0;
	(void)GameNumber(who.game);
	return true;
}

// a key may have 64 plain letters, a name may have others: then its hash
void KeyFor(const Who& who, char (&key)[Data::MaxKeySize + 1]) noexcept {
	const std::size_t length = std::strlen(who.name);
	const bool        plain  = length <= 48 && std::all_of(who.name, who.name + length, [](char c) { return c > ' ' && c <= '~'; });
	std::uint64_t     hash   = 14695981039346656037ULL;
	for (std::size_t i = 0; i < length; ++i) hash = (hash ^ static_cast<std::uint8_t>(who.name[i])) * 1099511628211ULL;
	if (plain) (void)std::snprintf(key, sizeof(key), "lock.%s", who.name);
	else (void)std::snprintf(key, sizeof(key), "lock#%016llx", static_cast<unsigned long long>(hash));
}

const Data::Target Shared {Data::TargetSize, Data::Scope::Shared, 0, 0, 0};

auto ModeOf(const Who& who) noexcept -> Mode {
	const std::lock_guard<std::mutex> guard(KeepLock);
	if (Last.name[0] != '\0' && Last.game == who.game && Last.cls == who.cls && std::strcmp(Last.name, who.name) == 0) return Kept;
	char          key[Data::MaxKeySize + 1] {};
	Value         value {};
	std::uint32_t size = 0;
	KeyFor(who, key);
	const auto r    = Store->getData(Ctx, &Shared, key, &value, sizeof(value), &size);
	const bool good = r == Data::Result::Success && size == sizeof(value) && value.version == 1 && value.mode <= SkLock::All && value.cls == static_cast<std::uint8_t>(who.cls);
	if (good && who.level < value.level) return SkLock::Open;   // not kept: right after loading the level may not be there yet
	if (!good && r != Data::Result::NotFound && r != Data::Result::Success) return SkLock::Open;   // asked again at the next look
	Last = who;
	Kept = good ? static_cast<Mode>(value.mode) : SkLock::Open;
	return Kept;
}

// ---- what is locked ------------------------------------------------------------------------------------------------------------------------------------

auto IsCharm(D2RL::UnitHandle unit, std::uint32_t code) noexcept -> bool {
	bool yes = false;
	if (unit != D2RL::InvalidUnitHandle && ItemSvc->isItemOfType(Ctx, unit, Inv::MakeItemTypeFourCC("char"), &yes) == Itm::Result::Success) return yes;
	return code == Itm::MakeItemCode("cm1") || code == Itm::MakeItemCode("cm2") || code == Itm::MakeItemCode("cm3") || code == Itm::MakeItemCode("cs2");
}

struct Thing { std::uint32_t id, code; D2RL::UnitHandle unit; Itm::ItemContainer container; std::int32_t place, x, y; };
struct List { std::array<Thing, 600> things; std::size_t count = 0; bool full = false; };

auto __cdecl Collect(const D2RL::PluginContext*, const Itm::ItemInfo* i, void* userData) noexcept -> Inv::IterationAction {
	auto& list = *static_cast<List*>(userData);
	if (list.count == list.things.size()) {
		list.full = true;
		return Inv::IterationAction::Stop;
	}
	list.things[list.count++] = {i->runtimeId, i->code, i->unit, i->container, i->bodyLocation, i->x, i->y};
	return Inv::IterationAction::Continue;
}

// everything that is locked in this mode, as the player's own side sees it (UI thread). false = could not be read
List Locked;   // UI thread only
auto Look(Mode mode, bool loose = false) noexcept -> bool {   // loose = also what lies in the hand and in the player's own part of the trade window
	Locked.count = 0;
	Locked.full  = false;
	D2RL::PlayerHandle  player = D2RL::InvalidPlayerHandle;
	const std::uint32_t gear   = (mode & SkLock::Gear) != 0 ? Itm::ContainerBit(Itm::ItemContainer::Equipment) : 0;
	const std::uint32_t charms = (mode & SkLock::Charms) != 0 ? Itm::ContainerBit(Itm::ItemContainer::Inventory) | Itm::ContainerBit(Itm::ItemContainer::CustomPage) : 0;
	const std::uint32_t away   = loose ? Itm::ContainerBit(Itm::ItemContainer::Cursor) | Itm::ContainerBit(Itm::ItemContainer::Trade) : 0;
	const Inv::ItemFilter filter {Inv::ItemFilterSize, 0, gear | charms | away, 0};
	if (Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success || Inventory->forEachInventoryItem(Ctx, player, &filter, Collect, &Locked) != Inv::Result::Success || Locked.full) return false;
	const auto end = std::remove_if(Locked.things.begin(), Locked.things.begin() + static_cast<std::ptrdiff_t>(Locked.count),
		[](const Thing& t) { return (t.container == Itm::ItemContainer::Inventory || t.container == Itm::ItemContainer::CustomPage) && !IsCharm(t.unit, t.code); });
	Locked.count = static_cast<std::size_t>(end - Locked.things.begin());
	return true;
}
auto Find(std::uint32_t id) noexcept -> const Thing* {
	for (std::size_t i = 0; i < Locked.count; ++i) if (Locked.things[i].id == id) return &Locked.things[i];
	return nullptr;
}

// ---- the commands --------------------------------------------------------------------------------------------------------------------------------------
//
// at = where the number of an item stands that would leave its place (0 = none). worn = the command is about a worn item by its nature: when the items can
// not be read, these are stopped while the gear is locked, the others go through. So a problem never blocks the whole inventory.
// The places come from the parts of the game that build these commands (3.4.95032).

struct Rule { std::uint8_t opcode; std::uint8_t at[2]; bool worn; };
constexpr Rule Rules[] = {
	{Cmd::RemoveItemInvGridOpcode, {1, 0}, false},             // 0x19 an item of a grid into the hand
	{Cmd::InsertRemoveOppositeItemBodyOpcode, {9, 0}, true},   // 0x1B hand -> body, and the other hand gets empty (a two-handed weapon and the shield)
	{Cmd::RemoveItemBodyOpcode, {1, 0}, true},                 // 0x1C worn item into the hand
	{Cmd::SwapItemBodyOpcode, {5, 0}, true},                   // 0x1D hand <-> worn item
	{Cmd::DoubleSwapItemBodyOpcode, {5, 9}, true},             // 0x1E hand -> body, both worn items come off
	{Cmd::SwapItemInvGridOpcode, {5, 0}, false},               // 0x1F hand <-> item of a grid
	{Cmd::DisplaceItemsOpcode, {1, 0}, true},                  // 0x22 a worn belt comes off, with the potions that lose their place
	{Cmd::InsertItemItemInvOpcode, {5, 0}, false},             // 0x28 gem, rune or jewel into the item, also a worn one
	{Cmd::UpgradeItemOpcode, {9, 0}, false},                   // 0x2E the quest rewards: imbue, sockets, a name
	{Cmd::SellTransactionOpcode, {5, 0}, false},               // 0x33
	{Cmd::GridToGridOpcode, {1, 0}, false},                    // 0x54 .. 0x5C are the clicks with Ctrl or Shift
	{Cmd::GridSharedStashTransactionOpcode, {1, 0}, false},    // 0x55
	{Cmd::GridToBodyOpcode, {1, 0}, false},                    // 0x56 into an empty place: only the item itself could be locked
	{Cmd::GridToBodyRemoveOppositeOpcode, {5, 0}, true},       // 0x57
	{Cmd::BodyToGridOpcode, {1, 0}, true},                     // 0x58
	{Cmd::SwapGridToBodyOpcode, {5, 0}, true},                 // 0x59
	{Cmd::DoubleSwapGridToBodyOpcode, {5, 9}, true},           // 0x5A
	{Cmd::GridHireableTransactionOpcode, {1, 0}, false},       // 0x5B to the mercenary
	{Cmd::BodyOrGridToGroundOpcode, {1, 0}, false},            // 0x5C dropped
};
// these need a closer look
constexpr std::uint8_t Special[] = {Cmd::TradeOfferOpcode, Cmd::TradeSettingOpcode, Cmd::PurchaseTransactionOpcode, Cmd::RearrangeInventoryOpcode, Cmd::QuickDisplaceItemsOpcode, Cmd::AdvancedStashItemOpcode};

auto Number(const Net::OutgoingClientCommandRequest& r, std::uint32_t at) noexcept -> std::uint32_t {
	std::uint32_t v = 0xFFFFFFFFU;   // the game's "no item"
	if (at + sizeof(v) <= r.size) std::memcpy(&v, r.bytes + at, sizeof(v));
	return v;
}

// ---- the trade window ----
//
// When it opens, the game wants an empty hand and writes down where each item of the player lies (0x1EE770, 0x1EE480). From then on a click moves an item
// on the player's own side only. So we write down the locked ones too, when the window opens. An item in the hand or in the trade window at that moment
// can only have got there since: it counts as locked.
// The offer names what lies in the player's part of the window. With a locked item in it, the offer stays here: the other player goes on seeing the offer
// before it. The accept names the player's items that lie somewhere else than at the start, so a worn item that was only taken off would come off with it.
// An offer without items, a cancel and taking back an accept always go out. The accept waits
//   - while the last offer was stopped: both sides would agree on something different. A new offer without the locked item ends that
//   - while it moves a locked item. Put back, it is not in the accept any more
// Nothing written down (the loader did not say that the window opened) = offers with items and accepts that move something are stopped while a lock is on:
// nobody can tell what they take, and a traded item does not come back.

struct Trade { bool open = false, known = false, withheld = false; std::size_t count = 0; struct { std::uint32_t id; bool gear; } things[1200]; };
Trade Deal;   // UI thread only

void Forget() noexcept {
	Deal.open = Deal.known = Deal.withheld = false;
	Deal.count = 0;
}
// adds what is locked now to the list, in every mode: the mode counts when the command comes
auto Remember(bool opening) noexcept -> bool {
	if (!Look(SkLock::All, opening)) return false;
	for (std::size_t i = 0; i < Locked.count; ++i) {
		const Thing& t = Locked.things[i];
		if (std::any_of(Deal.things, Deal.things + Deal.count, [&](const auto& d) { return d.id == t.id; })) continue;
		if (Deal.count == std::size(Deal.things)) return false;
		const bool away = t.container == Itm::ItemContainer::Cursor || t.container == Itm::ItemContainer::Trade;
		Deal.things[Deal.count++] = {t.id, t.container == Itm::ItemContainer::Equipment || (away && !IsCharm(t.unit, t.code))};
	}
	return true;
}
auto LockedInDeal(std::uint32_t id, Mode mode, Why& why) noexcept -> bool {
	for (std::size_t i = 0; i < Deal.count; ++i) {
		if (Deal.things[i].id != id) continue;
		why = Deal.things[i].gear ? Why::Gear : Why::Charm;
		return (mode & (Deal.things[i].gear ? SkLock::Gear : SkLock::Charms)) != 0;
	}
	return false;
}

// Both commands: opcode, 16 bits length, then a stream of bits, the lowest first.
struct Bits {
	const Net::OutgoingClientCommandRequest& r;
	std::uint32_t at   = 24;
	bool          good = true;   // false = the command ended too early
	auto Take(std::uint32_t bits) noexcept -> std::uint32_t {
		std::uint32_t v = 0;
		if (!good || at + bits > r.size * 8) {
			good = false;
			return 0;
		}
		for (std::uint32_t i = 0; i < bits; ++i, ++at) v |= static_cast<std::uint32_t>(r.bytes[at / 8] >> (at % 8) & 1) << i;
		return v;
	}
};

// 0x2B: the numbers of the trade, the gold and the partner, 32 bits each, 6 bits count; for each item 32 bits number + 2 + 5 + 4 + 4 bits
auto StopOffer(const Net::OutgoingClientCommandRequest& r, Mode mode, Why& why) noexcept -> bool {
	Bits b {r};
	(void)b.Take(32), (void)b.Take(32), (void)b.Take(32);
	const std::uint32_t count = b.Take(6);
	bool stop = false;
	if (mode != SkLock::Open && count > 0) {
		why  = (mode & SkLock::Gear) != 0 ? Why::Gear : Why::Charm;
		stop = !Deal.known;
		for (std::uint32_t i = 0; i < count && !stop; ++i) {
			const std::uint32_t id = b.Take(32);
			(void)b.Take(15);
			stop = !b.good || LockedInDeal(id, mode, why);
		}
	}
	Deal.withheld = stop;
	return stop;
}

// 0x2C: 32 + 32 bits, accepted, one more, cancelled (1 bit each), 6 bits count of the other player's items, 6 bits of the own ones that moved. The other
// player's: 32 bits number, 2 + 5 + 4 + 4 bits, and with bit 3 of the 5 (sockets) 3 bits count and, if that is not 0, 32 bits. The own ones: 32 bits
// number, 2 bits kind; kind 0 = a grid: 4 + 4 bits, 1 = the belt and 2 = the body: 8 bits, 3 = the hand.
auto StopAccept(const Net::OutgoingClientCommandRequest& r, Mode mode, Why& why) noexcept -> bool {
	Bits b {r};
	(void)b.Take(32), (void)b.Take(32);
	const bool accepted = b.Take(1) != 0;
	(void)b.Take(1);
	const bool cancelled = b.Take(1) != 0;
	const std::uint32_t theirs = b.Take(6), ours = b.Take(6);
	if (!b.good || !accepted || cancelled) return false;
	if (Deal.withheld) {   // also when the lock is open by now: the other player has not seen the item
		why = Why::Withheld;
		return true;
	}
	if (mode == SkLock::Open || ours == 0) return false;
	why = (mode & SkLock::Gear) != 0 ? Why::Gear : Why::Charm;
	if (!Deal.known) return true;
	for (std::uint32_t i = 0; i < theirs; ++i) {
		(void)b.Take(32), (void)b.Take(2);
		const bool sockets = (b.Take(5) & 8) != 0;
		(void)b.Take(8);
		if (sockets && b.Take(3) != 0) (void)b.Take(32);
	}
	for (std::uint32_t i = 0; i < ours; ++i) {
		const std::uint32_t id = b.Take(32), kind = b.Take(2);
		if (kind != 3) (void)b.Take(8);
		if (!b.good || LockedInDeal(id, mode, why)) return true;
	}
	return false;
}

auto Trading() noexcept -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.openStockPanels & 1ULL << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Trade)) != 0;
}
void __cdecl OnWindows(const D2RL::PluginContext*, const D2RL::Panels::UiStateEvent* event, void*) noexcept {
	if (event == nullptr || event->state == nullptr) return;
	const bool open = (event->state->openStockPanels & 1ULL << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Trade)) != 0;
	if (open == Deal.open) return;
	Forget();
	if (!open) return;
	Deal.open  = true;
	Deal.known = Remember(true);
	Ctx->LogInfo(Deal.known ? "Lock: the trade window is open, the locked items are written down." : "Lock: the trade window is open, but the items could not be read: no trade with a lock on.");
}
void __cdecl LookForTrade(const D2RL::PluginContext*, void*) noexcept {   // switched on just now, perhaps in the middle of a trade
	Forget();
	if (!Trading()) return;
	Deal.open  = true;
	Deal.known = Remember(false);
}

// 0x4E, the game sorts a page: for each item the new cell (one byte, x low, y high) and its number. A charm that stays in its cell is all right.
auto Sorted(const Net::OutgoingClientCommandRequest& r) noexcept -> const Thing* {
	for (std::uint32_t at = 7; at + 5 <= r.size; at += 5) {
		const Thing* t = Find(Number(r, at + 1));
		if (t != nullptr && ((r.bytes[at] & 0x0F) != t->x || r.bytes[at] >> 4 != t->y)) return t;
	}
	return nullptr;
}

// 0x60, a belt is swapped or taken off by a click with Ctrl or Shift: the kind says which numbers are there
auto Belt(const Net::OutgoingClientCommandRequest& r) noexcept -> const Thing* {
	return r.size <= 0x15 || r.bytes[0x15] == 0 ? nullptr : Find(Number(r, 5));   // kind 0 = a belt that is not worn
}

auto WornAt(std::uint32_t place) noexcept -> const Thing* {
	for (std::size_t i = 0; i < Locked.count; ++i) {
		const Thing& t = Locked.things[i];
		if (t.container == Itm::ItemContainer::Equipment && static_cast<std::uint32_t>(t.place) == place) return &t;
	}
	return nullptr;
}

// the locked item this command would take away, nullptr = none
auto Touches(const Net::OutgoingClientCommandRequest& r) noexcept -> const Thing* {
	switch (r.opcode) {
	case Cmd::RearrangeInventoryOpcode: return Sorted(r);
	case Cmd::QuickDisplaceItemsOpcode: return Belt(r);
	case Cmd::PurchaseTransactionOpcode: {   // bought right onto the body
		Cmd::PurchaseTransactionCommand c {};
		if (r.size != sizeof(c)) return nullptr;
		std::memcpy(&c, r.bytes, sizeof(c));
		return c.mode == 1 ? WornAt(c.location) : nullptr;
	}
	case Cmd::AdvancedStashItemOpcode: return Number(r, 1) == Cmd::AdvancedStashMove ? Find(Number(r, 5)) : nullptr;
	default: break;
	}
	for (const auto& rule : Rules) {
		if (rule.opcode != r.opcode) continue;
		for (const std::uint8_t at : rule.at) {
			if (at == 0) continue;
			if (const std::uint32_t id = Number(r, at); id != 0xFFFFFFFFU) if (const Thing* t = Find(id); t != nullptr) return t;
		}
	}
	return nullptr;
}
auto AboutWorn(const Net::OutgoingClientCommandRequest& r) noexcept -> bool {
	if (r.opcode == Cmd::BodyOrGridToGroundOpcode) return Number(r, 9) == 0xFF;   // the page, 0xFF = the body
	if (r.opcode == Cmd::QuickDisplaceItemsOpcode) return r.size > 0x15 && r.bytes[0x15] != 0;
	return std::any_of(std::begin(Rules), std::end(Rules), [&](const Rule& rule) { return rule.opcode == r.opcode && rule.worn; });
}

void LogCommand(const Net::OutgoingClientCommandRequest& r, const char* what) {
	std::string text = std::string("Lock: ") + what + " command";
	char        two[4];
	for (std::uint32_t i = 0; i < std::min(r.size, 40U); ++i) {
		(void)std::snprintf(two, sizeof(two), " %02X", r.bytes[i]);
		text += two;
	}
	Ctx->LogInfo((text + (r.size > 40 ? " ... (" + std::to_string(r.size) + " bytes)." : ".")).c_str());
}

auto __cdecl OnSend(const D2RL::PluginContext*, const Net::OutgoingClientCommandRequest* request, void*) noexcept -> Net::OutgoingClientCommandOutcome {
	using Out = Net::OutgoingClientCommandOutcome;
	if (request == nullptr || request->bytes == nullptr || request->size == 0) return Out::PassThrough;
	const Mode mode = SkLock::Now();
	bool stop = false;
	Why  why  = Why::Gear;
	if (request->opcode == Cmd::TradeOfferOpcode) stop = StopOffer(*request, mode, why);
	else if (request->opcode == Cmd::TradeSettingOpcode) stop = StopAccept(*request, mode, why);
	else if (mode != SkLock::Open) {
		if (Look(mode)) {
			const Thing* t = Touches(*request);
			stop = t != nullptr;
			why  = t == nullptr || t->container == Itm::ItemContainer::Equipment ? Why::Gear : Why::Charm;
		} else stop = (mode & SkLock::Gear) != 0 && AboutWorn(*request);
	}
	try {
		if (LogAll.load()) LogCommand(*request, stop ? "stopped" : "let through");
		if (stop) Refused(why);
	} catch (...) {
	}
	return stop ? Out::Rejected : Out::PassThrough;
}

// ---- clicks on charms, before the game has them -----------------------------------------------------------------------------------------------------------

auto __cdecl OnItemClick(const D2RL::PluginContext*, const Act::ItemInteractionEvent* event, void*) noexcept -> Act::Decision {
	if (event == nullptr || event->action != Act::Action::Activate) return Act::Decision::Continue;
	Itm::ItemInfo item {};
	item.structSize = Itm::ItemInfoSize;
	if ((SkLock::Now() & SkLock::Charms) == 0 || ItemSvc->getItemInfo(Ctx, event->item, &item) != Itm::Result::Success) return Act::Decision::Continue;
	item.container = event->container;
	const bool page = item.container == Itm::ItemContainer::CustomPage && (item.stateFlags & Itm::ItemStateIdentified) != 0;   // an unidentified one may be the target of a scroll
	const bool stop = ItemLocked(item) && (page || (event->modifiers & Act::AllModifiers) != 0 || Trading());
	try {
		if (LogAll.load()) Ctx->LogInfo((std::string("Lock: click ") + (stop ? "stopped" : "let through") + ", container " + std::to_string(static_cast<unsigned>(event->container)) + ", keys "
			+ std::to_string(event->modifiers) + ".").c_str());
		if (stop) Refused(Why::Charm);
	} catch (...) {
	}
	return stop ? Act::Decision::Consume : Act::Decision::Continue;
}

// Only while it is switched on: switched off, no command and no click passes through here.
void Listen(bool on) noexcept {
	if (!on) {
		if (Wrapper != Net::InvalidOutgoingClientCommandWrapperHandle) (void)Network->unwrapOutgoingClientCommand(Ctx, Wrapper);
		if (Clicks != Act::InvalidHandle) (void)Actions->unregisterListener(Ctx, Clicks);
		Wrapper = Net::InvalidOutgoingClientCommandWrapperHandle;
		if (Windows != 0) (void)Panels->unregisterUiStateListener(Ctx, Windows);
		Clicks  = Act::InvalidHandle;
		Windows = 0;
		Trouble = nullptr;
		return;
	}
	if (Wrapper == Net::InvalidOutgoingClientCommandWrapperHandle) {
		Net::OutgoingClientCommandWrapperSetRegistration commands {};
		commands.structSize = Net::OutgoingClientCommandWrapperSetRegistrationSize;
		commands.priority   = 1000;   // before every other plugin's: who starts something with such a command must not do it for one that is stopped here
		for (const auto& rule : Rules) Cmd::SetOpcode(&commands.opcodes, rule.opcode);
		for (const std::uint8_t opcode : Special) Cmd::SetOpcode(&commands.opcodes, opcode);
		commands.callback = OnSend;
		if (Network->wrapOutgoingClientCommandSet(Ctx, &commands, &Wrapper) != Net::Result::Success) Wrapper = Net::InvalidOutgoingClientCommandWrapperHandle;
	}
	if (Clicks == Act::InvalidHandle) {
		Act::ItemInteractionListener listener {};
		listener.structSize    = Act::ItemInteractionListenerSize;
		listener.priority      = 1000;   // before the Charm Inventory and the Chronicle tab, which move the item themselves
		listener.callback      = OnItemClick;
		listener.containerMask = Itm::ContainerBit(Itm::ItemContainer::Inventory) | Itm::ContainerBit(Itm::ItemContainer::CustomPage);
		if (Actions->registerListener(Ctx, &listener, &Clicks) != Act::Result::Success) Clicks = Act::InvalidHandle;
	}
	if (Windows == 0) {
		D2RL::Panels::UiStateListener states {};
		states.structSize = D2RL::Panels::UiStateListenerSize;
		states.callback   = OnWindows;
		if (Panels->registerUiStateListener(Ctx, &states, &Windows) != D2RL::Panels::Result::Success) Windows = 0;   // then every offer with an item is stopped
		(void)Threads->runOnUiThread(Ctx, LookForTrade, nullptr);
	}
	Trouble = Wrapper == Net::InvalidOutgoingClientCommandWrapperHandle ? "the loader did not take the command wrapper, nothing is locked"
		: Clicks == Act::InvalidHandle ? "the loader did not take the click listener: the charm page and Ctrl + Alt + click are not locked" : nullptr;
}

// ---- the Charm Inventory and the UI Bundle ask -----------------------------------------------------------------------------------------------------------------------------

const D2RL::PluginCommunicationService* Comm = nullptr;
std::atomic<const SkItemLock::Table*>   Asker {nullptr};   // its handle is held until the plugin unloads

auto __cdecl CharmLocked(std::uint32_t container) noexcept -> bool {   // UI thread or game thread
	const auto at = static_cast<Itm::ItemContainer>(container);
	return (at == Itm::ItemContainer::Inventory || at == Itm::ItemContainer::CustomPage) && (SkLock::Now() & SkLock::Charms) != 0;
}
void __cdecl RefusedOnUi(const D2RL::PluginContext*, void*) noexcept {
	try {
		Refused(Why::Charm);
	} catch (...) {
	}
}
void __cdecl CharmRefused() noexcept { (void)Threads->runOnUiThread(Ctx, RefusedOnUi, nullptr); }

void __cdecl JoinCharms(const D2RL::PluginContext*, void*) noexcept {   // UI thread: every plugin is loaded by then
	if (NotReady != nullptr || Asker.load() != nullptr || Comm == nullptr) return;
	D2RL::PluginCommunication::AcquireServiceRequest rq {};
	rq.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	rq.providerPluginId = SkItemLock::ProviderId;
	rq.name             = SkItemLock::ServiceName;
	rq.minimumVersion   = SkItemLock::Version;
	rq.minimumTableSize = sizeof(SkItemLock::Table);
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (Comm->acquireService(Ctx, &rq, &got) != D2RL::PluginCommunication::Result::Success || got.table == nullptr) return;   // no UI Bundle or an older one
	const auto* table = static_cast<const SkItemLock::Table*>(got.table);
	table->setLock(CharmLocked, CharmRefused);
	Asker.store(table);
	Ctx->LogInfo("Lock: the UI Bundle asks before it moves a charm.");
}

// ---- keys, console, settings ------------------------------------------------------------------------------------------------------------------------------

auto __cdecl OnKey(const D2RL::PluginContext*, const In::ActionEvent* event, void*) noexcept -> In::ActionResult {
	if (event == nullptr || event->kind != In::ActionEventKind::Pressed || !SkLock::On()) return In::ActionResult::Ignored;
	const bool done = event->action == NextKey ? SkLock::NextMode("key") : event->action == OpenKey && SkLock::SetMode(SkLock::Open, "key");
	return done ? In::ActionResult::Handled : In::ActionResult::Ignored;
}
auto AddKey(const char* id, const char* name) noexcept -> In::ActionHandle {
	In::ActionRegistration action {};
	action.structSize       = In::ActionRegistrationSize;
	action.logicalId        = id;
	action.displayName      = name;
	action.category         = "Skorbis";
	action.defaultPrimary   = {In::Key::None, In::Modifier::None};
	action.defaultSecondary = {In::Key::None, In::Modifier::None};
	action.callback         = OnKey;
	In::ActionHandle handle = In::InvalidHandle;
	if (Input->registerAction(Ctx, &action, &handle) == In::Result::Success) return handle;
	Ctx->LogInfo("Lock: a key could not be registered.");
	return In::InvalidHandle;
}

constexpr const char* ModeNames[] = {"open", "worn gear", "charms", "worn gear + charms"};
constexpr const char* ModeLines[] = {"Lock: open. Everything can be moved.", "Lock: your worn gear is locked.", "Lock: your charms are locked.", "Lock: your worn gear and your charms are locked."};

enum class Ask : std::uintptr_t { Open, Gear, Charms, All, Next, Items, Status };
void Tell(const std::string& text) {
	Ctx->WriteConsoleMessage(text.c_str());
	Ctx->LogInfo(text.c_str());
}
void __cdecl AskOnUi(const D2RL::PluginContext*, void* userData) noexcept {   // the console asks, the UI thread does it
	try {
		const auto ask = static_cast<Ask>(reinterpret_cast<std::uintptr_t>(userData));
		if (ask == Ask::Status || ask == Ask::Items || !SkLock::On()) Tell(ItemLockStatus(true));
		else if (!(ask == Ask::Next ? SkLock::NextMode("console") : SkLock::SetMode(static_cast<Mode>(ask), "console"))) Tell("Lock: no character in a game.");
		if (ask != Ask::Items) return;
		if (!Look(SkLock::All)) { Tell("Lock: the items can not be read."); return; }
		for (std::size_t i = 0; i < Locked.count; ++i) {
			const Thing& t = Locked.things[i];
			const char   code[] = {static_cast<char>(t.code), static_cast<char>(t.code >> 8), static_cast<char>(t.code >> 16), '\0'};
			Tell("  " + std::string(code) + ", number " + std::to_string(t.id) + (t.container == Itm::ItemContainer::Equipment ? ", worn, place " + std::to_string(t.place)
				: std::string(t.container == Itm::ItemContainer::CustomPage ? ", charm page " : ", inventory ") + std::to_string(t.x) + "," + std::to_string(t.y)));
		}
	} catch (...) {
	}
}
auto SklockCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr) return D2RL::ConsoleCommandResult::Failed;
	try {
		const std::string args = command->args != nullptr ? std::string(command->args, command->argsLength) : std::string();
		const auto has = [&](const char* word) { return args.find(word) != std::string::npos; };
		if (has("log")) {
			LogAll.store(!LogAll.load());
			Tell(LogAll.load() ? "Lock: every item command goes into the log." : "Lock: the log is quiet again.");
			return D2RL::ConsoleCommandResult::Handled;
		}
		const Ask ask = has("items") ? Ask::Items : has("next") ? Ask::Next : has("open") ? Ask::Open : has("all") ? Ask::All : has("gear") ? Ask::Gear : has("charms") ? Ask::Charms : Ask::Status;
		return Threads->runOnUiThread(Ctx, AskOnUi, reinterpret_cast<void*>(static_cast<std::uintptr_t>(ask))) == D2RL::Threads::Result::Success
			? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
	} catch (...) {
		return D2RL::ConsoleCommandResult::Failed;
	}
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("A button in the inventory or on the stash. Each click goes one"), X("step on: open, worn gear, charms, both. Shift + click opens it."),
		X("Every character keeps his own lock, open at first."),
		B("Lock button", SkLock::Sect, "button", "true"),
		X("Two keys do the same, none at first (controller too):"), X("Options > Controls > Skorbis."),
		H("Locked"),
		X("Can not be taken off, moved, swapped, dropped, sold, traded,"), X("given to a mercenary or get something into a socket."),
		X("In the trade window a worn item can still be picked up, but"), X("the other player does not see it."),
		X("Charms: those in the inventory and the Charm Inventory."),
		H("Still works"),
		X("Weapon switch, identify, repair, picking up your corpse,"), X("putting something on an empty place."),
		X("The Armory: Equip changes your gear with the lock on too,"), X("and what it puts on is locked again."),
	};
}
auto Note() -> const char* { return NotReady; }

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	using Q = D2RL::ServiceQueryResult;
	if (Threads == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceUnregisterUiStateListenerFieldEnd)
		|| context->QueryService(&Network) != Q::Success || !D2RL::HasNetworkServiceField(Network, D2RL::NetworkServiceWrapOutgoingClientCommandSetFieldEnd)
		|| context->QueryService(&Inventory) != Q::Success || !D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServiceResendInventoryFieldEnd)
		|| context->QueryService(&ItemSvc) != Q::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)
		|| context->QueryService(&Units) != Q::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetLocalPlayerFieldEnd)
		|| context->QueryService(&Actions) != Q::Success || !D2RL::HasItemInteractionServiceField(Actions, D2RL::ItemInteractionServiceSupportedContainerMaskFieldEnd)
		|| context->QueryService(&Store) != Q::Success || !D2RL::HasPluginDataServiceField(Store, D2RL::PluginDataServiceGetDataFieldEnd)
		|| context->QueryService(&Input) != Q::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceGetInputStateFieldEnd)) {
		return "Needs D2RLoader 1.4.2 or newer";
	}
	return nullptr;
}

}  // namespace

auto SkLock::On() noexcept -> bool { return NotReady == nullptr && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", false); }

auto SkLock::Now() noexcept -> Mode {
	Who who {};
	return On() && Me(who) ? ModeOf(who) : Open;
}

auto SkLock::SetMode(Mode mode, const char* source) noexcept -> bool {
	Who who {};
	if (!On() || !Me(who)) return false;
	try {
		char key[Data::MaxKeySize + 1] {};
		KeyFor(who, key);
		const Value value {1, static_cast<std::uint8_t>(mode), static_cast<std::uint8_t>(who.cls), static_cast<std::uint8_t>(std::min(who.level, 255U))};
		const auto  r = Store->setData(Ctx, &Shared, key, &value, sizeof(value));
		if (r != Data::Result::Success) Ctx->LogInfo(("Lock: the mode could not be saved (" + std::to_string(static_cast<unsigned>(r)) + "), it holds until you leave the game.").c_str());
		{
			const std::lock_guard<std::mutex> guard(KeepLock);
			Last = who;
			Kept = mode;
		}
		Line line;
		line.text   = ModeLines[mode];
		line.button = std::strcmp(source, "button") == 0;
		Say(std::move(line));
	} catch (...) {
	}
	if (Deal.open) (void)Remember(false);
	ButtonRefresh();
	return true;
}
auto SkLock::NextMode(const char* source) noexcept -> bool { return SetMode(static_cast<Mode>((Now() + 1) % 4), source); }

auto SkLock::ShiftHeld() noexcept -> bool {
	In::InputState state {};
	state.structSize = In::InputStateSize;
	constexpr std::uint32_t Shift = 0x10;   // VK_SHIFT: either of the two
	// the loader's copy of the keys is one update old, a click in the same moment as the key would miss it
	if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) return true;
	return Input->getInputState(Ctx, &state) == In::Result::Success && In::IsKeyHeld(state, Shift);
}

auto ItemLockCharmStays(D2RL::Items::ItemContainer container) noexcept -> bool {
	if (NotReady != nullptr || !CharmLocked(static_cast<std::uint32_t>(container))) return false;
	CharmRefused();
	return true;
}
auto ItemLocked(const D2RL::Items::ItemInfo& item) noexcept -> bool {
	const Mode mode = SkLock::Now();
	if (item.container == Itm::ItemContainer::Equipment) return (mode & SkLock::Gear) != 0;
	return (mode & SkLock::Charms) != 0 && (item.container == Itm::ItemContainer::Inventory || item.container == Itm::ItemContainer::CustomPage) && IsCharm(item.unit, item.code);
}
void ItemLockRefused(const D2RL::Items::ItemInfo& item) noexcept {
	try {
		Refused(item.container == Itm::ItemContainer::Equipment ? Why::Gear : Why::Charm);
	} catch (...) {
	}
}

void ItemLockSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Lock",
		.desc = "Worn gear and charms stay where they are",
		.enSection = SkLock::Sect,
		.enKey = "enabled",
		.enDefault = "false",
		.items = Items,
		.note = Note,
	});
}

auto ItemLockInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx      = context;
	NotReady = WhyNot(context);
	if (NotReady != nullptr) return false;
	if (context->QueryService(&Chat) != D2RL::ServiceQueryResult::Success || !D2RL::HasChatCommandServiceField(Chat, D2RL::ChatCommandServicePostLocalLineFieldEnd)) Chat = nullptr;
	if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
	SkLock::ButtonInit(context);
	NextKey = AddKey("lock_next", "Lock: next (open, gear, charms, both)");
	OpenKey = AddKey("lock_open", "Lock: open");
	if (!context->RegisterConsoleCommand("sklock", SklockCommand, "Skorbis: Lock: status | next | open | gear | charms | all | items | log.")) context->LogInfo("Lock: console command sklock could not be registered.");
	ItemLockRefresh();
	return true;
}

void ItemLockRefresh() noexcept {
	if (NotReady != nullptr) return;
	Listen(SkLock::On());
	if (Asker.load() == nullptr) (void)Threads->runOnUiThread(Ctx, JoinCharms, nullptr);
	SkLock::ButtonRefresh();
}

void ItemLockUnload() noexcept {
	if (NotReady != nullptr) return;
	Listen(false);
	if (const auto* table = Asker.exchange(nullptr); table != nullptr) table->setLock(nullptr, nullptr);
	NotReady = "Not started";
}

// Any thread, also while the plugins load: the loader names the character only to the UI thread and the game thread. ask = we are on one of these two
auto ItemLockStatus(bool ask) -> std::string {
	if (NotReady != nullptr) return std::string("Lock: off - ") + NotReady;
	if (!SkLock::On()) return "Lock: off - switched off in the settings";
	std::string whose = "no character in a game";
	if (Who who {}; ask) {
		if (Me(who)) whose = std::string(who.name) + ": " + ModeNames[ModeOf(who)];
	} else {
		const std::lock_guard<std::mutex> guard(KeepLock);
		whose = Last.name[0] != '\0' ? "last character " + std::string(Last.name) + ": " + ModeNames[Kept] : std::string("no character looked at yet");
	}
	return "Lock: on" + (Trouble != nullptr ? std::string(", but ") + Trouble : std::string()) + ", " + whose
		+ ", stopped so far " + std::to_string(Refusals.load()) + ", button " + SkLock::ButtonStatus();
}
