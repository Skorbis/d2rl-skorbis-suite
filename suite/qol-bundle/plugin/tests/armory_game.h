// Offline tests of the Armory: what the game does with worn gear that is too heavy, for both pretend worlds.
//
// It marks a worn piece ("may not be worn", red) and then it gives nothing. It looks again only when worn gear changes: then all in use are marked, and the
// mark comes off those whose needs are met, round after round, from nothing upwards. New points alone change no mark. A piece that is put away keeps its mark;
// the plugin takes it off when it goes on again, but not when it goes from one hand straight to another.
#pragma once

#include "../src/armory_plan.h"

#include <set>
#include <utility>

namespace Pretend {

using namespace Armory;

inline auto InUse(const State& s, int body) -> bool { return body < 11 ? (s.weaponSet == 0 || (body != 4 && body != 5)) : s.weaponSet == 1; }
inline auto IsOn(const State& s, const Item& i) -> bool { return i.spot.where == Where::Body && InUse(s, i.spot.x); }

using Sum = std::pair<int, int>;   // strength, dexterity
inline auto Strong(const State& s, const Sum& charms, std::uint64_t without = 0) -> Sum {
	Sum sum {s.points.strength + charms.first, s.points.dexterity + charms.second};
	for (const auto& i : s.items) if (i.id != without && IsOn(s, i) && !i.red && !i.broken) { sum.first += i.givesStrength; sum.second += i.givesDexterity; }
	return sum;
}
inline auto Meets(const State& s, const Item& i, const Sum& sum) -> bool {
	return !i.broken && sum.first >= i.needStrength && sum.second >= i.needDexterity && static_cast<int>(s.level) >= i.needLevel && i.classFits;
}
// asleep: these stay red whatever happens, until they are put on again. The game is not like that as far as we know, but the plan does not rely on it.
inline void LookAgain(State& s, const Sum& charms, const std::set<std::uint64_t>& asleep = {}) {
	for (auto& i : s.items) if (IsOn(s, i)) i.red = true;
	for (bool more = true; more;) {
		more = false;
		for (auto& i : s.items) if (IsOn(s, i) && i.red && asleep.count(i.id) == 0 && Meets(s, i, Strong(s, charms))) { i.red = false; more = true; }
	}
}
inline auto Reds(const State& s) -> std::set<std::uint64_t> {
	std::set<std::uint64_t> out;
	for (const auto& i : s.items) if (IsOn(s, i) && i.red && !i.broken) out.insert(i.id);
	return out;
}

// What the vault does with a worn piece. It is off, and its bytes keep the mark. Back out of it the game's own reader puts it on as when a save is loaded: no
// question about strength. Then the vault takes it off and puts it on by the loader, so that it counts, but only a piece the loader takes: not a red one, not a
// broken one, not one that is too heavy now. Those stay as they are, and nobody has said that the game looks again then. "Idle": worn, not marked, gives nothing.
using Idle = std::set<std::uint64_t>;
inline auto AsCounted(State s, const Idle& idle) -> State {
	for (auto& i : s.items) if (idle.count(i.id) != 0) i.red = true;
	return s;
}
inline auto LoaderPuts(const State& s, const Item& i, const Sum& charms, const Idle& idle) -> bool { return !i.red && Meets(s, i, Strong(idle.empty() ? s : AsCounted(s, idle), charms, i.id)); }
inline void MadeAgain(State& s, std::uint64_t id, const Sum& charms, bool looks, Idle& idle, const std::set<std::uint64_t>& asleep = {}) {
	for (const auto& i : s.items) if (i.id == id) {
		const bool counted = LoaderPuts(s, i, charms, idle);
		if (counted || looks) { idle.clear(); LookAgain(s, charms, asleep); }
		else if (!i.red && !i.broken && IsOn(s, i)) idle.insert(id);
		return;
	}
}

}  // namespace Pretend
