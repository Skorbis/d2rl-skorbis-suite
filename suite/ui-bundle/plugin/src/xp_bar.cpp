// Skorbis UI Bundle - module "XP Bar" ([xp_bar]).
//
// The experience bar in the HUD: fine marks, a number at every 10 % and a better tooltip (level, experience, percent, what is left,
// this game, per hour, time to the next level). The data mod (option "XP bar") adds the widgets to HUDPanel right after ExpBar:
//   SkXpMarks       the marks and the plates behind the numbers (tools/gen_xp_marks.py)
//   SkXpNum1..9     "10" .. "90"
//   SkXpTip         hover area over the bar; its tooltip is our text (out of the screen = the game's own tooltip)
// SDK only (no hooks): stats 12 / 13 of the player, the Experience table. "Per hour" uses the time of the Game Timer module (no
// load screens, no pause).
// Console "skxp".

#include "bundle.h"
#include "settings_model.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdio>
#include <string>

namespace {

const char* const Sect = "xp_bar";

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
const D2RL::UnitService*      Units   = nullptr;
const D2RL::DataTableService* Tables  = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;

struct Settings { bool enabled = true, marks = true, tooltip = true; } Cfg;
std::uint32_t CfgGen = 0xFFFFFFFF;

void ReadSettings() {
	if (CfgGen == SkorbisCfgGeneration()) return;
	CfgGen = SkorbisCfgGeneration();
	Cfg.enabled = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	Cfg.marks   = SkorbisCfgBool(Sect, "marks", true);
	Cfg.tooltip = SkorbisCfgBool(Sect, "tooltip", true);
}

// ---- the numbers (UI thread) -----------------------------------------------------------------------------------------------------
struct Xp {
	bool ok = false;
	int  level = 0, maxLevel = 99;
	std::uint32_t now = 0, start = 0, next = 0;   // total experience; where this level starts and ends
	bool          rate = false;
	std::int64_t  gained = 0;                     // this game
	double        perHour = 0;
} Last;
std::uint64_t Game = 0;        // the game Base belongs to
std::uint32_t Base = 0;

// One cell of the Experience table. Row 0 holds the highest level, row 1 is level 0, row L + 1 = the experience that ends level L.
auto TableCell(D2RL::DataTables::Bank bank, std::uint32_t classId, std::uint32_t row, std::uint32_t& value) -> bool {
	static const char* const Classes[] = {"Amazon", "Sorceress", "Necromancer", "Paladin", "Barbarian", "Druid", "Assassin", "Warlock"};
	if (classId >= 8) return false;
	D2RL::DataTables::RowView view {};
	view.structSize = D2RL::DataTables::RowViewSize;
	D2RL::DataTables::ColumnInfo column {};
	column.structSize = D2RL::DataTables::ColumnInfoSize;
	using enum D2RL::DataTables::Result;
	if (Tables->getRow(Ctx, bank, D2RL::DataTables::TableId::Experience, row, &view) != Success
		|| Tables->getColumnInfo(Ctx, D2RL::DataTables::TableId::Experience, Classes[classId], &column) != Success) return false;
	D2RL::DataTables::ColumnValue cell {};
	cell.structSize = D2RL::DataTables::ColumnValueSize;
	cell.type = column.type;
	if (Tables->readColumn(Ctx, &view, &column, &cell) != Success) return false;
	value = static_cast<std::uint32_t>(cell.integer);
	return true;
}

auto Read(const D2RL::PluginContext* context) -> Xp {
	Xp x;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo unit {};
	unit.structSize = D2RL::Units::UnitInfoSize;
	std::int32_t level = 0, now = 0;
	if (Units->getLocalPlayer(context, &player) != D2RL::Units::Result::Success || Units->getUnitInfo(context, player, &unit) != D2RL::Units::Result::Success
		|| !SkorbisPlayerStat(12, level) || level <= 0) return x;
	(void)SkorbisPlayerStat(13, now);   // level 1 without a kill has no such stat yet
	x.level = level;
	x.now = static_cast<std::uint32_t>(now);   // goes above 2^31
	const std::uint32_t cls = unit.identity.classId;
	std::uint32_t top = 0;
	if (TableCell(unit.bank, cls, 0, top) && top > 0 && top < 1000) x.maxLevel = static_cast<int>(top);
	const auto row = static_cast<std::uint32_t>(level);
	if (!TableCell(unit.bank, cls, row, x.start) || !TableCell(unit.bank, cls, row + 1, x.next)) return x;
	x.ok = x.next > x.start || level >= x.maxLevel;
	std::uint64_t game = 0, ms = 0;
	if (SkorbisGameClock(game, ms)) {
		if (game != Game) { Game = game; Base = x.now; }
		x.gained = static_cast<std::int64_t>(x.now) - static_cast<std::int64_t>(Base);
		x.rate = ms >= 10000 && x.gained > 0;
		if (x.rate) x.perHour = static_cast<double>(x.gained) * 3600000.0 / static_cast<double>(ms);
	}
	return x;
}

// ---- the tooltip -------------------------------------------------------------------------------------------------------------------
const std::string White = "\xEE\x81\xBE" "0", Gold = "\xEE\x81\xBE" "4", Grey = "\xEE\x81\xBE" "5";

auto Commas(std::int64_t v) -> std::string {
	std::string s = std::to_string(v < 0 ? -v : v);
	for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<std::size_t>(i), ",");
	return (v < 0 ? "-" : "") + s;
}
auto Short(double v) -> std::string {   // 18.6 million
	if (v < 1e6) return Commas(static_cast<std::int64_t>(v));
	char s[40];
	std::snprintf(s, sizeof(s), v < 1e9 ? "%.1f million" : "%.2f billion", v / (v < 1e9 ? 1e6 : 1e9));
	return s;
}
auto Time(double hours) -> std::string {
	const auto minutes = static_cast<long long>(hours * 60.0) + 1;
	char s[48];
	if (minutes >= 48 * 60) std::snprintf(s, sizeof(s), "%lld days", minutes / 1440);
	else if (minutes >= 60) std::snprintf(s, sizeof(s), "%lld h %lld min", minutes / 60, minutes % 60);
	else std::snprintf(s, sizeof(s), "%lld min", minutes);
	return s;
}

