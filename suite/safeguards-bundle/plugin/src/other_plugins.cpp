// Skorbis Safeguards Bundle - "Other plugins" in Options > Extensions (design picked by
// Skorbis 2026-12-09).
//
// Finds every loaded D2RLoader plugin and gives each one a page in the Extensions tab, built from its own <id>.toml:
//   true / false                                          -> check box
//   "text" whose comment lists  Supported values: "a", "b" -> < value > (Enum)
//   number                                                -> slider (range from the hint table, else from  Supported values: 1, 2, 3  in
//                                                            the comment, else 0 .. a guess)
//   other text, lists, tables, multi-line values          -> shown read-only (edit the file)
//   [section]                                             -> heading;  comment lines above a key -> a note row
//   [d2rl]                                                -> hidden (the loader's own); its match = [...] keys get a note and stay
//                                                            out of profiles (must be the same for every player)
// A hint table gives plugins we know nicer labels, order, value names and their real defaults (charm-inv first). Apply writes
// only the changed value on its line (comments, order and spacing stay) after copying the file to <id>.toml.bak. Plugins read
// their toml at game start -> every row has the red restart *.
//
// How plugins are found: the SDK 0.5.0 has no "list the plugins" call, so the loaded modules are walked (K32EnumProcessModules)
// and every module that exports D2RLoaderGetPluginInfo (the loader's own entry point) is a plugin - the same idea as Wild Healer's
// I Hate TOMLs (own code). No game hooks. The scan runs when the tab opens (plugins that load after us are there by then).
//
// Skorbis' own other bundles (author Skorbis, a [bundle] section in their toml) are no "other plugins": each gets its own group like
// the UI Bundle - [bundle] enabled = the group's box, every other section = a module (enabled = its box, the comment above the
// section = its short text, "# default x" behind a value = what the Default profile sets). They read their toml live, so only a
// key whose comment says "restart" gets the red *. A bundle that hands its pages over through the settings service gets them from there
// (ext_link.cpp), like the UI Bundle.
//
// Toml copies (SkConfigCopy, sk_toml.cpp): every config we write is also copied to Saved Games\Diablo II Resurrected\mods\<mod>\
// Skorbis\config-copies\ - the aaa-plugin-settings-guard plugin (loads first, A-Z) puts a copy back when a D2RMM Install wiped it.

#include "safeguards.h"
#include "settings_model.h"
#include "statbook_fontw.inc"   // ExocetW

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

const D2RL::PluginContext* Ctx = nullptr;
std::mutex Lock;
bool Scanned = false;

struct Found { std::string id, name, version, author, desc; };
std::vector<Found> Plugins;
std::map<std::string, std::map<std::string, std::map<std::string, std::string>>> Cache;   // id -> section -> key -> value
std::deque<std::string> Pool;   // stable c_str() for the Items / Sections (they keep const char*)

auto P(const std::string& s) -> const char* { Pool.push_back(s); return Pool.back().c_str(); }
void Log(const std::string& s) { if (Ctx != nullptr) Ctx->LogInfo(("Other plugins: " + s).c_str()); }

auto ToW(const std::string& s) -> std::wstring { return std::wstring(s.begin(), s.end()); }   // ids are ASCII

auto CfgDir() -> std::filesystem::path {
	if (Ctx == nullptr || Ctx->contextSize < offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) || Ctx->pluginConfigPath == nullptr) return {};
	return std::filesystem::path(Ctx->pluginConfigPath).parent_path();
}
auto CfgPath(const std::string& id) -> std::filesystem::path { const auto d = CfgDir(); return d.empty() ? d : d / ToW(id + ".toml"); }

auto ReadFile(const std::filesystem::path& p) -> std::string {
	std::ifstream f(p, std::ios::binary);
	if (!f) return {};
	return std::string(std::istreambuf_iterator<char>(f), {});
}
auto WriteFile(const std::filesystem::path& p, const std::string& t) -> bool {
	std::ofstream f(p, std::ios::binary | std::ios::trunc);
	f << t;
	return f.good();
}

auto Trim(std::string s) -> std::string {
	while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
	std::size_t a = 0;
	while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
	return s.substr(a);
}

