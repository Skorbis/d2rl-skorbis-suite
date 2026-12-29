// Skorbis UI Bundle - shared declarations for every module of the plugin.
#pragma once

#include "game_call.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <D2RLPlugin/api.h>

#include "sk_input.h"   // shared: mouse, wheel and typing (SDK input listener; window procedure on older loaders)
#include "sk_toml.h"    // shared: toml reader / writer + the config copies

#define SKORBIS_BUNDLE_VERSION "0.10.0"   // plugin + data mod share it

// Loader services every module may use (main.cpp queries them once).
extern const D2RL::WidgetService*      widgets;
extern const D2RL::ThreadService*      threads;
extern const D2RL::SharedEventService* events;

// ---- settings: one cached parse of skorbis-ui-bundle.toml (config.cpp) ----------------------------------------------
void SkorbisCfgInit(const D2RL::PluginContext* context) noexcept;
void SkorbisCfgReload() noexcept;
auto SkorbisCfgReadable() noexcept -> bool;   // the last look at the file worked (no file yet = it did too)
auto SkorbisCfgGeneration() noexcept -> std::uint32_t;
auto SkorbisCfg(const char* section, const char* key, const char* fallback) noexcept -> std::string;
auto SkorbisCfgBool(const char* section, const char* key, bool fallback) noexcept -> bool;
auto SkorbisCfgFloat(const char* section, const char* key, float fallback) noexcept -> float;
auto SkorbisCfgSet(const char* section, const char* key, const std::string& value, int quote = -1) noexcept -> bool;   // quote as SkTomlSet
// the colour of the stash search and the stat book search (text + effects): three have hand made shades and text boxes of their own, the rest is ColourOwn (search_colour.h)
enum SkorbisColour : int { ColourOrange = 0, ColourBlue = 1, ColourPurple = 2, ColourCount = 3, ColourOwn = 3 };
auto SkorbisBundleOn() noexcept -> bool;   // [bundle] enabled - every module checks it
// D2RLoader 1.4.2+: re-read the toml when it changes on disk (hand edits, Options > Extensions of the Safeguards Bundle)
void SkorbisCfgWatch(const D2RL::PluginContext* context) noexcept;

// ---- Options > Extensions: the tab is the Skorbis Safeguards Bundle's; we publish our sections to it -------------------------
// (extensions_service.h, SkExtPublish in main.cpp).
// After a change of the toml from outside (the tab, a hand edit): every module's apply (main.cpp, SkorbisCfgWatch)
void ExtensionsApplyAll() noexcept;

// ---- module "Advanced Stats" = the stat book (advanced_stats.cpp) ----------------------------------------------------------
auto StatBookInit(const D2RL::PluginContext* context) noexcept -> bool;
void StatBookUnload() noexcept;
auto StatBookPadInput(D2RL::Input::InputEvent* event) noexcept -> bool;   // from the controller listener of wiki_pad.cpp; true = taken
void StatBookOnUiMessage(const D2RL::SharedEvents::UiMessageEvent* event) noexcept;
auto SkorbisStackCount(std::uint32_t runtimeId) noexcept -> int;   // Socketables / Materials stack size (item data +0x9C), 0 = unknown
auto SkorbisPlayerStat(int stat, std::int32_t& value) noexcept -> bool;   // local player stat (Effective, raw), UI thread
auto SkorbisItemQuantity(std::uint32_t runtimeId) noexcept -> int;        // item stat 70 (stack size), 0 = unknown
auto SkorbisItemGfx(std::uint32_t runtimeId) noexcept -> int;            // picture variant byte (item data +0x5E), -1 = unknown

