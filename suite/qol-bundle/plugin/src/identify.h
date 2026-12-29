// Skorbis QoL Bundle - Identify All, what its files share: mass_identify.cpp (the work), identify_button.cpp (the button), identify_game.cpp (what the
// game does besides when an item is identified), identify_notice.cpp (the answer on the screen when a window lies over the chat).
#pragma once

#include "qol.h"

#include <D2RLPlugin/widgets.h>

#include <vector>

// ---- identify_game.cpp ----
struct Identified { D2RL::ItemHandle item; std::uint32_t flags; };   // flags = the item's before it was identified
void IdentifyGameInit(const D2RL::PluginContext* context) noexcept;   // looks at the game's code
auto IdentifyGameStatus() -> std::string;                      // "on" / "off - <why>"
// Host's game thread, right after the loader identified these items: the Chronicle and, if asked, the sound. Each item once.
void IdentifyGameFinish(D2RL::PlayerHandle player, const std::vector<Identified>& items, bool sound) noexcept;

// ---- identify_button.cpp ----
auto IdentifyButtonPlace(D2RL::Widgets::ScreenRect& rect) noexcept -> bool;   // UI thread: where the button is on the screen now, false = nowhere

// ---- identify_notice.cpp ----
void IdentifyNoticeInit(const D2RL::PluginContext* context) noexcept;
void IdentifyNoticeUnload() noexcept;
auto IdentifyNotice(const std::string& text) noexcept -> bool;   // UI thread: false = the chat can be seen, or nothing can be drawn
auto NoticeAtMouse(const std::string& text) noexcept -> bool;   // the same beside the mouse: the answer to a click on a button that is somewhere else
