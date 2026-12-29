// Skorbis QoL Bundle - is a game running, and which one? SDK only, but for the game's own flag "a load screen is up" (0x847530 on
// D2R 3.4.95032, a plain call after a byte check; other game code = load screens are not noticed). UI thread only.

#include "qol.h"
#include "game_call.h"

#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/units.h>

namespace {

constexpr std::uint64_t LoadingRva = 0x847530;
constexpr std::uint8_t  LoadingBytes[] {0x0F, 0xB6, 0x05, 0x61, 0x8C, 0xBF, 0x02, 0xC3};
using LoadingFn = bool(__fastcall*)();

const D2RL::PluginContext* Ctx     = nullptr;
const D2RL::UnitService*   Units   = nullptr;
bool                       UiState = false;   // the loader tells about the pause menu
LoadingFn                  Loading = nullptr;

}  // namespace

auto GameNumber(std::uint64_t& game) noexcept -> bool {
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	if (Units == nullptr || Units->getSessionInfo(Ctx, &session) != D2RL::Units::Result::Success || session.generation == 0) return false;
	game = session.generation;
	return true;
}

auto GameRunning() noexcept -> bool {
	std::uint64_t game = 0;
	if (!GameNumber(game) || (Loading != nullptr && Loading())) return false;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo unit {};
	unit.structSize = D2RL::Units::UnitInfoSize;
	if (Units->getLocalPlayer(Ctx, &player) != D2RL::Units::Result::Success || Units->getUnitInfo(Ctx, player, &unit) != D2RL::Units::Result::Success || unit.levelId == 0) return false;
	D2RL::Panels::UiState ui {};
	ui.structSize = D2RL::Panels::UiStateSize;
	// Options, Chronicle and Wiki keep the pause menu flag; the Loot Filter page only blocks the world
	return !UiState || Panels->getUiState(Ctx, &ui) != D2RL::Panels::Result::Success
		|| (ui.flags & (D2RL::Panels::UiPauseMenuOpen | D2RL::Panels::UiBlocksWorldActions)) == 0;
}

void GameStateInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetSessionInfoFieldEnd)) Units = nullptr;
	UiState = D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd);
	if (SkCall::May(context, LoadingRva, LoadingBytes)) Loading = reinterpret_cast<LoadingFn>(context->exeBase + LoadingRva);
	else context->LogInfo("The game's load screen flag is different - load screens are not noticed.");
}
