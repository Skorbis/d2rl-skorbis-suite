// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// The colour window: the palette on the left (the name of the colour under the pointer below it), an own colour with three sliders or numbers on the
// right, three buttons. Options > Extensions (Safeguards Bundle, options_colour.inc) and the page notes of the stash (UI Bundle, stash_search.cpp).
// The widgets "Cp..." come from the data mod of the bundle and wait far away from their panel: a hidden widget still takes the clicks of what is
// under it. The picture CpBg is the corner everything counts from. A part the layout does not have is left out (before / now in the stash).
// Art: suite/safeguards-bundle/tools/gen_extensions_art.py. UI thread only; x and y are units from the corner of the window.
#pragma once
#include "settings_model.h"
#include "widget_tint.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace SkColour {

using WH = D2RL::Widgets::WidgetHandle;
constexpr WH  None = D2RL::Widgets::InvalidHandle;
constexpr int Width = 1060, Height = 560;
constexpr int Cell = 44, Pitch = 52, GridX = 34, GridY[2] = {130, 328};                                   // the two palettes (= gen_extensions_art.py)
constexpr int BarX = 566, BarW = 340, BarY = 163, BarStep = 66, NumX = 940, NumW = 98;                   // the sliders, the middle of the first; number boxes
constexpr int ButtonX = 500, ButtonY = 490, ButtonPitch = 180, ButtonW = 166, ButtonH = 46;

enum Part : std::size_t { Bg, Title, Game, More, Own, Name, Letter, Base = Letter + 3, Ramp = Base + 3, Knob = Ramp + 3, Num = Knob + 3, OldT = Num + 3, NowT, Old, Now,
	Light, Button, Sel = Button + 3, Hov, Count };
constexpr const char* Names[Count] = {"CpBg", "CpTitle", "CpGame", "CpMore", "CpOwn", "CpName", "CpCh0", "CpCh1", "CpCh2", "CpBase0", "CpBase1", "CpBase2", "CpRamp0", "CpRamp1",
	"CpRamp2", "CpKnob0", "CpKnob1", "CpKnob2", "CpNum0", "CpNum1", "CpNum2", "CpOldT", "CpNowT", "CpOld", "CpNow", "CpBtnHi", "CpBtn0", "CpBtn1", "CpBtn2", "CpSel", "CpHov"};

struct Window {
	const D2RL::PluginContext*  context = nullptr;
	const D2RL::WidgetService*  service = nullptr;
	std::array<WH, Count>       w {};
	std::array<D2RL::Widgets::Rect, Count> at {};     // from the layout, counted from the corner
	int                         x = 0, y = 0, away = -6000;   // the corner in its panel
	bool                        shown = false;
	SkModel::Colour             old, now;
	int                         field = -1, drag = -1, hover = -1, button = -1;   // the number that is typed, the slider that is dragged, the colour and the button under the pointer
	std::string                 typed;

	template <class F> void Lookup(const D2RL::PluginContext* c, const D2RL::WidgetService* s, F&& find) {
		*this = Window {};
		context = c;
		service = s;
		for (std::size_t i = 0; i < Count; ++i) {
			w[i] = find(Names[i]);
			if (w[i] != None) (void)service->getWidgetRect(context, w[i], &at[i]);
		}
		const auto corner = at[Bg];
		away = static_cast<int>(corner.x);
		for (auto& r : at) { r.x -= corner.x; r.y -= corner.y; }
	}
	[[nodiscard]] auto There() const -> bool { return w[Bg] != None; }
	void Start(const SkModel::Colour& from) {
		old = now = from;
		field = drag = hover = button = -1;
		typed.clear();
	}
	void Vis(std::size_t i, bool on) const { if (w[i] != None) (void)service->setWidgetVisible(context, w[i], on); }
	void Text(std::size_t i, const std::string& t) const { if (w[i] != None) (void)service->setText(context, w[i], t.c_str()); }
	void Move(std::size_t i, int px, int py, int pw, int ph) const {
		const D2RL::Widgets::Rect r {px, py, pw, ph};
		if (w[i] != None) (void)service->setWidgetRect(context, w[i], &r);
	}
	void Tint(std::size_t i, const SkModel::Colour& c) const { (void)SkTint(context, service, w[i], c.r, c.g, c.b); }
	static auto Of(SkModel::Colour& c, int k) -> int& { return k == 0 ? c.r : k == 1 ? c.g : c.b; }

	// closed: everything goes back to where it waits
	void Place(bool open, int px, int py) {
		if (!open && !shown) return;   // a page the game made new has them away and hidden already
		shown = open;
		x = px;
		y = py;
		for (std::size_t i = 0; i < Count; ++i) {
			Move(i, (open ? x : away) + static_cast<int>(at[i].x), y + static_cast<int>(at[i].y), static_cast<int>(at[i].width), static_cast<int>(at[i].height));
			Vis(i, open);
		}
		if (!open) return;
		Tint(Old, old);
		PaintButton();
		Paint();
	}
	void Paint() {   // everything that depends on the colour
		for (int k = 0; k < 3; ++k) {
			const auto n = static_cast<std::size_t>(k);
			SkModel::Colour from = now, to = now;
			Of(from, k) = 0;
			Of(to, k)   = 255;
			Tint(Base + n, from);
			Tint(Ramp + n, to);
			Move(Knob + n, x + BarX + (BarW * Of(now, k) + 127) / 255 - 9, y + BarY + k * BarStep - 20, 18, 40);
			Text(Num + n, field == k ? typed + "_" : std::to_string(Of(now, k)));
		}
		Tint(Now, now);
		PaintName();
	}

