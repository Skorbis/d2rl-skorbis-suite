// Skorbis UI Bundle - shared declarations for every module of the plugin.
#pragma once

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

#define SKORBIS_BUNDLE_VERSION "0.15.1"   // plugin + data mod share it

// Loader services every module may use (main.cpp queries them once).
extern const D2RL::WidgetService*      widgets;
extern const D2RL::ThreadService*      threads;
extern const D2RL::SharedEventService* events;

// ---- settings: one cached parse of skorbis-ui-bundle.toml (config.cpp) ----------------------------------------------
void SkorbisCfgInit(const D2RL::PluginContext* context) noexcept;
void SkorbisCfgReload() noexcept;
auto SkorbisCfgGeneration() noexcept -> std::uint32_t;
auto SkorbisCfg(const char* section, const char* key, const char* fallback) noexcept -> std::string;
auto SkorbisCfgBool(const char* section, const char* key, bool fallback) noexcept -> bool;
auto SkorbisCfgFloat(const char* section, const char* key, float fallback) noexcept -> float;
auto SkorbisCfgSet(const char* section, const char* key, const std::string& value, int quote = -1) noexcept -> bool;   // quote as SkTomlSet
// the colour choice of Perfect Items, the stash search and the stat book search (text + effects)
enum SkorbisColour : int { ColourOrange = 0, ColourBlue = 1, ColourPurple = 2, ColourCount = 3 };
inline auto SkorbisCfgColour(const char* section, const char* key, SkorbisColour fallback) noexcept -> SkorbisColour {
	const std::string v = SkorbisCfg(section, key, "");
	return v == "orange" ? ColourOrange : v == "blue" ? ColourBlue : v == "purple" ? ColourPurple : fallback;
}
auto SkorbisBundleOn() noexcept -> bool;   // [bundle] enabled - every module checks it
// D2RLoader 1.4.2+: re-read the toml when it changes on disk (hand edits, Options > Extensions of the Safeguards Bundle)
void SkorbisCfgWatch(const D2RL::PluginContext* context) noexcept;

// ---- Options > Extensions: the tab is the Skorbis Safeguards Bundle's; we publish our sections to it -------------------------
// Service "extensions-settings" (extensions_api.h): sections, rows, stand-down notes, and "applied" (re-read the toml + the
// module's apply). Call after every module's Init + SkModel::SortSections.
auto ExtensionsServiceInit(const D2RL::PluginContext* context) noexcept -> bool;
// After a change of the toml from outside (the tab, a hand edit): every module's apply (main.cpp, SkorbisCfgWatch)
void ExtensionsApplyAll() noexcept;

// ---- module "Advanced Stats" = the stat book (advanced_stats.cpp) ----------------------------------------------------------
auto StatBookInit(const D2RL::PluginContext* context) noexcept -> bool;
void StatBookUnload() noexcept;
auto SkorbisStackCount(std::uint32_t runtimeId) noexcept -> int;   // Socketables / Materials stack size (item data +0x9C), 0 = unknown
auto SkorbisPlayerStat(int stat, std::int32_t& value) noexcept -> bool;   // local player stat (Effective, raw), UI thread
auto SkorbisItemQuantity(std::uint32_t runtimeId) noexcept -> int;        // item stat 70 (stack size), 0 = unknown
auto SkorbisItemGfx(std::uint32_t runtimeId) noexcept -> int;            // picture variant byte (item data +0x5E), -1 = unknown

// ---- module "Stash Navigation" = shared page grid + item search (stash_search.cpp) ------------------------------------
auto StashSearchInit(const D2RL::PluginContext* context) noexcept -> bool;
void StashSearchUnload() noexcept;
void SkorbisItemSize(std::uint32_t code, int& w, int& h) noexcept;   // inventory size from the Items table (1x1 until loaded)

// ---- modules "Belt Notches", "Orb Values", "Item Quantity" (belt_notches.cpp, orb_values.cpp, item_quantity.cpp) ----------
auto BeltNotchesInit(const D2RL::PluginContext* context) noexcept -> bool;
void BeltNotchesUnload() noexcept;
auto OrbValuesInit(const D2RL::PluginContext* context) noexcept -> bool;
void OrbValuesUnload() noexcept;
auto ItemQuantityInit(const D2RL::PluginContext* context) noexcept -> bool;
void ItemQuantityUnload() noexcept;

