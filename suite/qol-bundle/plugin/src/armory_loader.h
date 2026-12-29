// Skorbis QoL Bundle - Armory: what the loader's answers and places mean for the plan (armory_plan.h). Types of the SDK only, no call, so the offline tests
// read it too. The one place for it: armory.cpp and armory_page.cpp both go by this.
#pragma once

#include "armory_plan.h"

#include <D2RLPlugin/item.h>

#include <cstdint>

namespace Armory {

// The answers of executeExistingItemTransaction that come from checking and planning it (its text in item.h): nothing has moved then. All others can come from the
// middle of it: Unavailable ("could not be prepared, verified, applied or restored"), CallbackFault (even after it is done), Busy ("can happen after decisions
// have run"), and numbers we do not know.
inline auto AnswerOf(D2RL::Items::Result r) -> Answer {
	using IR = D2RL::Items::Result;
	switch (r) {
	case IR::Success: return Answer::Done;
	case IR::NoSpace: case IR::Conflict: case IR::InsufficientQuantity: case IR::Unsupported: case IR::NotFound: case IR::PolicyRejected: case IR::InvalidArgument:
	case IR::OwnerInactive: case IR::OwnerMismatch: case IR::StaleHandle: case IR::NotAuthoritative: return Answer::Refused;
	default: return Answer::NotSure;
	}
}

// The game's places 4 and 5 are the hands in use and 11 and 12 the other weapon set, whichever that is (seen in the game 2026-12-27). A build means
// weapon set I with 4 and 5 and set II with 11 and 12, always: this turns one into the other, both ways. set = the weapon set in use, 0 or 1.
inline auto HandOf(int body, int set) -> int { return set != 1 ? body : body == 4 || body == 5 ? body + 7 : body == 11 || body == 12 ? body - 7 : body; }

inline auto SpotOf(const D2RL::Items::ItemInfo& info, int set) -> Spot {
	using C = D2RL::Items::ItemContainer;
	switch (info.container) {
	case C::Equipment:     return {Where::Body, 0, HandOf(static_cast<int>(info.bodyLocation), set), 0};
	case C::Inventory:     return {Where::Inventory, 0, info.x, info.y};
	case C::Cube:          return {Where::Cube, 0, info.x, info.y};
	case C::PersonalStash: return {Where::Personal, 0, info.x, info.y};
	case C::SharedStash:   return info.sharedStashPage == UINT32_MAX ? Spot {} : Spot {Where::Shared, static_cast<int>(info.sharedStashPage), info.x, info.y};
	case C::CustomPage:    return {Where::Page, 0, info.x, info.y};   // always, also when the page can not be changed now: its charms are not lost
	default:               return {};
	}
}

// The game's own mark on a worn piece that is too heavy: it gives nothing. In the hands that are not in use it says nothing.
inline auto IsRed(const D2RL::Items::ItemInfo& info) -> bool { return info.container == D2RL::Items::ItemContainer::Equipment && (info.nativeFlags & D2RL::Items::ItemFlagNoEquip) != 0; }

inline auto IsBroken(const D2RL::Items::ItemInfo& info) -> bool {
	return (info.nativeFlags & D2RL::Items::ItemFlagBroken) != 0 || ((info.traits & D2RL::Items::ItemTraitUsesDurability) != 0 && info.maximumDurability > 0 && info.durability <= 0);
}

// One item of the look after a step. false = it is in a socket: it goes with its item and has no place of its own.
inline auto SeenOf(const D2RL::Items::ItemInfo& info, int set, Seen& out) -> bool {
	if (info.container == D2RL::Items::ItemContainer::Socket) return false;
	out = {info.unit, info.code, info.generationSeed, SpotOf(info, set), info.container != D2RL::Items::ItemContainer::Unknown,
	       info.container == D2RL::Items::ItemContainer::Belt && (info.x >= 4 || info.y > 0), IsRed(info) && !IsBroken(info) && info.bodyLocation < 11};
	return true;
}

}  // namespace Armory
