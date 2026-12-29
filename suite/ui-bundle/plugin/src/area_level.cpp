// Skorbis UI Bundle - module "Area Level" ([area_level]).
//
// The monster level of an area behind its name, for the current difficulty: "Worldstone Keep Level 2 (85)", in the map text (top
// right) and in the big text when you enter an area. Towns have no number. A terrorized area shows its raised level.
//   level       Levels table, MonLvlEx (MonLvl in Classic games) of the difficulty - SDK data tables, so changed tables count too
//   terror zone the game's own lookup behind its "Terrorized: 98" line (0x90C70, a plain call)
//   map text    the game builds it again every frame and sets it right away, so the number has to go in where it is built:
//               one SDK function wrap (0x14751E0, HUDWarningsPanel). Needs D2RLoader 1.4.2+.
//   entry text  HUDLevelNames / NameText through the widget service (no hook)
// A byte that differs = the map text stays the game's. Console "skarea".

#include "bundle.h"
#include "settings_model.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/game_rules.h>
#include <D2RLPlugin/mutations.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

const char* const Sect = "area_level";

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
const D2RL::UnitService*      Units   = nullptr;
const D2RL::DataTableService* Tables  = nullptr;
const D2RL::GameRuleService*  Rules   = nullptr;
const D2RL::MutationService*  Mut     = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;
D2RL::Mutations::TransactionHandle Transaction = D2RL::Mutations::InvalidTransactionHandle;
std::string MapStatus = "not started";

struct Settings { bool enabled = true, map = true, entry = true; } Cfg;
std::uint32_t CfgGen = 0xFFFFFFFF;

void ReadSettings() {   // UI thread
	if (CfgGen == SkorbisCfgGeneration()) return;
	CfgGen = SkorbisCfgGeneration();
	Cfg.enabled = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	Cfg.map     = SkorbisCfgBool(Sect, "map_text", true);
	Cfg.entry   = SkorbisCfgBool(Sect, "entry_text", true);
}

// ---- the game (D2R 3.4.95032) ------------------------------------------------------------------------------------------
constexpr std::uint64_t BuildTextRva = 0x14751E0;   // (HUDWarningsPanel): gold map text -> string at +0x198, purple one -> +0x1E8
constexpr std::uint64_t TerrorRva    = 0x90C70;     // (out {level, found, percent}, level id)
constexpr std::uint64_t AreaNameRva  = 0xC7A30;     // (data bank, level id) -> the name as the map text shows it
constexpr std::uint64_t AppendRva    = 0x1732D0;    // (string, text, length)
constexpr std::uintptr_t GoldText    = 0x198;       // {char* text, u64 length, ...}

struct Witness { std::uint64_t rva; std::uint8_t bytes[20]; };
const Witness Witnesses[] = {
	{BuildTextRva, {0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x57, 0x49, 0x8D, 0xAB, 0x28, 0xF9, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0xC0, 0x07, 0x00, 0x00}},
	{TerrorRva,    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x33, 0xDB, 0x8B, 0xF2, 0x48}},
	{AreaNameRva,  {0x48, 0x83, 0xEC, 0x38, 0xE8, 0x67, 0x4A, 0x26, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x4B, 0x48, 0x8D, 0x88, 0xFD, 0x00, 0x00}},
	{AppendRva,    {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20}},
};
auto Same(std::uint64_t rva) -> bool {
	for (const auto& w : Witnesses) if (w.rva == rva) return rva == BuildTextRva ? Ctx->CheckExpectedBytes(rva, w.bytes, sizeof(w.bytes)) : SkCall::May(Ctx, rva, w.bytes);   // the first one is hooked, the others are only called
	return false;
}

struct TerrorOut { std::int32_t level; std::uint8_t found; std::uint8_t pad[3]; std::int32_t percent; };
struct GameString { char* text; std::uint64_t length; };
using BuildTextFn = void(__fastcall*)(void* panel);
using TerrorFn    = TerrorOut*(__fastcall*)(TerrorOut* out, std::int32_t levelId);
using AreaNameFn  = const char*(__fastcall*)(std::uint8_t bank, std::int32_t levelId);
using AppendFn    = GameString*(__fastcall*)(GameString* string, const char* text, std::uint64_t length);
BuildTextFn NextBuildText = nullptr;
TerrorFn    Terror        = nullptr;
AreaNameFn  AreaName      = nullptr;
AppendFn    Append        = nullptr;

