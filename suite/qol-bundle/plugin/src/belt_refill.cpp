// Skorbis QoL Bundle - Belt Refill: a belt column that lost a potion takes the next one of the same kind out of the inventory, then out of a
// Horadric Cube that lies there. Kinds: healing, mana, rejuvenation; the biggest potion first. SDK only.
//
// Everything is decided on the host's game thread, from a fresh look at the belt, the inventory and the cube. For each column we remember its kind
// and how many potions belong into it:
//   a potion of the column was used      it is to be full again; it keeps its kind also when it is empty (until a new game)
//   a potion went away in another way    (moved by hand, dropped, a smaller belt): only what is left belongs there, an empty column has no kind any more
//   a potion was put in                  the column takes its kind and its number
// The kind is the one of the potion that was used, also when others are left in the column.
// So nothing the player takes out jumps back, and a column that was always empty stays empty. Other potions and scrolls have no kind.
//
// One potion = one item transaction of the loader (all or nothing, never over the cursor): the item itself changes its place, nothing is made or
// destroyed. Potion Pickup (potion_pickup.cpp) asks here for a place for a potion from the ground, so both follow the same rule; the columns are
// remembered when one of the two is on. A loader that does not take a belt slot there answers "unsupported": then the command is sent that the game sends itself for a
// Shift+click on a potion (0x53, one step on the host too). The same potion or slot is left alone for two seconds then, and after three tries until
// something changes among the player's items; none is sent while an item is in the hand.

#include "qol.h"
#include "settings_model.h"

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/network.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

namespace Act = D2RL::ItemInteractions;
namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;

constexpr const char*   Sect     = "belt_refill";
constexpr std::uint32_t CubeCode = Itm::MakeItemCode("box");
constexpr std::uint32_t Columns  = 4;

enum class Kind { None, Healing, Mana, Rejuvenation };
struct Potion { std::uint32_t code; Kind kind; int size; };
constexpr Potion Potions[] = {
	{Itm::MakeItemCode("hp1"), Kind::Healing, 1}, {Itm::MakeItemCode("hp2"), Kind::Healing, 2}, {Itm::MakeItemCode("hp3"), Kind::Healing, 3},
	{Itm::MakeItemCode("hp4"), Kind::Healing, 4}, {Itm::MakeItemCode("hp5"), Kind::Healing, 5}, {Itm::MakeItemCode("mp1"), Kind::Mana, 1},
	{Itm::MakeItemCode("mp2"), Kind::Mana, 2},    {Itm::MakeItemCode("mp3"), Kind::Mana, 3},    {Itm::MakeItemCode("mp4"), Kind::Mana, 4},
	{Itm::MakeItemCode("mp5"), Kind::Mana, 5},    {Itm::MakeItemCode("rvs"), Kind::Rejuvenation, 1}, {Itm::MakeItemCode("rvl"), Kind::Rejuvenation, 2},
};
auto Find(std::uint32_t code) -> const Potion* {
	for (const auto& p : Potions) if (p.code == code) return &p;
	return nullptr;
}
auto KindOf(std::uint32_t code) -> Kind { const Potion* p = Find(code); return p != nullptr ? p->kind : Kind::None; }
auto KindName(Kind kind) -> const char* {
	return kind == Kind::Healing ? "healing" : kind == Kind::Mana ? "mana" : kind == Kind::Rejuvenation ? "rejuvenation" : "no kind";
}

const D2RL::PluginContext*          Ctx       = nullptr;
const D2RL::InventoryService*       Inventory = nullptr;
const D2RL::ItemService*            ItemSvc   = nullptr;
const D2RL::UnitService*            Units     = nullptr;
const D2RL::ItemInteractionService* Actions   = nullptr;
const D2RL::NetworkService*         Net       = nullptr;   // null = no second way

const char*      NotReady = "not started";   // nullptr = ready
std::atomic_bool On {false}, CubeToo {true};
std::atomic_bool Asked {false};             // Potion Pickup wants to know the columns
auto Watching() noexcept -> bool { return On.load() || Asked.load(); }

