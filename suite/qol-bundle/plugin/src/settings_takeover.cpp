// Skorbis QoL Bundle - settings that were in the UI Bundle once (see settings_takeover.h).

#include "settings_takeover.h"
#include "charm_page_rule.h"
#include "sk_toml.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <sstream>
#include <string_view>

namespace SkTakeOver {

namespace {

using Toml = std::map<std::string, std::map<std::string, std::string>>;
constexpr const char* Charms = "charm_inventory";

struct Source { SkFile state = SkFile::Missing; std::string text; Toml toml; const char* name = ""; };
auto Read(const std::filesystem::path& path, const char* name) -> Source {
	Source s;
	s.name = name;
	if (path.empty()) return s;
	s.state = SkTomlFile(path, s.text);
	if (s.state == SkFile::Read) s.toml = SkTomlRead(s.text);
	return s;
}
auto Has(const Toml& toml, const char* section) -> bool { const auto it = toml.find(section); return it != toml.end() && !it->second.empty(); }
auto SizeOf(const Toml& toml) -> std::string {
	const auto it = toml.find(Charms);
	if (it == toml.end()) return {};
	const auto key = it->second.find("size");
	return key != it->second.end() ? key->second : std::string {};
}
auto Find(const std::string& size) -> const SkCharmPage::SizeDef* {
	const auto it = std::find_if(std::begin(SkCharmPage::Sizes), std::end(SkCharmPage::Sizes), [&](const auto& s) { return size == s.key; });
	return it != std::end(SkCharmPage::Sizes) ? it : nullptr;
}
auto Known(const std::string& size) -> bool { return Find(size) != nullptr; }
constexpr const char* Unknown = "unknown";   // no size of ours: the player reads it in the menu

// A file that is there, must say a size and does not. ours = our own file or its copy. A file that only lacks the section is good: that is every first start.
auto NoSize(const Source& s, bool ours) -> bool {
	if (s.state != SkFile::Read || Known(SizeOf(s.toml))) return false;
	bool any = false, section = false, open = false;   // open = the last line is the beginning of a section's name: cut there
	std::istringstream lines(s.text);
	for (std::string line; std::getline(lines, line);) {
		line.resize(std::min(line.size(), line.find('#')));
		while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r')) line.pop_back();
		const auto at = line.find_first_not_of(" \t");
		open = at != std::string::npos && line[at] == '[' && line.back() != ']';
		if (at == std::string::npos || line[at] != '[' || open) continue;
		any     = true;
		section = section || line.substr(at) == std::string("[") + Charms + "]";
	}
	const auto keys = s.toml.find(Charms);
	return !any || open || (section && (ours || (keys != s.toml.end() && keys->second.count("size") != 0)));
}

}  // namespace

auto Look(const Files& files, const std::string& defaults) -> Taken {
	const Source                own = Read(files.own, "its own file");
	const std::array<Source, 3> others {Read(files.ownCopy, "the copy of its own file"), Read(files.ui, "the Skorbis UI Bundle"), Read(files.uiCopy, "the copy of the Skorbis UI Bundle's file")};
	Taken out;
	// our own file is gone (a D2RMM Install, and no Plugin Settings Guard that puts it back) or empty (a power cut): the whole copy, as the guard would do
	const bool empty = own.state == SkFile::Read && own.text.find_first_not_of(std::string_view(" \t\r\n\0", 5)) == std::string::npos;
	const bool whole = (own.state == SkFile::Missing || empty) && others[0].state == SkFile::Read && !NoSize(others[0], true);
	out.text = own.state == SkFile::Read && !whole ? own.text : whole || (own.state == SkFile::Unreadable && others[0].state == SkFile::Read) ? others[0].text : defaults;
	const std::string before = own.state == SkFile::Read ? own.text : out.text;
	bool              keep   = own.state != SkFile::Unreadable;   // the result may go into the file

	const auto say = [&out](const std::string& line) { out.log += (out.log.empty() ? "" : " ") + line; };
	std::string charmsLine, charmsSize, sizeLine;   // the log names a size as taken over only when it is sure in the end
	if (whole) say(std::string("The settings file is ") + (empty ? "empty" : "not there") + ", all settings taken from the copy of its own file.");
	for (const char* section : {"perfect", Charms}) {
		const bool charms = section == Charms;
		if (Has(own.toml, section)) continue;
		bool blind = own.state == SkFile::Unreadable && !Has(others[0].toml, section);   // a file that comes first could not be read
		for (const auto& from : others) {
			if (from.state == SkFile::Unreadable) blind = true;
			if (!Has(from.toml, section)) continue;
			const bool  there = whole && &from == &others[0];   // in the text already
			const auto& keys  = from.toml.at(section);
			if (!there) for (const auto& [key, value] : keys) out.text = SkTomlSet(out.text, section, key.c_str(), value, -1);
			const std::string line = std::string("[") + section + "] taken from " + from.name;
			if (charms) { charmsLine = line; charmsSize = SizeOf(from.toml); } else if (!there) say(line + ".");
			break;
		}
		if (blind) keep = false;
		if (blind && charms) out.sizeUnsure = true;
	}
	// The size: the first file that says one. A file that must say one and does not = nobody knows what it was. Then the UI Bundle's old size does not help
	// either: it is from before our own file, which may have had a bigger one.
	const std::array<const Source*, 4> all {&own, &others[0], &others[1], &others[2]};
	const auto says = std::find_if(all.begin(), all.end(), [](const Source* s) { return Known(SizeOf(s->toml)); });
	const bool lost = says != all.begin() && says != all.begin() + 1 && (NoSize(own, true) || NoSize(others[0], true));
	if (says != all.end() && !lost) {
		if (const std::string size = SizeOf((*says)->toml); SizeOf(SkTomlRead(out.text)) != size) {
			out.text = SkTomlSet(out.text, Charms, "size", size, 1);
			sizeLine = std::string("Size of the Charm Inventory taken from ") + (*says)->name + ": " + size + ".";
		}
	} else if (lost || std::any_of(all.begin(), all.end(), [](const Source* s) { return s->state == SkFile::Unreadable || NoSize(*s, false); })) out.sizeUnsure = true;
	if (!charmsLine.empty()) say(charmsLine + (out.sizeUnsure || !Known(charmsSize) ? "." : ", size " + charmsSize + "."));
	if (!sizeLine.empty() && !out.sizeUnsure) say(sizeLine);
	if (keep) {   // never a file of ours without a size
		if (out.sizeUnsure) out.text = SkTomlSet(out.text, Charms, "size", Unknown, 1);
		else if (!Known(SizeOf(SkTomlRead(out.text)))) out.text = SkTomlSet(out.text, Charms, "size", "default", 1);
	}
	// back to an older bundle, a bigger page there, and here again: our own file counts, but the character would be refused without a word
	if (const auto* mine = Find(SizeOf(own.toml)); mine != nullptr) for (const auto& from : {others[1], others[2]}) {
		const auto* theirs = Find(SizeOf(from.toml));
		if (theirs == nullptr || (theirs->w <= mine->w && theirs->h <= mine->h)) continue;
		out.log += std::string(out.log.empty() ? "" : " ") + "The Charm Inventory is " + mine->shown + " here, and " + theirs->shown + " in " + from.name
			+ ". A character that does not load (BadInventory) needs the bigger size: Options > Extensions > Charm Inventory.";
		break;
	}
	if (out.sizeUnsure) out.log += std::string(out.log.empty() ? "" : " ") + "The size of the Charm Inventory is not sure: this start takes the biggest one. Choose it in Options > Extensions > Charm Inventory.";
	if (own.state == SkFile::Unreadable) out.log += std::string(out.log.empty() ? "" : " ") + "The settings file can not be read, nothing is written.";
	out.what = !keep ? Do::OnlyUse : own.state == SkFile::Missing ? Do::Create : out.text != before ? Do::Write : Do::Nothing;
	return out;
}

}  // namespace SkTakeOver
