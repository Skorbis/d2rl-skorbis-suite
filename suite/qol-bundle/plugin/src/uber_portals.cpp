// Skorbis QoL Bundle - Uber Portals ([uber_portals], on at first): the portals to the Pandemonium areas, Uber Tristram and the Colossal Summit, opened with the
// Horadric Cube in Harrogath, stand together in a group and not on top of each other.
//
// The game puts such a portal on the nearest free ground beside the player, so several of them opened from the stash without a step make one heap. Our wrap
// around the function that makes a portal (0x432CE0) gives it another place: only for the red portal with one of these five destinations, only when
// the game's place is too near to a portal that stands there. All else goes through untouched, also the portal to the Cow Level
// and one to the Colossal Summit in another town.
// Why no SDK way: the loader's events for the cube can not choose a place, its openPortal does not tell the game which areas are open already, and
// nothing moves an object that is there.
//
// The place: a map of the free ground round the player, walked from where he stands (portal_place.h), and on it the next free place of the grid
// the game itself has for the town portals of several players: so blue and red ones stand together. Away from there the grid lies round the nearest portal. No such place is free: the nearest spot that is beside every other portal on the screen, some steps from the player and from everything he may want to click (stash, waypoint). So he can always get there. No such
// spot, or the loader does not answer: the game's own place. The game takes no portal at our place: it is asked again with its own.
// The loader's event for the cube comes before the game looks for the recipe. There we look round and choose, the wrap only uses what was chosen: inside
// the recipe the loader's services do not know the game's player (seen in the game).
// Multiplayer: the host decides, for every player of the game. As a guest it does nothing.
#include "qol.h"
#include "function_wrap.h"
#include "game_call.h"
#include "portal_place.h"
#include "settings_model.h"
#include "timed_states.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/world.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace {

namespace Act = D2RL::ItemInteractions;
namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;
namespace Unt = D2RL::Units;
namespace Wor = D2RL::World;

constexpr const char*   Sect       = "uber_portals";
constexpr std::uint32_t Harrogath  = 109;             // levels.txt
constexpr std::uint32_t FirstUber  = 133, LastUber = 137;   // Matron's Den, Forgotten Sands, Furnace of Pain, Uber Tristram, Colossal Summit
constexpr std::uint32_t TownPortal = 59, RedPortal = 60;    // objects.txt
constexpr std::uint32_t FewestItems = 3;
// Where the game puts the first town portal of the players in Harrogath (measured; the entry of the town's map is 95, 20 from its corner), the next ones go
// round it. Our portals leave this one spot free and stand beside it. Another map of the town (a mod): then this is a spot like any other.
constexpr SkPlace::Spot TownSpot {5098, 5023};
// cubemain.txt, the recipes with op 28 that open these portals: the keys, the organs, the five from the Ancients
constexpr std::uint32_t Openers[][5] = {
	{Itm::MakeItemCode("pk1"), Itm::MakeItemCode("pk2"), Itm::MakeItemCode("pk3")}, {Itm::MakeItemCode("dhn"), Itm::MakeItemCode("bey"), Itm::MakeItemCode("mbr")},
	{Itm::MakeItemCode("ua1"), Itm::MakeItemCode("ua2"), Itm::MakeItemCode("ua3"), Itm::MakeItemCode("ua4"), Itm::MakeItemCode("ua5")}};

const D2RL::PluginContext*   Ctx   = nullptr;
const D2RL::WorldService*    World = nullptr;
const D2RL::MutationService* Mut   = nullptr;
const D2RL::ItemInteractionService* Actions = nullptr;
const D2RL::InventoryService*       Inventory = nullptr;

std::string      NotReady = "Not started";   // empty = the loader has what it needs
std::string      WrapOff;                    // why the wrap is not there
std::atomic_bool On {false};
std::atomic_int  Wrapped {0};                // 0 = not tried yet, 1 = there, -1 = refused
std::mutex       LastLock;
std::string      Last = "none opened yet";
D2RL::Mutations::TransactionHandle Transaction = D2RL::Mutations::InvalidTransactionHandle;
Act::ListenerHandle                Listener    = Act::InvalidHandle;

