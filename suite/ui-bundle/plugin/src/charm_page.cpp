// Skorbis UI Bundle - the charm page of the character save, while the Skorbis QoL Bundle does not have it.
//
// The Charm Inventory is a module of the QoL Bundle: window, button, keys, moves, settings. Its charms lie on an extra page in the character save, and without
// a plugin that has this page D2RLoader makes a copy of the save and takes the charms out of the character. So this bundle HOLDS the page when the QoL
// Bundle is not there, is an older one or did not get it: the same page ("charms"), no window, nothing can be put in. The charms go on working by the player's
// own settings. Who has the page is decided in charm_page_rule.h, the names both bundles use are in charm_page_api.h.
//   - It does not depend on [bundle] enabled: that box switches modules off, and no module is worth a charm.
//   - The page has 10 x 12 cells, not the player's size: a charm outside of the page = the loader refuses the character, and every size fits into this one.
//   - Its item policy says no to every new item (the hand, Ctrl + Left Click, item transactions, start items all ask it: inventory.h, item.h). So nothing can
//     get into a cell that the player's own, smaller page does not have. The loader does not ask it for what is in the save.
//   - Retail saves do not say whose page it is. Extended saves do: there the page of the QoL Bundle is another one.
// Also here: what other modules ask about the Charm Inventory (functions the QoL Bundle leaves in the service "charm-page"), and the service "item-lock".
// Multiplayer: a page is a thing of the player's own save. As a guest the same page is held; nothing here moves an item.

#include "bundle.h"
#include "charm_page_api.h"
#include "charm_page_rule.h"
#include "item_lock_api.h"
#include "settings_model.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/plugin_communication.h>

#include <cstring>
#include <filesystem>
#include <mutex>

