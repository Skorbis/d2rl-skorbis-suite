// Skorbis QoL Bundle - Quick NPC ([quick_npc], on at first): Ctrl + click on an NPC walks there and takes the line of the menu you want: a dead mercenary
// comes back, Cain identifies, travel to the next act, trade.
//
// The click is a normal click on the NPC (InputService::startWorldAction), so the way, the greeting and every condition are the game's. When the NPC's menu is
// open we look which lines stand in it and do what the menu does on a click: call the function of that line. The game then checks gold, quests and the rest
// itself. Only four functions of the game are ever called (trade, identify, travel, resurrect); gamble, hire, talk, cancel and the lines of plugins (Remove
// Name at Anya) never. No line for us = the menu stays open as after a normal click.
// The order: mercenary, identify, travel, trade. The first three lines are only there when there is something to do (a dead mercenary, unidentified items, the
// act is done), trade nearly always: the other way round Asheara would never bring a mercenary back.
// The Skorbis Merc Bundle writes its own line "Resurrect": with one dead mercenary it is called too; with several dead ones the menu stays open, he chooses.
// The SDK does all but the last step: its menu functions only know lines of plugins, and it can not select a line of a list. So the open menu is read
// (three addresses, taken out of code that is compared first) and the function called by address, D2R 3.4.95032. No hook, nothing is written.
// Host and guest: it is the player's own click and menu on his side, so it works the same for both. With a controller nothing happens.
// The idea: quick-npc (Project-Resurrected d2r-tools, MIT, see CREDITS.md). Our own code.
#include "qol.h"
#include "game_call.h"
#include "settings_model.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace {

namespace In  = D2RL::Input;
namespace Tab = D2RL::DataTables;
namespace Unt = D2RL::Units;

constexpr const char*   Sect      = "quick_npc";
constexpr std::uint32_t LookEvery = 50;      // ms, only from the click until the menu is there
constexpr std::uint64_t MostWalk  = 10000;   // ms from the click until he talks to the NPC
constexpr std::uint64_t MostTalk  = 3000;    // ms from there until the menu: a longer speech = the menu is the player's

// ---- the game's code, D2R 3.4.95032 -------------------------------------------------------------------------------------------------------------
constexpr std::uint64_t CloseRva = 0x1E9390, TradeRva = 0x112F30, IdentifyRva = 0x114000, TravelRva = 0x1162F0, ResurrectRva = 0x113130;
constexpr std::uint8_t CloseBytes[] {0x48, 0x83, 0xEC, 0x28, 0x48, 0x39, 0x0D, 0x15, 0xD6, 0x8A, 0x02, 0x74, 0x14, 0x48, 0x8D, 0x4C, 0x24, 0x30, 0xC6, 0x44, 0x24, 0x30, 0x00, 0xE8,
	0xF4, 0xFB, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01, 0xCC, 0xE8, 0x0A, 0xD0, 0x01, 0x01, 0x48, 0x8B, 0x15, 0xF3, 0xD5, 0x8A, 0x02, 0x48, 0x8B, 0xC8};
constexpr std::uint8_t TradeBytes[] {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x33, 0xDB, 0x39, 0x1D, 0xCE, 0x58, 0x93, 0x02, 0x74, 0x1E, 0x48, 0x8B, 0x0D, 0xC9, 0x58, 0x93, 0x02, 0x48,
	0x85, 0xC9, 0x74, 0x0C, 0xE8, 0x4F, 0xCA, 0x08, 0x00, 0x48, 0x89, 0x1D, 0xB8, 0x58, 0x93, 0x02, 0x89, 0x1D, 0xAE, 0x58, 0x93, 0x02, 0x48, 0x8B};
constexpr std::uint8_t IdentifyBytes[] {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x0D, 0x97, 0x47, 0x93,
	0x02, 0x33, 0xDB, 0x48, 0x85, 0xC9, 0x74, 0x0C, 0xE8, 0x6B, 0x53, 0x0D, 0x00, 0x48, 0x89, 0x1D, 0x84, 0x47, 0x93, 0x02, 0x48, 0x8B, 0x0D, 0x75};
constexpr std::uint8_t TravelBytes[] {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18, 0x55, 0x48, 0x8D, 0x6C, 0x24, 0x90, 0x48, 0x81, 0xEC, 0x70, 0x01, 0x00, 0x00, 0x48,
	0x8B, 0x05, 0xBA, 0x4F, 0x8B, 0x02, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x45, 0x60, 0x0F, 0xBF, 0x15, 0x48, 0x24, 0x93, 0x02, 0x0F, 0xB6, 0xD9, 0xE8};
