// Skorbis QoL Bundle - Potion Pickup ([potion_pickup], on at first): potions on the ground near you go into the belt, rejuvenation potions into the
// inventory too when the belt has no place for them.
//
// Which column: the rule of Belt Refill (BeltPlaceFor in belt_refill.cpp), also while that is off. A potion goes to a column of its kind that is not full;
// an empty column stays empty, also one the player emptied by hand. No place = the potion is not touched at all, so nothing is tried again and again
// and the character never says that he can not carry it.
// The loader picks the item up on the host as a click does, but straight to the place we name (ItemService::pickUpGroundItem). The way to the item must be
// free, no wall between. The cursor is not used, and the game's option for picking up gold does not matter; the loader's auto pickup listener would
// hang on that option, and the game would choose the place.
// The UI thread looks what the player can see (the Loot Filter is a question for his side) and which windows are open, five times a second; the host does
// something only when that list is not empty. A potion the player put on the ground himself is left alone until the game ends.
// How that is known: a potion that was in a belt, a bag or a hand before can only lie there because a player put it down; what a monster or a chest drops never
// was. The notice about a drop from the hand names no place it came from, so the host also looks into the hand of the player at every frame.
// Single player and the host of a TCP/IP game, for the host's own character. As a guest nothing happens.
// The idea: RuffnecKk's potion-auto-pickup (MIT, see CREDITS.md). Our own code.
#include "qol.h"
#include "settings_model.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

namespace Act = D2RL::ItemInteractions;
namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;
namespace Unt = D2RL::Units;

constexpr const char*   Sect        = "potion_pickup";
constexpr std::uint32_t LookEvery   = 200;    // ms, UI thread
constexpr std::uint32_t HostEvery   = 3;      // frames, the game runs 25 a second; at most one potion each time. The hand is looked at every frame
constexpr std::uint64_t Fresh       = 700;    // ms, an older list is not used any more
constexpr std::uint64_t WaitRefused = 1000;   // ms until a potion that could not be taken is tried again
constexpr std::size_t   MostSeen    = 64;
constexpr int           LeastYards = 3, MostYards = 10;   // 3 yards = 4 subtiles, the reach of a click and of the game's gold pickup

struct Potion { std::uint32_t code; const char* key; const char* label; const char* def; bool rejuvenation; };
constexpr std::array<Potion, 12> Potions {{
	{Itm::MakeItemCode("hp1"), "healing_minor", "Minor Healing", "false", false},     {Itm::MakeItemCode("hp2"), "healing_light", "Light Healing", "false", false},
	{Itm::MakeItemCode("hp3"), "healing_normal", "Healing", "false", false},          {Itm::MakeItemCode("hp4"), "healing_greater", "Greater Healing", "true", false},
	{Itm::MakeItemCode("hp5"), "healing_super", "Super Healing", "true", false},      {Itm::MakeItemCode("mp1"), "mana_minor", "Minor Mana", "false", false},
	{Itm::MakeItemCode("mp2"), "mana_light", "Light Mana", "false", false},           {Itm::MakeItemCode("mp3"), "mana_normal", "Mana", "false", false},
	{Itm::MakeItemCode("mp4"), "mana_greater", "Greater Mana", "true", false},        {Itm::MakeItemCode("mp5"), "mana_super", "Super Mana", "true", false},
	{Itm::MakeItemCode("rvs"), "rejuvenation", "Rejuvenation", "true", true},         {Itm::MakeItemCode("rvl"), "rejuvenation_full", "Full Rejuvenation", "true", true},
}};
auto Index(std::uint32_t code) noexcept -> int {
	for (std::size_t i = 0; i < Potions.size(); ++i) if (Potions[i].code == code) return static_cast<int>(i);
	return -1;
}

const D2RL::PluginContext*          Ctx       = nullptr;
const D2RL::InventoryService*       Inventory = nullptr;
const D2RL::ItemService*            ItemSvc   = nullptr;
const D2RL::UnitService*            Units     = nullptr;
const D2RL::ItemInteractionService* Actions   = nullptr;

const char*                   NotReady = "Not started";   // nullptr = the loader has everything
std::atomic_bool              On {false};
D2RL::Threads::CallbackHandle Frames = D2RL::Threads::InvalidCallbackHandle;   // there only while it is on
std::atomic_uint              Taken {0};

