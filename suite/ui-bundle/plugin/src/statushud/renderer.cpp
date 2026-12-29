// Status HUD - renderer: draws the tracker's entries (display_bus.hpp) into our own loader panel skorbis-ui-bundle/BuffHud.
// From Buff HUD 1.1.0 (MindH1ve, MIT, licenses/LICENSE-BuffHUD.txt); Skorbis look.
//
// Layout (D2RMM data mod, global/ui/layouts/skorbis-ui-bundle/BuffHudhd.json, tools/gen_buffhud_layout.py): panel > BuffGrid >
// BuffSlot00..31 (8 x 4; slot 00 next to the mana orb, filling leftwards, then upwards) > Icon, CountWhite / CountRed / CountBlue,
// BarGold / BarRed / BarGrey, BarBack, Stacks, LevelWhite .. LevelGold, Frame, Tooltip. Everything goes through the SDK WidgetService (setText,
// setImageSprite, setWidgetRect, visible / enabled) - no game call. Icons are single-frame sprites
// (tools/gen_buffhud_icons.py): <set>_<frame>, red_<set>_<frame> for debuffs, gold_<set>_<frame> for auras (Druid, Paladin).
// Auras first (no timer), then buffs, debuffs last (red icon + red countdown). Countdown white, red under 10 s, blue for an item
// proc (cast level != the player's own) and absorb pools. Stacks = orange number top right, skill level = bottom right, colour by setting.
// Nothing takes clicks: every widget is disabled. With [status_hud] tooltips = true (default off) the panel / grid / slot
// containers stay enabled (a disabled parent blocks the hover) and each shown slot's Tooltip area is enabled; the text
// comes from tooltips.cpp.

