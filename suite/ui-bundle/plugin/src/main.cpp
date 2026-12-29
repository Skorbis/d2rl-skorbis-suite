// Skorbis UI Bundle - plugin part (d2rl-skorbis-ui-bundle.dll).
//
// One plugin that carries the Skorbis UI features as modules. main.cpp owns the PluginInfo, the entry points, the shared
// services, the ONE UI message listener (forwarded to the modules) and the console command "skui".
// The window changes (grids, windows, HUD parts) come from the D2RMM data part "Skorbis UI Bundle"; without them the modules
// find no widgets and do nothing.
//
// A module registers its Options > Extensions section in its Init (SkModel::RegisterSection, settings_model.h); the sections are
// then sorted A-Z (SkModel::SortSections) and published for the Extensions tab of the Skorbis Safeguards Bundle
// (extensions_service.cpp).

#include "bundle.h"
#include "extensions_service.h"
#include "settings_model.h"

#include <cstdio>
#include <string>

static constexpr D2RL::PluginInfo BundleInfo {
	.infoSize    = D2RL::PluginInfoSize,
	.abiVersion  = D2RL_PLUGIN_ABI_VERSION,
	.id          = "skorbis-ui-bundle",
	.name        = "Skorbis UI Bundle",
	.version     = SKORBIS_BUNDLE_VERSION,
	.author      = "Skorbis",
	.description = "Skorbis UI: a plugin with toggleable modules. Settings in Options > Extensions.",
	.flags       = D2RL::PluginFlags::Shared | D2RL::PluginFlags::NativeHooks,   // Monster HUD + Floating Numbers inline hooks
};

const D2RL::WidgetService*      widgets = nullptr;
const D2RL::ThreadService*      threads = nullptr;
const D2RL::SharedEventService* events  = nullptr;

static bool servicePublished = false;
static bool statTipsOn       = false;
static bool mercTipsOn       = false;

static auto __cdecl OnUiMessage(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	if (StashSearchOnUiMessage(event)) return D2RL::SharedEvents::UiMessageAction::Consume;
	MonsterDisplayOnUiMessage(context);
	WikiPadOnUiMessage(event);
	StatBookOnUiMessage(event);
	if (statTipsOn) StatTipsOnUiMessage(context, event);
	if (mercTipsOn) MercTipsOnUiMessage(context, event);
	return D2RL::SharedEvents::UiMessageAction::Continue;
}

// "skui": version, bundle switch, modules; "skui reload" re-reads the toml first.
static auto SkuiCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string args = command->args != nullptr ? std::string(command->args, command->argsLength) : std::string();
	if (args.find("reload") != std::string::npos) {
		SkorbisCfgReload();
	}
	std::string modules;
	for (const auto& s : SkModel::Sections()) {
		modules += modules.empty() ? "" : ", ";
		modules += s.name;
		modules += SkModel::SectionOn(s) ? " on" : " off";
	}
	// loader version: null before D2RLoader 1.4.1 (SDK 0.5.0 context field)
	const char* loader = D2RL::GetLoaderVersion(command->plugin);
	char line[640];
	std::snprintf(line, sizeof(line), "Skorbis UI Bundle %s (SDK %s, D2RLoader %s): bundle %s, settings for Options > Extensions %s, modules: %s%s",
		SKORBIS_BUNDLE_VERSION, D2RL_SDK_VERSION, loader != nullptr ? loader : "older than 1.4.1",
		SkorbisBundleOn() ? "on" : "off", servicePublished ? "published" : "NOT published", modules.empty() ? "none yet" : modules.c_str(),
		args.find("reload") != std::string::npos ? " (toml re-read)" : "");
	command->plugin->WriteConsoleMessage(line);
	command->plugin->LogInfo(line);
	const std::string input = "Skorbis UI Bundle: " + SkInputStatus();
	command->plugin->WriteConsoleMessage(input.c_str());
	command->plugin->LogInfo(input.c_str());
	CharmPageReport();
	return D2RL::ConsoleCommandResult::Handled;
}

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* {
	return &BundleInfo;
}

