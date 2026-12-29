// Skorbis QoL Bundle - the places of our buttons in the inventory without the UI Bundle (with it: the slots the player picks, first_places.h).
// There are four, two on each side of the gold. Identify All, Deposit, Stash Anywhere and the Lock have one of their own; the Armory and the Charm Inventory
// stand where one of those four has no button. No game: tests/charm_page_tests.cpp.
#pragma once

#include <array>

namespace SkOwnPlaces {

inline constexpr int Identify = 126, Deposit = 256, Stash = 812, Lock = 942;   // x in the inventory window

struct Shown { bool identify = false, deposit = false, stash = false, lock = false, armory = false, charms = false; };   // which buttons the settings want
struct Flexible { int armory = 0, charms = 0; };                                                                     // 0 = no room: the key still works
constexpr auto Of(const Shown& s) noexcept -> Flexible {
	std::array<int, 4> free {};
	int                n = 0;
	if (!s.lock) free[static_cast<std::size_t>(n++)] = Lock;
	if (!s.deposit) free[static_cast<std::size_t>(n++)] = Deposit;
	if (!s.stash) free[static_cast<std::size_t>(n++)] = Stash;
	if (!s.identify) free[static_cast<std::size_t>(n++)] = Identify;
	Flexible out;
	int      used = 0;
	if (s.armory && used < n) out.armory = free[static_cast<std::size_t>(used++)];
	if (s.charms && used < n) out.charms = free[static_cast<std::size_t>(used++)];
	return out;
}

}  // namespace SkOwnPlaces
