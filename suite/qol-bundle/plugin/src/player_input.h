// Skorbis QoL Bundle - does the player at this PC steer his character himself right now? The game sends walk and run commands of its own too (a door he clicked before the
// loading screen, Dodge and Evade), so a command alone says nothing.
#pragma once

#include <cstdint>
#include <string>

#include <D2RLPlugin/api.h>

auto PlayerInputInit(const D2RL::PluginContext* context) noexcept -> bool;   // the first call does it; false = this loader can not tell
void PlayerInputUnload() noexcept;
void PlayerInputLook() noexcept;                                // game thread, every frame while somebody asks: the controller, and what was let go
// Any thread. since = NowMs() of the arrival. "" = no. What counts: a mouse button or a key the game's windows did not take, or the left stick, pressed since then and within the
// last moment, or still held. One that was down before the arrival counts only when it is still down a second later.
auto PlayerInputNow(std::uint64_t since) -> std::string;