// ---- the plugins in the process -------------------------------------------------------------------------------------
// every loaded D2RLoader plugin (module walk: modules that export D2RLoaderGetPluginInfo)
auto AllPlugins() -> std::vector<Found> {
	std::vector<Found> out;
#ifdef _WIN32
	using EnumFn = BOOL(WINAPI*)(HANDLE, HMODULE*, DWORD, LPDWORD);
	const auto enumerate = reinterpret_cast<EnumFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32EnumProcessModules")));
	if (enumerate == nullptr) { Log("K32EnumProcessModules is missing - no other plugins listed."); return out; }
	std::vector<HMODULE> mods(1024);
	DWORD need = 0;
	if (!enumerate(GetCurrentProcess(), mods.data(), static_cast<DWORD>(mods.size() * sizeof(HMODULE)), &need)) return out;
	mods.resize((std::min)(mods.size(), static_cast<std::size_t>(need / sizeof(HMODULE))));
	using InfoFn = const D2RL::PluginInfo*(__cdecl*)() noexcept;
	for (HMODULE m : mods) {
		const auto get = reinterpret_cast<InfoFn>(reinterpret_cast<void*>(GetProcAddress(m, D2RL_PLUGIN_GET_INFO_EXPORT)));
		if (get == nullptr) continue;
		const D2RL::PluginInfo* info = nullptr;
		try { info = get(); } catch (...) { info = nullptr; }
		if (info == nullptr || info->infoSize < D2RL::PluginInfoRequiredSize || info->id == nullptr || info->id[0] == 0) continue;
		const std::string id = info->id;
		out.push_back({id, info->name != nullptr ? info->name : id, info->version != nullptr ? info->version : "", info->author != nullptr ? info->author : "",
			D2RL::HasPluginInfoField(info, D2RL::PluginInfoDescriptionSize) && info->description != nullptr ? info->description : ""});
	}
#endif
	return out;
}
void FindPlugins() {
	Plugins.clear();
	for (const auto& f : AllPlugins()) {
		// ours: the UI Bundle hands its pages over through its service, the Safeguards Bundle + the Guard have no settings page
		if (f.id == "skorbis-ui-bundle" || f.id == "skorbis-safeguards-bundle" || f.id == "aaa-plugin-settings-guard") continue;
		Plugins.push_back(f);
	}
}

// ---- hints for plugins we know --------------------------------------------------------------------------------------
struct HintKey {
	const char* section; const char* key; const char* label; const char* def;
	std::vector<SkModel::Opt> options;   // Enum value names (empty = from the toml comment)
	std::vector<const char*> notes;      // replace the toml comment
	float min = 0, max = 0, step = 1;
};
struct Hint { const char* id; const char* name; const char* desc; const char* heading; std::vector<HintKey> keys; };
const std::vector<Hint>& Hints() {
	static const std::vector<Hint> h = {
		{"charm-inv", "Charm Inventory", "Charms in their own window", "Charm Inventory", {
			{"charm-inv", "size", "Size", "default",
				{{"half", "Half (5x4)"}, {"default", "Default (10x4)"}, {"double", "Double (10x8)"}, {"triple", "Triple (10x12)"}},
				{"A smaller size: a character with charms outside it", "cannot enter the game.", "Multiplayer: all players must use the same size."}},
			{"charm-inv", "allow_inventory_charms", "Charms in the inventory count", "false", {},
				{"Off: only charms in the Charm Inventory give bonuses."}},
			{"charm-inv", "inactive_charm_tint", "Inactive charm tint", "yellow",
				{{"red", "Red"}, {"green", "Green"}, {"blue", "Blue"}, {"yellow", "Yellow"}, {"pale_red", "Pale red"}},
				{"Colour of charms whose bonuses are off."}},
			{"charm-inv", "inject_inventory_button", "Inventory button", "true", {},
				{"His button on the inventory's left edge.", "Off when a mod adds its own."}},
		}},
	};
	return h;
}
auto FindHint(const std::string& id) -> const Hint* {
	for (const auto& h : Hints()) if (id == h.id) return &h;
	return nullptr;
}
auto FindHintKey(const Hint* h, const std::string& sec, const std::string& key) -> const HintKey* {
	if (h == nullptr) return nullptr;
	for (const auto& k : h->keys) if (sec == k.section && key == k.key) return &k;
	return nullptr;
}