constexpr std::uint8_t ResurrectBytes[] {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x0D, 0x73, 0x56, 0x93, 0x02, 0x33, 0xDB, 0x48, 0x85, 0xC9, 0x74, 0x0C,
	0xE8, 0x47, 0x62, 0x0D, 0x00, 0x48, 0x89, 0x1D, 0x60, 0x56, 0x93, 0x02, 0x44, 0x0F, 0xB7, 0x05, 0x98, 0x2A, 0x19, 0x02,
	0xB1, 0x52, 0x44, 0x8B, 0x0D, 0x2F, 0x55, 0x93, 0x02, 0x8B, 0x15, 0xF5, 0x55, 0x93, 0x02, 0xE8, 0x14, 0x96, 0xFD, 0xFF};
// where that code points to: the open dialog, the dialog that is the NPC's menu, the NPC's unit id (behind it: the player is with an NPC)
constexpr std::uint64_t OpenRva = CloseRva + 0x0B + 0x028AD615, MenuRva = ResurrectRva + 0x0D + 0x02935673, NpcRva = ResurrectRva + 0x37 + 0x029355F5, BusyRva = NpcRva + 4;
// a dialog: +0x1C lines in it (10 at most), from +0x30 on 0x90 bytes per line: +0 text (0x78), +0x80 the function of a click, +0x88 can be selected
constexpr std::size_t LineCount = 0x1C, FirstLine = 0x30, LineSize = 0x90, TextSize = 0x78, ClickAt = 0x80, SelectAt = 0x88;
constexpr int         MostLines = 10;
using ClickFn = void(__fastcall*)(std::uint8_t bank);   // the menu itself calls every line with the bank of the player's game

// strings of the game: "go east", "sail east", "travel to harrogath"; "Resurrect %s: %d"
constexpr std::array<std::uint32_t, 3> NextAct {0xD36, 0xD38, 0x58D2};
constexpr std::uint32_t                ResurrectText = 0x58A8;

const D2RL::PluginContext*       Ctx    = nullptr;
const D2RL::InputService*        Input  = nullptr;
const D2RL::UnitService*         Units  = nullptr;
const D2RL::DataTableService*    Tables = nullptr;
const D2RL::LocalizationService* Words  = nullptr;
In::ListenerHandle               Listener = In::InvalidListenerHandle;   // there only while it is on
std::string                      Why = "Not started";                    // empty = everything is there
std::atomic_uint                 Done {0};

// ---- UI thread ------------------------------------------------------------------------------------------------------------------------------------
struct Click { std::uint32_t npc = 0; std::uint64_t game = 0, at = 0, talkAt = 0; bool menu = false; } Now;   // at = 0: nothing is going on
bool Looking = false;

struct Line { std::string text; std::uintptr_t click = 0; };
struct RawLine { char text[TextSize + 1]; std::uintptr_t click; int selectable; };
struct RawMenu { int state = 0, count = 0; RawLine lines[MostLines] {}; };   // state: 0 = he does not talk to this NPC, 1 = no menu yet, 2 = the menu is open

auto On() noexcept -> bool { return Why.empty() && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }
void Log(const std::string& text) { Ctx->LogInfo(("Quick NPC: " + text).c_str()); }

template <class T> auto At(std::uintptr_t address) noexcept -> T { return *reinterpret_cast<const T*>(address); }

