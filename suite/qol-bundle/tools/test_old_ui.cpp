// Checks plugin/src/old_ui.h without the game (S = the SDK's include folder):
//   cl /nologo /std:c++20 /EHsc /W4 /utf-8 /I ..\plugin\src /I S test_old_ui.cpp && test_old_ui.exe [new=<DLL> | old=<DLL> ...]
// new= / old= : real builds of d2rl-skorbis-ui-bundle.dll and what they must count as.
#include "old_ui.h"

#include <string>

namespace {
int Bad = 0;
void Check(const std::string& what, bool good) {
	std::printf("%s  %s\n", good ? "ok " : "BAD", what.c_str());
	if (!good) ++Bad;
}
}  // namespace

int main(int argc, char** argv) {
	struct Case { bool mark; const char* version; bool old; };
	constexpr Case Cases[] = {
		// the old count: no export
		{false, "0.11.0", true}, {false, "0.14.0", true}, {false, "0.15.1", true}, {false, "0.15.3", true}, {false, "0.16.0-dev.44", true}, {false, "0.16.3", true},
		{false, "0.17.0", true}, {false, "0.17.1", true}, {false, "0.17.1-dev.3", true}, {false, "0.17.2-dev.11", false}, {false, "0.17.3", false},
		{false, "0.17.4-dev.33", false}, {false, "0.18.0-dev.1", false},
		// the new count: the export is there, the number does not count
		{true, "0.11.0-dev.1", false}, {true, "0.11.0", false}, {true, "0.11.12", false}, {true, "0.12.0", false}, {true, "0.15.0", false}, {true, "0.17.1", false},
		{true, "1.0.0", false}, {true, "10.2.0", false}, {true, nullptr, false},
		// nothing to read
		{false, nullptr, true}, {false, "", true}, {false, "new", true},
	};
	for (const auto& c : Cases)
		Check(std::string("UI ") + (c.version != nullptr ? c.version : "(no version)") + (c.mark ? " with" : " without") + " the export: " + (c.old ? "old" : "new"),
			SkOldUi::IsOld(c.mark, c.version) == c.old);

	Check("no UI Bundle: not decided, the marks are on", SkOldUi::Look(-1, nullptr) == -1);
	Check("decided once: it stays (old)", SkOldUi::Look(1, nullptr) == 1);
	Check("decided once: it stays (new)", SkOldUi::Look(0, nullptr) == 0);
	Check("a DLL that is no plugin and has no export counts as old", SkOldUi::Look(-1, GetModuleHandleW(L"kernel32.dll")) == 1);

	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		const bool old = arg.rfind("old=", 0) == 0;
		if (!old && arg.rfind("new=", 0) != 0) { Check("what is " + arg + "?", false); continue; }
		// Loaded but not started: no code of it runs but the function that returns its info. So this is also the state before its start, in any load order.
		const HMODULE ui = LoadLibraryExA(arg.c_str() + 4, nullptr, DONT_RESOLVE_DLL_REFERENCES);
		if (ui == nullptr) { Check(arg + ": can not be loaded", false); continue; }
		Check(arg, SkOldUi::Look(SkOldUi::Look(-1, nullptr), ui) == (old ? 1 : 0));   // first a look without it, then it comes
		FreeLibrary(ui);
	}
	std::printf(Bad == 0 ? "all fine\n" : "%d BAD\n", Bad);
	return Bad == 0 ? 0 : 1;
}