// ---- toml -> rows ---------------------------------------------------------------------------------------------------
auto Pretty(const std::string& key) -> std::string {   // "inject_inventory_button" -> "Inject inventory button"
	std::string s = key;
	for (char& ch : s) if (ch == '_' || ch == '-' || ch == '.') ch = ' ';
	if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
	return s;
}
// text in rows that end before the scroll bar (1035 units = the box in mod.js, measured as in options_tab.cpp), at most 5 of them
auto TooWide(const std::string& row) -> bool {
	int em = 0;
	for (const char c : row) em += ExocetW[c >= 32 && c <= 126 ? c - 32 : 0];
	return em * 0.0335 > 1030;
}
auto WrapRows(const std::string& all) -> std::vector<std::string> {
	std::vector<std::string> out;
	std::string cur;
	std::size_t at = 0;
	while (at < all.size() && out.size() < 5) {
		std::size_t sp = all.find(' ', at);
		const std::string word = all.substr(at, sp == std::string::npos ? std::string::npos : sp - at);
		at = sp == std::string::npos ? all.size() : sp + 1;
		if (!cur.empty() && TooWide(cur + " " + word)) { out.push_back(cur); cur.clear(); }
		cur += (cur.empty() ? "" : " ") + word;
	}
	if (!cur.empty() && out.size() < 5) out.push_back(cur);
	return out;
}
// notes: the comment lines (without "#")
auto NoteRows(const std::vector<std::string>& comment) -> std::vector<std::string> {
	std::string all;
	for (const auto& c : comment) { if (c.find("Supported values") != std::string::npos) continue; if (!all.empty()) all += ' '; all += c; }
	return WrapRows(all);
}
// "Supported values: 1, 2, 3" in a comment: the lowest and the highest; false = not a plain list of numbers
auto NumberList(const std::vector<std::string>& comment, float& low, float& high) -> bool {
	for (const auto& c : comment) {
		const std::size_t at = c.find("Supported values:");
		if (at == std::string::npos) continue;
		const char* p = c.c_str() + at + 17;
		int count = 0;
		while (true) {
			char* end = nullptr;
			const float value = std::strtof(p, &end);
			if (end == p) return false;
			low  = count == 0 ? value : (std::min)(low, value);
			high = count == 0 ? value : (std::max)(high, value);
			++count;
			while (*end == ' ' || *end == '.') ++end;
			if (*end == 0) return count > 1 && high > low;
			if (*end != ',') return false;
			p = end + 1;
		}
	}
	return false;
}

auto QuotedList(const std::string& s) -> std::vector<std::string> {   // every "..." in a comment
	std::vector<std::string> v;
	for (std::size_t a = s.find('"'); a != std::string::npos;) {
		const std::size_t b = s.find('"', a + 1);
		if (b == std::string::npos) break;
		v.push_back(s.substr(a + 1, b - a - 1));
		a = s.find('"', b + 1);
	}
	return v;
}
auto IsNumber(const std::string& v, bool& isInt) -> bool {
	if (v.empty()) return false;
	char* end = nullptr;
	(void)std::strtod(v.c_str(), &end);
	if (end == nullptr || *end != '\0') return false;
	isInt = v.find_first_of(".eE") == std::string::npos;
	return true;
}

struct SectionText { std::string name, desc; };
auto IsOwnBundle(const Found& p, const std::string& text) -> bool { return p.author == "Skorbis" && SkTomlRead(text).count("bundle") > 0; }
// the sections of a toml in file order, with the comment above each
auto SectionsOf(const std::string& text) -> std::vector<SectionText> {
	std::vector<SectionText> out;
	std::string comment;
	std::istringstream in(text);
	for (std::string line; std::getline(in, line);) {
		line = Trim(line);
		if (!line.empty() && line[0] == '#') { comment += (comment.empty() ? "" : " ") + Trim(line.substr(1)); continue; }
		if (line.size() > 2 && line.front() == '[' && line.back() == ']') out.push_back({Trim(line.substr(1, line.size() - 2)), comment});
		comment.clear();
	}
	return out;
}