void Log(const std::string& text) noexcept { Ctx->LogInfo(("Uber Portals: " + text).c_str()); }
auto Text(const SkPlace::Spot& at) -> std::string { return std::to_string(at.x) + ", " + std::to_string(at.y); }
void SetLast(const std::string& text) {
	Log(text + ".");
	const std::lock_guard<std::mutex> guard(LastLock);
	Last = text;
}

// ---- the game (D2R 3.4.95032) ---------------------------------------------------------------------------------------------------------------------
// (game, player, active room, x, y, destination level, out: the portal, class, 1 = no search for free ground, 1 = also from the wilderness) -> 1 = made.
// On 0 nothing is left standing. The room only has to be near the place: the game looks up the right one from there.
constexpr std::uint64_t PortalRva = 0x432CE0;
constexpr std::uint8_t  PortalBytes[] {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x68, 0x20, 0x56, 0x57, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48,
	0x83, 0xEC, 0x50, 0x45, 0x8B, 0xF9, 0x49, 0x8B, 0xF8, 0x4C, 0x8B, 0xF2, 0x48, 0x8B, 0xE9, 0x48,
	0x85, 0xC9, 0x75, 0x11, 0x88, 0x48, 0x08, 0x48, 0x8D, 0x48, 0x08, 0xE8, 0x40, 0xF3, 0xFF, 0xFF};
using PortalFn = std::uint64_t(__fastcall*)(void* game, void* player, void* room, std::int32_t x, std::int32_t y, std::uint32_t level, void** out, std::uint32_t cls, std::int32_t exact, std::int32_t anywhere);
std::atomic<PortalFn> Next {nullptr};

// ---- a better place; host's game thread -----------------------------------------------------------------------------------------------------------
using SkPlace::Spot;
struct Around { std::vector<Spot> portals, things; };
struct Seen { std::vector<Unt::UnitInfo> all; bool full = true; };
auto __cdecl OnObject(const D2RL::PluginContext*, const Unt::UnitInfo* info, void* user) noexcept -> Unt::Visit {
	auto& seen = *static_cast<Seen*>(user);
	try {
		if (info->levelId == Harrogath) seen.all.push_back(*info);
	} catch (...) {
		seen.full = false;
	}
	return Unt::Visit::Continue;
}
auto LookAround(Around& around) -> bool {
	Unt::UnitQuery query {};
	query.structSize = Unt::UnitQuerySize;
	query.kindMask   = Unt::KindObject;
	query.classId    = Unt::InvalidUnitId;
	query.owner      = query.center = D2RL::InvalidUnitHandle;
	Seen seen;
	if (SkStates::Units->forEachUnit(Ctx, &query, OnObject, &seen, nullptr) != Unt::Result::Success || !seen.full) return false;
	for (const auto& one : seen.all) {
		const Spot at {static_cast<std::int32_t>(one.x), static_cast<std::int32_t>(one.y)};
		if (one.identity.classId == TownPortal || one.identity.classId == RedPortal) { around.portals.push_back(at); continue; }
		Wor::ObjectInfo object {};
		object.structSize = Wor::ObjectInfoSize;
		if (World->getObjectInfo(Ctx, SkStates::HandleOf(one.identity), &object) == Wor::Result::Success && object.operateFunction != 0) around.things.push_back(at);
	}
	return true;
}

// the game's own search for a dropped thing: 0 = answer, -1 = nothing free there, else the loader's error (portal_place.h)
auto Ask(const Spot& point, std::uint32_t size, Spot& answer) noexcept -> int {
	const Wor::Point at {point.x, point.y};
	Wor::Point       found {};
	const auto       said = World->findFreeTile(Ctx, Harrogath, &at, size, &found);
	answer = {found.x, found.y};
	return said == Wor::Result::Success ? 0 : said == Wor::Result::NotFound ? -1 : static_cast<int>(said);
}

