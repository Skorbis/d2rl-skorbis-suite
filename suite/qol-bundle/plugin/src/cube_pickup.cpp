// Skorbis QoL Bundle - Cube Tools, part 3: the inventory is full, so an item from the ground goes into the Horadric Cube. SDK only.
//
// A click on an item sends the game's command 0x16 to the host: 17 bytes, opcode, item id, x, y, 1 = into the inventory (the game's screen sends 0,
// into the hand, while the inventory window is open: that is left alone). We look at it before the game does (NetworkService::wrapClientCommandSet):
//   the game has a place for the item (inventory, a stack, an empty body slot), or it is one we leave out    -> the game does it as always
//   it has none, and the cube has room                                                                       -> the loader picks it up into the cube
//   a unique charm of which only one may be carried, and he has one (cube_only_one.cpp)                       -> the game does it, he gets a line
//   the cube refuses it too                                                                                  -> the game does it: it stays on the ground
// "I can't carry any more" comes from the game's own pickup on the host when it finds no place. So it is never said when the item went into the cube.
//
// One item, one step of the loader (ItemService::pickUpGroundItem): the item itself goes from the ground to the cube, nothing is made or destroyed.
// D2RLoader says that an action of a plugin sends the same notice as the game's. On that notice (item picked up) Identify at pickup takes an item in the
// cube too, and Auto deposit asks PickedIntoCube. Potions never come here, so Belt Refill misses nothing.
// Only the player at this PC, single player or host. A guest's commands arrive at the host's PC: they are left alone, and a guest's own PC gets no call.
// The idea: cube-overflow by Wild Healer (its description only). Our own code.

#include "cube_tools.h"

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/panels.h>

#include <algorithm>
#include <atomic>
#include <cstring>

