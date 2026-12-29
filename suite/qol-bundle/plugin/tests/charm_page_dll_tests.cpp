// The charm page in the real DLL of the UI Bundle, loaded into a pretend loader: no game. Nothing is written but a folder below the temp folder.
//   charm_page_dll_tests <d2rl-skorbis-ui-bundle.dll>
// The pretend QoL Bundle is charm_page_fake_qol.cpp (one with the export, one without = an older one).
#include "../src/charm_page_api.h"
#include "../src/charm_page_rule.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace fs  = std::filesystem;
namespace Inv = D2RL::Inventory;
namespace Pc  = D2RL::PluginCommunication;

namespace {

int  Checks = 0, Faults = 0;
void Check(bool ok, const std::string& what) {
	++Checks;
	if (!ok) { ++Faults; std::printf("  FAULT: %s\n", what.c_str()); }
}

// ---- the pretend loader ----------------------------------------------------------------------------------------------------------------------------
struct World {
	bool        page = false, sized = false, policy = false, loading = true;
	std::uint32_t w = 0, h = 0;
	Inv::PlayerPageCharmPolicy work = Inv::PlayerPageCharmPolicy::StockInventoryOnly;
	Inv::ItemPolicyCallback    admits = nullptr;
	bool        othersPage = false;                       // the one page of the save is taken
	std::string refuse;                                   // this call is refused
	bool        endListener = true;                       // it takes the listener
	D2RL::Lifecycle::PluginLoadCompleteCallback atEnd = nullptr;
	D2RL::Lifecycle::GameplayEventCallback      level = nullptr;
	Pc::PluginState qolState = Pc::PluginState::Active;
	bool        qolListed = false, hisListed = false;
	Pc::PluginState hisState = Pc::PluginState::Active;
	std::string toml, log;
	std::vector<std::string> chat, services;
	int         charms = 0;
	D2RL::Threads::Callback late = nullptr;
} W;

using R = Inv::Result;
auto __cdecl Register(const D2RL::PluginContext*, const Inv::PlayerPageRegistration* page, Inv::PageRegistrationHandle* handle) noexcept -> R {
	*handle = Inv::InvalidHandle;
	if (W.refuse == "register") return R::Unavailable;
	if (W.page || W.othersPage || std::string(page->logicalId) != "charms") return R::Conflict;
	W.page = true; W.sized = W.policy = false; W.work = Inv::PlayerPageCharmPolicy::StockInventoryOnly;
	*handle = 77;
	return R::Success;
}
auto __cdecl Unregister(const D2RL::PluginContext*, Inv::PageRegistrationHandle handle) noexcept -> R {
	if (W.refuse == "unregister") return R::Busy;
	if (!W.page || handle != 77) return R::NotFound;
	W.page = W.sized = false;
	return R::Success;
}
auto __cdecl Registration(const D2RL::PluginContext*, Inv::PageRegistrationHandle handle, Inv::PageRegistrationInfo* info) noexcept -> R {
	if (!W.page || handle != 77) return R::NotFound;
	info->state = W.loading ? Inv::PageRegistrationState::Staged : Inv::PageRegistrationState::Active;
	return R::Success;
}
auto __cdecl Configure(const D2RL::PluginContext*, Inv::PageRegistrationHandle, const Inv::PlayerPageConfiguration* cells) noexcept -> R {
	if (W.refuse == "size") return R::Unavailable;
	W.sized = true; W.w = cells->width; W.h = cells->height;
	return R::Success;
}
auto __cdecl ItemPolicy(const D2RL::PluginContext*, const Inv::PlayerPageItemPolicy* policy) noexcept -> R {
	if (W.refuse == "policy") return R::Unavailable;
	W.policy = true; W.admits = policy->callback;
	return R::Success;
}
auto __cdecl CharmPolicy(const D2RL::PluginContext*, const Inv::PlayerPageCharmPolicyConfiguration* rule) noexcept -> R {
	if (!W.loading) return R::Busy;
	if (W.refuse == "charms") return R::Unavailable;
	W.work = rule->policy;
	return R::Success;
}
auto __cdecl LocalPlayer(const D2RL::PluginContext*, D2RL::PlayerHandle* player) noexcept -> R { *player = 5; return R::Success; }
auto __cdecl EachItem(const D2RL::PluginContext* c, D2RL::PlayerHandle, const Inv::ItemFilter* filter, Inv::ItemCallback visit, void* user) noexcept -> R {
	if (filter == nullptr || filter->containerMask != D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::CustomPage)) return R::InvalidArgument;
	for (int i = 0; i < W.charms; ++i) {
		D2RL::Items::ItemInfo item {};
		item.code = D2RL::Items::MakeItemCode("cm1");
		(void)visit(c, &item, user);
	}
	return R::Success;
}
auto __cdecl EachPlugin(const D2RL::PluginContext*, Pc::PluginListCallback visit, void* user, std::uint32_t*) noexcept -> Pc::Result {
	const Pc::PluginListEntry entry {Pc::PluginListEntrySize, W.qolState, SkCharmPage::QolId, "QoL", "0.0.0"};
	if (W.qolListed) (void)visit(&entry, user);
	const Pc::PluginListEntry his {Pc::PluginListEntrySize, W.hisState, SkCharmPage::HisId, "Charm Inventory", "1.1.0"};
	if (W.hisListed) (void)visit(&his, user);
	return Pc::Result::Success;
}
auto __cdecl Publish(const D2RL::PluginContext*, const Pc::PublishServiceRequest* rq) noexcept -> Pc::Result { W.services.emplace_back(rq->name); return Pc::Result::Success; }
auto __cdecl OnEnd(const D2RL::PluginContext*, const D2RL::Lifecycle::PluginLoadCompleteListener* l, D2RL::Lifecycle::ListenerHandle*) noexcept -> D2RL::Lifecycle::Result {
	if (!W.endListener) return D2RL::Lifecycle::Result::Unavailable;
	W.atEnd = l->callback;
	return D2RL::Lifecycle::Result::Success;
}
auto __cdecl OnGameplay(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEventListener* l, D2RL::Lifecycle::ListenerHandle*) noexcept -> D2RL::Lifecycle::Result {
	if (l->kind == D2RL::Lifecycle::GameplayEventKind::LevelChanged) W.level = l->callback;
	return D2RL::Lifecycle::Result::Success;
}
auto __cdecl Say(const D2RL::PluginContext*, const char* text) noexcept -> D2RL::ChatCommands::Result { W.chat.emplace_back(text); return D2RL::ChatCommands::Result::Success; }
auto __cdecl Later(const D2RL::PluginContext*, std::uint32_t, D2RL::Threads::Callback call, void*) noexcept -> D2RL::Threads::Result { W.late = call; return D2RL::Threads::Result::Success; }

