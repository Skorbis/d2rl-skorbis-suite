// Skorbis Merc Bundle - shared declarations for every part of the plugin.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/units.h>

#include "game_call.h"

#define SKORBIS_MERC_VERSION "0.5.0"   // plugin + data mod share it

// Loader services every part may use (main.cpp queries them once; nullptr = this loader does not have it).
extern const D2RL::ThreadService*    Threads;
extern const D2RL::UnitService*      Units;
extern const D2RL::InventoryService* Inventory;
extern const D2RL::DataTableService* Tables;

// ---- settings: skorbis-merc-bundle.toml, live (config.cpp) ------------------------------------------------------------------
void CfgInit(const D2RL::PluginContext* context, void (*changed)() noexcept) noexcept;   // changed: after a new read, UI thread
auto CfgText(const char* section, const char* key, const char* fallback) noexcept -> std::string;
auto CfgBool(const char* section, const char* key, bool fallback) noexcept -> bool;

// ---- are these bytes in the game's memory? Ask before every use of an address (mercs.cpp) ---------------------------------------------
auto GameHas(const D2RL::PluginContext* context, std::uint64_t rva, const unsigned char* want, std::size_t size) -> bool;
template <std::size_t Size>
auto GameHas(const D2RL::PluginContext* context, std::uint64_t rva, const unsigned char (&want)[Size]) -> bool { return GameHas(context, rva, want, Size); }

// For a function we only call, never for one we hook or read addresses from: SkCall::May (game_call.h) also takes it when another plugin
// hooked it through the loader and its hook calls the original.

// ---- the player's mercenaries (mercs.cpp) ---------------------------------------------------------------------------------
// The ONE place that looks for them. Never ask the game for "the" mercenary anywhere else: there may be more than one.
struct Merc {
	D2RL::UnitHandle unit    = D2RL::InvalidUnitHandle;
	std::uint32_t    act     = 0;   // the act of the hire town
	std::uint32_t    classId = 0;   // monstats row
	bool             dead    = false;
	std::uint32_t    id      = 0;   // the game's unit id
};
auto AloneInGame(const D2RL::PluginContext* context) -> bool;              // one player in the game
auto FindMercs(const D2RL::PluginContext* context) -> std::vector<Merc>;   // the local player's; game thread (host) or UI thread

struct MercItem { int bodyLocation = 0; std::uint32_t code = 0; D2RL::UnitHandle unit = D2RL::InvalidUnitHandle; };
auto GearOf(const D2RL::PluginContext* context, const Merc& merc) -> std::vector<MercItem>;

// ---- the extra gear slots (gear_slots.cpp); the slots themselves are data (d2rmm/mod.js) --------------------------------------
auto BodyName(int bodyLocation) -> std::string;
auto SlotOff(int bodyLocation) -> bool;                              // one of the six extra slots and switched off in D2RMM
void SlotsReadTables(const D2RL::PluginContext* context) noexcept;   // after every load of the game's tables
auto SlotsStatus() -> std::string;                                   // "Extra gear slots: on - gloves, belt, boots"
auto GearLines(const D2RL::PluginContext* context) -> std::vector<std::string>;   // what every mercenary wears now

// ---- no gear gets lost (gear_keeper.cpp) ------------------------------------------------------------------------------------
void KeeperInit(const D2RL::PluginContext* context) noexcept;
void KeeperRefresh() noexcept;                                       // the settings changed
auto KeeperStatus() -> std::string;
auto KeeperHires() -> bool;                                          // UI thread: a hire hands over the gear of the one who leaves
auto KeeperTakeGear(std::uint32_t merc) -> bool;                      // game thread: his gear into the inventory, the rest on the ground; false = he still wears some
auto KeeperReplaceText() -> std::vector<std::string>;                // what a hire does with the old one's gear
void KeeperCountItems();                                             // game thread, for bug reports: every item on the host into the log, by owner
void KeeperTell(const std::string& text);                            // a chat line
void KeeperForEachItem(const std::function<void(const D2RL::Items::ItemInfo&)>& visit);   // game thread: every item of the player and his mercenaries, and on the ground

// ---- the Act 4 mercenary: Tyrael hires (act4_merc.cpp); the mercenary himself is data (d2rmm/mod.js) -------------------------------
void Act4Init(const D2RL::PluginContext* context) noexcept;
void Act4ReadTables(const D2RL::PluginContext* context) noexcept;     // after every load of the game's tables
void Act4Refresh(const D2RL::PluginContext* context) noexcept;        // the settings changed
auto Act4Status() -> std::string;
void IconsInit(const D2RL::PluginContext* context) noexcept;          // his small skill icons (skill_icons.cpp); once the game's files are open

