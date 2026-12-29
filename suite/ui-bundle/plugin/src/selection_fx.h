// Skorbis UI Bundle - the "found item" effects of Stash Navigation (selection_fx.cpp; ported from Unique OC's Stash Page Grid
// 0.5.39 with credit - see the file head).
#pragma once

#include <cstdint>

#include <D2RLPlugin/api.h>

#include "bundle.h"
#include "settings_model.h"

enum class SelFxStyle : int { Orbit = 0, Starlight = 1, Embers = 2 };

struct SelFxBox {
	SelFxStyle    style = SelFxStyle::Orbit;
	SkorbisColour colour = ColourBlue;               // ColourOwn: own
	SkModel::Colour own;
	float         l = 0, t = 0, r = 0, b = 0;        // the found item's cells, overlay pixels
	float         gl = 0, gt = 0, gr = 0, gb = 0;    // the stash grid (clip + room for the embers)
	std::uint64_t elapsedMs = 0;                     // since the item was marked
	float         speed = 1.f;                       // Options "Effect speed"
};

// call from an overlay frame callback (its canvas, its thread)
void SelFxPaint(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay, D2RL::Overlay::CanvasHandle canvas, const SelFxBox& box) noexcept;
// the faint still frame on every OTHER matching item (overlay pixels of the item's cells)
void SelFxMatchFrame(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay, D2RL::Overlay::CanvasHandle canvas, float l, float t, float r, float b) noexcept;