D2RL::InventoryService           Bag {};
D2RL::PluginCommunicationService Comm {};
D2RL::LifecycleService           Life {};
D2RL::ChatCommandService         Chat {};
D2RL::ThreadService              Threads {};
D2RL::WidgetService              Widgets {};
template <class Service>
void Head(Service& s) { s.serviceSize = sizeof(Service); s.serviceVersion = Service::AbiVersion; }

auto __cdecl Query(const D2RL::PluginContext*, D2RL::ServiceId id, std::uint32_t, const void** out) noexcept -> D2RL::ServiceQueryResult {
	// no shared events: the bundle stops after the page, so none of its other modules runs here
	*out = id == D2RL::ServiceId::Inventory ? static_cast<const void*>(&Bag) : id == D2RL::ServiceId::PluginCommunication ? &Comm : id == D2RL::ServiceId::Lifecycle ? &Life
		: id == D2RL::ChatCommandService::Id ? &Chat : id == D2RL::ServiceId::Thread ? &Threads : id == D2RL::ServiceId::Widget ? static_cast<const void*>(&Widgets) : nullptr;
	return *out != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable;
}
void __cdecl Log(const D2RL::PluginContext*, const char* text) noexcept { W.log += std::string(text) + "\n"; }
auto __cdecl ReadConfig(const D2RL::PluginContext*, char* out, std::uint32_t size, std::uint32_t*) noexcept -> bool {
	if (W.toml.size() + 1 > size) return false;
	std::memcpy(out, W.toml.c_str(), W.toml.size() + 1);
	return true;
}