namespace {

namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;
using SkCharmPage::Step;
using SkCharmPage::Work;

const char* const Sect = "charm_inventory";

const D2RL::PluginContext*              Ctx  = nullptr;
const D2RL::InventoryService*           Bag  = nullptr;   // nullptr = this loader has no pages
const D2RL::PluginCommunicationService* Comm = nullptr;
const D2RL::ChatCommandService*         Chat = nullptr;

// Written while the plugins load, on the loading thread; only read afterwards.
SkCharmPage::Grip           Grip;
Inv::PageRegistrationHandle Handle = Inv::InvalidHandle;
Work                        Wanted = Work::Page;
Inv::PlayerPageInactiveCharmTint Tint = Inv::PlayerPageInactiveCharmTint::Yellow;
const char*                 RuleFrom = "";                 // whose settings said it
bool                        Told     = false;              // the loader will tell us when all plugins are loaded
bool                        Ended    = false;              // it did
std::atomic<bool>           Holding {false}, Works {false}; // for other threads: we have the page; our rule for its charms was taken
std::atomic<int>            Why {0};                       // index into Texts

SkCharmPage::Guest Module;   // the functions of the QoL Bundle

// ---- what the player reads ------------------------------------------------------------------------------------------------------------------------
struct Text { const char* chat; const char* page; };
constexpr Text Texts[] = {
	{"Install the Skorbis QoL Bundle to see them.", "Your charms are safe. Install the QoL Bundle to see them."},
	{"Update the Skorbis QoL Bundle to see them.", "Your charms are safe. Update the QoL Bundle to see them."},
	{"The Skorbis QoL Bundle could not open them, its log says why.", "Your charms are safe. The QoL Bundle could not open them."},
};

// ---- the page, for charm_page_rule.h ---------------------------------------------------------------------------------------------------------------
auto __cdecl Policy(const D2RL::PluginContext*, const Inv::ItemPolicyRequest* rq, void*) noexcept -> Inv::ItemPolicyDecision {
	switch (SkCharmPage::HoldAdmits(rq->reason == Inv::ItemPlacementReason::SavedItemRestore, Inv::ItemPolicyRequestMatchesType(rq, Inv::MakeItemTypeFourCC("char")))) {
	case SkCharmPage::Admit::Yes:      return Inv::ItemPolicyDecision::Allow;
	case SkCharmPage::Admit::StayOnly: return Inv::ItemPolicyDecision::RemoveOnly;
	default:                           return Inv::ItemPolicyDecision::Reject;
	}
}

struct Page {
	auto Do(Step step) const noexcept -> std::uint32_t {
		if (Bag == nullptr) return static_cast<std::uint32_t>(Inv::Result::Unavailable);
		switch (step) {
		case Step::Register: {
			const Inv::PlayerPageRegistration page {Inv::PlayerPageRegistrationSize, 0, SkCharmPage::PageId};
			return static_cast<std::uint32_t>(Bag->registerPlayerPage(Ctx, &page, &Handle));
		}
		case Step::Size: {
			const Inv::PlayerPageConfiguration cells {Inv::PlayerPageConfigurationSize, 0, SkCharmPage::HoldWidth, SkCharmPage::HoldHeight};
			return static_cast<std::uint32_t>(Bag->configurePlayerPage(Ctx, Handle, &cells));
		}
		case Step::Items: {
			Inv::PlayerPageItemPolicy policy {};
			policy.structSize = Inv::PlayerPageItemPolicySize;
			policy.page       = Handle;
			policy.callback   = Policy;
			return static_cast<std::uint32_t>(Bag->configurePlayerPageItemPolicy(Ctx, &policy));
		}
		case Step::Charms: {
			Inv::PlayerPageCharmPolicyConfiguration charms {};
			charms.structSize = Inv::PlayerPageCharmPolicyConfigurationSize;
			charms.flags      = static_cast<std::uint32_t>(Tint);
			charms.page       = Handle;
			charms.policy     = Wanted == Work::Page ? Inv::PlayerPageCharmPolicy::PlayerPageOnly : Wanted == Work::Both ? Inv::PlayerPageCharmPolicy::StockInventoryAndPlayerPage
				: Inv::PlayerPageCharmPolicy::StockInventoryOnly;
			return static_cast<std::uint32_t>(Bag->configurePlayerPageCharmPolicy(Ctx, &charms));
		}
		default: return static_cast<std::uint32_t>(Inv::Result::InvalidArgument);
		}
	}
	auto Back() const noexcept -> bool {
		if (Bag->unregisterPlayerPage(Ctx, Handle) != Inv::Result::Success) return false;
		Handle = Inv::InvalidHandle;
		return true;
	}
	auto Alive() const noexcept -> bool {
		Inv::PageRegistrationInfo info {};
		info.structSize = Inv::PageRegistrationInfoSize;
		return Bag != nullptr && Bag->getRegistrationInfo(Ctx, Handle, &info) == Inv::Result::Success && (info.state == Inv::PageRegistrationState::Staged || info.state == Inv::PageRegistrationState::Active);
	}
} ThePage;

// ---- the others ------------------------------------------------------------------------------------------------------------------------------------
struct Qol { SkCharmPage::QolSeen seen; bool knows = false, his = false; };   // knows = it has a Charm Inventory; his = Dimentio's plugin runs
auto LookAtQol() -> Qol {
	const auto around = SkCharmPage::LookAround(Ctx, Comm);
	const int  held   = SkCharmPage::Ask(SkCharmPage::QolId, SkCharmPage::QolHeldExport);
	return {{around.qol, held == 1}, held >= 0, around.his};
}

// The player's settings of the Charm Inventory: the QoL Bundle's file, or ours when that one has no such section (they were here once).
void ReadRule() {
	const auto yes = [](const std::map<std::string, std::string>& keys, const char* key, bool fallback) {
		const auto it = keys.find(key);
		if (it == keys.end()) return fallback;
		const std::string& v = it->second;
		return v == "true" || v == "1" || v == "on" || v == "yes" || (fallback && v != "false" && v != "0" && v != "off" && v != "no");   // cut in the middle = as at first
	};
	bool        on = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn(), both = SkorbisCfgBool(Sect, "allow_inventory_charms", false);
	std::string tint = SkorbisCfg(Sect, "inactive_charm_tint", "yellow");
	RuleFrom         = "the UI Bundle's settings";
	if (Ctx->contextSize >= offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) && Ctx->pluginConfigPath != nullptr) {
		// A file that is there and says nothing (another program has it, a power cut emptied it) = only the page counts: that rule deletes nothing. A
		// missing one (a D2RMM Install wipes the folder) = its copy.
		constexpr const wchar_t* QolFile = L"skorbis-qol-bundle.toml";
		std::string text;
		SkFile      state = SkTomlFile(std::filesystem::path(Ctx->pluginConfigPath).parent_path() / QolFile, text);
		if (state == SkFile::Missing) if (const auto copy = SkConfigCopyPath(QolFile); !copy.empty()) state = SkTomlFile(copy, text);
		auto all = SkTomlRead(text);
		if (state == SkFile::Unreadable || (state == SkFile::Read && all.empty())) {
			on       = true;
			both     = false;
			RuleFrom = "the QoL Bundle's settings can not be read";
		} else if (const auto& keys = all[Sect]; !keys.empty()) {
			on   = yes(keys, "enabled", true) && yes(all["bundle"], "enabled", true);
			both = yes(keys, "allow_inventory_charms", false);
			const auto it = keys.find("inactive_charm_tint");
			tint     = it != keys.end() ? it->second : "yellow";
			RuleFrom = "the QoL Bundle's settings";
		}
	}
	using T = Inv::PlayerPageInactiveCharmTint;
	Wanted  = SkCharmPage::WorkOf(on, both);
	Tint    = tint == "red" ? T::Red : tint == "green" ? T::Green : tint == "blue" ? T::Blue : tint == "pale_red" ? T::PaleRed : tint == "default" ? T::Default : T::Yellow;
}