// ---- module "Stash Navigation" = shared page grid + item search (stash_search.cpp) ------------------------------------
auto StashSearchInit(const D2RL::PluginContext* context) noexcept -> bool;
void StashSearchUnload() noexcept;
auto StashSearchCovers(long x, long y) noexcept -> bool;          // window pixel on its list, pop-up or note editor
auto StashSearchTyping(bool stop) noexcept -> bool;                // one of its boxes is typed in; stop = end that
auto StashSearchPadBusy() noexcept -> bool;                       // its list or pop-up is open with a controller, or a jump waits
auto SkorbisTextW(const std::string& text, int pt) -> int;            // width of Exocet text in panel units, as the stash search adds it up (Large Font Mode counts)
struct SkTipPiece { int colour = 0, x = 0, w = 0; std::string text; };   // colour: 0 white, 1 grey, 2 blue, 3 yellow, 4 green, 5 gold, 6 orange, 7 red
struct SkTipBox { int w = 0; std::vector<std::vector<SkTipPiece>> lines; };   // lines centred in the width w
auto SkorbisTipBox(const D2RL::Items::ItemInfo& item) -> SkTipBox;   // UI thread; an item's text as the preview of the stash search shows it (letters 26)
auto StashSearchCursor(long& x, long& y) noexcept -> bool;        // the one cursor filter of the stash (SkCursorHook); asks ChronicleCursor too
// ---- module "Chronicle Tab" (chronicle_tab.cpp) ---------------------------------------------------------------------------
auto ChronicleTabInit(const D2RL::PluginContext* context) noexcept -> bool;
void ChronicleTabUnload() noexcept;
auto ChronicleTabNow(int fourTabs) noexcept -> int;                // UI thread; the open tab as the stash search counts them (4 = Chronicle); no Chronicle tab: fourTabs
auto ChronicleTabOnBar(int tab) noexcept -> int;                  // where that tab is on the tab bar
auto ChronicleTabWidth(int normal) noexcept -> int;               // width of one stash tab: five narrower ones with the Chronicle tab
auto ChronicleOnly() noexcept -> bool;                            // any thread; Stash Anywhere opened the stash for the Chronicle tab alone: no jump to another tab
auto ChronicleCursor(long& x, long& y) noexcept -> bool;          // SkCursorFilter part: the cursor is on the Chronicle tab's plate
// wiki_pad.cpp: the Skorbis Ingame Wiki with a controller
void WikiPadInit(const D2RL::PluginContext* context) noexcept;
void WikiPadOnUiMessage(const D2RL::SharedEvents::UiMessageEvent* event) noexcept;
void WikiPadUnload() noexcept;
auto WikiPadListens() noexcept -> bool;   // its controller listener was taken: the stat book in the Character window needs it
auto StashSearchOnUiMessage(const D2RL::SharedEvents::UiMessageEvent* event) noexcept -> bool;   // true = it was the controller's search button
void SkorbisItemSize(std::uint32_t code, int& w, int& h) noexcept;   // inventory size from the Items table (1x1 until loaded)

// ---- modules "Belt Notches", "Orb Values", "Item Quantity" (belt_notches.cpp, orb_values.cpp, item_quantity.cpp) ----------
auto BeltNotchesInit(const D2RL::PluginContext* context) noexcept -> bool;
void BeltNotchesUnload() noexcept;
auto OrbValuesInit(const D2RL::PluginContext* context) noexcept -> bool;
void OrbValuesUnload() noexcept;
auto ItemQuantityInit(const D2RL::PluginContext* context) noexcept -> bool;
void ItemQuantityUnload() noexcept;

// ---- module "Area Level" (area_level.cpp, one SDK function wrap, byte-checked) ------------------------------------------------
auto SkorbisAreaName(std::string& name) noexcept -> bool;   // the player's area as the map text shows it, without the level (UI thread)
auto AreaLevelInit(const D2RL::PluginContext* context) noexcept -> bool;
void AreaLevelUnload() noexcept;

// ---- module "Game Timer" (game_timer.cpp) ------------------------------------------------------------------------------------
auto GameTimerInit(const D2RL::PluginContext* context) noexcept -> bool;
void GameTimerUnload() noexcept;
// time played in this game without load screens and pauses, also with the timer line off; false = no game. UI thread
auto SkorbisGameClock(std::uint64_t& game, std::uint64_t& countedMs) noexcept -> bool;

