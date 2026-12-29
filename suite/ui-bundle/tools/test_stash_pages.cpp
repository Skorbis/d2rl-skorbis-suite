// Checks plugin/src/stash_pages.h without the game: cl /std:c++20 /EHsc /W4 /I..\plugin\src test_stash_pages.cpp && test_stash_pages
#include "stash_pages.h"

#include <cstdio>

static int Wrong = 0;
static void Check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "BAD ", what); Wrong += ok ? 0 : 1; }

// turns until the jump is there; the game goes round or stands still at the ends
static auto Turns(int from, int to, int pages, bool goesRound, int known) -> int {
	int here = from, n = 0;
	while (here != to && n < 5000) {
		const int way = StashPages::Way(here, to, pages, known), next = here + way;
		++n;
		if (next >= 1 && next <= pages) { here = next; continue; }
		if (goesRound) { here = next < 1 ? pages : 1; known = 1; }
		else known = 0;
	}
	return n;
}

int main() {
	bool there = true, shortest = true, stuck = true;
	for (const int pages : {1, 2, 3, 5, 99, 200, 999, 1000}) for (int a = 1; a <= pages; a += pages > 200 ? 37 : 1) for (int b = 1; b <= pages; b += pages > 200 ? 41 : 1) {
		const int d = std::abs(a - b), best = pages < 3 ? d : (std::min)(d, pages - d);
		shortest = shortest && Turns(a, b, pages, true, 1) == best;
		there = there && Turns(a, b, pages, true, -1) <= d;
		stuck = stuck && Turns(a, b, pages, false, -1) <= d + 2 * StashPages::NearEnd + 1;
	}
	Check(shortest, "round is known: always the shortest way");
	Check(there, "round is not known: never longer than straight");
	Check(stuck, "the game does not go round: found out near the end, then straight");
	Check(Turns(1, 999, 999, true, -1) == 1, "page 1 to 999 = one turn");
	bool count = true, inside = true;
	const auto counted = [&](int n) {
		int asked = 0;
		const int got = StashPages::Count([&](int k) { ++asked; inside = inside && k >= 0 && k < StashPages::Most; return k < n; });
		return got == (std::min)(n, StashPages::Most) && asked <= 24;
	};
	for (int n = 0; n <= 1100; ++n) count = count && counted(n);
	Check(count, "0 to 1100 pages counted (1000 are the most), at most 24 questions");
	Check(counted(512) && counted(513) && counted(999) && counted(1000), "512, 513, 999 and 1000 pages");
	Check(inside, "never asks for a page above the most");
	bool every = true, back = true;
	for (const int most : {1, 10, 322, 330}) {
		const StashPages::Bar b {0, 10, 256, 1707, 48, most};
		int last = -1;
		for (float y = 200; y < 1800; y += 1.5f) { const int p = StashPages::PosAt(b, y); every = every && p - last <= 1 && p >= last; last = p; }
		every = every && last == most;
		for (int p = 0; p <= most; ++p) back = back && StashPages::PosAt(b, static_cast<float>(StashPages::Knob(b, p)) + 0.5f) == p;
	}
	Check(every, "the knob reaches every row");
	Check(back, "place of the knob and position fit together");
	std::printf("%d wrong\n", Wrong);
	return Wrong;
}