// ---- what the UI thread knows (asked there ten times a second) ------------------------------------------------------------------------------------
std::atomic_bool InTheWay {false};           // a trade, a vendor, a dialog, a deposit that is going on
std::atomic_bool CubeOpen {false};           // the player works in the cube: hands off
std::atomic_bool HandFull {false};           // an item on the cursor: no command
std::atomic_bool LookAgain {false};          // the cube was closed or allowed: its potions count now

// ---- the host's side (game thread only) -----------------------------------------------------------------------------------------------------------

struct Thing { D2RL::UnitHandle unit; std::uint32_t code, id; Itm::ItemContainer container; std::int32_t page, x, y; };
struct Look {
	std::uint32_t      slots = 0;       // of the belt that is worn
	std::vector<Thing> belt, bag;       // bag = the potions we may take, best first
};
struct Column { Kind kind = Kind::None; std::uint32_t count = 0, target = 0; };

struct Memory {
	std::uint64_t                               game = 0;       // 0 = not looked yet
	std::array<Column, Columns>                 columns {};
	std::vector<std::pair<D2RL::UnitHandle, std::uint32_t>> lying;   // the belt at the last look: item, column
	std::array<Kind, Columns>                   used {};        // a potion of this column was used since the last look
} Mind;
bool          Dirty  = true;    // something changed: look again
std::uint64_t Again  = 0;       // look again at this time (0 = no)
int           Failed = 0;       // moves refused in a row
bool          ByCommand = false;

struct Sent { D2RL::UnitHandle unit; std::uint32_t slot; std::uint64_t at; };
std::vector<Sent> Under;        // commands on their way
struct Try { D2RL::UnitHandle unit; std::uint32_t slot; };
std::vector<Try> Tries;         // every command since the last change among the player's items
constexpr std::ptrdiff_t MaxTries = 3;

#pragma pack(push, 1)
struct GridToBelt { std::uint8_t opcode; std::uint32_t item, sharedStash, page, cell, slot; };   // as the game's client builds it (0xEC820 on D2R 3.4.95032)
#pragma pack(pop)
static_assert(sizeof(GridToBelt) == 0x15);
std::mutex              OutLock;
std::vector<GridToBelt> Out;

auto SlotOf(const Thing& t) -> std::uint32_t { return static_cast<std::uint32_t>((std::max)(t.x, 0)) + Columns * static_cast<std::uint32_t>((std::max)(t.y, 0)); }

auto __cdecl CollectThing(const D2RL::PluginContext*, const Itm::ItemInfo* i, void* userData) noexcept -> Inv::IterationAction {
	try {
		static_cast<std::vector<Thing>*>(userData)->push_back({i->unit, i->code, i->runtimeId, i->container, i->inventoryPage, i->x, i->y});
	} catch (...) {
		return Inv::IterationAction::Stop;
	}
	return Inv::IterationAction::Continue;
}

auto LookAt(D2RL::UnitHandle player, bool cube, Look& look) -> bool {
	Itm::ItemPlace belt {};
	belt.structSize = Itm::ItemPlaceSize;
	belt.owner      = player;
	belt.container  = Itm::ItemContainer::Belt;
	Inv::ContainerInfo info {};
	info.structSize = Inv::ContainerInfoSize;
	if (Inventory->getContainerInfo(Ctx, &belt, &info) != Inv::Result::Success) return false;
	look.slots = info.slotCount;
	std::vector<Thing> all;
	const std::uint32_t mask = Itm::ContainerBit(Itm::ItemContainer::Belt) | Itm::ContainerBit(Itm::ItemContainer::Inventory) | Itm::ContainerBit(Itm::ItemContainer::Cube);
	std::uint32_t seen = 0;
	if (Inventory->forEachItemOfUnit(Ctx, player, mask, CollectThing, &all, &seen) != Inv::Result::Success || seen != all.size()) return false;
	const bool cubeHere = std::any_of(all.begin(), all.end(), [](const Thing& t) { return t.code == CubeCode && t.container == Itm::ItemContainer::Inventory; });
	for (const auto& t : all) {
		if (t.container == Itm::ItemContainer::Belt) look.belt.push_back(t);
		else if (KindOf(t.code) != Kind::None && (t.container == Itm::ItemContainer::Inventory || (cube && cubeHere))) look.bag.push_back(t);
	}
	std::stable_sort(look.bag.begin(), look.bag.end(), [](const Thing& a, const Thing& b) {
		if (a.container != b.container) return a.container == Itm::ItemContainer::Inventory;
		return Find(a.code)->size > Find(b.code)->size;
	});
	return true;
}

