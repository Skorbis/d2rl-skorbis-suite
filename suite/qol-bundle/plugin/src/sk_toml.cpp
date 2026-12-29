// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// Toml text: one reader (SkTomlRead) and a one-line writer that keeps every other line and comment (SkTomlSet). Config copies
// for the Plugin Settings Guard (SkConfigCopy).

#include "sk_toml.h"

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#endif

#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <vector>

namespace {

auto Trim(std::string_view s) -> std::string_view {
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
	return s;
}

// Strip a trailing comment that is not inside quotes.
auto StripComment(std::string_view line) -> std::string_view {
	bool quoted = false;
	for (std::size_t i = 0; i < line.size(); ++i) {
		if (line[i] == '"') quoted = !quoted;
		else if (line[i] == '#' && !quoted) return line.substr(0, i);
	}
	return line;
}

auto NeedsQuotes(const std::string& v) -> bool {
	if (v == "true" || v == "false" || v.empty()) return v.empty();
	char* endp = nullptr;
	std::strtod(v.c_str(), &endp);
	return endp == nullptr || *endp != '\0';
}

const D2RL::PluginContext* CopyCtx = nullptr;

auto ConfigDir() -> std::filesystem::path {   // <game>\mods\<mod>\d2rloader\config
	if (CopyCtx == nullptr || CopyCtx->contextSize < offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) || CopyCtx->pluginConfigPath == nullptr) return {};
	return std::filesystem::path(CopyCtx->pluginConfigPath).parent_path();
}

auto HasMod() -> bool {
	return CopyCtx != nullptr && CopyCtx->contextSize >= offsetof(D2RL::PluginContext, activeMod) + sizeof(void*) && CopyCtx->activeMod != nullptr && CopyCtx->activeMod[0] != 0;
}

auto CopyDir() -> std::filesystem::path {
	static std::filesystem::path cached;
	if (!cached.empty()) return cached;
	std::filesystem::path base;
#ifdef _WIN32
	PWSTR saved = nullptr;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_SavedGames, 0, nullptr, &saved)) && saved != nullptr) base = saved;
	if (saved != nullptr) CoTaskMemFree(saved);
#endif
	if (base.empty()) return {};
	std::wstring mod = L"Skorbis";
	if (HasMod()) {
		const std::string m = CopyCtx->activeMod;
		mod = std::wstring(m.begin(), m.end());
	}
	cached = base / L"Diablo II Resurrected" / L"mods" / mod / L"Skorbis" / L"config-copies";
	return cached;
}

}  // namespace

auto SkTomlRead(const std::string& text) noexcept -> std::map<std::string, std::map<std::string, std::string>> {
	try {
		std::map<std::string, std::map<std::string, std::string>> v;
		std::string_view rest(text), section;
		while (!rest.empty()) {
			const std::size_t end = rest.find('\n');
			std::string_view  line = rest.substr(0, end);
			rest = end == std::string_view::npos ? std::string_view {} : rest.substr(end + 1);
			line = Trim(StripComment(line));
			if (line.empty()) continue;
			if (line.front() == '[') {
				if (line.back() == ']') section = Trim(line.substr(1, line.size() - 2));
				continue;
			}
			const std::size_t eq = line.find('=');
			if (eq == std::string_view::npos) continue;
			auto value = Trim(line.substr(eq + 1));
			if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
			v[std::string(section)][std::string(Trim(line.substr(0, eq)))] = std::string(value);
		}
		return v;
	} catch (...) { return {}; }
}