// ---- one start of the bundle ------------------------------------------------------------------------------------------------------------------------
fs::path Folder;
struct Bundle {
	HMODULE             dll = nullptr;
	D2RL::PluginApi     api {};
	D2RL::PluginContext context {};
	std::wstring        config = (Folder / "config" / "skorbis-ui-bundle.toml").wstring();

	explicit Bundle(const World& world) {
		W                       = world;
		api.apiSize             = sizeof(api);
		api.logInfo = api.logWarn = api.logError = Log;
		api.readConfig          = ReadConfig;
		api.queryService        = Query;
		context.contextSize     = sizeof(context);
		context.abiVersion      = D2RL_PLUGIN_ABI_VERSION;
		context.api             = &api;
		context.pluginConfigPath = config.c_str();
		dll = LoadLibraryW((Folder / "plugins" / "d2rl-skorbis-ui-bundle.dll").c_str());
		const auto load = reinterpret_cast<D2RL::LoadPluginFn>(reinterpret_cast<void*>(GetProcAddress(dll, "D2RLoaderLoadPlugin")));
		Check(load != nullptr && load(&context), "the bundle loads");
		W.loading = false;
	}
	~Bundle() { FreeLibrary(dll); Check(GetModuleHandleW(L"d2rl-skorbis-ui-bundle.dll") == nullptr, "a fresh DLL for the next start"); }
	Bundle(const Bundle&) = delete;
	auto operator=(const Bundle&) -> Bundle& = delete;
	auto Ask(const char* name) const -> int { return SkCharmPage::Ask(SkCharmPage::UiId, name); }
	void End() const { if (W.atEnd != nullptr) W.atEnd(&context, nullptr, nullptr); }
	void Level() const { if (W.level != nullptr) W.level(&context, nullptr, nullptr); if (const auto call = std::exchange(W.late, nullptr); call != nullptr) call(&context, nullptr); }
};
auto Held() -> bool { return W.page && W.sized; }
void Qol(const std::string& toml) {
	const fs::path file = Folder / "config" / "skorbis-qol-bundle.toml";
	if (toml.empty()) { std::error_code ec; fs::remove(file, ec); return; }
	std::ofstream(file, std::ios::binary) << toml;
}

struct FakeQol {
	HMODULE dll;
	explicit FakeQol(const wchar_t* name, int held = 0) : dll(LoadLibraryW(name)) {
		Check(dll != nullptr, "the pretend QoL Bundle is there");
		Set(held);
	}
	void Set(int held) const { if (const auto set = reinterpret_cast<void(__cdecl*)(int)>(reinterpret_cast<void*>(GetProcAddress(dll, "SetHeld"))); set != nullptr) set(held); }
	~FakeQol() { FreeLibrary(dll); }
	FakeQol(const FakeQol&) = delete;
	auto operator=(const FakeQol&) -> FakeQol& = delete;
};

