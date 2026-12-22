// Status HUD - shared declarations of the module's parts (tracker.cpp, renderer.cpp, status_hud.cpp).
#pragma once

#include "../bundle.h"

#include <string>

namespace BuffPanel::Systems::BuffTracker {
[[nodiscard]] bool Initialize(const D2RL::PluginContext* context) noexcept;
void Shutdown() noexcept;
auto TrackerStatus() noexcept -> std::string;   // one line for skstatus
}  // namespace BuffPanel::Systems::BuffTracker

namespace BuffPanel::Systems::BuffHud {
[[nodiscard]] bool Initialize(const D2RL::PluginContext* context) noexcept;
void Shutdown() noexcept;
void ReloadSettings() noexcept;   // UI thread: Options > Extensions Apply
}  // namespace BuffPanel::Systems::BuffHud