// the settings
std::atomic_uint Wanted {0};   // one bit per potion
std::atomic_bool ToBag {true};
std::atomic_uint Reach {4};    // subtiles

// ---- UI thread: what lies near and is shown -----------------------------------------------------------------------------------------------------
std::mutex                 SeenLock;
std::vector<std::uint32_t> Seen;             // unit ids, the same on both sides
std::atomic<std::uint64_t> SeenAt {0};       // 0 = nothing to do
bool                       Looking = false;  // the next look is on its way

struct Near { std::uint32_t reach = 0; float x = 0, y = 0; std::vector<std::uint32_t> ids; };
auto Apart(float x1, float y1, float x2, float y2) noexcept -> float { return std::hypot(x1 - x2, y1 - y2); }
auto Wants(std::uint32_t code) noexcept -> bool {
	const int i = Index(code);
	return i >= 0 && (Wanted.load() >> i & 1U) != 0;
}

auto __cdecl OnSeen(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* userData) noexcept -> Inv::IterationAction {
	auto& near = *static_cast<Near*>(userData);
	if (item->container != Itm::ItemContainer::Ground || !Wants(item->code)
		|| Apart(static_cast<float>(item->x), static_cast<float>(item->y), near.x, near.y) > static_cast<float>(near.reach + 2) || !LootShown(item->runtimeId)) return Inv::IterationAction::Continue;   // 2 more: he walks
	try {
		near.ids.push_back(item->runtimeId);
	} catch (...) {
		return Inv::IterationAction::Stop;
	}
	return near.ids.size() < MostSeen ? Inv::IterationAction::Continue : Inv::IterationAction::Stop;
}

// a window in which the player moves things himself, a talk or a menu: hands off
auto WindowOpen() noexcept -> bool {
	using P = D2RL::Panels::StockPanel;
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success || state.mode != D2RL::Panels::UiMode::Game
		|| (state.flags & (D2RL::Panels::UiNpcDialogOpen | D2RL::Panels::UiPauseMenuOpen)) != 0) return true;
	for (const P panel : {P::Stash, P::Vendor, P::Trade, P::HoradricCube, P::Imbue, P::ScrollOfInifuss}) if ((state.openStockPanels >> static_cast<std::uint32_t>(panel) & 1) != 0) return true;
	return false;
}

auto Host() noexcept -> bool {
	Unt::SessionInfo session {};
	session.structSize = Unt::SessionInfoSize;
	return Units->getSessionInfo(Ctx, &session) == Unt::Result::Success && (session.role == Unt::SessionRole::SinglePlayer || session.role == Unt::SessionRole::MultiplayerHost);
}

void LookNow() {
	Near near;
	near.reach = Reach.load();
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
	Unt::UnitInfo      me {};
	me.structSize = Unt::UnitInfoSize;
	if (Host() && !WindowOpen() && Units->getLocalPlayer(Ctx, &unit) == Unt::Result::Success && Units->getUnitInfo(Ctx, unit, &me) == Unt::Result::Success
		&& (me.flags & Unt::UnitDeadOrDying) == 0 && Inventory->getLocalPlayer(Ctx, &player) == Inv::Result::Success) {
		near.x = static_cast<float>(me.x);
		near.y = static_cast<float>(me.y);
		(void)Inventory->forEachGroundItem(Ctx, player, nullptr, OnSeen, &near);
	}
	const std::lock_guard<std::mutex> hold(SeenLock);
	SeenAt.store(near.ids.empty() ? 0 : NowMs());
	Seen = std::move(near.ids);
}

void __cdecl Look(const D2RL::PluginContext*, void*) noexcept {
	Looking = false;
	if (!On.load()) {   // the end of the chain; switched on again it starts anew
		SeenAt.store(0);
		return;
	}
	try {
		LookNow();
	} catch (...) {
		SeenAt.store(0);
	}
	Looking = Threads->runOnUiThreadAfter(Ctx, LookEvery, Look, nullptr) == D2RL::Threads::Result::Success;
}

// ---- game thread: the host picks them up ----------------------------------------------------------------------------------------------------------
std::uint64_t                                       Game = 0;
std::unordered_set<D2RL::UnitHandle>                His;       // potions a player had: on the ground = put there by him
D2RL::ItemHandle                                    InHand = D2RL::InvalidItemHandle;
std::unordered_map<D2RL::UnitHandle, std::uint64_t> NotBefore;

