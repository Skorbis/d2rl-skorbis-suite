// Skorbis Merc Bundle - plugin part (d2rl-skorbis-merc-bundle.dll).
//
// main.cpp owns the PluginInfo, the entry points, the shared services, the start-up log and the console command "skmercb".
// The plugin uses D2RLoader's own functions. Two things go by address for the Act 4 mercenary, both checked first (act4_merc.cpp): two
// bytes in one row of the game's NPC table, and the game function that opens the hire window. Paladin shields for the Act 3 mercenary wrap
// four game functions (class_items.cpp). Several mercenaries (several_*.cpp and
// merc_store.cpp, on at first) wrap ten game functions and call more, only when it is switched on.

#include "merc.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <string>
#include <vector>

static constexpr D2RL::PluginInfo BundleInfo {
	.infoSize    = D2RL::PluginInfoSize,
	.abiVersion  = D2RL_PLUGIN_ABI_VERSION,
	.id          = "skorbis-merc-bundle",
	.name        = "Skorbis Merc Bundle",
	.version     = SKORBIS_MERC_VERSION,
	.author      = "Skorbis",
	.description = "Extra gear slots for your mercenary, no gear lost when you hire a new one, more weapon types, a mercenary for Act 4, and up to five mercenaries at the same time.",
	.flags       = D2RL::PluginFlags::Shared | D2RL::PluginFlags::NativeHooks,   // it changes what a save can hold
};

const D2RL::ThreadService*    Threads   = nullptr;
const D2RL::UnitService*      Units     = nullptr;
const D2RL::InventoryService* Inventory = nullptr;
const D2RL::DataTableService* Tables    = nullptr;

#ifdef SKORBIS_TEST
void TestInit(const D2RL::PluginContext* context) noexcept;   // test builds only, see CMakeLists.txt
#endif

namespace {

const D2RL::PluginContext* Ctx = nullptr;

// Plugins that touch the same things as this one (id, what happens).
struct Clash { const char* id; const char* text; };
constexpr Clash Clashes[] = {
	{"multi-mercenary", "yinyin's MultiMercenary is loaded too: it brings its own merc window, keep only one of the two"},
};

// ids of the loaded D2RLoader plugins (every module with the loader's own plugin export)
auto LoadedPlugins() -> std::vector<std::string> {
	std::vector<std::string> ids;
#ifdef _WIN32
	using EnumFn = BOOL(WINAPI*)(HANDLE, HMODULE*, DWORD, LPDWORD);
	const auto enumerate = reinterpret_cast<EnumFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32EnumProcessModules")));
	if (enumerate == nullptr) return ids;
	std::vector<HMODULE> modules(1024);
	DWORD need = 0;
	if (!enumerate(GetCurrentProcess(), modules.data(), static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &need)) return ids;
	if (need / sizeof(HMODULE) < modules.size()) modules.resize(need / sizeof(HMODULE));
	using InfoFn = const D2RL::PluginInfo*(__cdecl*)() noexcept;
	for (HMODULE m : modules) {
		const auto get = reinterpret_cast<InfoFn>(reinterpret_cast<void*>(GetProcAddress(m, D2RL_PLUGIN_GET_INFO_EXPORT)));
		const D2RL::PluginInfo* info = get != nullptr ? get() : nullptr;
		if (info != nullptr && info->infoSize >= D2RL::PluginInfoRequiredSize && info->id != nullptr) ids.emplace_back(info->id);
	}
#endif
	return ids;
}

auto ClashLines() -> std::vector<std::string> {
	std::vector<std::string> lines;
	for (const auto& id : LoadedPlugins()) {
		for (const auto& c : Clashes) if (id == c.id) lines.push_back(std::string("Clash: ") + c.text + ".");
	}
	if (lines.empty()) lines.emplace_back("Clashes with other plugins: none known");
	return lines;
}

auto HeadLines(const D2RL::PluginContext* context) -> std::vector<std::string> {
	const char* loader = D2RL::GetLoaderVersion(context);
	std::string game = "unknown";
	if (context->contextSize >= sizeof(D2RL::PluginContext) && context->buildVersion != nullptr) {
		game = context->buildVersion;
		if (context->buildName != nullptr && context->buildName[0] != 0) game += std::string(" (") + context->buildName + ")";
	}
	return {
		"Skorbis Merc Bundle " SKORBIS_MERC_VERSION " (D2RLoader " + std::string(loader != nullptr ? loader : "older than 1.4.1") + ")",
		"Game " + game + ": all addresses are checked first. Act 4 mercenary: one row of the game's NPC table, one game function called. Paladin shields (Act 3): 4 function wraps. Several mercenaries: 10 function wraps",
	};
}

// the settings file changed
void SettingsChanged() noexcept {
	KeeperRefresh();
	Act4Refresh(Ctx);
	SeveralRefresh();
	try {
		Ctx->LogInfo(("Settings changed. " + KeeperStatus() + ". " + Act4Status() + ". " + MercAurasStatus() + ". " + MercDistanceStatus() + ". " + MercTownStatus() + ". " + SeveralStatus() + ".").c_str());
	} catch (...) {
	}
}

void __cdecl LogClashes(const D2RL::PluginContext* context, void*) noexcept {
	try {
		for (const auto& line : ClashLines()) context->LogInfo(line.c_str());
	} catch (...) {
	}
}

void __cdecl OnTablesLoaded(const D2RL::PluginContext* context, const D2RL::Lifecycle::DataTablesLoadedEvent*, void*) noexcept {
	SlotsReadTables(context);
	Act4ReadTables(context);
	MercSkillsReadTables(context);
	IconsInit(context);
	try {
		context->LogInfo(SlotsStatus().c_str());
		context->LogInfo(Act4Status().c_str());
		if (MercSkillsOff()) context->LogInfo(MercSkillsStatus().c_str());   // at the start of the log it was not known yet
	} catch (...) {
	}
}

void Say(const D2RL::PluginContext* context, const std::string& line) {
	context->WriteConsoleMessage(line.c_str());
	context->LogInfo(line.c_str());
}

void __cdecl SayGear(const D2RL::PluginContext* context, void*) noexcept {
	try {
		for (const auto& line : GearLines(context)) Say(context, line);
	} catch (...) {
	}
}

auto SkmercbCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	const auto* context = command->plugin;
	try {
		std::string words = command->args != nullptr ? std::string(command->args, command->argsLength) : std::string();
		words.erase(0, (std::min)(words.find_first_not_of(' '), words.size()));
		words.erase(words.find_last_not_of(' ') + 1);
		if (!words.empty() && words != "status") {
			if (SeveralCommand(words)) return D2RL::ConsoleCommandResult::Handled;
			const bool known = words == "next" || words == "dismiss" || words == "store" || words == "items";
			if (known) Say(context, "skmercb " + words + ": not possible now, only in your own game.");
			else context->WriteConsoleMessage("Commands: skmercb status | skmercb next (shows the next mercenary) | skmercb dismiss (the shown one goes at once, without a question) | skmercb items (all items into the log) | skmercb store (the stored mercenaries into the log)");
			return D2RL::ConsoleCommandResult::Handled;
		}
		for (const auto& line : HeadLines(context)) Say(context, line);
		Say(context, SlotsStatus());
		Say(context, KeeperStatus());
		Say(context, Act4Status());
		Say(context, ClassItemsStatus());
		Say(context, MercSkillsStatus());
		Say(context, MercAurasStatus());
		Say(context, MercDistanceStatus());
		Say(context, MercTownStatus());
		Say(context, MercWarcriesStatus());
		Say(context, MercWeaponsStatus());
		Say(context, SeveralStatus());
		for (const auto& line : ClashLines()) Say(context, line);
		// the host's copy of the mercenaries is the real one; as a guest there is only our own
		if (Threads == nullptr || (Threads->runOnGameThread(context, SayGear, nullptr) != D2RL::Threads::Result::Success
			&& Threads->runOnUiThread(context, SayGear, nullptr) != D2RL::Threads::Result::Success)) Say(context, "Mercenary: can not be read here");
	} catch (...) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	return D2RL::ConsoleCommandResult::Handled;
}

}  // namespace

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* {
	return &BundleInfo;
}

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
	if (context == nullptr) return false;
	using Query = D2RL::ServiceQueryResult;
	if (context->QueryService(&Threads) != Query::Success || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRequiredSize)) Threads = nullptr;
	if (context->QueryService(&Units) != Query::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceForEachUnitFieldEnd)) Units = nullptr;
	if (context->QueryService(&Inventory) != Query::Success || !D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServiceUnitItemsFieldEnd)) Inventory = nullptr;
	if (context->QueryService(&Tables) != Query::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)) Tables = nullptr;
	Ctx = context;
	CfgInit(context, SettingsChanged);
