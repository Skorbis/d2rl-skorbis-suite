// Skorbis Safeguards Bundle - the link between Options > Extensions and the bundles that hand their settings to it.
//
// Any other Skorbis bundle can publish the same service: then its pages in its own group come from there (ExtLinkOtherBundle, called by
// other_plugins.cpp), saved in its own <id>.toml; the bundle sees the changed file by itself. Without the service: built from its toml.
//
// The Skorbis UI Bundle publishes the service "extensions-settings" (extensions_api.h). When the tab is first needed (every
// plugin is loaded by then) we acquire it and register one "remote" section per UI module (group 0, header = the service's
// bundle name); its rows, stand-down notes and "applied" calls go through the service each time (SkModel::Remote()).
// The UI's settings file skorbis-ui-bundle.toml is the tab's main file (HostCfg*): we read and write it ourselves (one line at
// a time, every comment stays) and tell the UI through applied(); its config copy is refreshed for the Plugin Settings Guard.
// An OLD UI Bundle (no service, its own Extensions tab) = we stand down, the old UI runs the tab (TabMode::OldUi).
// Our own toml skorbis-safeguards-bundle.toml keeps [extensions] profile (the profile in use); the first time it is missing the
// old value from skorbis-ui-bundle.toml [extensions] profile is taken over.

#include "safeguards.h"
#include "extensions_api.h"
#include "settings_model.h"

#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

// settings_model.h: "" = the service bundle's toml, else another plugin's
auto SkModelCfg(const char* file, const char* section, const char* key, const char* fallback) noexcept -> std::string {
	return file == nullptr || file[0] == '\0' ? HostCfg(section, key, fallback) : OtherCfg(file, section, key, fallback);
}

namespace {

constexpr const wchar_t* HostFile = L"skorbis-ui-bundle.toml";
constexpr const wchar_t* OwnFile  = L"skorbis-safeguards-bundle.toml";

const D2RL::PluginContext*              Ctx  = nullptr;
const D2RL::PluginCommunicationService* Comm = nullptr;
const SkExt::Table*                     Api  = nullptr;   // the UI Bundle's
struct RemoteSection { const SkExt::Table* api; std::int32_t index; bool own; };   // own: saved in its own toml, not in the main one
std::vector<RemoteSection>              Remotes;           // SkModel::Section::remote = the place in here
std::mutex Once;
int        Mode = -1;   // TabMode, -1 = not decided yet
std::string Status = "not asked yet";

using Toml = std::map<std::string, std::map<std::string, std::string>>;
std::mutex HostLock, OwnLock, PoolLock;
Toml Host, Own;
bool HostThere = false;

std::set<std::string> Pool;   // stable c_str() for the remote sections and rows (SkModel keeps const char*)
auto P(const char* s) -> const char* {
	std::lock_guard<std::mutex> g(PoolLock);
	return Pool.insert(s != nullptr ? s : "").first->c_str();
}
auto PNull(const char* s) -> const char* { return s != nullptr ? P(s) : nullptr; }

void Log(const std::string& s) { if (Ctx != nullptr) Ctx->LogInfo(("Extensions link: " + s).c_str()); }

auto HostPath() -> std::filesystem::path {
	const std::wstring d = OtherCfgDir();
	return d.empty() ? std::filesystem::path {} : std::filesystem::path(d) / HostFile;
}
auto ReadFile(const std::filesystem::path& p, bool& there) -> std::string {
	std::string text;
	there = !p.empty() && SkTomlFile(p, text) == SkFile::Read;
	return text;
}
auto ReadOwn() -> std::string {
	if (Ctx == nullptr) return {};
	std::uint32_t need = 0;
	std::string buf(64 * 1024, '\0');
	if (!Ctx->ReadConfig(buf.data(), static_cast<std::uint32_t>(buf.size()), &need)) {
		if (need == 0 || need > 1024 * 1024) return {};
		buf.assign(need + 1, '\0');
		if (!Ctx->ReadConfig(buf.data(), static_cast<std::uint32_t>(buf.size()), &need)) return {};
	}
	buf.resize(std::strlen(buf.c_str()));
	return buf;
}

// ---- remote sections ------------------------------------------------------------------------------------------------
auto RemoteItems(int r) -> std::vector<SkModel::Item> {
	std::vector<SkModel::Item> v;
	if (r < 0 || r >= static_cast<int>(Remotes.size())) return v;
	const auto [api, index, own] = Remotes[static_cast<std::size_t>(r)];
	const std::int32_t n = api->items(index, nullptr, 0);
	if (n <= 0 || n > 4096) return v;
	std::vector<SkExt::Item> buf(static_cast<std::size_t>(n));
	const std::int32_t got = api->items(index, buf.data(), n);
	if (got <= 0) return v;
	for (std::int32_t k = 0; k < got && k < n; ++k) {
		const SkExt::Item& x = buf[static_cast<std::size_t>(k)];
		SkModel::Item i {x.type >= 0 && x.type <= 5 ? static_cast<SkModel::T>(x.type) : SkModel::T::Text, P(x.label), P(x.section), P(x.key), P(x.def)};
		for (std::int32_t o = 0; x.options != nullptr && o < x.optionCount; ++o) i.options.push_back({P(x.options[o].value), P(x.options[o].shown)});
		i.min = x.min; i.max = x.max; i.step = x.step;
		i.unit = x.unit >= 0 && x.unit <= 5 ? static_cast<SkModel::U>(x.unit) : SkModel::U::Raw;
		i.indent = x.indent != 0;
		i.restart = x.restart != 0;
		i.unique = PNull(x.unique);
		i.quoted = own && (i.type == SkModel::T::Enum || i.type == SkModel::T::Colour);
		v.push_back(std::move(i));
	}
	return v;
}
auto RemoteNote(int r) -> const char* { return r >= 0 && r < static_cast<int>(Remotes.size()) ? PNull(Remotes[static_cast<std::size_t>(r)].api->note(Remotes[static_cast<std::size_t>(r)].index)) : nullptr; }
void RemoteApplied(int r) { if (r >= 0 && r < static_cast<int>(Remotes.size())) Remotes[static_cast<std::size_t>(r)].api->applied(Remotes[static_cast<std::size_t>(r)].index); }

auto Acquire(const char* id) -> const SkExt::Table* {
	if (Comm == nullptr) return nullptr;
	D2RL::PluginCommunication::AcquireServiceRequest rq {};
	rq.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	rq.providerPluginId = id;
	rq.name             = SkExt::ServiceName;
	rq.minimumVersion   = SkExt::Version;
	rq.minimumTableSize = sizeof(SkExt::Table);
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (Comm->acquireService(Ctx, &rq, &got) != D2RL::PluginCommunication::Result::Success || got.table == nullptr) return nullptr;
	return static_cast<const SkExt::Table*>(got.table);
}
// every section of a bundle becomes one of ours; file = "" for the main toml, else the plugin id; the number of them
auto Register(const SkExt::Table* api, int group, const char* file) -> std::int32_t {
	SkModel::Remote() = {RemoteItems, RemoteNote, RemoteApplied};
	const std::int32_t n = api->sectionCount();
	for (std::int32_t i = 0; i < n && i < 64; ++i) {
		SkExt::Section s {};
		if (!api->section(i, &s)) continue;
		SkModel::Section sec {};
		sec.name = P(s.name); sec.desc = P(s.desc);
		sec.enSection = P(s.enSection); sec.enKey = P(s.enKey);
		sec.enDefault = P(s.enDefault != nullptr ? s.enDefault : "true"); sec.enOff = P(s.enOff != nullptr ? s.enOff : "false");
		sec.restart = s.restart != 0;
		sec.dataPanel = PNull(s.dataPanel); sec.dataWidget = PNull(s.dataWidget);
		sec.group = group;
		sec.file = P(file);
		sec.remote = static_cast<int>(Remotes.size());
		Remotes.push_back({api, i, file[0] != '\0'});
		SkModel::RegisterSection(sec);
	}
	return n;
}

}  // namespace

void ExtLinkInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
	try {
		// our own toml: made the first time, with the profile in use the UI Bundle once kept
		bool ownThere = false;
		if (context->contextSize >= offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) && context->pluginConfigPath != nullptr) {
			std::error_code ec;
			ownThere = std::filesystem::exists(std::filesystem::path(context->pluginConfigPath), ec);
		}
		if (!ownThere) {
			bool hostThere = false;
			const Toml old = SkTomlRead(ReadFile(HostPath(), hostThere));
			std::string profile;
			if (const auto s = old.find("extensions"); s != old.end()) if (const auto k = s->second.find("profile"); k != s->second.end()) profile = k->second;
			const std::string text = "# Skorbis Safeguards Bundle - Options > Extensions. The game's Options window writes this file.\n"
				"[extensions]\n"
				"# The profile in use (Options > Extensions > Profile): \"\" = Custom, \"Default\" = the defaults, else a saved profile's name.\n"
				"profile = \"" + profile + "\"\n";
			if (!context->EnsureConfig(text.c_str())) Log("skorbis-safeguards-bundle.toml could not be made.");
			else if (!profile.empty()) Log("profile in use \"" + profile + "\" taken over from skorbis-ui-bundle.toml.");
		}
		std::lock_guard<std::mutex> g(OwnLock);
		Own = SkTomlRead(ReadOwn());
	} catch (...) {
		Log("reading skorbis-safeguards-bundle.toml failed - profile shown as Custom.");
	}
}

