// Skorbis QoL Bundle - a click on a button of the stash that was meant for the window before it.
//
// The chest in the windows Vault and Armory leads back to the stash, and there another button stands on the same spot (at first Deposit). The second click of
// a double click on the chest would press it. So these buttons take no click in the first moment after the stash came up, whoever opened it. The hotkeys do.
// No game, no loader: tests/stash_stack_tests.cpp.
#pragma once

#include <atomic>
#include <cstdint>

namespace SkStashClick {

inline constexpr std::uint64_t Quiet = 600;   // ms; Windows counts two clicks within 500 ms as a double click

class Watch {
public:
	void See(bool open, std::uint64_t now) noexcept {   // any thread, whenever the windows are looked at
		if (open && !open_.load()) since_.store(now);
		open_.store(open);
	}
	auto Takes(std::uint64_t now) const noexcept -> bool { return open_.load() && now >= since_.load() + Quiet; }

private:
	std::atomic_bool           open_ {false};
	std::atomic<std::uint64_t> since_ {0};
};

}  // namespace SkStashClick
