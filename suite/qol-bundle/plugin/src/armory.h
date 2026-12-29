// Skorbis QoL Bundle - Armory: saved builds (worn gear, stat points, skill points) and the switch to one of them.
//
// armory_plan.*     what a build is and the whole plan of a switch, no game in it (tests/armory_tests.cpp)
// armory_charms.*   the charms of a build, part of that plan. armory_page.*: the page of the Charm Inventory.
// armory_view.*     what the window shows, worked out from the character and the plan; armory_look.cpp = which part of the window shows what. No game in them
//                   either (tests/armory_draw.cpp + tools/draw_armory.py make pictures of them)
// armory.cpp        reads the character, keeps the builds in the character's own data, carries a plan out. Host's game thread.
// armory_tips.*     the item text in the game's own tooltip and the effects of Perfect Items, for every page of the window.
// armory_keys.cpp   the skill keys: knows them, sets them.
// armory_mercs.*    the mercenaries of a build, only to look at: kept beside the build, the plan knows nothing of them.
// armory_pad.*      the window with a controller: .h = its rules, no game in them; .inc = part of armory_window.cpp.
// armory_window.cpp the window. UI thread. armory_button.cpp the button on the stash or in the inventory that opens it.
#pragma once

#include <cstdint>
#include <string>

#include <D2RLPlugin/api.h>

#include "armory_mercs.h"
#include "window_row.h"