auto Tooltip(const Xp& x) -> std::string {
	const auto line = [](const std::string& label, const std::string& value) { return "\n" + Gold + label + ": " + White + value; };
	const bool top = x.level >= x.maxLevel;
	const std::string after = std::to_string(x.level + 1);
	std::string t = Gold + "Level " + std::to_string(x.level) + (top ? " (highest)" : "");
	if (top) t += line("Experience", Commas(x.now));
	else {
		const double part = x.now > x.start ? static_cast<double>(x.now - x.start) / static_cast<double>(x.next - x.start) : 0.0;
		char pct[24];
		std::snprintf(pct, sizeof(pct), "%.1f %%", part * 100.0);
		t += line("Experience", Commas(x.now) + " / " + Commas(x.next));
		t += line("This level", pct);
		t += line("To level " + after, Commas(static_cast<std::int64_t>(x.next) - static_cast<std::int64_t>(x.now)));
	}
	t += "\n" + line("This game", (x.gained > 0 ? "+" : "") + Commas(x.gained));
	if (top) return t;
	t += line("Per hour", x.rate ? Short(x.perHour) : Grey + "-");
	t += line("Level " + after + " in", x.rate && x.next > x.now ? Time(static_cast<double>(x.next - x.now) / x.perHour) : Grey + "-");
	return t;
}

// ---- the widgets ------------------------------------------------------------------------------------------------------------------
constexpr D2RL::Widgets::Rect TipOn {694, 214, 1530, 56}, TipOff {-6000, 214, 1530, 56};
bool        Found = false;
std::string LastTip;
bool        TipIsOn = false;

