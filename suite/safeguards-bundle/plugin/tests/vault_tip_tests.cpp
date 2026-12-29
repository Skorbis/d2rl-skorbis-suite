// Offline tests of ../src/vault_tip.h: which lines of a kept tooltip are needs, and their colour for the character of now.
#include "../src/vault_tip.h"

#include <array>
#include <cstdio>

int main() {
	using namespace VaultTip;
	int checked = 0, failed = 0;
	const auto check = [&](bool good, const char* what) { ++checked; if (!good) { ++failed; std::printf("%s\n", what); } };
	const std::array<Rule, 3> strong {{{"Required Strength: %d", true, 213}, {"Required Dexterity: %d", true, 25}, {"Required Level: %d", true, 99}}};
	auto weak = strong;
	weak[0].have = 10;
	auto unknown = strong;
	for (auto& rule : unknown) rule.known = false;
	check(Colour("Required Strength: 48", strong) == 0, "Crescent Moon with 213 strength");
	check(Colour("Required Strength: 48", weak) == 1, "Crescent Moon with free points");
	check(Colour("Required Strength: 213", strong) == 0 && Colour("Required Strength: 214", strong) == 1, "the edge");
	check(Colour("Required Dexterity: 26", strong) == 1 && Colour("Required Level: 47", strong) == 0, "dexterity, level");
	check(Colour("Required Strength: 48", unknown) == 0, "not known what he has: neutral");
	for (const char* other : {"Durability: 0 of 100", "Unidentified", "(Paladin Only)", "Required Strength: ", "Required Strength: 48 (x)", "+10 to Strength", ""}) check(Colour(other, weak) == -1, other);
	// other languages: a word behind the number, a space that can not break, no Latin letters
	const std::array<Rule, 2> words {{{"\xD0\xA2\xD1\x80\xD0\xB5\xD0\xB1: %d-\xD0\xB9", true, 50}, {"\xE9\x9C\x80\xE8\xA6\x81\xEF\xBC\x9A%d", true, 50}}};
	check(Colour("\xD0\xA2\xD1\x80\xD0\xB5\xD0\xB1: 47-\xD0\xB9", words) == 0 && Colour("\xD0\xA2\xD1\x80\xD0\xB5\xD0\xB1: 51-\xD0\xB9", words) == 1, "a word behind the number");
	check(Colour("\xE9\x9C\x80\xE8\xA6\x81\xEF\xBC\x9A" "51", words) == 1, "no space");
	// no words from the game: every line keeps its colour
	const std::array<Rule, 1> none {{{"", true, 1}}};
	check(Colour("Required Strength: 48", none) == -1, "no pattern");
	std::printf("%d checks, %d failed\n", checked, failed);
	return failed == 0 ? 0 : 1;
}