// only = one section of one of our own bundles ("" = the whole file of another plugin)
auto BuildItems(const Found& p, const std::string& text, const std::string& only = "") -> std::vector<SkModel::Item> {
	using namespace SkModel;
	const Hint* hint = FindHint(p.id);
	// the [d2rl] match list first (keys that must be the same for every player)
	std::set<std::string> match;
	{
		std::string sec;
		std::size_t pos = 0;
		while (pos <= text.size()) {
			const std::size_t e = text.find('\n', pos);
			const std::string line = Trim(text.substr(pos, e == std::string::npos ? std::string::npos : e - pos));
			pos = e == std::string::npos ? text.size() + 1 : e + 1;
			if (!line.empty() && line.front() == '[' && line.back() == ']') { sec = Trim(line.substr(1, line.size() - 2)); continue; }
			if (sec == "d2rl" && line.rfind("match", 0) == 0) for (const auto& m : QuotedList(line)) match.insert(m);
		}
	}
	struct Row { std::string sec, key, raw; std::vector<std::string> comment; };
	std::vector<Row> rows;
	std::vector<std::string> sections;
	{
		std::string sec;
		std::vector<std::string> comment;
		std::size_t pos = 0;
		while (pos <= text.size()) {
			const std::size_t e = text.find('\n', pos);
			std::string line = Trim(text.substr(pos, e == std::string::npos ? std::string::npos : e - pos));
			pos = e == std::string::npos ? text.size() + 1 : e + 1;
			if (line.empty()) { comment.clear(); continue; }
			if (line[0] == '#') { comment.push_back(Trim(line.substr(1))); continue; }
			if (line.front() == '[') {
				sec = line.back() == ']' ? Trim(line.substr(1, line.size() - 2)) : line;
				if (sec != "d2rl" && std::find(sections.begin(), sections.end(), sec) == sections.end()) sections.push_back(sec);
				comment.clear();
				continue;
			}
			const std::size_t eq = line.find('=');
			if (eq == std::string::npos || sec == "d2rl") { comment.clear(); continue; }
			rows.push_back({sec, Trim(line.substr(0, eq)), Trim(line.substr(eq + 1)), comment});
			comment.clear();
		}
	}
	// hint order: known keys first in the hint's order, the rest as in the file
	if (hint != nullptr) {
		std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
			auto rank = [&](const Row& r) { for (std::size_t i = 0; i < hint->keys.size(); ++i) if (r.sec == hint->keys[i].section && r.key == hint->keys[i].key) return static_cast<int>(i); return 999; };
			return rank(a) < rank(b);
		});
	}
	std::vector<Item> out;
	std::string lastSec = "\x01";
	for (const auto& r : rows) {
		if (!only.empty() && r.sec != only) continue;
		if (!only.empty() && r.key == "enabled") {   // its box is in the overview; the comment above it = text on the page
			for (const auto& c : r.comment) for (const auto& w : WrapRows(c)) out.push_back(X(P(c.rfind("CAREFUL", 0) == 0 ? "\x01" + w : w)));
			continue;
		}
		if (r.sec != lastSec) {
			lastSec = r.sec;
			// one section only: no heading (the page title already names the plugin; the search would show "X > X: setting")
			if (sections.size() > 1 && only.empty()) {
				const std::string head = r.sec.empty() ? p.name : (hint != nullptr && r.sec == p.id ? hint->heading : Pretty(r.sec));
				out.push_back(H(P(head)));
			}
		}
		const HintKey* hk = FindHintKey(hint, r.sec, r.key);
		const std::string label = hk != nullptr ? hk->label : Pretty(r.key);
		std::string v = r.raw, dflt;
		// strip an inline comment (outside quotes)
		{ bool q = false; for (std::size_t i = 0; i < v.size(); ++i) { if (v[i] == '"') q = !q; else if (v[i] == '#' && !q) { dflt = Trim(v.substr(i + 1)); v = Trim(v.substr(0, i)); break; } } }
		const bool quoted = v.size() >= 2 && v.front() == '"' && v.back() == '"' && v.find('"', 1) == v.size() - 1;
		const std::string value = quoted ? v.substr(1, v.size() - 2) : v;
		bool isInt = false;
		Item it {};
		const std::string mk = r.sec + "." + r.key;
		if (value == "true" || value == "false") {
			it = B(P(label), P(r.sec), P(r.key), P(hk != nullptr ? hk->def : value));
		} else if (quoted) {
			std::vector<Opt> opts;
			if (hk != nullptr && !hk->options.empty()) opts = hk->options;
			else for (const auto& c : r.comment) if (c.find("Supported values") != std::string::npos) for (const auto& o : QuotedList(c)) opts.push_back({P(o), P(Pretty(o))});
			if (!opts.empty()) { it = E(P(label), P(r.sec), P(r.key), P(hk != nullptr ? hk->def : value), opts); it.quoted = true; }
		} else if (IsNumber(value, isInt)) {
			const float f = std::strtof(value.c_str(), nullptr);
			float low = 0.0f, high = 0.0f;
			const bool listed = hk == nullptr && NumberList(r.comment, low, high);
			const float mx = hk != nullptr && hk->max > hk->min ? hk->max : listed ? high : (std::max)(100.0f, f * 2.0f);
			it = N(P(label), P(r.sec), P(r.key), P(hk != nullptr ? hk->def : value), hk != nullptr ? hk->min : listed ? low : 0.0f, mx,
				hk != nullptr ? hk->step : (isInt ? 1.0f : 0.05f), isInt ? U::Int : U::Raw);
		}
		if (it.label == nullptr) {   // read-only: text without a value list, arrays, tables, multi-line values
			std::vector<std::string> lines = WrapRows(label + ": " + (v.size() > 40 ? v.substr(0, 37) + "..." : v));
			for (const auto& w : WrapRows("Edit in " + p.id + ".toml")) lines.push_back(w);
			for (std::size_t i = 0; i < lines.size(); ++i) { Item x = X(P(lines[i])); x.indent = i > 0; out.push_back(x); }
			continue;
		}
		it.restart = true;
		it.known = hk != nullptr;
		if (!only.empty()) {
			it.restart = std::any_of(r.comment.begin(), r.comment.end(), [](const std::string& c) { return c.find("restart") != std::string::npos; });
			if (dflt.rfind("default ", 0) == 0) { it.def = P(Trim(dflt.substr(8))); it.known = true; }
		}
		it.profile = match.count(mk) == 0 && match.count(p.id + "." + r.key) == 0;
		it.file = P(p.id);
		out.push_back(it);
		std::vector<std::string> notes;
		if (hk != nullptr && !hk->notes.empty()) for (const char* n : hk->notes) notes.push_back(n);
		else notes = NoteRows(r.comment);
		if (!it.profile && hk == nullptr) notes.push_back("Multiplayer: must be the same for all players.");
		for (const auto& n : notes) { Item x = X(P(n)); x.indent = true; out.push_back(x); }
	}
	if (out.empty()) out.push_back(X(P(text.empty() ? "No settings file (" + p.id + ".toml)." : "Nothing to set in " + p.id + ".toml.")));
	return out;
}

