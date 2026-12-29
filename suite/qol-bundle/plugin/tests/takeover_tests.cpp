// Settings that come over from the UI Bundle (settings_takeover.cpp), with real files in a folder below the temp folder. No game.
//   takeover_tests [a real skorbis-ui-bundle.toml of Skorbis Suite 0.1.0]
//   takeover_tests old [how many]     the histories of starts without the copy at every start and without the UI Bundle's carrying over: must report faults
#include "../src/charm_page_rule.h"
#include "../src/settings_takeover.h"
#include "../src/sk_toml.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <random>
#include <string>
#include <utility>

namespace fs = std::filesystem;
using SkTakeOver::Do;

namespace {

int  Checks = 0, Faults = 0;
void Check(bool ok, const std::string& what) {
	++Checks;
	if (!ok) { ++Faults; std::printf("  FAULT: %s\n", what.c_str()); }
}

const std::string Defaults = "# defaults\n[bundle]\nenabled = true\n\n[charm_inventory]\nenabled = true   # default true\nsize = \"default\"   # default default\nallow_inventory_charms = false\n\n[perfect]\nenabled = true\nframe = \"gold\"\n";
fs::path Dir;
struct Set {
	SkTakeOver::Files f {Dir / "own.toml", Dir / "copy-own.toml", Dir / "ui.toml", Dir / "copy-ui.toml"};
	Set() { for (const auto* p : {&f.own, &f.ownCopy, &f.ui, &f.uiCopy}) fs::remove(*p); }
};
void Write(const fs::path& p, const std::string& text) { std::ofstream(p, std::ios::binary) << text; }
auto Text(const fs::path& p) -> std::string { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
auto Charms(const std::string& size) -> std::string { return "[other]\nx = 1\n[charm_inventory]\nenabled = true\nsize = \"" + size + "\"\nstart_item_list = \"cm1,cm2\"\nallow_inventory_charms = true\n"; }
auto Get(const std::string& text, const char* section, const char* key) -> std::string {
	auto t = SkTomlRead(text);
	return t[section].contains(key) ? t[section][key] : "(none)";
}
auto Size(const SkTakeOver::Taken& t) -> std::string { return Get(t.text, "charm_inventory", "size"); }
struct Lock {   // another program has the file for itself
	HANDLE h;
	explicit Lock(const fs::path& p) : h(CreateFileW(p.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr)) { Check(h != INVALID_HANDLE_VALUE, "the test locks a file"); }
	~Lock() { CloseHandle(h); }
	Lock(const Lock&) = delete;
	auto operator=(const Lock&) -> Lock& = delete;
};

void EverySize() {
	for (const auto& s : SkCharmPage::Sizes) {
		const std::string size = s.key;
		for (int source = 0; source < 4; ++source) for (const bool ownThere : {false, true}) {
			Set set;
			const fs::path* at[] = {&set.f.own, &set.f.ownCopy, &set.f.ui, &set.f.uiCopy};
			Write(*at[source], Charms(size));
			// the ones behind it say something else: they must not win
			for (int later = source + 1; later < 4; ++later) Write(*at[later], Charms(size == "half" ? "triple" : "half"));
			if (source != 0 && ownThere) Write(set.f.own, "[bundle]\nenabled = false   # mine\n[lock]\nmode = \"all\"\n");
			const auto t    = SkTakeOver::Look(set.f, Defaults);
			const auto name = "size " + size + " from source " + std::to_string(source) + (ownThere ? ", own file older" : ", no own file");
			Check(Size(t) == size && !t.sizeUnsure, name + ": " + Size(t));
			Check(Get(t.text, "charm_inventory", "allow_inventory_charms") == "true" && Get(t.text, "charm_inventory", "start_item_list") == "cm1,cm2", name + ": all keys come over");
			Check(t.what == (source == 0 ? Do::Nothing : ownThere ? Do::Write : Do::Create), name + ": what is written");
			Check(source == 0 || t.log.find(", size " + size + ".") != std::string::npos, name + ": the log names it: " + t.log);
			if (source != 0 && ownThere) Check(Get(t.text, "lock", "mode") == "all" && Get(t.text, "bundle", "enabled") == "false" && t.text.find("# mine") != std::string::npos, name + ": the rest of the own file stays");
			// the second start: only the own file counts
			if (t.what != Do::Nothing) Write(set.f.own, t.text);
			for (int k = 1; k < 4; ++k) Write(*at[k], Charms(size == "six" ? "half" : "six"));
			const auto again = SkTakeOver::Look(set.f, Defaults);
			Check(again.what == Do::Nothing && Size(again) == size && (again.log.empty() || again.log.find("BadInventory") != std::string::npos), name + ": the second start asks nobody");
		}
	}
}
void Nothing() {
	Set set;
	const auto t = SkTakeOver::Look(set.f, Defaults);
	Check(t.what == Do::Create && t.text == Defaults && !t.sizeUnsure, "a fresh start: the defaults");
	const auto none = SkTakeOver::Look({}, Defaults);
	Check(none.text == Defaults && !none.sizeUnsure, "no paths at all: the defaults");
	Write(set.f.ui, "[perfect]\nframe = \"blue\"\n");
	const auto p = SkTakeOver::Look(set.f, Defaults);
	Check(p.what == Do::Create && Get(p.text, "perfect", "frame") == "blue" && Size(p) == "default", "Perfect Items come over alone");
	Write(set.f.own, "[perfect]\nframe = \"red\"\n[charm_inventory]\nenabled = false\nsize = \"six\"\n");
	const auto mine = SkTakeOver::Look(set.f, Defaults);
	Check(mine.what == Do::Nothing && Get(mine.text, "perfect", "frame") == "red" && Get(mine.text, "charm_inventory", "enabled") == "false", "the own file wins");
}
void Whole() {   // a D2RMM Install wiped the settings folder and no guard put the file back: all settings come from our own copy, not only the two sections
	const std::string mine = "# mine\n[map_signs]\nshrines_wells = \"names\"   # here\ndistance = 30\n\n" + Charms("double") + "[perfect]\nframe = \"blue\"\n";
	Set set;
	Write(set.f.ownCopy, mine);
	Write(set.f.ui, Charms("half"));
	const auto t = SkTakeOver::Look(set.f, Defaults);
	Check(t.what == Do::Create && t.text == mine && !t.sizeUnsure, "own file missing, its copy is good: the whole copy, letter by letter");
	Check(t.log.find("all settings") != std::string::npos && t.log.find(", size double.") != std::string::npos, "the log says so: " + t.log);
	for (const std::string& empty : {std::string(), std::string("\r\n \t\n"), std::string(300, '\0')}) {   // a power cut
		Write(set.f.own, empty);
		const auto e = SkTakeOver::Look(set.f, Defaults);
		Check(e.what == Do::Write && e.text == mine && !e.sizeUnsure && e.log.find("is empty") != std::string::npos, "own file there but empty (" + std::to_string(empty.size()) + " bytes): the whole copy: " + e.log);
	}
	Write(set.f.own, "# all mine\n");
	Check(SkTakeOver::Look(set.f, Defaults).text != mine, "a file with a comment in it is not empty");
	Write(set.f.own, "[charm_inventory]\nenabled = true\nsize = \"double\"\n[perfect]\nframe = \"gold\"\n");
	const auto reset = SkTakeOver::Look(set.f, Defaults);
	Check(reset.what == Do::Nothing && Get(reset.text, "map_signs", "distance") == "(none)" && Get(reset.text, "perfect", "frame") == "gold", "own file there, set back by the player: the copy brings nothing back");
	fs::remove(set.f.own);
	fs::remove(set.f.ownCopy);
	fs::remove(set.f.ui);
	Check(SkTakeOver::Look(set.f, Defaults).text == Defaults, "file and copy deleted by the player: the defaults");
	// the copy is from a QoL Bundle that did not have the two sections yet
	Write(set.f.ownCopy, "[lock]\nmode = \"all\"\n");
	Write(set.f.ui, Charms("triple"));
	const auto older = SkTakeOver::Look(set.f, Defaults);
	Check(older.what == Do::Create && Get(older.text, "lock", "mode") == "all" && Size(older) == "triple" && !older.sizeUnsure, "a copy of an older QoL Bundle: its settings, and the size of the UI Bundle");
	fs::remove(set.f.ui);
	const auto alone = SkTakeOver::Look(set.f, Defaults);
	Check(Get(alone.text, "lock", "mode") == "all" && Size(alone) == "default" && !alone.sizeUnsure, "the same without the UI Bundle: the default size stands in the file");
	Write(set.f.ownCopy, mine);
	const Lock lock(set.f.ownCopy);
	const auto held = SkTakeOver::Look(set.f, Defaults);
	Check(held.what == Do::OnlyUse && held.sizeUnsure, "own file missing, its copy not readable: nothing is written, so nothing gets over the copy");
}
void Half() {   // cut anywhere: never a size that is smaller than what was there, never silently
	const std::string whole = "[lock]\nmode = \"all\"\n" + Charms("triple");
	for (std::size_t cut = 0; cut <= whole.size(); ++cut) {
		Set set;
		Write(set.f.own, whole.substr(0, cut));
		Write(set.f.ownCopy, whole);
		const auto t = SkTakeOver::Look(set.f, Defaults);
		Check(Size(t) == "triple" || t.sizeUnsure, "own file cut at " + std::to_string(cut) + ": " + Size(t));
		fs::remove(set.f.ownCopy);
		const auto alone = SkTakeOver::Look(set.f, Defaults);
		const auto size  = Get(whole.substr(0, cut), "charm_inventory", "size");
		const auto name  = "own file cut at " + std::to_string(cut) + ", no copy";
		// cut between two sections it looks like a file of an older QoL Bundle: only that one is taken for good
		const auto last  = whole.substr(0, cut).substr(whole.substr(0, cut).rfind('\n') + 1);
		const bool older = cut >= std::string("[lock]").size() && cut <= whole.find("[charm_inventory]") && (last.empty() || last.front() != '[' || last.back() == ']');
		Check(Size(alone) == "triple" || alone.sizeUnsure != older, name + ", size \"" + size + "\": " + (older ? "the default" : "the biggest page"));
		if (alone.what != Do::Nothing) Write(set.f.own, alone.text);
		if (alone.sizeUnsure) {
			Write(set.f.own, SkTomlSet(Text(set.f.own), "lock", "mode", "gear", 1));   // the player changes something else
			Check(SkTakeOver::Look(set.f, Defaults).sizeUnsure, name + ": still not sure at the next start");
			Write(set.f.own, SkTomlSet(Text(set.f.own), "charm_inventory", "size", "triple", 1));   // he chooses the size
			const auto chosen = SkTakeOver::Look(set.f, Defaults);
			Check(!chosen.sizeUnsure && Size(chosen) == "triple" && chosen.log.empty(), name + ": the size is chosen, all is well");
		}
	}
}
void Broken() {   // the guard has copied the broken file over the good copy before we load
	const std::string nul(300, '\0'), head = "[bundle]\nenabled = true\n[charm_inventory]\n";
	for (const auto& [what, text] : std::map<std::string, std::string> {{"0 bytes", ""}, {"full of zero bytes", nul}, {"cut in the section's name", "[bundle]\nenabled = true\n[charm_inv"}, {"cut after the section's name", head},
			{"cut before the size", head + "enabled = true\n"}, {"cut in the size's name", head + "enabled = true\nsi"}, {"cut after size =", head + "enabled = true\nsize = "}, {"cut in the size", head + "size = \"10x"}}) {
		Set set;
		Write(set.f.own, text);
		Write(set.f.ownCopy, text);
		const auto t = SkTakeOver::Look(set.f, Defaults);
		Check(t.sizeUnsure && Size(t) == "unknown" && !t.log.empty(), "own file and its copy " + what + ": not sure, size " + Size(t));
		fs::remove(set.f.own);
		Check(SkTakeOver::Look(set.f, Defaults).sizeUnsure, "own file missing, its copy " + what + ": not sure");
		Write(set.f.own, text);
		Write(set.f.ui, Charms("double"));
		const auto ui = SkTakeOver::Look(set.f, Defaults);
		Check(ui.sizeUnsure, "own file and its copy " + what + ", the UI Bundle's old size may be smaller than ours was: not sure");
		Check(ui.log.find("double") == std::string::npos && ui.log.find("is not sure") != std::string::npos, "own file and its copy " + what + ": the log names no size as taken over: " + ui.log);
		Write(set.f.ownCopy, Charms("six"));
		const auto kept = SkTakeOver::Look(set.f, Defaults);
		Check(!kept.sizeUnsure && Size(kept) == "six" && kept.what == Do::Write, "own file " + what + ", its copy is good: " + Size(kept));
	}
	// the UI Bundle's file only has the keys that were changed once
	Set set;
	Write(set.f.ui, "[charm_inventory]\nallow_inventory_charms = true\n");
	const auto part = SkTakeOver::Look(set.f, Defaults);
	Check(!part.sizeUnsure && Size(part) == "default" && Get(part.text, "charm_inventory", "allow_inventory_charms") == "true", "a section of the UI Bundle without a size is the default");
	Write(set.f.own, "[bundle]\nenabled = true\n[lock]\nmode = \"all\"\n");
	const auto older = SkTakeOver::Look(set.f, Defaults);
	Check(!older.sizeUnsure && Size(older) == "default" && older.what == Do::Write, "the file of an older QoL Bundle gets a size, so that a missing one always means something");
	Write(set.f.ui, "");
	Check(SkTakeOver::Look(set.f, Defaults).sizeUnsure, "the UI Bundle's file emptied by a power cut, nobody else knows: not sure");
}
void ForthAndBack() {   // the older UI Bundle had a bigger page meanwhile
	for (const bool copyOnly : {false, true}) {
		Set set;
		Write(set.f.own, Charms("six"));
		Write(copyOnly ? set.f.uiCopy : set.f.ui, Charms("triple"));
		const auto t = SkTakeOver::Look(set.f, Defaults);
		Check(t.what == Do::Nothing && Size(t) == "six" && !t.sizeUnsure && t.log.find("BadInventory") != std::string::npos, "our own size counts, but the log says that the other one is bigger: " + t.log);
		Write(copyOnly ? set.f.uiCopy : set.f.ui, Charms("half"));
		Check(SkTakeOver::Look(set.f, Defaults).log.empty(), "a smaller one is not worth a word");
	}
}
// Up to 8 starts one after the other: updates, a D2RMM Install that wipes the settings, the way back to 0.1.0, a bigger size, a file that a power cut broke, with and
// without the guard of the Safeguards Bundle. Charms lie in the last cell of the page. Never a page that is smaller than that without a word.
//   old = as it was: a copy only after a change, and the UI Bundle's new file simply goes over its copy (the UI Bundle's part is in its config_test.cpp)
void Histories(bool old, int runs) {
	std::mt19937               random(5);
	std::map<std::string, int> refused;
	int                        starts = 0, unsure = 0, told = 0;
	const auto index = [](const std::string& size) { for (int i = 0; i < 6; ++i) if (size == SkCharmPage::Sizes[i].key) return i; return 1; };
	const auto copy  = [](const fs::path& from, const fs::path& to) { if (fs::exists(from)) fs::copy_file(from, to, fs::copy_options::overwrite_existing); };
	for (int run = 0; run < runs; ++run) {
		Set               set;
		const auto&       f = set.f;
		const bool        guard = run % 2 == 0, uiFirst = run % 5 == 0;
		bool              newUi = false, qol = false;
		unsigned          w = 0, h = 0;
		std::string       story = std::string(guard ? "guard" : "no guard") + (uiFirst ? ", UI first" : "");
		for (int step = 0; step < 8; ++step) {
			const auto event = random() % 6;
			if (event == 0) { newUi = true; story += "; new UI"; }
			if (event == 1) { newUi = qol = true; story += "; new UI + QoL"; }
			if (event == 2 && random() % 3 == 0) { newUi = qol = false; story += "; back to 0.1.0"; }
			if (event == 3) { fs::remove(f.own); fs::remove(f.ui); story += "; Install"; }
			if (event == 4 && qol && random() % 4 == 0 && Text(f.own).find("[charm_inventory]") != std::string::npos) {
				const std::string was = Text(f.own);
				const auto        at  = was.find("[charm_inventory]") + 3;
				Write(f.own, random() % 2 == 0 ? std::string() : was.substr(0, at + random() % (was.size() - at)));
				story += "; power cut";
			}
			if (guard) for (const auto& [file, kept] : {std::pair {f.own, f.ownCopy}, std::pair {f.ui, f.uiCopy}}) { if (!fs::exists(file)) copy(kept, file); copy(file, kept); }
			const auto uiMark = [&] {   // the new UI Bundle writes the first key into its file
				if (!newUi || Text(f.ui).find("first_places") != std::string::npos) return;
				std::string text = SkTomlSet(Text(f.ui), "inventory_slots", "first_places", "2", 1);
				if (!old && Text(f.ui).empty()) for (auto was = SkTomlRead(Text(f.uiCopy)); const auto& [key, value] : was["charm_inventory"]) text = SkTomlSet(text, "charm_inventory", key.c_str(), value, -1);
				Write(f.ui, text);
				copy(f.ui, f.uiCopy);
			};
			if (!old && newUi && !fs::exists(f.ui)) copy(f.uiCopy, f.ui);   // the new UI Bundle takes its whole copy back
			if (uiFirst) uiMark();
			int  page = 5;   // the new UI Bundle alone holds the biggest one
			bool window = !newUi || qol;
			std::string log;
			if (qol) {
				const auto t = SkTakeOver::Look(f, Defaults);
				if (t.what == Do::Create || t.what == Do::Write) Write(f.own, t.text);
				if (old ? t.what == Do::Write : t.what != Do::OnlyUse && !t.sizeUnsure) copy(f.own, f.ownCopy);
				if (!t.sizeUnsure) page = index(Size(t));
				else { window = false; ++unsure; }
				log = t.log;
			} else if (!newUi) page = index(Get(Text(f.ui), "charm_inventory", "size"));
			if (!uiFirst) uiMark();
			++starts;
			if (SkCharmPage::Sizes[page].w < w || SkCharmPage::Sizes[page].h < h) {
				if (qol && log.find("BadInventory") != std::string::npos) ++told;
				else ++refused[qol ? "new QoL" : "0.1.0 itself"];
				if (qol) Check(log.find("BadInventory") != std::string::npos, story + ": page " + SkCharmPage::Sizes[page].key + ", the character is refused without a word");
				break;
			}
			if (!window) continue;
			w = std::max(w, SkCharmPage::Sizes[page].w); h = std::max(h, SkCharmPage::Sizes[page].h);   // now the last cell is used
			if (random() % 2 == 0) continue;
			const int to = 1 + static_cast<int>(random() % 5);   // a bigger size in the options, for the next start
			if (SkCharmPage::Sizes[to].w < w || SkCharmPage::Sizes[to].h < h) continue;
			const fs::path& file = qol ? f.own : f.ui;
			Write(file, SkTomlSet(Text(file), "charm_inventory", "size", SkCharmPage::Sizes[to].key, 1));
			if (guard) copy(file, qol ? f.ownCopy : f.uiCopy);   // Options > Extensions is a part of the Safeguards Bundle; without it the player does it by hand
			story += std::string("; size ") + SkCharmPage::Sizes[to].key;
		}
	}
	std::printf("histories: %d starts, %d with the size not known, refused with the line in the log %d, without a word: QoL %d (0.1.0 itself %d)\n", starts, unsure, told, refused["new QoL"], refused["0.1.0 itself"]);
	Check(starts > 8 * runs / 2 && unsure > runs / 100 && told > 0, "the histories have all of it in them");
}
void NotReadable() {
	{
		Set set;
		Write(set.f.own, Charms("double"));
		Write(set.f.ownCopy, Charms("double") + "[lock]\nmode = \"all\"\n");
		const Lock lock(set.f.own);
		const auto t = SkTakeOver::Look(set.f, Defaults);
		Check(t.what == Do::OnlyUse && Size(t) == "double" && Get(t.text, "lock", "mode") == "all" && !t.sizeUnsure, "own file not readable: its copy counts, nothing is written");
	}
	{
		Set set;
		Write(set.f.own, Charms("double"));
		const Lock lock(set.f.own);
		const auto t = SkTakeOver::Look(set.f, Defaults);
		Check(t.what == Do::OnlyUse, "own file not readable, no copy: nothing is written");
		Check(t.sizeUnsure, "own file not readable, no copy: the biggest page");
	}
	{
		Set set;
		Write(set.f.own, Charms("double"));
		Write(set.f.ui, Charms("half"));
		const Lock lock(set.f.own);
		Check(SkTakeOver::Look(set.f, Defaults).sizeUnsure, "own file not readable, only the old file of the UI Bundle says a size: the biggest page");
	}
	for (const bool copy : {false, true}) {
		Set set;
		Write(set.f.ui, Charms("double"));
		if (copy) Write(set.f.uiCopy, Charms("double"));
		const Lock lock(set.f.ui);
		const auto t = SkTakeOver::Look(set.f, Defaults);
		Check(t.what == Do::OnlyUse && t.sizeUnsure, "UI file not readable: the biggest page, no file is made, the next start asks again");
	}
}
void Real(const char* path) {
	const std::string text = Text(path);
	const auto        was  = SkTomlRead(text);
	Check(was.contains("charm_inventory"), "the file of 0.1.0 has the section");
	if (!was.contains("charm_inventory")) return;
	Set set;
	Write(set.f.ui, text);
	const auto t = SkTakeOver::Look(set.f, Defaults);
	for (const auto& [key, value] : was.at("charm_inventory")) Check(Get(t.text, "charm_inventory", key.c_str()) == value, "0.1.0: " + key + " = " + value);
	Check(Text(set.f.ui) == text, "0.1.0: its file is not changed");
	std::printf("file of 0.1.0: %zu keys, size %s\n", was.at("charm_inventory").size(), Size(t).c_str());
}

}  // namespace

auto main(int argc, char** argv) -> int {
	Dir = fs::temp_directory_path() / ("skorbis-takeover-" + std::to_string(GetCurrentProcessId()));
	fs::create_directories(Dir);
	const bool old = argc > 1 && std::string(argv[1]) == "old";
	if (!old) { EverySize(); Nothing(); Whole(); Half(); Broken(); ForthAndBack(); NotReadable(); }
	Histories(old, argc > 2 ? std::atoi(argv[2]) : 600);
	if (argc > 1 && !old) Real(argv[1]);
	std::printf("%d checks, %d faults\n", Checks, Faults);
	std::error_code ec;
	fs::remove_all(Dir, ec);
	return Faults != 0 ? 1 : 0;
}
