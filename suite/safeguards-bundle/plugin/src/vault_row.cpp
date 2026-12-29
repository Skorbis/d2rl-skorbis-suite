// Skorbis Safeguards Bundle - the row Vault, stash, Armory at the bottom of the window "Vault" (window_row.h): which stash the player came from, the way
// back to it and over to the Armory of the QoL Bundle. Without that bundle: only the way back to the stash at a chest. UI thread.

#include "safeguards.h"
#include "vault.h"
#include "vault_row.h"

#include <D2RLPlugin/plugin_communication.h>

namespace Vault {

namespace {

using namespace SkWindowRow;

const D2RL::PluginContext* Ctx    = nullptr;
const D2RL::PanelService*  Panels = nullptr;
const Table*               Qol    = nullptr;
Opener                     Chests;

constexpr VaultSide Own {sizeof(VaultSide), RowWindowOn, RowWindowStart, RowWindowOpen};

auto StashOpen() noexcept -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.openStockPanels & (1ULL << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Stash))) != 0;
}
auto Able() noexcept -> bool { return D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceCloseStockPanelFieldEnd) && D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceRunOnUiThreadAfterFieldEnd); }

}  // namespace

void RowInit(const D2RL::PluginContext* context) noexcept {   // every plugin is loaded
	if (Ctx != nullptr) return;
	if (context->QueryService(&Panels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd)) return;
	Ctx = context;
	Chests.context = context;
	Chests.panels  = Panels;
	Chests.threads = threads;
	const D2RL::PluginCommunicationService* comm = nullptr;
	if (context->QueryService(&comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)) return;
	D2RL::PluginCommunication::AcquireServiceRequest request {};
	request.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	request.providerPluginId = ProviderId;
	request.name             = ServiceName;
	request.minimumVersion   = Version;
	request.minimumTableSize = sizeof(Table);
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (comm->acquireService(context, &request, &got) != D2RL::PluginCommunication::Result::Success || got.table == nullptr) return;
	Qol = static_cast<const Table*>(got.table);
	Qol->offer(&Own);
}
void RowUnload() noexcept {
	if (Qol != nullptr) Qol->offer(nullptr);
	Qol = nullptr;
}

auto RowStart() noexcept -> Start {
	Start start {};
	if (Ctx == nullptr) return start;
	const std::uint32_t from = Qol != nullptr ? Qol->stash() : StashOpen() ? static_cast<std::uint32_t>(Chest) : Nowhere;
	if (from != Nowhere) {
		if (StandsAt(Ctx, Sv.units, start)) start.from = from;
	} else if (Qol == nullptr || !Qol->start(&start) || !RowStill(start)) start = {};
	return start;
}
auto RowStill(const Start& start) noexcept -> bool { return Ctx != nullptr && Still(Ctx, Sv.units, start); }
auto RowChest(const Start& start) noexcept -> bool { return Ctx != nullptr && Able() && ((Qol != nullptr && Qol->anywhere()) || (start.from == Chest && RowStill(start))); }
auto RowArmory() noexcept -> bool { return Qol != nullptr && Qol->on(); }
auto RowArmoryPad() noexcept -> bool { return Qol != nullptr && Qol->pad(); }
auto RowToArmory(const Start& start) noexcept -> bool { return Qol != nullptr && Qol->open(&start); }
auto RowBack(const Start& start) noexcept -> bool {
	if (Qol != nullptr && start.from != Chest) return Qol->back(&start);
	if (Ctx == nullptr || !Able() || start.from != Chest || !RowStill(start)) return false;
	Chests.Go();
	return true;
}

}  // namespace Vault