// ---- Options > Extensions: a page that is only there while we hold the charms ------------------------------------------------------------------------
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Item> rows {X(Texts[Why.load()].page), X("The UI Bundle keeps their page in the save. Until then you"), X("can not put charms in or take them out.")};
	if (Works.load() || Wanted == Work::Inventory) return rows;
	rows.push_back(X("They do not work in this start of the game: start it again."));
	rows.push_back(X("Put spare unique charms into the stash before that."));
	return rows;
}
void ShowPage() {
	auto& list = SkModel::SectionList();
	const auto ours = [](const SkModel::Section& s) { return s.items == Items; };
	const bool there = std::any_of(list.begin(), list.end(), ours);
	if (Holding.load() == there) return;
	if (there) std::erase_if(list, ours);
	else SkModel::RegisterSection({.name = "Charm Inventory", .desc = "Your charms are safe", .enSection = "", .enKey = "", .items = Items});
	SkModel::SortSections();
}

auto RuleText(Work work) -> const char* { return work == Work::Page ? "page only" : work == Work::Both ? "page and inventory" : "the game's own (inventory only)"; }

// after every step that can change who has the page
void Settle(const char* when) {
	const bool had = Holding.exchange(Grip.Holds());
	Works.store(Grip.Holds() && Grip.charms);
	ShowPage();
	if (had == Grip.Holds() && Grip.failed == Step::None) return;
	std::string line = std::string("Charm page (") + when + "): ";
	if (Grip.Holds())
		line += "held by the UI Bundle, " + std::to_string(SkCharmPage::HoldWidth) + " x " + std::to_string(SkCharmPage::HoldHeight) + ", charms that work: "
			+ RuleText(Grip.charms ? Wanted : Work::Inventory) + (Grip.charms ? std::string(" (") + RuleFrom + ")" : "") + (Grip.items ? "." : ", WITHOUT an item policy.");
	else line += had ? "given to the QoL Bundle." : "not held.";
	if (Grip.failed != Step::None) line += " Step " + std::to_string(static_cast<int>(Grip.failed)) + " was refused (result " + std::to_string(Grip.result) + ").";
	Ctx->LogInfo(line.c_str());
}
void FindWhy() {
	const Qol qol = LookAtQol();
	Why.store(!qol.seen.active ? 0 : !qol.knows ? 1 : 2);
}