// ---- Paladin shields for the Act 3 mercenary (class_items.cpp); what else they may hold is data (d2rmm/mod.js) ---------------------------
void ClassItemsInit(const D2RL::PluginContext* context) noexcept;     // during the load
auto ClassItemsStatus() -> std::string;

// ---- Fend for the Act 2, Nova for the Act 3 mercenary (merc_skills.cpp); the skills themselves are data (d2rmm/mod.js) -----------------------------------
void MercSkillsInit(const D2RL::PluginContext* context) noexcept;     // during the load
void MercSkillsReadTables(const D2RL::PluginContext* context) noexcept;   // after every load of the game's tables
enum class Rework { Any, Act1, Act5 };                                // Fend or Nova; Strafe; Battle Orders or Double Throw
auto MercSkillsOff(Rework which = Rework::Any) noexcept -> bool;     // any thread: hireling.txt was read and has none of these. The option "Reworked mercenaries" is off, or another mod changed the table
auto MercSkillsStatus() -> std::string;
struct Near { D2RL::UnitHandle unit = D2RL::InvalidUnitHandle; int distance = 0; D2RL::Units::UnitInfo info {}; };
auto Enemies(const D2RL::PluginContext* context, D2RL::UnitHandle merc, const D2RL::Units::UnitInfo& him, int reach) -> std::vector<Near>;   // game thread; the nearest first

// ---- the casters keep their distance (merc_distance.cpp) ------------------------------------------------------------------------
void MercDistanceInit(const D2RL::PluginContext* context) noexcept;   // during the load
auto MercDistanceStatus() -> std::string;

// No Death in Town (merc_town.cpp)
void MercTownInit(const D2RL::PluginContext* context) noexcept;
void MercTownUnload() noexcept;
auto MercTownStatus() -> std::string;

// ---- the Act 5 one with the war cries (merc_warcries.cpp) ----------------------------------------------------------------------
namespace D2RL::GameFunctions { struct MonsterAiCall; }
void MercWarcriesInit(const D2RL::PluginContext* context) noexcept;   // during the load
auto MercWarcries(const D2RL::PluginContext* context, const D2RL::GameFunctions::MonsterAiCall& call) -> bool;   // his turn to think; true = he does something now
auto MercWarcriesStatus() -> std::string;

// ---- the Act 5 one who throws, the Act 1 one with Strafe (merc_weapons.cpp) -----------------------------------------------------
void MercWeaponsInit(const D2RL::PluginContext* context) noexcept;    // during the load
auto MercThrows(const D2RL::PluginContext* context, D2RL::UnitHandle merc) -> bool;   // game thread: the one with Double Throw
auto MercThrowerTurn(const D2RL::PluginContext* context, const D2RL::GameFunctions::MonsterAiCall& call) -> bool;   // his turn to think; true = he does something now
auto MercWeaponsStatus() -> std::string;

// ---- their auras are on at once (merc_auras.cpp) -----------------------------------------------------------------------------
void MercAurasInit(const D2RL::PluginContext* context) noexcept;      // during the load
auto MercAurasStatus() -> std::string;

// ---- the Physical Resistance row of the window without the UI Bundle (merc_window.cpp) ---------------------------------------------
void MercWindowInit(const D2RL::PluginContext* context) noexcept;     // during the load

// ---- several mercenaries at the same time (several_mercs.cpp) ------------------------------------------------------------------
void SeveralInit(const D2RL::PluginContext* context) noexcept;        // during the load
void SeveralRefresh() noexcept;                                       // the settings changed
auto SeveralHireAdds() noexcept -> bool;                              // game thread, from the hire event: this hire replaces nobody
auto SeveralNamed(std::uint32_t* unit) noexcept -> bool;              // game thread: the mercenary the player's running command names
void SeveralAs(std::uint32_t merc, const std::function<void()>& work);   // game thread: work on his gear; the loader too asks the game who "the" mercenary is
auto SeveralCommand(const std::string& words) -> bool;                // "skmercb next" / "dismiss" / "items" / "store"
auto SeveralStatus() -> std::string;
// for the store, game thread only
struct ListedMerc { std::uint32_t unit = 0, seed = 0, nameId = 0, type = 0; bool dead = false; std::string name; };
auto SeveralReady() noexcept -> bool;                                 // all plugins are loaded and the settings are known
auto SeveralOn() noexcept -> bool;                                    // switched on and working
auto SeveralList(void* player) -> std::vector<ListedMerc>;            // the game's own list, the oldest first = the one the game saves
auto SeveralGone(std::uint32_t unit) noexcept -> bool;                // replaced or dismissed in this game
auto SeveralRoom(int count) noexcept -> bool;                         // one more may come
auto SeveralUnit(void* game, std::uint32_t unit) -> void*;
void SeveralAdd(const std::function<void()>& work);                   // who is made in here comes on top
void SeveralRemove(void* game, void* player, std::uint32_t unit);     // out of the game with all he wears
void SeveralDied(void* game, void* player, std::uint32_t unit);        // marks this one as dead in the list
void SeveralTellDead(void* game, void* player);                       // the menu line "Resurrect"