	auto Press(float px, float py) -> int {   // 0..2 = this button, -1 = done here
		const int keep = field;
		field = -1;
		if (const int i = CellAt(px, py); i >= 0) { now = {SkModel::Palette[i].r, SkModel::Palette[i].g, SkModel::Palette[i].b}; Paint(); return -1; }
		if (const int b = ButtonAt(px, py); b >= 0) return b;
		const int k = BarAt(py);
		if (k >= 0 && px >= NumX - 4 && px <= NumX + NumW + 4) { Field(k); return -1; }
		if (k >= 0 && px >= BarX - 34 && px < BarX - 9) Of(now, k) = (std::max)(Of(now, k) - 1, 0);
		else if (k >= 0 && px > BarX + BarW + 9 && px <= BarX + BarW + 32) Of(now, k) = (std::min)(Of(now, k) + 1, 255);
		else if (k >= 0 && px >= BarX - 9 && px <= BarX + BarW + 9) { drag = k; Slide(px); }
		else if (keep < 0) return -1;
		Paint();
		return -1;
	}
	void Hover(float px, float py) {   // the pointer moved
		if (drag >= 0) { Slide(px); Paint(); return; }
		if (const int b = ButtonAt(px, py); b != button) { button = b; PaintButton(); }
		const int i = CellAt(px, py);
		if (i == hover) return;
		hover = i;
		PaintName();
	}
	void Wheel(float px, float py, int down) {
		const int k = BarAt(py);
		if (k < 0 || px < BarX - 34 || px > NumX + NumW) return;
		field = -1;
		Of(now, k) = std::clamp(Of(now, k) - down, 0, 255);
		Paint();
	}
	void Field(int k) {   // -1 = none; a field starts empty, the colour stays until a number is typed
		field = k;
		typed.clear();
		Paint();
	}
	void Type(int character) {   // 0 = backspace
		if (field < 0) return;
		if (character == 0) { if (!typed.empty()) typed.pop_back(); }
		else if (character >= '0' && character <= '9' && typed.size() < 3) typed.push_back(static_cast<char>(character));
		if (!typed.empty()) {
			const int v = std::atoi(typed.c_str());
			Of(now, field) = (std::min)(v, 255);
			if (v > 255) typed = "255";
		}
		Paint();
	}

private:
	void Slide(float px) { Of(now, drag) = std::clamp(static_cast<int>(std::lround((px - BarX) * 255 / BarW)), 0, 255); }
	void Ring(std::size_t which, int i) const {
		const int second = i >= SkModel::PaletteGame ? 1 : 0, n = i < 0 ? 0 : i - second * SkModel::PaletteGame;
		Move(which, (i < 0 ? away : x) + GridX + n % 8 * Pitch - 5, y + GridY[second] + n / 8 * Pitch - 5, Cell + 10, Cell + 10);
		Vis(which, i >= 0);
	}
	void PaintName() const {
		const int same = SkModel::PaletteIndex(now), i = hover >= 0 ? hover : same;
		Text(Name, i >= 0 ? SkModel::Palette[i].name : "Own colour");
		Ring(Sel, same);
		Ring(Hov, hover == same ? -1 : hover);
	}
	void PaintButton() const {
		Move(Light, button < 0 ? away : x + ButtonX + button * ButtonPitch, y + ButtonY, ButtonW, ButtonH);
		Vis(Light, button >= 0);
	}
	static auto ButtonAt(float px, float py) -> int {
		if (px < ButtonX || py < ButtonY || py > ButtonY + ButtonH || px >= ButtonX + ButtonPitch * 3) return -1;
		const int in = static_cast<int>(px) - ButtonX;
		return in % ButtonPitch <= ButtonW ? in / ButtonPitch : -1;
	}
	static auto BarAt(float py) -> int {
		for (int k = 0; k < 3; ++k) if (std::fabs(py - static_cast<float>(BarY + k * BarStep)) <= 26) return k;
		return -1;
	}
	static auto CellAt(float px, float py) -> int {
		for (int g = 0; g < 2; ++g) {
			const float cx = px - GridX, cy = py - GridY[g];
			if (cx < 0 || cy < 0) continue;
			const int col = static_cast<int>(cx) / Pitch, row = static_cast<int>(cy) / Pitch, i = row * 8 + col, count = g == 0 ? SkModel::PaletteGame : SkModel::PaletteCount - SkModel::PaletteGame;
			if (col < 8 && i < count && row < 3 && cx - static_cast<float>(col * Pitch) < Cell && cy - static_cast<float>(row * Pitch) < Cell) return i + g * SkModel::PaletteGame;
		}
		return -1;
	}
};

}  // namespace SkColour