auto LocalPlayer(D2RL::PlayerHandle& player, D2RL::UnitHandle& unit) -> bool {
	return Inventory->getLocalPlayer(Ctx, &player) == Inv::Result::Success && Units->handleFromPlayer(Ctx, player, &unit) == D2RL::Units::Result::Success;
}

// What the belt is now -> what each column shall be.
void Remember(const Look& look, std::uint64_t game) {
	const bool fresh = Mind.game != game;
	if (fresh) Mind = {};
	Mind.game = game;
	const auto before = std::move(Mind.lying);
	Mind.lying.clear();
	std::array<std::uint32_t, Columns> count {}, lowest;
	std::array<Kind, Columns>          kind {};      // of the lowest potion the player put in since the last look
	std::array<bool, Columns>          put {};
	lowest.fill(~0U);
	for (const auto& t : look.belt) {
		const std::uint32_t slot = SlotOf(t), c = slot % Columns;
		++count[c];
		Mind.lying.emplace_back(t.unit, c);
		if (std::find(before.begin(), before.end(), std::pair {t.unit, c}) != before.end()) continue;
		if (std::any_of(Under.begin(), Under.end(), [&](const Sent& s) { return s.unit == t.unit && s.slot % Columns == c; })) {   // our own command arrived
			++Mind.columns[c].count;
			continue;
		}
		put[c] = true;
		if (slot < lowest[c]) {
			lowest[c] = slot;
			kind[c]   = KindOf(t.code);
		}
	}
	const std::uint32_t rows = look.slots / Columns;
	for (std::uint32_t c = 0; c < Columns; ++c) {
		Column& m = Mind.columns[c];
		if (put[c]) m.kind = kind[c];
		if (Mind.used[c] != Kind::None) {
			m.kind   = Mind.used[c];
			m.target = rows;
		} else if (count[c] > m.count || fresh) m.target = (std::max)(m.target, count[c]);
		else if (count[c] < m.count) m.target = count[c];
		m.target = (std::min)(m.target, rows);
		if (m.target == 0 && rows > 0) m.kind = Kind::None;
		m.count      = count[c];
		Mind.used[c] = Kind::None;
	}
}

struct Step { Thing item; std::uint32_t slot; };

// Which potion goes into which slot; every potion and every slot once.
auto Plan(const Look& look) -> std::vector<Step> {
	std::vector<Step> steps;
	std::vector<bool> taken(look.slots, false), gone(look.bag.size(), false);
	for (const auto& t : look.belt) if (SlotOf(t) < look.slots) taken[SlotOf(t)] = true;
	const auto under = [](D2RL::UnitHandle unit, std::uint32_t slot) {
		return std::any_of(Under.begin(), Under.end(), [&](const Sent& s) { return s.unit == unit || s.slot == slot; })
			|| std::count_if(Tries.begin(), Tries.end(), [&](const Try& t) { return t.unit == unit; }) >= MaxTries
			|| std::count_if(Tries.begin(), Tries.end(), [&](const Try& t) { return t.slot == slot; }) >= MaxTries;
	};
	for (std::uint32_t c = 0; c < Columns; ++c) {
		const Column& m = Mind.columns[c];
		if (m.kind == Kind::None) continue;
		std::uint32_t have = m.count;
		for (std::uint32_t slot = c; slot < look.slots && have < m.target; slot += Columns) {
			if (taken[slot]) continue;
			for (std::size_t i = 0; i < look.bag.size(); ++i) {
				if (gone[i] || KindOf(look.bag[i].code) != m.kind || under(look.bag[i].unit, slot)) continue;
				gone[i] = taken[slot] = true;
				steps.push_back({look.bag[i], slot});
				++have;
				break;
			}
		}
	}
	return steps;
}

