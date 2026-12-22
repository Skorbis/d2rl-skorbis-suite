// Skorbis UI Bundle - module "Orb Values" ([orb_values] display).
//
// Life and mana in the middle of the orbs instead of the game's "Life: x / y" line above them.
// The data mod (option "Orb values") adds two text boxes to HealthBall and ManaBall in hudpanelhd.json:
//   SkorbisOrbValue   - "1078 / 1739", white ($XMediumLargeFontSize)
//   SkorbisOrbPercent - "62%", unique gold ($FontColorGoldYellow, $XLargeFontSize)
// display = "both" (gold % below the centred values) | "values" | "percent" | "off" (the game's own line, our boxes empty).
// The game's own ValueDisplay line is moved out of sight while display is not "off".
// Values: stats 6/7 (life) and 8/9 (mana), raw >> 8, through SkorbisPlayerStat (advanced_stats.cpp: StatService +
// the byte-checked player unit route - no hooks). Current is clamped to max (a broken item can leave life above max).
// Console "skorb".

#include "bundle.h"
#include "settings_model.h"

#include <D2RLPlugin/overlay.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>

namespace {

const char* const Sect = "orb_values";

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;
std::atomic_bool              Queued {false};
std::chrono::steady_clock::time_point LastPoll {};

enum class Mode { Values, Percent, Both, Off };
Mode Display = Mode::Both;
std::uint32_t CfgGen = 0xFFFFFFFF;

void ReadSettings() {
	if (CfgGen == SkorbisCfgGeneration()) return;
	CfgGen = SkorbisCfgGeneration();
	const std::string v = SkorbisCfg(Sect, "display", "both");
	Display = v == "values" ? Mode::Values : v == "percent" ? Mode::Percent : v == "off" ? Mode::Off : Mode::Both;
	if (!SkorbisBundleOn()) Display = Mode::Off;
}

struct Orb {
	const char* ball;
	int         curStat, maxStat;
	D2RL::Widgets::WidgetHandle value = D2RL::Widgets::InvalidHandle, percent = D2RL::Widgets::InvalidHandle, stock = D2RL::Widgets::InvalidHandle;
	D2RL::Widgets::Rect         stockRect {};
	bool                        stockKnown = false, stockMoved = false;
	std::string                 lastValue, lastPercent;
	int                         lastLayout = -1;
};
Orb Orbs[2] = {{"HealthBall", 6, 7}, {"ManaBall", 8, 9}};
bool MissingLogged = false;
int  Rebuilds = 0;

auto Lookup(const D2RL::PluginContext* context) -> bool {
	D2RL::Widgets::WidgetHandle hud = D2RL::Widgets::InvalidHandle;
	if (widgets->findPanel(context, "HUDPanel", &hud) != D2RL::Widgets::Result::Success) return false;
	for (auto& o : Orbs) {
		D2RL::Widgets::WidgetHandle ball = D2RL::Widgets::InvalidHandle;
		if (widgets->findWidget(context, hud, o.ball, &ball) != D2RL::Widgets::Result::Success) return false;
		const bool a = widgets->findWidget(context, ball, "SkorbisOrbValue", &o.value) == D2RL::Widgets::Result::Success;
		const bool b = widgets->findWidget(context, ball, "SkorbisOrbPercent", &o.percent) == D2RL::Widgets::Result::Success;
		(void)widgets->findWidget(context, ball, "ValueDisplay", &o.stock);
		if (!a || !b) {
			if (!MissingLogged) {
				MissingLogged = true;
				context->LogInfo("Orb Values: SkorbisOrbValue/SkorbisOrbPercent not in the HUD - switch on \"Orb values\" in the D2RMM data mod.");
			}
			return false;
		}
		o.lastValue.clear(); o.lastPercent.clear(); o.lastLayout = -1;
	}
	return true;
}

// Text box rects inside the 348 x 350 orb (centre y 175). The value line sits on the centre (12 units up: the box keeps room
// for descenders); with "both" the percentage sits directly below it (clear of the orb art's white highlight).
constexpr D2RL::Widgets::Rect ValueCentre {0, 138, 348, 50};
constexpr D2RL::Widgets::Rect PercentCentre {0, 133, 348, 60}, PercentBelow {0, 188, 348, 60}, Hidden {0, -4000, 348, 50};

void SetText(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle h, std::string& last, const std::string& text) {
	if (text == last) return;
	last = text;
	(void)widgets->setText(context, h, text.c_str());
}

void ApplyOrb(const D2RL::PluginContext* context, Orb& o) {
	// the game's own "Life: x / y" line: out of sight unless display = off. Read the real rect every poll - the game can put the
	// line back on its own; learn its home rect from any on-screen read.
	if (o.stock != D2RL::Widgets::InvalidHandle) {
		D2RL::Widgets::Rect now {};
		if (widgets->getWidgetRect(context, o.stock, &now) == D2RL::Widgets::Result::Success) {
			if (now.y > -1000) { o.stockRect = now; o.stockKnown = true; o.stockMoved = false; }
			else o.stockMoved = true;
		}
		const bool hide = Display != Mode::Off;
		if (o.stockKnown && hide != o.stockMoved) {
			const D2RL::Widgets::Rect r = hide ? D2RL::Widgets::Rect {o.stockRect.x, -4000, o.stockRect.width, o.stockRect.height} : o.stockRect;
			if (widgets->setWidgetRect(context, o.stock, &r) == D2RL::Widgets::Result::Success) o.stockMoved = hide;
		}
	}
	std::int32_t cur = 0, max = 0;
	if (Display == Mode::Off || !SkorbisPlayerStat(o.curStat, cur) || !SkorbisPlayerStat(o.maxStat, max) || max <= 0) {
		SetText(context, o.value, o.lastValue, "");
		SetText(context, o.percent, o.lastPercent, "");
		return;
	}
	cur >>= 8; max >>= 8;
	if (max <= 0) max = 1;
	if (cur > max) cur = max;
	if (cur < 0) cur = 0;
	const int pct = static_cast<int>((static_cast<long long>(cur) * 100 + max / 2) / max);
	const int layout = static_cast<int>(Display);
	if (layout != o.lastLayout) {
		o.lastLayout = layout;
		const auto& vr = Display == Mode::Percent ? Hidden : ValueCentre;
		const auto& pr = Display == Mode::Both ? PercentBelow : Display == Mode::Percent ? PercentCentre : Hidden;
		(void)widgets->setWidgetRect(context, o.value, &vr);
		(void)widgets->setWidgetRect(context, o.percent, &pr);
	}
	SetText(context, o.value, o.lastValue, Display == Mode::Percent ? std::string {} : std::to_string(cur) + " / " + std::to_string(max));
	SetText(context, o.percent, o.lastPercent, Display == Mode::Values ? std::string {} : std::to_string(pct) + "%");
}

// A UI rebuild recreates our boxes at their layout rect with no text under the SAME handles: the real rect + text must be what
// we set, else set everything again.
auto Stale(const D2RL::PluginContext* context, const Orb& o) -> bool {
	if (o.lastLayout < 0) return false;
	const auto& want = static_cast<Mode>(o.lastLayout) == Mode::Percent ? Hidden : ValueCentre;
	D2RL::Widgets::Rect now {};
	if (widgets->getWidgetRect(context, o.value, &now) == D2RL::Widgets::Result::Success
		&& (now.x != want.x || now.y != want.y || now.width != want.width || now.height != want.height)) return true;
	char buf[64] {};
	std::uint32_t need = 0;
	if (!o.lastValue.empty() && widgets->getText(context, o.value, buf, sizeof(buf), &need) == D2RL::Widgets::Result::Success && o.lastValue != buf) return true;
	if (!o.lastPercent.empty() && widgets->getText(context, o.percent, buf, sizeof(buf), &need) == D2RL::Widgets::Result::Success && o.lastPercent != buf) return true;
	return false;
}

void __cdecl Poll(const D2RL::PluginContext* context, void*) noexcept {
	Queued.store(false);
	ReadSettings();
	if (Orbs[0].value == D2RL::Widgets::InvalidHandle && !Lookup(context)) return;
	D2RL::Widgets::State st {};
	if (widgets->getWidgetState(context, Orbs[0].value, &st) != D2RL::Widgets::Result::Success) {   // HUD gone / left the game
		for (auto& o : Orbs) o = Orb {o.ball, o.curStat, o.maxStat};
		if (!Lookup(context)) return;
	}
	for (auto& o : Orbs) {
		if (Stale(context, o)) {
			o.lastLayout = -1; o.lastValue.clear(); o.lastPercent.clear();
			++Rebuilds;
		}
		ApplyOrb(context, o);
	}
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame*, void*) noexcept {
	const auto now = std::chrono::steady_clock::now();
	if (now - LastPoll < std::chrono::milliseconds(100) || Queued.exchange(true)) return;
	LastPoll = now;
	if (threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

void __cdecl LogNow(const D2RL::PluginContext* context, void*) noexcept {
	std::int32_t life = 0, lifeMax = 0;
	const bool ok = SkorbisPlayerStat(6, life) && SkorbisPlayerStat(7, lifeMax);
	char line[200];
	std::snprintf(line, sizeof(line), "skorb: display %s, HUD boxes %s, rebuilt boxes re-set %d, life %s %d / %d",
		Display == Mode::Values ? "values" : Display == Mode::Percent ? "percent" : Display == Mode::Off ? "off" : "both",
		Orbs[0].value != D2RL::Widgets::InvalidHandle ? "found" : "not found yet", Rebuilds, ok ? "read" : "NOT read", life >> 8, lifeMax >> 8);
	context->LogInfo(line);
}

auto SkorbCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {E("Orb display", Sect, "display", "both", {{"both", "Both"}, {"values", "Values"}, {"percent", "Percent"}, {"off", "Off"}})};
}

}  // namespace

auto OrbValuesInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Orb Values",
		.desc = "Life / mana text on the orbs",
		.enSection = Sect,
		.enKey = "display",
		.enDefault = "both",
		.enOff = "off",
		.items = Items,
		.dataPanel = "HUDPanel",
		.dataWidget = "SkorbisOrbValue",
	});
	ReadSettings();
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceSetWidgetRectFieldEnd)) {
		context->LogInfo("Orb Values: this D2RLoader lacks setWidgetRect - off.");
		return false;
	}
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		context->LogInfo("Orb Values: no overlay service (used as the update clock) - off.");
		return false;
	}
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, -10, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		context->LogInfo("Orb Values: overlay callback refused - off.");
		return false;
	}
	if (!context->RegisterConsoleCommand("skorb", SkorbCommand, "Skorbis: Orb Values state (display, HUD boxes, life read)."))
		context->LogInfo("Orb Values: console command skorb could not be registered.");
	context->LogInfo("Orb Values on (console skorb).");
	return true;
}

void OrbValuesUnload() noexcept {
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
