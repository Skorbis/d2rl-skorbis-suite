// Skorbis QoL Bundle - plugin part (d2rl-skorbis-qol-bundle.dll).
//
// main.cpp owns the PluginInfo, the entry points, the shared services, the start-up log and the console command "skqol".
// Deposit uses only D2RLoader's own functions. The marks (Map Signs, Monster Dots, Label Signs, Ground Effects, Perfect Items) also read and call a few game
// functions by address and wrap three through the loader; Remove a Name calls four and wraps one, Stash Anywhere (once it is switched on) calls four and wraps one,
// every one after a byte check (HOOK_INVENTORY.md).

#include "qol.h"
#include "armory.h"
#include "extensions_service.h"
#include "settings_model.h"
#include "timed_states.h"

#ifdef _WIN32
#include <windows.h>
#include "item_lock.h"
#include "old_ui.h"
#include "own_places.h"
#endif

#include <atomic>
#include <cstdio>
#include <string>
#include <vector>

static constexpr D2RL::PluginInfo BundleInfo {
	.infoSize    = D2RL::PluginInfoSize,
	.abiVersion  = D2RL_PLUGIN_ABI_VERSION,
	.id          = "skorbis-qol-bundle",
	.name        = "Skorbis QoL Bundle",
	.version     = SKORBIS_QOL_VERSION,
	.author      = "Skorbis",
	.description = "Deposit into the stash, signs on the map and in the labels of drops, monster dots, light pillars, perfect items. Settings in Options > Extensions.",
	.flags       = D2RL::PluginFlags::Shared | D2RL::PluginFlags::NativeHooks,   // auto deposit after a pickup runs on the host; five function wraps
};

const D2RL::ThreadService* Threads = nullptr;
const D2RL::PanelService*  Panels  = nullptr;
const D2RL::WidgetService* Widgets = nullptr;

namespace {

const D2RL::PluginContext* Ctx = nullptr;
bool MarksReady = false;   // the loader has what the marks need

// An old Skorbis UI Bundle has the marks itself (old_ui.h). -1 = not decided: it may load after us.
std::atomic_int OldUi {-1};
void LookForOldUi() noexcept {
#ifdef _WIN32
	const int known = OldUi.load();
	if (known < 0) OldUi.store(SkOldUi::Look(known, GetModuleHandleW(SkOldUi::DllName)));
#endif
}

// the settings file changed: every part takes the new values, the log says what is on now
void SettingsChanged() noexcept {
	AutoDepositRefresh();
	ButtonRefresh();
	MassIdentifyRefresh();
	Armory::ButtonRefresh();
	BeltRefillRefresh();
	StashAnywhereRefresh();
	MapTipsRefresh();
	TownSkillsRefresh();
	BuffRefreshRefresh();
	WaypointWheelRefresh();
	LootMarksRefresh();
	PotionPickupRefresh();
	QuickNpcRefresh();
	StashUpgradeRefresh();
	CubeToolsRefresh();
	SummonsStayRefresh();
	CowWaypointRefresh();
	UberPortalsRefresh();
	TownAurasRefresh();
	OpenChestsRefresh();
	StartDifficultyRefresh();
	CharmButtonRefresh();
	ItemLockRefresh();
	TownPlacesRefresh();
	Act4PillarsRefresh();
	try {
		Ctx->LogInfo(("Settings changed. " + DepositStatus() + ". " + AutoDepositStatus() + ". " + Armory::Status() + ".").c_str());
	} catch (...) {
	}
}

// Plugins that do the same job as a part of this one (id, what happens).
struct Clash { const char* id; const char* text; };
constexpr Clash Clashes[] = {
	{"bulk-currency-deposit", "RuffnecKk's Automatic Materials Deposit is loaded too: both use Shift+D - keep only one of the two"},
	{"ruffneckk-remote-stash", "RuffnecKk's Remote Stash is loaded too: do not use it together with Stash Anywhere"},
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
		"Skorbis QoL Bundle " SKORBIS_QOL_VERSION " (D2RLoader " + std::string(loader != nullptr ? loader : "older than 1.4.1") + ")",
		"Game " + game + ": every game address of ours is byte-checked",
		DepositStatus(),
		ButtonStatus(),
		AutoDepositStatus(),
		IronGolemStatus(),
		EnchantAllStatus(),
		LeftButtonStatus(),
		ShrinesStatus(),
		SeveralCursesStatus(),
		SafeLoadingStatus(),
		MassIdentifyStatus(),
		BeltRefillStatus(),
		StashAnywhereStatus(),
		UnpersonalizeStatus(),
		SkillPointsStatus(),
		TownSkillsStatus(),
		BuffRefreshStatus(),
		WaypointWheelStatus(),
		LootMarksStatus(),
		PotionPickupStatus(),
		QuickNpcStatus(),
		StashUpgradeStatus(),
		CubeToolsStatus(),
		SummonsStayStatus(),
		CowWaypointStatus(),
		UberPortalsStatus(),
		TownAurasStatus(),
		OpenChestsStatus(),
		StartDifficultyStatus(),
		ItemLockStatus(),
		TownPlacesStatus(),
		Act4PillarsStatus(),
		CharmInventoryStatus(),
		std::string("Marks: ") + (!MarksReady ? "off - they need D2RLoader 1.4.2 or newer" : MarksNote() != nullptr ? MarksNote() : MarksOn() ? "on" : "off - the bundle is switched off"),
		Armory::Status(),
	};
}

