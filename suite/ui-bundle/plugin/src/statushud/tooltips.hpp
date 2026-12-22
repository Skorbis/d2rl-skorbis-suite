// Status HUD - hover text of a slot (tooltips.cpp).
#pragma once

#include "status_hud.h"
#include "display_bus.hpp"

#include <cstdint>
#include <string>

namespace BuffPanel::Systems::BuffHud {
// UI thread. now = current game frame, total = full length of the current cast in game frames (0 = unknown).
std::string BuildTooltip(const Core::BuffDisplayEntry& entry, std::uint32_t now, bool hasClock, std::uint32_t total);
}  // namespace BuffPanel::Systems::BuffHud