auto CodeText(std::uint32_t code) -> std::string {
	std::string s;
	for (int i = 0; i < 4; ++i) if (const char c = static_cast<char>(code >> (8 * i)); c > ' ') s += c;
	return s;
}
auto StepText(const Step& s) -> std::string {
	return CodeText(s.item.code) + " from the " + (s.item.container == Itm::ItemContainer::Cube ? "cube" : "inventory") + " -> column " + std::to_string(s.slot % Columns + 1) + ", row " + std::to_string(s.slot / Columns + 1);
}

auto Move(D2RL::PlayerHandle player, D2RL::UnitHandle owner, const Step& s) -> Itm::Result {
	D2RL::ItemHandle item = D2RL::InvalidItemHandle;
	if (Units->toItemHandle(Ctx, s.item.unit, &item) != D2RL::Units::Result::Success) return Itm::Result::NotFound;
	Itm::ExistingItemOperation op {};
	op.structSize       = Itm::ExistingItemOperationSize;
	op.kind             = Itm::ExistingItemOperationKind::Place;
	op.item             = item;
	op.place            = {};
	op.place.structSize = Itm::ItemPlaceSize;
	op.place.owner      = owner;
	op.place.container  = Itm::ItemContainer::Belt;
	op.place.placement  = Itm::Placement::Exact;
	op.place.x          = s.slot;
	const Itm::ExistingItemTransaction tx {Itm::ExistingItemTransactionSize, 0, player, 1, 0, &op};
	Itm::ExistingItemTransactionResult result {};
	result.structSize = Itm::ExistingItemTransactionResultSize;
	return ItemSvc->executeExistingItemTransaction(Ctx, &tx, &result);
}

void Refill(D2RL::PlayerHandle player, D2RL::UnitHandle owner, const std::vector<Step>& steps, std::uint64_t now) {
	for (const auto& s : steps) {
		if (!ByCommand) {
			const auto r = Move(player, owner, s);
			if (r == Itm::Result::Success) {
				Failed = 0;
				Dirty  = true;   // look at the new belt
				Mind.lying.emplace_back(s.item.unit, s.slot % Columns);
				++Mind.columns[s.slot % Columns].count;
				Ctx->LogInfo(("Belt Refill: " + StepText(s) + ".").c_str());
				continue;
			}
			if (r != Itm::Result::Unsupported || Net == nullptr) {
				// something else is in the way for a moment: three more tries, then only after the next change
				if (++Failed <= 3) Again = now + 500;
				Ctx->LogInfo(("Belt Refill: " + StepText(s) + " refused (result " + std::to_string(static_cast<unsigned>(r)) + "), the potion stays.").c_str());
				return;
			}
			ByCommand = true;
			Ctx->LogInfo("Belt Refill: this D2RLoader takes no belt slot in a transaction - with the game's own command from now on.");
		}
		D2RL::ItemHandle hand = D2RL::InvalidItemHandle;
		if (HandFull.load() || Inventory->getCursorItem(Ctx, player, &hand) != Inv::Result::NotFound) {   // wait until the hand is empty
			Again = now + 500;
			return;
		}
		const std::uint32_t cell = static_cast<std::uint32_t>(s.item.x) | static_cast<std::uint32_t>(s.item.y) << 16U;
		const GridToBelt command {D2RL::ClientCommands::GridToBeltOpcode, s.item.id, 0xFFFFFFFFU, static_cast<std::uint32_t>(s.item.page), cell, s.slot};
		{
			const std::lock_guard<std::mutex> guard(OutLock);
			Out.push_back(command);
		}
		Under.push_back({s.item.unit, s.slot, now});
		Tries.push_back({s.item.unit, s.slot});
		Again = now + 2100;
		Ctx->LogInfo(("Belt Refill: " + StepText(s) + " (command).").c_str());
	}
}

