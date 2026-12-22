// Skorbis UI Bundle - our settings pages for Options > Extensions.
//
// The tab belongs to the Skorbis Safeguards Bundle. Our modules still describe their settings here (SkModel::RegisterSection in
// each Init, settings_model.h); this file publishes them as the plugin service "extensions-settings" v1 (extensions_api.h):
// sections, rows (built anew on every call: Inventory Buttons lists the buttons of other plugins, Charm Inventory's rows depend
// on the loader), stand-down notes, and "applied" - the tab wrote our toml, so we re-read it and call the module's apply.
// Without the Safeguards Bundle nobody asks: the settings are in skorbis-ui-bundle.toml only.

#include "bundle.h"
#include "extensions_api.h"
#include "settings_model.h"

#include <cstring>
#include <string>
#include <vector>

// settings_model.h: our sections only read our own toml
auto SkModelCfg(const char*, const char* section, const char* key, const char* fallback) noexcept -> std::string {
	return SkorbisCfg(section, key, fallback);
}

namespace {

const D2RL::PluginCommunicationService* Comm = nullptr;
bool Published = false;

// the last items() answer: its pointers stay valid until the next call
std::vector<SkModel::Item>             LastItems;
std::vector<std::vector<SkExt::Opt>>   LastOpts;
std::vector<SkExt::Item>               LastOut;

auto __cdecl BundleName() noexcept -> const char* { return "Skorbis UI Bundle"; }
auto __cdecl BundleVersion() noexcept -> const char* { return SKORBIS_BUNDLE_VERSION; }
auto __cdecl SectionCountFn() noexcept -> std::int32_t { return SkModel::SectionCount(); }

auto __cdecl SectionFn(std::int32_t i, SkExt::Section* out) noexcept -> bool {
	if (out == nullptr || i < 0 || i >= SkModel::SectionCount()) return false;
	const auto& s = SkModel::Sections()[static_cast<std::size_t>(i)];
	*out = {s.name, s.desc, s.enSection, s.enKey, s.enDefault, s.enOff, s.restart ? 1 : 0, s.dataPanel, s.dataWidget};
	return true;
}

auto __cdecl ItemsFn(std::int32_t i, SkExt::Item* out, std::int32_t max) noexcept -> std::int32_t {
	if (i < 0 || i >= SkModel::SectionCount()) return -1;
	try {
		LastItems = SkModel::Items(i);
		LastOpts.assign(LastItems.size(), {});
		LastOut.assign(LastItems.size(), {});
		for (std::size_t k = 0; k < LastItems.size(); ++k) {
			const auto& it = LastItems[k];
			auto& o = LastOpts[k];
			for (const auto& op : it.options) o.push_back({op.value, op.shown});
			LastOut[k] = {static_cast<std::int32_t>(it.type), it.label, it.section, it.key, it.def, o.empty() ? nullptr : o.data(),
				static_cast<std::int32_t>(o.size()), it.min, it.max, it.step, static_cast<std::int32_t>(it.unit), it.indent ? 1 : 0,
				it.restart ? 1 : 0, it.unique};
		}
		const auto n = static_cast<std::int32_t>(LastOut.size());
		if (out != nullptr) for (std::int32_t k = 0; k < n && k < max; ++k) out[k] = LastOut[static_cast<std::size_t>(k)];
		return n;
	} catch (...) {
		return -1;
	}
}

auto __cdecl NoteFn(std::int32_t i) noexcept -> const char* {
	try { return SkModel::Note(i); } catch (...) { return nullptr; }
}

auto __cdecl AppliedFn(std::int32_t i) noexcept -> void {
	try {
		SkorbisCfgReload();
		SkModel::Applied(i);
	} catch (...) {}
}

const SkExt::Table Api {sizeof(SkExt::Table), BundleName, BundleVersion, SectionCountFn, SectionFn, ItemsFn, NoteFn, AppliedFn};

}  // namespace

auto ExtensionsServiceInit(const D2RL::PluginContext* context) noexcept -> bool {
	if (context->QueryService(&Comm) == D2RL::ServiceQueryResult::Success && D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) {
		D2RL::PluginCommunication::PublishServiceRequest rq {};
		rq.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
		rq.name           = SkExt::ServiceName;
		rq.serviceVersion = SkExt::Version;
		rq.tableSize      = sizeof(SkExt::Table);
		rq.table          = &Api;
		Published = Comm->publishService(context, &rq) == D2RL::PluginCommunication::Result::Success;
	}
	context->LogInfo(Published ? "Skorbis UI Bundle: settings published for Options > Extensions (service extensions-settings, needs the Skorbis Safeguards Bundle)."
	                           : "Skorbis UI Bundle: service extensions-settings NOT published - no UI pages in Options > Extensions.");
	return Published;
}

void ExtensionsApplyAll() noexcept {
	for (int s = 0; s < SkModel::SectionCount(); ++s) {
		try { SkModel::Applied(s); } catch (...) {}
	}
}