auto SkorbisGameRunning() noexcept -> bool;                       // in a game, no load screen, no pause menu (UI thread)
auto SkorbisInWorld() noexcept -> bool;                           // the player stands in an area, paused or not; false for a refused character (UI thread)
auto SkorbisGameTimerText(std::string& text) noexcept -> bool;   // "00:12:34"; false = the line is switched off (UI thread)

// ---- module "Automap" (small_map.cpp, no hook) ----------------------------------------------------------------------------
auto SmallMapInit(const D2RL::PluginContext* context) noexcept -> bool;
void SmallMapUnload() noexcept;
auto SkorbisMapTextSplit() noexcept -> bool;               // the text stands around the map: the timer is in it already
auto SkorbisMapLabels() noexcept -> bool;                  // Game Info: "Timer: " before the time

// ---- module "XP Bar" (xp_bar.cpp) --------------------------------------------------------------------------------------------
auto XpBarInit(const D2RL::PluginContext* context) noexcept -> bool;
void XpBarUnload() noexcept;

// ---- Large Font Mode: the game's art strip under our windows (large_strip.cpp) ------------------------------------------------
void LargeStripInit(const D2RL::PluginContext* context) noexcept;
void LargeStripUnload() noexcept;

// ---- module "Always Show Sockets" (always_sockets.cpp, three SDK function wraps, byte-checked) ------------------------------
auto AlwaysSocketsInit(const D2RL::PluginContext* context) noexcept -> bool;
void AlwaysSocketsUnload() noexcept;

// ---- module "Rune Upgrades" (rune_upgrades.cpp, no hook) --------------------------------------------------------------------
auto RuneUpgradesInit(const D2RL::PluginContext* context) noexcept -> bool;
void RuneUpgradesUnload() noexcept;

