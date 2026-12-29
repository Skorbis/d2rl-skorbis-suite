// Skorbis QoL Bundle - shared declarations for every part of the plugin.
#pragma once

#include <cstdint>
#include <chrono>
#include <set>
#include <string>
#include <vector>

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/overlay.h>

#define SKORBIS_QOL_VERSION "0.12.0"   // plugin + data mod share it

// Loader services every part may use (main.cpp queries them once; nullptr = this loader does not have it).
extern const D2RL::ThreadService* Threads;
extern const D2RL::PanelService*  Panels;
auto PadInUse() noexcept -> bool;   // a controller is used now: our lines about mouse clicks stay away, those clicks can not be made with it
extern const D2RL::WidgetService* Widgets;

// Which of our buttons the settings want: their places in the inventory without the UI Bundle (own_places.h)
namespace SkOwnPlaces { struct Shown; }
auto OwnButtonsShown() noexcept -> SkOwnPlaces::Shown;

// ---- settings: skorbis-qol-bundle.toml, live (config.cpp) ---------------------------------------------------------------
void CfgInit(const D2RL::PluginContext* context, void (*changed)() noexcept) noexcept;   // changed: after a new read, UI thread
auto CfgText(const char* section, const char* key, const char* fallback) noexcept -> std::string;
auto CfgBool(const char* section, const char* key, bool fallback) noexcept -> bool;
auto CfgFloat(const char* section, const char* key, float fallback) noexcept -> float;
auto CfgCharmSizeUnsure() noexcept -> bool;                    // the size of the Charm Inventory could not be found out: take the biggest page
auto CfgGeneration() noexcept -> std::uint32_t;                 // another number = the settings may have changed
void CfgRead() noexcept;                                       // read the file again now (Options > Extensions wrote it)
void CfgTouch() noexcept;                                      // a new number without a new file

