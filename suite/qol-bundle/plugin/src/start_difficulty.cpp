// Skorbis QoL Bundle - Difficulty Buttons: keys and buttons for Normal, Nightmare and Hell at the character screen.
//
// Ours is only the choice. A press sends the message of the game's own Play button (MainMenuHD:Play), so every check of the game and D2RLoader's warning
// about other mods come as always. Only Normal open = the game starts by itself. Else the game opens its difficulty window, and we send what a button of that
// window sends (CharacterSelect:LoadCharacter:0, 1 or 2). In between a press is an "intent": it ends when the window does not come, another window opens or another
// character is chosen. An intent that ended never starts anything: the game's window stays, and the player picks by hand.
//
// Which difficulties are open stands in the record of the chosen character. The SDK does not know a character before it is in a game, so we call the one game
// function that gives the record (it only reads), after a byte check of the whole function and with the game's own list limits checked before. Nothing readable,
// or a value that can not be = "unknown" = all three grey; the game's Play button is never touched.
//
// The buttons are a panel of our own (D2RMM data mod), placed beside the game's Play button. It is open only at the character screen with mouse and keyboard.
// No data mod = no buttons, the keys work. Menus only: nothing here runs for a game, so host and guest do not matter.
#include "qol.h"
#include "game_call.h"
#include "settings_model.h"

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string_view>

