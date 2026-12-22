// Skorbis Safeguards Bundle - the link between Options > Extensions and the bundles that hand their settings to it.
//
// The Skorbis UI Bundle publishes the service "extensions-settings" (extensions_api.h). When the tab is first needed (every
// plugin is loaded by then) we acquire it and register one "remote" section per UI module (group 0, header = the service's
// bundle name); its rows, stand-down notes and "applied" calls go through the service each time (SkModel::Remote()).
// The UI's settings file skorbis-ui-bundle.toml is the tab's main file (HostCfg*): we read and write it ourselves (one line at
// a time, every comment stays) and tell the UI through applied(); its config copy is refreshed for the Plugin Settings Guard.
// An OLD UI Bundle (before 0.15.0: no service, its own Extensions tab) = we stand down, the old UI runs the tab (TabMode::OldUi).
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
const SkExt::Table*                     Api  = nullptr;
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
	there = false;
	if (p.empty()) return {};
	std::ifstream f(p, std::ios::binary);
	if (!f) return {};
	there = true;
	return std::string(std::istreambuf_iterator<char>(f), {});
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
	if (Api == nullptr) return v;
	const std::int32_t n = Api->items(r, nullptr, 0);
	if (n <= 0 || n > 4096) return v;
	std::vector<SkExt::Item> buf(static_cast<std::size_t>(n));
	const std::int32_t got = Api->items(r, buf.data(), n);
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
		v.push_back(std::move(i));
	}
	return v;
}
auto RemoteNote(int r) -> const char* { return Api != nullptr ? PNull(Api->note(r)) : nullptr; }
void RemoteApplied(int r) { if (Api != nullptr) Api->applied(r); }

auto Acquire() -> bool {
	if (Comm == nullptr) return false;
	D2RL::PluginCommunication::AcquireServiceRequest rq {};
	rq.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	rq.providerPluginId = SkExt::ProviderId;
	rq.name             = SkExt::ServiceName;
	rq.minimumVersion   = SkExt::Version;
	rq.minimumTableSize = sizeof(SkExt::Table);
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (Comm->acquireService(Ctx, &rq, &got) != D2RL::PluginCommunication::Result::Success || got.table == nullptr) return false;
	Api = static_cast<const SkExt::Table*>(got.table);
	return true;
}

}  // namespace

void ExtLinkInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
	try {
		// our own toml: made the first time, with the profile in use the UI Bundle kept until 0.14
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
		if (Acquire()) {
			auto& groups = SkModel::Groups();
			if (Api->bundleName != nullptr && Api->bundleName() != nullptr) groups[0].name = Api->bundleName();
			SkModel::Remote() = {RemoteItems, RemoteNote, RemoteApplied};
			const std::int32_t n = Api->sectionCount();
			for (std::int32_t i = 0; i < n && i < 64; ++i) {
				SkExt::Section s {};
				if (!Api->section(i, &s)) continue;
				SkModel::Section sec {};
				sec.name = P(s.name); sec.desc = P(s.desc);
				sec.enSection = P(s.enSection); sec.enKey = P(s.enKey);
				sec.enDefault = P(s.enDefault != nullptr ? s.enDefault : "true"); sec.enOff = P(s.enOff != nullptr ? s.enOff : "false");
				sec.restart = s.restart != 0;
				sec.dataPanel = PNull(s.dataPanel); sec.dataWidget = PNull(s.dataWidget);
				sec.group = 0;
				sec.remote = i;
				SkModel::RegisterSection(sec);
			}
			SkModel::SortSections();
			Status = std::string(groups[0].name) + " " + (Api->bundleVersion != nullptr && Api->bundleVersion() != nullptr ? Api->bundleVersion() : "?")
				+ ": " + std::to_string(n) + " sections through the service";
			Mode = static_cast<int>(inputOk ? TabMode::Full : TabMode::NoInput);
		} else {
			const std::string ui = LoadedPluginVersion(SkExt::ProviderId);
			if (!ui.empty()) {
				Status = "Skorbis UI Bundle " + ui + " has no settings service (older than 0.15.0): it runs its own Extensions tab, ours stays off";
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

auto ExtLinkConnected() noexcept -> bool { return Api != nullptr; }
auto ExtLinkStatus() noexcept -> std::string { std::lock_guard<std::mutex> g(Once); return Status; }

void HostCfgReload() noexcept {
	try {
		bool there = false;
		Toml t = SkTomlRead(ReadFile(HostPath(), there));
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

auto HostCfgSet(const char* section, const char* key, const std::string& value, int quote) noexcept -> bool {
	try {
		const auto path = HostPath();
		if (path.empty()) return false;
		{
			std::lock_guard<std::mutex> g(HostLock);
			bool there = false;
			const std::string out = SkTomlSet(ReadFile(path, there), section, key, value, quote);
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
		const std::string out = SkTomlSet(ReadOwn(), section, key, value, 1);
		if (!Ctx->WriteConfig(out.c_str())) { Log("could not write skorbis-safeguards-bundle.toml"); return false; }
		Own = SkTomlRead(out);
	} catch (...) { return false; }
	SkConfigCopy(OwnFile);
	return true;
}