using Rule = Inv::PlayerPageCharmPolicy;
void Alone() {
	World w; w.charms = 12;
	Bundle b(w);
	Check(Held() && W.w == 10 && W.h == 12 && W.policy && W.work == Rule::PlayerPageOnly, "alone: held in its own load, 10 x 12, the player's rule");
	Check(b.Ask(SkCharmPage::UiHeldExport) == 1, "alone: it says so");
	Check(W.services.size() == 2, "both services are there although the bundle has no window service");
	const Inv::ItemTypeFourCC charm[] = {Inv::MakeItemTypeFourCC("scha"), Inv::MakeItemTypeFourCC("char")}, ring[] = {Inv::MakeItemTypeFourCC("ring")};
	for (const auto& [reason, types, count, want] : {std::tuple {Inv::ItemPlacementReason::LocalMove, charm, 2U, Inv::ItemPolicyDecision::Reject}, std::tuple {Inv::ItemPlacementReason::LocalMove, ring, 1U, Inv::ItemPolicyDecision::Reject},
			std::tuple {Inv::ItemPlacementReason::SavedItemRestore, charm, 2U, Inv::ItemPolicyDecision::Allow}, std::tuple {Inv::ItemPlacementReason::SavedItemRestore, ring, 1U, Inv::ItemPolicyDecision::RemoveOnly}}) {
		const Inv::ItemPolicyRequest rq {Inv::ItemPolicyRequestSize, 0, 77, reason, count, types};
		Check(W.admits != nullptr && W.admits(&b.context, &rq, nullptr) == want, "alone: the item policy");
	}
	b.End();
	Check(Held() && W.work == Rule::PlayerPageOnly, "alone: nothing changes at the end of loading");
	b.Level(); b.Level(); b.Level();
	Check(W.chat.size() == 1 && W.chat[0] == "Your 12 charms are safe. Install the Skorbis QoL Bundle to see them.", "alone: one line in the chat: " + (W.chat.empty() ? std::string("none") : W.chat[0]));
	Check(b.Ask(SkCharmPage::UiLetGoExport) == 2 && Held(), "after the end of loading it does not let go");
}
void NoCharms() {
	Bundle b(World {});
	b.End(); b.Level();
	Check(W.chat.empty(), "no charms, no line");
	W.charms = 1;
	b.Level();
	Check(W.chat.size() == 1 && W.chat[0] == "Your charm is safe. Install the Skorbis QoL Bundle to see it.", "one charm: " + (W.chat.empty() ? std::string("none") : W.chat[0]));
}
void WithQol() {
	{
		FakeQol q(L"charm_page_fake_qol.dll", 1);
		World w; w.qolListed = w.othersPage = true; w.charms = 3;
		Bundle b(w);
		b.End(); b.Level();
		Check(!W.page && W.chat.empty() && b.Ask(SkCharmPage::UiHeldExport) == 0, "QoL has it: we do nothing");
	}
	{
		FakeQol q(L"charm_page_fake_qol.dll", 1);
		World w; w.qolListed = true; w.qolState = Pc::PluginState::Failed;
		Bundle b(w);
		Check(Held(), "QoL failed to load: held, whatever its DLL says");
	}
	{
		FakeQol q(L"charm_page_fake_qol.dll", 1);
		World w; w.qolListed = w.othersPage = true;
		Bundle b(w);
		W.othersPage = false; q.Set(0);
		b.End();
		Check(Held() && W.work == Rule::StockInventoryOnly, "QoL lost it after our load: held from the end of loading on, with the game's rule");
	}
	{
		FakeQol q(L"charm_page_fake_old_qol.dll");
		World w; w.qolListed = true; w.charms = 2;
		Bundle b(w);
		b.End(); b.Level();
		Check(Held() && W.chat.size() == 1 && W.chat[0] == "Your 2 charms are safe. Update the Skorbis QoL Bundle to see them.", "an older QoL: held, 'Update'");
	}
}
void HandOver() {
	{
		Bundle b(World {});
		Check(b.Ask(SkCharmPage::UiLetGoExport) == 1 && !W.page, "hand-over: given back");
		Check(b.Ask(SkCharmPage::UiLetGoExport) == 0, "hand-over: nothing left to give");
		FakeQol q(L"charm_page_fake_qol.dll", 1);
		W.qolListed = W.othersPage = true;
		b.End();
		Check(!W.page, "hand-over: QoL has it at the end");
	}
	{
		Bundle b(World {});
		(void)b.Ask(SkCharmPage::UiLetGoExport);
		Check(b.Ask(SkCharmPage::UiTakeExport) == 1 && Held() && W.work == Rule::StockInventoryOnly, "hand-over failed: taken again");
	}
	{
		Bundle b(World {});
		(void)b.Ask(SkCharmPage::UiLetGoExport);
		b.End();
		Check(Held(), "hand-over, then QoL's load failed: held from the end of loading on");
	}
	{
		Bundle b(World {});
		W.refuse = "unregister";
		Check(b.Ask(SkCharmPage::UiLetGoExport) == 2 && Held() && b.Ask(SkCharmPage::UiHeldExport) == 1, "the loader does not take it back: still held");
	}
	{
		World w; w.endListener = false;
		Bundle b(w);
		Check(Held() && b.Ask(SkCharmPage::UiLetGoExport) == 2 && Held(), "no notice at the end of loading: it keeps the page");
	}
}
void Steps() {
	for (const std::string step : {"register", "size", "policy", "charms"}) {
		World w; w.refuse = step;
		Bundle b(w);
		if (step == "policy" || step == "charms") Check(Held(), step + " refused: held all the same");
		else Check(!W.page && b.Ask(SkCharmPage::UiHeldExport) == 0, step + " refused: no page without cells is left behind");
		W.refuse.clear();
		b.End();
		Check(Held(), step + " refused in the load: held at the end");
	}
}
void Rules() {
	struct One { const char* ui; const char* qol; Rule want; };
	for (const One& o : {One {"", "", Rule::PlayerPageOnly}, One {"[charm_inventory]\nenabled = false\n", "", Rule::StockInventoryOnly}, One {"[bundle]\nenabled = false\n", "", Rule::StockInventoryOnly},
			One {"[charm_inventory]\nallow_inventory_charms = true\nsize = \"half\"\n", "", Rule::StockInventoryAndPlayerPage},
			One {"[charm_inventory]\nenabled = false\n", "[charm_inventory]\nenabled = true\n", Rule::PlayerPageOnly},
			One {"[bundle]\nenabled = false\n", "[charm_inventory]\nallow_inventory_charms = true # both\n", Rule::StockInventoryAndPlayerPage},
			One {"[charm_inventory]\nallow_inventory_charms = true\n", "[bundle]\nenabled = false\n[charm_inventory]\nsize = \"six\"\n", Rule::StockInventoryOnly},
			One {"[charm_inventory]\nallow_inventory_charms = true\n", "[lock]\nenabled = true\n", Rule::StockInventoryAndPlayerPage}}) {
		Qol(o.qol);
		World w; w.toml = o.ui;
		Bundle b(w);
		Check(Held() && W.w == 10 && W.h == 12 && W.work == o.want, std::string("rule: ui \"") + o.ui + "\" qol \"" + o.qol + "\": " + std::to_string(static_cast<int>(W.work)));
	}
	Qol("");
}
void His() {
	const fs::path file = Folder / "plugins" / "d2rl-charm-inv.dll";
	std::ofstream(file) << "not a DLL";
	{
		World w; w.hisListed = true; w.hisState = Pc::PluginState::Failed;
		Bundle b(w);
		Check(Held() && W.work == Rule::PlayerPageOnly, "his plugin was refused by the loader, its file is there: held in our load, the player's rule");
	}
	fs::remove(file);
	World w; w.hisListed = w.othersPage = true;
	Bundle b(w);
	b.End();
	Check(!W.page && b.Ask(SkCharmPage::UiHeldExport) == 0, "his plugin runs: we do nothing");
}

}  // namespace

