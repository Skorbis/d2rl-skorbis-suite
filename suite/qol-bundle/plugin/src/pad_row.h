// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// With a controller: the row Stash / Armory / Vault in the title bar over the stash, and the game's frame round the windows Armory (QoL Bundle) and Vault
// (Safeguards Bundle) when they stand there without one. The View button goes on to the next window, that is up to the two bundles.
//
// The parts hang on the game's own frame, the panel ControllerOverlay (data mod: shared/d2rmm/stash_row.js), far outside the screen until they are moved in. The
// game opens that frame for its own windows and for the tabs of the loader only, so for a window of ours it is opened with a message of the game's own kind. It does not
// go by itself then: who opened it closes it. SDK only. UI thread.
//
// A path has ONE handle for the whole plugin, so nothing is given back here.
#pragma once

#include <D2RLPlugin/context.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/widgets.h>

#include <array>
#include <cstdint>

namespace SkPadRow {

enum Tab : unsigned { Stash = 0, Armory = 1, Vault = 2, Tabs = 3 };
enum class Right { Game, Inventory, Pages };                // the title over the right half; Game = the game writes it
constexpr auto Bit(Tab tab) noexcept -> unsigned { return 1U << tab; }
// the window after this one, of those that are there
constexpr auto Next(Tab now, unsigned there) noexcept -> Tab {
	for (unsigned i = 1; i < Tabs; ++i) if (const auto to = static_cast<Tab>((now + i) % Tabs); (there & Bit(to)) != 0) return to;
	return now;
}

inline constexpr int Away = -6000, Wide = 390, TitleX = 84, TitleWide = 1305, RightX = 1491, SignWide = 80;   // the frame is 2880 wide; the left title bar begins at TitleX
constexpr auto Count(unsigned there) noexcept -> int { int n = 0; for (unsigned i = 0; i < Tabs; ++i) n += (there >> i & 1) != 0 ? 1 : 0; return n; }
constexpr auto PlaceOf(Tab tab, unsigned there) noexcept -> int {   // x of a tab; Away = not there
	if ((there & Bit(tab)) == 0) return Away;
	int before = 0;
	for (unsigned i = 0; i < static_cast<unsigned>(tab); ++i) before += (there >> i & 1) != 0 ? 1 : 0;
	return TitleX + (TitleWide - Count(there) * Wide) / 2 + before * Wide;
}
static_assert(PlaceOf(Stash, 7) == 151 && PlaceOf(Vault, 7) == 931 && PlaceOf(Vault, 4) == 541 && PlaceOf(Armory, 5) == Away && Next(Stash, 7) == Armory && Next(Stash, 5) == Vault && Next(Vault, 5) == Stash && Next(Vault, 4) == Vault);

class Row {
public:
	void Init(const D2RL::PluginContext* context, const D2RL::WidgetService* service) noexcept { context_ = context; widgets_ = service; }

	// The game's frame is on the screen.
	[[nodiscard]] auto Framed() const noexcept -> bool {
		WH root = D2RL::Widgets::InvalidHandle, back = D2RL::Widgets::InvalidHandle;
		return Root(&root) && Shown(root) && widgets_->findWidget(context_, root, "Background", &back) == WR::Success && Shown(back);
	}
	// The data mod brought the parts. Asked only while the frame is there: before the first time the game has not made it.
	[[nodiscard]] auto Ready() const noexcept -> bool {
		WH root = D2RL::Widgets::InvalidHandle, row = D2RL::Widgets::InvalidHandle;
		return Root(&root) && widgets_->findWidget(context_, root, "SkrRow", &row) == WR::Success;
	}
	[[nodiscard]] auto Usable() const noexcept -> bool { WH root = D2RL::Widgets::InvalidHandle; return Root(&root); }   // the game has made its frame
	void Frame(bool on) const noexcept {
		D2RL::Widgets::UiAction action {};
		action.structSize = D2RL::Widgets::UiActionSize;
		action.target     = "PanelManager";
		action.command    = on ? "OpenPanel" : "ClosePanel";
		action.text       = "ControllerOverlay";
		(void)widgets_->dispatchUiAction(context_, &action);
	}
	// there = the windows with a tab. One alone has no tabs beside it and no sign. The plate for two windows is only ours to show round a window of ours.
	void Draw(Tab now, unsigned there, Right right) noexcept {
		if (!Ready()) return;
		Move("SkrPlate", right == Right::Game ? Away : 0);
		for (unsigned i = 0; i < Tabs; ++i) {
			const auto tab = static_cast<Tab>(i);
			const int  x   = PlaceOf(tab, there);
			Move(TabName[i], x);
			Move(DimName[i], tab == now ? Away : x);
			Move(LitName[i], tab == now ? x : Away);
		}
		Move("SkrTabOn", PlaceOf(now, there));
		int first = Away;
		for (unsigned i = Tabs; i-- > 0;) if (const int x = PlaceOf(static_cast<Tab>(i), there); x != Away) first = x;
		if (Count(there) > 1) Sign();
		Move("SkrView", Count(there) < 2 ? Away : first - SignWide + 4);
		Move("SkrRightI", right == Right::Inventory ? RightX : Away);
		Move("SkrRightP", right == Right::Pages ? RightX : Away);
		Move("SkrRow", 0);
		shown_ = true;
	}
	void Hide() noexcept {
		if (!shown_) return;
		shown_ = false;
		Move("SkrRow", Away);
		Move("SkrPlate", Away);
	}

private:
	using WH = D2RL::Widgets::WidgetHandle;
	using WR = D2RL::Widgets::Result;
	static constexpr std::array<const char*, Tabs> TabName {"SkrTabS", "SkrTabA", "SkrTabV"}, DimName {"SkrDimS", "SkrDimA", "SkrDimV"}, LitName {"SkrLitS", "SkrLitA", "SkrLitV"};

	auto Root(WH* root) const noexcept -> bool { return widgets_ != nullptr && widgets_->findPanel(context_, "ControllerOverlay", root) == WR::Success; }
	auto Shown(WH handle) const noexcept -> bool {
		D2RL::Widgets::State state {};
		return widgets_->getWidgetState(context_, handle, &state) == WR::Success && state.visible;
	}
	void Sign() const noexcept {   // the View button of this controller
		WH            root = D2RL::Widgets::InvalidHandle, part = D2RL::Widgets::InvalidHandle;
		char          text[128] {};
		std::uint32_t need = 0;
		if (!D2RL::HasWidgetServiceField(widgets_, D2RL::WidgetServiceGetGlyphTextFieldEnd) || widgets_->getGlyphText(context_, D2RL::Input::ControllerButton::Select, text, sizeof(text), &need) != WR::Success || text[0] == 0) return;
		if (Root(&root) && widgets_->findWidget(context_, root, "SkrView", &part) == WR::Success) (void)widgets_->setText(context_, part, text);
	}
	void Move(const char* name, int x) const noexcept {   // the other bundle moves the same parts, so the place is always read
		WH root = D2RL::Widgets::InvalidHandle, part = D2RL::Widgets::InvalidHandle;
		D2RL::Widgets::Rect at {};
		if (!Root(&root) || widgets_->findWidget(context_, root, name, &part) != WR::Success || widgets_->getWidgetRect(context_, part, &at) != WR::Success || at.x == x) return;
		at.x = x;
		(void)widgets_->setWidgetRect(context_, part, &at);
	}

	const D2RL::PluginContext* context_ = nullptr;
	const D2RL::WidgetService* widgets_ = nullptr;
	bool                       shown_   = false;
};

}  // namespace SkPadRow