void __cdecl OnAllLoaded(const D2RL::PluginContext*, const D2RL::Lifecycle::PluginLoadCompleteEvent*, void*) noexcept {
	try {
		Ended = true;
		const Qol qol = LookAtQol();
		(void)SkCharmPage::UiAtEnd(qol.his, qol.seen, ThePage, Grip);
		FindWhy();
		Settle("all plugins are loaded");
	} catch (...) { Ctx->LogInfo("Charm page: the look at the end of loading failed."); }
}

// ---- the charms on the page --------------------------------------------------------------------------------------------------------------------------
auto IsCharmCode(std::uint32_t code) noexcept -> bool {   // small, large, grand, crafted sunder charm
	return code == Itm::MakeItemCode("cm1") || code == Itm::MakeItemCode("cm2") || code == Itm::MakeItemCode("cm3") || code == Itm::MakeItemCode("cs2");
}
struct Count { int charms = 0, others = 0; };
auto CountPage(Count& count) noexcept -> bool {   // UI thread
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (Bag == nullptr || Bag->getLocalPlayer(Ctx, &player) != Inv::Result::Success) return false;
	const Inv::ItemFilter filter {Inv::ItemFilterSize, 0, Itm::ContainerBit(Itm::ItemContainer::CustomPage), 0};
	const auto            visit = [](const D2RL::PluginContext*, const Itm::ItemInfo* item, void* user) noexcept -> Inv::IterationAction {
		if (item->socketParent == 0) ++(IsCharmCode(item->code) ? static_cast<Count*>(user)->charms : static_cast<Count*>(user)->others);
		return Inv::IterationAction::Continue;
	};
	return Bag->forEachInventoryItem(Ctx, player, &filter, visit, &count) == Inv::Result::Success;
}

// One line in the chat for each start of the game, two seconds after a character with charms on the page came into a game (then all his items are there).
bool Said = false, Asked = false;   // UI thread
void __cdecl SayIt(const D2RL::PluginContext*, void*) noexcept {
	Asked = false;
	Count count;
	if (Said || !Holding.load() || !CountPage(count) || count.charms == 0) return;
	Said = true;
	try {
		const std::string one = count.charms == 1 ? "Your charm is safe. " : "Your " + std::to_string(count.charms) + " charms are safe. ";
		std::string line = one + Texts[Why.load()].chat;
		if (count.charms == 1) if (const auto at = line.find("them"); at != std::string::npos) line.replace(at, 4, "it");
		if (Chat != nullptr) (void)Chat->postLocalLine(Ctx, line.c_str());
		Ctx->LogInfo(("Charm page: " + line).c_str());
	} catch (...) {}
}
void __cdecl OnLevel(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	if (Said || Asked || !Holding.load() || threads == nullptr) return;
	Asked = (D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceRunOnUiThreadAfterFieldEnd) ? threads->runOnUiThreadAfter(Ctx, 2000, SayIt, nullptr)
		: threads->runOnUiThread(Ctx, SayIt, nullptr)) == D2RL::Threads::Result::Success;
}

void __cdecl Report(const D2RL::PluginContext* c, void*) noexcept {
	try {
		const Qol qol = LookAtQol();
		std::string line = "Charm page: ";
		if (Grip.Holds()) {
			Inv::PlayerPageConfigurationInfo info {};
			info.structSize = Inv::PlayerPageConfigurationInfoSize;
			const auto r = Bag->getPlayerPageConfigurationInfo(Ctx, Handle, &info);
			line += "held by the UI Bundle, ";
			line += r == Inv::Result::Success ? std::to_string(info.width) + " x " + std::to_string(info.height) + ", in the save " + ((info.flags & Inv::PlayerPageConfigurationInfoFlagSaveLoadProtected) != 0 ? "protected" : "NOT PROTECTED")
				: "its size can not be read (result " + std::to_string(static_cast<unsigned>(r)) + ")";
			line += std::string(", charms that work: ") + RuleText(Grip.charms ? Wanted : Work::Inventory) + ", nothing can go in: " + (Grip.items ? "yes" : "NO");
		} else line += qol.seen.Has() ? "held by the QoL Bundle" : qol.his ? "of Dimentio's plugin" : qol.seen.active ? "not held by us, the QoL Bundle does not have it" : "held by nobody";
		line += std::string(" | QoL Bundle ") + (!qol.seen.active ? "not there" : !qol.knows ? "an older one" : Module.There() ? "connected" : "there, not connected");
		if (Grip.failed != Step::None) line += " | step " + std::to_string(static_cast<int>(Grip.failed)) + " refused, result " + std::to_string(Grip.result);
		Count count;
		line += CountPage(count) ? " | on the page: " + std::to_string(count.charms) + " charms" + (count.others != 0 ? ", " + std::to_string(count.others) + " OTHER ITEMS" : "") : " | no character";
		c->WriteConsoleMessage(line.c_str());
		c->LogInfo(line.c_str());
	} catch (...) {}
}