namespace {

using namespace SkCube;
namespace Net = D2RL::Network;

#pragma pack(push, 1)
struct PickUp { std::uint8_t opcode; std::uint32_t item, x, y, intoInventory; };   // as the game's client builds it (0xFA180 on D2R 3.4.95032)
#pragma pack(pop)
static_assert(sizeof(PickUp) == 0x11);

// Never into the cube: the items with a quest in the game's tables (the cube is one of them), gold, and what belongs in the belt or in a tome.
constexpr std::uint32_t NotThese[] = {
	Itm::MakeItemCode("d33"), Itm::MakeItemCode("g33"), Itm::MakeItemCode("leg"), Itm::MakeItemCode("hdm"), Itm::MakeItemCode("hfh"), Itm::MakeItemCode("hst"),
	Itm::MakeItemCode("msf"), Itm::MakeItemCode("qf1"), Itm::MakeItemCode("qf2"), Itm::MakeItemCode("vip"), Itm::MakeItemCode("bks"), Itm::MakeItemCode("bkd"),
	Itm::MakeItemCode("luv"), Itm::MakeItemCode("xyz"), Itm::MakeItemCode("j34"), Itm::MakeItemCode("g34"), Itm::MakeItemCode("bbb"), CubeCode,
	Itm::MakeItemCode("tr1"), Itm::MakeItemCode("mss"), Itm::MakeItemCode("ass"), Itm::MakeItemCode("qey"), Itm::MakeItemCode("qhr"), Itm::MakeItemCode("qbr"),
	Itm::MakeItemCode("ice"), Itm::MakeItemCode("tr2"),
	Itm::MakeItemCode("gld"), Itm::MakeItemCode("tsc"), Itm::MakeItemCode("isc"), Itm::MakeItemCode("0sc"),
	Itm::MakeItemCode("hp1"), Itm::MakeItemCode("hp2"), Itm::MakeItemCode("hp3"), Itm::MakeItemCode("hp4"), Itm::MakeItemCode("hp5"),
	Itm::MakeItemCode("mp1"), Itm::MakeItemCode("mp2"), Itm::MakeItemCode("mp3"), Itm::MakeItemCode("mp4"), Itm::MakeItemCode("mp5"),
	Itm::MakeItemCode("rvs"), Itm::MakeItemCode("rvl"), Itm::MakeItemCode("vps"), Itm::MakeItemCode("yps"), Itm::MakeItemCode("wms"),
	Itm::MakeItemCode("hpo"), Itm::MakeItemCode("mpo"), Itm::MakeItemCode("hpf"), Itm::MakeItemCode("mpf"),
	Itm::MakeItemCode("rps"), Itm::MakeItemCode("rpl"), Itm::MakeItemCode("bps"), Itm::MakeItemCode("bpl"), Itm::MakeItemCode("hrb"),
};

const D2RL::NetworkService*     Network  = nullptr;
Net::ClientCommandWrapperHandle Wrapper  = Net::InvalidClientCommandWrapperHandle;   // there only while it is switched on
const char*                     NotReady = "not started";
std::atomic_uint                Taken {0};

// game thread
struct Went { D2RL::UnitHandle unit; std::uint64_t at; };
std::vector<Went>             Fresh;       // went into the cube, not asked for yet; counts for a short time only, later the player may have moved it himself
constexpr std::uint64_t       FreshMs = 3000;
std::uint64_t                 Told = 0;    // the game that had its line

// a window in which an item in the cube more would be in the way: the cube itself (the next Transmute would count it), the stash, a trade
auto WindowInTheWay() noexcept -> bool {
	using P = D2RL::Panels::StockPanel;
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (Panels->getUiState(Use.context, &state) != D2RL::Panels::Result::Success) return true;
	for (const P panel : {P::HoradricCube, P::Stash, P::Trade, P::Vendor, P::Imbue, P::ScrollOfInifuss})
		if ((state.openStockPanels & (1ULL << static_cast<std::uint32_t>(panel))) != 0) return true;
	return (state.flags & D2RL::Panels::UiNpcDialogOpen) != 0;
}

// Would the game put it on the body? It does that with an identified item for an empty slot. Hands and rings: only when both are empty, else an item for
// one hand would never go into the cube while a weapon for two hands is worn.
auto BodyHasPlace(const Itm::ItemInfo& item, D2RL::PlayerHandle player, D2RL::UnitHandle unit) noexcept -> bool {
	if ((item.stateFlags & Itm::ItemStateIdentified) == 0) return false;
	std::uint64_t mask = 0;
	if (Use.items->getAllowedBodyLocations(Use.context, item.unit, unit, &mask) != Itm::Result::Success) return true;   // not known: the game decides
	const auto empty = [&](std::uint32_t place) {
		D2RL::ItemHandle worn = D2RL::InvalidItemHandle;
		return Use.inventory->getEquippedItem(Use.context, player, place, &worn) == Inv::Result::NotFound;
	};
	for (std::uint32_t place = 1; place <= 10; ++place) {   // 4 + 5 = the hands, 6 + 7 = the rings
		if ((mask & (1ULL << place)) == 0 || !empty(place)) continue;
		if (place < 4 || place > 7 || empty(place ^ 1U)) return true;
	}
	return false;
}

// true = the item lies in the cube now
auto IntoCube(const Net::ClientCommandRequest& request, std::uint32_t id) -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle   local  = D2RL::InvalidUnitHandle, sender = D2RL::InvalidUnitHandle, unit = D2RL::InvalidUnitHandle;
	if (!LocalPlayer(player, local) || Use.units->handleFromPlayer(Use.context, request.player, &sender) != D2RL::Units::Result::Success || sender != local) return false;
	const auto who = D2RL::Units::Identity(D2RL::Lifecycle::UnitType::Item, id);
	Itm::ItemInfo item {};
	item.structSize = Itm::ItemInfoSize;
	if (Use.units->handleFromIdentity(Use.context, &who, &unit) != D2RL::Units::Result::Success || Use.items->getItemInfoForUnit(Use.context, unit, &item) != Itm::Result::Success
		|| item.container != Itm::ItemContainer::Ground || std::find(std::begin(NotThese), std::end(NotThese), item.code) != std::end(NotThese)) return false;
	if (Fits(unit, local, Itm::ItemContainer::Inventory) != Inv::Result::NoSpace || WindowInTheWay()) return false;
	D2RL::ItemHandle hand = D2RL::InvalidItemHandle;
	if (Use.inventory->getCursorItem(Use.context, player, &hand) != Inv::Result::NotFound) return false;   // the game takes nothing then
	std::vector<Thing> have;
	if (!List(local, Itm::ContainerBit(Itm::ItemContainer::Inventory) | Itm::ContainerBit(Itm::ItemContainer::Equipment), have)) return false;
	if (std::none_of(have.begin(), have.end(), [](const Thing& t) { return t.code == CubeCode && t.container == Itm::ItemContainer::Inventory; })) return false;
	// arrows, bolts, keys, tomes: the game fills the stack that is there first
	if ((item.traits & Itm::ItemTraitStackable) != 0 && std::any_of(have.begin(), have.end(), [&](const Thing& t) { return t.code == item.code && t.room > 0; })) return false;
	if (BodyHasPlace(item, player, local) || Fits(unit, local, Itm::ItemContainer::Cube) != Inv::Result::Success) return false;

