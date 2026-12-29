// Skorbis UI Bundle - module "Game Timer" ([game_timer]).
//
// The time of the current game, "00:12:34", as the last gold line of the map text (top right). It starts at 00:00:00 in every new
// game and runs until Save and Exit. Load screens do not count, and it stands still while the pause menu (Esc) is open.
// The data mod (option "Game timer") adds the text box SkGameTimer to HUDWarnings; the panel stacks its lines itself, so the
// timer stands below the game's lines and above the terror zone lines.
// SDK only (no hooks): session + pause menu from the SDK; "a load screen is up" = the game's own flag (0x847530, a plain call).
// The clock also runs with the line switched off: the XP bar's "per hour" uses it (SkorbisGameClock). Console "sktimer".

#include "bundle.h"
#include "settings_model.h"

#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdio>
#include <deque>
#include <string>

namespace {

const char* const Sect = "game_timer";

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
const D2RL::PanelService*     Panels  = nullptr;
const D2RL::UnitService*      Units   = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;

bool Enabled = true, Always = true;
std::uint32_t CfgGen = 0xFFFFFFFF;

void ReadSettings() {
	if (CfgGen == SkorbisCfgGeneration()) return;
	CfgGen  = SkorbisCfgGeneration();
	Enabled = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	Always  = SkorbisCfg(Sect, "show", "always") != "map";
}

// ---- the game (D2R 3.4.95032): true while a load screen is up ----------------------------------------------------------------
constexpr std::uint64_t LoadingRva = 0x847530;
constexpr std::uint8_t  LoadingBytes[] = {0x0F, 0xB6, 0x05, 0x61, 0x8C, 0xBF, 0x02, 0xC3};
using LoadingFn = bool(__fastcall*)();
LoadingFn Loading = nullptr;

// ---- the clock (UI thread) -----------------------------------------------------------------------------------------------------
enum class Phase { Menus, Loading, Paused, Running };
const char* const PhaseNames[] = {"no game", "load screen", "pause menu", "running"};
Phase         State      = Phase::Menus;
std::uint64_t Generation = 0;   // the game this time belongs to
std::uint64_t CountedMs  = 0;
std::uint64_t LastMs     = 0;
std::uint32_t LastLevel  = 0;
std::deque<std::string> Changes;   // sktimer: the last changes of State

auto Clock() -> std::string {
	const std::uint64_t s = CountedMs / 1000;
	char text[32];
	std::snprintf(text, sizeof(text), "%02llu:%02llu:%02llu", s / 3600, s / 60 % 60, s % 60);
	return text;
}

// Options, Chronicle and Wiki keep the pause menu flag; the Loot Filter page (also from the Esc menu) only blocks the world
constexpr std::uint32_t PauseFlags = D2RL::Panels::UiPauseMenuOpen | D2RL::Panels::UiBlocksWorldActions;

auto ReadPhase(const D2RL::PluginContext* context, std::uint64_t& generation, std::uint32_t& level) -> Phase {
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	if (Units->getSessionInfo(context, &session) != D2RL::Units::Result::Success) return Phase::Menus;
	generation = session.generation;
	if (Loading != nullptr && Loading()) return Phase::Loading;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo unit {};
	unit.structSize = D2RL::Units::UnitInfoSize;
	if (Units->getLocalPlayer(context, &player) != D2RL::Units::Result::Success
		|| Units->getUnitInfo(context, player, &unit) != D2RL::Units::Result::Success || unit.levelId == 0) return Phase::Loading;
	level = unit.levelId;
	D2RL::Panels::UiState ui {};
	ui.structSize = D2RL::Panels::UiStateSize;
	if (Panels->getUiState(context, &ui) == D2RL::Panels::Result::Success && (ui.flags & PauseFlags) != 0) return Phase::Paused;
	return Phase::Running;
}

void Tick(const D2RL::PluginContext* context) {
	std::uint64_t generation = Generation;
	std::uint32_t level = LastLevel;
	const Phase now = ReadPhase(context, generation, level);
	const std::uint64_t ms = SkorbisNowMs(), passed = LastMs != 0 ? ms - LastMs : 0;
	LastMs = ms;
	if (now != Phase::Menus && generation != Generation) {
		Generation = generation;
		CountedMs = 0;
	} else if (now == Phase::Running && State == Phase::Running && (level == LastLevel || passed < 500)) {
		CountedMs += passed;   // a long gap with a new area = a load screen between two looks
	}
	LastLevel = level;
	if (now != State) {
		State = now;
		Changes.push_back(Clock() + " " + PhaseNames[static_cast<int>(now)]);
		if (Changes.size() > 12) Changes.pop_front();
	}
}

// ---- the line --------------------------------------------------------------------------------------------------------------------
bool Found = false;

void ShowLine(const D2RL::PluginContext* context) {
	D2RL::Widgets::WidgetHandle panel = D2RL::Widgets::InvalidHandle, box = D2RL::Widgets::InvalidHandle;
	Found = widgets->findPanel(context, "HUDWarnings", &panel) == D2RL::Widgets::Result::Success
		&& widgets->findWidget(context, panel, "SkGameTimer", &box) == D2RL::Widgets::Result::Success;
	if (!Found) return;
	// the small map puts the time into the game's own text; an invisible line of the panel takes no room
	const bool inText = SkorbisMapTextSplit();
	D2RL::Widgets::WidgetHandle wrapper = D2RL::Widgets::InvalidHandle;
	if (widgets->findWidget(context, panel, "SkGameTimerWrapper", &wrapper) == D2RL::Widgets::Result::Success) {
		D2RL::Widgets::State ws {};
		if (widgets->getWidgetState(context, wrapper, &ws) == D2RL::Widgets::Result::Success && ws.visible == inText) (void)widgets->setWidgetVisible(context, wrapper, !inText);
	}
	bool show = Enabled && State != Phase::Menus && !inText;
	if (show && !Always) {
		D2RL::Overlay::AutomapInfo map {};
		map.structSize = D2RL::Overlay::AutomapInfoSize;
		show = Overlay->getAutomapInfo(context, &map) == D2RL::Overlay::Result::Success && map.shown != 0;
	}
	D2RL::Widgets::State st {};
	if (widgets->getWidgetState(context, box, &st) == D2RL::Widgets::Result::Success && st.visible != show) (void)widgets->setWidgetVisible(context, box, show);
	if (!show) return;
	const std::string text = (SkorbisMapLabels() ? "Timer: " : "") + Clock();
	char now[64] {};
	std::uint32_t need = 0;
	if (widgets->getText(context, box, now, sizeof(now), &need) != D2RL::Widgets::Result::Success || text != now) (void)widgets->setText(context, box, text.c_str());
}

std::atomic_bool Queued {false};
std::uint64_t    LastPoll = 0;   // overlay thread

void __cdecl Poll(const D2RL::PluginContext* context, void*) noexcept {
	Queued.store(false);
	ReadSettings();
	Tick(context);
	ShowLine(context);
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame*, void*) noexcept {
	const std::uint64_t now = SkorbisNowMs();
	if (now - LastPoll < 100 || Queued.exchange(true)) return;
	LastPoll = now;
	if (threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	std::string line = "sktimer: " + std::string(Enabled ? "on" : "off") + ", " + Clock() + ", " + PhaseNames[static_cast<int>(State)]
		+ (Loading != nullptr ? "" : ", load screens COUNT (the game code is different)") + (Found ? "" : ", text box not found") + "; changes:";
	for (const auto& c : Changes) line += " [" + c + "]";
	context->LogInfo(line.c_str());
	context->WriteConsoleMessage(line.c_str());
}

auto SktimerCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {E("Show", Sect, "show", "always", {{"always", "Always"}, {"map", "With the map"}}),
		X("Time of this game. A new game starts at 00:00:00."), X("Stops in load screens and in the Esc menu.")};
}

}  // namespace

