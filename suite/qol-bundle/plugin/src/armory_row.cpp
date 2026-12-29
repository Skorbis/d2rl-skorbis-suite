// Skorbis QoL Bundle - Armory: the row Vault, stash, Armory at the bottom of its window, and the service "window-row" for the window "Vault" of the
// Safeguards Bundle (window_row.h). Here: which stash the player came from and how it opens again. UI thread.

#include "armory.h"
#include "qol.h"
#include "window_row.h"

#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/units.h>

#include <atomic>

namespace Armory {

namespace {

using namespace SkWindowRow;

const D2RL::PluginContext*     Ctx   = nullptr;
const D2RL::UnitService*       Units = nullptr;
std::atomic<const VaultSide*>  Vault {nullptr};
Opener                         Chests;

void __cdecl Offer(const VaultSide* vault) noexcept { Vault.store(vault != nullptr && vault->size >= sizeof(VaultSide) ? vault : nullptr); }

auto __cdecl StashNow() noexcept -> std::uint32_t {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success || (state.openStockPanels & (1ULL << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Stash))) == 0) return Nowhere;
	return StashChronicleOnly() ? ChronicleOnly : StashAnywhereOpen() ? Anywhere : Chest;
}
auto Able() noexcept -> bool {
	return Units != nullptr && D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceCloseStockPanelFieldEnd) && D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRunOnUiThreadAfterFieldEnd);
}
auto __cdecl Back(const Start* start) noexcept -> bool {
	if (start == nullptr || !Able()) return false;
	if (start->from == Chest) {
		if (!Still(Ctx, Units, *start)) return false;
		Chests.Go();
		return true;
	}
	return StashAnywhereRequest("window");   // it looks for itself whether it may
}
auto __cdecl IsOn() noexcept -> bool { return On() && WindowReady(); }

}  // namespace

void RowInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceRequiredSize)) Units = nullptr;
	Chests.context = context;
	Chests.panels  = Panels;
	Chests.threads = Threads;
	static constexpr Table                   Service {sizeof(Table), Offer, IsOn, WindowStart, WindowSwap, StashNow, StashAnywhereOn, Back, WindowPad};
	const D2RL::PluginCommunicationService* comm = nullptr;
	D2RL::PluginCommunication::PublishServiceRequest request {};
	request.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
	request.name           = ServiceName;
	request.serviceVersion = Version;
	request.tableSize      = sizeof(Table);
	request.table          = &Service;
	if (context->QueryService(&comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)
		|| comm->publishService(context, &request) != D2RL::PluginCommunication::Result::Success) context->LogInfo("Armory: the service for the buttons of the windows could not be published.");
}

auto RowStart() noexcept -> Start {
	Start start {};
	const std::uint32_t from = StashNow();
	const auto* const   vault = Vault.load();
	if (from != Nowhere) {
		if (StandsAt(Ctx, Units, start)) start.from = from;
	} else if (vault == nullptr || !vault->start(&start) || !Still(Ctx, Units, start)) start = {};
	return start;
}
auto RowStill(const Start& start) noexcept -> bool { return Still(Ctx, Units, start); }
auto RowBack(const Start& start) noexcept -> bool { return Back(&start); }
auto RowChest(const Start& start) noexcept -> bool { return Able() && (StashAnywhereOn() || (start.from == Chest && Still(Ctx, Units, start))); }
auto RowVault() noexcept -> bool { const auto* const vault = Vault.load(); return vault != nullptr && vault->on(); }
auto RowToVault(const Start& start) noexcept -> bool { const auto* const vault = Vault.load(); return vault != nullptr && vault->open(&start); }

}  // namespace Armory