void Show(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle hud, const char* name, bool on) {
	D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
	D2RL::Widgets::State st {};
	if (widgets->findWidget(context, hud, name, &h) != D2RL::Widgets::Result::Success) return;
	if (widgets->getWidgetState(context, h, &st) == D2RL::Widgets::Result::Success && st.visible != on) (void)widgets->setWidgetVisible(context, h, on);
}

std::atomic_bool Queued {false};
std::uint64_t    LastPoll = 0;   // overlay thread

void __cdecl Poll(const D2RL::PluginContext* context, void*) noexcept {
	Queued.store(false);
	ReadSettings();
	Last = Read(context);
	D2RL::Widgets::WidgetHandle hud = D2RL::Widgets::InvalidHandle, tip = D2RL::Widgets::InvalidHandle;
	Found = widgets->findPanel(context, "HUDPanel", &hud) == D2RL::Widgets::Result::Success
		&& widgets->findWidget(context, hud, "SkXpTip", &tip) == D2RL::Widgets::Result::Success;
	if (!Found) { LastTip.clear(); return; }
	const bool marks = Cfg.enabled && Cfg.marks;
	Show(context, hud, "SkXpMarks", marks);
	char name[16];
	for (int i = 1; i <= 9; ++i) {
		std::snprintf(name, sizeof(name), "SkXpNum%d", i);
		Show(context, hud, name, marks);
	}
	const bool ours = Cfg.enabled && Cfg.tooltip && Last.ok;
	const auto& want = ours ? TipOn : TipOff;
	D2RL::Widgets::Rect now {};
	if (widgets->getWidgetRect(context, tip, &now) == D2RL::Widgets::Result::Success && now.x != want.x) {
		(void)widgets->setWidgetRect(context, tip, &want);   // also after a UI rebuild (the layout has it outside the screen)
		LastTip.clear();
	}
	TipIsOn = ours;
	if (!ours) return;
	const std::string text = Tooltip(Last);
	if (text != LastTip && widgets->setTooltipText(context, tip, text.c_str()) == D2RL::Widgets::Result::Success) LastTip = text;
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame*, void*) noexcept {
	const std::uint64_t now = SkorbisNowMs();
	if (now - LastPoll < 250 || Queued.exchange(true)) return;
	LastPoll = now;
	if (threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	char line[360];
	std::snprintf(line, sizeof(line), "skxp: %s, marks %s, tooltip %s; HUD widgets %s; values %s: level %d of %d, xp %u (level %u .. %u), this game %lld, per hour %.0f",
		Cfg.enabled ? "on" : "off", Cfg.marks ? "on" : "off", TipIsOn ? "ours" : "the game's", Found ? "found" : "not found", Last.ok ? "read" : "NOT read",
		Last.level, Last.maxLevel, Last.now, Last.start, Last.next, static_cast<long long>(Last.gained), Last.perHour);
	context->LogInfo(line);
	context->WriteConsoleMessage(line);
}

auto SkxpCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {B("Marks and numbers", Sect, "marks", "true"), B("Better tooltip", Sect, "tooltip", "true"),
		X("Per hour counts this game only, without load"), X("screens and the Esc menu.")};
}

}  // namespace

auto XpBarInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "XP Bar",
		.desc = "Marks, numbers and a better tooltip",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.dataPanel = "HUDPanel",
		.dataWidget = "SkXpTip",
	});
	ReadSettings();
	if (context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetLocalPlayerFieldEnd)
		|| context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
		|| !D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceSetWidgetRectFieldEnd)
		|| context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		context->LogInfo("XP Bar: needs D2RLoader 1.4.2 or newer - off.");
		return false;
	}
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, -5, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		context->LogInfo("XP Bar: overlay callback refused - off.");
		return false;
	}
	if (!context->RegisterConsoleCommand("skxp", SkxpCommand, "Skorbis: XP Bar state (widgets, level, experience, this game)."))
		context->LogInfo("XP Bar: console command skxp could not be registered.");
	context->LogInfo("XP Bar on (console skxp).");
	return true;
}

void XpBarUnload() noexcept {
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