// The ground seen right after the last portal, at a quiet moment of the game thread: used when the loader does not answer during the event for the cube.
struct { std::uint64_t game = 0; Spot from {}; std::vector<SkPlace::Ground> looks; } Quiet;   // host's game thread only
void __cdecl LookQuiet(const D2RL::PluginContext*, void*) noexcept {
	try {
		Unt::SessionInfo session {};
		Quiet.looks.clear();
		if (!On.load() || !SkStates::Hosted(session) || session.generation != Quiet.game) return;
		for (const int reach : SkPlace::Reaches) Quiet.looks.push_back(SkPlace::Look(Quiet.from, reach, Ask));
	} catch (...) {
		Quiet.looks.clear();
	}
}

// What the event for the cube found out, for the portals of this one command. Host's game thread only, so plain values.
struct Plan {
	DWORD       thread = 0;   // 0 = nothing
	bool        found = false;
	int         refused = 0;      // the loader's error, when it does not answer questions about the ground during the event
	std::uint64_t game = 0;
	Spot        me {}, at {};
	std::vector<Spot> portals;
	std::string text = "the loader said nothing about the cube before";
} Ahead;

auto LookAhead(D2RL::UnitHandle player) -> Plan {
	Plan             plan;
	Unt::SessionInfo session {};
	Unt::UnitInfo    info {};
	plan.thread = GetCurrentThreadId();
	if (!SkStates::Hosted(session)) { plan.text = "this PC is not the host"; return plan; }
	if (!SkStates::Info(player, info)) { plan.text = "the loader did not know the player"; return plan; }
	if (info.levelId != Harrogath) { plan.text = "not in Harrogath"; return plan; }
	plan.me = {static_cast<std::int32_t>(info.x), static_cast<std::int32_t>(info.y)};
	Around around;
	if (!LookAround(around)) { plan.text = "the loader gave no list of the objects"; return plan; }
	plan.game = session.generation;
	if (Spot any {}; (plan.refused = (std::max)(0, Ask(plan.me, SkPlace::Size, any))) != 0) Log("no answer about the ground during the event for the cube (" + std::to_string(plan.refused) + "), it is looked at after each portal.");
	std::erase_if(around.portals, [&](const Spot& one) { return SkPlace::Far(one, plan.me) > 2 * SkPlace::Reaches[1]; });
	std::string places;
	for (const Spot& one : around.portals) places += (places.empty() ? "" : " and ") + Text(one);
	Spot middle = TownSpot;
	if (SkPlace::Far(TownSpot, plan.me) <= SkPlace::Reaches[0]) around.portals.push_back(TownSpot);
	else if (!around.portals.empty()) middle = *std::min_element(around.portals.begin(), around.portals.end(), [&](const Spot& a, const Spot& b) { return SkPlace::Far(a, plan.me) < SkPlace::Far(b, plan.me); });
	if (around.portals.empty()) { plan.text = "no other portal is there"; return plan; }   // most of the time, away from the place of the town portals: nothing more to do
	plan.portals = around.portals;
	const auto  start = NowMs();
	std::string numbers;
	for (std::size_t i = 0; i < std::size(SkPlace::Reaches) && !plan.found; ++i) {
		SkPlace::Ground ground = SkPlace::Search(plan.me, SkPlace::Reaches[i], Ask, middle, around.portals, around.things, plan.at, plan.found);
		numbers = SkPlace::Numbers(ground);
		if (ground.error != 0 && ground.spots.empty() && Quiet.game == plan.game && Quiet.looks.size() > i && SkPlace::Far(Quiet.from, plan.me) <= 2) {
			ground = Quiet.looks[i];
			numbers += "; seen after the last portal: " + SkPlace::Numbers(ground);
			plan.found = SkPlace::ChooseGrouped(ground, plan.me, middle, around.portals, around.things, SkPlace::Reaches[i], plan.at) > 0 || SkPlace::Choose(ground, plan.me, around.portals, around.things, plan.at);
		}
	}
	plan.text = (plan.found ? "" : "no better one, ") + (places.empty() ? "no portal" : "portals at " + places) + " and " + std::to_string(around.things.size()) + " thing(s) there, player at "
		+ Text(plan.me) + ", ground: " + numbers + ", " + std::to_string(NowMs() - start) + " ms";
	return plan;
}

