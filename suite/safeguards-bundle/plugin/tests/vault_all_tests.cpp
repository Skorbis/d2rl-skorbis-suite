// Offline tests of ../src/vault_all.h: which one is next, what is not tried, and what is said at the end. The items themselves: tools/test_vault_rescue.cpp.
#include "../src/vault_all.h"

#include <cstdio>
#include <random>
#include <set>

int main() {
	using namespace VaultAll;
	int checked = 0, failed = 0;
	const auto check = [&](bool good, const char* what) { ++checked; if (!good) { ++failed; std::printf("FAILED %s\n", what); } };
	const auto All   = [](std::uint32_t) { return true; };
	const auto play  = [&](Run& run, const auto& answer) { std::vector<std::uint32_t> asked; while (const auto id = run.Next(All)) { asked.push_back(id); run.Answer(answer(id), "because " + std::to_string(id)); } return asked; };
	{
		Run run;
		check(!run.On() && run.Next(All) == 0 && run.Text().empty(), "nothing");
		run.Start({{1, 2, 4}, {2, 2, 3}, {3, 2, 3}, {4, 2, 4}, {5, 1, 1}});
		check(play(run, [](std::uint32_t id) { return id == 2 ? Went::NoRoom : Went::Taken; }) == std::vector<std::uint32_t> {1, 2, 5}, "as large as one without room: not tried");
		check(!run.On() && run.Text() == "2 items taken out. No room for 3 more, they stay in the vault.", "its text");
	}
	{
		Run run;
		run.Start({{1, 1, 1}, {9, 0, 0}});
		check(run.Next(All) == 1 && run.Next(All) == 1 && run.Waits(1) && !run.Waits(0), "never two at once");
		run.Start({{7, 1, 1}});
		check(run.Next(All) == 1, "a second start changes nothing");
		run.Answer(Went::NoRoom, "x");
		check(run.Next(All) == 9, "gold needs no room");
		run.Answer(Went::Taken, "50 gold taken out");
		check(run.Next(All) == 0 && run.Text() == "No room for 1 item, it stays in the vault. 50 gold taken out.", "one item, no room, and the gold");
		run.Start({{9, 0, 0}});
		check(run.Next(All) == 9, "again"); run.Answer(Went::Taken, "you can not carry more gold");
		check(run.Text() == "You can not carry more gold.", "only gold: its own answer");
	}
	{
		Run run;
		run.Start({{1, 1, 1}, {2, 1, 1}, {3, 1, 1}});
		check(play(run, [](std::uint32_t id) { return id == 2 ? Went::Stop : Went::Taken; }).size() == 2 && run.Text() == "1 item taken out. 2 items left in the vault: because 2.", "stop");
	}
	{   // while it runs, items further down are clicked by hand: they are out, so nobody asks for them and nobody counts them as left
		Run run;
		std::set<std::uint32_t> out;
		const auto here = [&](std::uint32_t id) { return out.count(id) == 0; };
		run.Start({{1, 1, 1}, {2, 1, 1}, {3, 1, 1}, {4, 1, 1}});
		check(run.Next(here) == 1, "the first");
		out = {1, 3};
		run.Answer(Went::Taken, "x");
		check(run.Next(here) == 2, "the second"); run.Answer(Went::Taken, "x");
		check(run.Next(here) == 4, "the third is out already: the fourth"); run.Answer(Went::Taken, "x");
		check(run.Next(here) == 0 && !run.On() && run.Text() == "All 3 items taken out.", "three were taken here, none is left");
		run = {};
		run.Start({{1, 1, 1}, {2, 1, 1}, {3, 1, 1}});
		out = {2, 3};
		check(run.Next(here) == 1, "one"); run.Answer(Went::NoRoom, "x");
		check(run.Next(here) == 0 && !run.On() && run.Text() == "No room for 1 item, it stays in the vault.", "the last ones are out already");
		run = {};
		run.Start({{2, 1, 1}, {3, 1, 1}});
		check(run.On() && run.Next(here) == 0 && !run.On() && run.Text().empty(), "all are out already: nothing to say");
	}
	{
		Run run;
		run.Start({{9, 0, 0}});
		check(run.OnlyGold(), "only gold");
		run = {};
		run.Start({{1, 1, 1}, {9, 0, 0}});
		check(!run.OnlyGold(), "gold and an item");
	}
	std::mt19937 rng(7);
	for (int round = 0; round < 20000; ++round) {   // every one is asked at most once, and the numbers in the text are right
		Run                        run;
		std::vector<One>           list;
		std::set<std::uint32_t>    seen;
		for (std::uint32_t i = rng() % 9; i > 0; --i) list.push_back({i, static_cast<int>(1 + rng() % 2), static_cast<int>(1 + rng() % 4)});
		run.Start(list);
		int  taken = 0;
		bool twice = false;
		while (const auto id = run.Next(All)) {
			twice = twice || !seen.insert(id).second;
			const auto went = static_cast<Went>(rng() % 12 == 0 ? 3 : rng() % 3);
			taken += went == Went::Taken;
			run.Answer(went, "x");
		}
		const auto text = run.Text();
		const bool all  = taken == static_cast<int>(list.size());
		check(!twice && !run.On(), "once each, and it ends");
		check(list.empty() ? text.empty() : text.find(all ? "taken out." : taken > 0 ? std::to_string(taken) + " item" : "o") != std::string::npos, "the number that came");
	}
	std::printf("%d checks, %d failed\n", checked, failed);
	return failed == 0 ? 0 : 1;
}
