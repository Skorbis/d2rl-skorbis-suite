// Skorbis QoL Bundle - Lock: what its two files share. item_lock.cpp has the modes and the refusals, item_lock_button.cpp the button.
#pragma once

#include "qol.h"

#include <cstdint>
#include <string>

namespace SkLock {

// also the numbers in the saved value: 1 = worn gear, 2 = charms
enum Mode : std::uint32_t { Open = 0, Gear = 1, Charms = 2, All = 3 };

inline constexpr const char* Sect = "item_lock";

auto On() noexcept -> bool;               // ready + switched on, any thread
auto Now() noexcept -> Mode;              // UI thread: the mode of the character that plays now, Open without a game or switched off
auto NextMode(const char* source) noexcept -> bool;             // UI thread: one step on, false = no character to keep it for
auto SetMode(Mode mode, const char* source) noexcept -> bool;   // UI thread
auto ShiftHeld() noexcept -> bool;        // UI thread

void ButtonInit(const D2RL::PluginContext* context) noexcept;
void ButtonRefresh() noexcept;            // the settings or the mode changed, any thread
auto ButtonStatus() -> std::string;
auto ButtonPoint(float& x, float& y) noexcept -> bool;   // UI thread: the middle of the button on the screen, false = not to be seen

}  // namespace SkLock
