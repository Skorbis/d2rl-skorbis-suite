// Skorbis UI Bundle - module "Status HUD": the player's auras, buffs and debuffs as icons next to the mana orb, with countdowns
// and stack numbers. A port of Buff HUD 1.1.0 by MindH1ve, MIT - licenses/LICENSE-BuffHUD.txt.
// Parts: tracker.cpp (game thread: what is on the player), renderer.cpp (UI thread: our loader panel), skill_icons.cpp (skill
// -> icon sheet + frame from the game tables), display_bus.cpp (the list between them). Settings [status_hud].

#include "status_hud.h"
#include "display_bus.hpp"
#include "services.hpp"
#include "../mod_files.h"
#include "../settings_model.h"

namespace {

constexpr const char* Sect = "status_hud";
bool Running = false;

auto Note() -> const char* { return StatusHudOffNote().empty() ? nullptr : StatusHudOffNote().c_str(); }

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		E("Animation timer", Sect, "timer_animation", "sweep",
			{{"off", "Off"}, {"bars", "Bars"}, {"sweep", "Sweep"}, {"sweep_hand", "Sweep + hand"}}),
		B("Gold frame", Sect, "frame", "false"),
		E("Skill level colour", Sect, "level_color", "gold",
			{{"off", "Off"}, {"white", "White"}, {"blue", "Blue"}, {"icy_blue", "Icy blue"}, {"purple", "Purple"}, {"light_purple", "Light purple"}, {"gold", "Gold"}}),
		E("Shrine icons", Sect, "shrine_icons", "gold",
			{{"gold", "Gold"}, {"gold_colours", "Gold + colours"}, {"silver", "Silver"}, {"silver_colours", "Silver + colours"}}),
		B("Auras", Sect, "show_auras", "true"),
		B("Debuffs", Sect, "show_debuffs", "true"),
		B("Tooltips", Sect, "tooltips", "true"),
		X("A port of Buff HUD 1.1.0 by MindH1ve (MIT)."),
	};
}

void Apply() noexcept {
	BuffPanel::Systems::BuffHud::ReloadSettings();
}

void ShutdownAll() noexcept {
	BuffPanel::Systems::BuffTracker::Shutdown();
	BuffPanel::Systems::BuffHud::Shutdown();
	BuffPanel::Core::BuffDisplays().EndSession();
	BuffPanel::Core::ShutdownServices();
}

}  // namespace

auto StatusHudOffNote() noexcept -> std::string& { static std::string why; return why; }

auto StatusHudInit(const D2RL::PluginContext* context) noexcept -> bool {
	SkModel::RegisterSection({
		.name = "Status HUD",
		.desc = "Auras, buffs + debuffs with timers",
		.enSection = Sect,
		.enKey = "enabled",
		.apply = Apply,
		.items = Items,
		.note = Note,
		.dataPanel = "skorbis-ui-bundle/BuffHud",
		.dataWidget = "BuffGrid",
	});
	if (context != nullptr && SkMod::HasLayout(L"skorbis-ui-bundle\\buffhudhd.json") == SkMod::Tri::No) {
		context->LogInfo("Status HUD: off - its part of the data mod is not installed (D2RMM option Status HUD).");
		return false;
	}
	if (context == nullptr || !BuffPanel::Core::InitializeServices(context)) {
		if (context != nullptr) context->LogInfo("Status HUD: services not available - off.");
		return false;
	}
	if (!BuffPanel::Systems::BuffHud::Initialize(context) || !BuffPanel::Systems::BuffTracker::Initialize(context)) {
		if (StatusHudOffNote().empty()) StatusHudOffNote() = "Off: could not start (see the log)";
		ShutdownAll();
		return false;
	}
	Running = true;
	context->LogInfo("Status HUD on (console skstatus; port of Buff HUD 1.1.0 by MindH1ve, MIT).");
	return true;
}

void StatusHudUnload() noexcept {
	if (Running) ShutdownAll();
	Running = false;
}