auto ExtLinkDecide(bool inputOk) noexcept -> TabMode {
	std::lock_guard<std::mutex> g(Once);
	if (Mode >= 0) return static_cast<TabMode>(Mode);
	try {
		HostCfgReload();
		if (Api = Acquire(SkExt::ProviderId); Api != nullptr) {
			auto& groups = SkModel::Groups();
			if (Api->bundleName != nullptr && Api->bundleName() != nullptr) groups[0].name = Api->bundleName();
			const std::int32_t n = Register(Api, 0, "");
			SkModel::SortSections();
			Status = std::string(groups[0].name) + " " + (Api->bundleVersion != nullptr && Api->bundleVersion() != nullptr ? Api->bundleVersion() : "?")
				+ ": " + std::to_string(n) + " sections through the service";
			Mode = static_cast<int>(inputOk ? TabMode::Full : TabMode::NoInput);
		} else {
			const std::string ui = LoadedPluginVersion(SkExt::ProviderId);
			if (!ui.empty()) {
				Status = "Skorbis UI Bundle " + ui + " is an old one without a settings service: it runs its own Extensions tab, ours stays off";
				Mode = static_cast<int>(TabMode::OldUi);
			} else {
				Status = "no Skorbis UI Bundle loaded";
				Mode = static_cast<int>(inputOk ? TabMode::Full : TabMode::NoInput);
			}
		}
	} catch (...) {
		Status = "the service could not be read";
		Mode = static_cast<int>(inputOk ? TabMode::Full : TabMode::NoInput);
	}
	Log(Status);
	return static_cast<TabMode>(Mode);
}

auto ExtLinkOtherBundle(const char* id, int group) noexcept -> bool {
	try {
		const SkExt::Table* const api = Acquire(id);
		return api != nullptr && Register(api, group, id) > 0;
	} catch (...) { return false; }
}

auto ExtLinkConnected() noexcept -> bool { return Api != nullptr; }
auto ExtLinkStatus() noexcept -> std::string { std::lock_guard<std::mutex> g(Once); return Status; }

void HostCfgReload() noexcept {
	try {
		std::string text;
		const auto path = HostPath();
		const auto file = path.empty() ? SkFile::Missing : SkTomlFile(path, text);
		if (file == SkFile::Unreadable) return;   // the values stay
		const bool there = file == SkFile::Read;
		Toml t = SkTomlRead(text);
		std::lock_guard<std::mutex> g(HostLock);
		Host = std::move(t);
		HostThere = there;
	} catch (...) {}
}

auto HostCfg(const char* section, const char* key, const char* fallback) noexcept -> std::string {
	try {
		std::lock_guard<std::mutex> g(HostLock);
		if (auto s = Host.find(section); s != Host.end())
			if (auto k = s->second.find(key); k != s->second.end()) return k->second;
	} catch (...) {}
	return fallback != nullptr ? fallback : "";
}

auto HostCfgNames(const std::string& value) noexcept -> bool {
	std::lock_guard<std::mutex> g(HostLock);
	for (const auto& [section, keys] : Host) for (const auto& [key, one] : keys) if (one == value) return true;
	return false;
}

auto HostCfgSet(const char* section, const char* key, const std::string& value, int quote) noexcept -> bool {
	try {
		const auto path = HostPath();
		if (path.empty()) return false;
		{
			std::lock_guard<std::mutex> g(HostLock);
			std::string text;
			if (SkTomlFile(path, text) == SkFile::Unreadable) { Log(std::string("skorbis-ui-bundle.toml could not be read, so [") + section + "] " + key + " was not written"); return false; }
			const std::string out = SkTomlSet(text, section, key, value, quote);
			std::ofstream f(path, std::ios::binary | std::ios::trunc);
			f << out;
			if (!f.good()) { Log("could not write skorbis-ui-bundle.toml"); return false; }
			f.close();
			Host = SkTomlRead(out);
			HostThere = true;
		}
		SkConfigCopy(HostFile);
		return true;
	} catch (...) { return false; }
}

auto HostCfgText() noexcept -> std::string {
	try { bool there = false; return ReadFile(HostPath(), there); } catch (...) { return {}; }
}

auto HostCfgExists() noexcept -> bool { std::lock_guard<std::mutex> g(HostLock); return HostThere; }

auto OwnCfg(const char* section, const char* key, const char* fallback) noexcept -> std::string {
	try {
		std::lock_guard<std::mutex> g(OwnLock);
		if (auto s = Own.find(section); s != Own.end())
			if (auto k = s->second.find(key); k != s->second.end()) return k->second;
	} catch (...) {}
	return fallback != nullptr ? fallback : "";
}

auto OwnCfgSet(const char* section, const char* key, const std::string& value) noexcept -> bool {
	try {
		if (Ctx == nullptr) return false;
		std::lock_guard<std::mutex> g(OwnLock);
		std::string text = ReadOwn(), again;
		if (text.empty() && Ctx->pluginConfigPath != nullptr) {
			if (SkTomlFile(Ctx->pluginConfigPath, again) == SkFile::Unreadable) { Log(std::string("skorbis-safeguards-bundle.toml could not be read, so ") + key + " was not written"); return false; }
			text = again;
		}
		const std::string out = SkTomlSet(text, section, key, value, 1);
		if (!Ctx->WriteConfig(out.c_str())) { Log("could not write skorbis-safeguards-bundle.toml"); return false; }
		Own = SkTomlRead(out);
	} catch (...) { return false; }
	SkConfigCopy(OwnFile);
	return true;
}