void __cdecl OnHostFrame(const D2RL::PluginContext*, const D2RL::Threads::HostFrameEvent* event, void*) noexcept {
	if (event == nullptr || !Watching()) return;
	const std::uint64_t now = NowMs();
	if (Again != 0 && now >= Again) {
		Again = 0;
		Dirty = true;
	}
	if (event->generation != Mind.game || LookAgain.exchange(false)) Dirty = true;
	if (!Dirty || InTheWay.load()) return;
	try {
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
		D2RL::Units::UnitInfo info {};
		info.structSize = D2RL::Units::UnitInfoSize;
		if (!LocalPlayer(player, unit) || Units->getUnitInfo(Ctx, unit, &info) != D2RL::Units::Result::Success || (info.flags & D2RL::Units::UnitDeadOrDying) != 0) return;
		Look look;
		if (!LookAt(unit, CubeToo.load() && !CubeOpen.load(), look)) return;
		if (event->generation != Mind.game) {
			Under.clear();
			Tries.clear();
			Failed = 0;
		}
		Dirty = false;
		Remember(look, event->generation);
		std::erase_if(Under, [&](const Sent& s) { return now - s.at > 2000; });
		if (On.load()) Refill(player, unit, Plan(look), now);
	} catch (...) {
		Dirty = false;
		Ctx->LogInfo("Belt Refill: stopped by an internal error, nothing was moved.");
	}
}

void __cdecl OnItemChange(const D2RL::PluginContext*, const Act::ItemChangeEvent* event, void*) noexcept {
	if (event == nullptr || !Watching()) return;
	using K = Act::ItemChangeKind;
	if (KindOf(event->code) == Kind::None && event->kind != K::Equipped && event->kind != K::Unequipped && event->from.container != Itm::ItemContainer::Belt
		&& event->to.container != Itm::ItemContainer::Belt && event->code != CubeCode) return;
	Dirty = true;
	if (event->player != D2RL::InvalidUnitHandle) {   // not what a monster drops
		Failed = 0;
		Tries.clear();
	}
	if (event->kind != K::Used && event->kind != K::Destroyed) return;
	// used: the column of the last look (a potion is destroyed only when it is used up)
	for (const auto& [unit, column] : Mind.lying) {
		if (unit != event->item) continue;
		Mind.used[column] = KindOf(event->code);
		return;
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle   local  = D2RL::InvalidUnitHandle;
	if (event->from.container == Itm::ItemContainer::Belt && LocalPlayer(player, local) && event->player == local)
		Mind.used[event->from.x % Columns] = KindOf(event->code);
}

// ---- UI thread -------------------------------------------------------------------------------------------------------------------------------------

void __cdecl OnUpdate(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	if (event == nullptr || !Watching() || (event->flags & D2RL::Threads::ClientUpdateInGame) == 0) return;
	using P = D2RL::Panels::StockPanel;
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success) {
		const auto open = [&](P panel) { return (state.openStockPanels & (1ULL << static_cast<std::uint32_t>(panel))) != 0; };
		InTheWay.store((state.flags & D2RL::Panels::UiNpcDialogOpen) != 0 || open(P::Vendor) || open(P::Trade) || open(P::Imbue) || open(P::ScrollOfInifuss) || DepositBusy());
		if (const bool cube = open(P::HoradricCube); CubeOpen.exchange(cube) && !cube) LookAgain.store(true);
	}
	try {
		std::vector<GridToBelt> out;
		{
			const std::lock_guard<std::mutex> guard(OutLock);
			out.swap(Out);
		}
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		D2RL::ItemHandle   hand   = D2RL::InvalidItemHandle;
		HandFull.store(Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success || Inventory->getCursorItem(Ctx, player, &hand) != Inv::Result::NotFound);
		if (HandFull.load()) return;   // what was asked for is dropped: the host looks again after two seconds
		for (const auto& command : out) {
			if (const auto r = Net->sendClientCommand(Ctx, reinterpret_cast<const std::uint8_t*>(&command), sizeof(command)); r != D2RL::Network::Result::Success)
				Ctx->LogInfo(("Belt Refill: a command was not sent (result " + std::to_string(static_cast<unsigned>(r)) + "), the potion stays.").c_str());
		}
	} catch (...) {
	}
}

// ---- "skqol belt": shows, changes nothing -------------------------------------------------------------------------------------------------------------

std::mutex               SayLock;
std::vector<std::string> Lines;