// ---- the level of the player's area (UI thread) ----------------------------------------------------------------------------
struct Area {
	std::int32_t id = 0, level = 0, tableLevel = 0;   // level 0 = no number
	std::uint32_t difficulty = 0;
	D2RL::DataTables::Bank bank {};
	bool town = false, terror = false;
	std::uint64_t at = 0;
} Now;

auto TableLevel(D2RL::DataTables::Bank bank, std::int32_t id, std::uint32_t difficulty) -> std::int32_t {
	static const char* const Names[2][3] = {{"MonLvl", "MonLvl(N)", "MonLvl(H)"}, {"MonLvlEx", "MonLvlEx(N)", "MonLvlEx(H)"}};
	if (difficulty > 2) return 0;
	D2RL::DataTables::RowView row {};
	row.structSize = D2RL::DataTables::RowViewSize;
	D2RL::DataTables::ColumnInfo column {};
	column.structSize = D2RL::DataTables::ColumnInfoSize;
	const char* name = Names[bank == D2RL::DataTables::Bank::Classic ? 0 : 1][difficulty];
	if (Tables->findRowById(Ctx, bank, D2RL::DataTables::TableId::Levels, static_cast<std::uint32_t>(id), &row) != D2RL::DataTables::Result::Success
		|| Tables->getColumnInfo(Ctx, D2RL::DataTables::TableId::Levels, name, &column) != D2RL::DataTables::Result::Success) return 0;
	D2RL::DataTables::ColumnValue value {};
	value.structSize = D2RL::DataTables::ColumnValueSize;
	value.type = column.type;
	return Tables->readColumn(Ctx, &row, &column, &value) == D2RL::DataTables::Result::Success ? static_cast<std::int32_t>(value.integer) : 0;
}

void ReadArea() {
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo unit {};
	unit.structSize = D2RL::Units::UnitInfoSize;
	if (Units->getLocalPlayer(Ctx, &player) != D2RL::Units::Result::Success
		|| Units->getUnitInfo(Ctx, player, &unit) != D2RL::Units::Result::Success) { Now = {}; return; }
	const auto id = static_cast<std::int32_t>(unit.levelId);
	const std::uint64_t ms = SkorbisNowMs();
	if (id == Now.id && ms - Now.at < 500) return;   // a terror zone can change while you stand in it
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	if (id <= 0 || Units->getSessionInfo(Ctx, &session) != D2RL::Units::Result::Success) { Now = {}; return; }
	Area a;
	a.id = id;
	a.at = ms;
	a.bank = unit.bank;
	a.difficulty = session.difficulty;
	if (Rules->isTownLevel(Ctx, unit.levelId, &a.town) != D2RL::GameRules::Result::Success) a.town = false;
	if (!a.town) {
		a.level = a.tableLevel = TableLevel(unit.bank, id, session.difficulty);
		if (Terror != nullptr) {
			TerrorOut t {};
			(void)Terror(&t, id);
			if (t.found != 0 && t.level > 0) { a.level = t.level; a.terror = true; }
		}
	}
	Now = a;
}

auto Suffix() -> std::string { return Now.level > 0 ? " (" + std::to_string(Now.level) + ")" : std::string {}; }

// ---- the map text ------------------------------------------------------------------------------------------------------------
std::uint32_t MapEdits = 0, MapMisses = 0;
std::string   LastMapText;

void EditMapText(GameString* gold) {
	if (gold->text == nullptr || gold->length == 0 || gold->length > 4096) return;
	const std::string text(gold->text, static_cast<std::size_t>(gold->length));
	LastMapText = text;
	const std::string add = Suffix();
	if (add.empty()) return;
	const char* const shown = AreaName(static_cast<std::uint8_t>(Now.bank), Now.id);
	if (shown == nullptr || shown[0] == '\0') return;
	const std::string name = shown;
	for (std::size_t at = 0; at < text.size();) {   // the line that is the area name
		const std::size_t end = std::min(text.find('\n', at), text.size());
		if (end - at == name.size() && text.compare(at, name.size(), name) == 0) {
			const std::string rest = add + text.substr(end);
			gold->length = end;
			gold->text[end] = '\0';
			(void)Append(gold, rest.c_str(), rest.size());
			++MapEdits;
			return;
		}
		at = end + 1;
	}
	++MapMisses;   // the area name is switched off in the loader's settings
}