// no C++ objects in here (__try)
auto ReadMenu(std::uintptr_t base, std::uint32_t npc, RawMenu& out) noexcept -> bool {
	__try {
		if (At<std::int32_t>(base + BusyRva) == 0 || At<std::uint32_t>(base + NpcRva) != npc) return true;
		out.state = 1;
		const auto menu = At<std::uintptr_t>(base + MenuRva);
		if (menu == 0 || menu != At<std::uintptr_t>(base + OpenRva)) return true;   // he talks, or another dialog (Cain at work)
		const int count = At<std::int32_t>(menu + LineCount);
		if (count < 1 || count > MostLines) return true;
		for (int i = 0; i < count; ++i) {
			const std::uintptr_t line = menu + FirstLine + static_cast<std::size_t>(i) * LineSize;
			std::memcpy(out.lines[i].text, reinterpret_cast<const void*>(line), TextSize);
			out.lines[i].text[TextSize] = 0;
			out.lines[i].click      = At<std::uintptr_t>(line + ClickAt);
			out.lines[i].selectable = At<std::int32_t>(line + SelectAt);
		}
		out.count = count;
		out.state = 2;
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

auto Text(std::uint32_t id) -> std::string {
	char          text[200] {};
	std::uint32_t need = 0;
	return Words->getStringById(Ctx, id, text, sizeof(text), &need) == D2RL::Localization::Result::Success ? text : "";
}

// a line of the Merc Bundle's own menu
auto MercBundle(std::uintptr_t click) noexcept -> bool {
	HMODULE owner = nullptr;
	const HMODULE bundle = GetModuleHandleW(L"d2rl-skorbis-merc-bundle.dll");
	return bundle != nullptr && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(click), &owner) != FALSE && owner == bundle;
}
// its line for one dead mercenary has the game's own text "Resurrect Name: 500"; for more of them "Resurrect mercenaries (2): 1000"
enum class Dead { None, One, Several };
auto DeadIn(const Line& line) -> Dead {
	if (line.click == Ctx->exeBase + ResurrectRva) return Dead::One;
	if (!MercBundle(line.click)) return Dead::None;
	const auto digits = [](const std::string& s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }); };
	if (const std::size_t open = line.text.rfind(" ("), close = line.text.rfind("): "); open != std::string::npos && close != std::string::npos && open + 2 < close
		&& digits(line.text.substr(open + 2, close - open - 2)) && digits(line.text.substr(close + 3))) return Dead::Several;
	const std::string game = Text(ResurrectText);
	const std::size_t name = game.find("%s"), price = game.find("%d");
	if (name == std::string::npos || price == std::string::npos || price < name + 2) return Dead::None;
	const std::string before = game.substr(0, name), between = game.substr(name + 2, price - name - 2), after = game.substr(price + 2);
	std::string rest = line.text;
	if (between.empty() || !rest.starts_with(before) || !rest.ends_with(after) || rest.size() <= before.size() + after.size()) return Dead::None;
	rest = rest.substr(before.size(), rest.size() - before.size() - after.size());
	const std::size_t at = rest.rfind(between);
	return at != std::string::npos && at > 0 && digits(rest.substr(at + between.size())) ? Dead::One : Dead::None;
}

struct Choice { const Line* line = nullptr; const char* what = "nothing for us, the menu stays open"; };
auto Choose(const std::vector<Line>& lines) -> Choice {
	const auto wants = [](const char* key) { return CfgBool(Sect, key, true); };
	const auto find  = [&](std::uint64_t rva) -> const Line* {
		const auto it = std::find_if(lines.begin(), lines.end(), [&](const Line& l) { return l.click == Ctx->exeBase + rva; });
		return it != lines.end() ? &*it : nullptr;
	};
	if (wants("resurrect")) {
		const Line* one = nullptr;
		int         count = 0;
		for (const auto& line : lines) {
			const Dead dead = DeadIn(line);
			if (dead == Dead::Several) return {nullptr, "several dead mercenaries, the menu stays open"};
			if (dead == Dead::One) {
				one = &line;
				++count;
			}
		}
		if (count == 1) return {one, "resurrect"};
		if (count > 1) return {nullptr, "more than one dead mercenary, the menu stays open"};
	}
	if (wants("identify")) if (const Line* line = find(IdentifyRva)) return {line, "identify"};
	if (wants("travel")) {
		if (const Line* line = find(TravelRva)) {   // the same function sails back too
			for (const std::uint32_t id : NextAct) if (const std::string text = Text(id); !text.empty() && text == line->text) return {line, "travel"};
		}
	}
	if (wants("trade")) if (const Line* line = find(TradeRva)) return {line, "trade"};
	return {};
}

auto Controller() noexcept -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success || (state.flags & D2RL::Panels::UiControllerInput) != 0;
}
auto MenuShown() noexcept -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.flags & D2RL::Panels::UiNpcDialogOpen) != 0 && (state.flags & D2RL::Panels::UiPauseMenuOpen) == 0;
}