inline auto NowMs() noexcept -> std::uint64_t {
	return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

// ---- Deposit (deposit.cpp) ----------------------------------------------------------------------------------------------
void DepositSettings() noexcept;                               // its page in Options > Extensions; every part: before CfgInit
void DepositInit(const D2RL::PluginContext* context) noexcept;
auto DepositReady() noexcept -> bool;                         // the loader has everything it needs
auto DepositOn() noexcept -> bool;                            // ready + switched on
auto DepositStopped() noexcept -> bool;                       // any thread: its counts were wrong once, nothing moves until the next start
auto DepositStatus() -> std::string;                          // "Deposit: on" / "Deposit: off - <why>"
auto DepositLast() -> std::string;                            // result of the last run
auto DepositRequest(const char* source) noexcept -> bool;     // any thread: starts one deposit on the UI thread
auto DepositCheck() noexcept -> bool;                         // any thread: lists what a deposit would move, moves nothing
auto DepositWants(std::uint32_t code) noexcept -> bool;        // false = an item the settings leave out (any thread)
auto DepositRoom(D2RL::UnitHandle player, std::uint32_t classId, D2RL::Inventory::AdvancedStashEntry& entry, bool* known = nullptr) noexcept -> std::uint32_t;   // free places in the stack; known = false: it could not be read
auto DepositBlocker(bool console) noexcept -> const char*;    // UI thread: the text box, menu or dialog that is in the way, nullptr = none
auto DepositBusy() noexcept -> bool;                          // UI thread: a deposit is going on
auto StashOpen() noexcept -> bool;                            // UI thread

// ---- the deposit button in the inventory or on the stash (button.cpp) ----------------------------------------------------------
void ButtonInit(const D2RL::PluginContext* context) noexcept;   // after DepositInit
void ButtonRefresh() noexcept;                                 // the settings changed
auto ButtonStatus() -> std::string;
void ButtonUnload() noexcept;
auto StashTakesClicks() noexcept -> bool;                      // any thread: the stash is up long enough for a click on one of its buttons (stash_click.h)

// ---- auto deposit (auto_deposit.cpp) -----------------------------------------------------------------------------------------
void AutoDepositInit(const D2RL::PluginContext* context) noexcept;   // after DepositInit
void AutoDepositRefresh() noexcept;                            // the settings changed
auto AutoDepositStatus() -> std::string;
void AutoDepositWholeStash() noexcept;                         // any thread: an open stash became the whole one (it was only the Chronicle tab)

// ---- the marks: Map Signs, Monster Dots, Label Signs, Ground Effects, Perfect Items ------------------------------------------------------------
// An old Skorbis UI Bundle (old_ui.h) has them itself: with such a one loaded ours stay off, so nothing is drawn twice.
auto MarksOn() noexcept -> bool;                                // [bundle] enabled and no old UI Bundle; every one of them asks it
auto MarksNote() noexcept -> const char*;                       // why they stay off, nullptr = they do not

// which game runs (game_state.cpp, UI thread)
void GameStateInit(const D2RL::PluginContext* context) noexcept;
auto GameNumber(std::uint64_t& game) noexcept -> bool;          // false = no game
auto GameRunning() noexcept -> bool;                            // in a game, no load screen, no pause menu

// how the game draws the map (map_look.cpp, UI thread)
void MapLookInit(const D2RL::PluginContext* context) noexcept;
void MapLookFindSecond() noexcept;                              // once every plugin is loaded: the UI Bundle's second map
auto MapOpacity(std::uint32_t act, bool big, float distance, bool second = false) noexcept -> float;   // distance = pixels from the middle of the map; second = the map of MapSecond
auto MapIsBig() noexcept -> bool;                               // the game's panel shows the big map
auto MapBigScale() noexcept -> float;                           // how much bigger the game draws everything on the big map
auto MapTextRoom(float pixels) noexcept -> bool;                 // the UI Bundle: this much room above the map text (at 1440 high), ask again all the time; false = nobody makes room
auto MapSecond(float& x, float& y, float& ratio) noexcept -> bool;   // a big map is drawn too: its middle, its size against the small one

// tooltips (tip_box.cpp, one function wrap, byte-checked, UI thread)
void TipBoxInit(const D2RL::PluginContext* context) noexcept;
void TipBoxUnload() noexcept;
auto TipBoxDrawing() noexcept -> bool;                          // the game is drawing the tooltips right now
auto TipBoxShown(std::uint64_t maxAgeMs) noexcept -> bool;      // one was on the screen within this time
auto TipBoxReal(float& l, float& t, float& r, float& b, std::uint64_t maxAgeMs) noexcept -> bool;   // the box of the last one with its header, any thread
auto TipBoxStatus() noexcept -> const std::string&;

// ground items: Loot Filter, label places, super chests (ground_native.cpp, byte-checked, no hook, UI thread)
struct GroundLabel { std::uint32_t unit; float x, y, w, h; };   // screen pixels
auto GroundNativeInit(const D2RL::PluginContext* context) noexcept -> bool;
auto LootShown(std::uint32_t runtimeId) noexcept -> bool;       // false = the active Loot Filter hides this drop
auto GroundLabelsReady() noexcept -> bool;
auto GroundLabels(GroundLabel* out, int max) noexcept -> int;   // the list of the last time labels were on the screen
// is this chest a super chest: the game's own mark for "always drops, tries again until something magic falls". The host knows it, so the
// first call asks and a later one has the answer. 1 = yes, 0 = no, -1 = not known (yet; as a guest in a TCP/IP game never)
auto SuperChest(std::uint32_t unitId) noexcept -> int;
void SuperChestNewGame() noexcept;

// Map Signs + Monster Dots (map_signs.cpp)
void MapSignsSettings() noexcept;
auto MapSignsInit(const D2RL::PluginContext* context) noexcept -> bool;
void MapSignsUnload() noexcept;

// Label Signs (label_signs.cpp, two function wraps, byte-checked)
void LabelSignsSettings() noexcept;
auto LabelSignsInit(const D2RL::PluginContext* context) noexcept -> bool;   // after GroundNativeInit
void LabelSignsUnload() noexcept;
auto LabelsShown() noexcept -> bool;                            // item names on the ground are on the screen right now (UI thread)
auto LabelSignsHoverPending() noexcept -> bool;                 // tip_box.cpp: a ground label was built during this Draw
void LabelSignsHoverBox(int x, int y, int w, int h) noexcept;   // its box on the screen
auto LabelSignName(const GroundLabel& label, bool mouse, GroundLabel& name) noexcept -> bool;   // the box of the name without the sign before it (mouse = the label under the mouse); false = only the sign is shown

// Label Borders (label_borders.cpp, no hook)
void LabelBordersSettings() noexcept;
auto LabelBordersInit(const D2RL::PluginContext* context) noexcept -> bool;   // after GroundNativeInit
void LabelBordersUnload() noexcept;
auto LabelBordersHoverPending() noexcept -> bool;               // tip_box.cpp, as for Label Signs
void LabelBordersHoverBox(int x, int y, int w, int h) noexcept;
// the circle of the sign (d wide) gets the look and the colour of the border around its name; over = false before the sign is drawn, true after it. No border = nothing
void LabelBorderRing(const D2RL::PluginContext* context, D2RL::Overlay::CanvasHandle canvas, std::uint32_t unit, bool mouse, float x, float y, float d, bool over) noexcept;
// full colour signs (sign_full.cpp): the ring of the sign + the game's own picture of the item; full = not for runes, stones = the runes; false = this sign has none (yet). Render thread
auto SignFull(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay, D2RL::Overlay::CanvasHandle canvas, D2RL::Overlay::ImageHandle atlas, int cell, bool full, bool stones, float x, float y, float size, float alpha) noexcept -> bool;
void SignFullUnload(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay) noexcept;

// Ground Effects (ground_fx.cpp, no hook; rune_fx.cpp = ring of fire + sparkles)
void GroundFxSettings() noexcept;
auto GroundFxInit(const D2RL::PluginContext* context) noexcept -> bool;
void GroundFxUnload() noexcept;
void RuneFxInit(const D2RL::PluginContext* context) noexcept;   // called by GroundFxInit
auto RuneFxState() -> const std::string&;
void RuneFxUnload(const D2RL::PluginContext* context) noexcept;

// Waypoint Compass (waypoint_compass.cpp, no hook)
void WaypointCompassSettings() noexcept;
auto WaypointCompassInit(const D2RL::PluginContext* context) noexcept -> bool;   // after MapLookInit
void WaypointCompassUnload() noexcept;

// Map Reveal (map_reveal.cpp, no hook)
void MapRevealSettings() noexcept;
auto MapRevealInit(const D2RL::PluginContext* context) noexcept -> bool;   // after GameStateInit
void MapRevealUnload() noexcept;
struct RevealedThing { std::uint32_t cls; float x, y; };        // Objects class, place in map units
// true = the area was revealed and its things shall be on the map, however far (UI thread); out = the ones at fixed places where the player was not near yet
auto MapRevealThings(std::uint32_t level, std::vector<RevealedThing>& out) noexcept -> bool;

// Map Tips: a tip for the area in the tooltip of keys (map_tips.cpp, no hook)
void MapTipsSettings() noexcept;
auto MapTipsInit(const D2RL::PluginContext* context) noexcept -> bool;
void MapTipsRefresh() noexcept;                                // the settings changed
void MapTipsUnload() noexcept;

// Iron Golem (iron_golem.cpp): the switch; the vault of the Safeguards Bundle does the work
void IronGolemSettings() noexcept;
void IronGolemInit(const D2RL::PluginContext* context) noexcept;
auto IronGolemStatus() -> std::string;

// Enchant on Everyone (enchant_all.cpp)
void EnchantAllSettings() noexcept;
auto EnchantAllInit(const D2RL::PluginContext* context) noexcept -> bool;
void EnchantAllUnload() noexcept;
auto EnchantAllStatus() -> std::string;                         // "Enchant on Everyone: on" / "... off - <why>"

// Left Button Skills (left_button.cpp, no hook)
void LeftButtonSettings() noexcept;
auto LeftButtonInit(const D2RL::PluginContext* context) noexcept -> bool;
void LeftButtonUnload() noexcept;
auto LeftButtonStatus() -> std::string;

// Shrines (shrines.cpp): full time, longer, for friends
void ShrinesSettings() noexcept;
auto ShrinesInit(const D2RL::PluginContext* context) noexcept -> bool;
void ShrinesUnload() noexcept;
auto ShrinesStatus() -> std::string;

// Several Curses (several_curses.cpp)
void SeveralCursesSettings() noexcept;
auto SeveralCursesInit(const D2RL::PluginContext* context) noexcept -> bool;
void SeveralCursesUnload() noexcept;
auto SeveralCursesStatus() -> std::string;

// Safe after Loading (safe_loading.cpp)
void SafeLoadingSettings() noexcept;
auto SafeLoadingInit(const D2RL::PluginContext* context) noexcept -> bool;
void SafeLoadingUnload() noexcept;
auto SafeLoadingStatus() -> std::string;

// Identify All: the key, at pickup and the work itself (mass_identify.cpp), the button in the inventory or on the stash (identify_button.cpp)
void MassIdentifySettings() noexcept;
auto MassIdentifyInit(const D2RL::PluginContext* context) noexcept -> bool;   // after ButtonInit
void MassIdentifyRefresh() noexcept;                           // the settings changed
void MassIdentifyUnload() noexcept;
auto MassIdentifyStatus() -> std::string;
auto MassIdentifyOn() noexcept -> bool;                        // ready + switched on
auto MassIdentifyTomeClick() noexcept -> bool;                 // Shift + right click on a Tome of Identify in the inventory works
auto MassIdentifyRequest(const char* source) noexcept -> bool; // any thread: identifies everything, the answer is a chat line
auto MassIdentifyCheck() noexcept -> bool;                     // any thread: lists the items and the scrolls in the console, changes nothing
void IdentifyButtonInit(const D2RL::PluginContext* context) noexcept;   // called by MassIdentifyInit
void IdentifyButtonRefresh() noexcept;
auto IdentifyButtonStatus() -> std::string;                    // "on" / "off - <why>"

// Belt Refill (belt_refill.cpp, no hook)
void BeltRefillSettings() noexcept;
void BeltRefillInit(const D2RL::PluginContext* context) noexcept;   // before AutoDepositInit
void BeltRefillRefresh() noexcept;                              // the settings changed
auto BeltRefillStatus() -> std::string;
auto BeltRefillCheck() noexcept -> bool;                       // any thread: lists the columns and what would move in the console, moves nothing
auto BeltRefillKeeps(D2RL::UnitHandle player, std::uint32_t code) noexcept -> bool;   // game thread: a potion in the inventory the belt waits for
auto BeltWatch(bool wanted) noexcept -> bool;                  // Potion Pickup: remember the columns also while Belt Refill is off; false = this loader can not
// game thread, game = SessionInfo::generation. The place in the belt for a potion from outside, by the same rule: a column of its kind that is not full; false = none
auto BeltPlaceFor(D2RL::UnitHandle player, std::uint64_t game, std::uint32_t code, std::uint32_t& slot) noexcept -> bool;
auto BeltKnown(std::uint64_t game) noexcept -> bool;           // the columns are up to date: a "none" of BeltPlaceFor counts

// Stash Anywhere: the key, the window and the host's side (stash_anywhere.cpp, one function wrap, byte-checked), the button in the inventory (stash_button.cpp)
void StashAnywhereSettings() noexcept;
void StashAnywhereInit(const D2RL::PluginContext* context) noexcept;
void StashAnywhereRefresh() noexcept;                          // the settings changed
void StashAnywhereUnload() noexcept;
auto StashAnywhereOn() noexcept -> bool;
auto StashAnywhereOpen() noexcept -> bool;                     // the open stash was opened by it
auto StashAnywhereStatus() -> std::string;
auto StashAnywhereRequest(const char* source) noexcept -> bool;   // any thread: opens the stash, or closes it when it is open
// any thread: the stash is open right now in the mode "Only the Chronicle tab": Chronicle items go in, nothing comes out, no other tab, no gold, no stacks.
// false = no stash, the whole stash, or the real chest
auto StashChronicleOnly() noexcept -> bool;
void StashSay(const char* text) noexcept;                          // UI thread: a line on the screen while the stash lies over the chat
auto StashTakesAll() noexcept -> bool;                         // UI thread: the stash is open and it is the whole one
auto StashAnywhereCheck() noexcept -> bool;                    // any thread: the state in the console, changes nothing
void StashButtonInit(const D2RL::PluginContext* context) noexcept;   // called by StashAnywhereInit
void StashButtonRefresh() noexcept;
auto StashButtonHere() noexcept -> bool;                       // the loader took the button's layout
auto StashButtonStatus() -> std::string;

// Many Skill Points (skill_points.cpp, no hook)
void SkillPointsSettings() noexcept;
auto SkillPointsInit(const D2RL::PluginContext* context) noexcept -> bool;
void SkillPointsUnload() noexcept;
auto SkillPointsStatus() -> std::string;

// Skills in Town: buffs and Teleport in town (town_skills.cpp)
void TownSkillsSettings() noexcept;
auto TownSkillsInit(const D2RL::PluginContext* context) noexcept -> bool;
void TownSkillsRefresh() noexcept;                              // the settings changed
void TownSkillsUnload() noexcept;
auto TownSkillsStatus() -> std::string;

// Buff Refresh: a weaker cast of your own buff keeps the better level and starts the time anew (buff_refresh.cpp)
void BuffRefreshSettings() noexcept;
auto BuffRefreshInit(const D2RL::PluginContext* context) noexcept -> bool;
void BuffRefreshRefresh() noexcept;                              // the settings changed
void BuffRefreshUnload() noexcept;
auto BuffRefreshStatus() -> std::string;

// Waypoint Wheel: the mouse wheel changes the act in the Waypoint window (waypoint_wheel.cpp)
void WaypointWheelSettings() noexcept;
auto WaypointWheelInit(const D2RL::PluginContext* context) noexcept -> bool;
void WaypointWheelRefresh() noexcept;                              // the settings changed
void WaypointWheelUnload() noexcept;
auto WaypointWheelStatus() -> std::string;

// Loot Filter Marks: a light pillar and a map sign for a rule of the game's Loot Filter (loot_marks.cpp)
void LootMarksSettings() noexcept;
auto LootMarksInit(const D2RL::PluginContext* context) noexcept -> bool;
void LootMarksRefresh() noexcept;                              // the settings changed
void LootMarksUnload() noexcept;
auto LootMarksStatus() -> std::string;
// ---- for its marks and the ones of perfect items on the ground: UI thread, if nothing else is said
auto LootMarksPillar() noexcept -> bool;                        // switched on, and pillars are wanted
auto LootMarksSign() noexcept -> bool;                          // ... and map signs are wanted
auto LootMarksLabel() noexcept -> bool;                         // ... and the sign in the name of a drop that has none of its own (label_signs.cpp)
auto LootMarksInUse() noexcept -> bool;                         // the active profile has a ticked rule that can mark something
auto LootMarksColour() noexcept -> std::uint32_t;               // 0xRRGGBB
auto LootMarkRules(const D2RL::Items::ItemInfo& item) noexcept -> const std::vector<std::uint64_t>&;   // the ticked rules this drop meets, empty = none (each drop is looked at once); ask LootShown first. Copy it: it is gone with the next call
auto LootMarksStand(const std::vector<std::uint64_t>& rules) noexcept -> bool;   // one of them is still ticked and on, in the active profile
inline auto LootMarked(const D2RL::Items::ItemInfo& item) noexcept -> bool { return !LootMarkRules(item).empty(); }
// the rules of the active profile, read from the game's own Loot Filter (ground_native.cpp)
struct LootRule { std::string name; bool on = false, show = false; };
struct LootProfile { std::string active; std::set<std::string> profiles; std::vector<LootRule> rules; std::vector<std::uint8_t> raw; };   // names of profiles in capitals; active empty = none; raw = the rules as the game has them
auto LootRulesReady() noexcept -> bool;
auto LootRules(LootProfile& out) noexcept -> bool;
auto LootRuleMeets(const LootProfile& profile, std::size_t rule, std::uint32_t runtimeId, bool gold) noexcept -> bool;   // profile: read just now
// a drop on the ground: perfect? (perfect.cpp) 1 = yes, 0 = no, -1 = not known yet, ask again. Also before it is identified, when the game runs on this PC
auto PerfectDrop(const D2RL::Items::ItemInfo& item) noexcept -> int;
// map signs of such drops (sign_full.cpp), colours 0xRRGGBB. Render thread
enum class SignMark : std::uint8_t { None, Perfect, Filter, Both };   // the sign of the cell in the circle of Perfect; the pentagram in its own circle; the pentagram in the circle of Perfect
auto SignMarked(const D2RL::PluginContext* context, const D2RL::OverlayService* overlay, D2RL::Overlay::CanvasHandle canvas, D2RL::Overlay::ImageHandle atlas, int cell, SignMark mark, std::uint32_t perfect, std::uint32_t filter, float x, float y, float size, float alpha) noexcept -> bool;

// Potion Pickup: potions from the ground into the belt (potion_pickup.cpp)
void PotionPickupSettings() noexcept;
auto PotionPickupInit(const D2RL::PluginContext* context) noexcept -> bool;
void PotionPickupRefresh() noexcept;                              // the settings changed
void PotionPickupUnload() noexcept;
auto PotionPickupStatus() -> std::string;

// Quick NPC: Ctrl + click on an NPC takes the menu line you want (quick_npc.cpp)
void QuickNpcSettings() noexcept;
auto QuickNpcInit(const D2RL::PluginContext* context) noexcept -> bool;
void QuickNpcRefresh() noexcept;                              // the settings changed
void QuickNpcUnload() noexcept;
auto QuickNpcStatus() -> std::string;

// Stash Upgrade: a rune, gem or rejuvenation potion of the stack tabs one step up or down (stash_upgrade.cpp)
void StashUpgradeSettings() noexcept;
auto StashUpgradeInit(const D2RL::PluginContext* context) noexcept -> bool;
void StashUpgradeRefresh() noexcept;                              // the settings changed
void StashUpgradeUnload() noexcept;
auto StashUpgradeStatus() -> std::string;
auto StashUpgradeOn() noexcept -> bool;                        // UI thread: its two clicks work
auto StashUpgradeDown() noexcept -> bool;                      // Alt + right click = one step back down
auto StashUpgradeStackUnderPointer() noexcept -> std::uint32_t;   // UI thread: the item code of that stack, 0 = none

// Cube Tools: into the closed cube, empty the cube, a full inventory picks up into the cube (cube_tools.cpp)
void CubeToolsSettings() noexcept;
auto CubeToolsInit(const D2RL::PluginContext* context) noexcept -> bool;
void CubeToolsRefresh() noexcept;                              // the settings changed
void CubeToolsUnload() noexcept;
auto CubeToolsStatus() -> std::string;
auto CubeToolsEmpties() noexcept -> bool;                      // UI thread: Shift + right click empties the cube
auto CubeToolsTakes() noexcept -> bool;                        // UI thread: Ctrl + Shift + left click in the inventory puts an item into the closed cube now

// Our clicks as lines in the tooltip of the cube and of the stacks (click_lines.cpp)
void ClickLinesInit(const D2RL::PluginContext* context) noexcept;
void ClickLinesUnload() noexcept;

// Summons Stay: your summons are there again in the next game (summons_stay.cpp)
void SummonsStaySettings() noexcept;
auto SummonsStayInit(const D2RL::PluginContext* context) noexcept -> bool;
void SummonsStayRefresh() noexcept;                              // the settings changed
void SummonsStayUnload() noexcept;
auto SummonsStayStatus() -> std::string;

// Secret Cow Level Waypoint (cow_waypoint.cpp)
void CowWaypointSettings() noexcept;
auto CowWaypointInit(const D2RL::PluginContext* context) noexcept -> bool;
void CowWaypointRefresh() noexcept;                              // the settings changed
void CowWaypointUnload() noexcept;
auto CowWaypointStatus() -> std::string;

// Uber Portals: the portals of the keys and organs in Act 5 do not open on top of each other (uber_portals.cpp)
void UberPortalsSettings() noexcept;
auto UberPortalsInit(const D2RL::PluginContext* context) noexcept -> bool;
void UberPortalsRefresh() noexcept;   // the settings changed
void UberPortalsUnload() noexcept;
auto UberPortalsStatus() -> std::string;

// Friendly Auras in Town: a mercenary's, your and your party's friendly auras reach the friends in town too (town_auras.cpp)
void TownAurasSettings() noexcept;
auto TownAurasInit(const D2RL::PluginContext* context) noexcept -> bool;
void TownAurasRefresh() noexcept;   // the settings changed
void TownAurasUnload() noexcept;
auto TownAurasStatus() -> std::string;

// Chests without Keys: locked chests open without a key (open_chests.cpp)
void OpenChestsSettings() noexcept;
auto OpenChestsInit(const D2RL::PluginContext* context) noexcept -> bool;
void OpenChestsRefresh() noexcept;   // the settings changed
void OpenChestsUnload() noexcept;
auto OpenChestsStatus() -> std::string;

// Difficulty at the Character Screen: keys and buttons for Normal, Nightmare and Hell (start_difficulty.cpp)
void StartDifficultySettings() noexcept;
auto StartDifficultyInit(const D2RL::PluginContext* context) noexcept -> bool;
void StartDifficultyRefresh() noexcept;   // the settings changed
void StartDifficultyUnload() noexcept;
auto StartDifficultyStatus() -> std::string;
auto StartDifficultyTell() noexcept -> bool;    // "skqol difficulty"

// Item Lock: worn gear and charms can not be moved by accident (item_lock.cpp)
void ItemLockSettings() noexcept;
auto ItemLockInit(const D2RL::PluginContext* context) noexcept -> bool;
void ItemLockRefresh() noexcept;   // the settings changed
void ItemLockUnload() noexcept;
auto ItemLockStatus(bool ask = false) -> std::string;
auto ItemLockCharmStays(D2RL::Items::ItemContainer container) noexcept -> bool;   // a charm there stays, and the player has been told. UI thread or the host's game thread
auto ItemLocked(const D2RL::Items::ItemInfo& item) noexcept -> bool;    // UI thread: a worn item or a charm that must stay where it is (item.container counts)
void ItemLockRefused(const D2RL::Items::ItemInfo& item) noexcept;      // UI thread: the line for a click that does nothing because of it

// Charm Inventory: charms on a page and in a window of their own (charm_inventory.cpp)
void CharmInventorySettings() noexcept;
void CharmInventoryInit(const D2RL::PluginContext* context) noexcept;   // the LAST step of the load
void CharmInventoryUnload() noexcept;                                  // the FIRST step of the unload
auto CharmInventoryTakeOnly() noexcept -> bool;                        // this start charms can only be taken out: the size of the page is not known
auto CharmInventoryActive() noexcept -> bool;                          // it runs and is switched on; any thread
void CharmInventoryToggle() noexcept;                                  // UI thread: opens or closes the window
void CharmInventoryWindows() noexcept;                                 // UI thread: a window of the game or of a plugin opened or closed
auto CharmInventoryStarted() noexcept -> bool;                         // false = still loading: neither on nor off yet
auto CharmInventoryStatus() -> std::string;
namespace SkCharms { struct Table; }
auto CharmInventoryTable() noexcept -> const SkCharms::Table*;         // charms_api.h, for the Armory; nullptr = the page is not ours
void CharmButtonInit(const D2RL::PluginContext* context) noexcept;     // its button (charm_button.cpp)
void CharmButtonRefresh() noexcept;                                    // the settings changed
auto CharmButtonListens() noexcept -> bool;                            // its listener for the windows is there
auto CharmButtonStatus() -> std::string;

// Town Places: people, arrival and town portal nearer to each other in Acts 2, 3 and 5 (town_places.cpp)
void TownPlacesSettings() noexcept;
auto TownPlacesInit(const D2RL::PluginContext* context) noexcept -> bool;
void TownPlacesRefresh() noexcept;   // the settings changed
void TownPlacesUnload() noexcept;
auto TownPlacesStatus() -> std::string;
auto TownPlacesLookSwitch() noexcept -> bool;                 // console: only look and log, until Diablo II ends; false = it can not
// the waypoint that stands in the Secret Cow Level in this game (host), for the Waypoint Compass: the map's own list does not have it. UI thread
auto CowWaypointPlace(std::uint32_t level, float& x, float& y) noexcept -> bool;

// Remove a name at Anya (unpersonalize.cpp)
void UnpersonalizeSettings() noexcept;
auto UnpersonalizeInit(const D2RL::PluginContext* context) noexcept -> bool;
void UnpersonalizeUnload() noexcept;
auto UnpersonalizeStatus() -> std::string;

// Perfect Items (perfect.cpp judges + the tooltip line, perfect_fx.cpp the effects, no hook of its own)
void PerfectSettings() noexcept;
auto PerfectInit(const D2RL::PluginContext* context) noexcept -> bool;
void PerfectUnload() noexcept;
// -1 = not decided yet, 0 = not perfect / module off, 1 = perfect. UI thread; mayCompute = false only reads the cache.
auto PerfectItemState(const D2RL::PluginContext* context, D2RL::ItemHandle item, bool mayCompute) noexcept -> int;
// true while an item tooltip is up (built within 150 ms): its item and whether it is perfect
auto PerfectTooltip(D2RL::ItemHandle& item, bool& perfect) noexcept -> bool;
auto PerfectLine() noexcept -> std::string;                     // the line of the tooltip with its colour, "" = switched off. UI thread
auto PerfectFxInit(const D2RL::PluginContext* context) noexcept -> bool;   // after TipBoxInit
// A window of ours that shows items (the Armory): the same effects on its pictures and round its item tooltip. The window says so again at least
// every 0.3 s, else they end by themselves; {} and false = at once. Screen pixels; worn = follows "Equipped items". UI thread.
struct PerfectSpot { float l = 0, t = 0, r = 0, b = 0; std::uint32_t seed = 0; bool worn = false; };
void PerfectWindow(const std::vector<PerfectSpot>& spots) noexcept;
void PerfectWindowTip(bool up, bool perfect, const PerfectSpot& box = {}) noexcept;   // up = the tooltip on the screen belongs to this window; box = where, when
                                                                // the window drew it itself (else it is the game's own)
void PerfectFindSearch() noexcept;                              // once every plugin is loaded: the UI Bundle's stash search
void PerfectFxUnload() noexcept;

// Act IV Pillars: always see-through in the town (act4_pillars.cpp, one function wrap, byte-checked)
void Act4PillarsSettings() noexcept;
auto Act4PillarsInit(const D2RL::PluginContext* context) noexcept -> bool;
void Act4PillarsRefresh() noexcept;   // the settings changed
void Act4PillarsUnload() noexcept;
auto Act4PillarsStatus() -> std::string;