namespace {

namespace Pan = D2RL::Panels;
namespace Wid = D2RL::Widgets;
namespace Ev  = D2RL::SharedEvents;
namespace Inp = D2RL::Input;

constexpr const char* Sect      = "start_difficulty";
constexpr const char* PanelId   = "StartDifficulty";
constexpr const char* PanelName = "skorbis-qol-bundle/StartDifficulty";
constexpr const char* Target    = "SkorbisQolStart";
constexpr const char* Buttons[] {"StartNormal", "StartNightmare", "StartHell"};
constexpr const char* Greys[]   {"GreyNormal", "GreyNightmare", "GreyHell"};   // the same button as a picture: the game does not draw a disabled button any other way
constexpr const char* Numbers[] {"0", "1", "2"};
constexpr const char* Names[]   {"Normal", "Nightmare", "Hell"};
constexpr int         Count     = 3;

constexpr std::uint32_t MenuLook = 100, GameLook = 500, IntentLook = 15;   // ms between two looks
constexpr std::int64_t  IntentTime = 2000, AfterWarning = 1000;            // ms an intent waits for the difficulty window
constexpr std::uint64_t StartHold = 3000;                                  // ms without our buttons after a start was sent
constexpr std::uint64_t Settle = 300;                                      // ms a window must be gone before the record is read: a deleted or renamed character
constexpr int           OpenTries = 5;                                     // for one visit of the character screen

// ---- the record of the chosen character, D2R 3.4.95032 ------------------------------------------------------------------------------------------------------
// 0x5FF3D0() -> record or null. It takes the choice and the list of the mode that runs: mode 1 (online) has its own pair, every other mode the offline pair.
constexpr std::uint64_t ChosenRva = 0x5FF3D0;
constexpr std::uint8_t ChosenBytes[] {
	0x4C, 0x8B, 0xDC, 0x53, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x8B, 0x05, 0xE9, 0xBE, 0x3C, 0x02, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x44, 0x24, 0x48, 0x8B, 0x15, 0x9B, 0x04, 0xCF, 0x02, 0x48, 0x8D, 0x05,
	0xD4, 0x04, 0xCF, 0x02, 0x83, 0xFA, 0x01, 0xC6, 0x44, 0x24, 0x40, 0x00, 0x48, 0x8D, 0x0D, 0x9D, 0x04, 0xCF, 0x02, 0x48, 0x0F, 0x45, 0xC8, 0x33, 0xDB, 0x38, 0x59, 0x08, 0x0F, 0x84, 0x9E, 0x00,
	0x00, 0x00, 0x83, 0xFA, 0x01, 0xC6, 0x44, 0x24, 0x40, 0x01, 0x8B, 0xC3, 0x88, 0x5C, 0x24, 0x40, 0x0F, 0x95, 0xC0, 0x89, 0x44, 0x24, 0x20, 0x48, 0x8B, 0x01, 0x49, 0x89, 0x43, 0xD0, 0x0F, 0x10,
	0x44, 0x24, 0x20, 0x48, 0x8B, 0x05, 0xDE, 0x05, 0xCF, 0x02, 0x66, 0x0F, 0x7E, 0xC2, 0x0F, 0x11, 0x44, 0x24, 0x30, 0x85, 0xD2, 0x66, 0x0F, 0x73, 0xD8, 0x08, 0x66, 0x48, 0x0F, 0x7E, 0xC1, 0x48,
	0x0F, 0x44, 0x05, 0x61, 0x04, 0xCF, 0x02, 0x48, 0x3B, 0xC1, 0x76, 0x54, 0x49, 0x89, 0x7B, 0x08, 0x48, 0x8D, 0x05, 0x49, 0x04, 0xCF, 0x02, 0x85, 0xD2, 0x49, 0x89, 0x4B, 0xC8, 0x48, 0x8D, 0x3D,
	0x9C, 0x05, 0xCF, 0x02, 0x48, 0x0F, 0x44, 0xF8, 0x48, 0x3B, 0x4F, 0x08, 0x72, 0x1A, 0x49, 0x8D, 0x43, 0xC8, 0x49, 0x89, 0x7B, 0xE0, 0x49, 0x8D, 0x4B, 0xD8, 0x49, 0x89, 0x43, 0xD8, 0xE8, 0x5D,
	0xE8, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01, 0xCC, 0x48, 0x8B, 0x0F, 0x48, 0x8B, 0x44, 0x24, 0x20, 0x48, 0x8B, 0x7C, 0x24, 0x60, 0x48, 0x8B, 0x14, 0xC1, 0x48, 0x85, 0xD2, 0x48, 0x0F, 0x45, 0xDA,
	0x48, 0x8B, 0xC3, 0x48, 0x8B, 0x4C, 0x24, 0x48, 0x48, 0x33, 0xCC, 0xE8, 0x90, 0x1C, 0xCD, 0x00, 0x48, 0x83, 0xC4, 0x50, 0x5B, 0xC3};
using ChosenFn = const std::uint8_t*(__fastcall*)();
// what that function reads itself (the addresses stand in the bytes above): the mode, the offline choice (index, then a byte "there is one") and list (pointers, then how many)
constexpr std::uint64_t ModeRva = 0x32EF888, ChoiceRva = 0x32EF8C8, ListRva = 0x32EFA10;
constexpr std::size_t   NameAt = 0x10, ProgressAt = 0x122, ClassicAt = 0x124, NameSize = 64;
constexpr std::uint16_t ProgressMask = 0x1F00, ProgressMost = 0x0F00;   // finished acts in the high byte: 5 for each difficulty, Classic 4

struct Raw { std::uint32_t mode = 0; bool read = false, chosen = false; char name[NameSize] {}; std::uint16_t progress = 0; std::uint8_t classic = 0; };
void ReadRaw(std::uintptr_t base, Raw& out) noexcept {   // UI thread; no C++ objects in here (__try)
	__try {
		out.mode = *reinterpret_cast<const std::uint32_t*>(base + ModeRva);
		if (out.mode == 1 || out.mode == 3) return;   // the game's two modes with an online check: not ours
		out.read = true;
		const auto index = *reinterpret_cast<const std::uint64_t*>(base + ChoiceRva);
		const auto count = *reinterpret_cast<const std::uint64_t*>(base + ListRva + 8);
		if (*reinterpret_cast<const std::uint8_t*>(base + ChoiceRva + 8) != 1 || index >= count || count > 100000 || *reinterpret_cast<const std::uintptr_t*>(base + ListRva) == 0) return;
		const std::uint8_t* const record = reinterpret_cast<ChosenFn>(base + ChosenRva)();
		if (record == nullptr) return;
		std::memcpy(out.name, record + NameAt, NameSize);
		std::memcpy(&out.progress, record + ProgressAt, sizeof(out.progress));
		out.classic = record[ClassicAt];
		out.chosen  = true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		out.read = out.chosen = false;
	}
}

struct Chosen {
	bool        offline = false, known = false;   // known = a name and a progress that can be
	std::string name;
	std::uint32_t mode = 0;
	std::uint16_t progress = 0;
	bool        classic = false;
	auto Open(int difficulty) const noexcept -> bool {   // the numbers of the game's own difficulty window
		const int done = progress & ProgressMask;
		return known && (difficulty == 0 || (difficulty == 1 ? done >= (classic ? 0x400 : 0x500) : done >= (classic ? 0x800 : 0xA00)));
	}
	auto Same(const Chosen& other) const noexcept -> bool { return known && other.known && name == other.name && classic == other.classic && progress == other.progress; }
};

// ---- what is on the screen ----------------------------------------------------------------------------------------------------------------------------------
// Window: the buttons go grey. Away: the character screen is not there, the buttons go. Load: the same, but an intent waits for its end.
// Every window whose name or type ends in "Modal" counts as Window without standing here. The console and other text boxes: UiTextEntryActive.
enum class Kind { Window, Away, Load };
struct Blocker { const char* name; Kind kind; };
constexpr Blocker Blockers[] {
	{"SettingsPanel", Kind::Window}, {"D2RLoaderSettingsPanel", Kind::Window}, {"D2RLoaderMultiplayerPanel", Kind::Window}, {"D2RLoaderTutorialPanel", Kind::Window},
	{"GameplayOptionsPanel", Kind::Window}, {"VideoOptionsPanel", Kind::Window}, {"SoundOptionsPanel", Kind::Window}, {"KeyBindingMenu", Kind::Window},
	{"GammaCalibrationPanel", Kind::Window}, {"HDRCalibrationPanel", Kind::Window}, {"ColorBlindCalibrationPanel", Kind::Window}, {"ScreenSpaceCalibrationPanel", Kind::Window},
	{"LootFilterOptionsPanel", Kind::Window}, {"LootFilterProfilePanel", Kind::Window}, {"LootFilterItemPanel", Kind::Window}, {"LootFilterRuleDetailsPanel", Kind::Window},
	{"OnlineGameOptionsPanel", Kind::Window}, {"OnlineGameSettingsPanel", Kind::Window}, {"TCPIPPanel", Kind::Window}, {"CreateGamePanel", Kind::Window}, {"JoinGamePanel", Kind::Window},
	{"LobbyBackgroundPanel", Kind::Window}, {"LadderPanel", Kind::Window}, {"ChroniclePanel", Kind::Window}, {"BugPanel", Kind::Window}, {"BlockingPanel", Kind::Load},
	{"CharacterCreatePanel", Kind::Away}, {"CinematicsModal", Kind::Away}, {"CreditsModal", Kind::Away}, {"TitleScreenPanel", Kind::Away}, {"LogoMenuPanel", Kind::Away},
	{"KoreaComplianceSplashPanel", Kind::Away}, {"EndScreenPanel", Kind::Away}, {"EndScreenPanelExpansion", Kind::Away}, {"FatalErrorPanel", Kind::Away},
	{"LoadScreenPanel", Kind::Load}, {"MainMenuLoadingPanel", Kind::Load}, {"GameQueuePanel", Kind::Load},
};
constexpr const char* MainName = "MainMenuPanel";
constexpr const char* ListName = "CharacterSelectPanel";
constexpr const char* AskName  = "CharacterDifficultyModal";
constexpr const char* WarnName = "D2RLoaderCharacterEnvironmentWarningModal";

struct Around {
	bool menus = false, pad = false, typing = false;                       // what the loader says
	bool read = false;                                                     // it could show us the panels
	bool main = false, list = false, ask = false, warn = false;            // the four windows above
	bool window = false, away = false, load = false;
	char name[Wid::MaxWidgetNameBytes] {};                                 // the last one in the way
	auto Screen() const noexcept -> bool { return menus && read && !pad && main && list && !away && !load; }
	auto Free() const noexcept -> bool { return Screen() && !typing && !window && !ask && !warn; }
};

const D2RL::PluginContext*      Ctx    = nullptr;
const D2RL::SharedEventService* Events = nullptr;
const D2RL::InputService*       Input  = nullptr;   // null = no keys
Pan::RegistrationHandle         Panel  = Pan::InvalidHandle;
Inp::ActionHandle               Keys[Count] {Inp::InvalidHandle, Inp::InvalidHandle, Inp::InvalidHandle};
std::string                     Why = "Not started";   // empty = everything is there. Written while the plugin loads, then only read

enum class Layout { Unknown, There, Missing, Refused };   // Missing: the loader finds no such panel. Refused: it did not open it for another reason
std::atomic<Layout>   Data {Layout::Unknown};
std::atomic<unsigned> OpenResult {0};
std::atomic<unsigned> VisitResult {0};    // of the last look at the panels, 0 = fine
std::atomic_bool      AtScreen {false};   // the last look saw the character screen with nothing in the way

// ---- UI thread ---------------------------------------------------------------------------------------------------------------------------------------------
bool          Looking = false, Stepping = false;   // the next look is on its way
bool          Sending = false;        // our own message is being handed out
bool          OwnPlay = false;        // our Play was sent and did not come by yet: the loader may hand it out later
bool          GaveUp = false;         // the panel did not open at this visit
Layout        Logged = Layout::Unknown;   // what the log knows about the panel
bool          Bound = false;          // the clicks are bound since the panel was opened
int           Tries = 0, Looks = 0;
unsigned      VisitLogged = 0;
std::uint64_t HoldUntil = 0;          // a game is starting: no panel, no record
std::uint64_t BusyAt = 0;             // when something was in the way the last time
Chosen        Last;                   // of the last look
char          LastWay[Wid::MaxWidgetNameBytes] {};   // the last window that was in the way, for the console: with the console open it is the only thing seen
bool          Measured = false;       // the place comes from the real Play button
struct { bool live = false, warned = false; int difficulty = 0, seen = 0; Chosen who; std::int64_t left = 0; std::uint64_t at = 0; } Intent;
std::string   LastPress = "none yet";

auto On() noexcept -> bool { return Why.empty() && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }
auto ButtonsOn() noexcept -> bool { return Panel != Pan::InvalidHandle && CfgBool(Sect, "buttons", false); }
auto KeysOn() noexcept -> bool { return Input != nullptr && CfgBool(Sect, "hotkeys", true); }
auto Wanted() noexcept -> bool { return On() && (ButtonsOn() || KeysOn()); }

void Note(const std::string& text) {   // what became of a press: log + "skqol difficulty"
	LastPress = text;
	Ctx->LogInfo(("Difficulty Buttons: " + text).c_str());
}

struct Widget {   // gives its handle back
	Wid::WidgetHandle h = Wid::InvalidHandle;
	Widget() = default;
	Widget(const Widget&) = delete;
	auto operator=(const Widget&) -> Widget& = delete;
	~Widget() { if (h != Wid::InvalidHandle) (void)Widgets->releaseHandle(Ctx, h); }
	auto FindPanel(const char* name) noexcept -> bool { return Widgets->findPanel(Ctx, name, &h) == Wid::Result::Success; }
	auto Find(const Widget& parent, const char* name) noexcept -> bool { return Widgets->findWidget(Ctx, parent.h, name, &h) == Wid::Result::Success; }
	auto Visible() const noexcept -> bool {
		Wid::State state {};
		return Widgets->getWidgetState(Ctx, h, &state) == Wid::Result::Success && state.visible;
	}
};

auto EndsIn(std::string_view text, std::string_view end) noexcept -> bool { return text.size() >= end.size() && text.substr(text.size() - end.size()) == end; }

auto __cdecl OnRoot(const D2RL::PluginContext*, const Wid::WidgetInfo* info, void* user) noexcept -> Wid::Visit {
	if (info == nullptr || info->widget == Wid::InvalidHandle) return Wid::Visit::Continue;
	auto&                  out = *static_cast<Around*>(user);
	const std::string_view name = info->name;
	const bool main = name == MainName, list = name == ListName, ask = name == AskName, warn = name == WarnName;
	const auto* const known = std::find_if(std::begin(Blockers), std::end(Blockers), [&](const Blocker& b) { return name == b.name; });
	const bool        modal = EndsIn(name, "Modal") || EndsIn(info->typeName, "Modal");
	if (!main && !list && !modal && known == std::end(Blockers)) return Wid::Visit::Continue;
	Wid::State state {};
	if (Widgets->getWidgetState(Ctx, info->widget, &state) != Wid::Result::Success || !state.visible) return Wid::Visit::Continue;
	if (main || list) {
		(main ? out.main : out.list) = true;
		return Wid::Visit::Continue;
	}
	if (!state.enabled) return Wid::Visit::Continue;   // open = visible and active; the game keeps some panels ready that are only one of the two
	if (ask) out.ask = true;
	else if (warn) out.warn = true;
	else {
		const Kind kind = known != std::end(Blockers) ? known->kind : Kind::Window;
		(kind == Kind::Window ? out.window : kind == Kind::Away ? out.away : out.load) = true;
	}
	std::snprintf(out.name, sizeof(out.name), "%s", info->name);
	return Wid::Visit::Continue;
}

auto LookAround() noexcept -> Around {
	Around       out;
	Pan::UiState state {};
	state.structSize = Pan::UiStateSize;
	if (Panels->getUiState(Ctx, &state) != Pan::Result::Success || state.mode != Pan::UiMode::Menus) return out;
	out.menus  = true;
	out.pad    = (state.flags & Pan::UiControllerInput) != 0;
	out.typing = (state.flags & Pan::UiTextEntryActive) != 0;
	std::uint32_t count = 0;
	const auto    result = static_cast<unsigned>(Widgets->forEachChildWidget(Ctx, Wid::InvalidHandle, OnRoot, &out, &count));
	out.read = result == static_cast<unsigned>(Wid::Result::Success);   // half a list could miss the window that is in the way: then nothing is shown or started
	VisitResult.store(result);
	if (!out.read && VisitLogged != result) {
		VisitLogged = result;
		D2RL::LogInfoF(Ctx, "Difficulty Buttons: the loader could not show the open panels (result %u), so there are no buttons and no hotkeys while that is so.", result);
	}
	if (out.name[0] != 0) std::memcpy(LastWay, out.name, sizeof(LastWay));
	return out;
}

// The two tabs Online / Offline. D2RLoader hides them (offline only): a hidden bar says nothing, then the mode in the record counts.
auto OnlineTab() noexcept -> bool {
	Widget        panel, tabs;
	std::uint32_t tab = 1;
	return panel.FindPanel(ListName) && tabs.Find(panel, "Tabs") && tabs.Visible() && Widgets->getTabSelection(Ctx, tabs.h, &tab) == Wid::Result::Success && tab != 1;
}

// Only while the character screen is there and no window lies over it, except the difficulty window itself: the list stands still then.
auto ReadChosen() -> Chosen {
	Chosen out;
	if (OnlineTab()) return out;
	Raw raw;
	ReadRaw(Ctx->exeBase, raw);
	out.mode    = raw.mode;
	out.offline = raw.read;
	if (!raw.chosen) return out;
	const std::size_t length = strnlen(raw.name, NameSize);
	if (length == 0 || length == NameSize || std::any_of(raw.name, raw.name + length, [](char c) { return static_cast<unsigned char>(c) < 0x20; })) return out;
	out.name.assign(raw.name, length);
	out.progress = raw.progress;
	out.classic  = raw.classic == 1;
	out.known    = raw.classic >= 1 && raw.classic <= 3 && (raw.progress & ProgressMask) <= ProgressMost;   // Classic, Lord of Destruction, Reign of the Warlock: the game's Play takes no other
	return out;
}

auto Send(const char* target, const char* command, const char* text) noexcept -> bool {
	Wid::UiAction action {};
	action.structSize = Wid::UiActionSize;
	action.target     = target;
	action.command    = command;
	action.text       = text;
	Sending = true;
	const bool sent = Widgets->dispatchUiAction(Ctx, &action) == Wid::Result::Success;
	Sending = false;
	return sent;
}

// ---- the panel with the buttons -----------------------------------------------------------------------------------------------------------------------------
auto PanelState() noexcept -> Pan::PresentationState {
	Pan::PanelInfo info {};
	info.structSize = Pan::PanelInfoSize;
	return Panels->getPanelInfo(Ctx, Panel, &info) == Pan::Result::Success ? info.presentationState : Pan::PresentationState::Closed;
}
void ClosePanel() noexcept {
	if (Panel == Pan::InvalidHandle) return;
	if (PanelState() != Pan::PresentationState::Closed) (void)Panels->closePanel(Ctx, Panel);
	Bound = false;
}
// inside a message of the game: only the flag, the next look closes the panel
void HidePanel() noexcept {
	Widget root;
	if (Panel != Pan::InvalidHandle && root.FindPanel(PanelName)) (void)Widgets->setWidgetVisible(Ctx, root.h, false);
}
auto OpenPanel() noexcept -> bool {
	if (PanelState() == Pan::PresentationState::Open) return true;
	if (GaveUp) return false;
	Bound = false;
	const Pan::Result result = Panels->openPanel(Ctx, Panel);
	OpenResult.store(static_cast<unsigned>(result));
	if (result == Pan::Result::Success) {
		Widget root;
		if (root.FindPanel(PanelName)) (void)Widgets->setWidgetVisible(Ctx, root.h, true);
		Data.store(Layout::There);
		Logged = Layout::There;
		Tries  = 0;
		return true;
	}
	if (++Tries < OpenTries) return false;
	GaveUp = true;   // until the next visit
	const Layout now = result == Pan::Result::NotFound ? Layout::Missing : Layout::Refused;
	Data.store(now);
	if (Logged != now) {   // one line for each new state, not for each visit
		Logged = now;
		try {
			Ctx->LogInfo(StartDifficultyStatus().c_str());
		} catch (...) {
		}
	}
	return false;
}

constexpr int ButtonW = 366, ButtonH = 93, Between = 8, Off = 12;   // the size of FrontEnd_ButtonSmall
// The places, measured from the real Play button. Before that (or when it can not be read) the ones of D2RLoader's menu: Play -710..-101, 1865..2010.
void Places(const Widget& root, Wid::Rect (&out)[Count]) noexcept {
	float  x = -710, y = 1865, w = 609, h = 145, gear = -361;
	Widget menu, play, cog;
	Wid::ScreenRect at {}, zero {}, wheel {};
	Wid::LayoutRect box {};
	box.structSize = Wid::LayoutRectSize;
	Measured = false;
	if (menu.FindPanel(MainName) && play.Find(menu, "QuickPlayButton") && Widgets->getWidgetScreenRect(Ctx, play.h, &at) == Wid::Result::Success
		&& Widgets->getWidgetScreenRect(Ctx, root.h, &zero) == Wid::Result::Success) {
		const float scale = Widgets->getWidgetLayoutRect(Ctx, play.h, &box) == Wid::Result::Success && box.scale > 0.05F ? box.scale : at.width / w;
		if (scale > 0.05F && at.width / scale > 300 && at.width / scale < 1200 && at.height / scale > 60 && at.height / scale < 400) {
			x = (at.x - zero.x) / scale;
			y = (at.y - zero.y) / scale;
			w = at.width / scale;
			h = at.height / scale;
			gear = x + 349;
			if (cog.Find(menu, "D2RLoaderSettingsButton") && cog.Visible() && Widgets->getWidgetScreenRect(Ctx, cog.h, &wheel) == Wid::Result::Success && wheel.width > 0)
				gear = (wheel.x + wheel.width - zero.x) / scale;
			Measured = true;
		}
	}
	const auto whole = [](float v) { return static_cast<std::int32_t>(std::lround(v)); };
	const bool row   = CfgText(Sect, "place", "above_play") == "bottom_row";
	for (int i = 0; i < Count; ++i) {
		out[i] = row ? Wid::Rect {whole(gear) + Off + i * (ButtonW + Between), whole(y + h) + 40, ButtonW, ButtonH}
			: Wid::Rect {whole(x + (w - ButtonW) / 2), whole(y) - Off - ButtonH - (Count - 1 - i) * (ButtonH + Between), ButtonW, ButtonH};
	}
}

void Put(const Widget& widget, const Wid::Rect& want, bool shown) noexcept {
	Wid::Rect  is {};
	Wid::State state {};
	if (Widgets->getWidgetRect(Ctx, widget.h, &is) != Wid::Result::Success || is.x != want.x || is.y != want.y) (void)Widgets->setWidgetRect(Ctx, widget.h, &want);
	const bool known = Widgets->getWidgetState(Ctx, widget.h, &state) == Wid::Result::Success;
	if (!known || state.visible != shown) (void)Widgets->setWidgetVisible(Ctx, widget.h, shown);
	if (!known || state.enabled != shown) (void)Widgets->setWidgetEnabled(Ctx, widget.h, shown);
}

void ShowButtons(bool grey) noexcept {
	if (!OpenPanel()) return;
	Widget root, button[Count], dim[Count];
	if (!root.FindPanel(PanelName)) return;
	Wid::Rect want[Count] {};
	Places(root, want);
	const bool bind = !Bound || ++Looks % 10 == 0;   // a change of the window size may build the widgets anew
	bool       all = true;
	for (int i = 0; i < Count; ++i) {
		if (!button[i].Find(root, Buttons[i]) || !dim[i].Find(root, Greys[i])) {
			all = false;
			continue;
		}
		// Two widgets in one place, one of them shown: setWidgetEnabled alone changes nothing one can see. The grey one is a picture with a text: no click, no glow, no sound.
		// Asked for at every look, because the game shows every widget again when it opens or builds a panel.
		const bool on = !grey && Last.Open(i);
		Put(button[i], want[i], on);
		Put(dim[i], want[i], !on);
		// the layout parser drops click targets it does not know, so the clicks are bound here
		if (bind) (void)Widgets->setWidgetEventMessage(Ctx, button[i].h, Wid::EventKind::Click, Target, Numbers[i]);
	}
	Bound = all;
}

// ---- a press ------------------------------------------------------------------------------------------------------------------------------------------------
void Hold(std::uint64_t ms = StartHold) noexcept {
	HoldUntil = NowMs() + ms;
	AtScreen.store(false);
}
void EndIntent(const std::string& why) {
	if (!Intent.live) return;
	Intent.live = false;
	BusyAt      = NowMs();
	Note(std::string(Names[Intent.difficulty]) + ": not started, " + why + ".");
}

void __cdecl Step(const D2RL::PluginContext*, void*) noexcept;
void QueueStep() {
	if (!Stepping) Stepping = Threads->runOnUiThreadAfter(Ctx, IntentLook, Step, nullptr) == D2RL::Threads::Result::Success;
	if (!Stepping) EndIntent("the loader does not take the next look");
}

// UI thread, about every 15 ms while an intent lives: is the difficulty window there?
void DoStep() {
	if (!Wanted()) return EndIntent("switched off");
	const std::uint64_t now  = NowMs();
	const std::int64_t  gone = static_cast<std::int64_t>(now - Intent.at);
	Intent.at = now;
	const Around a = LookAround();
	if (!a.menus || !a.read || a.pad) return EndIntent("the character screen is gone");
	if (a.typing) return EndIntent("a text box has the keys");
	if (a.window || a.away) return EndIntent(std::string("another window is open: ") + a.name);
	if (a.warn) {   // the player reads; the answer is his, we never give it
		Intent.warned = true;
		Intent.seen   = 0;
		Intent.left   = AfterWarning;
		return QueueStep();
	}
	Intent.left -= gone;
	if (a.ask && a.Screen()) {
		if (++Intent.seen < 2) return QueueStep();   // seen twice = the window has had an update of its own and is really open, as for a click in it
		const Chosen who = ReadChosen();
		if (!who.Same(Intent.who)) return EndIntent("another character is chosen");
		if (!who.Open(Intent.difficulty)) return EndIntent("this difficulty is not open");
		Intent.live = false;
		Hold();
		ClosePanel();
		// The same message as a click in that window: the game closes it the same way. Handed out later it looks like a pick by hand: that only holds again what is held here.
		const bool sent = Send("CharacterSelect", "LoadCharacter", Numbers[Intent.difficulty]);
		return Note(std::string(Names[Intent.difficulty]) + " with " + who.name + (sent ? ": sent." : ": the loader did not take the message."));
	}
	Intent.seen = 0;
	if (Intent.left <= 0) return EndIntent("the game's difficulty window did not come");
	QueueStep();
}
void __cdecl Step(const D2RL::PluginContext*, void*) noexcept {
	Stepping = false;
	if (!Intent.live) return;
	try {
		DoStep();
	} catch (...) {
		Intent.live = false;
	}
}

void Press(int difficulty) {
	if (Intent.live || !Wanted() || NowMs() < HoldUntil) return;   // one at a time
	const Around a = LookAround();
	if (!a.Free() || NowMs() - BusyAt < Settle) return;
	const Chosen who = ReadChosen();
	if (!who.Open(difficulty)) return;   // grey
	Last = who;
	if (!who.Open(1)) {   // only Normal: the game asks nothing and starts
		Hold();
		ClosePanel();
		const bool sent = Send("MainMenuHD", "Play", nullptr);
		return Note("Normal with " + who.name + (sent ? ": sent, it is the only one open." : ": the loader did not take the message."));
	}
	Intent = {};
	Intent.live       = true;
	Intent.difficulty = difficulty;
	Intent.who        = who;
	Intent.left       = IntentTime;
	Intent.at         = NowMs();
	if (ButtonsOn() && PanelState() == Pan::PresentationState::Open) ShowButtons(true);
	OwnPlay = true;
	if (!Send("MainMenuHD", "Play", nullptr)) return EndIntent("the loader did not take the message");
	if (Intent.live) QueueStep();
}
void __cdecl PressOnUi(const D2RL::PluginContext*, void* user) noexcept {
	try {
		Press(static_cast<int>(reinterpret_cast<std::intptr_t>(user)));
	} catch (...) {
		Intent.live = false;
	}
}
// not inside the message or the key itself: our answer to it is another message
auto QueuePress(int difficulty) noexcept -> bool {
	return Threads->runOnUiThread(Ctx, PressOnUi, reinterpret_cast<void*>(static_cast<std::intptr_t>(difficulty))) == D2RL::Threads::Result::Success;
}

auto __cdecl OnAction(const D2RL::PluginContext*, const Inp::ActionEvent* event, void*) noexcept -> Inp::ActionResult {
	if (event == nullptr || event->kind != Inp::ActionEventKind::Pressed || !AtScreen.load() || !On() || !KeysOn()) return Inp::ActionResult::Ignored;   // not ours: the key goes on
	for (int i = 0; i < Count; ++i) {
		if (Keys[i] != Inp::InvalidHandle && event->action == Keys[i]) return QueuePress(i) ? Inp::ActionResult::Handled : Inp::ActionResult::Ignored;
	}
	return Inp::ActionResult::Ignored;
}

// Our clicks, and what the player does in the game's own menu. UI thread, before the game sees the message.
auto __cdecl OnUiMessage(const D2RL::PluginContext*, const Ev::UiMessageEvent* event, void*) noexcept -> Ev::UiMessageAction {
	using A = Ev::UiMessageAction;
	if (event == nullptr || event->structSize < Ev::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr) return A::Continue;
	const std::string_view target = event->target, command = event->command;
	if (target == Target) {
		for (int i = 0; i < Count; ++i) if (command == Numbers[i] && On() && ButtonsOn()) (void)QueuePress(i);
		return A::Consume;
	}
	const bool play = target == "MainMenuHD" && command == "Play";
	if (play && (Sending || (OwnPlay && Intent.live))) {   // the first Play after ours is ours, also when the loader hands it out later
		OwnPlay = false;
		return A::Continue;
	}
	if (Sending) return A::Continue;
	try {
		if (target == "CharacterSelect" && command == "LoadCharacter") {   // picked by hand: the game starts
			EndIntent("you picked in the game's window");
			Hold();
			HidePanel();
		} else if (play) {
			if (Intent.live && !Intent.warned) EndIntent("Play was pressed");   // after its warning D2RLoader sends Play itself
			if (AtScreen.load() && !Last.Open(1)) {   // only Normal: this starts the game. Not read yet: it may, so only for a moment, the game's window can come as well
				Hold(Last.known ? StartHold : Settle);
				HidePanel();
			}
		} else if (target == "ModalMessage" && command == "Dismiss" && Intent.live && Intent.warned) EndIntent("you said no to D2RLoader's warning");
	} catch (...) {
		Intent.live = false;
	}
	return A::Continue;
}

// ---- the slow look ------------------------------------------------------------------------------------------------------------------------------------------
auto DoLook() -> std::uint32_t {   // -> ms until the next one
	const std::uint64_t now = NowMs();
	const Around        a   = LookAround();
	const bool          screen = a.Screen() && now >= HoldUntil;
	if (!screen) {
		AtScreen.store(false);
		ClosePanel();
		if (!a.menus) EndIntent("the character screen is gone");
		BusyAt = now;
		Last   = {};
		Tries  = 0;   // the next visit may try to open the panel again
		GaveUp = false;
		return a.menus ? MenuLook : GameLook;
	}
	if (a.window || a.ask || a.warn) BusyAt = now;
	const bool calm = now - BusyAt >= Settle && !Intent.live;
	if (calm) Last = ReadChosen();
	AtScreen.store(a.Free());
	if (!ButtonsOn() || (calm && !Last.offline)) ClosePanel();
	else ShowButtons(!a.Free() || !calm);
	return MenuLook;
}
void __cdecl Look(const D2RL::PluginContext*, void*) noexcept {
	Looking = false;
	if (!Wanted()) {   // the end of the chain; switched on again it starts anew
		AtScreen.store(false);
		Intent.live = false;
		if (Why.empty()) ClosePanel();
		return;
	}
	std::uint32_t next = MenuLook;
	try {
		next = DoLook();
	} catch (...) {
	}
	Looking = Threads->runOnUiThreadAfter(Ctx, next, Look, nullptr) == D2RL::Threads::Result::Success;
}
void StartLooking() noexcept {
	if (Wanted() && !Looking) Looking = Threads->runOnUiThreadAfter(Ctx, MenuLook, Look, nullptr) == D2RL::Threads::Result::Success;
}

// ---- "skqol difficulty" -------------------------------------------------------------------------------------------------------------------------------------
void Say(const std::string& line) {
	Ctx->WriteConsoleMessage(line.c_str());
	Ctx->LogInfo(line.c_str());
}
auto __cdecl OnTell(const D2RL::PluginContext*, const Wid::WidgetInfo* info, void* user) noexcept -> Wid::Visit {
	if (info == nullptr) return Wid::Visit::Continue;
	try {
		Wid::State state {};
		const bool read = info->widget != Wid::InvalidHandle && Widgets->getWidgetState(Ctx, info->widget, &state) == Wid::Result::Success;
		auto&      out  = static_cast<std::string*>(user)[read && state.visible && state.enabled ? 0 : 1];
		out += std::string(out.empty() ? "" : ", ") + (info->name[0] != 0 ? info->name : "(no name)") + " (" + info->typeName + (!read ? ", not readable" : state.visible == state.enabled ? "" : state.visible ? ", visible only" : ", active only") + ")";
	} catch (...) {
	}
	return Wid::Visit::Continue;
}
void __cdecl TellOnUi(const D2RL::PluginContext*, void*) noexcept {
	try {
		Say(StartDifficultyStatus());
		if (!Why.empty()) return;
		const Around a = LookAround();
		Say("  Screen: " + std::string(!a.menus ? "not in the menus" : !a.read ? "the open panels can not be read (result " + std::to_string(VisitResult.load()) + ")" : a.Screen() ? "character screen" : "not the character screen") + (a.pad ? ", controller" : "") + ", main menu " + (a.main ? "yes" : "no")
			+ ", character list " + (a.list ? "yes" : "no") + ", in the way now: " + (a.name[0] != 0 ? a.name : a.typing ? "a text box or the console" : "nothing")
			+ ", last window in the way: " + (LastWay[0] != 0 ? LastWay : "none"));
		if (a.Screen() && !a.window && !a.warn) {
			const Chosen who = ReadChosen();
			char         word[64];
			std::snprintf(word, sizeof(word), "mode %u, progress 0x%04X", static_cast<unsigned>(who.mode), static_cast<unsigned>(who.progress));
			Say("  Chosen: " + (who.known ? who.name + (who.classic ? " (Classic)" : "") : std::string(who.offline ? "unknown" : "not offline")) + ", " + word + ", open:" + (who.Open(0) ? " Normal" : " none")
				+ (who.Open(1) ? " Nightmare" : "") + (who.Open(2) ? " Hell" : ""));
		}
		Say(std::string("  Panel: ") + (Panel == Pan::InvalidHandle ? "not registered" : PanelState() == Pan::PresentationState::Open ? "open" : "closed") + ", last open result " + std::to_string(OpenResult.load())
			+ ", place " + (Measured ? "measured from Play" : "from the numbers in the plugin"));
		Say("  Last press: " + LastPress);
		std::string   lists[2];
		std::uint32_t count = 0;
		(void)Widgets->forEachChildWidget(Ctx, Wid::InvalidHandle, OnTell, lists, &count);
		Say("  Open panels: " + lists[0]);
		Ctx->LogInfo(("  Other panels: " + lists[1]).c_str());   // long: only in the log
		Say("  " + std::to_string(count) + " panels, the closed ones stand in the log.");
	} catch (...) {
	}
}

// ---- settings and start -------------------------------------------------------------------------------------------------------------------------------------
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		B("Buttons", Sect, "buttons", "false"),
		E("Place of the buttons", Sect, "place", "above_play", {{"above_play", "Above Play"}, {"bottom_row", "Bottom row"}}),
		B("Hotkeys", Sect, "hotkeys", "true"),
		X("Ctrl+1 Normal, Ctrl+2 Nightmare, Ctrl+3 Hell. Other keys:"),
		X("Options > Controls > Skorbis."),
		X("Starts the chosen character without the question which one."),
		X("Grey = this character has not opened that difficulty yet."),
		X("The keys count only at the character screen. With a"),
		X("controller there are no buttons."),
	};
}
auto NoteOf() -> const char* { return Why.empty() ? nullptr : Why.c_str(); }