// true = go on looking
auto Step() -> bool {
	std::uint64_t game = 0;
	const std::uint64_t now = NowMs();
	if (Now.at == 0 || !On() || !GameNumber(game) || game != Now.game || Controller()) return false;
	RawMenu raw;
	if (!ReadMenu(Ctx->exeBase, Now.npc, raw)) return false;
	if (raw.state == 0) return Now.talkAt == 0 && now - Now.at < MostWalk;   // on the way; afterwards: the talk is over
	if (Now.talkAt == 0) Now.talkAt = now;
	if (raw.state == 1 || !MenuShown()) return now - Now.talkAt < MostTalk;
	if (!Now.menu) {   // once more, then every line is in it and the window stands
		Now.menu = true;
		return true;
	}
	std::vector<Line> lines;
	for (int i = 0; i < raw.count; ++i) if (raw.lines[i].selectable != 0 && raw.lines[i].click != 0) lines.push_back({raw.lines[i].text, raw.lines[i].click});
	const Choice choice = Choose(lines);
	Log(std::string(choice.what) + ".");
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	Unt::UnitInfo    me {};
	me.structSize = Unt::UnitInfoSize;
	if (choice.line == nullptr || Units->getLocalPlayer(Ctx, &player) != Unt::Result::Success || Units->getUnitInfo(Ctx, player, &me) != Unt::Result::Success
		|| (me.flags & Unt::UnitDeadOrDying) != 0) return false;
	Now.at = 0;
	Done.fetch_add(1);
	reinterpret_cast<ClickFn>(choice.line->click)(static_cast<std::uint8_t>(me.bank));   // as the menu does; it closes the menu itself
	return false;
}

void __cdecl Look(const D2RL::PluginContext*, void*) noexcept {
	Looking = false;
	bool more = false;
	try {
		more = Step();
	} catch (...) {
	}
	if (more) Looking = Threads->runOnUiThreadAfter(Ctx, LookEvery, Look, nullptr) == D2RL::Threads::Result::Success;
	if (!Looking) Now = {};
}

// ---- the click ----------------------------------------------------------------------------------------------------------------------------------------
auto KeyHeld() noexcept -> bool {   // this key and neither of the other two
	In::InputState state {};
	state.structSize = In::InputStateSize;
	if (Input->getInputState(Ctx, &state) != In::Result::Success) return false;
	constexpr std::uint32_t Shift = 0x10, Ctrl = 0x11, Alt = 0x12;
	const std::string       key    = CfgText(Sect, "key", "ctrl");
	const std::uint32_t     wanted = key == "shift" ? Shift : key == "alt" ? Alt : Ctrl;
	for (const std::uint32_t one : {Shift, Ctrl, Alt}) if (In::IsKeyHeld(state, one) != (one == wanted)) return false;
	return true;
}

// someone to talk to: MonStats "interact", else "npc"
auto Talks(const Unt::UnitInfo& unit) noexcept -> bool {
	if (unit.identity.type != D2RL::Lifecycle::UnitType::Monster || (unit.flags & Unt::UnitDeadOrDying) != 0) return false;
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	if ((Tables->getColumnInfo(Ctx, Tab::TableId::MonStats, "interact", &column) != Tab::Result::Success
			&& Tables->getColumnInfo(Ctx, Tab::TableId::MonStats, "npc", &column) != Tab::Result::Success)
		|| Tables->findRowById(Ctx, unit.bank, Tab::TableId::MonStats, unit.identity.classId, &row) != Tab::Result::Success) return false;
	value.type = column.type;
	return Tables->readColumn(Ctx, &row, &column, &value) == Tab::Result::Success && value.integer != 0;
}

void __cdecl OnAction(const D2RL::PluginContext*, In::WorldActionEvent* event, void*) noexcept {
	if (event == nullptr || event->phase != In::WorldActionPhase::Press) return;
	if (Now.talkAt == 0) Now = {};   // he does something else meanwhile
	try {
		if (event->button != In::WorldActionButton::Left || event->decision != In::WorldActionDecision::Native || (event->flags & static_cast<std::uint32_t>(In::WorldActionEventFlags::HasTarget)) == 0
			|| !On() || Controller() || !KeyHeld() || !Talks(event->target)) return;
		std::uint64_t    game = 0;
		D2RL::UnitHandle npc  = D2RL::InvalidUnitHandle;
		if (!GameNumber(game) || Units->handleFromIdentity(Ctx, &event->target.identity, &npc) != Unt::Result::Success) return;
		In::WorldActionRequest request {};
		request.structSize = In::WorldActionRequestSize;
		request.flags      = event->actionFlags & static_cast<std::uint32_t>(In::WorldActionFlags::Run);   // not "stand still"
		request.button     = In::WorldActionButton::Left;
		request.target     = npc;
		if (Input->startWorldAction(Ctx, &request) != In::Result::Success) return;   // then it is a click as always
		event->decision = In::WorldActionDecision::Skip;
		Now = {event->target.identity.id, game, NowMs(), 0, false};
		if (!Looking) Looking = Threads->runOnUiThreadAfter(Ctx, LookEvery, Look, nullptr) == D2RL::Threads::Result::Success;
	} catch (...) {
	}
}

