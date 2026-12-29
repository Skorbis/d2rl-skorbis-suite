// Skorbis UI Bundle - the colour of a search (Stash Navigation, Advanced Stats). Orange, blue and purple are text boxes of the data mod. Any other colour is
// written with letters that are pictures (a text box can not change its colour: it shows the game's colour codes as text). Large Font Mode makes the text
// in our windows 6 % larger, the pictures stay and stand that much further apart (SkLetterStep).
#pragma once
#include <string>

#include "bundle.h"
#include "large_font.h"
#include "settings_model.h"

struct SearchColour {
	SkModel::Colour rgb {130, 197, 255};
	SkorbisColour   kind = ColourBlue;
	[[nodiscard]] auto Own() const -> bool { return kind == ColourOwn; }
	[[nodiscard]] auto Box() const -> std::size_t { return Own() ? 0U : static_cast<std::size_t>(kind); }   // the text boxes to use
};
inline auto ReadSearchColour(const char* section) -> SearchColour {
	SearchColour c;
	c.rgb = SkModel::RgbOr(SkorbisCfg(section, "highlight", "130,197,255"), "130,197,255");
	const std::string v = SkModel::RgbText(c.rgb);
	c.kind = v == SkModel::OldName("orange") ? ColourOrange : v == SkModel::OldName("blue") ? ColourBlue : v == SkModel::OldName("purple") ? ColourPurple : ColourOwn;
	return c;
}
inline auto SkLetterStep(int pt) -> float { return static_cast<float>(SkLargeFont::Pt(pt)) / static_cast<float>(pt); }
// straight lines and areas from pictures: a picture is never stretched, so the largest piece that fits stands as often as needed and the last one ends flush
template <class Put> void SkPieces(int x, int w, Put&& put) {
	int size = 512;
	while (size > 4 && size > w) size /= 2;
	for (int at = 0; at < w; at += size) put(x + (at + size > w && w >= size ? w - size : at), size);
}
