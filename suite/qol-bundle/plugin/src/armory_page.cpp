// Skorbis QoL Bundle - Armory: the Charm Inventory page (see armory_page.h). SDK only.

#include "armory_page.h"
#include "armory_charms.h"
#include "armory_loader.h"
#include "armory.h"
#include "charms_api.h"
#include "qol.h"
#include "settings_model.h"
#include "sk_toml.h"

#include <D2RLPlugin/plugin_communication.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

#ifdef _WIN32
#include <windows.h>
#endif

namespace Armory {

namespace {

const D2RL::PluginContext* Ctx = nullptr;

}  // namespace

void PageInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
}

void ReadPage(D2RL::UnitHandle player, State& s) {
	int items = 0, used = 0;
	for (const auto& item : s.items) if (item.spot.where == Where::Page) { ++items; used += item.width * item.height; }
	s.pageThere = false;
	s.page      = {Where::Page, 0, 0, 0};
	s.pageNote.clear();
	SkCharms::Page page {sizeof(SkCharms::Page), 0, 0, 0, 0, 0};
	if (const auto* const module = CharmInventoryTable(); module != nullptr && module->readPage(player, &page)) {
		s.oneOfEach       = (page.flags & SkCharms::OneOfEach) != 0;
		s.pageCounts      = (page.flags & SkCharms::PageCounts) != 0;
		s.inventoryCounts = (page.flags & SkCharms::InventoryCounts) != 0;
		s.countsKnown     = true;
		if ((page.flags & SkCharms::PageUsable) != 0 && page.width <= static_cast<std::uint32_t>(MostSide) && page.height <= static_cast<std::uint32_t>(MostSide)) {
			s.page      = {Where::Page, 0, static_cast<int>(page.width), static_cast<int>(page.height)};
			s.pageThere = static_cast<std::uint32_t>(used) + page.freeCells == page.width * page.height;   // else something lies there that we did not see: leave it alone
		}
		if (!s.pageThere && (items > 0 || CharmInventoryActive())) s.pageNote = CharmInventoryTakeOnly() ? "The size of the Charm Inventory is not known now, its charms are left alone."
			: CharmInventoryActive() ? "The Charm Inventory can not be read now, its charms are left alone." : "The Charm Inventory is off, its charms are left alone.";
		return;
	}
	s.oneOfEach  = true;
	s.pageCounts = s.inventoryCounts = true;
	s.countsKnown = false;   // the page of somebody else, with rules we do not know
	if (items > 0) s.pageNote = "The Charm Inventory is off or of another plugin, its charms are left alone.";
}

auto RunWithPage(D2RL::UnitHandle player, D2RL::UnitHandle item, const D2RL::Items::ItemPlace& place) -> Answer {
	const auto* const module = CharmInventoryTable();
	if (module == nullptr) return Answer::Refused;
	SkCharms::MoveResult result {sizeof(SkCharms::MoveResult), 0, 0, 0};
	if (module->moveItem(player, item, &place, &result)) return Answer::Done;
	Ctx->LogInfo(("Armory: step with the Charm Inventory refused: result " + std::to_string(result.result) + (result.started == 0 ? ", the loader was not asked" : "")).c_str());
	return result.started == 0 ? Answer::Refused : AnswerOf(static_cast<D2RL::Items::Result>(result.result));
}

auto PageStatus() -> std::string {
	if (!CharmInventoryStarted()) return "the Charm Inventory is starting";   // the lines at the start of the log
	return CharmInventoryTakeOnly() ? "charms of the inventory only (the size of the Charm Inventory is not known)" : CharmInventoryActive() ? "charms of the inventory and the Charm Inventory"
		: "charms of the inventory only (the Charm Inventory is off)";
}

// "Always Show Sockets" is a module of the UI Bundle: the pictures of worn gear follow its settings. It has no service for them, so its file is read, and only
// while it runs. PyreFly's own plugin does the same thing for the game's windows. Neither: the sockets show under the pointer, as the game does it.
void SocketLook(const D2RL::PluginContext* context, Choice& look) {
	const Choice usual;
	look.sockets    = GetModuleHandleW(L"Always Show Sockets.dll") != nullptr;
	look.socketSize = usual.socketSize;
	look.ring       = usual.ring;
	if (look.sockets || GetModuleHandleW(L"d2rl-skorbis-ui-bundle.dll") == nullptr) return;
	if (context->contextSize < offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) || context->pluginConfigPath == nullptr) return;
	std::ifstream file(std::filesystem::path(context->pluginConfigPath).parent_path() / "skorbis-ui-bundle.toml", std::ios::binary);
	auto          toml = SkTomlRead(file ? std::string(std::istreambuf_iterator<char>(file), {}) : std::string());
	const auto    get  = [&toml](const char* section, const char* key, const char* fallback) {   // = always_sockets.cpp there
		const auto& values = toml[section];
		const auto  it     = values.find(key);
		return it != values.end() ? it->second : std::string(fallback);
	};
	look.sockets = get("bundle", "enabled", "true") != "false" && get("sockets", "enabled", "true") != "false";
	const float size = std::strtof(get("sockets", "size_percent", "65").c_str(), nullptr);
	look.socketSize  = size > 0 ? std::clamp(static_cast<int>(std::lround(size)), 10, 100) : usual.socketSize;
	const SkModel::Colour ring = SkModel::RgbOr(get("sockets", "ring_color", "164,147,110"), "164,147,110");
	look.ring = ring.r << 16 | ring.g << 8 | ring.b;
}

}  // namespace Armory