void Listen(bool on) noexcept {
	if (on == (Listener != In::InvalidListenerHandle)) return;
	if (!on) {
		(void)Input->unregisterListener(Ctx, Listener);
		Listener = In::InvalidListenerHandle;
		return;
	}
	In::WorldActionListenerRegistration listener {};
	listener.structSize = In::WorldActionListenerRegistrationSize;
	listener.callback   = OnAction;
	if (Input->registerWorldActionListener(Ctx, &listener, &Listener) == In::Result::Success) return;
	Listener = In::InvalidListenerHandle;
	Ctx->LogInfo("Quick NPC: off - D2RLoader did not take the listener for clicks.");
}

// ---- settings, start ---------------------------------------------------------------------------------------------------------------------------------
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("Hold the key and click an NPC: your character walks there"),
		X("and takes the line of the menu by itself. When more than one"),
		X("of these is there, the upper one here comes first."),
		E("Key", Sect, "key", "ctrl", {{"ctrl", "Ctrl"}, {"shift", "Shift"}, {"alt", "Alt"}}),
		B("Resurrect the mercenary", Sect, "resurrect", "true"),
		X("For the usual price. Several dead ones: the menu stays open."),
		B("Cain identifies", Sect, "identify", "true"),
		B("Travel to the next act", Sect, "travel", "true"),
		B("Trade", Sect, "trade", "true"),
		X("Never gamble. No line for it = the menu stays open as always."),
		X("Not with a controller."),
	};
}
auto Note() -> const char* { return Why.empty() ? nullptr : Why.c_str(); }

template <std::size_t Size>
auto Check(std::uint64_t rva, const std::uint8_t (&bytes)[Size]) -> bool {
	if (!SkCall::May(Ctx, rva, bytes)) Why = SkCall::Reason(Ctx, rva, bytes, Size);
	return Why.empty();
}
auto CheckExact(std::uint64_t rva, const std::uint8_t* bytes, std::uint32_t size) -> bool {   // addresses are read out of this code
	if (!SkCall::LookAt(Ctx, rva, bytes, size).same) Why = SkCall::Reason(Ctx, rva, bytes, size);
	return Why.empty();
}

}  // namespace

void QuickNpcSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Quick NPC",
		.desc = "Ctrl + click: straight to trade and more",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto QuickNpcInit(const D2RL::PluginContext* context) noexcept -> bool {
	using Q = D2RL::ServiceQueryResult;
	Ctx = context;
	try {
		if (!D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRunOnUiThreadAfterFieldEnd) || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd)
			|| context->QueryService(&Input) != Q::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceUnregisterListenerFieldEnd)
			|| context->QueryService(&Units) != Q::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetSessionInfoFieldEnd)
			|| context->QueryService(&Tables) != Q::Success
			|| context->QueryService(&Words) != Q::Success || !D2RL::HasLocalizationServiceField(Words, D2RL::LocalizationServiceRequiredSize)) {
			Why = "Needs D2RLoader 1.4.2 or newer";
			return false;
		}
		Why.clear();
		if (!CheckExact(CloseRva, CloseBytes, sizeof(CloseBytes)) || !CheckExact(ResurrectRva, ResurrectBytes, sizeof(ResurrectBytes))
			|| !Check(TradeRva, TradeBytes) || !Check(IdentifyRva, IdentifyBytes) || !Check(TravelRva, TravelBytes)) return false;
	} catch (...) {
		return false;
	}
	QuickNpcRefresh();
	return true;
}

void QuickNpcRefresh() noexcept {
	if (Why.empty()) Listen(On());
}

void QuickNpcUnload() noexcept {
	if (!Why.empty()) return;
	Listen(false);
	Now = {};
}

auto QuickNpcStatus() -> std::string {
	if (!Why.empty()) return "Quick NPC: off - " + Why;
	if (!On()) return "Quick NPC: off";
	if (Listener == In::InvalidListenerHandle) return "Quick NPC: off - D2RLoader did not take the listener for clicks";
	return "Quick NPC: on, " + std::to_string(Done.load()) + " lines taken";
}
