// Skorbis UI Bundle - shared settings helper.
//
// One cached parse of skorbis-ui-bundle.toml: SkorbisCfg("section", "key", "default") returns the value text (quotes removed).
// SkorbisCfgSet writes one key back into the file, keeping every other line and comment as it is (adds the key, or the whole
// section, when missing), then reloads the cache. A file that is there but can not be read is never written. Thread-safe; ReadConfig / WriteConfig are plain file calls (any thread).
// Options > Extensions (Skorbis Safeguards Bundle) writes this file from outside: the service's "applied" call and, on
// D2RLoader 1.4.2+, the loader's config-changed notice make the bundle re-read it (SkorbisCfgWatch).

#include "bundle.h"
#include "settings_model.h"

#include <cstddef>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace {

const D2RL::PluginContext*                                  Ctx = nullptr;
std::mutex                                                  Lock;
std::map<std::string, std::map<std::string, std::string>>  Values;
std::atomic<std::uint32_t>                                  Generation {0};

std::atomic_bool                                            Readable {false};
bool                                                        CopyStuck = false;   // the file was gone and its copy could not be put back: this session never writes over that copy

auto ConfigPath() -> const wchar_t* {
	return Ctx != nullptr && Ctx->contextSize >= offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) ? Ctx->pluginConfigPath : nullptr;
}
auto FromLoader() -> std::string {   // "" = no file, an empty one, or the loader could not read it
	if (Ctx == nullptr) return {};
	std::uint32_t need = 0;
	std::string buffer(128 * 1024, '\0');
	if (!Ctx->ReadConfig(buffer.data(), static_cast<std::uint32_t>(buffer.size()), &need)) {
		if (need == 0 || need > 4 * 1024 * 1024) return {};
		buffer.assign(need + 1, '\0');
		if (!Ctx->ReadConfig(buffer.data(), static_cast<std::uint32_t>(buffer.size()), &need)) return {};
	}
	buffer.resize(std::strlen(buffer.c_str()));
	return buffer;
}
auto ReadText(std::string& text) -> bool {   // false = the file is there and can not be read now
	text = FromLoader();
	if (text.empty() && ConfigPath() != nullptr) Readable.store(SkTomlFile(ConfigPath(), text) != SkFile::Unreadable);
	else Readable.store(!text.empty());
	return Readable.load();
}

void Parse(const std::string& text) {
	auto v = SkTomlRead(text);
	std::lock_guard<std::mutex> g(Lock);
	Values = std::move(v);
	Generation.fetch_add(1);
}
auto Load() -> bool {   // not readable = the values stay as they are
	std::string text;
	if (!ReadText(text)) return false;
	Parse(text);
	return true;
}

// D2RLoader 1.4.2+ (UI thread): the file changed. Our own writes (SDK) are parsed already; a change from outside = re-read + apply.
void __cdecl OnFileChanged(const D2RL::PluginContext*, const D2RL::Config::ConfigChangedEvent* e, void*) noexcept {
	if (e != nullptr && e->cause == D2RL::Config::ConfigChangedCause::Write) return;
	try {
		if (Load()) ExtensionsApplyAll();
	} catch (...) {}
}

}  // namespace

// settings_model.h: our sections only read our own toml
auto SkModelCfg(const char*, const char* section, const char* key, const char* fallback) noexcept -> std::string {
	return SkorbisCfg(section, key, fallback);
}

void ExtensionsApplyAll() noexcept {
	for (int s = 0; s < SkModel::SectionCount(); ++s) {
		try { SkModel::Applied(s); } catch (...) {}
	}
}

void SkorbisCfgInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	SkConfigCopyInit(context);
	// The file is gone (a D2RMM Install, and no Plugin Settings Guard that puts it back) or empty (a power cut): its copy comes back, as the guard would do.
	CopyStuck = false;
	try {
		const auto  empty = [](const std::string& t) { return t.find_first_not_of(std::string_view(" \t\r\n\0", 5)) == std::string::npos; };
		std::string text, kept;
		const auto  state = ConfigPath() != nullptr ? SkTomlFile(ConfigPath(), text) : SkFile::Unreadable;
		if (state == SkFile::Missing || (state == SkFile::Read && empty(text))) {
			const std::wstring name = std::filesystem::path(ConfigPath()).filename().wstring();
			const auto         copy = SkTomlFile(SkConfigCopyPath(name), kept);
			const bool         good = copy == SkFile::Read && !empty(kept);
			const bool         back = good && (state == SkFile::Missing ? SkConfigBack(name) > 0 : context->WriteConfig(kept.c_str()));
			CopyStuck = copy == SkFile::Unreadable || (good && !back);
			if (back) context->LogInfo((std::string("Settings: skorbis-ui-bundle.toml was ") + (state == SkFile::Missing ? "not there" : "empty") + ", all settings taken from its copy.").c_str());
		}
	} catch (...) {}
	try { if (!Load()) context->LogInfo("Settings: skorbis-ui-bundle.toml could not be read - using the defaults."); } catch (...) {}
}

