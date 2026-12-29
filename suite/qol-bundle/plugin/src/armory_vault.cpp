// Skorbis QoL Bundle - Armory: old gear goes into the vault of the Safeguards Bundle when the inventory, the own stash and all shared pages are full.
//
// The vault does the work and takes care that no item is lost or there twice (service "armory-vault", armory_vault_api.h). Here: what the plan has to know,
// and the two steps, in and back. Without the Safeguards Bundle nothing changes: Equip says that there is no room.
// A guest never comes here: the Armory works only in the own game, and the vault says no for him too.

#include "armory.h"
#include "armory_plan.h"
#include "armory_vault_api.h"

#include <atomic>
#include <map>

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/plugin_communication.h>

namespace Armory {

namespace {

const D2RL::PluginContext*                Ctx   = nullptr;
const D2RL::ItemService*                  Items = nullptr;
std::atomic<const SkArmoryVault::Vault*>  Vault {nullptr};
std::atomic_bool                          TestFull {false};
std::map<std::uint64_t, std::uint32_t>    Numbers;   // unit handle -> its number in this game: the vault knows only that, and the handle is worth nothing once the item is gone

void Log(const std::string& text) { Ctx->LogInfo(("Armory: " + text).c_str()); }

void __cdecl Offer(const SkArmoryVault::Vault* vault) noexcept { Vault.store(vault != nullptr && vault->size >= sizeof(SkArmoryVault::Vault) ? vault : nullptr); }

auto NumberOf(std::uint64_t unit, std::uint32_t& number) -> bool {
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	if (Items == nullptr || Items->getItemInfoForUnit(Ctx, unit, &info) != D2RL::Items::Result::Success) return false;
	number = info.runtimeId;
	return true;
}

}  // namespace

void VaultInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	static constexpr SkArmoryVault::Table   Table {sizeof(SkArmoryVault::Table), Offer};
	const D2RL::PluginCommunicationService* comm = nullptr;
	D2RL::PluginCommunication::PublishServiceRequest request {};
	request.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
	request.name           = SkArmoryVault::ServiceName;
	request.serviceVersion = SkArmoryVault::Version;
	request.tableSize      = sizeof(SkArmoryVault::Table);
	request.table          = &Table;
	if (context->QueryService(&comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)
		|| comm->publishService(context, &request) != D2RL::PluginCommunication::Result::Success) context->LogInfo("Armory: the service for the vault could not be published.");
}
void VaultServices(const D2RL::ItemService* items) { Items = items; }

auto PlanWithVault(State& now, const Build& build) -> Plan {
	now.testFull = TestFull.load();
	Plan        plan  = MakePlan(now, build);
	const auto* vault = Vault.load();
	if (plan.Ok() || !plan.noRoom || vault == nullptr) return plan;
	char       why[160] {};
	const bool may = vault->may(why, sizeof(why));
	now.vault = true;
	for (auto& item : now.items) {
		if (item.spot.where != Where::Body) continue;
		std::uint32_t number = 0;
		if (!may) { item.vaultTakes = false; item.vaultNot = why; continue; }
		if (!NumberOf(item.id, number)) { item.vaultTakes = false; item.vaultNot = "it can not be read now"; continue; }
		why[0]          = 0;
		item.vaultTakes = vault->check(number, why, sizeof(why));
		item.vaultNot   = item.vaultTakes ? "" : why;
	}
	return MakePlan(now, build, true);
}

auto VaultPut(std::uint64_t unit) -> Answer {
	const auto*   vault  = Vault.load();
	std::uint32_t number = 0;
	char          why[160] {};
	if (vault == nullptr || !NumberOf(unit, number)) return Answer::Refused;
	Numbers[unit] = number;
	const auto r = vault->put(number, why, sizeof(why));
	Log("item " + std::to_string(unit) + " (number " + std::to_string(number) + ") into the vault: " + (r == SkArmoryVault::Put::In ? "in" : r == SkArmoryVault::Put::No ? std::string("no, ") + why : std::string("NOT KNOWN, ") + why));
	return r == SkArmoryVault::Put::In ? Answer::Done : r == SkArmoryVault::Put::No ? Answer::Refused : Answer::NotSure;
}

auto VaultBack(std::uint64_t unit) -> Return {
	const auto* vault = Vault.load();
	const auto  at    = Numbers.find(unit);
	char        why[160] {};
	if (vault == nullptr || at == Numbers.end()) return Return::Never;
	const auto r = vault->back(at->second, why, sizeof(why));
	using SkArmoryVault::Back;
	Log("item " + std::to_string(unit) + " back out of the vault: " + (r == Back::Worn ? "worn again" : std::string(r == Back::NotYet ? "not yet, " : r == Back::Unwhole ? "NOT WHOLE, " : "no, ") + why));
	if (r == Back::Worn) Numbers.erase(at);
	return r == Back::Worn ? Return::Worn : r == Back::NotYet ? Return::NotYet : r == Back::Unwhole ? Return::Unwhole : Return::Never;
}

auto VaultTestFull() -> bool {
	TestFull.store(!TestFull.load());
	return TestFull.load();
}

auto VaultStatus() -> std::string {
	const auto* vault = Vault.load();
	char        why[160] {};
	return vault == nullptr ? "without the vault (Skorbis Safeguards Bundle)" : vault->may(why, sizeof(why)) ? "the vault takes old gear when everything is full" : std::string("the vault takes nothing: ") + why;
}

}  // namespace Armory
