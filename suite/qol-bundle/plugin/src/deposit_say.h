// Skorbis QoL Bundle - what Deposit says on the screen after a run. Header only, for the offline tests too.
// Each sentence gets its own line there. Nothing is said that nobody knows: after a move without an answer the item may be in the stash or not.
#pragma once

#include <string>

namespace SkDeposit {

inline constexpr const char* Stopped = "Something is wrong with the counts. Deposit is off until you start the game again, the log has the numbers.";
inline constexpr const char* NoAnswer = "No answer from the game for one item. Look if it is in the stash.";
inline constexpr const char* YouLeft  = "You left the game while an item was on its way. Look if it is in the stash.";
inline constexpr const char* Refused  = "The game refused one item. Look if it is in your hand.";

struct Outcome {
	int         moved = 0, full = 0, unread = 0;   // unread = nobody can say if there is room: the tabs could not be read
	bool        wrong = false;                     // the stash does not hold what it must
	const char* look = nullptr;                    // NoAnswer, YouLeft, Refused: where the last item is now is not known
	const char* stopped = nullptr;                 // why it ended before the last item; nothing was sent for that one
};

inline auto Things(int n) -> std::string { return std::to_string(n) + (n == 1 ? " item" : " items"); }

inline auto Text(const Outcome& o) -> std::string {
	if (o.wrong) return Stopped;
	std::string say = o.moved > 0 ? Things(o.moved) + " put into the stash." : o.look != nullptr ? "" : "Nothing put into the stash.";
	const auto  add = [&say](const std::string& sentence) { say += (say.empty() ? "" : " ") + sentence; };
	if (o.look != nullptr) add(o.look);
	if (o.full > 0) add("No room for " + Things(o.full) + ".");
	if (o.unread > 0) add("The stash could not be read, so " + Things(o.unread) + (o.unread == 1 ? " stays where it is." : " stay where they are."));
	if (o.moved == 0 && o.look == nullptr && o.full == 0 && o.unread == 0 && o.stopped != nullptr) say.back() = ':', say += std::string(" ") + o.stopped + ".";
	return say;
}

}  // namespace SkDeposit
