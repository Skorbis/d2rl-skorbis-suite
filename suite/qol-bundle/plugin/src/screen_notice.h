// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// The answer of a button on the screen, for a button in a window that lies over the chat, where a chat line would not be seen.
//
// The text stands on the screen for 6 seconds, above the button and its tooltip (after a click the mouse is still there), or at the top in the
// middle, where the game shows the name of an area, when there is no button to see. With a point (a click on an item) it stands below that point instead, beside the tooltip of the item.
// It goes away with the window. SDK only, the loader's overlay. One text at a time for each plugin.
//   SkNotice::Init(host)   once, at load
//   SkNotice::Show(text, point, always)   always = also while the chat can be seen: for the answer to a click or a key. UI thread, the point in pixels of the game window, may be left out; false = the chat can be seen, or nothing can be drawn: then a chat line does it
#pragma once
#include "large_font.h"
#include "overlay_draw.h"

#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>

namespace SkNotice {

namespace Ov = D2RL::Overlay;

struct Host {
	const D2RL::PluginContext*  context = nullptr;
	const D2RL::PanelService*   panels  = nullptr;
	const D2RL::ThreadService*  threads = nullptr;
	bool (*game)(std::uint64_t& number) noexcept = nullptr;                          // the game it is now, false = none
	bool (*place)(D2RL::Widgets::ScreenRect& rect) noexcept = nullptr;               // UI thread: where the button is on the screen now, false = nowhere
	bool (*tip)(float& l, float& t, float& r, float& b) noexcept = nullptr;          // the last tooltip on the screen, may be nullptr
	const D2RL::OverlayService* overlay = nullptr;                                   // Init finds it
};

inline constexpr std::uint64_t ShowMs = 6000, TipMs = 300;   // TipMs: only the tooltip of the first moment is that of the clicked item

inline Host                       Use;
inline Ov::ListenerHandle         Listener = Ov::InvalidListenerHandle;
inline Ov::FontHandle             Font = Ov::InvalidFontHandle;   // render thread
inline std::atomic<int>           FontState {0};   // 0 = not tried, 1 = there, 2 = the loader does not have it

struct Notice { std::vector<std::string> lines; bool anchored = false; float x = 0, top = 0, bottom = 0;
	bool always = false;   // it does not mind the chat
	bool still = false; float under = 0;   // it stands at a point: top = bottom, tip and under = how far the tooltip of the item goes up and down from there
	float tip = 0;   // room for the tooltip between the button and the text; only grows, so the text does not jump
	void Stand(const D2RL::Widgets::ScreenRect& r) noexcept { x = r.x + r.width / 2; top = r.y; bottom = r.y + r.height; }
};   // x = the middle of the button
inline std::mutex                 Lock;
inline Notice                     Shown;
inline std::atomic<std::uint64_t> Until {0};
inline std::uint64_t              Game = 0;            // the game it belongs to (UI thread)
inline std::atomic_bool           Looking {false};
inline std::atomic_bool           Pad {false};         // a controller is used: its row of tabs stands at the top

inline auto Clock() noexcept -> std::uint64_t {
	return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

inline auto ChatCovered() -> bool {
	using P = D2RL::Panels::StockPanel;
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (Use.panels->getUiState(Use.context, &state) != D2RL::Panels::Result::Success) return false;
	Pad.store((state.flags & D2RL::Panels::UiControllerInput) != 0);
	if ((state.flags & D2RL::Panels::UiNpcDialogOpen) != 0) return true;
	if ((state.flags & D2RL::Panels::UiControllerInput) != 0)   // the controller's windows are as wide as the chat
		for (const P panel : {P::PlayerInventory, P::SkillTree}) if ((state.openStockPanels & (1ULL << static_cast<std::uint32_t>(panel))) != 0) return true;
	for (const P panel : {P::Stash, P::Vendor, P::Trade, P::HoradricCube, P::CharacterSheet, P::HirelingInventory, P::QuestLog, P::Waypoints, P::Party, P::Imbue, P::ScrollOfInifuss})
		if ((state.openStockPanels & (1ULL << static_cast<std::uint32_t>(panel))) != 0) return true;
	return false;
}

// a line for each sentence
inline auto Sentences(const std::string& text) -> std::vector<std::string> {
	std::vector<std::string> lines;
	for (std::size_t from = 0; from < text.size();) {
		const auto dot = text.find(". ", from);
		lines.push_back(text.substr(from, dot == std::string::npos ? std::string::npos : dot + 1 - from));
		from = dot == std::string::npos ? text.size() : dot + 2;
	}
	return lines;
}

// The window it stands for is closed, the talk or the game is over: away with it. The button may have moved.
inline void __cdecl LookAgain(const D2RL::PluginContext*, void*) noexcept {
	Looking.store(false);
	std::uint64_t game = 0;
	D2RL::Widgets::ScreenRect rect {};
	bool anchored = false, always = false;
	{
		const std::lock_guard<std::mutex> hold(Lock);
		anchored = Shown.anchored && !Shown.still;
		always   = Shown.always;
	}
	const bool covered = ChatCovered();
	if (!Use.game(game) || game != Game || (!always && !covered) || (anchored && !Use.place(rect))) { Until.store(0); return; }
	const std::lock_guard<std::mutex> hold(Lock);
	if (anchored) Shown.Stand(rect);
}

inline auto __cdecl Draw(const D2RL::PluginContext* context, const Ov::Frame* frame, void*) noexcept -> Ov::FrameResult {
	if (FontState.load() == 0) {
		const Ov::FontDescription f {Ov::FontDescriptionSize, Ov::FontFlags::None, Ov::FontSource::ResourceFile, 0, "data/hd/ui/fonts/exocetblizzardot-medium.otf"};
		if (Use.overlay->createFont(context, &f, &Font) != Ov::Result::Success) Font = Ov::InvalidFontHandle;
		FontState.store(Font != Ov::InvalidFontHandle ? 1 : 2);
	}
	const std::uint64_t until = Until.load(), now = Clock();
	if (until == 0 || now >= until || Font == Ov::InvalidFontHandle) return Ov::FrameResult::Nothing;
	if (!Looking.exchange(true) && Use.threads->runOnUiThread(context, LookAgain, nullptr) != D2RL::Threads::Result::Success) Looking.store(false);
	try {
		Notice n;
		{
			const std::lock_guard<std::mutex> hold(Lock);
			const float button = Shown.bottom - Shown.top;
			if (!Shown.still) Shown.tip = std::max(Shown.tip, 0.85f * button * static_cast<float>(SkLargeFont::FreePercent.load()) / 100);   // the height of a tooltip with one line
			float l = 0, top = 0, r = 0, b = 0;   // the real one, when it is the button's: it ends at the button and is not high
			const bool tip = Use.tip != nullptr && Use.tip(l, top, r, b) && l <= Shown.x && r >= Shown.x;
			if (tip && Shown.still && until - now + TipMs > ShowMs) {
				Shown.tip   = std::max(Shown.tip, Shown.top - top);
				Shown.under = std::max(Shown.under, b - Shown.top);
			}
			if (tip && !Shown.still && std::fabs(b - Shown.top) < button / 2 && b - top < 2 * button) Shown.tip = std::max(Shown.tip, Shown.top - top);
			n = Shown;
		}
		const float px = frame->screenHeight / 1440.0f, fade = std::min(1.0f, static_cast<float>(until - now) / 400.0f);
		Ov::TextStyle st {};
		st.structSize   = Ov::TextStyleSize;
		st.size         = std::max(8.0f, std::round((n.anchored ? 28 : 32) * px * static_cast<float>(SkLargeFont::FreePercent.load()) / 100));
		st.alignment    = Ov::TextAlignment::Center;
		st.color        = SkDraw::Rgba(232, 214, 170, fade);
		st.outlineColor = SkDraw::Rgba(0, 0, 0, 0.9f * fade);
		st.outlineWidth = std::max(1.0f, 1.4f * px);
		const float line = std::round(st.size * 1.35f), pad = std::round(10 * px), gap = std::round(8 * px);
		float wide = 0;
		for (const auto& text : n.lines) {
			Ov::Rect box {};
			if (Use.overlay->measureStyledText(context, Font, text.c_str(), static_cast<std::uint32_t>(text.size()), &st, &box) != Ov::Result::Success) return Ov::FrameResult::Nothing;
			wide = std::max(wide, box.right - box.left);
		}
		wide += 2 * pad;
		const float high = line * static_cast<float>(n.lines.size()) + 2 * pad;
		const float x = n.anchored ? n.x : frame->screenWidth / 2;
		float t = n.anchored ? n.top - n.tip - gap - high : (Pad.load() ? 4 : 44) * px;   // below the X of the stash; above the tabs of a controller's window
		if (n.anchored && t < 0) t = n.bottom + gap;   // no room above the button
		if (n.still) {
			const float item = 44 * px;   // the pointer and most of the item stay free
			t = n.top + std::max(item, n.under + gap);
			if (t + high > frame->screenHeight - gap) t = n.top - std::max(item, n.tip + gap) - high;
			if (t < 0) t = n.top + item;   // a tooltip as high as the screen
		}
		const float l = std::round(std::clamp(x - wide / 2, gap, std::max(gap, frame->screenWidth - wide - gap)));
		t = std::round(std::clamp(t, 0.0f, std::max(0.0f, frame->screenHeight - high)));
		const SkDraw::Canvas k {context, Use.overlay, frame->canvas};
		SkDraw::Fill(k, l, t, l + wide, t + high, SkDraw::Rgba(12, 10, 8, 0.9f * fade));
		SkDraw::Frame(k, l, t, l + wide, t + high, SkDraw::Rgba(120, 98, 58, fade), std::max(1.0f, px));
		for (std::size_t i = 0; i < n.lines.size(); ++i) {
			const Ov::Point at {l + wide / 2, t + pad + line * static_cast<float>(i) + (line - st.size) / 2};
			(void)Use.overlay->drawStyledText(context, frame->canvas, Font, n.lines[i].c_str(), static_cast<std::uint32_t>(n.lines[i].size()), &at, &st);
		}
		return Ov::FrameResult::Drawn;
	} catch (...) {
		return Ov::FrameResult::Nothing;
	}
}

inline auto Init(const Host& host) noexcept -> bool {
	Use = host;
	if (Use.panels == nullptr || Use.threads == nullptr || Use.game == nullptr || Use.place == nullptr || Use.context->QueryService(&Use.overlay) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasOverlayServiceField(Use.overlay, D2RL::OverlayServiceDrawTrianglesFieldEnd)) return false;
	const Ov::FrameListenerRegistration draw {.structSize = Ov::FrameListenerRegistrationSize, .flags = 0, .priority = 2, .reserved = 0,
		.phase = Ov::Phase::AfterGameUi, .minIntervalMs = 0, .callback = Draw, .userData = nullptr};
	if (Use.overlay->registerFrameListener(Use.context, &draw, &Listener) == Ov::Result::Success) return true;
	Listener = Ov::InvalidListenerHandle;
	return false;
}

inline void Unload() noexcept {   // the loader does the same for a plugin that has no moment for it
	if (Listener != Ov::InvalidListenerHandle) (void)Use.overlay->unregisterListener(Use.context, Listener);
	if (Font != Ov::InvalidFontHandle) (void)Use.overlay->releaseFont(Use.context, Font);
	Listener = Ov::InvalidListenerHandle;
	Font     = Ov::InvalidFontHandle;
}

inline auto Show(const std::string& text, const Ov::Point* at = nullptr, bool always = false) noexcept -> bool {
	if (Listener == Ov::InvalidListenerHandle || FontState.load() != 1) return false;
	try {
		std::uint64_t game = 0;
		const bool covered = ChatCovered();
		if (!Use.game(game) || (!always && !covered)) return false;
		SkLargeFont::Refresh(Use.context, Use.overlay);
		Notice n;
		n.lines = Sentences(text);
		D2RL::Widgets::ScreenRect rect {};
		if (at != nullptr) rect = {at->x, at->y, 0, 0};
		n.still    = at != nullptr;
		n.always   = always;
		n.anchored = n.still || Use.place(rect);
		n.Stand(rect);
		Game = game;
		{
			const std::lock_guard<std::mutex> hold(Lock);
			Shown = std::move(n);
		}
		Until.store(Clock() + ShowMs);
		return true;
	} catch (...) {
		return false;
	}
}

}  // namespace SkNotice