struct Lying { D2RL::ItemHandle item; D2RL::UnitHandle unit; std::uint32_t code; float x, y, far; };
struct Search { const std::vector<std::uint32_t>* ids; std::vector<Lying> found; };
auto __cdecl OnLying(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* userData) noexcept -> Inv::IterationAction {
	auto& search = *static_cast<Search*>(userData);
	if (item->container != Itm::ItemContainer::Ground || std::find(search.ids->begin(), search.ids->end(), item->runtimeId) == search.ids->end() || !Wants(item->code)) return Inv::IterationAction::Continue;
	try {
		search.found.push_back({item->handle, item->unit, item->code, static_cast<float>(item->x), static_cast<float>(item->y), 0});
	} catch (...) {
		return Inv::IterationAction::Stop;
	}
	return search.found.size() < search.ids->size() ? Inv::IterationAction::Continue : Inv::IterationAction::Stop;
}

// a free place for it, asked before anything is tried
auto PlaceFor(D2RL::UnitHandle owner, const Lying& lying, Itm::ItemPlace& place) noexcept -> bool {
	place            = {};
	place.structSize = Itm::ItemPlaceSize;
	place.owner      = owner;
	place.placement  = Itm::Placement::Exact;
	place.container  = Itm::ItemContainer::Belt;
	Itm::ItemPlace free {};
	free.structSize = Itm::ItemPlaceSize;
	if (std::uint32_t slot = 0; BeltPlaceFor(owner, Game, lying.code, slot)) {
		place.x = slot;
		return Inventory->findPlacement(Ctx, lying.unit, &place, &free) == Inv::Result::Success;
	}
	const int i = Index(lying.code);
	if (i < 0 || !Potions[static_cast<std::size_t>(i)].rejuvenation || !ToBag.load() || !BeltKnown(Game)) return false;
	place.container = Itm::ItemContainer::Inventory;
	place.placement = Itm::Placement::Automatic;
	if (Inventory->findPlacement(Ctx, lying.unit, &place, &free) != Inv::Result::Success) return false;
	place = free;
	return true;
}

// true = it was picked up
auto Take(D2RL::PlayerHandle player, const Lying& lying, const Itm::ItemPlace& place, std::uint64_t now) -> bool {
	const Itm::GroundPickupRequest request {.structSize = Itm::GroundPickupRequestSize, .flags = 0, .player = player, .item = lying.item,
		.placement = Itm::GroundPickupPlacement::Place, .maxDistance = Reach.load(), .place = place};
	Itm::GroundPickupResult result {};
	result.structSize = Itm::GroundPickupResultSize;
	const auto        r    = ItemSvc->pickUpGroundItem(Ctx, &request, &result);
	const std::string name = Potions[static_cast<std::size_t>(Index(lying.code))].label;
	if (r == Itm::Result::Success) {
		Taken.fetch_add(1);
		Ctx->LogInfo(("Potion Pickup: " + name + (place.container == Itm::ItemContainer::Belt ? " -> belt, column " + std::to_string(place.x % 4 + 1) : std::string(" -> inventory")) + ".").c_str());
		return true;
	}
	NotBefore[lying.unit] = now + WaitRefused;
	// too far or a wall between: he only has to walk on
	if (result.refusal != Itm::GroundPickupRefusal::TooFar && result.refusal != Itm::GroundPickupRefusal::Blocked)
		Ctx->LogInfo(("Potion Pickup: " + name + " stays on the ground (result " + std::to_string(static_cast<unsigned>(r)) + ", " + std::to_string(static_cast<unsigned>(result.refusal)) + ").").c_str());
	return false;
}

// what the player has in his hand now; he takes it out of the belt or the bag at least one frame before it lies on the ground
void LookAtHand() {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle   item   = D2RL::InvalidItemHandle;
	if (Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success || Inventory->getCursorItem(Ctx, player, &item) != Inv::Result::Success) item = D2RL::InvalidItemHandle;
	if (item == InHand) return;
	InHand = item;
	Itm::ItemInfo info {};
	info.structSize = Itm::ItemInfoSize;
	if (item != D2RL::InvalidItemHandle && ItemSvc->getItemInfo(Ctx, item, &info) == Itm::Result::Success && Index(info.code) >= 0) (void)His.insert(info.unit);
}