#include "status_hud.h"
#include "display_bus.hpp"
#include "services.hpp"
#include "skill_icons.hpp"
#include "tooltips.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace BuffPanel::Systems::BuffHud {
namespace {

using Internal::SkillIconDescriptor;

constexpr std::size_t SlotCount = Core::MaximumDisplayedBuffs;   // 32 (8 x 4)
constexpr std::uint32_t FramesPerSecond = 25;
constexpr std::uint32_t RedBelowSeconds = 10;
constexpr const char* PanelName = "skorbis-ui-bundle/BuffHud";
constexpr const char* Sect = "status_hud";

constexpr std::size_t AtlasCount = 10;
constexpr std::array<Core::BuffIconAtlas, AtlasCount> AtlasOrder {
	Core::BuffIconAtlas::Amazon, Core::BuffIconAtlas::Sorceress, Core::BuffIconAtlas::Necromancer, Core::BuffIconAtlas::Paladin,
	Core::BuffIconAtlas::Barbarian, Core::BuffIconAtlas::Druid, Core::BuffIconAtlas::Assassin, Core::BuffIconAtlas::Warlock,
	Core::BuffIconAtlas::State, Core::BuffIconAtlas::Global,
};
constexpr std::array<const char*, AtlasCount> IconSetNames { "am", "so", "ne", "pa", "ba", "dr", "as", "wa", "st", "gl" };
constexpr std::array<std::uint16_t, AtlasCount> IconSetFrames { 60, 60, 60, 60, 60, 60, 60, 60, 28, 40 };   // frames per sheet
constexpr std::array<bool, AtlasCount> GoldSet { false, false, false, true, false, true, false, false, false, false };
// [status_hud] shrine_icons: look of the shrine + potion icons (atlas State), one icon set each (tools/gen_shrine_icons.py)
struct ShrineLook { const char* key; const char* set; };
constexpr std::array<ShrineLook, 4> ShrineLooks { { { "gold", "st_gold" }, { "gold_colours", "st_goldcolour" }, { "silver", "st_silver" }, { "silver_colours", "st_silvercolour" } } };
constexpr int DefaultShrineLook = 0;
constexpr const char* IconFolder = "d2rloader\\skorbis-ui-bundle\\buffhud\\icons\\";
constexpr D2RL::Widgets::Rect IconBox { 9, 9, 78, 78 };   // slot-local
constexpr D2RL::Widgets::Rect LevelBox { 36, 54, 56, 36 }, LevelOverBar { 36, 40, 56, 36 };   // the timer bar starts at y 77
constexpr std::size_t HandlesPerSlot = 19;   // slot, Icon, Sweep, 3 counts, 3 bars, BarBack, Stacks, 6 levels, Tooltip, Frame
constexpr const char* SweepFolder = "d2rloader\\skorbis-ui-bundle\\buffhud\\sweep\\";
constexpr int SweepSteps = 60;   // tools/gen_buffhud_sweep.py STEPS
enum Anim : int { AnimOff = 0, AnimBars = 1, AnimSweep = 2, AnimSweepHand = 3 };   // [status_hud] timer_animation

enum Colour : int { White = 0, Red = 1, Blue = 2 };       // countdown text boxes
enum BarColour : int { Gold = 0, BarRed = 1, Grey = 2 };  // bar widgets
constexpr std::array<const char*, 3> CountNames { "CountWhite", "CountRed", "CountBlue" };
constexpr std::array<const char*, 3> BarNames { "BarGold", "BarRed", "BarGrey" };
// A text box has its colour from the layout, so there is one per colour: [status_hud] level_color, name of the box
struct LevelColour { const char* key; const char* widget; };
constexpr std::array<LevelColour, 6> LevelColours { { { "white", "LevelWhite" }, { "blue", "LevelBlue" }, { "icy_blue", "LevelIcyBlue" }, { "purple", "LevelPurple" }, { "light_purple", "LevelLightPurple" }, { "gold", "LevelGold" } } };
constexpr int DefaultLevelColour = 5;

const D2RL::PluginContext* Context {};
const D2RL::PanelService* Panels {};
const D2RL::WidgetService* Widgets {};
const D2RL::ThreadService* Threads {};
const D2RL::LifecycleService* Lifecycle {};
D2RL::Panels::RegistrationHandle RegisteredPanel { D2RL::Panels::InvalidHandle };
D2RL::Lifecycle::ListenerHandle DataTablesListener { D2RL::Lifecycle::InvalidHandle };
std::array<D2RL::Lifecycle::ListenerHandle, 3> GameplayListeners {};

std::atomic<std::uint64_t> CurrentSessionGeneration {};
std::atomic<bool> PollScheduled {};

struct Settings {
	bool enabled { true };
	int level { DefaultLevelColour };   // skill level on the icon: place in LevelColours, -1 = off
	int shrines { DefaultShrineLook };   // place in ShrineLooks
	int anim { AnimSweep };   // animation timer: off / bars / sweep / sweep + gold hand
	bool frame { false };
	bool showAuras { true };
	bool showDebuffs { true };
	bool tooltips { false };   // hover text per slot
};
Settings Config {};

struct SlotHandles {
	D2RL::Widgets::WidgetHandle slot { D2RL::Widgets::InvalidHandle };
	D2RL::Widgets::WidgetHandle icon { D2RL::Widgets::InvalidHandle };
	std::array<D2RL::Widgets::WidgetHandle, 3> counts {};
	std::array<D2RL::Widgets::WidgetHandle, 3> bars {};
	std::array<D2RL::Widgets::Rect, 3> barRects {};   // full-width rects from the layout
	D2RL::Widgets::WidgetHandle barBack { D2RL::Widgets::InvalidHandle };
	D2RL::Widgets::WidgetHandle frame { D2RL::Widgets::InvalidHandle };
	D2RL::Widgets::WidgetHandle tooltip { D2RL::Widgets::InvalidHandle };
	D2RL::Widgets::WidgetHandle stacks { D2RL::Widgets::InvalidHandle };
	D2RL::Widgets::WidgetHandle level { D2RL::Widgets::InvalidHandle };
	D2RL::Widgets::WidgetHandle sweep { D2RL::Widgets::InvalidHandle };
};

struct SlotState {
	bool visible {};
	std::uint64_t key {};
	Core::BuffIconAtlas atlas { Core::BuffIconAtlas::Global };
	std::uint16_t frame {};
	Core::BuffDisplayMode mode { Core::BuffDisplayMode::Timer };
	std::int32_t skill { Core::NoSourceSkillId };
	std::uint8_t category {};
	int shownColour { -1 };
	std::string shownText;
	int shownBar { -1 };
	std::int32_t shownBarWidth { -1 };
	std::string shownStacks;
	std::int32_t shownLevel {};   // 0 = hidden
	std::string shownSweep;   // sprite on the Sweep widget, "" = hidden
	std::string shownTip;     // hover text set on the Tooltip widget, "" = off
	std::uint32_t expire {};   // timer bar: full length of the current cast (game frames)
	std::uint32_t total {};
};

D2RL::Widgets::WidgetHandle HudPanel { D2RL::Widgets::InvalidHandle };
D2RL::Widgets::WidgetHandle GridWidget { D2RL::Widgets::InvalidHandle };
std::array<SlotHandles, SlotCount> Handles {};
std::array<SlotState, SlotCount> States {};
bool HandlesResolved {};
std::array<bool, SlotCount> ChildrenResolved {};   // a slot's children are looked up when a buff first lands in it
std::uint32_t ChildLookupFailures {};
std::uint32_t IconFailures {};
std::array<std::string, SlotCount> IconShown {};
std::uint32_t RebuildCount {};
std::uint64_t PollsSinceCheck {};
const char* LastResolveFailure {};
char LastResolveFailureSlot[24] {};
std::uint64_t PollCount {};

std::string_view Trim(std::string_view s) noexcept {
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
	return s;
}

void ReadSettings() noexcept {
	Config = {};
	Config.enabled     = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	const std::string anim = SkorbisCfg(Sect, "timer_animation", "sweep");
	Config.anim = anim == "off" ? AnimOff : anim == "bars" ? AnimBars : anim == "sweep_hand" ? AnimSweepHand : AnimSweep;
	Config.frame       = SkorbisCfgBool(Sect, "frame", false);
	Config.showAuras   = SkorbisCfgBool(Sect, "show_auras", true);
	Config.showDebuffs = SkorbisCfgBool(Sect, "show_debuffs", true);
	Config.tooltips    = SkorbisCfgBool(Sect, "tooltips", true);
	const std::string shrines = SkorbisCfg(Sect, "shrine_icons", ShrineLooks[DefaultShrineLook].key);
	for (std::size_t s = 0; s < ShrineLooks.size(); ++s) if (shrines == ShrineLooks[s].key) Config.shrines = static_cast<int>(s);
	const std::string level = SkorbisCfg(Sect, "level_color", LevelColours[DefaultLevelColour].key);
	if (level == "off") Config.level = -1;
	for (std::size_t c = 0; c < LevelColours.size(); ++c) if (level == LevelColours[c].key) Config.level = static_cast<int>(c);
}

const char* AnimName() noexcept {
	return Config.anim == AnimOff ? "off" : Config.anim == AnimBars ? "bars" : Config.anim == AnimSweepHand ? "sweep + hand" : "sweep";
}

// ---- widgets -------------------------------------------------------------------------------------------------------
bool SetVisible(D2RL::Widgets::WidgetHandle h, bool visible) noexcept {
	return h != D2RL::Widgets::InvalidHandle && Widgets->setWidgetVisible(Context, h, visible) == D2RL::Widgets::Result::Success;
}
bool SetEnabled(D2RL::Widgets::WidgetHandle h, bool enabled) noexcept {
	return h != D2RL::Widgets::InvalidHandle && Widgets->setWidgetEnabled(Context, h, enabled) == D2RL::Widgets::Result::Success;
}

void InvalidateWidgetHandles() noexcept {
	HudPanel = D2RL::Widgets::InvalidHandle;
	GridWidget = D2RL::Widgets::InvalidHandle;
	Handles = {};
	States = {};
	HandlesResolved = false;
	ChildrenResolved = {};
	IconShown = {};
}

bool Find(D2RL::Widgets::WidgetHandle parent, const char* name, D2RL::Widgets::WidgetHandle& out) noexcept {
	return Widgets->findWidget(Context, parent, name, &out) == D2RL::Widgets::Result::Success;
}

// Display only: nothing in the HUD may take clicks meant for the world. With tooltips on the plain container widgets (no art)
// stay enabled so the Tooltip child gets the hover; clicks still pass through to the world.
void IsolateSlot(SlotHandles& s) noexcept {
	SetEnabled(s.slot, Config.tooltips);
	SetEnabled(s.frame, false);
	SetEnabled(s.barBack, false);
	SetEnabled(s.icon, false);
	for (auto h : s.bars) SetEnabled(h, false);
	for (auto h : s.counts) SetEnabled(h, false);
	SetEnabled(s.stacks, false);
	SetEnabled(s.level, false);
	SetEnabled(s.sweep, false);
	SetEnabled(s.tooltip, false);
	SetVisible(s.tooltip, false);
}

void NoteResolveFailure(const char* step, std::size_t slot) noexcept {
	char slotText[24] {};
	if (slot != static_cast<std::size_t>(-1)) std::snprintf(slotText, sizeof(slotText), "BuffSlot%02zu", slot);
	if (LastResolveFailure == step && std::strcmp(LastResolveFailureSlot, slotText) == 0) return;   // each new reason once
	LastResolveFailure = step;
	std::memcpy(LastResolveFailureSlot, slotText, sizeof(slotText));
	if (Context != nullptr) D2RL::LogInfoF(Context, "Status HUD: widget lookup failed at %s%s%s.", step, slotText[0] ? " in " : "", slotText);
}

void HideSlotChildren(SlotHandles& s) noexcept {
	SetVisible(s.slot, false);
	SetVisible(s.frame, false);
	for (auto h : s.bars) SetVisible(h, false);
	for (auto h : s.counts) SetVisible(h, false);
	SetVisible(s.barBack, false);
	SetVisible(s.stacks, false);
	SetVisible(s.level, false);
	SetVisible(s.sweep, false);
	SetEnabled(s.tooltip, false);
	SetVisible(s.tooltip, false);
}

// every slot and child hidden after each (re)lookup, so a recreated panel never shows the layout's own icons
void HideAllWidgets() noexcept {
	for (auto& s : Handles) HideSlotChildren(s);
	States = {};
}

// With a controller the game's HUD is another one: its bar stands higher and would lie under the lowest row, so the grid moves up.
// Only between the two places we know: a grid somewhere else (another layout) stays there.
constexpr std::int32_t GridY = -677, GridYPad = GridY - 45, PadBeltX = 1591;   // BuffHudhd.json; the belt in controller/hudpanelhd.json

void PlaceGridForHud(const D2RL::Widgets::Rect& now) noexcept {
	if (now.y != GridY && now.y != GridYPad) return;
	D2RL::Widgets::WidgetHandle hud { D2RL::Widgets::InvalidHandle }, belt { D2RL::Widgets::InvalidHandle };
	D2RL::Widgets::Rect at {};
	if (Widgets->findPanel(Context, "HUDPanel", &hud) != D2RL::Widgets::Result::Success || !Find(hud, "Belt", belt)
		|| Widgets->getWidgetRect(Context, belt, &at) != D2RL::Widgets::Result::Success) return;
	D2RL::Widgets::Rect want = now;
	want.y = at.x == PadBeltX ? GridYPad : GridY;
	if (want.y != now.y) Widgets->setWidgetRect(Context, GridWidget, &want);
}

bool ResolveWidgetHandles() noexcept {
	if (HandlesResolved) return true;
	if (Context == nullptr || Widgets == nullptr) return false;
	if (Widgets->findPanel(Context, PanelName, &HudPanel) != D2RL::Widgets::Result::Success) {
		NoteResolveFailure("findPanel", static_cast<std::size_t>(-1));
		return false;
	}
	if (!Find(HudPanel, "BuffGrid", GridWidget)) {
		NoteResolveFailure("BuffGrid", static_cast<std::size_t>(-1));
		return false;
	}
	for (std::size_t i = 0; i < SlotCount; ++i) {
		char name[16] {};
		std::snprintf(name, sizeof(name), "BuffSlot%02zu", i);
		if (!Find(GridWidget, name, Handles[i].slot)) { NoteResolveFailure("slot", i); Handles = {}; return false; }
	}
	HandlesResolved = true;
	if (LastResolveFailure != nullptr && Context != nullptr) Context->LogInfo("Status HUD: widgets found again.");
	LastResolveFailure = nullptr;
	LastResolveFailureSlot[0] = 0;
	HideAllWidgets();
	for (auto& s : Handles) IsolateSlot(s);
	SetEnabled(GridWidget, Config.tooltips);
	SetEnabled(HudPanel, Config.tooltips);
	return true;
}

bool ResolveSlotChildren(std::size_t i) noexcept {
	if (i >= SlotCount) return false;
	if (ChildrenResolved[i]) return true;
	auto& s = Handles[i];
	const auto slotHandle = s.slot;
	if (slotHandle == D2RL::Widgets::InvalidHandle) return false;
	if (!Find(s.slot, "Icon", s.icon)) { NoteResolveFailure("Icon", i); s = SlotHandles { slotHandle }; return false; }
	for (int c = 0; c < 3; ++c) {
		if (!Find(s.slot, CountNames[c], s.counts[c])) { NoteResolveFailure(CountNames[c], i); s = SlotHandles { slotHandle }; return false; }
		if (!Find(s.slot, BarNames[c], s.bars[c])) { NoteResolveFailure(BarNames[c], i); s = SlotHandles { slotHandle }; return false; }
		if (Widgets->getWidgetRect(Context, s.bars[c], &s.barRects[c]) != D2RL::Widgets::Result::Success) {
			NoteResolveFailure("getWidgetRect", i);
			s = SlotHandles { slotHandle };
			return false;
		}
	}
	if (!Find(s.slot, "Stacks", s.stacks)) s.stacks = D2RL::Widgets::InvalidHandle;
	s.level = D2RL::Widgets::InvalidHandle;   // older data mod: no level
	for (std::size_t c = 0; c < LevelColours.size(); ++c) {   // all of them: the colour may have changed while one was shown
		D2RL::Widgets::WidgetHandle box { D2RL::Widgets::InvalidHandle };
		if (!Find(s.slot, LevelColours[c].widget, box)) continue;
		SetEnabled(box, false);
		SetVisible(box, false);
		if (static_cast<int>(c) != Config.level) continue;
		s.level = box;
		Widgets->setWidgetRect(Context, box, Config.anim == AnimBars ? &LevelOverBar : &LevelBox);
	}
	if (!Find(s.slot, "Sweep", s.sweep)) s.sweep = D2RL::Widgets::InvalidHandle;   // older data mod: no sweep
	// Frame is always looked up: the game draws a layout child until the plugin hides it
	if (!Find(s.slot, "Frame", s.frame) || !Find(s.slot, "BarBack", s.barBack) || !Find(s.slot, "Tooltip", s.tooltip)) {
		NoteResolveFailure("Frame/BarBack/Tooltip", i);
		s = SlotHandles { slotHandle };
		return false;
	}
	ChildrenResolved[i] = true;
	HideSlotChildren(s);
	IsolateSlot(s);
	States[i] = {};
	return true;
}

// true when the game rebuilt its UI since the lookup (Options > Apply, ...). Checked every 30 polls: the loader no longer finds
// the same panel / grid, or a slot we keep hidden is visible (the layout was recreated with the same handles).
bool HandlesAreStale() noexcept {
	if (!HandlesResolved) return false;
	if (++PollsSinceCheck < 30) return false;
	PollsSinceCheck = 0;
	D2RL::Widgets::WidgetHandle panel { D2RL::Widgets::InvalidHandle };
	if (Widgets->findPanel(Context, PanelName, &panel) != D2RL::Widgets::Result::Success || panel != HudPanel) return true;
	D2RL::Widgets::Rect rect {};
	if (Widgets->getWidgetRect(Context, GridWidget, &rect) != D2RL::Widgets::Result::Success) return true;
	PlaceGridForHud(rect);
	for (std::size_t i = 0; i < SlotCount; ++i) {
		if (States[i].visible || Handles[i].slot == D2RL::Widgets::InvalidHandle) continue;
		D2RL::Widgets::State st {};
		if (Widgets->getWidgetState(Context, Handles[i].slot, &st) == D2RL::Widgets::Result::Success && st.visible) return true;
	}
	return false;
}

std::size_t AtlasIndex(Core::BuffIconAtlas atlas) noexcept {
	for (std::size_t i = 0; i < AtlasOrder.size(); ++i) if (AtlasOrder[i] == atlas) return i;
	return AtlasOrder.size() - 1;
}

std::size_t HandleCount() noexcept {
	if (!HandlesResolved) return 0;
	std::size_t n = 2 + SlotCount;
	for (std::size_t i = 0; i < SlotCount; ++i) if (ChildrenResolved[i]) n += HandlesPerSlot - 1;
	return n;
}

// style: 0 the game's colours, 1 red (debuff), 2 gold (aura)
bool ApplyIcon(std::size_t slotIndex, const SkillIconDescriptor& icon, int style) noexcept {
	auto& h = Handles[slotIndex];
	const auto set = AtlasIndex(icon.atlas);
	std::uint16_t frame = static_cast<std::uint16_t>(icon.frame & ~1u);   // skilldesc IconCel is even (odd = pressed look)
	if (frame >= IconSetFrames[set]) { ++IconFailures; frame = 0; }
	char file[96] {};
	const char* prefix = style == 1 ? "red_" : (style == 2 && GoldSet[set]) ? "gold_" : "";
	std::snprintf(file, sizeof(file), "%s%s%s_%02u", IconFolder, prefix,
		AtlasOrder[set] == Core::BuffIconAtlas::State ? ShrineLooks[Config.shrines].set : IconSetNames[set], static_cast<unsigned>(frame));
	SetEnabled(h.icon, false);
	if (IconShown[slotIndex] != file) {
		if (Widgets->setImageSprite(Context, h.icon, file, &IconBox) != D2RL::Widgets::Result::Success) {
			++IconFailures;
			IconShown[slotIndex].clear();
			return false;
		}
		IconShown[slotIndex] = file;
	}
	SetVisible(h.icon, true);
	return true;
}

bool ResolveEntryIcon(const Core::BuffDisplayEntry& entry, SkillIconDescriptor& d) noexcept {
	d = {};
	if (entry.iconFrame != Core::AutoIconFrame) {
		d.frame = entry.iconFrame;
		d.atlas = entry.iconAtlas == Core::BuffIconAtlas::Auto ? Core::BuffIconAtlas::Global : entry.iconAtlas;
		return true;
	}
	if (entry.sourceSkillId != Core::NoSourceSkillId && Internal::TryResolveSkillIcon(entry.sourceSkillId, d)) return true;
	d = { .atlas = Core::BuffIconAtlas::Global, .frame = 0 };
	return false;
}

bool IsFrameInFuture(std::uint32_t expire, std::uint32_t now) noexcept {
	return static_cast<std::int32_t>(expire - now) > 0;
}

std::uint32_t RemainingSeconds(std::uint32_t expire, std::uint32_t now) noexcept {
	const auto delta = static_cast<std::uint32_t>(expire - now);
	return (delta + FramesPerSecond - 1) / FramesPerSecond;
}

std::string FormatSeconds(std::uint32_t seconds) {
	char out[24] {};
	// four characters fit under an icon, a fifth one lies on the mana orb. The tooltip has the exact time
	if (seconds >= 36000) std::snprintf(out, sizeof(out), "%uh", seconds / 3600);
	else if (seconds >= 3600) std::snprintf(out, sizeof(out), "%uh%02u", seconds / 3600, (seconds % 3600) / 60);
	else if (seconds >= 600) std::snprintf(out, sizeof(out), "%um", seconds / 60);
	else if (seconds >= 60) std::snprintf(out, sizeof(out), "%u:%02u", seconds / 60, seconds % 60);
	else std::snprintf(out, sizeof(out), "%u", seconds);
	return out;
}

// ---- rendering (UI thread) -----------------------------------------------------------------------------------------
void HideSlot(std::size_t i) noexcept {
	auto& st = States[i];
	if (!st.visible) return;
	SetEnabled(Handles[i].tooltip, false);
	SetVisible(Handles[i].tooltip, false);
	SetVisible(Handles[i].slot, false);
	st = {};
}

void ShowCount(std::size_t i, int colour, const std::string& text) noexcept {
	auto& st = States[i];
	auto& h = Handles[i];
	if (st.shownColour != colour) {
		for (int c = 0; c < 3; ++c) SetVisible(h.counts[c], c == colour);
		st.shownColour = colour;
		st.shownText = "\x01";   // force the first setText (an empty text kept the previous buff's countdown)
	}
	if (colour >= 0 && st.shownText != text) {
		Widgets->setText(Context, h.counts[colour], text.c_str());
		st.shownText = text;
	}
}

void ShowStacks(std::size_t i, const Core::BuffDisplayEntry& entry) noexcept {
	auto& st = States[i];
	auto& h = Handles[i];
	if (h.stacks == D2RL::Widgets::InvalidHandle) return;
	std::string text;
	if (entry.showStacks != 0 && entry.stacks > 0) text = std::to_string(entry.stacks);
	if (st.shownStacks == text) return;
	if (text.empty()) {
		SetVisible(h.stacks, false);
	} else {
		Widgets->setText(Context, h.stacks, text.c_str());
		if (st.shownStacks.empty()) SetVisible(h.stacks, true);
	}
	st.shownStacks = text;
}

// the level the effect was cast at; an aura of your own without one shows your level, as the tooltip. Not known = no number
void ShowLevel(std::size_t i, const Core::BuffDisplayEntry& entry) noexcept {
	auto& st = States[i];
	auto& h = Handles[i];
	if (h.level == D2RL::Widgets::InvalidHandle) return;
	std::int32_t level = 0;
	if (entry.sourceSkillId != Core::NoSourceSkillId) {
		level = entry.skillLevel;
		std::int32_t own = 0, hard = 0;
		if (level <= 0 && entry.sourceKind == 0 && entry.category == Core::BuffCategoryAura && NativePlayerSkillLevel(entry.sourceSkillId, own, hard)) level = own;
		level = (std::max)(level, 0);
	}
	if (st.shownLevel == level) return;
	if (level == 0) {
		SetVisible(h.level, false);
	} else {
		Widgets->setText(Context, h.level, std::to_string(level).c_str());
		if (st.shownLevel == 0) SetVisible(h.level, true);
	}
	st.shownLevel = level;
}

// permille = 0..1000 of the bar; colour -1 = no bar
void ShowBar(std::size_t i, int colour, std::int32_t permille) noexcept {
	auto& st = States[i];
	auto& h = Handles[i];
	if (Config.anim != AnimBars) colour = -1;
	if (colour < 0) {
		if (st.shownBar != -2) {
			for (auto b : h.bars) SetVisible(b, false);
			SetVisible(h.barBack, false);
			st.shownBar = -2;
		}
		return;
	}
	if (st.shownBar != colour) {
		for (int c = 0; c < 3; ++c) SetVisible(h.bars[c], false);
		SetVisible(h.barBack, true);
		st.shownBar = colour;
		st.shownBarWidth = -1;
	}
	const auto& full = h.barRects[colour];
	const std::int32_t width = std::clamp<std::int32_t>(full.width * std::clamp(permille, 0, 1000) / 1000, 0, full.width);
	if (width == st.shownBarWidth) return;
	st.shownBarWidth = width;
	if (width <= 0) {
		SetVisible(h.bars[colour], false);
		return;
	}
	D2RL::Widgets::Rect r = full;
	r.width = width;
	Widgets->setWidgetRect(Context, h.bars[colour], &r);
	SetVisible(h.bars[colour], true);
}

// Animation timer = Sweep: dark wedge over the part of the time that is gone (permille = time left 0..1000, -1 = no timer).
void ShowSweep(std::size_t i, std::int32_t permille) noexcept {
	auto& st = States[i];
	auto& h = Handles[i];
	if (h.sweep == D2RL::Widgets::InvalidHandle) return;
	int step = 0;
	if ((Config.anim == AnimSweep || Config.anim == AnimSweepHand) && permille >= 0) {
		step = static_cast<int>((1000 - std::clamp(permille, 0, 1000)) * SweepSteps + 500) / 1000;
	}
	if (step <= 0) {
		if (!st.shownSweep.empty()) { SetVisible(h.sweep, false); st.shownSweep.clear(); }
		return;
	}
	if (step > SweepSteps) step = SweepSteps;
	char file[96] {};
	const bool hand = Config.anim == AnimSweepHand && step < SweepSteps;
	std::snprintf(file, sizeof(file), "%s%s_%02d", SweepFolder, hand ? "sweephand" : "sweep", step);
	if (st.shownSweep == file) return;
	if (Widgets->setImageSprite(Context, h.sweep, file, &IconBox) != D2RL::Widgets::Result::Success) {
		++IconFailures;
		return;
	}
	SetEnabled(h.sweep, false);
	if (st.shownSweep.empty()) SetVisible(h.sweep, true);
	st.shownSweep = file;
}

// hover text of a shown slot; empty or tooltips off = the Tooltip area hidden + disabled
void ShowTip(std::size_t i, const std::string& tip) noexcept {
	auto& st = States[i];
	auto& h = Handles[i];
	if (!Config.tooltips || tip.empty()) {
		if (!st.shownTip.empty()) {
			SetEnabled(h.tooltip, false);
			SetVisible(h.tooltip, false);
			st.shownTip.clear();
		}
		return;
	}
	if (st.shownTip == tip) return;
	Widgets->setTooltipText(Context, h.tooltip, tip.c_str());
	if (st.shownTip.empty()) {
		SetVisible(h.tooltip, true);
		SetEnabled(h.tooltip, true);
	}
	st.shownTip = tip;
}

void RenderSlot(std::size_t i, const Core::BuffDisplayEntry& entry, std::uint32_t now, bool hasClock) noexcept {
	auto& st = States[i];
	auto& h = Handles[i];
	SkillIconDescriptor icon {};
	ResolveEntryIcon(entry, icon);
	const bool changed = !st.visible || st.key != entry.key || st.atlas != icon.atlas || st.frame != icon.frame
		|| st.mode != entry.displayMode || st.skill != entry.sourceSkillId || st.category != entry.category;
	if (changed) {
		SetVisible(h.slot, false);
		ApplyIcon(i, icon, entry.category == Core::BuffCategoryDebuff ? 1 : entry.category == Core::BuffCategoryAura ? 2 : 0);
		st = {};
		st.key = entry.key;
		st.atlas = icon.atlas;
		st.frame = icon.frame;
		st.mode = entry.displayMode;
		st.skill = entry.sourceSkillId;
		st.category = entry.category;
		st.visible = true;
		SetVisible(h.frame, Config.frame);
		SetVisible(h.stacks, false);
		SetVisible(h.level, false);
		SetVisible(h.sweep, false);
		SetEnabled(h.tooltip, false);
		SetVisible(h.tooltip, false);
		SetVisible(h.slot, true);
	}
	ShowStacks(i, entry);
	ShowLevel(i, entry);

	if (entry.displayMode == Core::BuffDisplayMode::Resource) {   // absorb pool: points left, blue
		char text[24] {};
		std::snprintf(text, sizeof(text), "%d", entry.currentValue);
		ShowCount(i, Blue, text);
		const std::int32_t permille = entry.maximumValue > 0
			? static_cast<std::int32_t>(static_cast<std::int64_t>(entry.currentValue) * 1000 / entry.maximumValue) : 0;
		ShowBar(i, Grey, permille);
		ShowSweep(i, permille);
		if (Config.tooltips) ShowTip(i, BuildTooltip(entry, now, hasClock, 0));
		return;
	}
	if (entry.expireGameFrame == 0 || !hasClock) {   // auras, charges: no countdown
		ShowCount(i, White, entry.expireGameFrame == 0 ? std::string {} : std::string("--"));
		ShowBar(i, -1, 0);
		ShowSweep(i, -1);
		if (Config.tooltips) ShowTip(i, BuildTooltip(entry, now, hasClock, 0));
		return;
	}
	// full length of this cast = the time left when this expiry was first seen; every new application restarts the bar
	if (st.expire != entry.expireGameFrame) {
		st.total = static_cast<std::uint32_t>(entry.expireGameFrame - now);
		st.expire = entry.expireGameFrame;
	}
	const auto leftFrames = IsFrameInFuture(entry.expireGameFrame, now) ? entry.expireGameFrame - now : 0u;
	const auto seconds = RemainingSeconds(entry.expireGameFrame, now);
	const bool red = seconds < RedBelowSeconds || entry.category == Core::BuffCategoryDebuff;
	const bool proc = entry.itemProc != 0;   // a chance-to-cast proc counts down in blue
	ShowCount(i, red ? Red : (proc ? Blue : White), FormatSeconds(seconds));
	const std::int32_t permille = st.total > 0 ? static_cast<std::int32_t>(static_cast<std::uint64_t>(leftFrames) * 1000 / st.total) : 1000;
	ShowBar(i, red ? BarRed : Gold, permille);
	ShowSweep(i, permille);
	if (Config.tooltips) ShowTip(i, BuildTooltip(entry, now, hasClock, st.total));
}

// "skstatus fill": all 32 slots with made-up timers for a minute, to look at the layout (nothing is added to the character).
std::atomic<std::uint64_t> FillUntilMs {0};

void FillForTest(Core::BuffDisplaySnapshot& snapshot) noexcept {
	static constexpr std::int32_t Skills[] = {149, 155, 138, 40, 50, 58, 60, 68, 75, 117, 125, 130, 235, 250, 258, 268};
	static constexpr std::uint32_t Seconds[] = {3, 9, 27, 59, 60, 119, 208, 599, 888, 1888, 3599, 3600};
	snapshot.count = SlotCount;
	for (std::size_t i = 0; i < SlotCount; ++i) {
		auto& e = snapshot.entries[i];
		e = {};
		e.key = 0xF111000000ULL + i;
		e.sequence = i + 1;
		e.sourceSkillId = Skills[i % std::size(Skills)];
		e.skillLevel = static_cast<std::int32_t>(i % 40 + 1);
		e.stacks = static_cast<std::uint16_t>(i % 9 + 1);
		e.showStacks = i % 3 == 0 ? 1 : 0;
		e.expireGameFrame = snapshot.currentGameFrame + Seconds[i % std::size(Seconds)] * 25U + 12U;
	}
}

void RenderSnapshot() noexcept {
	if (HandlesAreStale()) {
		++RebuildCount;
		if (Context != nullptr) D2RL::LogInfoF(Context, "Status HUD: the game rebuilt its UI (%u) - finding the widgets again.", RebuildCount);
		InvalidateWidgetHandles();
	}
	if (!ResolveWidgetHandles()) return;
	if (!Config.enabled) {   // off in Options > Extensions (or the bundle off): every slot hidden
		for (std::size_t i = 0; i < SlotCount; ++i) { SetVisible(Handles[i].slot, false); States[i] = {}; }
		return;
	}
	auto snapshot = Core::BuffDisplays().Snapshot();
	const bool hasClock = snapshot.hasGameFrame;
	const std::uint32_t now = hasClock ? snapshot.currentGameFrame : 0;
	if (hasClock) {
		std::array<std::uint64_t, Core::MaximumPublishedBuffs> expired {};
		std::size_t n {};
		for (std::size_t i = 0; i < snapshot.count; ++i) {
			const auto& e = snapshot.entries[i];
			if (e.expireGameFrame != 0 && !IsFrameInFuture(e.expireGameFrame, now)) expired[n++] = e.key;
		}
		if (n != 0) {
			for (std::size_t i = 0; i < n; ++i) (void)Core::BuffDisplays().Remove(expired[i]);
			snapshot = Core::BuffDisplays().Snapshot();
		}
	}
	if (hasClock && SkorbisNowMs() < FillUntilMs.load()) FillForTest(snapshot);
	std::array<Core::BuffDisplayEntry, Core::MaximumPublishedBuffs> ordered {};
	std::size_t count {};
	for (std::size_t i = 0; i < snapshot.count; ++i) {
		const auto& e = snapshot.entries[i];
		if (!Config.showAuras && e.category == Core::BuffCategoryAura) continue;
		if (!Config.showDebuffs && e.category == Core::BuffCategoryDebuff) continue;
		ordered[count++] = e;
	}
	std::sort(ordered.begin(), ordered.begin() + static_cast<std::ptrdiff_t>(count),
		[](const Core::BuffDisplayEntry& a, const Core::BuffDisplayEntry& b) noexcept {
			if (a.priority != b.priority) return a.priority > b.priority;
			return a.sequence < b.sequence;
		});
	const auto shown = std::min<std::size_t>(count, SlotCount);
	for (std::size_t i = 0; i < shown; ++i) {
		if (!ResolveSlotChildren(i)) {   // no handles left for this slot - keep it hidden
			if (ChildLookupFailures++ == 0 && Context != nullptr)
				D2RL::LogInfoF(Context, "Status HUD: no widget handles left for slot %zu - it stays hidden.", i);
			SetVisible(Handles[i].slot, false);
			States[i] = {};
			continue;
		}
		RenderSlot(i, ordered[i], now, hasClock);
	}
	for (std::size_t i = shown; i < SlotCount; ++i) HideSlot(i);
}

void QueuePoll() noexcept;

void __cdecl PollOnUiThread(const D2RL::PluginContext* context, void*) noexcept {
	PollScheduled.store(false, std::memory_order_release);
	++PollCount;
	if (context == nullptr || context != Context || CurrentSessionGeneration.load(std::memory_order_acquire) == 0) return;
	RenderSnapshot();
	QueuePoll();
}

void QueuePoll() noexcept {
	if (Context == nullptr || Threads == nullptr || CurrentSessionGeneration.load(std::memory_order_acquire) == 0) return;
	bool expected = false;
	if (!PollScheduled.compare_exchange_strong(expected, true, std::memory_order_acq_rel, std::memory_order_relaxed)) return;
	if (Threads->runOnUiThread(Context, &PollOnUiThread, nullptr) != D2RL::Threads::Result::Success) {
		PollScheduled.store(false, std::memory_order_release);
	}
}

void OpenPanel() noexcept {
	if (Context == nullptr || Panels == nullptr || RegisteredPanel == D2RL::Panels::InvalidHandle) return;
	if (Panels->openPanel(Context, RegisteredPanel) != D2RL::Panels::Result::Success) return;
	InvalidateWidgetHandles();
	if (ResolveWidgetHandles()) {
		for (std::size_t i = 0; i < SlotCount; ++i) SetVisible(Handles[i].slot, false);
	}
}

void ClosePanel() noexcept {
	if (Context != nullptr && Panels != nullptr && RegisteredPanel != D2RL::Panels::InvalidHandle) (void)Panels->closePanel(Context, RegisteredPanel);
	InvalidateWidgetHandles();
}

void __cdecl RebuildIconsOnGameThread(const D2RL::PluginContext*, void*) noexcept {
	const auto previous = Internal::SkillIconStatus();
	(void)Internal::RebuildSkillIconCache(previous.tableRevision == 0 ? 1 : previous.tableRevision);
}

void __cdecl OnDataTablesLoaded(const D2RL::PluginContext*, const D2RL::Lifecycle::DataTablesLoadedEvent* event, void*) noexcept {
	if (event == nullptr) return;
	const bool ready = Internal::RebuildSkillIconCache(event->revision);
	if (Context == nullptr) return;
	const auto s = Internal::SkillIconStatus();
	D2RL::LogInfoF(Context, "Status HUD: skill icon/name resolver %s (skills %u, skilldesc %u, names %s).",
		ready ? "ready" : "NOT qualified", s.skillCount, s.skillDescCount, s.namesReady ? "ready" : "not ready");
}

void __cdecl OnGameplayEvent(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	if (event == nullptr) return;
	switch (event->kind) {
	case D2RL::Lifecycle::GameplayEventKind::GameJoined:
		CurrentSessionGeneration.store(event->sessionGeneration, std::memory_order_release);
		Core::BuffDisplays().BeginSession(event->sessionGeneration);
		break;
	case D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady:
		if (CurrentSessionGeneration.load(std::memory_order_acquire) != event->sessionGeneration) {
			CurrentSessionGeneration.store(event->sessionGeneration, std::memory_order_release);
			Core::BuffDisplays().BeginSession(event->sessionGeneration);
		}
		ReadSettings();
		OpenPanel();
		QueuePoll();
		if (!Internal::SkillIconStatus().ready && Threads != nullptr) (void)Threads->runOnGameThread(Context, &RebuildIconsOnGameThread, nullptr);
		break;
	case D2RL::Lifecycle::GameplayEventKind::GameLeft:
		Core::BuffDisplays().EndSession(event->sessionGeneration);
		CurrentSessionGeneration.store(0, std::memory_order_release);
		PollScheduled.store(false, std::memory_order_release);
		ClosePanel();
		break;
	default:
		break;
	}
}

D2RL::ConsoleCommandResult __cdecl StatusCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	const std::string_view args = Trim(command->args != nullptr ? std::string_view(command->args, command->argsLength) : std::string_view {});
	if (args == "reload") {
		SkorbisCfgReload();
		ReadSettings();
		InvalidateWidgetHandles();
		(void)ResolveWidgetHandles();
		command->plugin->WriteConsoleMessage("skstatus: settings read again.");
	}
	if (args == "fill") {
		FillUntilMs.store(SkorbisNowMs() + 60000);
		command->plugin->WriteConsoleMessage("skstatus: all 32 slots filled for one minute (test picture only).");
		return D2RL::ConsoleCommandResult::Handled;
	}
	const auto snapshot = Core::BuffDisplays().Snapshot();
	const auto icons = Internal::SkillIconStatus();
	char line[512] {};
	std::snprintf(line, sizeof(line),
		"skstatus: %s, %zu entries, frame %u, panel %s, widgets %s, handles %zu (max %zu; slots with children %zu/32, failed %u), UI rebuilds %u, icons %s (sprite failures %u), animation timer %s, tooltips %s, polls %llu.",
		Config.enabled ? "on" : "off", snapshot.count, snapshot.currentGameFrame,
		RegisteredPanel != D2RL::Panels::InvalidHandle ? "registered" : "missing", HandlesResolved ? "found" : "NOT found",
		HandleCount(), static_cast<std::size_t>(2 + SlotCount * HandlesPerSlot),
		static_cast<std::size_t>(std::count(ChildrenResolved.begin(), ChildrenResolved.end(), true)), ChildLookupFailures, RebuildCount,
		icons.ready ? "ready" : "not ready", IconFailures, AnimName(), Config.tooltips ? "on" : "off", static_cast<unsigned long long>(PollCount));
	command->plugin->WriteConsoleMessage(line);
	command->plugin->LogInfo(line);
	const std::string tracker = "skstatus " + BuffTracker::TrackerStatus();
	command->plugin->WriteConsoleMessage(tracker.c_str());
	command->plugin->LogInfo(tracker.c_str());
	for (std::size_t i = 0; i < snapshot.count; ++i) {
		const auto& e = snapshot.entries[i];
		std::snprintf(line, sizeof(line), "  state %u skill %d level %d%s %s expire %u value %d/%d stacks %u cat %u src %u owner %u",
			e.stateId, e.sourceSkillId, e.skillLevel, e.itemProc != 0 ? " (proc)" : "", e.displayMode == Core::BuffDisplayMode::Resource ? "resource" : "timer",
			e.expireGameFrame, e.currentValue, e.maximumValue, e.showStacks != 0 ? e.stacks : 0u, e.category, e.sourceKind, e.ownerId);
		command->plugin->WriteConsoleMessage(line);
		command->plugin->LogInfo(line);
		if (args == "tips") {   // the hover text of every entry, to the log (also with tooltips off)
			std::string tip = BuildTooltip(e, snapshot.currentGameFrame, snapshot.hasGameFrame, 0);
			for (auto& c : tip) if (c == '\n') c = '|';
			command->plugin->LogInfo(("    tip: " + tip).c_str());
			std::array<std::int32_t, 32> ids {}, values {};
			const int n = NativeStateStatList(static_cast<std::int32_t>(e.stateId), ids.data(), values.data(), static_cast<int>(ids.size()));
			std::string stats = "    stats:";
			for (int k = 0; k < n; ++k) stats += " " + std::to_string(ids[k]) + "=" + std::to_string(values[k]);
			command->plugin->LogInfo(stats.c_str());
		}
	}
	for (std::size_t i = 0; i < SlotCount; ++i) {   // each shown slot's timer bar
		if (!States[i].visible || !ChildrenResolved[i]) continue;
		const auto& h = Handles[i];
		auto vis = [&](D2RL::Widgets::WidgetHandle w) -> int {
			D2RL::Widgets::State s {};
			return Widgets->getWidgetState(Context, w, &s) == D2RL::Widgets::Result::Success ? (s.visible ? 1 : 0) : -1;
		};
		D2RL::Widgets::Rect now[3] {};
		for (int c = 0; c < 3; ++c) (void)Widgets->getWidgetRect(Context, h.bars[c], &now[c]);
		std::snprintf(line, sizeof(line), "  slot %zu bar %d width %d | back %d | gold %d %dx%d (layout %d) | red %d %dx%d (layout %d) | grey %d %dx%d (layout %d)",
			i, States[i].shownBar, States[i].shownBarWidth, vis(h.barBack),
			vis(h.bars[0]), now[0].width, now[0].height, h.barRects[0].width,
			vis(h.bars[1]), now[1].width, now[1].height, h.barRects[1].width,
			vis(h.bars[2]), now[2].width, now[2].height, h.barRects[2].width);
		command->plugin->WriteConsoleMessage(line);
		command->plugin->LogInfo(line);
	}
	return D2RL::ConsoleCommandResult::Handled;
}