auto WhyNot(const D2RL::PluginContext* context) -> std::string {
	using Q = D2RL::ServiceQueryResult;
	if (!D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRunOnUiThreadAfterFieldEnd) || Panels == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd)
		|| Widgets == nullptr || !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceGetTabSelectionFieldEnd)
		|| context->QueryService(&Events) != Q::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)) return "Needs D2RLoader 1.4.2 or newer";
	if (!SkCall::May(context, ChosenRva, ChosenBytes)) return SkCall::Reason(context, ChosenRva, ChosenBytes, sizeof(ChosenBytes));
	Ev::UiMessageListener clicks {};
	clicks.structSize = Ev::UiMessageListenerSize;
	clicks.callback   = OnUiMessage;
	Ev::ListenerHandle handle = Ev::InvalidHandle;
	if (Events->registerUiMessageListener(context, &clicks, &handle) != Ev::Result::Success) return "The loader did not take its listener";
	return {};
}

void AddKeys(const D2RL::PluginContext* context) {
	if (context->QueryService(&Input) != D2RL::ServiceQueryResult::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceRequiredSize)) Input = nullptr;
	if (Input == nullptr) return context->LogInfo("Difficulty Buttons: no hotkeys (this D2RLoader has no input service).");
	constexpr const char* Ids[] {"start_normal", "start_nightmare", "start_hell"};
	constexpr const char* Shown[] {"Character screen: Normal", "Character screen: Nightmare", "Character screen: Hell"};
	constexpr Inp::Key    Default[] {Inp::Key::Number1, Inp::Key::Number2, Inp::Key::Number3};
	for (int i = 0; i < Count; ++i) {
		Inp::ActionRegistration action {};
		action.structSize       = Inp::ActionRegistrationSize;
		action.logicalId        = Ids[i];
		action.displayName      = Shown[i];
		action.category         = "Skorbis";
		action.defaultPrimary   = {Default[i], Inp::Modifier::Control};
		action.defaultSecondary = {Inp::Key::None, Inp::Modifier::None};
		action.callback         = OnAction;
		action.context          = Inp::ActionContext::Always;   // the menus are not the world
		if (Input->registerAction(context, &action, &Keys[i]) == Inp::Result::Success) continue;
		Keys[i] = Inp::InvalidHandle;
		context->LogInfo((std::string("Difficulty Buttons: the hotkey \"") + Shown[i] + "\" could not be registered.").c_str());
	}
}

}  // namespace

