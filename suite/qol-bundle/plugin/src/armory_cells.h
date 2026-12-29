// Skorbis QoL Bundle - Armory: which cells of the inventory, the stash pages and the charm page are taken, while a plan is made (see armory_plan.h).
// No game in here.
#pragma once

#include "armory_plan.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <utility>

namespace Armory {

class Cells {
public:
	Cells(const std::vector<Grid>& grids, const std::vector<Item>& items) : grids_(grids) {
		for (std::size_t g = 0; g < grids_.size(); ++g) {
			used_.emplace_back(static_cast<std::size_t>(grids_[g].width) * static_cast<std::size_t>(grids_[g].height), static_cast<unsigned char>(0));
			free_.push_back(grids_[g].width * grids_[g].height);
			index_[{grids_[g].where, grids_[g].page}] = g;
			none_.push_back(0);
		}
		for (const auto& item : items) Set(item.spot, item.width, item.height, true);
	}
	Cells(const Cells& base, const std::vector<Item>& more) : Cells(base) { for (const auto& item : more) Set(item.spot, item.width, item.height, true); }
	void Set(const Spot& spot, int w, int h, bool on) { Mark(spot, w, h, Taken, on); }
	// Held cells: nothing takes them (Room), though they are free. For the charms that come back.
	void Hold(const Spot& spot, int w, int h) { Mark(spot, w, h, Held, true); held_.push_back({spot, w, h}); }
	void HoldNothing() {
		for (const auto& one : held_) Mark(one.spot, one.w, one.h, Held, false);
		held_.clear();
	}

	auto Fits(const Spot& spot, int w, int h, bool alsoHeld = false) const -> bool {
		const auto it = index_.find({spot.where, spot.page});
		return it != index_.end() && Fits(it->second, spot.x, spot.y, w, h, alsoHeld ? Taken : Taken | Held);
	}
	auto Room(const std::vector<Grid>& in, int w, int h, Spot& spot) const -> bool {   // the first free place, page by page
		for (const auto& grid : in) {
			const auto it = index_.find({grid.where, grid.page});
			const std::uint64_t size = w < 8 && h < 8 ? 1ULL << (w * 8 + h) : 0;
			if (it == index_.end() || free_[it->second] < w * h || (none_[it->second] & size) != 0) continue;
			for (int y = 0; y + h <= grid.height; ++y)
				for (int x = 0; x + w <= grid.width; ++x)
					if (Fits(it->second, x, y, w, h, Taken | Held)) { spot = {grid.where, grid.page, x, y}; return true; }
			none_[it->second] |= size;
		}
		return false;
	}

private:
	static constexpr unsigned char Taken = 1, Held = 2;
	auto At(std::size_t g, int x, int y) const -> std::size_t { return static_cast<std::size_t>(y) * static_cast<std::size_t>(grids_[g].width) + static_cast<std::size_t>(x); }
	auto Fits(std::size_t g, int x, int y, int w, int h, int no) const -> bool {
		if (x < 0 || y < 0 || x + w > grids_[g].width || y + h > grids_[g].height) return false;
		for (int b = y; b < y + h; ++b) for (int a = x; a < x + w; ++a) if ((used_[g][At(g, a, b)] & no) != 0) return false;
		return true;
	}
	void Mark(const Spot& spot, int w, int h, unsigned char what, bool on) {
		const auto it = index_.find({spot.where, spot.page});
		if (it == index_.end()) return;
		const std::size_t g = it->second;
		if (!on) none_[g] = 0;
		for (int y = (std::max)(0, spot.y); y < (std::min)(grids_[g].height, spot.y + h); ++y)
			for (int x = (std::max)(0, spot.x); x < (std::min)(grids_[g].width, spot.x + w); ++x) {
				auto& cell = used_[g][At(g, x, y)];
				if (what == Taken && ((cell & Taken) != 0) != on) free_[g] += on ? -1 : 1;
				cell = static_cast<unsigned char>(on ? cell | what : cell & ~what);
			}
	}
	struct Rect { Spot spot; int w, h; };
	std::vector<Rect>                             held_;
	std::vector<Grid>                             grids_;
	std::vector<std::vector<unsigned char>>       used_;
	std::vector<int>                              free_;
	mutable std::vector<std::uint64_t>            none_;   // of each page: these sizes found no room, and nothing got free since. Many full pages are asked again and again
	std::map<std::pair<Where, int>, std::size_t>  index_;
};

}  // namespace Armory
