// Skorbis QoL Bundle - Cube Tools: "only one of these". Gheed's Fortune, Annihilus, the Hellfire Torch and the Crafted Sunder charms have a number in
// the game's table (uniqueitems.txt, column carry1; the six Sunder charms share one). A second item with the same number among the items the player
// carries can be deleted by the game when the character is loaded. So Cube Tools moves none of them while another one is carried: in the inventory, on the
// charm page of the Skorbis UI Bundle, in the cube, in the hand or worn. The stash does not count, a spare one may lie there.
// The number comes from the loaded table: when a data mod has cleared it, there is no limit. A number that can not be read = the item stays.

#include "cube_tools.h"

#include <D2RLPlugin/data_tables.h>

#include <algorithm>

namespace {

using namespace SkCube;
namespace Tab = D2RL::DataTables;

const D2RL::DataTableService* Tables = nullptr;
constexpr std::int64_t        NotKnown = -1;

auto Asked(Itm::Quality quality, std::int32_t record) noexcept -> bool { return quality == Itm::Quality::Unique && record >= 0; }

// 0 = as many as you like
auto Number(Tab::Bank bank, std::int32_t record) noexcept -> std::int64_t {
	Tab::ColumnInfo column {};
	Tab::RowView    row {};
	Tab::ColumnValue value {};
	column.structSize = Tab::ColumnInfoSize;
	row.structSize    = Tab::RowViewSize;
	value.structSize  = Tab::ColumnValueSize;
	if (Tables == nullptr || Tables->getColumnInfo(Use.context, Tab::TableId::UniqueItems, "carry1", &column) != Tab::Result::Success
		|| Tables->getRow(Use.context, bank, Tab::TableId::UniqueItems, static_cast<std::uint32_t>(record), &row) != Tab::Result::Success) return NotKnown;
	value.type = column.type;
	if (Tables->readColumn(Use.context, &row, &column, &value) != Tab::Result::Success) return NotKnown;
	return (std::max)(value.integer, std::int64_t {0});
}

struct Others { D2RL::UnitHandle self; std::vector<std::int32_t> records; bool failed = false; };
auto __cdecl CollectUnique(const D2RL::PluginContext*, const Itm::ItemInfo* i, void* userData) noexcept -> Inv::IterationAction {
	auto& o = *static_cast<Others*>(userData);
	try {
		if (i->unit != o.self && Asked(i->quality, i->qualityRecordId)) o.records.push_back(i->qualityRecordId);
	} catch (...) {
		o.failed = true;
		return Inv::IterationAction::Stop;
	}
	return Inv::IterationAction::Continue;
}

constexpr std::uint32_t NotCarried = Itm::ContainerBit(Itm::ItemContainer::PersonalStash) | Itm::ContainerBit(Itm::ItemContainer::SharedStash) | Itm::ContainerBit(Itm::ItemContainer::AdvancedStash)
	| Itm::ContainerBit(Itm::ItemContainer::Ground) | Itm::ContainerBit(Itm::ItemContainer::Vendor);

}  // namespace

namespace SkCube {

void OnlyOneInit() noexcept {
	if (Use.context->QueryService(&Tables) == D2RL::ServiceQueryResult::Success && D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)) return;
	Tables = nullptr;
}

auto CarriedAlready(D2RL::PlayerHandle player, D2RL::UnitHandle owner, D2RL::UnitHandle item) -> bool {
	Itm::ItemInfo info {};
	info.structSize = Itm::ItemInfoSize;
	if (Use.items->getItemInfoForUnit(Use.context, item, &info) != Itm::Result::Success) return true;
	if (!Asked(info.quality, info.qualityRecordId)) return false;
	Tab::Bank  bank   = Tab::Bank::Rotw;
	const bool banked = Tables != nullptr && Tables->getUnitBank(Use.context, owner, &bank) == Tab::Result::Success;
	const auto number = banked ? Number(bank, info.qualityRecordId) : NotKnown;
	if (number == 0) return false;
	Others others {item, {}, false};
	const Inv::ItemFilter filter {Inv::ItemFilterSize, 0, Itm::AllItemContainers & ~NotCarried, 0};
	if (Use.inventory->forEachInventoryItem(Use.context, player, &filter, CollectUnique, &others) != Inv::Result::Success || others.failed) return true;
	return std::any_of(others.records.begin(), others.records.end(), [&](std::int32_t record) {
		const auto other = number == NotKnown ? NotKnown : Number(bank, record);
		return other == NotKnown || other == number;
	});
}

auto OnlyOneStatus() -> std::string {   // game thread
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
	Tab::Bank          bank   = Tab::Bank::Rotw;
	if (!LocalPlayer(player, unit) || Tables == nullptr || Tables->getUnitBank(Use.context, unit, &bank) != Tab::Result::Success) return "could not be read";
	int limited = 0;
	for (std::int32_t record = 0; record < 4096; ++record) {
		Tab::RowView row {};
		row.structSize = Tab::RowViewSize;
		if (Tables->getRow(Use.context, bank, Tab::TableId::UniqueItems, static_cast<std::uint32_t>(record), &row) != Tab::Result::Success) break;
		const auto number = Number(bank, record);
		if (number == NotKnown) return "could not be read";
		if (number > 0) ++limited;
	}
	return std::to_string(limited) + " unique items with a limit in the game's table";
}

}  // namespace SkCube
