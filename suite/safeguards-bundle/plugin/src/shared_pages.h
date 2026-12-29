// Skorbis Safeguards Bundle - the number of shared stash pages in D2RLoader's own settings file: the text work (shared_pages.cpp does the files).
//
// One line of d2rloader.toml is ours to change: add_shared_tabs in [d2rcore.stash], the pages ADDED to the game's own. Only its digits are
// replaced, every other byte stays. The text is read the way toml works (strings over several lines, dotted keys, inline tables, quotes), and
// whatever is not the one plain line the loader writes is refused: the player's settings file is worth more than a slider.
// No Windows and no loader in here: tools/test_shared_pages.cpp tests it outside the game.
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace SkPages {

constexpr int GamePages = 5;      // the game's own shared pages (Reign of the Warlock): the loader's 995 added ones make 1,000
constexpr int MostPages = 999;    // what the slider sets
constexpr std::size_t MostBytes = 1024 * 1024;   // the loader's file has about 20 KB

enum class Why { Ok, NoSection, TwoSections, NoKey, TwoKeys, NotPlain, Unusual, Broken, TooBig, Fewer, TooMany };

struct Line {
	Why         why   = Why::NoSection;
	std::size_t at    = 0, len = 0;   // the digits
	int         added = 0;
	auto Total() const -> int { return added + GamePages; }
};

namespace Detail {

struct Reader {
	const std::string& t;
	std::size_t        i = 0;
	bool               bad = false;

	auto End() const -> bool { return i >= t.size(); }
	auto Is(std::size_t at, char c) const -> bool { return at < t.size() && t[at] == c; }
	auto AtBreak() const -> bool { return End() || t[i] == '\n' || (t[i] == '\r' && Is(i + 1, '\n')); }
	void Blank() { while (!End() && (t[i] == ' ' || t[i] == '\t')) ++i; }
	void Rest() { while (!AtBreak()) ++i; }   // a comment
	void Break() { if (!End()) i += t[i] == '\r' ? 2 : 1; }

	// a string that begins here ("..", '..', """..""", '''..'''); text = what stands in it, as written
	auto String(std::string& text, bool& many) -> bool {
		const char q = t[i];
		many = Is(i + 1, q) && Is(i + 2, q);
		i += many ? 3 : 1;
		const std::size_t from = i;
		while (!End()) {
			if (q == '"' && t[i] == '\\') { i += 2; continue; }
			if (!many && t[i] == '\n') return false;
			if (t[i] == q && (!many || (Is(i + 1, q) && Is(i + 2, q)))) {
				if (many) while (Is(i + 3, q)) ++i;   // up to two more quotes may stand before the closing three
				text = t.substr(from, i - from);
				i += many ? 3 : 1;
				return true;
			}
			++i;
		}
		return false;
	}
	// a . b . "c" ; quoted = a part in quotes
	auto Key(std::vector<std::string>& parts, bool& quoted) -> bool {
		while (true) {
			Blank();
			if (End()) return false;
			std::string part;
			if (t[i] == '"' || t[i] == '\'') {
				bool many = false;
				if (!String(part, many) || many) return false;
				quoted = true;
			} else {
				const std::size_t from = i;
				const auto bare = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'; };
				while (!End() && bare(t[i])) ++i;
				if (i == from) return false;
				part = t.substr(from, i - from);
			}
			parts.push_back(part);
			Blank();
			if (!Is(i, '.')) return true;
			++i;
		}
	}
	// a value to its end; lists and inline tables may go over several lines
	auto Value() -> bool {
		int depth = 0;
		while (!End()) {
			const char c = t[i];
			if (c == '"' || c == '\'') { std::string text; bool many = false; if (!String(text, many)) return false; continue; }
			if (c == '#') { if (depth == 0) return true; Rest(); continue; }
			if (AtBreak()) { if (depth == 0) return true; Break(); continue; }
			if (c == '[' || c == '{') ++depth;
			if (c == ']' || c == '}') if (--depth < 0) return false;
			++i;
		}
		return depth == 0;
	}
};

}  // namespace Detail

// the one line, or why it can not be used
inline auto Find(const std::string& text) -> Line {
	using Path = std::vector<std::string>;
	const Path section {"d2rcore", "stash"}, whole {"d2rcore", "stash", "add_shared_tabs"};
	Line out;
	const auto no = [](Why why) { Line l; l.why = why; return l; };
	if (text.size() > MostBytes) return no(Why::TooBig);
	if (text.find('\0') != std::string::npos) return no(Why::Broken);   // also a file in UTF-16
	int  sections = 0, keys = 0;
	bool plain = true, unusual = false;
	Path head;
	Detail::Reader r {text};
	if (text.rfind("\xEF\xBB\xBF", 0) == 0) r.i = 3;
	while (true) {
		r.Blank();
		if (r.End()) break;
		if (r.AtBreak()) { r.Break(); continue; }
		if (text[r.i] == '#') { r.Rest(); continue; }
		if (text[r.i] == '[') {
			const bool list = r.Is(r.i + 1, '[');
			r.i += list ? 2 : 1;
			head.clear();
			bool quoted = false;
			if (!r.Key(head, quoted) || !r.Is(r.i, ']') || (list && !r.Is(r.i + 1, ']'))) return no(Why::Broken);
			r.i += list ? 2 : 1;
			r.Blank();
			if (!r.AtBreak() && text[r.i] != '#') return no(Why::Broken);
			if (head == section) { ++sections; if (list || quoted) unusual = true; }
			if (head == whole || (list && head == Path {"d2rcore"})) unusual = true;
			continue;
		}
		Path path = head;
		bool quoted = false;
		const std::size_t before = path.size();
		if (!r.Key(path, quoted) || !r.Is(r.i, '=')) return no(Why::Broken);
		++r.i;
		r.Blank();
		const std::size_t from = r.i;
		if (!r.Value()) return no(Why::Broken);
		std::size_t end = r.i;
		while (end > from && (text[end - 1] == ' ' || text[end - 1] == '\t')) --end;
		if (end == from) return no(Why::Broken);
		if (path == section || path == Path {"d2rcore"}) unusual = true;                                   // stash = { ... }
		if (path.size() > whole.size() && Path(path.begin(), path.begin() + 3) == whole) unusual = true;   // add_shared_tabs.x = ..
		if (path != whole) continue;
		++keys;
		if (quoted || path.size() - before != 1) unusual = true;
		out.at = from; out.len = end - from;
		plain = out.len <= 6 && !(out.len > 1 && text[from] == '0');
		out.added = 0;
		for (std::size_t k = from; k < end && plain; ++k) {
			if (text[k] < '0' || text[k] > '9') plain = false;
			else out.added = out.added * 10 + (text[k] - '0');
		}
	}
	if (unusual) return no(Why::Unusual);
	if (sections == 0) return no(Why::NoSection);
	if (sections > 1) return no(Why::TwoSections);
	if (keys == 0) return no(Why::NoKey);
	if (keys > 1) return no(Why::TwoKeys);
	if (!plain) return no(Why::NotPlain);
	out.why = Why::Ok;
	return out;
}

// the text with `total` pages, only upwards; anything but Ok = out is not touched
inline auto Set(const std::string& text, int total, std::string& out) -> Why {
	const Line line = Find(text);
	if (line.why != Why::Ok) return line.why;
	if (total > MostPages) return Why::TooMany;
	if (total <= line.Total()) return Why::Fewer;
	std::string made = text;
	made.replace(line.at, line.len, std::to_string(total - GamePages));
	const Line check = Find(made);
	if (check.why != Why::Ok || check.Total() != total) return Why::Broken;
	out = std::move(made);
	return Why::Ok;
}

// The copies that go when there are more than `keep`: the oldest (the name holds the time, so A-Z = old to new), but never `fresh`, the one made
// just now. With a clock that was set back it is not the newest by its name.
inline auto OldCopies(std::vector<std::wstring> all, const std::wstring& fresh, std::size_t keep = 5) -> std::vector<std::wstring> {
	const std::size_t many = all.size() > keep ? all.size() - keep : 0;
	all.erase(std::remove(all.begin(), all.end(), fresh), all.end());
	std::sort(all.begin(), all.end());
	all.resize((std::min)(many, all.size()));
	return all;
}

// for the player, behind "Not possible: "
inline auto Text(Why why) -> const char* {
	switch (why) {
	case Why::Ok:          return "";
	case Why::NoSection:   return "[d2rcore.stash] is missing in d2rloader.toml.";
	case Why::TwoSections: return "[d2rcore.stash] is in d2rloader.toml twice.";
	case Why::NoKey:       return "add_shared_tabs is missing in d2rloader.toml.";
	case Why::TwoKeys:     return "add_shared_tabs is in d2rloader.toml twice.";
	case Why::NotPlain:    return "add_shared_tabs is not a plain number.";
	case Why::Unusual:     return "add_shared_tabs is written in an unusual way.";
	case Why::Broken:      return "d2rloader.toml has a line that can not be read.";
	case Why::TooBig:      return "d2rloader.toml is too big.";
	case Why::Fewer:       return "d2rloader.toml has that many pages or more.";
	case Why::TooMany:     return "999 pages are the most.";
	}
	return "";
}

}  // namespace SkPages
