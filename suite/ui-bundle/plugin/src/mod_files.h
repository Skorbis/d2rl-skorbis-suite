// Skorbis UI Bundle - what the data mod installed: is a layout file there? (mod_files.cpp)
#pragma once

#include <string>

namespace SkMod {

enum class Tri { No, Yes, Unknown };

auto LowerW(std::wstring text) -> std::wstring;
auto LeafName(const std::wstring& dir) -> std::wstring;
auto ParentDir(const std::wstring& dir) -> std::wstring;
auto Directory() -> std::wstring;   // <game>\mods\<mod>, empty = not found

// file = a path below global\ui\layouts. D2RMM writes the mod unpacked; a packed <mod>.mpq (a file) can't be looked into -> Unknown.
auto HasLayout(const wchar_t* file) -> Tri;

// Does this layout file name the widget? No = the file is not there or has no such text. Reads the whole file: once at the start, not in a loop.
auto LayoutNames(const wchar_t* file, const char* widget) -> Tri;

}  // namespace SkMod