// ---- services --------------------------------------------------------------------------------------------------------------------------------------
// The Lock of the QoL Bundle (service "item-lock", see there why it is ours). Held over the call, so nobody runs in a plugin that unloads.
std::mutex                LockHold;
SkItemLock::CharmLockedFn LockAsk     = nullptr;
SkItemLock::RefusedFn     LockRefused = nullptr;

void __cdecl SetLock(SkItemLock::CharmLockedFn locked, SkItemLock::RefusedFn refused) noexcept {
	const std::lock_guard<std::mutex> guard(LockHold);
	LockAsk     = refused != nullptr ? locked : nullptr;
	LockRefused = refused;
}
const SkItemLock::Table LockTable {sizeof(SkItemLock::Table), SetLock};

void __cdecl SetFunctions(const SkCharmPage::Functions* functions) noexcept { Module.Set(functions); }
const SkCharmPage::Table PageTable {sizeof(SkCharmPage::Table), SetFunctions};

void Publish(const char* name, std::uint32_t version, const void* table, std::uint32_t size, const char* without) {
	D2RL::PluginCommunication::PublishServiceRequest rq {};
	rq.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
	rq.name           = name;
	rq.serviceVersion = version;
	rq.tableSize      = size;
	rq.table          = table;
	if (Comm == nullptr || Comm->publishService(Ctx, &rq) != D2RL::PluginCommunication::Result::Success) Ctx->LogInfo((std::string("Charm page: service ") + name + " NOT published - " + without).c_str());
}

void Listen(const D2RL::PluginContext* context) {
	const D2RL::LifecycleService* life = nullptr;
	if (context->QueryService(&life) != D2RL::ServiceQueryResult::Success) return;
	D2RL::Lifecycle::ListenerHandle handle {};
	if (D2RL::HasLifecycleServiceField(life, D2RL::LifecycleServiceRegisterPluginLoadCompleteListenerFieldEnd)) {
		D2RL::Lifecycle::PluginLoadCompleteListener end {};
		end.structSize = D2RL::Lifecycle::PluginLoadCompleteListenerSize;
		end.callback   = OnAllLoaded;
		Told           = life->registerPluginLoadCompleteListener(context, &end, &handle) == D2RL::Lifecycle::Result::Success;
	}
	if (!D2RL::HasLifecycleServiceField(life, D2RL::LifecycleServiceRequiredSize)) return;
	D2RL::Lifecycle::GameplayEventListener level {};
	level.structSize = D2RL::Lifecycle::GameplayEventListenerSize;
	level.kind       = D2RL::Lifecycle::GameplayEventKind::LevelChanged;
	level.callback   = OnLevel;
	(void)life->registerGameplayEventListener(context, &level, &handle);
}

}  // namespace