void __cdecl OnHostFrame(const D2RL::PluginContext*, const D2RL::Threads::HostFrameEvent* event, void*) noexcept {
	if (event == nullptr || !On.load()) return;
	if (event->generation != Game) {   // a new game: the old handles are gone with the old one
		Game = event->generation;
		His.clear();
		NotBefore.clear();
		InHand = D2RL::InvalidItemHandle;
	}
	try {
		LookAtHand();
	} catch (...) {
	}
	if (event->frame % HostEvery != 0) return;
	const std::uint64_t now = NowMs(), at = SeenAt.load();
	if (at == 0 || now > at + Fresh) return;
	try {
		std::vector<std::uint32_t> ids;
		{
			const std::lock_guard<std::mutex> hold(SeenLock);
			ids = Seen;
		}
		std::erase_if(NotBefore, [&](const auto& one) { return now >= one.second; });
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;   // the host's own character, never a guest's
		D2RL::UnitHandle   owner  = D2RL::InvalidUnitHandle;
		Unt::UnitInfo      me {};
		me.structSize = Unt::UnitInfoSize;
		if (ids.empty() || Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success || Units->handleFromPlayer(Ctx, player, &owner) != Unt::Result::Success
			|| Units->getUnitInfo(Ctx, owner, &me) != Unt::Result::Success || (me.flags & Unt::UnitDeadOrDying) != 0) return;
		Search search {&ids, {}};
		if (Inventory->forEachGroundItem(Ctx, player, nullptr, OnLying, &search) != Inv::Result::Success) return;
		for (auto& one : search.found) one.far = Apart(one.x, one.y, static_cast<float>(me.x), static_cast<float>(me.y));
		std::sort(search.found.begin(), search.found.end(), [](const Lying& a, const Lying& b) { return a.far < b.far; });
		for (const auto& one : search.found) {
			Itm::ItemPlace place {};
			if (one.far > static_cast<float>(Reach.load()) || His.contains(one.unit) || NotBefore.contains(one.unit) || !PlaceFor(owner, one, place)) continue;
			if (Take(player, one, place, now)) return;   // the belt is another one now, the next one follows in a moment
		}
	} catch (...) {
	}
}

// game thread: every change of a potion that a player has or had. A drop from a monster or a chest has neither a player's place before nor after it
void __cdecl OnItemChange(const D2RL::PluginContext*, const Act::ItemChangeEvent* event, void*) noexcept {
	if (event == nullptr || !On.load() || Index(event->code) < 0) return;
	try {
		const auto his = [](const Itm::ItemPlace& place) { return place.container != Itm::ItemContainer::Unknown && place.container != Itm::ItemContainer::Ground; };
		if (event->player != D2RL::InvalidUnitHandle && (his(event->from) || his(event->to))) (void)His.insert(event->item);
	} catch (...) {
	}
}