namespace Armory {

void Settings() noexcept;                               // Options > Extensions, before the settings file is read
void Init(const D2RL::PluginContext* context) noexcept;
auto On() noexcept -> bool;
auto Status() -> std::string;
auto Get() -> View;
// All of these: UI thread, the answer is a new View a moment later.
void Look(int build) noexcept;
void Save(int build, const std::string& name, std::int32_t colour) noexcept;     // name "" = it keeps its name and colour
void Rename(int build, const std::string& name, std::int32_t colour) noexcept;
void Delete(int build) noexcept;
void Ignore(int build, bool on) noexcept;               // "Ignore character inventory" of a saved build
void Wear(std::uint32_t number) noexcept;                // exactly the plan of the View with this number; anything else in between = asks again
auto HandFull() noexcept -> bool;                        // UI thread: an item on the cursor
void AtStash(bool yes, bool onlyTab = false) noexcept;   // the window was opened from the open stash, or closed: equipping needs it. Ends when the player walks away
                                                         // onlyTab = that stash shows only the Chronicle tab (Stash Anywhere): it does not count
auto Busy() noexcept -> bool;                            // UI thread: the window is open or an Equip is on its way: nothing goes into the stash by itself
void ConsoleCommand(const std::string& args) noexcept;   // "skqol armory ..."

void Tell(const std::string& text);                      // log + a chat line, any thread

auto TextOf(std::uint64_t unit) -> std::string;           // UI thread: the game's text of an item, "" = not there. Any owner, also a mercenary
auto PerfectOf(std::uint64_t unit, bool now) -> int;      // UI thread: Perfect Items about it. 1 = perfect, 0 = no, -1 = not judged yet (now = judge it)

// for armory_mercs_game.cpp, game thread
auto KeyFor(const D2RL::Items::ItemInfo& info) -> ItemKey;
auto MarkColour() -> std::int32_t;   // 0xRRGGBB: the skills on the mouse buttons on the page Skills
auto KeyNames() -> std::array<std::string, KeyCount>;   // UI thread: what the player has on the 16 skill keys (Options > Controls), "" = nothing
auto PictureFor(D2RL::UnitHandle player, const Item& item) -> std::uint32_t;
auto NameFor(std::string text) -> std::string;            // the name alone, any thread
auto SocketsFor(D2RL::UnitHandle item) -> Sockets;        // game or UI thread. Which picture a jewel has: only on the UI thread, or for worn gear

void JewelPictures(D2RL::UnitHandle player, D2RL::UnitHandle item, Sockets& sockets);   // game thread: the jewels in it get their real picture, by the item's bytes

void MercsInit(const D2RL::PluginContext* context) noexcept;   // armory_mercs_game.cpp
void MercsPage(bool open) noexcept;                       // any thread: the page is shown, so every look brings them along
auto MercWordsNow() -> std::shared_ptr<const MercWordList>;    // UI thread
auto MercsSave(D2RL::UnitHandle me, D2RL::PlayerHandle player, int index, const Build& build, const MercWordList* words, SocketNote& note) -> Kept;   // this and the next: game thread. note: their sockets are put in too
void MercsDelete(D2RL::PlayerHandle player, int index);
auto MercsNone() -> std::shared_ptr<const MercLook>;                     // no build there: only the places a mercenary has. Game thread
auto MercsSeen(D2RL::UnitHandle me, D2RL::PlayerHandle player, int index, const Build& build, const std::vector<Item>& mine, bool anyway, const SocketNote& note) -> std::shared_ptr<const MercLook>;
void SocketsKeep(D2RL::PlayerHandle player, int index, const Build& build, const SocketNote& note);   // beside the build, only for the pictures. Game thread
auto SocketsKept(D2RL::PlayerHandle player, int index, const Build& build) -> SocketNote;
auto MercsLines(const View& view) -> std::vector<std::string>;

void KeysInit(const D2RL::PluginContext* context) noexcept;   // armory_keys.cpp
auto KeysStatus() -> std::string;
auto KeysNow() -> SkillKeys;                              // game thread; all KeyLeave = not known
auto KeysSet(const std::vector<KeyChange>& keys) -> bool; // game thread. false = nothing was sent; when a command does not arrive later, a chat line says so
auto KeysText(const SkillKeys& keys) -> std::string;      // for the log and the console

void SocketLook(const D2RL::PluginContext* context, Choice& look);   // armory_page.cpp: how "Always Show Sockets" is set
void WindowInit(const D2RL::PluginContext* context) noexcept;   // after Init
void WindowToggle() noexcept;                            // any thread
void WindowFromButton() noexcept;                        // any thread: the same, and the stash closes for it
void ButtonInit(const D2RL::PluginContext* context) noexcept;   // armory_button.cpp
void ButtonRefresh() noexcept;                           // after a change of the settings, and once when the game's UI runs
auto ButtonStatus() -> std::string;
auto WindowStatus() -> std::string;
auto WindowOpen() noexcept -> bool;                      // UI thread
auto WindowReady() noexcept -> bool;                     // it can be opened
auto __cdecl WindowPad() noexcept -> bool;               // with a controller too, so the row over the stash is ours (pad_row.h)
auto __cdecl WindowStart(SkWindowRow::Start* start) noexcept -> bool;        // UI thread, for the window "Vault": where the player came from, false = not open
auto __cdecl WindowSwap(const SkWindowRow::Start* start) noexcept -> bool;   // UI thread: opens in the place of the window "Vault"
void WindowUnload() noexcept;
void WindowPadCommand();                                 // UI thread: "skqol armory pad", what the window for a controller is doing

// ---- the buttons Vault, stash, Armory at the bottom of the window: armory_row.cpp. UI thread ----
void RowInit(const D2RL::PluginContext* context) noexcept;                  // the service "window-row"
auto RowStart() noexcept -> SkWindowRow::Start;                              // the stash that is open now, or where the open window "Vault" was opened
auto RowStill(const SkWindowRow::Start& start) noexcept -> bool;             // he came from a stash and still stands there
auto RowChest(const SkWindowRow::Start& start) noexcept -> bool;             // a stash can be opened: the chest is there
auto RowBack(const SkWindowRow::Start& start) noexcept -> bool;              // opens it, after this window has closed
auto RowVault() noexcept -> bool;                                            // the window "Vault" can be opened
auto RowToVault(const SkWindowRow::Start& start) noexcept -> bool;
auto ButtonPlaces() noexcept -> SkWindowRow::Places;                         // armory_button.cpp: as on the stash

// ---- old gear into the vault of the Safeguards Bundle when everything is full: armory_vault.cpp. Host's game thread, but for the first and the last -------------
void VaultInit(const D2RL::PluginContext* context) noexcept;                          // the service "armory-vault"
void VaultServices(const D2RL::ItemService* items);
auto PlanWithVault(State& now, const Build& build) -> Plan;                          // MakePlan, and only when there is no room the vault is asked about the worn pieces
auto VaultPut(std::uint64_t unit) -> Answer;
auto VaultBack(std::uint64_t unit) -> Return;                                         // on again. The piece is a new one for the game then
auto VaultStatus() -> std::string;
auto VaultTestFull() -> bool;                                                         // a test, on / off until the game program ends: Equip finds no room for old gear anywhere

}  // namespace Armory