// The QoL Bundle asks these while the plugins load (charm_page_api.h).
D2RL_PLUGIN_EXPORT auto SkorbisUiCharmPageHeld() noexcept -> int {
	try { return Ctx != nullptr && Grip.Holds() && ThePage.Alive() ? 1 : 0; } catch (...) { return 0; }
}
D2RL_PLUGIN_EXPORT auto SkorbisUiCharmPageLetGo() noexcept -> int {
	if (Ctx == nullptr) return 0;
	try {
		const auto answer = SkCharmPage::UiLetsGo(ThePage, Grip, Told && !Ended);   // later nobody would look any more if the page came to somebody
		Settle("the QoL Bundle asks for it");
		return static_cast<int>(answer);
	} catch (...) { return static_cast<int>(Grip.Holds() ? SkCharmPage::LetGo::Refused : SkCharmPage::LetGo::Done); }
}
D2RL_PLUGIN_EXPORT auto SkorbisUiCharmPageTake() noexcept -> int {
	if (Ctx == nullptr) return 0;
	try {
		const bool held = SkCharmPage::UiAtEnd(LookAtQol().his, {}, ThePage, Grip);   // the QoL Bundle asks, so it does not have the page
		Settle("the QoL Bundle could not take it");
		return held ? 1 : 0;
	} catch (...) { return Grip.Holds() ? 1 : 0; }
}

void CharmPageInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	try {
		if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
		if (context->QueryService(&Chat) != D2RL::ServiceQueryResult::Success || !D2RL::HasChatCommandServiceField(Chat, D2RL::ChatCommandServicePostLocalLineFieldEnd)) Chat = nullptr;
		if (context->QueryService(&Bag) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(Bag, D2RL::InventoryServiceConfigurePlayerPageCharmPolicyFieldEnd)) {
			Bag = nullptr;
			context->LogInfo("Charm page: this D2RLoader has no pages for plugins - nothing is held.");
		}
		Listen(context);
		ReadRule();
		if (const Qol qol = LookAtQol(); Bag != nullptr) (void)SkCharmPage::UiAtLoad(qol.his, qol.seen, ThePage, Grip);
		FindWhy();
		Settle("start");
		Publish(SkCharmPage::ServiceName, SkCharmPage::Version, &PageTable, sizeof(PageTable), "Mini Views and the stat tooltips know nothing of the Charm Inventory.");
		// also without the Charm Inventory: the Chronicle tab moves charms too
		Publish(SkItemLock::ServiceName, SkItemLock::Version, &LockTable, sizeof(LockTable), "the QoL Bundle's Lock does not hold a charm the bundle moves itself.");
	} catch (...) { context->LogInfo("Charm page: the start failed."); }
}
void CharmPageReport() noexcept { if (threads != nullptr && Ctx != nullptr) (void)threads->runOnUiThread(Ctx, Report, nullptr); }

// true = the charm stays, and the player has been told
auto CharmStays(const D2RL::Items::ItemInfo& item) noexcept -> bool {
	if (!IsCharmCode(item.code)) return false;
	const std::lock_guard<std::mutex> guard(LockHold);
	if (LockAsk == nullptr || !LockAsk(static_cast<std::uint32_t>(item.container))) return false;
	LockRefused();
	return true;
}

// ---- for the other modules --------------------------------------------------------------------------------------------------------------------------
auto CharmInventoryActive() noexcept -> bool { return Module.Ask([](const SkCharmPage::Functions& f) { return f.isActive(); }, false); }
auto CharmInventoryOpen() noexcept -> bool { return Module.Ask([](const SkCharmPage::Functions& f) { return f.isOpen(); }, false); }
auto CharmInventoryPageCounts() noexcept -> bool {
	return Module.Ask([](const SkCharmPage::Functions& f) { return f.pageCounts(); }, Works.load() && Wanted != Work::Inventory);
}
auto CharmInventoryCountsInventory() noexcept -> bool {
	return Module.Ask([](const SkCharmPage::Functions& f) { return f.inventoryCounts(); }, !Works.load() || Wanted != Work::Page);
}
void CharmInventorySize(int& w, int& h) noexcept {
	std::int32_t cells[2] {10, 4};
	(void)Module.Ask([&](const SkCharmPage::Functions& f) { f.cells(&cells[0], &cells[1]); return true; }, false);
	w = cells[0];
	h = cells[1];
}