// Does the cube hold what opens one of these portals? All other recipes shall not wait for a search. Not readable = yes
auto __cdecl OnCubeItem(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* user) noexcept -> Inv::IterationAction {
	auto& codes = *static_cast<std::vector<std::uint32_t>*>(user);
	try {
		codes.push_back(item->code);
	} catch (...) {
		return Inv::IterationAction::Stop;
	}
	return Inv::IterationAction::Continue;
}
auto OpensPortal(D2RL::UnitHandle player, std::uint32_t count) -> bool {
	std::vector<std::uint32_t> codes;
	if (Inventory->forEachItemOfUnit(Ctx, player, Itm::ContainerBit(Itm::ItemContainer::Cube), OnCubeItem, &codes, nullptr) != Inv::Result::Success || codes.size() < count) return true;
	return std::any_of(std::begin(Openers), std::end(Openers), [&](const auto& all) {
		return std::all_of(std::begin(all), std::end(all), [&](std::uint32_t code) { return code == 0 || std::find(codes.begin(), codes.end(), code) != codes.end(); });
	});
}

// a player presses Transmute, the game has not looked for the recipe yet
void __cdecl OnCube(const D2RL::PluginContext*, Act::CubeEvent* event, void*) noexcept {
	try {
		Ahead = {};
		if (event != nullptr && On.load(std::memory_order_relaxed) && event->itemCount >= FewestItems) {
			if (OpensPortal(event->player, event->itemCount)) Ahead = LookAhead(event->player);
			else Ahead.text = "the cube did not hold the keys, the organs or the five of the Ancients";   // another mod's recipe
		}
	} catch (...) {
		Ahead.thread = 0;
	}
}

// false = the game's own place stays
auto Better(std::uint32_t level, Spot& place) -> bool {
	const std::string name = "portal to area " + std::to_string(level) + ": ", own = "the game's place " + Text(place) + ", ";
	const Plan plan = std::move(Ahead);
	Ahead = {};   // one command, one portal
	if (plan.refused != 0) {
		Quiet.game = plan.game;
		Quiet.from = plan.me;
		(void)Threads->runOnGameThread(Ctx, LookQuiet, nullptr);
	}
	if (plan.thread != GetCurrentThreadId()) { SetLast(name + own + (plan.thread == 0 ? plan.text : "the loader told about the cube on another thread")); return false; }
	if (!plan.found) { SetLast(name + own + plan.text); return false; }
	if (SkPlace::BesideAll(place, plan.portals, SkPlace::Rooms.front())) { SetLast(name + own + "no other portal is in the way"); return false; }
	SetLast(name + Text(plan.at) + " instead of " + Text(place) + ", " + plan.text);
	place = plan.at;
	return true;
}

auto __fastcall MakePortal(void* game, void* player, void* room, std::int32_t x, std::int32_t y, std::uint32_t level, void** out, std::uint32_t cls, std::int32_t exact, std::int32_t anywhere) noexcept -> std::uint64_t {
	const auto next = SkWrap::Original(Next);
	if (next == nullptr) return 0;
	if (On.load(std::memory_order_relaxed) && cls == RedPortal && level >= FirstUber && level <= LastUber && player != nullptr && room != nullptr) {
		try {
			Spot place {x, y};
			if (Better(level, place)) {
				if (const auto made = next(game, player, room, place.x, place.y, level, out, cls, exact, anywhere); static_cast<std::uint32_t>(made) != 0) return made;
				SetLast("portal to area " + std::to_string(level) + ": the game took no portal at " + Text(place) + ", so its own place");
			}
		} catch (...) {
		}
	}
	return next(game, player, room, x, y, level, out, cls, exact, anywhere);
}

