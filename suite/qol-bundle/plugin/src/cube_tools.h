// Skorbis QoL Bundle - Cube Tools, what its files share: cube_tools.cpp (the module, the clicks and the moves), cube_pickup.cpp (a full inventory),
// cube_only_one.cpp (the unique charms the game lets you carry only once).
#pragma once

#include "qol.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/units.h>

#include <string>
#include <vector>

namespace SkCube {

namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;

inline constexpr std::uint32_t CubeCode = Itm::MakeItemCode("box");

struct Loader {
	const D2RL::PluginContext*    context   = nullptr;
	const D2RL::InventoryService* inventory = nullptr;
	const D2RL::ItemService*      items     = nullptr;
	const D2RL::UnitService*      units     = nullptr;
};
extern Loader Use;   // set once, while the plugin loads

struct Thing {
	D2RL::UnitHandle   unit;
	std::uint32_t      code, id;
	Itm::ItemContainer container;
	std::uint32_t      width, height, traits, seed;
	std::int32_t       quantity;
	std::uint32_t      room;   // free places of a stack
};

// The player at this PC on the host's side, alive. Game thread
auto LocalPlayer(D2RL::PlayerHandle& player, D2RL::UnitHandle& unit) noexcept -> bool;
// His items in these containers, not the shared stash. false = could not be read
auto List(D2RL::UnitHandle player, std::uint32_t containers, std::vector<Thing>& out) -> bool;
auto Fits(D2RL::UnitHandle item, D2RL::UnitHandle player, Itm::ItemContainer grid) noexcept -> Inv::Result;   // Success, NoSpace, or something else = not known
void Tell(const std::string& text) noexcept;   // any thread: a line for the player

// ---- cube_only_one.cpp ----
void OnlyOneInit() noexcept;
// Game thread: the game deletes this item or its double at the next load if it is carried too: a unique item with an "only one" number, and another one with
// the same number is carried. true also when that can not be found out.
auto CarriedAlready(D2RL::PlayerHandle player, D2RL::UnitHandle owner, D2RL::UnitHandle item) -> bool;
auto OnlyOneStatus() -> std::string;           // game thread, for skcube

// ---- cube_pickup.cpp ----
auto PickupInit() noexcept -> const char*;     // nullptr = ready, else why not
void PickupListen(bool on) noexcept;
auto PickupStatus() -> std::string;            // "on" / "off - <why>"
// Game thread: this item was picked up into the cube a moment ago because the inventory was full, and nobody asked for it yet. One true for each pickup.
auto PickedIntoCube(D2RL::UnitHandle item) noexcept -> bool;

}  // namespace SkCube
