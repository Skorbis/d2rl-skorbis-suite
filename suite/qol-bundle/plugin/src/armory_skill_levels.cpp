// Skorbis QoL Bundle - the page Skills: how high the skills are with the gear and the charms of a build, as the game would show them. No SDK in here.
//
// level = own points + "+x to <skill>" + what gives a skill to any class (of the character's own skills at most 3 of those count); when that is more than
// 0, then also all skills, the class, its tree and the element. Not counted: what lasts only for a while (shrines, Battle Command).

#include "armory_plan.h"

#include <algorithm>
#include <map>
#include <set>

namespace Armory {

namespace {

#include "armory_set_skills.inc"

constexpr std::uint32_t StatClass = 83, StatAnyClass = 97, StatSkill = 107, StatElement = 126, StatAll = 127, StatTree = 188;
constexpr std::uint32_t QualitySet = 5;
constexpr std::int32_t  MostAnyClass = 3;

class Levels {
public:
	void Add(const SkillGift& gift) { sums_[{gift.stat, gift.layer}] += gift.value; }
	void Wear(const Item& item) {
		if (item.broken) return;
		for (const auto& gift : item.skills) Add(gift);
		if (item.key.quality == QualitySet && item.key.record > 0 && item.key.record <= SetOf.size()) pieces_.insert(static_cast<int>(item.key.record) - 1);
	}
	void Sets() {
		std::map<int, int> count;
		for (const int piece : pieces_) ++count[SetOf[static_cast<std::size_t>(piece)]];
		for (const auto& gift : SetGifts) if (const auto it = count.find(gift.set); it != count.end() && it->second >= gift.from && (gift.item < 0 || pieces_.contains(gift.item))) Add(gift.gives);
	}
	auto Of(const State& now, const Points& points) const -> std::map<std::uint32_t, std::int32_t> {
		std::map<std::uint32_t, std::int32_t> out;
		for (const auto& [skill, kind] : now.skillKinds) {
			const auto   own   = points.skills.find(skill);
			std::int32_t level = (own != points.skills.end() ? own->second : 0) + Sum(StatSkill, skill) + (std::min)(MostAnyClass, Sum(StatAnyClass, skill));
			if (level <= 0) continue;
			level += Sum(StatAll, 0) + Sum(StatClass, now.classId) + Sum(StatTree, now.classId * 8 + kind.tree) + (kind.element > 0 ? Sum(StatElement, kind.element) : 0);
			out[skill] = level;
		}
		return out;
	}

private:
	auto Sum(std::uint32_t stat, std::uint32_t layer) const -> std::int32_t {
		const auto it = sums_.find({stat, layer});
		return it != sums_.end() ? it->second : 0;
	}
	std::map<std::pair<std::uint32_t, std::uint32_t>, std::int32_t> sums_;
	std::set<int>                                                   pieces_;
};

auto Inactive(int body, int set) -> bool { return (body == 4 || body == 5 || body == 11 || body == 12) && (body >= 11) != (set == 1); }   // a hand of the other weapon set
auto Works(const State& now, const Item& charm, Where where) -> bool {
	return charm.charm && charm.identified && charm.needLevel <= static_cast<int>(now.level) && (where == Where::Inventory ? now.inventoryCounts : where == Where::Page && now.pageCounts);
}

}  // namespace

auto KindsOfGame(std::uint32_t classId) -> std::map<std::uint32_t, SkillKind> {
	std::map<std::uint32_t, SkillKind> out;
	if (classId < FirstSkill.size()) for (std::uint32_t i = 0; i < 30; ++i) {
		const std::uint32_t kind = KindOf[classId * 30 + i];
		out[static_cast<std::uint32_t>(FirstSkill[classId]) + i] = {kind & 3, kind >> 2};
	}
	return out;
}

auto WithoutSet(std::vector<SkillGift> gifts, std::uint32_t record) -> std::vector<SkillGift> {
	for (const auto& set : SetGifts) if (set.item >= 0 && static_cast<std::uint32_t>(set.item) + 1 == record)
		std::erase_if(gifts, [&](const SkillGift& gift) { return gift.stat == set.gives.stat && gift.layer == set.gives.layer && gift.value == set.gives.value; });
	return gifts;
}

auto LevelsNow(const State& now) -> std::map<std::uint32_t, std::int32_t> {
	Levels levels;
	for (const auto& item : now.items) {
		if (item.spot.where == Where::Body) {
			if (!Inactive(item.spot.x, now.weaponSet) && !item.red) levels.Wear(item);
		} else if (Works(now, item, item.spot.where)) levels.Wear(item);
	}
	levels.Sets();
	return levels.Of(now, now.points);
}

auto LevelsWith(const State& now, const Build& build, const Plan& plan) -> std::map<std::uint32_t, std::int32_t> {
	if (build.classId != now.classId) return {};
	Levels levels;
	for (const auto& found : plan.gear) if (found.index >= 0 && !Inactive(found.body, now.weaponSet)) levels.Wear(now.items[static_cast<std::size_t>(found.index)]);
	std::set<int> done(plan.charms.out.begin(), plan.charms.out.end());   // those go to the stash
	for (std::size_t i = 0; i < plan.charms.found.size() && i < build.charms.list.size(); ++i) {
		const FoundCharm& found = plan.charms.found[i];
		if (found.index < 0 || (found.is != CharmIs::Right && found.is != CharmIs::Shifts && found.is != CharmIs::Comes) || !done.insert(found.index).second) continue;
		const Item& item = now.items[static_cast<std::size_t>(found.index)];
		if (Works(now, item, build.charms.list[i].bag == Bag::Inventory ? Where::Inventory : Where::Page)) levels.Wear(item);
	}
	for (std::size_t i = 0; i < now.items.size(); ++i) if (!done.contains(static_cast<int>(i)) && Works(now, now.items[i], now.items[i].spot.where)) levels.Wear(now.items[i]);   // left where they are
	levels.Sets();
	return levels.Of(now, build.points);
}

}  // namespace Armory
