// Skorbis QoL Bundle - one stack of the stash's Socketables / Materials tabs: how many are in it and how many it can hold. Used by Deposit, auto deposit and the
// Armory (tokens). Header only, for the offline tests too.
//
// A kind of which none lies in the tab has no stack yet. getAdvancedStashEntry says "Unavailable" then, the same word as when the tabs can not be read at all.
// forEachAdvancedStashEntry tells the two apart: it ends with Success when it could read the tabs. The first item put in makes the stack (the game's own
// Ctrl + click, and the loader's item transaction). Every stack can hold the same number, so any other one tells it.
// One case looks the same as empty tabs: no such tab is there at all, for example a guest whose stash has not come yet. Then forEachAdvancedStashEntry ends with
// Success too and lists nothing; a tab is only named together with a stack in it, and getContainerInfo does not take this container (D2RLoader 1.4.2). So the
// answer is "0 of 99" there, and the move itself is refused by the loader before anything changes.
#pragma once

#include <D2RLPlugin/inventory.h>

#include <cstdint>

namespace SkStash {

namespace Inv = D2RL::Inventory;
constexpr std::uint32_t UsualCapacity = 99;   // the game's number; only taken when there is no stack at all. The loader checks the room again before it moves anything

struct Tabs { std::uint32_t classId = 0, capacity = 0; bool listed = false; };
inline auto __cdecl LookAtStack(const D2RL::PluginContext*, const Inv::AdvancedStashEntry* entry, void* userData) noexcept -> Inv::IterationAction {
	auto& tabs = *static_cast<Tabs*>(userData);
	if (entry->capacity > tabs.capacity) tabs.capacity = entry->capacity;
	tabs.listed = tabs.listed || (entry->classId == tabs.classId && (entry->flags & Inv::AdvancedStashPreviousSeason) == 0);
	return Inv::IterationAction::Continue;
}

// true = it is known: entry has the count (0 = no stack yet) and the capacity. false = no such stack can be there now, or nobody knows
inline auto Stack(const D2RL::InventoryService* service, const D2RL::PluginContext* context, D2RL::UnitHandle player, std::uint32_t classId, Inv::AdvancedStashEntry& entry) noexcept -> bool {
	entry            = {};
	entry.structSize = Inv::AdvancedStashEntrySize;
	const auto read = service->getAdvancedStashEntry(context, player, classId, &entry);
	const bool oldOnly = read == Inv::Result::Success && (entry.flags & Inv::AdvancedStashPreviousSeason) != 0;   // the loader looks there only when this season's tab has no such stack
	if (read == Inv::Result::Success && !oldOnly) return (entry.flags & Inv::AdvancedStashTabAvailable) != 0 && (entry.flags & Inv::AdvancedStashRemoveOnly) == 0;
	if (read != Inv::Result::Unavailable && !oldOnly) return false;   // the stash does not take it
	Tabs tabs {classId};
	if (service->forEachAdvancedStashEntry(context, player, LookAtStack, &tabs, nullptr) != Inv::Result::Success || tabs.listed) return false;
	entry = {Inv::AdvancedStashEntrySize, Inv::AdvancedStashTabAvailable, classId, 0, tabs.capacity > 0 ? tabs.capacity : UsualCapacity, 0};
	return true;
}
inline auto Room(const Inv::AdvancedStashEntry& entry) noexcept -> std::uint32_t { return entry.capacity > entry.count ? entry.capacity - entry.count : 0; }

}  // namespace SkStash