void StartDifficultySettings() noexcept {
	SkModel::RegisterSection({
		.name = "Difficulty Buttons",
		.desc = "At the character screen: one click or key",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = NoteOf,
	});
}

auto StartDifficultyInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	try {
		Why = WhyNot(context);
		if (!Why.empty()) return false;
		Pan::PanelRegistration own {};
		own.structSize = Pan::PanelRegistrationSize;
		own.flags      = Pan::PanelFlags::None;
		own.localId    = PanelId;
		if (Panels->registerPanel(context, &own, &Panel) != Pan::Result::Success) {
			Panel = Pan::InvalidHandle;
			context->LogInfo("Difficulty Buttons: the loader did not take the panel, there are only the hotkeys.");
		}
		AddKeys(context);
	} catch (...) {
		return false;
	}
	StartLooking();
	return true;
}

void StartDifficultyRefresh() noexcept { StartLooking(); }   // UI thread; a look that runs sees every change itself

void StartDifficultyUnload() noexcept {
	AtScreen.store(false);
	Intent.live = false;
	try {
		if (Why.empty()) ClosePanel();
		Why = "Not started";   // the loader throws away what is still queued
	} catch (...) {
	}
}

auto StartDifficultyTell() noexcept -> bool { return Ctx != nullptr && Threads != nullptr && Threads->runOnUiThread(Ctx, TellOnUi, nullptr) == D2RL::Threads::Result::Success; }

auto StartDifficultyStatus() -> std::string {
	const std::string head = "Difficulty Buttons: ";
	if (!Why.empty()) return head + "off - " + Why;
	if (!On()) return head + "off - switched off in the settings";
	std::string buttons = "no buttons (switched off)";
	if (Panel == Pan::InvalidHandle) buttons = "no buttons (the loader did not take the panel)";
	else if (ButtonsOn()) {
		const Layout data = Data.load();
		buttons = data == Layout::Missing ? "no buttons (its D2RMM data mod \"Skorbis QoL Bundle\" is missing or older)"
			: data == Layout::Refused ? "no buttons (the loader did not open the panel, result " + std::to_string(OpenResult.load()) + ")"
			: std::string("buttons ") + (CfgText(Sect, "place", "above_play") == "bottom_row" ? "in the bottom row" : "above Play");
	}
	return head + "on, " + buttons + ", " + (Input == nullptr ? "no hotkeys (this D2RLoader has no input service)" : KeysOn() ? "hotkeys" : "no hotkeys (switched off)");
}
