// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// The row of buttons at the bottom of the windows Armory (QoL Bundle) and Vault (Safeguards Bundle): Vault, stash, Armory. They stand where they stand on
// the stash, so a second click on the same spot leads back.
//
// A window remembers where the player came from (Start): the stash at a chest, Stash Anywhere, or nowhere (its hotkey). The other window gets that handed
// over. The button of the open window and the chest lead back to that stash, as long as the player still stands where he opened it; without a stash to go
// back to the first one closes the window and the chest is not there, unless Stash Anywhere can open one.
//
// The QoL Bundle publishes the service "window-row", and the Safeguards Bundle hands its side over there once every plugin is loaded (never the other way
// round: the loader refuses two plugins that depend on each other). Without the other bundle its button is not there. All functions: UI thread.
#pragma once

#include "first_places.h"

#include <D2RLPlugin/context.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <cstdint>

namespace SkWindowRow {

inline constexpr const char*   ProviderId  = "skorbis-qol-bundle";
inline constexpr const char*   ServiceName = "window-row";
inline constexpr std::uint32_t Version     = 1;

// ---- where the player came from ----
enum From : std::uint32_t { Nowhere = 0, Chest = 1, Anywhere = 2, ChronicleOnly = 3 };   // 2, 3 = Stash Anywhere, 3 with the Chronicle tab alone
struct Start { std::uint32_t from, x, y, level; std::uint64_t game; };

struct VaultSide {
	std::uint32_t size;                                        // sizeof(VaultSide)
	bool (__cdecl* on)() noexcept;                             // its window can be opened now
	bool (__cdecl* start)(Start* start) noexcept;              // false = its window is not open
	bool (__cdecl* open)(const Start* start) noexcept;         // opens it in the place of the caller's window
};
struct Table {
	std::uint32_t size;                                        // sizeof(Table) of the provider
	void (__cdecl* offer)(const VaultSide* vault) noexcept;    // nullptr = it goes away
	bool (__cdecl* on)() noexcept;                             // the Armory is on and has a window
	bool (__cdecl* start)(Start* start) noexcept;              // false = the Armory is not open
	bool (__cdecl* open)(const Start* start) noexcept;
	std::uint32_t (__cdecl* stash)() noexcept;                 // the stash that is open now, a From
	bool (__cdecl* anywhere)() noexcept;                       // Stash Anywhere is on
	bool (__cdecl* back)(const Start* start) noexcept;         // opens the stash again. The caller has closed its own window. Nowhere = with Stash Anywhere
	bool (__cdecl* pad)() noexcept;                            // with a controller: the Armory has a window for it, and the row over the stash (pad_row.h) is the provider's
};

// the player's place now; false = no game
inline auto StandsAt(const D2RL::PluginContext* context, const D2RL::UnitService* units, Start& at) noexcept -> bool {
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo unit {};
	unit.structSize = D2RL::Units::UnitInfoSize;
	if (units == nullptr || units->getSessionInfo(context, &session) != D2RL::Units::Result::Success || units->getLocalPlayer(context, &player) != D2RL::Units::Result::Success
		|| units->getUnitInfo(context, player, &unit) != D2RL::Units::Result::Success || (unit.flags & D2RL::Units::UnitDeadOrDying) != 0) return false;
	at.x = unit.x;
	at.y = unit.y;
	at.level = unit.levelId;
	at.game  = session.generation;
	return true;
}
inline constexpr std::uint32_t Away = 4;   // subtiles, as for Equip: walking closes the stash too
inline auto Same(const Start& a, const Start& b) noexcept -> bool {
	const auto far = [](std::uint32_t p, std::uint32_t q) { return (p > q ? p - q : q - p) > Away; };
	return a.game == b.game && a.level == b.level && !far(a.x, b.x) && !far(a.y, b.y);
}
inline auto Still(const D2RL::PluginContext* context, const D2RL::UnitService* units, const Start& start) noexcept -> bool {
	Start now {};
	return start.from != Nowhere && StandsAt(context, units, now) && Same(start, now);
}

// ---- the places ----
inline constexpr const char* VaultButton = SkFirst::Vault, * ArmoryButton = SkFirst::Armory;   // their names in the slots of the UI Bundle
inline constexpr int Y = 1488, Size = 98;
inline constexpr int X[4] {116, 260, 1388, 1532};   // slot 1 to 4 of the stash (inventory_slots_api.h), in the windows without frames
struct Places { int vault, chest, armory; };        // slots, 1 to 4
// vault, armory = the slots those buttons have on the stash, 0 = none there: then their first places. The chest takes the last slot that is left. Both windows
// ask with the same two numbers, so nothing jumps
constexpr auto PlacesFor(int vault, int armory) noexcept -> Places {
	const auto valid = [](int slot) { return slot >= 1 && slot <= 4; };
	const auto other = [](int taken, const char* button) {   // its first place, else the next one that is left
		const int first = SkFirst::Of(button).slot;
		return first != taken ? first : taken == 1 ? 2 : 1;
	};
	Places p {valid(vault) ? vault : 0, 4, valid(armory) ? armory : 0};
	if (p.vault == p.armory) p.armory = 0;
	if (p.vault == 0) p.vault = other(p.armory, VaultButton);
	if (p.armory == 0) p.armory = other(p.vault, ArmoryButton);
	while (p.chest == p.vault || p.chest == p.armory) --p.chest;
	return p;
}

// ---- the stash at the chest opens again ----
// The host only asks whether a chest is near, so the window needs nothing else. The game can say no for a moment while the other window goes: tried again.
struct Opener {
	const D2RL::PluginContext* context = nullptr;
	const D2RL::PanelService*  panels  = nullptr;
	const D2RL::ThreadService* threads = nullptr;
	int                        tries   = 0;
	bool                       opened  = false;

	void Go() noexcept { tries = 0; opened = false; Step(context, this); }
	static void __cdecl Step(const D2RL::PluginContext*, void* self) noexcept {
		auto& o = *static_cast<Opener*>(self);
		using P = D2RL::Panels::StockPanel;
		if (!o.opened) {
			o.opened = o.panels->openStockPanel(o.context, P::Stash) == D2RL::Panels::Result::Success;
			if (!o.opened && ++o.tries >= 10) {
				o.context->LogInfo("Back to the stash: the game does not open it now.");
				return;
			}
			(void)o.threads->runOnUiThreadAfter(o.context, o.opened ? 100U : 50U, Step, self);   // the state of the windows is a moment behind
			return;
		}
		D2RL::Panels::UiState state {};
		state.structSize = D2RL::Panels::UiStateSize;
		const auto shown = [&](P panel) { return (state.openStockPanels & (1ULL << static_cast<std::uint32_t>(panel))) != 0; };
		if (o.panels->getUiState(o.context, &state) == D2RL::Panels::Result::Success && shown(P::Stash) && !shown(P::PlayerInventory)) (void)o.panels->openStockPanel(o.context, P::PlayerInventory);
	}
};

}  // namespace SkWindowRow