auto ParseInto(const std::string& id, const std::string& text) -> void {
	Cache[id] = SkTomlRead(text);
}

}  // namespace

void OtherPluginsInit(const D2RL::PluginContext* context) noexcept { Ctx = context; }

auto LoadedPluginVersion(const char* id) noexcept -> std::string {
	try {
		for (const auto& f : AllPlugins()) if (f.id == id) return f.version.empty() ? std::string("?") : f.version;
	} catch (...) {}
	return {};
}

auto OtherCfgDir() noexcept -> std::wstring { try { return CfgDir().wstring(); } catch (...) { return {}; } }

auto OtherPluginsScan() noexcept -> bool {
	try {
		std::lock_guard<std::mutex> g(Lock);
		if (!Scanned) {
			Scanned = true;
			FindPlugins();
			std::string names;
			for (const auto& p : Plugins) {
				const std::string text = ReadFile(CfgPath(p.id));
				ParseInto(p.id, text);
				// a Skorbis bundle with the settings service: its own group, whatever its toml looks like (an old one may have no [bundle] section)
				if (p.author == "Skorbis" && ExtLinkOtherBundle(p.id.c_str(), static_cast<int>(SkModel::Groups().size()))) {
					SkModel::Groups().push_back({p.name, p.id});
					names += " " + p.id + " (own group, through its service)";
					continue;
				}
				if (IsOwnBundle(p, text)) {
					const int group = static_cast<int>(SkModel::Groups().size());
					SkModel::Groups().push_back({p.name, p.id});
					for (const auto& part : SectionsOf(text)) {
						if (part.name == "bundle" || part.name == "d2rl") continue;
						SkModel::Section s {};
						s.name = P(Pretty(part.name));
						s.desc = P(part.desc);
						s.enSection = P(part.name); s.enKey = "enabled";
						s.group = group;
						s.file = P(p.id);
						s.fixed = BuildItems(p, text, part.name);
						SkModel::RegisterSection(s);
					}
					names += " " + p.id + " (own group)";
					continue;
				}
				const Hint* hint = FindHint(p.id);
				SkModel::Section s {};
				s.name = P(hint != nullptr ? hint->name : p.name);
				std::string d = (p.author.empty() ? std::string() : p.author + " - ") + (p.version.empty() ? std::string() : p.version + " - ")
					+ (hint != nullptr ? std::string(hint->desc) : p.desc);
				if (d.size() > 60) d = d.substr(0, 57) + "...";
				s.desc = P(d);
				s.enSection = ""; s.enKey = ""; s.enDefault = "true"; s.enOff = "false";
				s.restart = true;
				s.group = SkModel::GroupOther;
				s.file = P(p.id);
				s.fixed = BuildItems(p, text);
				SkModel::RegisterSection(s);
				names += " " + p.id;
			}
			SharedPagesReload();
			SharedPagesRegister();
			Log(std::to_string(Plugins.size()) + " found:" + names);
			return true;
		}
		SharedPagesReload();
		for (const auto& p : Plugins) ParseInto(p.id, ReadFile(CfgPath(p.id)));   // the values may have changed (other tools, his own writes)
	} catch (...) {}
	return false;
}