inline auto SkorbisNowMs() noexcept -> std::uint64_t {
	return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

// ---- module "Mini Views" (mini_views.cpp) ----------------------------------------------------------------------------
auto MiniViewsInit(const D2RL::PluginContext* context) noexcept -> bool;
void MiniViewsUnload() noexcept;
auto StatusHudInit(const D2RL::PluginContext* context) noexcept -> bool;   // statushud/status_hud.cpp
void StatusHudUnload() noexcept;
// Module "Monster HUD" (monster_display.cpp, based on CelestialRayOne's Monster Display, MIT): exact life, level, type,
// affixes with aura levels, resistances, immunities and frames by type in the monster HUD. Two inline hooks (byte-checked).
auto MonsterDisplayInit(const D2RL::PluginContext* context) noexcept -> bool;
void MonsterDisplayUnload() noexcept;
void MonsterDisplayOnUiMessage(const D2RL::PluginContext* context) noexcept;   // module off: our empty frames leave the screen
auto MonsterDisplayStandDownNote() noexcept -> const char*;   // nullptr = not stood down
// Exact life samples of the hovered monster (~120 ms) for the floating numbers. Called on the thread that stored the sample.
using SkMonsterLifeFn = void (*)(std::uint32_t unitId, std::int64_t life, std::int64_t maxLife) noexcept;
extern std::atomic<SkMonsterLifeFn> SkMonsterLifeSink;

// ---- module "Floating Numbers" (floating_numbers.cpp overlay; float_native.cpp hits + world-to-screen, PyreFly-based) -----
auto FloatingNumbersInit(const D2RL::PluginContext* context) noexcept -> bool;
void FloatingNumbersUnload() noexcept;
struct SkF2Hit { std::uint32_t id; std::int64_t value, maxLife; bool crit, kill; float worldX, worldY; bool crush = false; };   // crush: the part a Crushing Blow took
using SkF2HitFn = void (*)(const SkF2Hit& hit) noexcept;   // game thread, after the native lock is released
auto F2NativeInit(const D2RL::PluginContext* context) noexcept -> bool;   // false = witnesses differ -> module off
auto F2Ready() noexcept -> bool;
auto F2CritReady() noexcept -> bool;
void F2SetSink(SkF2HitFn fn) noexcept;
void F2SetPlayer(std::uint32_t playerId, bool inGame) noexcept;
void F2Pump() noexcept;                                           // overlay thread, every frame
void F2OnDeath(std::uint32_t id) noexcept;
auto F2BeginFrame(float w, float h) noexcept -> void*;            // overlay thread: projection for this frame (+ clip)
void F2EndFrame(void* token) noexcept;
auto F2Project(float worldX, float worldY, float& sx, float& sy) noexcept -> bool;
auto F2Position(std::uint32_t id, float& worldX, float& worldY) noexcept -> bool;
auto F2Player(float& worldX, float& worldY) noexcept -> bool;   // the player's own character
auto F2StatusLine() noexcept -> std::string;

// ---- modules "Inventory Buttons" + "Stash Buttons" (inventory_slots.cpp; shared service: inventory_slots_api.h) ------------------------
auto InventorySlotsInit(const D2RL::PluginContext* context) noexcept -> bool;
void InventorySlotsUnload() noexcept;

// ---- the charm page (charm_page.cpp): held here while the QoL Bundle does not have it, and what modules ask about its Charm Inventory ---------------
void CharmPageInit(const D2RL::PluginContext* context) noexcept;                  // load, before everything else
void CharmPageReport() noexcept;                                                 // console: who has the page, and the charms on it
// No Charm Inventory in the QoL Bundle (or it is off, or not connected yet) = not active, not open, 10 x 4
auto CharmInventoryActive() noexcept -> bool;                                    // module on
auto CharmInventoryPageCounts() noexcept -> bool;                                // charms on the page work, also while we hold it
auto CharmInventoryCountsInventory() noexcept -> bool;                           // charms in the inventory work
auto CharmInventoryOpen() noexcept -> bool;                                      // its window is open (UI thread)
void CharmInventorySize(int& w, int& h) noexcept;                                // page size in cells (fixed after load)
// The Lock of the QoL Bundle holds this charm (item.container counts): it stays where it is, and the player has got his line. Right before a move of
// ours on the host (game thread) or on the UI thread. Not a charm, no QoL Bundle or its Lock off = false
auto CharmStays(const D2RL::Items::ItemInfo& item) noexcept -> bool;

// ---- module "Stat Tooltips" (stat_tooltips.cpp Character window, merc_tips.cpp Mercenary window, native_stats.cpp helper) --
auto NativeStatsInit(const D2RL::PluginContext* context) noexcept -> bool;   // byte-checked game calls (see the file head)
void NativeSkillInit(const D2RL::PluginContext* context) noexcept;
auto StatTipsInit(const D2RL::PluginContext* context) noexcept -> bool;
void PlusTipsInit(const D2RL::PluginContext* context) noexcept;   // the plus buttons of the Character window (plus_tips.cpp)
void PlusTipsUnload() noexcept;
void StatTipsOnUiMessage(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event) noexcept;
auto MercTipsInit(const D2RL::PluginContext* context) noexcept -> bool;
void MercTipsOnUiMessage(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event) noexcept;
auto SkorbisStatTips(bool merc) noexcept -> bool;   // tooltips on: bundle + [stat_tooltips] enabled + character / mercenary
// native stats (UI thread). ReadMercStat returns true with hasMerc = false when there is no mercenary.
auto ReadPlayerStat(std::int32_t stat, std::int32_t& value) noexcept -> bool;
auto ReadMercStat(std::int32_t stat, std::int32_t& value, bool& hasMerc) noexcept -> bool;
auto ReadPlayerStatLayer(std::int32_t stat, std::int32_t layer, std::int32_t& value) noexcept -> bool;
auto NativeLogStates(const D2RL::PluginContext* context) noexcept -> void;
auto NativeStateActive(std::int32_t state, bool merc = false) noexcept -> bool;
auto NativeStateStat(std::int32_t state, std::int32_t statId, std::int32_t& raw, bool merc = false) noexcept -> bool;
auto NativeStateStatList(std::int32_t state, std::int32_t* ids, std::int32_t* values, int max) noexcept -> int;
auto NativePlayerUnit() noexcept -> void*;                 // also the stat book's units (one route for the bundle)
auto NativeMercUnit(void* player) noexcept -> void*;
auto NativeItemUnit(std::uint32_t runtimeId) noexcept -> void*;
auto NativeStateEntries(std::int32_t state, bool merc, std::int32_t& skill, std::uint32_t* ids, std::int32_t* values, int max) noexcept -> int;
// Stat book tooltips in the Stat Tooltips style (stat_tooltips.cpp). kind: 0 item slot (gold), 1 skill / aura / set (orange),
// 2 base / other (grey). value = the book's own formatted value text; negative = red.
struct StatBookTipPart { std::string label; std::string value; bool negative; int kind; };
auto StatTipsBookTip(const std::string& title, const std::vector<StatBookTipPart>& parts, const std::string& extra) -> std::string;
auto StatTipsMercItems(int statId) -> std::vector<std::pair<std::string, int>>;
auto NativeMercItemStats(std::int32_t statId, std::uint32_t* codes, std::int32_t* values, int max) noexcept -> int;   // -1 = unreadable
auto NativeMercClass(std::int32_t& classId) noexcept -> bool;
auto NativeLocalPlayerName(char* out, int size) noexcept -> bool;
auto NativePlayerName(std::uint32_t unitId, char* out, int size) noexcept -> bool;
auto NativeMonsterUnit(std::uint32_t unitId, std::uint32_t& classId, std::uint8_t* data, int size) noexcept -> bool;
auto NativePetCount(std::int32_t petType) noexcept -> int;
auto NativePetStat(std::int32_t petType, int index, std::int32_t stat, std::int32_t& value) noexcept -> bool;
auto NativePetClass(std::int32_t petType, int index, std::int32_t& classId) noexcept -> bool;
auto NativeDifficulty() noexcept -> int;
auto NativeDifficultyOfUnit(void* unit) noexcept -> int;
auto NativeItemStat(std::uint32_t runtimeId, std::int32_t statId, std::int32_t& value) noexcept -> bool;
auto NativeItemData(std::uint32_t runtimeId, std::uint8_t* out, int size) noexcept -> bool;
auto NativeItemStatLayer(std::uint32_t runtimeId, std::int32_t statId, std::int32_t layer, std::int32_t& value) noexcept -> bool;
auto NativePlayerSkillLevel(std::int32_t skillId, std::int32_t& total, std::int32_t& base) noexcept -> bool;
auto NativeUnitSkillLevel(void* unit, std::int32_t skillId) noexcept -> std::int32_t;   // total level, 0 = none. Call on the unit's own thread
auto NativeMercSkillLevel(std::int32_t skillId, std::int32_t& total, std::int32_t& base) noexcept -> bool;
auto NativeMercItems(void** items, std::uint32_t* codes, int max) noexcept -> int;   // -1 = unreadable
auto NativeUnitStatLayer(void* unit, std::int32_t statId, std::int32_t layer, std::int32_t& value) noexcept -> bool;
// tooltip builders shared with merc_tips.cpp (stat_tooltips.cpp)
auto MercPoolTooltip(int which, const std::string& shown) -> std::string;
auto MercPhysResistSources(int total) -> std::string;
auto MercSkillTooltip(int icon) -> std::string;   // icon 0 to 2; empty = the game's own text stays
auto PhysResistTooltip(int value, const std::string& sources) -> std::string;
auto MercResistTooltip(int index) -> std::string;
// Status HUD tooltip headers in the Character-tooltip style (spell_tooltips.inc). Lines top-down.
auto BuffSkillSummary(std::int32_t skillId, std::int32_t castLevel, bool itemProc, int sourceKind, bool merc, const std::string& ownerName,
	std::vector<std::string>& lines) -> bool;
auto BuffAuraHeader(std::int32_t skillId, std::int32_t level, int category, int sourceKind, bool merc, const std::string& ownerName,
	std::vector<std::string>& lines) -> void;
auto BuffAuraStatLines(std::int32_t skillId, std::int32_t level, int category, bool own, std::vector<std::string>& lines) -> bool;
