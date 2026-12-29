// Skorbis QoL Bundle - the item text and the effects of Perfect Items in the Armory window (see armory_tips.h).

#include "armory_tips.h"
#include "armory.h"
#include "qol.h"

namespace Armory {

namespace {

auto OnScreen(const Box& at, const Pixels& window) -> PerfectSpot {
	const float x = window.x + static_cast<float>(at.x) * window.scale, y = window.y + static_cast<float>(at.y) * window.scale;
	return {x, y, x + static_cast<float>(at.width) * window.scale, y + static_cast<float>(at.height) * window.scale};
}

}  // namespace

void ItemTips::Show(const std::vector<ItemSpot>& spots, std::uint32_t number, const std::string& under, const Pixels& window, Hover& hover) {
	int budget = 2, fresh = 24;   // new verdicts in one go, each builds four texts; texts in one go: all of the page Gear, many charms take turns. The next drawing is 0.1 s away
	const auto look = [&](const ItemSpot& spot, bool now) -> Known& {
		Known& k = known_[spot.unit];
		k.listed = number;
		if (k.number != number && (now || fresh-- > 0)) {   // until its turn it keeps the text it has
			k.number  = number;
			k.text    = TextOf(spot.unit);
			k.perfect = k.text.empty() ? 0 : PerfectOf(spot.unit, false);
			k.again   = 0;
		}
		if (k.perfect < 0 && (now || (NowMs() >= k.again && budget-- > 0))) {
			k.perfect = PerfectOf(spot.unit, true);
			k.again   = NowMs() + 500;
		}
		return k;
	};
	for (const auto& spot : spots) if (spot.unit != 0 && spot.part == under) (void)look(spot, true);

	const std::string        line = PerfectLine();
	std::vector<PerfectSpot> perfect;
	std::set<std::string>    filled;
	on_.clear();
	for (const auto& spot : spots) {
		const Known  none;
		const Known& k    = spot.unit != 0 ? look(spot, false) : none;
		const bool   live = !k.text.empty();
		if (!live && spot.earlier.empty()) continue;   // the game has not read it yet, or it is gone: our own box shows its name
		std::string text = live ? GameTip(k.text, k.perfect == 1 ? line : "", spot.place) : GameTip(spot.earlier, "", spot.earlierPlace);
		const bool  game = hover.HoverText(spot.part, spot.at, text);
		if (game) filled.insert(spot.part);
		on_[spot.part] = {live ? spot.unit : 0, game, std::move(text)};
		if (!spot.picture || k.perfect != 1) continue;
		perfect.push_back(OnScreen(spot.at, window));
		perfect.back().seed = static_cast<std::uint32_t>(spot.unit * 2654435761U);
		perfect.back().worn = spot.worn;
	}
	for (const auto& part : filled_) if (filled.count(part) == 0 && !hover.HoverText(part, {}, "")) filled.insert(part);   // later again
	filled_ = std::move(filled);
	for (auto it = known_.begin(); it != known_.end();) it = !spots.empty() && it->second.listed != number ? known_.erase(it) : std::next(it);
	window_ = window;
	PerfectWindow(perfect);
}

void ItemTips::Point(const std::string& under, const Box& own) {
	const auto at = on_.find(under);
	const auto it = at != on_.end() ? known_.find(at->second.unit) : known_.end();
	PerfectWindowTip(at != on_.end() || own.width > 0, it != known_.end() && it->second.perfect == 1, own.width > 0 ? OnScreen(own, window_) : PerfectSpot {});
}

auto ItemTips::Text(const std::string& part) const -> std::string {
	const auto at = on_.find(part);
	return at != on_.end() ? at->second.text : "";
}

auto ItemTips::ByGame(const std::string& part) const -> bool {
	const auto at = on_.find(part);
	return at != on_.end() && at->second.game;
}

void ItemTips::Close() {
	known_.clear();
	on_.clear();
	PerfectWindow({});
	PerfectWindowTip(false, false);
}

}  // namespace Armory
