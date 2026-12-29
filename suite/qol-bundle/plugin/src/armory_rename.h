// Skorbis QoL Bundle - name and colour of a build's tab: the colour window of the stash page notes and of Options > Extensions
// (shared/plugin/colour_window.h) with a field for the name. Parts and places: mod.js armoryWindow(). UI thread only.
#pragma once

#include "armory_view.h"
#include "colour_window.h"

#include <algorithm>
#include <string>

namespace Armory {

constexpr std::int32_t UsualColour = 0xC7B377;   // the gold of the game's texts: a tab without a colour of its own

class RenameWindow {
public:
	static constexpr int X = 345, Y = 236;
	int         build = -1;       // -1 = closed
	bool        saves = false;    // a new build: it is saved with this name
	std::string text;

	[[nodiscard]] auto Open() const -> bool { return build >= 0; }
	// The panel is there again. The first time every part is where the layout has it; later it can still be where the last window was.
	template <class F> void Lookup(const D2RL::PluginContext* context, const D2RL::WidgetService* service, F&& find) {
		build = -1;
		pick_.Lookup(context, service, find);
		if (!known_) { at_ = pick_.at; away_ = pick_.away; known_ = pick_.There(); return; }
		pick_.at    = at_;
		pick_.away  = away_;
		pick_.shown = true;
		pick_.Place(false, 0, Y);
	}
	void Start(int which, bool saving, std::string name, std::int32_t colour) {
		if (!pick_.There()) return;
		build = which;
		saves = saving;
		text  = std::move(name);
		if (colour < 0) colour = UsualColour;
		pick_.Start({colour >> 16 & 255, colour >> 8 & 255, colour & 255});
		pick_.Place(true, X, Y);
		pick_.Text(SkColour::Title, "Build " + std::to_string(which + 1));
	}
	void Close() { build = -1; pick_.Place(false, 0, Y); }
	[[nodiscard]] auto Colour() const -> std::int32_t { const auto c = pick_.now.r << 16 | pick_.now.g << 8 | pick_.now.b; return c == UsualColour ? -1 : c; }
	[[nodiscard]] static auto Over(float x, float y) -> bool { return x >= X && y >= Y && x < X + SkColour::Width && y < Y + SkColour::Height; }

	enum class Button { None, Cancel, Save };
	auto Press(float x, float y) -> Button {
		switch (pick_.Press(x - X, y - Y)) {
		case 0:   // Clear: nothing is lost yet, the window stays
			text.clear();
			pick_.now = {UsualColour >> 16 & 255, UsualColour >> 8 & 255, UsualColour & 255};
			pick_.Paint();
			return Button::None;
		case 1:  return Button::Cancel;
		case 2:  return Button::Save;
		default: return Button::None;
		}
	}
	void Release() { pick_.drag = -1; }
	void Hover(float x, float y) { pick_.Hover(x - X, y - Y); }
	void Wheel(float x, float y, int down) { pick_.Wheel(x - X, y - Y, down); }
	void Next() { pick_.Field(pick_.field >= 2 ? -1 : pick_.field + 1); }   // the name, R, G, B, the name
	void Type(int character) {                                              // 0 = backspace
		if (pick_.field >= 0) pick_.Type(character);
		else if (character == 0) { if (!text.empty()) text.pop_back(); }
		else if (character >= 32 && character < 127 && text.size() < MostName) text.push_back(static_cast<char>(character));
	}
	void Draw(Screen& s) {   // the name; everything else is the colour window's own work
		const bool on = Open();
		if (on) {
			const Box field = {X + 502, Y + 384, 522, 70};
			s.Place("SkaNameL", X + 502, Y + 338, 300, 42);
			s.Place("SkaNameF", field.x, field.y, field.width, field.height);
			const auto c = pick_.now.r << 16 | pick_.now.g << 8 | pick_.now.b;
			const int   room  = field.width - 40, size = Wide(text, 26) < 480 ? 26 : 21;
			std::string shown = pick_.field < 0 ? text + "_" : Fit(text, room, size);
			while (shown.size() > 1 && Wide(shown, size) > room) shown.erase(0, 1);   // while typing the end is what counts
			used_ = WriteLetters(s, "SkaR", 0, static_cast<int>(MostName) + 1, shown, size, c, {field.x + 20, field.y, room, field.height}, false);
		} else {
			s.Show("SkaNameL", false);
			s.Show("SkaNameF", false);
			used_ = 0;
		}
		for (int i = used_; i <= static_cast<int>(MostName); ++i) s.Show("SkaR" + std::to_string(i), false);
	}

private:
	SkColour::Window                                pick_;
	std::array<D2RL::Widgets::Rect, SkColour::Count> at_ {};
	int                                             away_ = -6000, used_ = 0;
	bool                                            known_ = false;
};

}  // namespace Armory
