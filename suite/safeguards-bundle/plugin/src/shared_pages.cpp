// Skorbis Safeguards Bundle - "Shared stash pages" in Options > Extensions: D2RLoader's own setting add_shared_tabs as a slider up to 999.
//
// The loader's slider ends at 200 added pages, its settings file takes up to 995. This row changes that one number in
// <game>\d2rloader\config\d2rloader.toml and nothing else (shared_pages.h: what is refused). Only upwards: with fewer pages items would be on
// hidden pages. The loader reads its file when it starts, so a new number needs a restart.
// The row is an item of the tab like every other: a dragged slider is a pending change, the file is written once, by Apply. It is
// never part of a profile, an import or "Default" (Item::profile and Item::known are false).
// Before the first write of a game start the file is copied to d2rloader.toml.skorbis-<date>-<time>.bak beside it (the newest five of these
// stay); no copy = no write. The new text goes into a file of its own, is read back and then takes the place of the old one in one step.
// A mod may bring the setting itself (its own d2rloader\config): then the loader's file does not count and the row says so.
// The stash is the player's own, also in a multiplayer game: nothing here depends on being host or guest. No hook, no game address.

#include "safeguards.h"
#include "settings_model.h"
#include "shared_pages.h"

#include <windows.h>

#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

const D2RL::PluginContext* Ctx = nullptr;
std::mutex  Lock;
std::string Problem = "not looked at yet";   // "" = the slider can be used
int         Total = 0;                       // pages in the file, 0 = not known
int         Wrote = 0;                       // the number this game start put into the file
bool        Copied = false;                  // this game start made its copy
std::set<std::string> Pool;                  // stable c_str() for the row

constexpr const char* TomlSection = "d2rcore.stash";
constexpr const char* TomlKey     = "add_shared_tabs";

void Log(const std::string& s) { if (Ctx != nullptr) Ctx->LogInfo(("Shared stash pages: " + s).c_str()); }

auto Same(const std::wstring& a, const wchar_t* b) -> bool { return CompareStringOrdinal(a.c_str(), -1, b, -1, TRUE) == CSTR_EQUAL; }
// <game>\mods\<mod>\d2rloader\config, or the game's own folder when the plugin is a global one
auto LoaderFile() -> fs::path {
	const fs::path own = OtherCfgDir();
	if (own.empty()) return {};
	const fs::path mods = own.parent_path().parent_path().parent_path();
	return (Same(mods.filename().wstring(), L"mods") ? mods.parent_path() / L"d2rloader" / L"config" : own) / L"d2rloader.toml";
}

// "" = read
auto Read(const fs::path& path, std::string& text) -> std::string {
	const DWORD flags = GetFileAttributesW(path.c_str());
	if (flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_DIRECTORY) != 0) return "d2rloader.toml was not found.";
	const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) return "d2rloader.toml could not be read.";
	std::string why;
	LARGE_INTEGER size {};
	if (GetFileSizeEx(file, &size) == 0) why = "d2rloader.toml could not be read.";
	else if (size.QuadPart > static_cast<LONGLONG>(SkPages::MostBytes)) why = SkPages::Text(SkPages::Why::TooBig);
	else {
		text.assign(static_cast<std::size_t>(size.QuadPart), '\0');
		DWORD got = 0;
		if (!text.empty() && (ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &got, nullptr) == 0 || got != text.size())) why = "d2rloader.toml could not be read.";
	}
	CloseHandle(file);
	return why;
}
auto ReadOnly(const fs::path& path) -> bool {
	const DWORD flags = GetFileAttributesW(path.c_str());
	return flags != INVALID_FILE_ATTRIBUTES && (flags & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0;
}
auto WriteNew(const fs::path& path, const std::string& text) -> bool {
	const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) return false;
	DWORD done = 0;
	const bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &done, nullptr) != 0 && done == text.size() && FlushFileBuffers(file) != 0;
	CloseHandle(file);
	std::string back;
	return ok && Read(path, back).empty() && back == text;
}