// ---- module "Perfect Items" (perfect.cpp judges + the tooltip line, perfect_fx.cpp effects, tooltip_box.cpp real box) -------
inline auto SkorbisNowMs() noexcept -> std::uint64_t {
	return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
auto PerfectInit(const D2RL::PluginContext* context) noexcept -> bool;
void PerfectUnload() noexcept;
// -1 = not decided yet, 0 = not perfect / module off, 1 = perfect. UI thread; mayCompute = false only reads the cache.
auto PerfectItemState(const D2RL::PluginContext* context, D2RL::ItemHandle item, bool mayCompute) noexcept -> int;
// true while an item tooltip is up (built within 150 ms): its item and whether it is perfect
auto PerfectTooltip(D2RL::ItemHandle& item, bool& perfect) noexcept -> bool;
auto PerfectFxInit(const D2RL::PluginContext* context) noexcept -> bool;
void PerfectFxUnload() noexcept;
// the REAL screen box of the tooltip the game drew within maxAgeMs (own hook on TooltipsPanel::Draw); false = hook off / none
auto TipBoxInit(const D2RL::PluginContext* context) noexcept -> bool;
void TipBoxUnload() noexcept;
auto TipBoxReal(float& l, float& t, float& r, float& b, std::uint64_t maxAgeMs) noexcept -> bool;
auto TipBoxStatus() noexcept -> std::string;
// how bright an effect on this screen rect (overlay pixels) may be: 0 = a stash search box (result list, item preview, pop-up,
// note editor) lies over it, less than 1 = the search darkens this item, 1 = normal
auto StashSearchLight(float l, float t, float r, float b) noexcept -> float;

// ---- module "Mini Views" (mini_views.cpp) ----------------------------------------------------------------------------
auto MiniViewsInit(const D2RL::PluginContext* context) noexcept -> bool;
void MiniViewsUnload() noexcept;
auto StatusHudInit(const D2RL::PluginContext* context) noexcept -> bool;   // statushud/status_hud.cpp
void StatusHudUnload() noexcept;
// Module "Monster HUD" (monster_display.cpp, based on CelestialRayOne's Monster Display, MIT): exact life, level, type,
// affixes with aura levels, resistances, immunities and frames by type in the monster HUD. Two inline hooks (byte-checked).
auto MonsterDisplayInit(const D2RL::PluginContext* context) noexcept -> bool;
void MonsterDisplayUnload() noexcept;
auto MonsterDisplayStandDownNote() noexcept -> const char*;   // nullptr = not stood down
// Exact life samples of the hovered monster (~120 ms) for the floating numbers. Called on the thread that stored the sample.
using SkMonsterLifeFn = void (*)(std::uint32_t unitId, std::int64_t life, std::int64_t maxLife) noexcept;
extern std::atomic<SkMonsterLifeFn> SkMonsterLifeSink;

// ---- module "Floating Numbers" (floating_numbers.cpp overlay; float_native.cpp hits + world-to-screen, PyreFly-based) -----
auto FloatingNumbersInit(const D2RL::PluginContext* context) noexcept -> bool;
void FloatingNumbersUnload() noexcept;
struct SkF2Hit { std::uint32_t id; std::int64_t value, maxLife; bool crit, kill; float worldX, worldY; };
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
auto F2StatusLine() noexcept -> std::string;

// ---- module "Inventory Buttons" (inventory_slots.cpp; shared service: inventory_slots_api.h) ------------------------
auto InventorySlotsInit(const D2RL::PluginContext* context) noexcept -> bool;
auto InventorySlotsOnUiMessage(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event) noexcept -> bool;
void InventorySlotsUnload() noexcept;

// ---- module "Charm Inventory" (charm_inventory.cpp): our own charm page + window ---------------------------------------
auto CharmInventoryInit(const D2RL::PluginContext* context) noexcept -> bool;   // load: page, panel of the chosen size, hotkeys
auto CharmInventoryActive() noexcept -> bool;                                    // module on (button shown)
auto CharmInventoryCountsInventory() noexcept -> bool;                           // inventory charms count too (allow_inventory_charms)
auto CharmInventoryOpen() noexcept -> bool;                                      // our window is open (UI thread)
void CharmInventorySize(int& w, int& h) noexcept;                                // page size in cells (fixed after load)
void CharmInventoryToggle(const D2RL::PluginContext* context) noexcept;          // UI thread: open / close our window
void CharmInventoryUnload() noexcept;
// own hook (charm_drop_line.cpp): "Move" instead of "Drop" in the tooltip footer; decide(unit id, class id) = swap for this item
using CharmDropDecide = bool (*)(std::uint32_t unitId, std::uint32_t classId) noexcept;
auto CharmDropLineInit(const D2RL::PluginContext* context, CharmDropDecide decide) noexcept -> bool;
void CharmDropLineUnload() noexcept;
auto CharmDropLineOn() noexcept -> bool;
auto CharmDropLineStatus() noexcept -> std::string;
void CharmDropLineSetTexts(const std::string& drop, const std::string& move) noexcept;   // once, from the UI thread
auto CharmDropLineHasTexts() noexcept -> bool;

// ---- module "Stat Tooltips" (stat_tooltips.cpp Character window, merc_tips.cpp Mercenary window, native_stats.cpp helper) --
auto NativeStatsInit(const D2RL::PluginContext* context) noexcept -> bool;   // byte-checked game calls (see the file head)
void NativeSkillInit(const D2RL::PluginContext* context) noexcept;
auto StatTipsInit(const D2RL::PluginContext* context) noexcept -> bool;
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
auto NativeMercUnitId(std::uint32_t& unitId) noexcept -> bool;
auto NativeMercUnitData(std::uint8_t* out, int size) noexcept -> bool;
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
auto BuffSkillSummary(std::int32_t skillId, std::int32_t castLevel, bool itemProc, std::vector<std::string>& lines) -> bool;
auto BuffAuraHeader(std::int32_t skillId, std::int32_t level, int category, int sourceKind, bool merc, const std::string& ownerName,
	std::vector<std::string>& lines) -> void;
auto BuffAuraStatLines(std::int32_t skillId, std::int32_t level, int category, bool own, std::vector<std::string>& lines) -> bool;