#ifdef SKORBIS_TEST
	TestInit(context);
#endif
	KeeperInit(context);
	Act4Init(context);
	ClassItemsInit(context);
	MercSkillsInit(context);
	MercAurasInit(context);
	MercDistanceInit(context);
	MercTownInit(context);
	MercWarcriesInit(context);
	MercWeaponsInit(context);
	MercWindowInit(context);
	StoreInit(context);
	StorePublish(context);
	SeveralInit(context);
	try {
		for (const auto& line : HeadLines(context)) context->LogInfo(line.c_str());
		context->LogInfo(KeeperStatus().c_str());
		context->LogInfo(ClassItemsStatus().c_str());
		context->LogInfo(MercSkillsStatus().c_str());
		context->LogInfo(MercAurasStatus().c_str());
		context->LogInfo(MercDistanceStatus().c_str());
		context->LogInfo(MercTownStatus().c_str());
		context->LogInfo(MercWarcriesStatus().c_str());
		context->LogInfo(MercWeaponsStatus().c_str());
		context->LogInfo(SeveralStatus().c_str());
	} catch (...) {
	}
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&lifecycle) == Query::Success) {
		D2RL::Lifecycle::DataTablesLoadedListener listener {};
		listener.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize;
		listener.callback   = OnTablesLoaded;
		D2RL::Lifecycle::ListenerHandle handle = 0;
		if (lifecycle->registerDataTablesLoadedListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) context->LogInfo("The loader took no table listener: the slots can not be listed.");
	}
	// The other plugins may load after this one: look for clashes once the game's UI runs. Older loaders take no such call
	// during the load; then look now ("skmercb status" looks again).
	if (Threads == nullptr || Threads->runOnUiThread(context, LogClashes, nullptr) != D2RL::Threads::Result::Success) LogClashes(context, nullptr);
	if (!context->RegisterConsoleCommand("skmercb", SkmercbCommand, "Skorbis Merc Bundle: status, next, dismiss, items, store.")) context->LogInfo("Console command skmercb could not be registered.");
	return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept { MercTownUnload(); }