void __cdecl LogClashes(const D2RL::PluginContext* context, void*) noexcept {
	LookForOldUi();
	if (MarksNote() != nullptr) context->LogInfo((std::string("Marks: ") + MarksNote() + ". The one that is loaded is older and has marks of its own.").c_str());
	CfgTouch();   // the marks ask again if they are on
	if (MarksReady) {
		MapLookFindSecond();
		PerfectFindSearch();
	}
	try {
		for (const auto& line : ClashLines()) context->LogInfo(line.c_str());
	} catch (...) {
	}
}

auto SkqolCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	const auto* context = command->plugin;
	const auto say = [context](const std::string& line) {
		context->WriteConsoleMessage(line.c_str());
		context->LogInfo(line.c_str());
	};
	try {
		const std::string args = command->args != nullptr ? std::string(command->args, command->argsLength) : std::string();
		if (args.rfind("armory", 0) == 0) {   // first: a build's name can hold any word
			Armory::ConsoleCommand(args.substr(6));
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (args.find("identify") != std::string::npos) {
			const bool now = args.find("now") != std::string::npos;
			if (!(now ? MassIdentifyRequest("console") : MassIdentifyCheck())) say(MassIdentifyStatus());
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (args.find("places") != std::string::npos) {
			if (args.find("log") != std::string::npos && TownPlacesLookSwitch()) say("Counts from the next new game on. \"skqol places log\" again changes it back.");
			say(TownPlacesStatus());
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (args.find("belt") != std::string::npos) {
			if (!BeltRefillCheck()) say(BeltRefillStatus());
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (args.find("stash") != std::string::npos) {
			const bool now = args.find("now") != std::string::npos;
			if (!(now ? StashAnywhereRequest("console") : StashAnywhereCheck())) say(StashAnywhereStatus());
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (args.find("deposit") != std::string::npos) {
			if (!DepositRequest("console")) say(DepositStatus());
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (args.find("check") != std::string::npos) {
			if (!DepositCheck()) say(DepositStatus());
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (args.find("difficulty") != std::string::npos) {
			if (!StartDifficultyTell()) say(StartDifficultyStatus());
			return D2RL::ConsoleCommandResult::Handled;
		}
		for (const auto& line : HeadLines(context)) if (!line.empty()) say(line);
		for (const auto& line : ClashLines()) say(line);
		say("Last deposit: " + DepositLast());
		context->WriteConsoleMessage("Commands: skqol status | skqol armory | skqol check (what a deposit would move) | skqol deposit | skqol identify (what Identify All would do) | skqol identify now | skqol belt (the columns of the belt and what would move) | skqol stash (Stash Anywhere) | skqol stash now (opens or closes it) | skqol places (Town Places) | skqol places log (only looks, moves nothing) | skqol difficulty (the buttons at the character screen)");
	} catch (...) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	return D2RL::ConsoleCommandResult::Handled;
}

}  // namespace

auto PadInUse() noexcept -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels != nullptr && D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd) && Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success
		&& (state.flags & D2RL::Panels::UiControllerInput) != 0;
}

auto OwnButtonsShown() noexcept -> SkOwnPlaces::Shown {
	return {MassIdentifyOn() && CfgBool("mass_identify", "button", true), DepositOn() && CfgBool("deposit", "inventory_button", true),
		StashAnywhereOn() && CfgBool("stash_anywhere", "button", true), SkLock::On() && CfgBool(SkLock::Sect, "button", true), Armory::On(), CharmInventoryActive()};
}

auto MarksOn() noexcept -> bool {
	LookForOldUi();
	return OldUi.load() != 1 && CfgBool("bundle", "enabled", true);
}
auto MarksNote() noexcept -> const char* { return OldUi.load() == 1 ? "Off: update the Skorbis UI Bundle" : nullptr; }

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* {
	return &BundleInfo;
}

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
	if (context == nullptr) return false;
	if (context->QueryService(&Threads) != D2RL::ServiceQueryResult::Success || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRequiredSize)) Threads = nullptr;
	if (context->QueryService(&Panels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceRegisterChildLayoutFieldEnd)) Panels = nullptr;
	if (context->QueryService(&Widgets) != D2RL::ServiceQueryResult::Success || !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceReleaseHandleFieldEnd)) Widgets = nullptr;
	Ctx = context;
	DepositSettings();
	MapSignsSettings();
	LabelSignsSettings();
	LabelBordersSettings();
	GroundFxSettings();
	WaypointCompassSettings();
	MapRevealSettings();
	MapTipsSettings();
	PerfectSettings();
	IronGolemSettings();
	EnchantAllSettings();
	LeftButtonSettings();
	ShrinesSettings();
	SeveralCursesSettings();
	SafeLoadingSettings();
	MassIdentifySettings();
	BeltRefillSettings();
	StashAnywhereSettings();
	UnpersonalizeSettings();
	SkillPointsSettings();
	TownSkillsSettings();
	BuffRefreshSettings();
	WaypointWheelSettings();
	LootMarksSettings();
	PotionPickupSettings();
	QuickNpcSettings();
	StashUpgradeSettings();
	CubeToolsSettings();
	SummonsStaySettings();
	CowWaypointSettings();
	UberPortalsSettings();
	TownAurasSettings();
	OpenChestsSettings();
	StartDifficultySettings();
	ItemLockSettings();
	TownPlacesSettings();
	Act4PillarsSettings();
	CharmInventorySettings();
	Armory::Settings();
	SkModel::SortSections();
	CfgInit(context, SettingsChanged);
	DepositInit(context);
	ButtonInit(context);
	BeltRefillInit(context);
	AutoDepositInit(context);
	IronGolemInit(context);
	(void)EnchantAllInit(context);
	(void)LeftButtonInit(context);
	(void)SkStates::Init(context);
	(void)ShrinesInit(context);
	(void)SeveralCursesInit(context);
	(void)SafeLoadingInit(context);
	(void)MassIdentifyInit(context);
	StashAnywhereInit(context);
	(void)UnpersonalizeInit(context);
	(void)MapTipsInit(context);
	(void)SkillPointsInit(context);
	(void)TownSkillsInit(context);
	(void)BuffRefreshInit(context);
	(void)WaypointWheelInit(context);
	(void)LootMarksInit(context);
	(void)PotionPickupInit(context);
	(void)QuickNpcInit(context);
	(void)StashUpgradeInit(context);
	(void)CubeToolsInit(context);
	ClickLinesInit(context);
	(void)SummonsStayInit(context);
	(void)CowWaypointInit(context);
	(void)UberPortalsInit(context);
	(void)TownAurasInit(context);
	(void)OpenChestsInit(context);
	(void)StartDifficultyInit(context);
	(void)ItemLockInit(context);
	(void)TownPlacesInit(context);
	(void)Act4PillarsInit(context);
	MarksReady = Threads != nullptr && Widgets != nullptr;
	if (MarksReady) {
		GameStateInit(context);
		MapLookInit(context);
		TipBoxInit(context);
		(void)GroundNativeInit(context);
		(void)MapSignsInit(context);
		(void)GroundFxInit(context);
		(void)WaypointCompassInit(context);
		(void)MapRevealInit(context);
		(void)LabelSignsInit(context);
		(void)LabelBordersInit(context);
		if (PerfectInit(context)) (void)PerfectFxInit(context);
	}
	(void)SkExtPublish(context, {"Skorbis QoL Bundle", SKORBIS_QOL_VERSION, CfgRead});
	Armory::Init(context);
	try {
		for (const auto& line : HeadLines(context)) if (!line.empty()) context->LogInfo(line.c_str());
	} catch (...) {
	}
	// The other plugins may load after this one: look for clashes once the game's UI runs. Older loaders take no such call
	// during the load; then look now ("skqol status" looks again).
	if (Threads == nullptr || Threads->runOnUiThread(context, LogClashes, nullptr) != D2RL::Threads::Result::Success) LogClashes(context, nullptr);
	if (!context->RegisterConsoleCommand("skqol", SkqolCommand, "Skorbis QoL Bundle: status, check, deposit, identify, belt, stash.")) context->LogInfo("Console command skqol could not be registered.");
	CharmInventoryInit(context);   // last: it takes the page with the charms, and nothing of ours may fail after that
	return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
	CharmInventoryUnload();   // first: the UI Bundle must not ask us any more
	Armory::WindowUnload();
	EnchantAllUnload();
	LeftButtonUnload();
	ShrinesUnload();
	SeveralCursesUnload();
	SafeLoadingUnload();
	SkStates::Unload();
	MassIdentifyUnload();
	StashAnywhereUnload();
	UnpersonalizeUnload();
	MapTipsUnload();
	SkillPointsUnload();
	TownSkillsUnload();
	BuffRefreshUnload();
	WaypointWheelUnload();
	LootMarksUnload();
	PotionPickupUnload();
	QuickNpcUnload();
	StashUpgradeUnload();
	CubeToolsUnload();
	ClickLinesUnload();
	SummonsStayUnload();
	CowWaypointUnload();
	UberPortalsUnload();
	TownAurasUnload();
	OpenChestsUnload();
	StartDifficultyUnload();
	ItemLockUnload();
	TownPlacesUnload();
	Act4PillarsUnload();
	ButtonUnload();
	if (!MarksReady) return;
	MapSignsUnload();
	GroundFxUnload();
	WaypointCompassUnload();
	MapRevealUnload();
	LabelBordersUnload();
	LabelSignsUnload();
	PerfectFxUnload();
	PerfectUnload();
	TipBoxUnload();
}
