// Skorbis QoL Bundle - Armory: the Charm Inventory page, read and changed by its module (charm_inventory.cpp, charms_api.h). While that is off or the page is
// somebody else's, a build has only the charms of the character inventory. The host's game thread.
#pragma once

#include "armory_plan.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>

#include <string>

namespace Armory {

void PageInit(const D2RL::PluginContext* context) noexcept;
// Fills in the parts of the State about the page and about which charms work. Its items must be there already.
void ReadPage(D2RL::UnitHandle player, State& state);
// Moves one charm to or from the page. Only a part of the hands of the plan (GameHands::MoveAll): whoever calls it looks at the items afterwards.
auto RunWithPage(D2RL::UnitHandle player, D2RL::UnitHandle item, const D2RL::Items::ItemPlace& place) -> Answer;
auto PageStatus() -> std::string;

}  // namespace Armory
