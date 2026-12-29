// Skorbis Merc Bundle - settings file skorbis-merc-bundle.toml. The loader writes DefaultToml when the file is missing.
// Read at load and again whenever the file changes (D2RLoader 1.4.2+ tells us), so a change works at once.
//
// The Skorbis UI Bundle builds the pages in Options > Extensions from this file: [bundle] = the bundle's own box, every other
// section = a module with its on/off box (enabled). The comment above a section is the module's short text, the comment above a
// key its help text (a line that starts with CAREFUL above "enabled" = red), "Supported values" the choices, "# default x" behind a value what the Default profile sets.

#include "merc.h"

#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr const char* DefaultToml =
	"# Skorbis Merc Bundle - settings. Changes work at once, no restart needed.\n"
	"# Which extra slots your mercenary has (gloves, belt, boots, amulet, rings) is set in D2RMM: the data mod \"Skorbis Merc Bundle\".\n"
	"\n"
	"[bundle]\n"
	"enabled = true   # default true\n"
	"\n"
	"# No gear of your mercenary gets lost\n"
	"[gear_keeper]\n"
	"enabled = true   # default true\n"
	"# Gear in a slot you switched off in D2RMM goes into your inventory. No room = your mercenary keeps it.\n"
	"# CAREFUL: take the gear off the extra slots before you remove the bundle, or the game deletes it.\n"
	"return_gear = true   # default true\n"
	"# You hire a new mercenary: the old one's gear goes into your inventory, what does not fit lies on the ground next to you.\n"
	"# Off = only what the game or the loader does.\n"
	"hire_to_inventory = true   # default true\n"
	"\n"
	"# A Necromancer, hired from Tyrael\n"
	"[act_4_mercenary]\n"
	"# Tyrael sells him once the quest The Fallen Angel is done. Off = Tyrael sells nobody, a hired one stays.\n"
	"# CAREFUL: hire another mercenary before you remove this bundle. A character who has him, alive or dead, can not enter the game without it.\n"
	"enabled = true   # default true\n"
	"\n"
	"# A mercenary's aura is on at once\n"
	"[merc_auras]\n"
	"# After a hire, a resurrect or in a new game, for all your mercenaries. Off = the game starts it by chance, and only in a fight.\n"
	"enabled = true   # default true\n"
	"\n"
	"# Casters step back from monsters\n"
	"[keep_distance]\n"
	"# A monster comes close: the mercenary walks away from it, but stays near you, then casts again. Off = the game's way, he hardly moves.\n"
	"enabled = true   # default true\n"
	"# Which mercenaries do it. The ones of Act 2 and 5 fight hand to hand and never do, only the one of Act 5 who throws goes with Act 1 and 3.\n"
	"# Supported values: \"Act 4\", \"Act 1, 3 and 4\"\n"
	"who = \"Act 1, 3 and 4\"   # default Act 1, 3 and 4\n"
	"\n"
	"# No mercenary dies of poison in town\n"
	"[no_death_in_town]\n"
	"# Poison or fire from the field runs out while he stands in town, but does not kill him there. Outside he can die of it as always.\n"
	"enabled = true   # default true\n"
	"\n"
	"# Up to five mercenaries at the same time\n"
	"[several_mercenaries]\n"
	"# A hire adds a mercenary instead of replacing the old one. At everybody who hires: \"mercenary options\" = resurrect, hire, dismiss.\n"
	"# CAREFUL: your save keeps only the first one. The others and their gear are in the file .d2rlp beside it: always copy or restore both files together.\n"
	"enabled = true   # default true\n"
	"# How many you may have, with 1 a hire replaces as in the normal game. At the maximum a list asks who leaves for the new one.\n"
	"# Lower this or switch the module off and nobody is deleted: those without room wait with all gear and come back once there is room again.\n"
	"# Supported values: 1, 2, 3, 4, 5\n"
	"maximum = 5   # default 5\n"
	"# A small window asks (yes / no) before a mercenary is dismissed, in the menu and with the skill Unsummon.\n"
	"ask_before_dismiss = true   # default true\n";

std::mutex                         Lock;
std::map<std::string, std::string> Values;   // "section.key" -> value (quotes removed)
void (*Changed)() noexcept = nullptr;

auto Trim(std::string_view s) -> std::string_view {
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
	return s;
}

auto Parse(std::string_view text) -> std::map<std::string, std::string> {
	std::map<std::string, std::string> out;
	std::string_view section;
	while (!text.empty()) {
		const std::size_t end = text.find('\n');
		std::string_view line = text.substr(0, end);
		text = end == std::string_view::npos ? std::string_view {} : text.substr(end + 1);
		line = Trim(line.substr(0, line.find('#')));
		if (line.empty()) continue;
		if (line.front() == '[') {
			if (line.back() == ']') section = Trim(line.substr(1, line.size() - 2));
			continue;
		}
		const std::size_t eq = line.find('=');
		if (eq == std::string_view::npos) continue;
		std::string_view value = Trim(line.substr(eq + 1));
		if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
		out[std::string(section) + "." + std::string(Trim(line.substr(0, eq)))] = std::string(value);
	}
	return out;
}