// A mark for the Skorbis QoL Bundle: Map Signs, Perfect Items and the other marks are there, not in this DLL. Only asked if it is there, never called,
// so it is true in any load order and with every module off. An older UI Bundle lacks it, and the QoL Bundle keeps its own marks off then (old_ui.h).
D2RL_PLUGIN_EXPORT void SkorbisUiMarksAreInQol() noexcept {}

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
	if (context == nullptr) {
		return false;
	}
	SkorbisCfgInit(context);
	CharmPageInit(context);   // first of all, whatever is switched off or missing: no page = the charms in it are taken out of the character
	const bool ok =
		context->QueryService(&widgets) == D2RL::ServiceQueryResult::Success
		&& D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetTextFieldEnd)
		&& context->QueryService(&threads) == D2RL::ServiceQueryResult::Success
		&& D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceRequiredSize)
		&& context->QueryService(&events) == D2RL::ServiceQueryResult::Success
		&& D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize);
	if (!ok) {
		// Stay loaded but inactive, so D2RLoader shows no error on every start.
		context->LogInfo("Skorbis UI Bundle " SKORBIS_BUNDLE_VERSION ": this D2RLoader lacks the needed UI services - inactive.");
		return true;
	}

	SkorbisCfgWatch(context);   // D2RLoader 1.4.2+: changes from outside (the Extensions tab, hand edits) apply at once
	// mouse, wheel and typing for the modules below (nothing is watched before the first window opens); older loaders: window procedure
	(void)SkInputInit(context, true);
	// modules: Init (registers its Extensions section) before the service is published
	(void)StatBookInit(context);
	(void)StashSearchInit(context);
	(void)ChronicleTabInit(context);
	WikiPadInit(context);
	(void)BeltNotchesInit(context);
	(void)OrbValuesInit(context);
	(void)ItemQuantityInit(context);
	(void)AlwaysSocketsInit(context);
	(void)RuneUpgradesInit(context);
	(void)AreaLevelInit(context);
	(void)GameTimerInit(context);
	(void)SmallMapInit(context);   // after the timer: uses its clock
	(void)XpBarInit(context);   // after the timer: "per hour" uses its clock
	LargeStripInit(context);
	(void)MiniViewsInit(context);
	(void)InventorySlotsInit(context);
	NativeStatsInit(context);   // Stat Tooltips: byte-checked game calls (player / merc units, states, items)
	NativeSkillInit(context);
	statTipsOn = StatTipsInit(context);
	if (statTipsOn) PlusTipsInit(context);
	(void)MonsterDisplayInit(context);
	(void)FloatingNumbersInit(context);
	(void)StatusHudInit(context);   // after NativeStatsInit / NativeSkillInit (proc countdown uses the skill level)
	mercTipsOn = statTipsOn && MercTipsInit(context);
	SkModel::SortSections();   // the Extensions tab lists the modules A-Z
	servicePublished = SkExtPublish(context, {"Skorbis UI Bundle", SKORBIS_BUNDLE_VERSION, SkorbisCfgReload});

	if (!context->RegisterConsoleCommand("skui", SkuiCommand, "Skorbis UI Bundle: version, bundle switch, modules ('skui reload' re-reads the toml).")) {
		context->LogInfo("Skorbis UI Bundle: console command skui could not be registered.");
	}

	const D2RL::SharedEvents::UiMessageListener listener {
		.structSize = D2RL::SharedEvents::UiMessageListenerSize,
		.callback   = OnUiMessage,
	};
	D2RL::SharedEvents::ListenerHandle handle = D2RL::SharedEvents::InvalidHandle;
	if (events->registerUiMessageListener(context, &listener, &handle) != D2RL::SharedEvents::Result::Success) {
		context->LogInfo("Skorbis UI Bundle " SKORBIS_BUNDLE_VERSION ": could not register the UI message listener - inventory buttons and stat tooltips inactive.");
		return true;
	}
	context->LogInfo("Skorbis UI Bundle " SKORBIS_BUNDLE_VERSION " active (console: skui).");
	return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
	StatBookUnload();
	StashSearchUnload();
	ChronicleTabUnload();
	WikiPadUnload();
	BeltNotchesUnload();
	OrbValuesUnload();
	ItemQuantityUnload();
	AlwaysSocketsUnload();
	RuneUpgradesUnload();
	AreaLevelUnload();
	GameTimerUnload();
	SmallMapUnload();
	XpBarUnload();
	LargeStripUnload();
	MiniViewsUnload();
	StatusHudUnload();
	FloatingNumbersUnload();
	PlusTipsUnload();
	MonsterDisplayUnload();
	InventorySlotsUnload();
	SkWndUnload();
}
