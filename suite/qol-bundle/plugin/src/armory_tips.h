// Skorbis QoL Bundle - the item text and the effects of Perfect Items in the Armory window, for every page (ItemSpot in armory_view.h). UI thread.
//
// The text stands in the game's own tooltip: the hover part of a place (mod.js, hover()) carries the item's text from the loader, so frame, letters,
// colours, size and place on the screen are the game's. Not in that text: the lines other plugins add to a tooltip, the clicks, Ctrl (ranges) and Shift (compare).
// The "Perfect" line and both effects come from Perfect Items and follow its switches; its verdicts are the same ones (one cache).
#pragma once

#include "armory_view.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace Armory {

struct Pixels { float x = 0, y = 0, scale = 0; };   // of the window on the screen: its corner, pixels for one unit

class ItemTips {
public:
	struct Hover {   // the window: puts the hover part of a place there and gives it a text, "" = none (at.width 0 = one that waits far away goes back there). false = there is no such part
		virtual ~Hover() = default;
		virtual auto HoverText(const std::string& part, const Box& at, const std::string& text) -> bool = 0;
	};
	// With every drawing. number = a new one after every look at the items: the texts are asked for again. under = the place the pointer is on.
	// No spots (a question is up, another page) = no text and no effect at once.
	void Show(const std::vector<ItemSpot>& spots, std::uint32_t number, const std::string& under, const Pixels& window, Hover& hover);
	void Point(const std::string& under, const Box& own);                    // the pointer moved; own = the box of a text we drew ourselves, width 0 = none
	[[nodiscard]] auto Text(const std::string& part) const -> std::string;   // what the game's tooltip says at this place, "" = nothing
	[[nodiscard]] auto ByGame(const std::string& part) const -> bool;        // its hover part took that text
	void Close();                                                                             // the window is gone

private:
	struct Known { std::uint32_t number = 0, listed = 0; int perfect = -1; std::uint64_t again = 0; std::string text; };   // number, listed: the look its text is from, the last one it was in; perfect: -1 = not judged yet; again = no answer at the last try, the next one not before (NowMs)
	std::map<std::uint64_t, Known>       known_;   // by item
	struct Place { std::uint64_t unit = 0; bool game = false; std::string text; };
	std::map<std::string, Place>         on_;      // places with a text now; unit 0 = an earlier text
	std::set<std::string>                filled_;  // hover parts that have a text; they keep it while the window is closed
	Pixels                               window_;
};

}  // namespace Armory