auto Load(const D2RL::PluginContext* context) -> bool {
	std::string buffer(64 * 1024, '\0');
	if (!context->ReadConfig(buffer.data(), static_cast<std::uint32_t>(buffer.size()), nullptr)) return false;
	auto values = Parse(std::string_view(buffer.c_str()));
	std::lock_guard<std::mutex> guard(Lock);
	Values = std::move(values);
	return true;
}

// A file from an older version: the sections it does not know yet go in, each with its comments and before the one that follows it in
// DefaultToml. Nothing that stands there changes.
void AddNewSections(const D2RL::PluginContext* context) {
	std::string buffer(64 * 1024, '\0');
	if (!context->ReadConfig(buffer.data(), static_cast<std::uint32_t>(buffer.size()), nullptr)) return;
	std::string       file(buffer.c_str());
	const std::string all = std::string(DefaultToml) + "\n";
	const std::string eol = file.find("\r\n") == std::string::npos ? "\n" : "\r\n";
	struct Part { std::string head, name, text; };
	std::vector<Part> parts;
	for (std::size_t at = 0, end = 0; (end = all.find("\n\n", at)) != std::string::npos; at = end + 2) {
		const std::string text = all.substr(at, end + 2 - at);
		const std::size_t open = text.front() == '[' ? 0 : text.find("\n[");
		if (open == std::string::npos) continue;
		const std::size_t from = text.find('[', open);
		parts.push_back({text.substr(0, text.find('\n')), text.substr(from, text.find(']', from) + 1 - from), text});
	}
	const auto line = [&](const std::string& what) {   // where a line that starts like this begins
		std::size_t at = file.find(what);
		while (at != std::string::npos && at != 0 && file[at - 1] != '\n') at = file.find(what, at + 1);
		return at;
	};
	std::string added;
	for (std::size_t i = parts.size(); i-- > 0;) {
		if (line(parts[i].name) != std::string::npos) continue;
		std::string text;
		for (const char c : parts[i].text) text += c == '\n' ? eol : std::string(1, c);
		const std::size_t next = i + 1 < parts.size() ? line(parts[i + 1].head) : std::string::npos;
		if (next != std::string::npos) file.insert(next, text);
		else file += (file.empty() || file.back() == '\n' ? eol : eol + eol) + text.substr(0, text.size() - eol.size());
		added += " " + parts[i].name;
	}
	if (added.empty()) return;
	context->LogInfo(context->WriteConfig(file.c_str()) ? ("Settings: new in this version and added to your file:" + added + ".").c_str() : "Settings: the new sections could not be added to your file - they use the defaults.");
}

void __cdecl OnFileChanged(const D2RL::PluginContext* context, const D2RL::Config::ConfigChangedEvent*, void*) noexcept {
	try {
		if (Load(context) && Changed != nullptr) Changed();
	} catch (...) {
		context->LogInfo("Settings: reading the changed file failed - the old values stay.");
	}
}

}  // namespace

void CfgInit(const D2RL::PluginContext* context, void (*changed)() noexcept) noexcept {
	Changed = changed;
	try {
		if (!context->EnsureConfig(DefaultToml)) context->LogInfo("Settings: skorbis-merc-bundle.toml could not be created - using the defaults.");
		else if (AddNewSections(context); !Load(context)) context->LogInfo("Settings: skorbis-merc-bundle.toml could not be read - using the defaults.");
	} catch (...) {
		context->LogInfo("Settings: reading failed - using the defaults.");
	}
	if (const auto* api = context->GetApi(); D2RL::HasPluginApiField(api, D2RL::PluginApiRegisterConfigChangedListenerFieldEnd)) {
		D2RL::Config::ConfigChangedListener listener {};
		listener.structSize = D2RL::Config::ConfigChangedListenerSize;
		listener.callback   = OnFileChanged;
		D2RL::Config::ListenerHandle handle = D2RL::Config::InvalidHandle;
		if (api->registerConfigChangedListener(context, &listener, &handle) != D2RL::Config::Result::Success)
			context->LogInfo("Settings: changes need a restart (the loader took no file listener).");
	}
}

auto CfgText(const char* section, const char* key, const char* fallback) noexcept -> std::string {
	try {
		std::lock_guard<std::mutex> guard(Lock);
		const auto it = Values.find(std::string(section) + "." + key);
		if (it != Values.end()) return it->second;
	} catch (...) {
	}
	return fallback;
}

auto CfgBool(const char* section, const char* key, bool fallback) noexcept -> bool {
	const std::string value = CfgText(section, key, "");
	return value == "true" ? true : value == "false" ? false : fallback;
}
