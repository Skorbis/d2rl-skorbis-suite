// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// The settings MODEL of Options > Extensions (the tab itself: Skorbis Safeguards Bundle, options_tab.cpp).
//
// Skorbis UI Bundle: every module registers ONE section in its Init: name, overview description, its on/off key and its items
// (B check box, E < choice >, N slider, C colour, H heading, X help text; R() marks a setting that needs a Diablo II restart).
// The UI Bundle hands its sections to the tab through the plugin service "extensions-settings" (extensions_api.h).
// Skorbis Safeguards Bundle (the tab): the service's sections become "remote" sections (remote = their index in the service);
// other plugins' sections are built from their toml (other_plugins.cpp).
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// Each bundle that includes this defines it: the saved value of a key. file "" = the main bundle's settings file
// (UI Bundle: its own skorbis-ui-bundle.toml; the tab: the bundle behind the service), else another plugin's <id>.toml.
auto SkModelCfg(const char* file, const char* section, const char* key, const char* fallback) noexcept -> std::string;

namespace SkModel {

struct Named { const char* name; int r, g, b; };
inline const Named Palette[] = {
#include "settings_palette.inc"
};
inline constexpr int PaletteCount = static_cast<int>(sizeof(Palette) / sizeof(Palette[0]));

// ---- items -------------------------------------------------------------------------------------------------------
enum class T { Head, Text, Bool, Enum, Num, Colour };
enum class U { Raw, Percent, Seconds, Int, Px, Pct100 };   // Int / Px / Pct100: whole numbers, stored without a dot
struct Opt { const char* value; const char* shown; };
struct Item {
	T           type;
	const char* label;
	const char* section = "";
	const char* key     = "";
	const char* def     = "";
	std::vector<Opt> options {};
	float       min = 0, max = 1, step = 0.05f;
	U           unit = U::Raw;
	bool        indent = false;
	int         sect = 0;           // index into Sections() (set by Items)
	std::string shown {};           // search mode: label with its group ("Colours: Healing")
	bool        restart = false;    // needs a Diablo II restart -> red * after the label
	const char* unique  = nullptr;  // Enum: its value may stand in only ONE item of the section with the same unique (the
	                                // "empty" value, e.g. "none"): picking it moves it here, the other item gets the empty value
	const char* file    = "";       // "" = skorbis-ui-bundle.toml; else another plugin's id = its <id>.toml (other_plugins.cpp)
	bool        quoted  = false;    // other plugins: the value is a toml string (written back in quotes)
	bool        profile = true;     // goes into profiles (other plugins: not the keys of their [d2rl] match list)
	bool        known   = true;     // def is the real default (other plugins without a hint: def = the value at the scan)
};

inline auto B(const char* label, const char* sec, const char* key, const char* def, bool indent = false) -> Item {
	Item i {T::Bool, label, sec, key, def}; i.indent = indent; return i;
}
inline auto E(const char* label, const char* sec, const char* key, const char* def, std::vector<Opt> o) -> Item {
	Item i {T::Enum, label, sec, key, def}; i.options = std::move(o); return i;
}
inline auto N(const char* label, const char* sec, const char* key, const char* def, float mn, float mx, float st, U u, bool indent = false) -> Item {
	Item i {T::Num, label, sec, key, def}; i.min = mn; i.max = mx; i.step = st; i.unit = u; i.indent = indent; return i;
}
inline auto C(const char* label, const char* sec, const char* key, const char* def, bool indent = true) -> Item {
	Item i {T::Colour, label, sec, key, def}; i.indent = indent; return i;
}
inline auto Colours() -> std::vector<Opt> { return {{"orange", "Orange"}, {"blue", "Blue"}, {"purple", "Purple"}}; }   // SkorbisCfgColour
inline auto H(const char* label) -> Item { return Item {T::Head, label}; }
inline auto X(const char* label) -> Item { return Item {T::Text, label}; }   // a label starting with \x01 = red note
inline auto R(Item i) -> Item { i.restart = true; return i; }

// ---- sections (one per module) -----------------------------------------------------------------------------------
using ApplyFn = void (*)() noexcept;
inline void NoApply() noexcept {}
struct Section {
	const char* name;                          // row + tree + pane title
	const char* desc;                          // overview description
	const char* enSection;                     // module on/off key ("" section = top-level key)
	const char* enKey;
	const char* enDefault = "true";
	const char* enOff     = "false";           // the value that means off; any other value = on
	bool        restart   = false;             // the module reads its settings only at game start -> red *
	ApplyFn     apply     = NoApply;           // called after Apply changed one of its keys
	std::vector<Item> (*items)() = nullptr;
	const char* (*note)() = nullptr;           // non-null text = row greyed with that reason
	// the module's part of the D2RMM data mod: one widget the data mod adds (dataWidget) below a game panel (dataPanel). The
	// Extensions tab looks for it when it opens (dataPanel may list names: "A|B", first found wins): panel there but widget missing = orange * + footer note. nullptr = plugin only.
	const char* dataPanel  = nullptr;
	const char* dataWidget = nullptr;
	// group = index into Groups(). file = the plugin whose <id>.toml holds the settings ("" = ours). fixed = the rows when items
	// is null (built at run time from the plugin's toml). Other plugins have no on/off box: enKey "".
	int               group = 0;
	const char*       file  = "";
	std::vector<Item> fixed {};
	// the tab only: a section of the service bundle, = its index there (items, note and apply go through Remote()); -1 = local
	int               remote = -1;
};
// the tab only: how remote sections get their rows, their stand-down note and the "applied" call (set by the service client)
struct RemoteFns {
	std::vector<Item> (*items)(int remote) = nullptr;
	const char* (*note)(int remote) = nullptr;
	void (*applied)(int remote) = nullptr;
};
inline auto Remote() -> RemoteFns& { static RemoteFns r; return r; }
// ---- groups: one gold header each. 0 = this bundle, 1 = "Other plugins" (always last), 2.. = the other Skorbis bundles that are
// loaded (other_plugins.cpp adds them) with their own on/off box: [bundle] enabled in <file>.toml -----------------------------
struct Group { std::string name, file; bool open = true; };
constexpr int GroupOther = 1;
inline auto Groups() -> std::vector<Group>& { static std::vector<Group> v {{"Skorbis UI Bundle", ""}, {"Other plugins", ""}}; return v; }
inline auto GroupRank(int g) -> int { return g == GroupOther ? 1 << 20 : g; }
inline auto SectionList() -> std::vector<Section>& { static std::vector<Section> v; return v; }
inline void RegisterSection(const Section& s) { SectionList().push_back(s); }
// A-Z by name (overview, tree, skui) - the UI Bundle's main.cpp calls it once after every module's Init, before it publishes the
// service; the tab calls it after adding the service bundle's and the other plugins' sections
inline void SortSections() {
	auto& v = SectionList();
	std::stable_sort(v.begin(), v.end(), [](const Section& a, const Section& b) {
		if (a.group != b.group) return GroupRank(a.group) < GroupRank(b.group);   // our bundles first, then "Other plugins"
		return std::string(a.name) < std::string(b.name);
	});
}
inline auto Sections() -> const std::vector<Section>& { return SectionList(); }
inline auto SectionCount() -> int { return static_cast<int>(SectionList().size()); }
inline auto SectionOn(const Section& s) -> bool {
	return s.enKey[0] == '\0' || SkModelCfg(s.file, s.enSection, s.enKey, s.enDefault) != s.enOff;
}

inline auto Items(int section) -> std::vector<Item> {
	std::vector<Item> v;
	if (section < 0 || section >= SectionCount()) return v;
	const auto& s = Sections()[static_cast<std::size_t>(section)];
	if (s.remote >= 0) { if (Remote().items != nullptr) v = Remote().items(s.remote); }
	else if (s.items != nullptr) v = s.items();
	else v = s.fixed;
	for (auto& i : v) { i.sect = section; if (s.file[0] != '\0') i.file = s.file; }
	return v;
}
// non-null = the section stands down with this reason (row greyed)
inline auto Note(int section) -> const char* {
	if (section < 0 || section >= SectionCount()) return nullptr;
	const auto& s = Sections()[static_cast<std::size_t>(section)];
	if (s.remote >= 0) return Remote().note != nullptr ? Remote().note(s.remote) : nullptr;
	return s.note != nullptr ? s.note() : nullptr;
}
// after Apply wrote one of its keys
inline void Applied(int section) {
	if (section < 0 || section >= SectionCount()) return;
	const auto& s = Sections()[static_cast<std::size_t>(section)];
	if (s.remote >= 0) { if (Remote().applied != nullptr) Remote().applied(s.remote); return; }
	s.apply();
}

// ---- values ---------------------------------------------------------------------------------------------------
inline auto IsInt(const Item& it) -> bool { return it.unit == U::Int || it.unit == U::Px || it.unit == U::Pct100; }
inline auto NumText(const Item& it, float x) -> std::string {
	char b[32];
	if (it.unit == U::Int) { std::snprintf(b, sizeof(b), "%d", static_cast<int>(std::lround(x))); return b; }
	if (it.unit == U::Px) { std::snprintf(b, sizeof(b), "%d px", static_cast<int>(std::lround(x))); return b; }
	if (it.unit == U::Pct100) { std::snprintf(b, sizeof(b), "%d%%", static_cast<int>(std::lround(x))); return b; }
	if (it.unit == U::Percent) std::snprintf(b, sizeof(b), "%d%%", static_cast<int>(std::lround(x * 100)));
	else if (it.unit == U::Seconds) std::snprintf(b, sizeof(b), "%.2f s", x);
	else std::snprintf(b, sizeof(b), "%.2f", x);
	return b;
}
inline auto NumStore(const Item& it, float x) -> std::string {
	char b[32];
	if (IsInt(it)) { std::snprintf(b, sizeof(b), "%d", static_cast<int>(std::lround(x))); return b; }
	const bool fine = std::fabs(it.step * 10.0f - std::round(it.step * 10.0f)) > 1e-3f;   // 0.25 / 0.05 steps keep 2 decimals
	std::snprintf(b, sizeof(b), fine ? "%.2f" : "%.1f", x);
	return b;
}
inline auto Rgb(const std::string& v, int& r, int& g, int& b) -> bool { return sscanf_s(v.c_str(), "%d , %d , %d", &r, &g, &b) == 3; }
inline auto PaletteIndex(const std::string& v) -> int {
	int r = 255, g = 255, b = 255;
	(void)Rgb(v, r, g, b);
	int best = 0, bestD = 1 << 30;
	for (int i = 0; i < PaletteCount; ++i) {
		const int d = (Palette[i].r - r) * (Palette[i].r - r) + (Palette[i].g - g) * (Palette[i].g - g) + (Palette[i].b - b) * (Palette[i].b - b);
		if (d < bestD) { bestD = d; best = i; }
	}
	return best;
}
inline auto Lower(std::string s) -> std::string {
	for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	return s;
}
// search text of an item: as written + with "colour" spelt "color" and the reverse, so every partial spelling matches
inline auto Haystack(const std::string& raw) -> std::string {
	const std::string l = Lower(raw);
	std::string us = l, uk = l;
	for (std::size_t at = 0; (at = us.find("colour", at)) != std::string::npos;) us.replace(at, 6, "color");
	for (std::size_t at = 0; (at = uk.find("color", at)) != std::string::npos; at += 6) if (uk.compare(at, 6, "colour") != 0) uk.replace(at, 5, "colour");
	return l + " | " + us + " | " + uk;
}

}  // namespace SkModel
