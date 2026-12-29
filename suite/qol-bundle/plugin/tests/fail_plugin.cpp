// A TEST DLL, never shipped and not in a normal build: a QoL Bundle whose load fails, to see in the game that the UI Bundle keeps the charm page then.
//   fail_at_once      its load fails before it does anything
//   fail_after_page   it asks the UI Bundle to let go, takes the page (10 x 12, charms on the page work, nothing goes in), and then its load fails
// Both are named d2rl-skorbis-qol-bundle.dll and have the id of the QoL Bundle, so they stand in its place:
//   cmake --build build-local/armory-tests --config Release --target fail_at_once fail_after_page   -> build-local/charm-fail/<at-once | after-page>/
// The page is taken by the same rule as in the real bundle (charm_page_rule.h). Without a UI Bundle nobody has the page after it, and D2RLoader takes the
// charms out of the character: only with the UI Bundle in the game.
#include "../src/charm_page_api.h"
#include "../src/charm_page_rule.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/plugin_communication.h>

#include <string>

namespace {

namespace Inv = D2RL::Inventory;

constexpr D2RL::PluginInfo Info {
	.infoSize = D2RL::PluginInfoSize, .abiVersion = D2RL_PLUGIN_ABI_VERSION, .id = SkCharmPage::QolId, .name = "TEST: QoL Bundle that fails", .version = "0.0.1", .author = "Skorbis",
	.description = "TEST DLL: its load fails.", .flags = D2RL::PluginFlags::Shared,
};

#ifdef FAIL_AFTER_PAGE
const D2RL::PluginContext*    Ctx    = nullptr;
const D2RL::InventoryService* Bag    = nullptr;
Inv::PageRegistrationHandle   Handle = Inv::InvalidHandle;

auto __cdecl Policy(const D2RL::PluginContext*, const Inv::ItemPolicyRequest* rq, void*) noexcept -> Inv::ItemPolicyDecision {
	return rq->reason == Inv::ItemPlacementReason::SavedItemRestore ? Inv::ItemPolicyDecision::Allow : Inv::ItemPolicyDecision::Reject;
}
struct Page {
	auto Do(SkCharmPage::Step step) const noexcept -> std::uint32_t {
		switch (step) {
		case SkCharmPage::Step::Register: {
			const Inv::PlayerPageRegistration page {Inv::PlayerPageRegistrationSize, 0, SkCharmPage::PageId};
			return static_cast<std::uint32_t>(Bag->registerPlayerPage(Ctx, &page, &Handle));
		}
		case SkCharmPage::Step::Size: {
			const Inv::PlayerPageConfiguration cells {Inv::PlayerPageConfigurationSize, 0, SkCharmPage::HoldWidth, SkCharmPage::HoldHeight};
			return static_cast<std::uint32_t>(Bag->configurePlayerPage(Ctx, Handle, &cells));
		}
		case SkCharmPage::Step::Items: {
			Inv::PlayerPageItemPolicy policy {};
			policy.structSize = Inv::PlayerPageItemPolicySize;
			policy.page       = Handle;
			policy.callback   = Policy;
			return static_cast<std::uint32_t>(Bag->configurePlayerPageItemPolicy(Ctx, &policy));
		}
		default: {
			Inv::PlayerPageCharmPolicyConfiguration charms {};
			charms.structSize = Inv::PlayerPageCharmPolicyConfigurationSize;
			charms.flags      = static_cast<std::uint32_t>(Inv::PlayerPageInactiveCharmTint::Yellow);
			charms.page       = Handle;
			charms.policy     = Inv::PlayerPageCharmPolicy::PlayerPageOnly;
			return static_cast<std::uint32_t>(Bag->configurePlayerPageCharmPolicy(Ctx, &charms));
		}
		}
	}
	auto Back() const noexcept -> bool { return Bag->unregisterPlayerPage(Ctx, Handle) == Inv::Result::Success; }
};
struct Ui {
	auto There() const -> bool { return SkCharmPage::Ask(SkCharmPage::UiId, SkCharmPage::UiHeldExport) >= 0; }
	auto LetsGo() const -> SkCharmPage::LetGo { return static_cast<SkCharmPage::LetGo>(SkCharmPage::Ask(SkCharmPage::UiId, SkCharmPage::UiLetGoExport)); }
	auto Takes() const -> bool { return SkCharmPage::Ask(SkCharmPage::UiId, SkCharmPage::UiTakeExport) == 1; }
};
void TakeThePage(const D2RL::PluginContext* context) {
	Ctx = context;
	if (context->QueryService(&Bag) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(Bag, D2RL::InventoryServiceConfigurePlayerPageCharmPolicyFieldEnd)) {
		context->LogInfo("TEST DLL: this loader has no pages.");
		return;
	}
	Page              page;
	SkCharmPage::Grip grip;
	const bool        mine = SkCharmPage::QolAtLoad(false, page, grip, Ui {}) == SkCharmPage::Qol::Mine;
	context->LogInfo(mine ? "TEST DLL: it has the page, 10 x 12." : ("TEST DLL: it did NOT get the page (step " + std::to_string(static_cast<int>(grip.failed)) + ", result " + std::to_string(grip.result) + ").").c_str());
}
#endif

}  // namespace

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* { return &Info; }
D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
	if (context == nullptr) return false;
#ifdef FAIL_AFTER_PAGE
	try { TakeThePage(context); } catch (...) {}
#endif
	context->LogInfo("TEST DLL: now its load fails, as it should.");
	return false;
}
D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {}