// ---- settings, start ---------------------------------------------------------------------------------------------------------------------------------
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Item> v {
		X("Potions near you go into the belt by themselves, to a column"),
		X("that has potions of the same kind and is not full. An empty"),
		X("column stays empty: put one potion into it to start it."),
		X("What you drop yourself and what your Loot Filter hides stays"),
		X("on the ground. More than comfort: it makes the game easier."),
		N("Range in yards", Sect, "range", "3", LeastYards, MostYards, 1, U::Int),
		X("3 = as far as a click and the game's gold pickup reach."),
		B("Rejuvenation also into the inventory", Sect, "rejuvenation_inventory", "true"),
		X("When the belt has no place for them."),
		H("Which potions"),
	};
	for (const auto& p : Potions) v.push_back(B(p.label, Sect, p.key, p.def));
	v.push_back(X("Your own games only: as a guest nothing is picked up."));
	return v;
}
auto Note() -> const char* { return NotReady; }

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	using Q = D2RL::ServiceQueryResult;
	if (!D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRunOnUiThreadAfterFieldEnd) || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd)
		|| context->QueryService(&Inventory) != Q::Success || !D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServicePlacesFieldEnd)
		|| context->QueryService(&ItemSvc) != Q::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceGroundPickupFieldEnd)
		|| context->QueryService(&Units) != Q::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetSessionInfoFieldEnd)
		|| context->QueryService(&Actions) != Q::Success || !D2RL::HasItemInteractionServiceField(Actions, D2RL::ItemInteractionServiceItemChangeFieldEnd)) return "Needs D2RLoader 1.4.2 or newer";
	Act::ItemChangeListener listener {};
	listener.structSize = Act::ItemChangeListenerSize;
	listener.callback   = OnItemChange;
	listener.kindMask   = (1U << static_cast<std::uint32_t>(Act::ItemChangeKind::PickedUp)) | (1U << static_cast<std::uint32_t>(Act::ItemChangeKind::Dropped)) | (1U << static_cast<std::uint32_t>(Act::ItemChangeKind::Moved))
		| (1U << static_cast<std::uint32_t>(Act::ItemChangeKind::Bought)) | (1U << static_cast<std::uint32_t>(Act::ItemChangeKind::Deposited)) | (1U << static_cast<std::uint32_t>(Act::ItemChangeKind::Withdrawn));
	listener.sideMask   = 1U << static_cast<std::uint32_t>(Act::ItemSide::Host);
	Act::ListenerHandle handle = Act::InvalidHandle;
	return Actions->registerItemChangeListener(context, &listener, &handle) == Act::Result::Success ? nullptr : "D2RLoader did not take its listener";
}

void Frame(bool on) noexcept {
	if (on == (Frames != D2RL::Threads::InvalidCallbackHandle)) return;
	if (!on) {
		(void)Threads->unregisterCallback(Ctx, Frames);
		Frames = D2RL::Threads::InvalidCallbackHandle;
		return;
	}
	D2RL::Threads::HostFrameCallbackRegistration frame {};
	frame.structSize  = D2RL::Threads::HostFrameCallbackRegistrationSize;
	frame.everyFrames = 1;
	frame.callback    = OnHostFrame;
	if (Threads->registerHostFrameCallback(Ctx, &frame, &Frames) == D2RL::Threads::Result::Success) return;
	Frames = D2RL::Threads::InvalidCallbackHandle;
	Ctx->LogInfo("Potion Pickup: off - D2RLoader did not take its callback.");
}

}  // namespace

void PotionPickupSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Potion Pickup",
		.desc = "Picks up potions near you into the belt",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto PotionPickupInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	NotReady = WhyNot(context);
	if (NotReady == nullptr && !BeltWatch(false)) NotReady = "Needs D2RLoader 1.4.2 or newer";
	if (NotReady != nullptr) return false;
	PotionPickupRefresh();
	return true;
}

void PotionPickupRefresh() noexcept {
	if (NotReady != nullptr) return;
	std::uint32_t wanted = 0;
	for (std::size_t i = 0; i < Potions.size(); ++i) if (CfgBool(Sect, Potions[i].key, Potions[i].def[0] == 't')) wanted |= 1U << i;
	Wanted.store(wanted);
	ToBag.store(CfgBool(Sect, "rejuvenation_inventory", true));
	Reach.store(static_cast<std::uint32_t>(std::clamp(static_cast<int>(CfgFloat(Sect, "range", LeastYards)), LeastYards, MostYards) * 3 / 2));   // a yard = 1.5 subtiles
	const bool on = CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true);
	(void)BeltWatch(on);
	On.store(on);
	Frame(on);
	if (on && !Looking) Looking = Threads->runOnUiThreadAfter(Ctx, LookEvery, Look, nullptr) == D2RL::Threads::Result::Success;
}

void PotionPickupUnload() noexcept {
	On.store(false);
	if (NotReady != nullptr) return;
	Frame(false);
	NotReady = "Not started";
}

auto PotionPickupStatus() -> std::string {
	if (NotReady != nullptr) return std::string("Potion Pickup: off - ") + NotReady;
	if (!On.load()) return "Potion Pickup: off";
	if (Frames == D2RL::Threads::InvalidCallbackHandle) return "Potion Pickup: off - D2RLoader did not take its callback";
	int kinds = 0;
	for (std::uint32_t w = Wanted.load(); w != 0; w &= w - 1) ++kinds;
	return "Potion Pickup: on, " + std::to_string(kinds) + " kinds of potions, " + std::to_string(Taken.load()) + " picked up";
}