auto OtherCfg(const char* file, const char* section, const char* key, const char* fallback) noexcept -> std::string {
	if (SharedPagesIs(file)) return SharedPagesValue(fallback);
	try {
		std::lock_guard<std::mutex> g(Lock);
		if (auto f = Cache.find(file); f != Cache.end())
			if (auto s = f->second.find(section); s != f->second.end())
				if (auto k = s->second.find(key); k != s->second.end()) return k->second;
	} catch (...) {}
	return fallback != nullptr ? fallback : "";
}

auto OtherCfgSet(const char* file, const char* section, const char* key, const std::string& value, bool quoted) noexcept -> bool {
	if (SharedPagesIs(file)) return false;   // the loader's own file: only SharedPagesSet writes it
	try {
		std::lock_guard<std::mutex> g(Lock);
		const auto path = CfgPath(file);
		if (path.empty()) return false;
		std::string text;
		if (SkTomlFile(path, text) == SkFile::Unreadable) { Log(std::string(file) + ".toml could not be read, so [" + section + "] " + key + " was not written"); return false; }
		std::error_code ec;
		if (!text.empty()) std::filesystem::copy_file(path, std::filesystem::path(path).concat(L".bak"), std::filesystem::copy_options::overwrite_existing, ec);
		const std::string out = SkTomlSet(text, section, key, value, quoted ? 1 : 0);
		if (!WriteFile(path, out)) { Log(std::string("could not write ") + file + ".toml"); return false; }
		ParseInto(file, out);
		Log(std::string(file) + ".toml: [" + section + "] " + key + " = " + value);
	} catch (...) { return false; }
	SkConfigCopy(ToW(std::string(file) + ".toml"));
	return true;
}