void __fastcall BuildTextHook(void* panel) noexcept {
	NextBuildText(panel);
	if (panel == nullptr) return;
	ReadSettings();
	if (!Cfg.enabled || !Cfg.map) return;
	ReadArea();
	EditMapText(reinterpret_cast<GameString*>(static_cast<std::uint8_t*>(panel) + GoldText));
}

auto InstallMap() -> bool {
	using namespace D2RL::Mutations;
	if (Ctx->QueryService(&Mut) != D2RL::ServiceQueryResult::Success || !D2RL::HasMutationServiceField(Mut, D2RL::MutationServiceRevertTransactionFieldEnd)) {
		MapStatus = "off: needs D2RLoader 1.4.2 or newer";
		return false;
	}
	if (!Same(BuildTextRva) || !Same(AreaNameRva) || !Same(AppendRva)) { MapStatus = "off: the game code is different"; return false; }
	AreaName = reinterpret_cast<AreaNameFn>(Ctx->exeBase + AreaNameRva);
	Append   = reinterpret_cast<AppendFn>(Ctx->exeBase + AppendRva);
	if (Mut->beginTransaction(Ctx, &Transaction) != Result::Success) { MapStatus = "off: no transaction"; return false; }
	OperationHandle op = 0;
	const FunctionWrapRequest req {.structSize = FunctionWrapRequestSize, .flags = 0, .priority = 0, .reserved = 0, .functionRva = BuildTextRva,
		.expectedRevision = 0, .reserved2 = 0, .wrapper = reinterpret_cast<void*>(BuildTextHook)};
	Result r = Mut->stageFunctionWrap(Ctx, Transaction, &req, &op);
	CommitResult done {};
	done.structSize = CommitResultSize;
	if (r == Result::Success) r = Mut->commit(Ctx, Transaction, &done);
	if (r != Result::Success) {
		char line[160];
		std::snprintf(line, sizeof(line), "off: wrap refused (result %u, reason %u, plugin '%.40s')", static_cast<unsigned>(r), static_cast<unsigned>(done.failureReason), done.ownerPluginId);
		MapStatus = line;
		(void)Mut->cancelTransaction(Ctx, Transaction);
		Transaction = InvalidTransactionHandle;
		return false;
	}
	if (Mut->getFunctionWrapNext(Ctx, Transaction, op, reinterpret_cast<void**>(&NextBuildText)) != Result::Success || NextBuildText == nullptr) {
		(void)Mut->revertTransaction(Ctx, Transaction);
		Transaction = InvalidTransactionHandle;
		MapStatus = "off: the loader gave no way back to the game's function";
		return false;
	}
	MapStatus = "installed (1 function wrap)";
	return true;
}

// ---- the text when you enter an area ---------------------------------------------------------------------------------------
std::string LastSet;   // what we wrote; the game writes the name again only on the next change
std::uint32_t EntryEdits = 0;
std::string  EntrySeen, EntryOld;   // the text of the last look; the text of the area before, still on the screen
std::int32_t EntryArea = 0;

void EditEntryText(const D2RL::PluginContext* context) {
	D2RL::Widgets::WidgetHandle panel = D2RL::Widgets::InvalidHandle, box = D2RL::Widgets::InvalidHandle;
	if (widgets->findPanel(context, "HUDLevelNames", &panel) != D2RL::Widgets::Result::Success
		|| widgets->findWidget(context, panel, "NameText", &box) != D2RL::Widgets::Result::Success) return;
	D2RL::Widgets::State state {};
	if (widgets->getWidgetState(context, box, &state) != D2RL::Widgets::Result::Success || !state.visible) {
		EntrySeen.clear();
		EntryOld.clear();
		EntryArea = Now.id;
		return;
	}
	char text[256] {};
	std::uint32_t need = 0;
	if (widgets->getText(context, box, text, sizeof(text), &need) != D2RL::Widgets::Result::Success || text[0] == '\0') return;
	// out of town while its name still fades: that text must not get the number of the new area
	if (Now.id != EntryArea) {
		EntryOld  = EntrySeen == text ? EntrySeen : std::string {};
		EntryArea = Now.id;
	}
	EntrySeen = text;
	if (LastSet == text || EntryOld == text) return;
	const std::string add = Suffix();
	if (add.empty()) return;
	LastSet = EntrySeen = text + add;
	(void)widgets->setText(context, box, LastSet.c_str());
	++EntryEdits;
}

