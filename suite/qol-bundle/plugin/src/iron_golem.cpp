// Skorbis QoL Bundle - Iron Golem: when the golem is gone, the item it was made of goes into the vault of the Safeguards Bundle.
//
// Only the switch is here. The vault asks for it through our service "iron-golem" (iron_golem_api.h) and does the work: it reads the item from the
// golem, sees the end of the golem and takes care that no item is lost or there twice. Without the Safeguards Bundle (0.4.0 or newer) nobody asks,
// and this module does nothing.
#include "iron_golem_api.h"
#include "qol.h"
#include "settings_model.h"

#include <atomic>

#include <D2RLPlugin/plugin_communication.h>

namespace {

constexpr const char* Sect = "iron_golem";

const D2RL::PluginContext* Ctx = nullptr;
std::atomic<int>           Vault {0};   // 0 = nobody asked, 1 = there but it does not work here, 2 = works

auto __cdecl Wanted() noexcept -> bool { return CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }
void __cdecl VaultHere(bool works) noexcept {
	Vault.store(works ? 2 : 1);
	try {
		Ctx->LogInfo((IronGolemStatus() + ".").c_str());
	} catch (...) {
	}
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("The item you made your Iron Golem of is not lost any more."),
		X("When the golem dies, you die, you unsummon it or make a"),
		X("new one, the item goes into the vault."),
		X("Save and Exit keeps the golem, as always."),
	};
}
auto Note() -> const char* { return Vault == 2 ? nullptr : Vault == 1 ? "The vault does not work with this game or loader version" : "Needs the Skorbis Safeguards Bundle 0.4.0 or newer"; }

}  // namespace

void IronGolemSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Iron Golem",
		.desc = "Saves the item it was made of",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto IronGolemStatus() -> std::string {
	if (Vault == 0) return "Iron Golem: waits for the vault of the Skorbis Safeguards Bundle (0.4.0 or newer)";
	if (Vault == 1) return "Iron Golem: off - the vault of the Safeguards Bundle does not work here";
	return Wanted() ? "Iron Golem: on - its item goes into the vault" : "Iron Golem: off - switched off in the settings";
}

void IronGolemInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	static constexpr SkGolem::Table         Table {sizeof(SkGolem::Table), Wanted, VaultHere};
	const D2RL::PluginCommunicationService* comm = nullptr;
	D2RL::PluginCommunication::PublishServiceRequest request {};
	request.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
	request.name           = SkGolem::ServiceName;
	request.serviceVersion = SkGolem::Version;
	request.tableSize      = sizeof(SkGolem::Table);
	request.table          = &Table;
	if (context->QueryService(&comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)
		|| comm->publishService(context, &request) != D2RL::PluginCommunication::Result::Success) context->LogInfo("Iron Golem: the service for the vault could not be published.");
}