auto main(int argc, char** argv) -> int {
	if (argc != 2) { std::printf("charm_page_dll_tests <d2rl-skorbis-ui-bundle.dll>\n"); return 2; }
	Folder = fs::temp_directory_path() / ("skorbis-charm-page-" + std::to_string(GetCurrentProcessId()));
	fs::create_directories(Folder / "plugins");
	fs::create_directories(Folder / "config");
	fs::copy_file(argv[1], Folder / "plugins" / "d2rl-skorbis-ui-bundle.dll");
	Head(Bag); Head(Comm); Head(Life); Head(Chat); Head(Threads); Head(Widgets);
	Bag.registerPlayerPage = Register; Bag.unregisterPlayerPage = Unregister; Bag.getRegistrationInfo = Registration; Bag.configurePlayerPage = Configure;
	Bag.configurePlayerPageItemPolicy = ItemPolicy; Bag.configurePlayerPageCharmPolicy = CharmPolicy; Bag.getLocalPlayer = LocalPlayer; Bag.forEachInventoryItem = EachItem;
	Comm.publishService = Publish; Comm.forEachPlugin = EachPlugin;
	Life.registerPluginLoadCompleteListener = OnEnd; Life.registerGameplayEventListener = OnGameplay;
	Chat.postLocalLine = Say;
	Threads.runOnUiThreadAfter = Later;
	Alone(); NoCharms(); WithQol(); HandOver(); Steps(); Rules(); His();
	std::printf("%d checks, %d faults\n", Checks, Faults);
	std::error_code ec;
	fs::remove_all(Folder, ec);
	return Faults != 0 ? 1 : 0;
}
