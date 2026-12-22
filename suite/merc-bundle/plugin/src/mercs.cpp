// Skorbis Merc Bundle - finds the local player's mercenaries and their gear, through the loader's unit list.

#include "merc.h"

#include <cstring>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

auto GameHas(const D2RL::PluginContext* context, std::uint64_t rva, const unsigned char* want, std::size_t size) -> bool {
#ifdef _WIN32
	std::vector<unsigned char> now(size);
	SIZE_T got = 0;
	return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(context->exeBase + rva), now.data(), size, &got) != 0
		&& got == size && std::memcmp(now.data(), want, size) == 0;
#else
	return false;
#endif
}

auto AloneInGame(const D2RL::PluginContext* context) -> bool {
	std::uint32_t count = 0;
	const auto visit = [](const D2RL::PluginContext*, const D2RL::Units::PlayerInfo*, void*) noexcept { return D2RL::Units::Visit::Continue; };
	return Units != nullptr && Units->forEachPlayer(context, visit, nullptr, &count) == D2RL::Units::Result::Success && count == 1;
}

auto FindMercs(const D2RL::PluginContext* context) -> std::vector<Merc> {
	std::vector<Merc> out;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	if (Units == nullptr || Units->getLocalPlayer(context, &player) != D2RL::Units::Result::Success) return out;
	D2RL::Units::UnitQuery query {};
	query.structSize = D2RL::Units::UnitQuerySize;
	query.kindMask   = D2RL::Units::KindMonster;
	query.classId    = D2RL::Units::InvalidUnitId;
	query.owner      = D2RL::InvalidUnitHandle;
	query.center     = D2RL::InvalidUnitHandle;
	std::vector<D2RL::Units::UnitInfo> monsters;
	const auto visit = [](const D2RL::PluginContext*, const D2RL::Units::UnitInfo* info, void* user) noexcept -> D2RL::Units::Visit {
		try {
			static_cast<std::vector<D2RL::Units::UnitInfo>*>(user)->push_back(*info);
		} catch (...) {
			return D2RL::Units::Visit::Stop;
		}
		return D2RL::Units::Visit::Continue;
	};
	if (Units->forEachUnit(context, &query, visit, &monsters, nullptr) != D2RL::Units::Result::Success) return out;
	// The loader names no owner for a mercenary. Alone in the game every one is ours; with more players we can not tell, so none is.
	const bool alone = AloneInGame(context);
	for (const auto& monster : monsters) {
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		D2RL::Units::MonsterInfo info {};
		info.structSize = D2RL::Units::MonsterInfoSize;
		if (!alone && monster.owner != player) continue;
		if (Units->handleFromIdentity(context, &monster.identity, &unit) != D2RL::Units::Result::Success
			|| Units->getMonsterInfo(context, unit, &info) != D2RL::Units::Result::Success || info.hirelingAct == 0) continue;
		out.push_back({unit, info.hirelingAct, monster.identity.classId, (monster.flags & D2RL::Units::UnitDeadOrDying) != 0, monster.identity.id});
	}
	return out;
}

auto GearOf(const D2RL::PluginContext* context, const Merc& merc) -> std::vector<MercItem> {
	std::vector<MercItem> out;
	if (Inventory == nullptr) return out;
	const auto visit = [](const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
		try {
			static_cast<std::vector<MercItem>*>(user)->push_back({item->bodyLocation, item->code, item->unit});
		} catch (...) {
			return D2RL::Inventory::IterationAction::Stop;
		}
		return D2RL::Inventory::IterationAction::Continue;
	};
	(void)Inventory->forEachItemOfUnit(context, merc.unit, D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Equipment), visit, &out, nullptr);
	return out;
}