// d2rloader.toml.skorbis-20261227-020316.bak
constexpr const wchar_t* BakFront = L"d2rloader.toml.skorbis-";
auto IsBak(const std::wstring& name) -> bool {
	const std::wstring front = BakFront;
	if (name.size() != front.size() + 19 || name.rfind(front, 0) != 0 || name.substr(name.size() - 4) != L".bak") return false;
	for (std::size_t i = 0; i < 15; ++i) {
		const wchar_t c = name[front.size() + i];
		if (i == 8 ? c != L'-' : (c < L'0' || c > L'9')) return false;
	}
	return true;
}
auto CopyBefore(const fs::path& path, const std::string& text) -> bool {
	SYSTEMTIME t {};
	GetLocalTime(&t);
	wchar_t name[64];
	swprintf_s(name, L"%s%04d%02d%02d-%02d%02d%02d.bak", BakFront, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	const fs::path copy = path.parent_path() / name;
	std::string back;
	if (CopyFileW(path.c_str(), copy.c_str(), TRUE) == 0 || !Read(copy, back).empty() || back != text) return false;
	std::vector<std::wstring> ours;
	std::error_code ec;
	for (fs::directory_iterator it(path.parent_path(), ec), end; !ec && it != end; it.increment(ec)) if (IsBak(it->path().filename().wstring())) ours.push_back(it->path().filename().wstring());
	for (const auto& old : SkPages::OldCopies(std::move(ours), name)) (void)DeleteFileW((path.parent_path() / old).c_str());
	return Read(copy, back).empty() && back == text;   // still there after the clean-up
}

// a mod that brings the number itself: the file it stands in, "" = none
auto InTheMod(const fs::path& loader) -> std::string {
	const fs::path dir = OtherCfgDir();
	if (dir == loader.parent_path()) return {};
	for (const char* name : {"d2rloader.toml", "mod.toml"}) {
		std::string text;
		if (!Read(dir / name, text).empty()) continue;
		const auto why = SkPages::Find(text).why;
		if (why == SkPages::Why::Ok || why == SkPages::Why::NotPlain || why == SkPages::Why::TwoKeys || why == SkPages::Why::Unusual) return name;
	}
	return {};
}

// under Lock
void Look() {
	Total = 0;
	const fs::path path = LoaderFile();
	std::string text;
	if (path.empty()) { Problem = "d2rloader.toml was not found."; return; }
	if (Problem = Read(path, text); !Problem.empty()) return;
	const auto line = SkPages::Find(text);
	if (Problem = SkPages::Text(line.why); !Problem.empty()) return;
	Total = line.Total();
	if (const std::string mod = InTheMod(path); !mod.empty()) Problem = "Your mod sets the number itself, in its " + mod + ".";
	else if (ReadOnly(path)) Problem = "d2rloader.toml is read-only.";
}

// under Lock; "" = written
auto Write(int total) -> std::string {
	const fs::path path = LoaderFile();
	std::string text, made, now;
	if (path.empty()) return "d2rloader.toml was not found.";
	if (const std::string why = Read(path, text); !why.empty()) return why;
	if (ReadOnly(path)) return "d2rloader.toml is read-only.";
	if (const std::string mod = InTheMod(path); !mod.empty()) return "Your mod sets the number itself, in its " + mod + ".";
	if (const auto why = SkPages::Set(text, total, made); why != SkPages::Why::Ok) return SkPages::Text(why);
	if (!Copied) {
		if (!CopyBefore(path, text)) return "no copy of d2rloader.toml could be made.";
		Copied = true;
	}
	fs::path fresh = path;
	fresh += L".skorbis-new";
	const bool wrote = WriteNew(fresh, made);
	// somebody else may have changed the file meanwhile: his change stays, the player presses Apply again
	const bool same = wrote && Read(path, now).empty() && now == text;
	if (!same || MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
		(void)DeleteFileW(fresh.c_str());
		return wrote && !same ? "d2rloader.toml was changed just now, try again." : "d2rloader.toml could not be written.";
	}
	return {};
}

auto P(const std::string& s) -> const char* { return Pool.insert(s).first->c_str(); }

auto Rows() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Item> v;
	const std::lock_guard<std::mutex> guard(Lock);
	if (Problem.empty() && Total < SkPages::MostPages) {
		Item it = R(N("Pages in total", TomlSection, TomlKey, P(std::to_string(Total)), static_cast<float>(Total), static_cast<float>(SkPages::MostPages), 1.0f, U::Int));
		it.profile = false;   // never in a profile
		it.known   = false;   // never changed by "Default"
		v.push_back(it);
		if (Wrote > Total) v.push_back(X(P("\x01You set " + std::to_string(Wrote) + ", then something put " + std::to_string(Total) + " back. Set it again.")));
		v.push_back(X("Works after a restart of Diablo II."));
	} else {
		if (Total > 0) v.push_back(X(P(std::to_string(Total) + (Total == 1 ? " page is set." : " pages are set."))));
		v.push_back(X(P(Problem.empty() ? "More is not possible here." : "\x01Not possible: " + Problem)));
	}
	v.push_back(X("The loader warns: Diablo II may crash with more than"));
	v.push_back(X("about 500 pages."));
	v.push_back(X("Here the number only goes up. Fewer pages: in D2RLoader's"));
	v.push_back(X("own settings. Items on hidden pages stay in the stash file."));
	return v;
}

}  // namespace

auto SharedPagesIs(const char* file) noexcept -> bool { return file != nullptr && std::string_view(file) == SharedPagesFile; }

void SharedPagesInit(const D2RL::PluginContext* context) noexcept { Ctx = context; }

void SharedPagesRegister() {
	SkModel::Section s {};
	s.name  = "Shared Stash Pages";
	s.desc  = "D2RLoader's own setting: up to 999 shared stash pages.";
	s.enSection = ""; s.enKey = "";   // nothing to switch on or off
	s.items = Rows;
	s.group = SkModel::GroupOther;
	s.file  = SharedPagesFile;
	SkModel::RegisterSection(s);
}

void SharedPagesReload() noexcept {
	try {
		const std::lock_guard<std::mutex> guard(Lock);
		Look();
	} catch (...) { Problem = "d2rloader.toml could not be read."; }
}

auto SharedPagesValue(const char* fallback) noexcept -> std::string {
	try {
		const std::lock_guard<std::mutex> guard(Lock);
		return Total > 0 ? std::to_string(Total) : fallback != nullptr ? fallback : "";
	} catch (...) { return {}; }
}

auto SharedPagesSet(const std::string& value) noexcept -> std::string {
	try {
		const std::lock_guard<std::mutex> guard(Lock);
		const int total = std::atoi(value.c_str()), before = Total;
		const std::string why = Write(total);
		Look();
		if (!why.empty()) { Log(value + " not written: " + why); return why; }
		Wrote = total;
		Log(std::to_string(before) + " -> " + value + " in d2rloader.toml, after a restart");
		return {};
	} catch (...) { return "d2rloader.toml could not be written."; }
}

auto SharedPagesStatus() noexcept -> std::string {
	SharedPagesReload();
	try {
		const std::lock_guard<std::mutex> guard(Lock);
		return "shared stash pages: " + (Total > 0 ? std::to_string(Total) + " in d2rloader.toml" : std::string("not known"))
			+ (Wrote > 0 ? ", " + std::to_string(Wrote) + " set since the start" : "") + (Problem.empty() ? "" : ", slider off: " + Problem);
	} catch (...) { return {}; }
}