auto SkorbisGameClock(std::uint64_t& game, std::uint64_t& countedMs) noexcept -> bool {
	if (State == Phase::Menus || Generation == 0) return false;
	game = Generation;
	countedMs = CountedMs;
	return true;
}

auto SkorbisGameRunning() noexcept -> bool { return State == Phase::Running; }
auto SkorbisInWorld() noexcept -> bool { return State == Phase::Running || State == Phase::Paused; }

auto SkorbisGameTimerText(std::string& text) noexcept -> bool {
	if (!Enabled || State == Phase::Menus) return false;
	text = Clock();
	return true;
}

auto GameTimerInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Game Timer",
		.desc = "Time of this game under the map text",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.dataPanel = "HUDWarnings",
		.dataWidget = "SkGameTimer",
	});
	ReadSettings();
	if (context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetSessionInfoFieldEnd)
		|| context->QueryService(&Panels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd)
		|| context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceGetAutomapInfoFieldEnd)) {
		context->LogInfo("Game Timer: needs D2RLoader 1.4.2 or newer - off.");
		return false;
	}
	if (SkCall::May(context, LoadingRva, LoadingBytes)) Loading = reinterpret_cast<LoadingFn>(context->exeBase + LoadingRva);
	else context->LogInfo("Game Timer: the game's load screen flag is different - load screens count.");
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, 0, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		context->LogInfo("Game Timer: overlay callback refused - off.");
		return false;
	}
	if (!context->RegisterConsoleCommand("sktimer", SktimerCommand, "Skorbis: Game Timer state (time, what stops it, the last changes)."))
		context->LogInfo("Game Timer: console command sktimer could not be registered.");
	context->LogInfo("Game Timer on (console sktimer).");
	return true;
}

void GameTimerUnload() noexcept {
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