auto SkTomlSet(const std::string& text, const char* section, const char* key, const std::string& value, int quote) noexcept -> std::string {
	try {
		const bool q = quote == 1 || (quote < 0 && NeedsQuotes(value));
		const std::string newLine = std::string(key) + " = " + (q ? "\"" + value + "\"" : value);
		std::vector<std::string> lines;
		{
			std::size_t pos = 0;
			while (pos <= text.size()) {
				const std::size_t end = text.find('\n', pos);
				lines.push_back(text.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
				if (end == std::string::npos) break;
				pos = end + 1;
			}
		}
		// a file ending in a newline gives an empty last "line": keep it apart, so a section added at the end still ends the file
		// with a newline
		const bool finalNewline = !text.empty() && text.back() == '\n';
		if (finalNewline && !lines.empty() && lines.back().empty()) lines.pop_back();
		std::string current;
		int sectionHeader = -1, lastInSection = -1;
		bool done = false;
		for (std::size_t i = 0; i < lines.size() && !done; ++i) {
			const auto t = Trim(StripComment(lines[i]));
			if (!t.empty() && t.front() == '[' && t.back() == ']') {
				current = std::string(Trim(t.substr(1, t.size() - 2)));
				if (current == section) { sectionHeader = static_cast<int>(i); lastInSection = static_cast<int>(i); }
				continue;
			}
			if (current != section) continue;
			if (!t.empty()) lastInSection = static_cast<int>(i);
			const std::size_t eq = t.find('=');
			if (eq == std::string_view::npos || Trim(t.substr(0, eq)) != key) continue;
			// keep an inline comment
			const std::string& raw = lines[i];
			std::string comment;
			bool quoted = false;
			for (std::size_t c = 0; c < raw.size(); ++c) {
				if (raw[c] == '"') quoted = !quoted;
				else if (raw[c] == '#' && !quoted) { comment = "   " + raw.substr(c); break; }
			}
			lines[i] = newLine + comment;
			done = true;
		}
		if (!done) {
			if (section[0] == '\0') {
				// a top-level key (before the first [section]) goes above the first header
				std::size_t at = 0;
				while (at < lines.size()) { const auto t = Trim(StripComment(lines[at])); if (!t.empty() && t.front() == '[') break; ++at; }
				lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(at), newLine);
			} else if (sectionHeader < 0) {
				if (!lines.empty() && !lines.back().empty()) lines.emplace_back();
				lines.push_back(std::string("[") + section + "]");
				lines.push_back(newLine);
			} else {
				lines.insert(lines.begin() + lastInSection + 1, newLine);
			}
		}
		std::string out;
		for (std::size_t i = 0; i < lines.size(); ++i) {
			out += lines[i];
			if (i + 1 < lines.size()) out += '\n';
		}
		if (finalNewline) out += '\n';
		return out;
	} catch (...) { return text; }
}

auto SkTomlFile(const std::filesystem::path& path, std::string& text) noexcept -> SkFile {
	try {
		text.clear();
		std::error_code ec;
		const auto status = std::filesystem::status(path, ec);
		if (status.type() == std::filesystem::file_type::not_found) return SkFile::Missing;
		if (!std::filesystem::is_regular_file(status)) return SkFile::Unreadable;
		const auto size = std::filesystem::file_size(path, ec);
		if (ec || size > 4 * 1024 * 1024) return SkFile::Unreadable;
		std::ifstream file(path, std::ios::binary);
		if (!file) return SkFile::Unreadable;
		std::string read(static_cast<std::size_t>(size), '\0');
		file.read(read.data(), static_cast<std::streamsize>(size));
		if (file.gcount() != static_cast<std::streamsize>(size)) return SkFile::Unreadable;
		text = std::move(read);
		return SkFile::Read;
	} catch (...) { return SkFile::Unreadable; }
}

void SkConfigCopyInit(const D2RL::PluginContext* context) noexcept { CopyCtx = context; }

void SkConfigCopy(const std::wstring& fileName) noexcept {
	try {
		const auto src = ConfigDir() / fileName, dir = CopyDir();
		if (dir.empty() || !std::filesystem::exists(src)) return;
		std::error_code ec;
		// the folder of the active mod is made by the game, not here: a mod that has none yet gets its first copy at a later start
		if (HasMod() && !std::filesystem::is_directory(dir.parent_path().parent_path(), ec)) return;
		std::filesystem::create_directories(dir, ec);
		std::filesystem::copy_file(src, dir / fileName, std::filesystem::copy_options::overwrite_existing, ec);
	} catch (...) {}
}

auto SkConfigCopyPath(const std::wstring& fileName) noexcept -> std::filesystem::path {
	try {
		const auto dir = CopyDir();
		return dir.empty() ? std::filesystem::path {} : dir / fileName;
	} catch (...) { return {}; }
}

auto SkConfigBack(const std::wstring& fileName) noexcept -> int {
	try {
		const auto dst = ConfigDir() / fileName, dir = CopyDir();
		std::error_code ec;
		const bool copied = !dir.empty() && std::filesystem::exists(dir / fileName, ec);
		if (dir.empty() || ec) return -1;
		if (!copied) return 0;
		std::filesystem::create_directories(dst.parent_path(), ec);   // an Install can take the whole folder
		return std::filesystem::copy_file(dir / fileName, dst, std::filesystem::copy_options::skip_existing, ec) && !ec ? 1 : -1;
	} catch (...) { return -1; }
}