	Itm::GroundPickupRequest pick {};
	pick.structSize = Itm::GroundPickupRequestSize;
	pick.player     = player;
	pick.placement  = Itm::GroundPickupPlacement::Place;   // maxDistance 0 = 4, as near as the game wants it for a click
	pick.place.structSize = Itm::ItemPlaceSize;
	pick.place.owner      = local;
	pick.place.container  = Itm::ItemContainer::Cube;
	pick.place.placement  = Itm::Placement::Automatic;
	if (Use.units->toItemHandle(Use.context, unit, &pick.item) != D2RL::Units::Result::Success) return false;
	if (CarriedAlready(player, local, unit)) {
		Tell("You can carry only one of this kind: it does not go into the Horadric Cube.");
		return false;
	}
	// before the pickup: its notice may come during the call
	const std::uint64_t now = NowMs();
	std::erase_if(Fresh, [&](const Went& w) { return now - w.at > FreshMs; });
	Fresh.push_back({unit, now});
	Itm::GroundPickupResult got {};
	got.structSize = Itm::GroundPickupResultSize;
	const auto r = Use.items->pickUpGroundItem(Use.context, &pick, &got);
	if (r == Itm::Result::Success) return true;
	std::erase_if(Fresh, [&](const Went& w) { return w.unit == unit; });
	Use.context->LogInfo(("Cube Tools: a pickup into the cube was refused (result " + std::to_string(static_cast<unsigned>(r)) + ", reason " + std::to_string(static_cast<unsigned>(got.refusal)) + "), the game decides.").c_str());
	return false;
}

// Host's game thread, before the game's own pickup
auto __cdecl OnPickUp(const D2RL::PluginContext*, const Net::ClientCommandRequest* request, void*) noexcept -> Net::ClientCommandOutcome {
	using Out = Net::ClientCommandOutcome;
	PickUp command {};
	if (request == nullptr || request->bytes == nullptr || request->size != sizeof(command)) return Out::PassThrough;
	std::memcpy(&command, request->bytes, sizeof(command));
	if (command.opcode != D2RL::ClientCommands::OperateItemOpcode || command.intoInventory == 0) return Out::PassThrough;
	try {
		if (!IntoCube(*request, command.item)) return Out::PassThrough;
	} catch (...) {
		return Out::PassThrough;   // also when it is in the cube already: then the game finds nothing on the ground and does nothing
	}
	Taken.fetch_add(1);
	try {
		Use.context->LogInfo(("Cube Tools: inventory full, item " + std::to_string(command.item) + " picked up into the cube.").c_str());
		D2RL::Units::SessionInfo session {};
		session.structSize = D2RL::Units::SessionInfoSize;
		if (Use.units->getSessionInfo(Use.context, &session) == D2RL::Units::Result::Success && session.generation != Told) {
			Told = session.generation;
			Tell("Inventory full: what you pick up goes into the Horadric Cube.");
		}
	} catch (...) {
	}
	return Out::Done;
}

}  // namespace

namespace SkCube {

auto PickupInit() noexcept -> const char* {
	NotReady = nullptr;
	if (Use.context->QueryService(&Network) != D2RL::ServiceQueryResult::Success || !D2RL::HasNetworkServiceField(Network, D2RL::NetworkServiceWrapClientCommandSetFieldEnd)
		|| !D2RL::HasItemServiceField(Use.items, D2RL::ItemServiceRequirementsFieldEnd)) NotReady = "needs D2RLoader 1.4.2 or newer";
	return NotReady;
}

void PickupListen(bool on) noexcept {
	if (NotReady != nullptr || on == (Wrapper != Net::InvalidClientCommandWrapperHandle)) return;
	if (!on) {
		(void)Network->unwrapClientCommand(Use.context, Wrapper);
		Wrapper = Net::InvalidClientCommandWrapperHandle;
		return;
	}
	Net::ClientCommandWrapperSetRegistration commands {};
	commands.structSize = Net::ClientCommandWrapperSetRegistrationSize;
	commands.priority   = -90;   // late: a command another plugin stops does not come here
	commands.opcodes    = D2RL::ClientCommands::MakeOpcodeMask(D2RL::ClientCommands::OperateItemOpcode);
	commands.callback   = OnPickUp;
	if (Network->wrapClientCommandSet(Use.context, &commands, &Wrapper) == Net::Result::Success) return;
	Wrapper = Net::InvalidClientCommandWrapperHandle;
	Use.context->LogInfo("Cube Tools: D2RLoader did not take the listener for pickups.");
}

auto PickupStatus() -> std::string {
	if (NotReady != nullptr) return std::string("off - ") + NotReady;
	return Wrapper == Net::InvalidClientCommandWrapperHandle ? "off" : "on (" + std::to_string(Taken.load()) + " so far)";
}

auto PickedIntoCube(D2RL::UnitHandle item) noexcept -> bool {
	const std::uint64_t now = NowMs();
	std::erase_if(Fresh, [&](const Went& w) { return now - w.at > FreshMs; });
	return std::erase_if(Fresh, [&](const Went& w) { return w.unit == item; }) > 0;
}

}  // namespace SkCube
