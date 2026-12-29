// Skorbis Safeguards Bundle - the buttons Vault, stash and Armory at the bottom of the window "Vault". vault_row.cpp = the other bundle and the stash,
// vault_window.cpp = the window. UI thread.
#pragma once

#include "window_row.h"

namespace Vault {

void RowInit(const D2RL::PluginContext* context) noexcept;        // once every plugin is loaded
void RowUnload() noexcept;
auto RowStart() noexcept -> SkWindowRow::Start;                    // the stash that is open now, or where the open Armory was opened
auto RowStill(const SkWindowRow::Start& start) noexcept -> bool;   // he came from a stash and still stands there
auto RowChest(const SkWindowRow::Start& start) noexcept -> bool;   // a stash can be opened: the chest is there
auto RowBack(const SkWindowRow::Start& start) noexcept -> bool;    // opens it, after this window has closed
auto RowArmory() noexcept -> bool;                                 // the Armory can be opened
auto RowArmoryPad() noexcept -> bool;                              // with a controller: it has a window for it, and the row over the stash is the QoL Bundle's
auto RowToArmory(const SkWindowRow::Start& start) noexcept -> bool;

// the window, for the Armory: vault_window.cpp
auto __cdecl RowWindowOn() noexcept -> bool;
auto __cdecl RowWindowStart(SkWindowRow::Start* start) noexcept -> bool;
auto __cdecl RowWindowOpen(const SkWindowRow::Start* start) noexcept -> bool;

}  // namespace Vault

void VaultWindowRow(const char* part) noexcept;                    // UI thread: a click on one of the three (vault_button.cpp)
auto VaultButtonPlaces() noexcept -> SkWindowRow::Places;          // as on the stash