// ---- what the player sees of them: portraits, page bar, list (several_ui.cpp). UI thread --------------------------------------------------------
struct SeenMerc { std::uint32_t unit = 0; bool dead = false, here = true; std::uint32_t classId = 0; };   // here = the window can show him: the player's side has him
struct SeenMercs { std::uint32_t shown = 0xFFFFFFFFU; std::vector<SeenMerc> all; };   // the oldest first
auto SeveralLive() noexcept -> bool;                                  // the wraps are in and answer
auto SeveralMaximum() noexcept -> int;                                // how many he may have, 0 = switched off
auto SeveralController() noexcept -> bool;                            // the player uses a controller now: our lists are menus of the game then (several_ui.cpp)
auto SeveralSeen() -> SeenMercs;                                      // the local player's, as the player's side knows them
void SeveralAsClient(std::uint32_t unit, const std::function<void()>& work);   // the game's own code in here takes this one for "the" mercenary
void SeveralPick(std::uint32_t unit) noexcept;                        // the window shows this one; an open window is filled again
void SeveralStep(int step) noexcept;                                  // the next one (1) or the one before (-1)
void SeveralUiStart(const D2RL::PluginContext* context);              // once
void SeveralUiNow() noexcept;                                         // page bar and dark layer fit the window now, not one picture later
auto SeveralUiStatus() -> std::string;

// ---- the NPC's menu (several_menu.cpp). UI thread ---------------------------------------------------------------------------
struct DeadMerc { std::uint32_t unit = 0, nameId = 0; int price = 0; std::string name; };
auto SeveralDead() -> std::vector<DeadMerc>;                          // the dead ones and what they cost, the oldest first
void SeveralResurrectThis(std::uint32_t unit) noexcept;               // the next command "resurrect" means this one
void SeveralDismiss(std::uint32_t unit) noexcept;                     // he is sent away now
enum class MercList { Replace, Resurrect, Dismiss, Confirm };         // Confirm = "Dismiss Name?" with yes and no
auto SeveralListOpen(MercList which, std::uint32_t unit = 0xFFFFFFFFU) -> bool;                         // the list in the middle of the screen (several_ui.cpp)
void SeveralListDone(MercList which, std::uint32_t unit);             // picked there; 0xFFFFFFFF = cancel
void SeveralMenuFrame();                                              // every frame
void SeveralUiRegister(const D2RL::PluginContext* context);           // during the load
void SeveralMenuStart(const D2RL::PluginContext* context);            // once
void SeveralMenuQuestion(const D2RL::PluginContext* context);         // while they are off: only the text of the question before a hire
auto SeveralMenuStatus() -> std::string;
auto SeveralReplaceOpen() noexcept -> bool;                           // "who leaves?" over the hire window (several_ui.cpp); false = it can not
void SeveralReplaceNow(std::uint32_t unit) noexcept;                  // he leaves, the new one comes
auto SeveralCardName(std::uint32_t unit) -> std::string;              // empty = not known
void SeveralCardsAsk(std::uint64_t maxAge);                           // read level, life and gear again when that is older (milliseconds)
auto SeveralCardLine(std::uint32_t unit, bool dead) -> std::string;   // "Name, level 45 Rogue"
auto SeveralCardItems(std::uint32_t unit) -> int;                     // how many pieces he wears, -1 = not known
auto SeveralNewName() -> std::string;                                 // the one clicked in the hire window

// ---- the bar in the mercenary window with a controller (several_pad.cpp). UI thread --------------------------------------------
void SeveralPadStart(const D2RL::PluginContext* context) noexcept;    // once
void SeveralPadFrame();                                               // every frame

// ---- the extra ones and their gear in the loader's data file beside the save (merc_store.cpp) -------------------------------------------------
void StoreInit(const D2RL::PluginContext* context) noexcept;          // during the load
auto StoreCheck() -> std::string;                                     // why they can not be saved, empty = they can
auto StoreOpen() noexcept -> bool;                                    // what is stored was read, a new one will be saved
auto StoreStatus() -> std::string;
void StorePublish(const D2RL::PluginContext* context) noexcept;        // during the load: other plugins may ask who is an extra one
void StoreDump();                                                     // game thread, for bug reports: every copy into the log
