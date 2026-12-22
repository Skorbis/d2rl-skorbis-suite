// Skorbis Merc Bundle - the extra gear slots. The data mod makes them (inventory.txt, itemtypes.txt, the merc window). This part
// reads from the loaded tables which ones are there, and lists what the mercenaries wear.

#include "merc.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <mutex>

namespace {

namespace Tab = D2RL::DataTables;

// body location = the game's bodylocs row; column = the start of its inventory.txt columns
struct Slot { int body; const char* name; const char* column; };
constexpr std::array<Slot, 6> Extra {{
	{10, "gloves", "gloves"}, {8, "belt", "belt"}, {9, "boots", "feet"}, {2, "amulet", "neck"}, {6, "right ring", "rHand"}, {7, "left ring", "lHand"},
}};
constexpr const char* Bodies[] = {"nowhere", "helm", "amulet", "armor", "weapon", "left hand", "right ring", "left ring", "belt", "boots", "gloves"};

std::mutex          Lock;
std::array<bool, 6> On {};              // has a place in the window
bool                Placed = false;      // the data mod is in (the tables know all six places)
std::string         Problem = "the game's tables are not loaded yet";   // "" = the tables were read

auto CodeText(std::uint32_t code) -> std::string {
	std::string out;
	for (int i = 0; i < 4; ++i) {
		const char c = static_cast<char>(code >> (8 * i));
		if (c > ' ') out += c;
	}
	return out;
}

// one number of an inventory.txt row; false = the loader can not read it
auto Number(const D2RL::PluginContext* context, const Tab::RowView& row, const std::string& name, std::int64_t& out) -> bool {
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	if (Tables->getColumnInfo(context, Tab::TableId::Inventory, name.c_str(), &column) != Tab::Result::Success) return false;
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	if (Tables->readColumn(context, &row, &column, &value) != Tab::Result::Success) return false;
	out = column.size == 1 ? static_cast<std::int8_t>(value.integer) : column.size == 2 ? static_cast<std::int16_t>(value.integer) : static_cast<std::int32_t>(value.integer);
	return true;
}

// false + why when a step fails
auto Read(const D2RL::PluginContext* context, std::array<bool, 6>& on, bool& placed, std::string& why) -> bool {
	if (Tables == nullptr) { why = "this D2RLoader can not read the game's tables"; return false; }
	// the mercenary's row: the only one with a helm slot and no grid (its name is not in the loaded table)
	for (std::uint32_t index = 0; index < 64; ++index) {
		Tab::RowView row {};
		row.structSize = Tab::RowViewSize;
		if (Tables->getRow(context, Tab::Bank::Rotw, Tab::TableId::Inventory, index, &row) != Tab::Result::Success) break;
		std::int64_t head = -1, grid = 0, left = -1, width = 0;
		if (!Number(context, row, "headLeft", head) || !Number(context, row, "gridX", grid)) { why = "inventory.txt can not be read"; return false; }
		if (head < 0 || grid > 0) continue;
		for (std::size_t i = 0; i < Extra.size(); ++i) {
			const std::string column = Extra[i].column;
			if (!Number(context, row, column + "Left", left) || !Number(context, row, column + "Width", width)) { why = "inventory.txt can not be read"; return false; }
			placed = placed || left >= 0;
			on[i]  = left >= 0 && width > 0;   // the data mod writes width 0 for a slot that is switched off
		}
		return true;
	}
	why = "the mercenary's row of inventory.txt was not found";
	return false;
}

}  // namespace

auto BodyName(int bodyLocation) -> std::string {
	return bodyLocation >= 0 && bodyLocation < static_cast<int>(std::size(Bodies)) ? Bodies[bodyLocation] : "place " + std::to_string(bodyLocation);
}

void SlotsReadTables(const D2RL::PluginContext* context) noexcept {
	try {
		std::array<bool, 6> on {};
		bool placed = false;
		std::string why;
		(void)Read(context, on, placed, why);
		std::lock_guard<std::mutex> guard(Lock);
		On = on;
		Placed = placed;
		Problem = why;
	} catch (...) {
	}
}

auto SlotOff(int bodyLocation) -> bool {
	std::lock_guard<std::mutex> guard(Lock);
	for (std::size_t i = 0; i < Extra.size(); ++i) if (Extra[i].body == bodyLocation) return Problem.empty() && Placed && !On[i];
	return false;
}

auto SlotsStatus() -> std::string {
	std::lock_guard<std::mutex> guard(Lock);
	if (!Problem.empty()) return "Extra gear slots: unknown - " + Problem;
	std::string on, off;
	for (std::size_t i = 0; i < Extra.size(); ++i) {
		std::string& list = On[i] ? on : off;
		list += (list.empty() ? "" : ", ") + std::string(Extra[i].name);
	}
	if (!Placed) return "Extra gear slots: off - the data mod \"Skorbis Merc Bundle\" is not installed";
	if (on.empty()) return "Extra gear slots: off - all switched off in D2RMM, or the data mod is not installed";
	return "Extra gear slots: on - " + on + (off.empty() ? "" : " (off in D2RMM: " + off + ")");
}

auto GearLines(const D2RL::PluginContext* context) -> std::vector<std::string> {
	std::vector<std::string> out;
	const auto mercs = FindMercs(context);
	int number = 0;
	for (const auto& merc : mercs) {
		auto gear = GearOf(context, merc);
		std::sort(gear.begin(), gear.end(), [](const MercItem& a, const MercItem& b) { return a.bodyLocation < b.bodyLocation; });
		std::string line = "Mercenary " + std::to_string(++number) + " (act " + std::to_string(merc.act) + (merc.dead ? ", dead" : "") + ") wears: ";
		for (std::size_t i = 0; i < gear.size(); ++i) line += (i > 0 ? ", " : "") + BodyName(gear[i].bodyLocation) + " " + CodeText(gear[i].code);
		out.push_back(line + (gear.empty() ? "nothing" : ""));
	}
	if (out.empty()) out.emplace_back("Mercenary: none here (no character loaded, dead, not hired, or more than one player in the game)");
	return out;
}
