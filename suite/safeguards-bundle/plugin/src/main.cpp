// Skorbis Safeguards Bundle - plugin part d2rl-skorbis-safeguards-bundle.dll: Options > Extensions and the vault.
//
// The bundle's two DLLs: aaa-plugin-settings-guard.dll (configs_plugin.cpp: puts the plugin configs back after a D2RMM Install,
// loads first) and this one - the "Extensions" tab in the game's Options window for every plugin: the Skorbis UI Bundle through
// its service (ext_link.cpp), the other Skorbis bundles and any other plugin from their own toml (other_plugins.cpp), profiles,
// Apply / Discard / Default (options_tab.cpp). The page comes from the D2RMM data part "Skorbis Safeguards Bundle".
// The vault (vault.h): items the game could not keep, the window "Vault" and the automatic rescue.
// Needs D2RLoader 1.4.2+ (SDK input listener + text session); on older loaders the page says so in one line and the vault is off.
// No game hooks, no window hook.

#include "safeguards.h"
#include "settings_model.h"
#include "vault.h"

static constexpr D2RL::PluginInfo BundleInfo {
	.infoSize    = D2RL::PluginInfoSize,
	.abiVersion  = D2RL_PLUGIN_ABI_VERSION,
	.id          = "skorbis-safeguards-bundle",
	.name        = "Skorbis Safeguards Bundle",
	.version     = SKORBIS_SAFEGUARDS_VERSION,
	.author      = "Skorbis",
	.description = "Remove a mod without losing items: what the game can not keep goes into the vault. Plus Options > Extensions: the settings of every plugin in the game.",
	.flags       = D2RL::PluginFlags::Client,
};

const D2RL::WidgetService*      widgets = nullptr;
const D2RL::ThreadService*      threads = nullptr;
const D2RL::SharedEventService* events  = nullptr;

static bool tabOn = false;

static auto __cdecl OnUiMessage(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	// the tab may consume Apply / Default / Discard and its own buttons while it is open
	if (tabOn && OptionsTabOnUiMessage(context, event)) return D2RL::SharedEvents::UiMessageAction::Consume;
	if (VaultButtonOnUiMessage(event)) return D2RL::SharedEvents::UiMessageAction::Consume;
	return D2RL::SharedEvents::UiMessageAction::Continue;
}

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* {
	return &BundleInfo;
}

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
	if (context == nullptr) return false;
	const bool ok =
		context->QueryService(&widgets) == D2RL::ServiceQueryResult::Success
		&& D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetTextFieldEnd)
		&& context->QueryService(&threads) == D2RL::ServiceQueryResult::Success
		&& D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceRequiredSize)
		&& context->QueryService(&events) == D2RL::ServiceQueryResult::Success
		&& D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize);
	if (!ok) {
		// Stay loaded but inactive, so D2RLoader shows no error on every start.
		context->LogInfo("Skorbis Safeguards Bundle " SKORBIS_SAFEGUARDS_VERSION ": this D2RLoader lacks the needed UI services - Options > Extensions inactive.");
		return true;
	}
	SkConfigCopyInit(context);
#ifdef SKORBIS_TEST
	TestInit(context);
#endif
	VaultInit(context);        // the vault and the rescue; stays off with one log line when the game or the loader is another one
	ExtLinkInit(context);      // our own toml (profile in use); the UI Bundle's service is looked for when the tab is first needed
	SharedPagesInit(context);
	OtherPluginsInit(context);  // the other plugins' pages are built when the tab first opens
	const bool inputOk = SkInputInit(context, false);   // D2RLoader 1.4.2+ only: no window hook in this bundle
	tabOn = OptionsTabInit(context, inputOk);
	VaultWindowInit(context, inputOk);
	VaultButtonInit(context);  // looks for the UI Bundle's button slots once every plugin is loaded

	const D2RL::SharedEvents::UiMessageListener listener {
		.structSize = D2RL::SharedEvents::UiMessageListenerSize,
		.callback   = OnUiMessage,
	};
	D2RL::SharedEvents::ListenerHandle handle = D2RL::SharedEvents::InvalidHandle;
	if (events->registerUiMessageListener(context, &listener, &handle) != D2RL::SharedEvents::Result::Success) {
		context->LogInfo("Skorbis Safeguards Bundle " SKORBIS_SAFEGUARDS_VERSION ": could not register the UI message listener - Options > Extensions inactive.");
		tabOn = false;
		return true;
	}
	context->LogInfo("Skorbis Safeguards Bundle " SKORBIS_SAFEGUARDS_VERSION " active (console: skext).");
	return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
	VaultArmoryUnload();
	VaultButtonUnload();
	VaultWindowUnload();
	OptionsTabUnload();
	SkWndUnload();
}
