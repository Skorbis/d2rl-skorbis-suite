// Offline tests of the settings file (src/config.cpp, src/sk_toml.cpp): a pretend loader and a real file in the temporary folder. What must never happen: a file
// that is there but can not be read gets written, and it and its copy shrink to one key.
// Build: cmake ... -DSKORBIS_TESTS=ON, target config_test; run it, exit code 0 = all good.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

// the copies go into the test's own folder, never into the player's Saved Games
static std::wstring Saved;
static auto PretendSaved(const GUID&, DWORD, HANDLE, PWSTR* out) -> HRESULT { *out = Saved.data(); return S_OK; }
#define SHGetKnownFolderPath PretendSaved
#define CoTaskMemFree(x) (void)(x)
#include "../src/sk_toml.cpp"
#undef CoTaskMemFree
#undef SHGetKnownFolderPath
#include "../src/config.cpp"

namespace fs = std::filesystem;
static int Failed = 0, Checks = 0, Written = 0, Logged = 0;
#define CHECK(x) do { ++Checks; if (!(x)) { ++Failed; std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static auto Text(const fs::path& p) -> std::string { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
static void Put(const fs::path& p, const std::string& text) { std::ofstream(p, std::ios::binary | std::ios::trunc) << text; }

// as the loader does it: false for a file that is missing and for one it can not read
static auto __cdecl Read(const D2RL::PluginContext* c, char* out, std::uint32_t size, std::uint32_t* need) noexcept -> bool {
	std::ifstream f(fs::path(c->pluginConfigPath), std::ios::binary);
	if (!f) return false;
	const std::string text(std::istreambuf_iterator<char>(f), {});
	if (need != nullptr) *need = static_cast<std::uint32_t>(text.size() + 1);
	if (out == nullptr || size < text.size() + 1) return false;
	std::memcpy(out, text.c_str(), text.size() + 1);
	return true;
}
static auto __cdecl Write(const D2RL::PluginContext* c, const char* text) noexcept -> bool { ++Written; Put(c->pluginConfigPath, text); return true; }
static void __cdecl Note(const D2RL::PluginContext*, const char*) noexcept { ++Logged; }

