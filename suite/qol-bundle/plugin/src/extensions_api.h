// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// "extensions-settings" service: how a bundle hands its settings pages to Options > Extensions.
//
// The Skorbis Safeguards Bundle owns the Extensions tab. A bundle publishes this service with the PluginCommunicationService
// (extensions_service.cpp); the tab acquires it when it opens and shows the provider's sections as one group, saved in the provider's own
// toml. The Skorbis UI Bundle (ProviderId) is the main one: its keys stand top level in profile files, another bundle's under its plugin id.
// Other plugins need nothing of this: the tab builds their pages from their own toml.
//
// Plain C data only (each DLL has its own C++ runtime): const char* + numbers. Every pointer the provider returns stays valid
// until its next call of the same function; the tab copies what it keeps at once. All calls come on the game's UI thread.
// Item and section fields = settings_model.h (SkModel::Item / SkModel::Section): type and unit are SkModel::T / SkModel::U.
#pragma once

#include <cstdint>

namespace SkExt {

inline constexpr const char* ProviderId  = "skorbis-ui-bundle";
inline constexpr const char* ServiceName = "extensions-settings";
inline constexpr std::uint32_t Version   = 1;

struct Opt { const char* value; const char* shown; };

struct Section {
	const char*  name;         // row + tree + pane title
	const char*  desc;         // overview description
	const char*  enSection;    // module on/off key ("" section = top-level key; "" key = no box)
	const char*  enKey;
	const char*  enDefault;
	const char*  enOff;        // the value that means off
	std::int32_t restart;      // 1 = the module reads its settings only at game start (red *)
	const char*  dataPanel;    // the module's part of the D2RMM data mod ("A|B" = first found), null = plugin only
	const char*  dataWidget;
};

struct Item {
	std::int32_t type;          // SkModel::T: 0 head, 1 text, 2 check box, 3 choice, 4 slider, 5 colour
	const char*  label;         // a label starting with \x01 = red note
	const char*  section;
	const char*  key;
	const char*  def;
	const Opt*   options;       // choices (type 3)
	std::int32_t optionCount;
	float        min, max, step;
	std::int32_t unit;          // SkModel::U
	std::int32_t indent;        // 1 = sub-row
	std::int32_t restart;       // 1 = needs a Diablo II restart (red *)
	const char*  unique;        // choice: its value may stand in only one item with the same unique (the "empty" value), else null
};

struct Table {
	std::uint32_t size;   // sizeof(Table) of the provider
	const char* (__cdecl* bundleName)() noexcept;      // the group's header, e.g. "Skorbis UI Bundle"
	const char* (__cdecl* bundleVersion)() noexcept;
	std::int32_t (__cdecl* sectionCount)() noexcept;
	bool (__cdecl* section)(std::int32_t index, Section* out) noexcept;
	// The rows of a section: fills up to max items (out may be null with max 0) and returns how many there are (-1 = bad index).
	// The rows are built anew on every call (choices that come from other plugins, rows that depend on the loader).
	std::int32_t (__cdecl* items)(std::int32_t index, Item* out, std::int32_t max) noexcept;
	const char* (__cdecl* note)(std::int32_t index) noexcept;   // non-null = the module stands down, with this reason
	// The tab wrote one or more keys of this section into the provider's toml: the provider re-reads the file and applies them.
	void (__cdecl* applied)(std::int32_t index) noexcept;
};

}  // namespace SkExt
