// Skorbis UI Bundle - what the data mod installed (mod_files.h).

#include "mod_files.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace SkMod {

auto LowerW(std::wstring text) -> std::wstring {
    for (wchar_t& c : text) c = static_cast<wchar_t>(towlower(c));
    return text;
}

// <game>\mods\<mod> from this DLL's path (<game>\mods\<mod>\d2rloader\plugins\d2rl-skorbis-ui-bundle.dll).
auto Directory() -> std::wstring {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&Directory), &self)) {
        return {};
    }
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(self, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return {};
    const std::wstring text(path, length);
    const std::size_t at = LowerW(text).rfind(L"\\d2rloader\\plugins\\");
    return at == std::wstring::npos ? std::wstring{} : text.substr(0, at);
}

auto LeafName(const std::wstring& dir) -> std::wstring {
    const std::size_t slash = dir.find_last_of(L"\\/");
    return slash == std::wstring::npos ? dir : dir.substr(slash + 1);
}

auto ParentDir(const std::wstring& dir) -> std::wstring {
    const std::size_t slash = dir.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : dir.substr(0, slash);
}

// the folder of the layouts, empty = it can't be looked into
static auto Layouts() -> std::wstring {
    const std::wstring dir = Directory();
    if (dir.empty()) return {};
    const std::wstring mpq   = dir + L"\\" + LeafName(dir) + L".mpq";
    const DWORD        attrs = GetFileAttributesW(mpq.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) return {};
    return mpq + L"\\data\\global\\ui\\layouts\\";
}

auto HasLayout(const wchar_t* file) -> Tri {
    const std::wstring folder = Layouts();
    if (folder.empty()) return Tri::Unknown;
    const DWORD found = GetFileAttributesW((folder + file).c_str());
    return found != INVALID_FILE_ATTRIBUTES && (found & FILE_ATTRIBUTE_DIRECTORY) == 0 ? Tri::Yes : Tri::No;
}

auto LayoutNames(const wchar_t* file, const char* widget) -> Tri {
    const Tri there = HasLayout(file);
    if (there != Tri::Yes) return there;
    std::ifstream in(std::filesystem::path(Layouts() + file), std::ios::binary);
    if (!in) return Tri::Unknown;
    const std::string text {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return text.find('"' + std::string(widget) + '"') != std::string::npos ? Tri::Yes : Tri::No;
}

}  // namespace SkMod