void __cdecl SayLines(const D2RL::PluginContext*, void*) noexcept {
	try {
		const std::lock_guard<std::mutex> guard(SayLock);
		for (const auto& line : Lines) {
			Ctx->WriteConsoleMessage(line.c_str());
			Ctx->LogInfo(line.c_str());
		}
		Lines.clear();
	} catch (...) {
	}
}

void __cdecl CheckOnGame(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<std::string> lines {BeltRefillStatus()};
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
		Look look;
		if (!LocalPlayer(player, unit) || !LookAt(unit, CubeToo.load() && !CubeOpen.load(), look)) lines.push_back("  Your belt could not be read.");
		else {
			lines.push_back("  Belt with " + std::to_string(look.slots) + " places, " + std::to_string(look.belt.size()) + " used; " + std::to_string(look.bag.size()) + " potions to take from; "
				+ (InTheWay.load() ? "waits for a window to close" : "nothing in the way") + (CubeOpen.load() ? ", cube open: not from the cube" : "") + "; way: " + (ByCommand ? "game command" : "transaction") + ".");
			for (std::uint32_t c = 0; c < Columns; ++c) {
				std::string text = "  Column " + std::to_string(c + 1) + ":";
				for (std::uint32_t slot = c; slot < look.slots; slot += Columns) {
					const auto it = std::find_if(look.belt.begin(), look.belt.end(), [&](const Thing& t) { return SlotOf(t) == slot; });
					text += " " + (it != look.belt.end() ? CodeText(it->code) : std::string("-"));
				}
				if (On.load() && Mind.game != 0) text += " | " + std::string(KindName(Mind.columns[c].kind)) + ", " + std::to_string(Mind.columns[c].target) + " belong there";
				lines.push_back(text);
			}
			if (On.load()) for (const auto& s : Plan(look)) lines.push_back("  Would move: " + StepText(s));
		}
		const std::lock_guard<std::mutex> guard(SayLock);
		Lines = std::move(lines);
	} catch (...) {
		return;
	}
	(void)Threads->runOnUiThread(Ctx, SayLines, nullptr);
}

// ---- settings -----------------------------------------------------------------------------------------------------------------------------------------

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("You drink a potion: the next one of the same kind goes from"), X("the inventory into that column of the belt, the biggest first."),
		X("Healing, mana and rejuvenation potions. An empty column"), X("stays empty, what you take out of the belt by hand stays out."),
		B("Also from the Horadric Cube", Sect, "from_cube", "true"),
		X("When the cube is in your inventory and its window is closed."),
		X("Works in your own game, not as a guest of somebody else."),
	};
}
auto Note() -> const char* { return NotReady; }

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	using Q = D2RL::ServiceQueryResult;
	if (Threads == nullptr || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd)
		|| Panels == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetContainerViewFieldEnd)
		|| context->QueryService(&Inventory) != Q::Success || !D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServicePlacesFieldEnd)
		|| context->QueryService(&ItemSvc) != Q::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)
		|| context->QueryService(&Units) != Q::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetUnitInfoFieldEnd)
		|| context->QueryService(&Actions) != Q::Success || !D2RL::HasItemInteractionServiceField(Actions, D2RL::ItemInteractionServiceItemChangeFieldEnd)) {
		return "Needs D2RLoader 1.4.2 or newer";
	}
	Act::ItemChangeListener listener {};
	listener.structSize = Act::ItemChangeListenerSize;
	listener.priority   = 20;   // before Identify at pickup and auto deposit
	listener.callback   = OnItemChange;
	listener.sideMask   = 1U << static_cast<std::uint32_t>(Act::ItemSide::Host);
	Act::ListenerHandle handle = Act::InvalidHandle;
	D2RL::Threads::HostFrameCallbackRegistration frame {};
	frame.structSize  = D2RL::Threads::HostFrameCallbackRegistrationSize;
	frame.everyFrames = 2;
	frame.callback    = OnHostFrame;
	D2RL::Threads::ClientUpdateCallbackRegistration update {};
	update.structSize    = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
	update.minIntervalMs = 100;
	update.callback      = OnUpdate;
	D2RL::Threads::CallbackHandle frames = D2RL::Threads::InvalidCallbackHandle, updates = D2RL::Threads::InvalidCallbackHandle;
	if (Actions->registerItemChangeListener(context, &listener, &handle) != Act::Result::Success
		|| Threads->registerHostFrameCallback(context, &frame, &frames) != D2RL::Threads::Result::Success
		|| Threads->registerClientUpdateCallback(context, &update, &updates) != D2RL::Threads::Result::Success) {
		return "D2RLoader did not take its listeners";
	}
	return nullptr;
}

