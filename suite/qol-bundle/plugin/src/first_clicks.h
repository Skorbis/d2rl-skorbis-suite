// Skorbis QoL Bundle - the clicks and the wheel we look at before the game's windows do. D2RLoader gives a plugin 4 input listeners at most, so these
// modules share one, with the buttons and sticks of the controller for the Armory window. The other ones: player_input.cpp and the Armory window
// (sk_input.cpp), which comes before this one.
#pragma once

#include <D2RLPlugin/input.h>

enum class FirstClicksOf : unsigned { StashUpgrade, CubeTools, Tome, Wheel, Pad, Row, Count };   // in this order; Wheel gets the wheel and no button, the others no wheel;
                                                                                              // Pad and Row get the controller and nothing of the mouse, the others nothing of the controller

using FirstClickFn = D2RL::Input::InputEventResult(__cdecl*)(const D2RL::PluginContext* context, D2RL::Input::InputEvent* event, void* userData) noexcept;

// Every button, down, up and cancel (Pad: also repeat and the sticks); Consume = the game and the modules behind it do not get it. nullptr = no more. false = the loader took no listener
auto FirstClicks(const D2RL::PluginContext* context, FirstClicksOf who, FirstClickFn callback) noexcept -> bool;
