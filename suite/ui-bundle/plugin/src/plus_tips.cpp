// Skorbis UI Bundle - Stat Tooltips, the four plus buttons of the Character window: "Ctrl + Click: 5 points" and "Shift + Click: all points" under the game's
// "Spend Stat Point". The game does both clicks itself, only nobody says so. The look is that of the clicks of an item (click_footer.h).
//
// The text is set each time the pointer comes to a button: SDK. The thin line needs the place of the tooltip, for which the SDK has nothing: a function wrap
// (tooltip_box.h) that only reads. Refused = everything but the thin line. Setting: Stat Tooltips > Character window.
#include "bundle.h"
#include "click_footer.h"
#include "tooltip_box.h"

#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>

#include <atomic>
#include <mutex>

namespace {

namespace Ov  = D2RL::Overlay;
namespace Wid = D2RL::Widgets;

const D2RL::PluginContext*       Ctx     = nullptr;
const D2RL::LocalizationService* Words   = nullptr;
const D2RL::OverlayService*      Overlay = nullptr;
const D2RL::PanelService*        Panels  = nullptr;
Wid::UiFocusListenerHandle       Focus   = 0;
Ov::ListenerHandle               Frames  = Ov::InvalidListenerHandle;
SkTipPlace::Wrap                   Hook;
SkTipPlace::DrawFn                 Next = nullptr;

std::atomic<int> Lines {0};   // the pointer is on a plus button: the lines of its tooltip, 0 = it is not
std::mutex       Lock;
struct Shot : SkTipPlace::Rect { std::uint64_t at = 0; } Last;   // the last tooltip

void __fastcall Draw(void* panel) noexcept {
	const auto list = SkTipPlace::Before(panel);
	Next(panel);
	Shot box;
	if (Lines.load() == 0 || !SkTipPlace::First(list, box)) return;
	box.at = SkorbisNowMs();
	const std::lock_guard<std::mutex> hold(Lock);
	Last = box;
}

auto PadInUse() -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels != nullptr && Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.flags & D2RL::Panels::UiControllerInput) != 0;
}

void __cdecl OnFocus(const D2RL::PluginContext*, const Wid::UiFocusEvent* event, void*) noexcept {
	if (event == nullptr || event->focus == nullptr || (event->changed & Wid::FocusChangedHovered) == 0) return;
	Lines.store(0);
	try {
		const auto&      on = event->focus->hovered;
		std::string_view name(on.widgetName);
		if ((on.flags & Wid::FocusPresent) == 0 || !name.ends_with("PointButton") || std::string_view(on.panelName) != "CharacterStatsPanel") return;
		name.remove_prefix(name.rfind('/') + 1);   // npos + 1 = 0
		Wid::WidgetHandle panel = Wid::InvalidHandle, button = Wid::InvalidHandle;
		char              words[256] {};
		if (widgets->findPanel(Ctx, on.panelName, &panel) != Wid::Result::Success || widgets->findWidget(Ctx, panel, std::string(name).c_str(), &button) != Wid::Result::Success
			|| Words->getStringByKey(Ctx, "d2r:TooltipCharacterScreenSpendStatPoint", words, sizeof(words), nullptr) != D2RL::Localization::Result::Success) return;
		const bool        tips  = SkorbisStatTips(false) && !PadInUse();   // a controller can not make these clicks
		const std::string text = tips ? SkFooter::WithClicks(words, 5, SkFooter::Order::TopDown) : words;
		if (widgets->setTooltipText(Ctx, button, text.c_str()) == Wid::Result::Success && tips) Lines.store(SkFooter::Lines(text));
	} catch (...) {
	}
}

auto __cdecl DrawLine(const D2RL::PluginContext* context, const Ov::Frame* frame, void*) noexcept -> Ov::FrameResult {
	const int lines = Lines.load();
	if (lines == 0) return Ov::FrameResult::Nothing;
	Shot box;
	{
		const std::lock_guard<std::mutex> hold(Lock);
		box = Last;
	}
	if (box.at == 0 || SkorbisNowMs() - box.at > 100) return Ov::FrameResult::Nothing;
	SkFooter::Line({context, Overlay, frame->canvas}, static_cast<float>(box.l), static_cast<float>(box.t), static_cast<float>(box.r), static_cast<float>(box.b), lines, frame->screenHeight);
	return Ov::FrameResult::Drawn;
}

}  // namespace

void PlusTipsInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	const Wid::UiFocusListener focus {Wid::UiFocusListenerSize, 0, 0, 0, OnFocus, nullptr};
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceUnregisterUiFocusListenerFieldEnd) || context->QueryService(&Words) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasLocalizationServiceField(Words, D2RL::LocalizationServiceRequiredSize) || widgets->registerUiFocusListener(context, &focus, &Focus) != Wid::Result::Success) {
		context->LogInfo("Stat Tooltips: the plus buttons keep the game's text (this D2RLoader has no way to it).");
		return;
	}
	if (context->QueryService(&Panels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetUiStateFieldEnd)) Panels = nullptr;
	const char* line = SkTipPlace::Install(context, Draw, Next, Hook);
	const Ov::FrameListenerRegistration draw {.structSize = Ov::FrameListenerRegistrationSize, .flags = 0, .priority = 1, .reserved = 0,
		.phase = Ov::Phase::AfterGameUi, .minIntervalMs = 0, .callback = DrawLine, .userData = nullptr};
	if (Next != nullptr && (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)
		|| Overlay->registerFrameListener(context, &draw, &Frames) != Ov::Result::Success)) {
		Frames = Ov::InvalidListenerHandle;
		line   = "off: no overlay";
	}
	context->LogInfo((std::string("Stat Tooltips: both clicks at the plus buttons, thin line ") + line + ".").c_str());
}

void PlusTipsUnload() noexcept {
	if (Focus != 0) (void)widgets->unregisterUiFocusListener(Ctx, Focus);
	if (Frames != Ov::InvalidListenerHandle) (void)Overlay->unregisterListener(Ctx, Frames);
	Focus  = 0;
	Frames = Ov::InvalidListenerHandle;
	SkTipPlace::Remove(Ctx, Hook);
}
