// Skorbis UI Bundle - shared settings helper.
//
// One cached parse of skorbis-ui-bundle.toml: SkorbisCfg("section", "key", "default") returns the value text (quotes removed).
// SkorbisCfgSet writes one key back into the file, keeping every other line and comment as it is (adds the key, or the whole
// section, when missing), then reloads the cache. Thread-safe; ReadConfig / WriteConfig are plain file calls (any thread).
// Options > Extensions (Skorbis Safeguards Bundle) writes this file from outside: the service's "applied" call and, on
// D2RLoader 1.4.2+, the loader's config-changed notice make the bundle re-read it (SkorbisCfgWatch).

#include "bundle.h"

#include <cstddef>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace {

const D2RL::PluginContext*                                  Ctx = nullptr;
std::mutex                                                  Lock;
std::map<std::string, std::map<std::string, std::string>>  Values;
std::atomic<std::uint32_t>                                  Generation {0};

auto ReadText() -> std::string {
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

void Parse(const std::string& text) {
	auto v = SkTomlRead(text);
	std::lock_guard<std::mutex> g(Lock);
	Values = std::move(v);
	Generation.fetch_add(1);
}

// D2RLoader 1.4.2+ (UI thread): the file changed. Our own writes (SDK) are parsed already; a change from outside = re-read + apply.
void __cdecl OnFileChanged(const D2RL::PluginContext*, const D2RL::Config::ConfigChangedEvent* e, void*) noexcept {
	if (e != nullptr && e->cause == D2RL::Config::ConfigChangedCause::Write) return;
	try {
		Parse(ReadText());
		ExtensionsApplyAll();
	} catch (...) {}
}

}  // namespace

void SkorbisCfgInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	SkConfigCopyInit(context);
	try { Parse(ReadText()); } catch (...) {}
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
	try { Parse(ReadText()); } catch (...) {}
}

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
	const std::string out = SkTomlSet(ReadText(), section, key, value, quote);
	if (!Ctx->WriteConfig(out.c_str())) return false;
	Parse(out);
	// the copy outside D2RMM's reach (aaa-plugin-settings-guard puts it back after an Install)
	if (Ctx->contextSize >= offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) && Ctx->pluginConfigPath != nullptr) {
		const wchar_t* p = Ctx->pluginConfigPath;
		const wchar_t* name = p;
		for (const wchar_t* q = p; *q != 0; ++q) if (*q == L'\\' || *q == L'/') name = q + 1;
		SkConfigCopy(name);
	}
	return true;
}
