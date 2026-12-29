// Checks plugin/src/stash_pad_move.h without the game: cl /nologo /EHsc /std:c++20 test_stash_pad.cpp && test_stash_pad.exe
#include "../plugin/src/stash_pad_move.h"

#include <cstdio>
#include <set>

using namespace StashPad;

int bad = 0;
void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "ok " : "BAD", what);
	if (!ok) ++bad;
}

// letters as in stash_pad.inc, `bottom` = where they end
void Letters(std::vector<Spot>& all, int bottom) {
	for (int i = 0; i < 40; ++i) {
		const int l = 875 - 440 + 15 + i % 10 * 85, t = bottom - 300 + 14 + i / 10 * 57;
		all.push_back({l, t, l + 80, t + 52, Letter, i});
	}
}
// everything is reached from the spot `from`, and from everything there is a way back
auto Reached(const std::vector<Spot>& all, const Spot* from) -> std::size_t {
	std::set<const Spot*> seen {from};
	std::vector<const Spot*> todo {from};
	while (!todo.empty()) {
		const Spot* s = todo.back();
		todo.pop_back();
		for (int way : {Up, Down, Left, Right}) if (const Spot* n = Next(all, *s, way); n != nullptr && seen.insert(n).second) todo.push_back(n);
	}
	return seen.size();
}
auto AllWays(const std::vector<Spot>& all) -> bool {
	for (const auto& s : all) if (Reached(all, &s) != all.size()) return false;
	return true;
}

int main() {
	std::vector<Spot> letters;
	Letters(letters, 1325);
	Check(AllWays(letters), "letters: every one from every one");
	const Spot* g = At(letters, 835, 1325 - 300 + 14 + 2 * 57 + 26);
	Check(g != nullptr && g->arg == 24, "the first letter is G");
	Check(Next(letters, letters[0], Left) == nullptr && Next(letters, letters[9], Right) == nullptr, "the ends of a row are ends");
	Check(Next(letters, letters[3], Down) == &letters[13] && Next(letters, letters[35], Up) == &letters[25], "up and down keep the column");

	for (int rows : {1, 2, 7, 14}) {   // results over the letters, headings in between
		std::vector<Spot> all = letters;
		int y = 1015 - 8;
		for (int i = 0; i < rows; ++i) {
			y -= 51;
			all.push_back({435, y, 1315, y + 51, i % 3 == 0 ? 3 : 0, i});
			if (i % 4 == 3) y -= 42;
		}
		char what[64];
		std::snprintf(what, sizeof(what), "%d results: every spot from every one", rows);
		Check(AllWays(all), what);
		bool lowest = true, stay = true;
		for (int k = 0; k < 10; ++k) lowest = lowest && Next(all, all[static_cast<std::size_t>(k)], Up) == &all[40];
		for (std::size_t k = 40; k < all.size(); ++k) stay = stay && Next(all, all[k], Left) == nullptr && Next(all, all[k], Right) == nullptr;
		Check(lowest, "  from the top letters up to the lowest result");
		Check(stay, "  left and right stay in the row");
		Check(Next(all, all[40], Down) != nullptr && Next(all, all[40], Down)->kind == Letter && Next(all, all[40], Down)->arg < 10, "  down from the lowest result to the top letters");
	}
	for (int cells : {1, 3, 4, 6, 16}) {   // page cells 4 x 4 over the letters
		std::vector<Spot> all = letters;
		const int lines = (cells + 3) / 4, top = 1015 - 10 - (lines * 118 - 6);
		for (int i = 0; i < cells; ++i) all.push_back({435 + 15 + i % 4 * 214, top + i / 4 * 118, 435 + 15 + i % 4 * 214 + 208, top + i / 4 * 118 + 112, 2, i + 1});
		char what[64];
		std::snprintf(what, sizeof(what), "%d page cells: every spot from every one", cells);
		Check(AllWays(all), what);
	}
	const std::vector<Spot> none;
	Check(Closest(none, 5, 5) == nullptr && At(none, 5, 5) == nullptr, "nothing there");
	std::printf(bad == 0 ? "all ok\n" : "%d BAD\n", bad);
	return bad == 0 ? 0 : 1;
}