void SkorbisCfgWatch(const D2RL::PluginContext* context) noexcept {
	const auto* api = context->GetApi();
	if (!D2RL::HasPluginApiField(api, D2RL::PluginApiRegisterConfigChangedListenerFieldEnd)) {
		context->LogInfo("Skorbis UI Bundle: this D2RLoader has no config-changed notice - hand edits of the toml need a restart (Options > Extensions still applies at once).");
		return;
	}
	D2RL::Config::ConfigChangedListener listener {};
	listener.structSize = D2RL::Config::ConfigChangedListenerSize;
	listener.callback   = OnFileChanged;
	D2RL::Config::ListenerHandle handle = D2RL::Config::InvalidHandle;
	if (api->registerConfigChangedListener(context, &listener, &handle) != D2RL::Config::Result::Success)
		context->LogInfo("Skorbis UI Bundle: the loader took no config-changed listener - hand edits of the toml need a restart.");
}

void SkorbisCfgReload() noexcept {
	try { (void)Load(); } catch (...) {}
}

auto SkorbisCfgReadable() noexcept -> bool { return Readable.load(); }

auto SkorbisCfgGeneration() noexcept -> std::uint32_t {
	return Generation.load();
}

auto SkorbisCfg(const char* section, const char* key, const char* fallback) noexcept -> std::string {
	std::lock_guard<std::mutex> g(Lock);
	if (auto s = Values.find(section); s != Values.end())
		if (auto k = s->second.find(key); k != s->second.end()) return k->second;
	return fallback != nullptr ? fallback : "";
}

auto SkorbisCfgBool(const char* section, const char* key, bool fallback) noexcept -> bool {
	const std::string v = SkorbisCfg(section, key, fallback ? "true" : "false");
	return v == "true" || v == "1" || v == "on" || v == "yes";
}

auto SkorbisCfgFloat(const char* section, const char* key, float fallback) noexcept -> float {
	const std::string v = SkorbisCfg(section, key, "");
	if (v.empty()) return fallback;
	char* endp = nullptr;
	const float f = std::strtof(v.c_str(), &endp);
	return endp != v.c_str() ? f : fallback;
}

// [bundle] enabled = the bundle's own on/off box in Options > Extensions; every module reads it.
auto SkorbisBundleOn() noexcept -> bool {
	return SkorbisCfgBool("bundle", "enabled", true);
}

auto SkorbisCfgSet(const char* section, const char* key, const std::string& value, int quote) noexcept -> bool {
	if (Ctx == nullptr) return false;
	std::string text;
	if (!ReadText(text)) {
		Ctx->LogInfo((std::string("Settings: skorbis-ui-bundle.toml could not be read, so [") + section + "] " + key + " was not written.").c_str());
		return false;
	}
	std::string out = SkTomlSet(text, section, key, value, quote);
	const wchar_t* const p = ConfigPath();
	const wchar_t* name = p;
	for (const wchar_t* q = p; q != nullptr && *q != 0; ++q) if (*q == L'\\' || *q == L'/') name = q + 1;
	// A new file would go over the copy of the old one. The Charm Inventory had its settings here once, and the QoL Bundle still asks for them (their size:
	// a page smaller than the one in the save = the character does not load). So they come along; every other setting is new.
	bool copy = name != nullptr && !CopyStuck;
	if (copy && text.empty()) {
		std::string old;
		const auto  state = SkTomlFile(SkConfigCopyPath(name), old);
		if (state == SkFile::Unreadable) copy = false;
		constexpr const char* Charms = "charm_inventory";
		auto was = SkTomlRead(old);
		for (const auto& [k, v] : was[Charms]) if (k != key || std::string_view(section) != Charms) out = SkTomlSet(out, Charms, k.c_str(), v, -1);
	}
	if (!Ctx->WriteConfig(out.c_str())) return false;
	Parse(out);
	// the copy outside D2RMM's reach (aaa-plugin-settings-guard puts it back after an Install)
	if (copy) SkConfigCopy(name);
	return true;
}