bool RegisterLifecycle() noexcept {
	const D2RL::Lifecycle::DataTablesLoadedListener tableListener {
		.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
		.flags = 0,
		.callback = &OnDataTablesLoaded,
		.userData = nullptr,
	};
	if (Lifecycle->registerDataTablesLoadedListener(Context, &tableListener, &DataTablesListener) != D2RL::Lifecycle::Result::Success) return false;
	constexpr std::array kinds {
		D2RL::Lifecycle::GameplayEventKind::GameJoined,
		D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady,
		D2RL::Lifecycle::GameplayEventKind::GameLeft,
	};
	for (std::size_t i = 0; i < kinds.size(); ++i) {
		const D2RL::Lifecycle::GameplayEventListener listener {
			.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
			.flags = 0,
			.kind = kinds[i],
			.reserved = 0,
			.callback = &OnGameplayEvent,
			.userData = nullptr,
		};
		if (Lifecycle->registerGameplayEventListener(Context, &listener, &GameplayListeners[i]) != D2RL::Lifecycle::Result::Success) return false;
	}
	return true;
}

}  // namespace

void ReloadSettings() noexcept {
	ReadSettings();
	InvalidateWidgetHandles();
}

bool Initialize(const D2RL::PluginContext* context) noexcept {
	Shutdown();
	if (context == nullptr) return false;
	Context = context;
	const auto& services = Core::Services();
	Panels = services.panels;
	Widgets = services.widgets;
	Threads = services.threads;
	Lifecycle = services.lifecycle;
	if (Panels == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceRequiredSize)
		|| Widgets == nullptr || !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceSetTooltipTextFieldEnd)
		|| !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceSetImageSpriteFieldEnd)
		|| Threads == nullptr || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRequiredSize)
		|| Lifecycle == nullptr || !D2RL::HasLifecycleServiceField(Lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		context->LogError("Status HUD: a needed D2RLoader service is missing (panels, widgets with setImageSprite, threads, lifecycle).");
		Shutdown();
		return false;
	}
	ReadSettings();
	const D2RL::Panels::PanelRegistration panel {
		.structSize = D2RL::Panels::PanelRegistrationSize,
		.flags = D2RL::Panels::PanelFlags::None,
		.localId = "BuffHud",
	};
	if (Panels->registerPanel(Context, &panel, &RegisteredPanel) != D2RL::Panels::Result::Success || !RegisterLifecycle()) {
		context->LogError("Status HUD: could not register the BuffHud panel or the lifecycle listeners.");
		Shutdown();
		return false;
	}
	if (!context->RegisterConsoleCommand("skstatus", &StatusCommand,
			"Skorbis Status HUD: state + entries; 'skstatus reload' reads [status_hud] again, 'skstatus tips' logs the hover texts, 'skstatus fill' fills all slots for a minute (test).")) {
		context->LogWarn("Status HUD: console command skstatus could not be registered.");
	}
	D2RL::LogInfoF(context, "Status HUD renderer on: 32 slots (8 x 4), at most %zu widget handles, animation timer %s, tooltips %s.",
		static_cast<std::size_t>(2 + SlotCount * HandlesPerSlot), AnimName(), Config.tooltips ? "on" : "off");
	return true;
}

void Shutdown() noexcept {
	Core::BuffDisplays().EndSession();
	Internal::ResetSkillIconCache();
	CurrentSessionGeneration.store(0, std::memory_order_release);
	PollScheduled.store(false, std::memory_order_release);
	InvalidateWidgetHandles();
	RegisteredPanel = D2RL::Panels::InvalidHandle;
	DataTablesListener = D2RL::Lifecycle::InvalidHandle;
	GameplayListeners = {};
	Panels = nullptr;
	Widgets = nullptr;
	Threads = nullptr;
	Lifecycle = nullptr;
	Context = nullptr;
}

}  // namespace BuffPanel::Systems::BuffHud
