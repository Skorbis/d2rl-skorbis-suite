// Skorbis Safeguards Bundle - the needs of an item in its tooltip. Header only, for the offline test too (tests/vault_tip_tests.cpp).
//
// The vault keeps the game's own text of an item, and that text was made when the item was read: red then means "too weak at that moment", for example while the points
// of the character were free. In the window the character of now counts, who can also be another one. So these lines get their colour anew, by the game's own words for them.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace VaultTip {

// the number in a line that the game made of "Required Strength: %d", -1 = another line. pattern = the words of the language of now; "" = not known
inline auto Need(std::string_view line, std::string_view pattern) -> std::int64_t {
	const auto at = pattern.find("%d");
	if (at == std::string_view::npos || pattern.size() < 6) return -1;
	const std::string_view before = pattern.substr(0, at), after = pattern.substr(at + 2);
	const auto trimmed = [](std::string_view text) { while (!text.empty() && text.back() == ' ') text.remove_suffix(1); return text; };   // a line has no spaces at its end
	line = trimmed(line);
	const auto end = trimmed(after);
	if (line.size() <= before.size() + end.size() || line.substr(0, before.size()) != before || line.substr(line.size() - end.size()) != end) return -1;
	line = line.substr(before.size(), line.size() - before.size() - end.size());
	std::int64_t number = 0;
	for (const char c : line) {
		if (c < '0' || c > '9' || number > 100000) return -1;
		number = number * 10 + (c - '0');
	}
	return number;
}

struct Rule { std::string pattern; bool known = false; std::int64_t have = 0; };   // have = what the character has now

// 0 = white, 1 = red, -1 = not one of these lines: it keeps its colour. Not known what the character has = white, which says nothing
template <typename Rules> auto Colour(std::string_view line, const Rules& rules) -> int {
	for (const Rule& rule : rules) if (const auto need = Need(line, rule.pattern); need >= 0) return rule.known && rule.have < need ? 1 : 0;
	return -1;
}

}  // namespace VaultTip