int main() {
	const fs::path dir = fs::temp_directory_path() / ("skorbis-config-test-" + std::to_string(GetCurrentProcessId())), file = dir / "skorbis-ui-bundle.toml";
	fs::create_directories(dir);
	Saved = (dir / "saved").wstring();
	const fs::path copy = dir / "saved" / "Diablo II Resurrected" / "mods" / "Test" / "Skorbis" / "config-copies" / "skorbis-ui-bundle.toml";
	const std::wstring path = file.wstring();
	D2RL::PluginApi api {};
	api.apiSize     = sizeof(api);
	api.readConfig  = Read;
	api.writeConfig = Write;
	api.logInfo     = Note;
	D2RL::PluginContext context {};
	context.contextSize      = sizeof(context);
	context.api              = &api;
	context.activeMod        = "Test";
	context.pluginConfigPath = path.c_str();
	std::string text;

	// no file yet: one may be made
	CHECK(SkTomlFile(file, text) == SkFile::Missing);
	CHECK(SkTomlFile(dir / "nowhere" / "x.toml", text) == SkFile::Missing);
	CHECK(SkTomlFile(dir, text) == SkFile::Unreadable);
	SkorbisCfgInit(&context);
	CHECK(SkorbisCfgReadable());
	CHECK(SkorbisCfgSet("inventory_slots", "first_places", "2") && Written == 1 && SkorbisCfg("inventory_slots", "first_places", "") == "2");
	// the folder of a mod that has none yet is not made for a copy
	CHECK(!fs::exists(dir / "saved"));
	const fs::path mod = dir / "saved" / "Diablo II Resurrected" / "mods" / "Test";
	fs::create_directories(mod);
	CHECK(SkorbisCfgSet("inventory_slots", "first_places", "2") && Text(copy) == Text(file));
	// The file is wiped by a D2RMM Install and no guard is there: at the start the whole copy comes back
	const std::string all = "# mine\n[stash_slots]\nslot2 = \"none\"   # here\n";
	Put(copy, all);
	fs::remove(file);
	SkorbisCfgInit(&context);
	CHECK(Text(file) == all && SkorbisCfg("stash_slots", "slot2", "") == "none");
	CHECK(SkorbisCfgSet("bundle", "enabled", "true") && SkTomlRead(Text(copy))["stash_slots"]["slot2"] == "none");
	for (const std::string& empty : {std::string(), std::string("\r\n"), std::string(200, '\0')}) {   // there but empty, a power cut
		Put(file, empty);
		Put(copy, all);
		SkorbisCfgInit(&context);
		CHECK(Text(file) == all && Text(copy) == all && SkorbisCfg("stash_slots", "slot2", "") == "none");
	}
	Put(file, "");                                                                  // file and copy empty: nothing to take, nothing to say
	Put(copy, "");
	Logged = 0;
	SkorbisCfgInit(&context);
	CHECK(Text(file).empty() && Logged == 0);
	fs::remove(file);
	SkorbisCfgInit(&context);
	CHECK(Logged == 0);
	Put(copy, all);
	Put(file, "[bundle]\nenabled = true\n");                                      // a file that is there is never touched
	Put(copy, all);
	SkorbisCfgInit(&context);
	CHECK(Text(file) == "[bundle]\nenabled = true\n" && SkorbisCfg("stash_slots", "slot2", "") == "");
	fs::remove(file);                                                               // reset by hand: file and copy deleted
	fs::remove(copy);
	SkorbisCfgInit(&context);
	CHECK(!fs::exists(file) && SkorbisCfg("stash_slots", "slot2", "") == "");
	{   // the copy is there and can not be put back: it is not written over
		Put(copy, all);
		const HANDLE hold = CreateFileW(copy.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
		CHECK(hold != INVALID_HANDLE_VALUE);
		SkorbisCfgInit(&context);
		CloseHandle(hold);
		CHECK(!fs::exists(file) && SkorbisCfgSet("bundle", "enabled", "true") && Text(copy) == all);
		fs::remove(file);
		SkorbisCfgInit(&context);
		CHECK(Text(file) == all);
	}
	// The file is wiped while the game runs: the new one goes over its copy, and the old settings of the Charm Inventory come along. Nothing else does.
	const std::string old = "[stash_slots]\nslot2 = \"none\"\n\n[charm_inventory]\nsize = \"10x6\"   # mine\nallow_inventory_charms = true\nstart_item_list = \"\"\n";
	for (const bool emptied : {false, true}) {
		Put(copy, old);
		if (emptied) Put(file, ""); else fs::remove(file);
		SkorbisCfgReload();
		CHECK(SkorbisCfgSet("inventory_slots", "first_places", "2"));
		auto made = SkTomlRead(Text(file));
		CHECK(made["charm_inventory"] == SkTomlRead(old)["charm_inventory"] && made["inventory_slots"]["first_places"] == "2" && !made.contains("stash_slots"));
		CHECK(Text(copy) == Text(file) && SkorbisCfg("charm_inventory", "size", "") == "10x6");
	}
	// a file that is there keeps what it has, also without that section
	Put(copy, old);
	Put(file, "[bundle]\nenabled = true\n");
	CHECK(SkorbisCfgSet("bundle", "enabled", "false") && !SkTomlRead(Text(file)).contains("charm_inventory"));
	{   // the copy can not be read: it is not written over
		Put(copy, old);
		fs::remove(file);
		const HANDLE hold = CreateFileW(copy.c_str(), GENERIC_READ, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
		CHECK(hold != INVALID_HANDLE_VALUE && SkorbisCfgSet("inventory_slots", "first_places", "2"));
		CloseHandle(hold);
		CHECK(Text(copy) == old);
	}
	// a file with settings: one key changes, the rest stays
	const std::string full = "# mine\n[stash_slots]\nslot2 = \"qol.identify\"   # here\n\n[bundle]\nenabled = true\n";
	Put(file, full);
	SkorbisCfgReload();
	CHECK(SkorbisCfgSet("stash_slots", "slot3", "none"));
	const std::string now = Text(file);
	CHECK(now.find("# mine") == 0 && now.find("slot2 = \"qol.identify\"   # here\nslot3 = \"none\"\n") != std::string::npos && now.find("enabled = true") != std::string::npos);
	CHECK(Text(copy) == now);
	// another program has it open and lets nobody in
	const HANDLE held = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
	CHECK(held != INVALID_HANDLE_VALUE);
	Written = Logged = 0;
	CHECK(SkTomlFile(file, text) == SkFile::Unreadable);
	CHECK(!SkorbisCfgSet("bundle", "enabled", "false") && Written == 0 && Logged == 1);
	SkorbisCfgReload();
	CHECK(!SkorbisCfgReadable() && SkorbisCfg("stash_slots", "slot2", "") == "qol.identify");   // the values stay
	CloseHandle(held);
	CHECK(Text(file) == now && Text(copy) == now);
	CHECK(SkorbisCfgSet("bundle", "enabled", "false") && SkorbisCfgReadable() && !SkorbisBundleOn() && Text(file).find("qol.identify") != std::string::npos);
	// an empty file is a file that can be read
	Put(file, "");
	CHECK(SkTomlFile(file, text) == SkFile::Read && text.empty());
	fs::remove(copy);
	CHECK(SkorbisCfgSet("bundle", "enabled", "true") && Text(file) == "\n[bundle]\nenabled = true");

	std::error_code ec;
	fs::remove_all(dir, ec);
	std::printf("%d checks, %d failed\n", Checks, Failed);
	return Failed == 0 ? 0 : 1;
}
