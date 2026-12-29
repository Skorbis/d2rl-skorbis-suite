// Skorbis QoL Bundle - settings file skorbis-qol-bundle.toml. When it is missing, the loader writes the text made here from the settings
// pages (SkModel sections, settings_model.h): one list for the file, the defaults and Options > Extensions.
// Read at load and again whenever the file changes (D2RLoader 1.4.2+ tells us), so a change works at once.

#include "qol.h"
#include "settings_model.h"
#include "settings_takeover.h"
#include "sk_toml.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <string_view>

namespace {

// [bundle] = the bundle's own box, every other section = a module with its on/off box
auto DefaultToml() -> std::string {
	std::string t = "# Skorbis QoL Bundle - settings. Changes work at once, no restart needed, but for the ones that say so.\n\n[bundle]\nenabled = true   # default true\n";
	for (int s = 0; s < SkModel::SectionCount(); ++s) {
		const auto& sec = SkModel::Sections()[static_cast<std::size_t>(s)];
		t += std::string("\n# ") + sec.desc + "\n[" + sec.enSection + "]\n" + sec.enKey + " = " + sec.enDefault + "   # default " + sec.enDefault + "\n";
		std::string above;   // the name of a sub-row's row
		for (const auto& it : SkModel::Items(s)) {
			if (it.type == SkModel::T::Head) { t += std::string("# -- ") + it.label + " --\n"; continue; }
			if (it.type == SkModel::T::Text) { t += std::string("# ") + it.label + "\n"; continue; }
			if (!it.indent) above = it.label;
			t += "# " + (it.indent && !above.empty() ? above + ": " : std::string {}) + it.label + (it.restart ? " (needs a restart)" : "") + "\n";
			const bool quoted = it.type == SkModel::T::Enum;
			if (quoted) {
				t += "# Supported values:";
				for (std::size_t o = 0; o < it.options.size(); ++o) t += std::string(o == 0 ? " \"" : ", \"") + it.options[o].value + "\"";
				t += "\n";
			} else if (it.type == SkModel::T::Num) t += "# From " + SkModel::NumStore(it, it.min) + " to " + SkModel::NumStore(it, it.max) + "\n";
			const std::string def = quoted ? "\"" + std::string(it.def) + "\"" : it.def;
			t += std::string(it.key) + " = " + def + "   # default " + it.def + "\n";
		}
	}
	return t;
}

const D2RL::PluginContext*         Ctx = nullptr;
std::atomic<std::uint32_t>         Generation {1};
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
	Generation.fetch_add(1);
	return true;
}

void Use(const std::string& text) {
	auto values = Parse(text);
	std::lock_guard<std::mutex> guard(Lock);
	Values = std::move(values);
	Generation.fetch_add(1);
}

bool SizeUnsure = true;   // load only; until the files have been read, and for good if that fails

// Settings that were in the UI Bundle once come over (settings_takeover.h), then the file is read.
void FirstRead(const D2RL::PluginContext* context) {
	SkTakeOver::Files files;
	std::wstring      name;
	if (context->contextSize >= offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) && context->pluginConfigPath != nullptr) {
		files.own     = context->pluginConfigPath;
		files.ui      = files.own.parent_path() / L"skorbis-ui-bundle.toml";
		name          = files.own.filename().wstring();
		files.ownCopy = SkConfigCopyPath(name);
		files.uiCopy  = SkConfigCopyPath(L"skorbis-ui-bundle.toml");
	}
	const auto taken = SkTakeOver::Look(files, DefaultToml());
	SizeUnsure = taken.sizeUnsure;
	if (!taken.log.empty()) context->LogInfo(("Settings: " + taken.log).c_str());
	bool filed = true;
	if (taken.what == SkTakeOver::Do::Create && !context->EnsureConfig(taken.text.c_str())) {
		filed = false;
		context->LogInfo("Settings: skorbis-qol-bundle.toml could not be created.");
	}
	if (taken.what == SkTakeOver::Do::Write) {
		filed = context->WriteConfig(taken.text.c_str());
		if (!filed) context->LogInfo("Settings: skorbis-qol-bundle.toml could not be written.");
	}
	// At every start, not only after a change: a D2RMM Install wipes the file, and without the Safeguards Bundle this copy is the only one. A file that does
	// not say the size of the Charm Inventory never gets over a copy (settings_takeover.h).
	if (filed && taken.what != SkTakeOver::Do::OnlyUse && !taken.sizeUnsure && !name.empty()) SkConfigCopy(name);
	if (taken.what == SkTakeOver::Do::OnlyUse || !filed || !Load(context)) Use(taken.text);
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
	Ctx = context;
	Changed = changed;
	try {
		SkConfigCopyInit(context);
		FirstRead(context);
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

auto CfgFloat(const char* section, const char* key, float fallback) noexcept -> float {
	const std::string value = CfgText(section, key, "");
	char* end = nullptr;
	const float f = std::strtof(value.c_str(), &end);
	return end != value.c_str() ? f : fallback;
}

auto CfgCharmSizeUnsure() noexcept -> bool { return SizeUnsure; }
auto CfgGeneration() noexcept -> std::uint32_t { return Generation.load(); }
void CfgTouch() noexcept { Generation.fetch_add(1); }

void CfgRead() noexcept {
	try {
		if (Ctx != nullptr) (void)Load(Ctx);
	} catch (...) {
	}
}

// settings_model.h: our sections only read our own toml
auto SkModelCfg(const char*, const char* section, const char* key, const char* fallback) noexcept -> std::string { return CfgText(section, key, fallback); }