auto Install() -> bool {   // once: when the module is on for the first time
	if (Wrapped.load() != 0) return Wrapped.load() > 0;
	Wrapped.store(-1);
	void* next = nullptr;
	if (!SkCall::May(Ctx, PortalRva, PortalBytes)) WrapOff = SkCall::Reason(Ctx, PortalRva, PortalBytes, sizeof(PortalBytes));
	else if (const char* why = SkWrap::Put(Ctx, Mut, PortalRva, reinterpret_cast<void*>(MakePortal), 0, Transaction, next); why != nullptr) WrapOff = why;
	else {
		Next.store(reinterpret_cast<PortalFn>(next), std::memory_order_release);
		Act::CubeListener cube {};
		cube.structSize = Act::CubeListenerSize;
		cube.callback   = OnCube;
		if (Actions->registerCubeListener(Ctx, &cube, &Listener) == Act::Result::Success) {
			Wrapped.store(1);
			return true;
		}
		Listener = Act::InvalidHandle;   // the wrap stays, but it changes nothing without the event
		WrapOff  = "the loader refused the listener for the cube";
	}
	Log("off - " + WrapOff + ".");
	return false;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("The portals to Matron's Den, Forgotten Sands, Furnace of"),
		X("Pain, Uber Tristram and the Colossal Summit that you open"),
		X("in Harrogath stand together in a group, also when you open"),
		X("them all from the stash without a step. All other portals"),
		X("stay as they are."),
		X("In multiplayer the host needs it; then it counts for all."),
	};
}
auto Note() -> const char* { return !NotReady.empty() ? NotReady.c_str() : Wrapped.load() < 0 ? "Does not work with this game or D2RLoader version" : nullptr; }

}  // namespace

void UberPortalsSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Uber Portals",
		.desc = "They do not stand on top of each other",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto UberPortalsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	try {
		if (!SkStates::Init(context) || !D2RL::HasUnitServiceField(SkStates::Units, D2RL::UnitServiceWithNativeUnitFieldEnd)
			|| context->QueryService(&World) != D2RL::ServiceQueryResult::Success || !D2RL::HasWorldServiceField(World, D2RL::WorldServiceGetObjectInfoFieldEnd)
			|| context->QueryService(&Actions) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemInteractionServiceField(Actions, D2RL::ItemInteractionServiceCubeFieldEnd)
			|| context->QueryService(&Inventory) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServiceUnitItemsFieldEnd)
			|| context->QueryService(&Mut) != D2RL::ServiceQueryResult::Success || !D2RL::HasMutationServiceField(Mut, D2RL::MutationServiceRevertTransactionFieldEnd)) {
			NotReady = "Needs D2RLoader 1.4.2 or newer";
			return false;
		}
		NotReady.clear();
	} catch (...) {
		return false;
	}
	UberPortalsRefresh();
	return true;
}

void UberPortalsRefresh() noexcept {
	if (!NotReady.empty()) return;
	try {
		const bool on = CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true);
		On.store(on && Install());
	} catch (...) {
		On.store(false);
	}
}

void UberPortalsUnload() noexcept {
	On.store(false);
	if (Actions != nullptr && Listener != Act::InvalidHandle) (void)Actions->unregisterListener(Ctx, Listener);
	Listener = Act::InvalidHandle;
	SkWrap::Remove(Ctx, Mut, Transaction);
}

auto UberPortalsStatus() -> std::string {
	const std::string name = "Uber Portals: ";
	if (!NotReady.empty()) return name + "off - " + NotReady;
	if (Wrapped.load() < 0) return name + "off - " + WrapOff;
	if (!On.load()) return name + "off";
	const std::lock_guard<std::mutex> guard(LastLock);
	return name + "on, " + Last;
}