void __cdecl StartAgain(const D2RL::PluginContext*, void*) noexcept {   // game thread: switched on in a game
	Mind  = {};
	Dirty = true;
	Under.clear();
	Tries.clear();
}

}  // namespace

void BeltRefillSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Belt Refill",
		.desc = "Refills the belt from the inventory",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

void BeltRefillInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	NotReady = WhyNot(context);
	if (context->QueryService(&Net) != D2RL::ServiceQueryResult::Success || !D2RL::HasNetworkServiceField(Net, D2RL::NetworkServiceSendClientCommandFieldEnd)) Net = nullptr;
	BeltRefillRefresh();
}

void BeltRefillRefresh() noexcept {
	const bool on = NotReady == nullptr && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true);
	if (const bool cube = CfgBool(Sect, "from_cube", true); !CubeToo.exchange(cube) && cube) LookAgain.store(true);
	if (on && !Watching()) (void)Threads->runOnGameThread(Ctx, StartAgain, nullptr);   // no game yet = a new game starts anew anyway
	On.store(on);
}

auto BeltWatch(bool wanted) noexcept -> bool {
	if (NotReady != nullptr) return false;
	if (wanted && !Watching()) (void)Threads->runOnGameThread(Ctx, StartAgain, nullptr);
	Asked.store(wanted);
	return true;
}

auto BeltPlaceFor(D2RL::UnitHandle player, std::uint64_t game, std::uint32_t code, std::uint32_t& slot) noexcept -> bool {
	const Kind kind = KindOf(code);
	if (kind == Kind::None || !Watching() || Mind.game != game || Dirty || InTheWay.load() || !Under.empty()) return false;   // Dirty: the belt changed, the next look comes first
	try {
		Look look;
		if (!LookAt(player, false, look)) return false;
		std::vector<bool> taken(look.slots, false);
		for (const auto& t : look.belt) if (SlotOf(t) < look.slots) taken[SlotOf(t)] = true;
		for (const bool missing : {true, false}) {   // first where a potion was used, then any column of this kind that is not full
			for (std::uint32_t c = 0; c < Columns; ++c) {
				const Column& m = Mind.columns[c];
				if (m.kind != kind || (missing && m.count >= m.target)) continue;
				for (slot = c; slot < look.slots; slot += Columns) if (!taken[slot]) return true;
			}
		}
	} catch (...) {
	}
	return false;
}

auto BeltKnown(std::uint64_t game) noexcept -> bool { return Watching() && Mind.game == game && !Dirty && !InTheWay.load() && Under.empty(); }

auto BeltRefillStatus() -> std::string {
	if (NotReady != nullptr) return std::string("Belt Refill: off - ") + NotReady;
	return !On.load() ? "Belt Refill: off - switched off in the settings" : std::string("Belt Refill: on, from the inventory") + (CubeToo.load() ? " and the cube" : "");
}

auto BeltRefillCheck() noexcept -> bool { return Threads != nullptr && NotReady == nullptr && Threads->runOnGameThread(Ctx, CheckOnGame, nullptr) == D2RL::Threads::Result::Success; }

auto BeltRefillKeeps(D2RL::UnitHandle player, std::uint32_t code) noexcept -> bool {
	const Kind kind = KindOf(code);
	if (kind == Kind::None || !On.load() || Mind.game == 0) return false;
	try {
		Look look;
		if (!LookAt(player, false, look)) return false;
		std::uint32_t missing = 0, have = 0;
		for (const auto& c : Mind.columns) if (c.kind == kind && c.target > c.count) missing += c.target - c.count;
		for (const auto& t : look.bag) if (KindOf(t.code) == kind) ++have;
		return have <= missing;
	} catch (...) {
		return false;
	}
}