std::atomic_bool Queued {false};

void __cdecl Poll(const D2RL::PluginContext* context, void*) noexcept {
	Queued.store(false);
	ReadSettings();
	if (!Cfg.enabled || !Cfg.entry) return;
	ReadArea();
	EditEntryText(context);
}

// every frame: the entry text must not show without its number first
void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame*, void*) noexcept {
	if (Queued.exchange(true)) return;
	if (threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

// ---- console, Options > Extensions -----------------------------------------------------------------------------------------
void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	ReadSettings();
	ReadArea();
	char line[400];
	std::snprintf(line, sizeof(line), "skarea: %s; level id %d, difficulty %u, bank %u, table level %d, shown %d%s%s; map text %s, %u edits, %u without the name; entry text %u edits",
		Cfg.enabled ? "on" : "off", Now.id, Now.difficulty, static_cast<unsigned>(Now.bank), Now.tableLevel, Now.level, Now.town ? " (town)" : "",
		Now.terror ? " (terror zone)" : "", MapStatus.c_str(), MapEdits, MapMisses, EntryEdits);
	context->LogInfo(line);
	context->WriteConsoleMessage(line);
	std::string shown = LastMapText;
	for (char& c : shown) if (c == '\n') c = '|';
	context->LogInfo(("skarea: the game's map text: " + shown).c_str());
}

auto SkareaCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {B("In the map text", Sect, "map_text", "true"), B("When you enter an area", Sect, "entry_text", "true"),
		X("The monster level of the area on your difficulty."), X("Towns have none. In a Terror Zone: the raised level.")};
}

}  // namespace

auto SkorbisAreaName(std::string& name) noexcept -> bool {
	if (AreaName == nullptr || Units == nullptr || Tables == nullptr || Rules == nullptr) return false;
	ReadArea();
	const char* const shown = Now.id > 0 ? AreaName(static_cast<std::uint8_t>(Now.bank), Now.id) : nullptr;
	if (shown == nullptr || shown[0] == '\0') return false;
	name = shown;
	return true;
}

auto AreaLevelInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Area Level",
		.desc = "Monster level behind the area name",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
	});
	ReadSettings();
	if (context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetSessionInfoFieldEnd)
		|| context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
		|| context->QueryService(&Rules) != D2RL::ServiceQueryResult::Success || !D2RL::HasGameRuleServiceField(Rules, D2RL::GameRuleServiceIsTownLevelFieldEnd)
		|| context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		MapStatus = "off: needs D2RLoader 1.4.2 or newer";
		context->LogInfo("Area Level: needs D2RLoader 1.4.2 or newer - off.");
		return false;
	}
	if (Same(TerrorRva)) Terror = reinterpret_cast<TerrorFn>(context->exeBase + TerrorRva);
	else context->LogInfo("Area Level: the game's terror zone lookup is different - terror zones show the normal level.");
	(void)InstallMap();
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, 0, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success)
		context->LogInfo("Area Level: overlay callback refused - no number in the entry text.");
	if (!context->RegisterConsoleCommand("skarea", SkareaCommand, "Skorbis: Area Level state (level of this area, map text, entry text)."))
		context->LogInfo("Area Level: console command skarea could not be registered.");
	context->LogInfo(("Area Level: map text " + MapStatus + " (console skarea).").c_str());
	return true;
}

void AreaLevelUnload() noexcept {
	if (Ctx == nullptr) return;
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
	if (Mut != nullptr && Transaction != D2RL::Mutations::InvalidTransactionHandle) {
		(void)Mut->revertTransaction(Ctx, Transaction);
		Transaction = D2RL::Mutations::InvalidTransactionHandle;
	}
}
