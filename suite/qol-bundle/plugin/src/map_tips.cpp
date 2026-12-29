// Skorbis QoL Bundle - module "Map Tips" ([map_tips], on at first).
//
// The tooltip of a normal key shows the name of the area you are in and where its next way or goal lies ("Coming in, go left to Level 2").
// Idea: PyreFly's Map Assistance, which names Kryszard's PD2 Loot Filter as its own idea. Our own code and words (CREDITS.md).
//
// Our tips stand in map_tips_list.inc. Two text files beside the settings file:
//   skorbis-map-tips.txt          the player's own tips. Read again when it changes, no restart. We only ever make it when it is not there, at the first look
//                                 after a start; the safe copy (config-copies, Plugin Settings Guard) comes back first, a new file only without one
//   skorbis-map-tips-default.txt  our list to copy from, made new when ours changes
// So a new version of our list changes nothing the player wrote. An area another mod put at the number of one of ours gets no tip of
// ours: the area's key in the game's strings has to be the same. SDK only, no hook. Console "skmaptip".

#include "qol.h"
#include "settings_model.h"
#include "sk_toml.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace {

namespace Tab = D2RL::DataTables;
namespace Tip = D2RL::SharedEvents;

const char* const Sect = "map_tips";

const D2RL::PluginContext*       Ctx    = nullptr;
const D2RL::SharedEventService*  Events = nullptr;
const D2RL::ItemService*         ItemSvc = nullptr;
const D2RL::UnitService*         Units  = nullptr;
const D2RL::DataTableService*    Tables = nullptr;
const D2RL::LocalizationService* Loc    = nullptr;
Tip::ListenerHandle Listener = Tip::InvalidHandle;
std::string Status = "not started";

auto On() noexcept -> bool { return CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }

struct Area { std::uint32_t id; const char* key; const char* name; const char* tip; };
constexpr Area Ours[] = {
#include "map_tips_list.inc"
};
auto Find(std::uint32_t id) noexcept -> const Area* {
	const auto it = std::find_if(std::begin(Ours), std::end(Ours), [id](const Area& a) { return a.id == id; });
	return it != std::end(Ours) ? it : nullptr;
}

// ---- the two files (UI thread) -----------------------------------------------------------------------------------------------------
constexpr const wchar_t* OwnFile = L"skorbis-map-tips.txt";
constexpr const wchar_t* DefaultFile = L"skorbis-map-tips-default.txt";
constexpr std::size_t MostText = 800;      // of one tip
constexpr std::uintmax_t MostFile = 256 * 1024;
constexpr int MostBadLines = 5;            // in the log

std::map<std::uint32_t, std::string> Own;  // "" = no tip for this area
std::filesystem::file_time_type      OwnTime {};
std::uintmax_t OwnSize = 0;
std::uint64_t  OwnAt   = 0;                // when we looked last
bool           OwnRead = false, FirstLook = true;
int            OwnGone = 0;                // looks in a row without the file
int            OwnBad  = 0;                // lines that could not be read

auto Folder() -> std::filesystem::path {
	if (Ctx == nullptr || Ctx->contextSize < offsetof(D2RL::PluginContext, pluginConfigPath) + sizeof(void*) || Ctx->pluginConfigPath == nullptr) return {};
	return std::filesystem::path(Ctx->pluginConfigPath).parent_path();
}
auto ReadText(const std::filesystem::path& path, std::string& text) -> bool {
	std::ifstream file(path, std::ios::binary);
	if (!file) return false;
	text.assign(std::istreambuf_iterator<char>(file), {});
	return !file.bad();
}
auto WriteText(const std::filesystem::path& path, const std::string& text, DWORD how) -> bool {   // how: CREATE_ALWAYS, or CREATE_NEW = never a file that is there
	const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, how, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) return false;
	DWORD done = 0;
	const bool ok = ::WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &done, nullptr) != 0 && done == text.size();
	CloseHandle(file);
	return ok;
}
// text the game can draw: whole UTF-8, no control characters
auto Drawable(std::string_view s) noexcept -> bool {
	if (s.empty()) return true;
	return std::none_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7F; })
		&& MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0) > 0;
}

auto OwnText() -> std::string {
	return "# Map Tips of the Skorbis QoL Bundle: your own tips.\r\n"
		"# This file is yours. It is never changed by a new version of the bundle.\r\n"
		"#\r\n"
		"# One line for each area: its number = your tip. A | starts a new line in the tooltip.\r\n"
		"# Your tip takes the place of ours. A number with nothing behind the = shows no tip for that area.\r\n"
		"# The numbers and our own tips are in skorbis-map-tips-default.txt.\r\n"
		"# Save this file and hover a key again: no restart needed.\r\n"
		"#\r\n"
		"# Two examples (take the # away to use them):\r\n"
		"# 101 = Straight on to Mephisto.|Left to the waypoint.\r\n"
		"# 34 =\r\n";
}
auto DefaultText() -> std::string {
	std::string text = "# Map Tips of the Skorbis QoL Bundle: our own tips, to look up and to copy from.\r\n"
		"# Changes in this file do nothing and are lost. Write your own tips into skorbis-map-tips.txt.\r\n"
		"# Left and right: as your character looks when it comes in. Top is the top of the map on your screen.\r\n";
	for (const Area& a : Ours) {
		text += std::string("\r\n# ") + a.name + (a.tip[0] == '\0' ? " (no tip)" : "") + "\r\n" + std::to_string(a.id) + " =";
		for (const char* c = a.tip; *c != '\0'; ++c) text += (c == a.tip ? " " : "") + std::string(1, *c == '\n' ? '|' : *c);
		text += "\r\n";
	}
	return text;
}

auto Trim(std::string_view s) -> std::string_view {
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
	return s;
}
void ParseOwn(std::string_view text) {
	Own.clear();
	OwnBad = 0;
	if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
	for (int number = 1; !text.empty(); ++number) {
		const std::size_t end = text.find('\n');
		const std::string_view line = Trim(text.substr(0, end));
		text = end == std::string_view::npos ? std::string_view {} : text.substr(end + 1);
		if (line.empty() || line.front() == '#') continue;
		const std::size_t eq = line.find('=');
		const std::string_view id = Trim(line.substr(0, eq)), tip = eq == std::string_view::npos ? std::string_view {} : Trim(line.substr(eq + 1));
		if (eq == std::string_view::npos || id.empty() || id.size() > 4 || !std::all_of(id.begin(), id.end(), [](char c) { return c >= '0' && c <= '9'; })
			|| tip.size() > MostText || !Drawable(tip)) {
			if (++OwnBad <= MostBadLines)
				Ctx->LogInfo(("Map Tips: line " + std::to_string(number) + " of skorbis-map-tips.txt is not \"number = tip\", is too long or is not saved as UTF-8, left out.").c_str());
			continue;
		}
		std::string shown;
		for (std::size_t at = 0; at <= tip.size();) {   // the parts between the | are lines
			const std::size_t bar = (std::min)(tip.find('|', at), tip.size());
			shown += (at == 0 ? "" : "\n") + std::string(Trim(tip.substr(at, bar - at)));
			at = bar + 1;
		}
		Own[static_cast<std::uint32_t>(std::stoul(std::string(id)))] = shown;
	}
}

void LookAtFiles() {   // at most once a second
	const std::uint64_t ms = NowMs();
	if (OwnAt != 0 && ms - OwnAt < 1000) return;
	OwnAt = ms;
	const auto folder = Folder();
	if (folder.empty()) return;
	const auto own = folder / OwnFile;
	const bool first = FirstLook;
	FirstLook = false;
	if (first) {
		std::string now, text = DefaultText();
		if ((!ReadText(folder / DefaultFile, now) || now != text) && !WriteText(folder / DefaultFile, text, CREATE_ALWAYS)) Ctx->LogInfo("Map Tips: skorbis-map-tips-default.txt could not be written.");
		std::error_code error;
		if (!std::filesystem::exists(own, error) && !error && SkConfigBack(OwnFile) == 0) (void)WriteText(own, OwnText(), CREATE_NEW);
	}
	std::error_code error;
	const auto time = std::filesystem::last_write_time(own, error);
	const auto size = error ? 0 : std::filesystem::file_size(own, error);
	if (error) {   // an editor may take it away for a moment while it saves
		if (++OwnGone == 3) { Own.clear(); OwnBad = 0; OwnRead = false; }
		return;
	}
	OwnGone = 0;
	if (OwnRead && time == OwnTime && size == OwnSize) return;
	std::string text;
	if (size <= MostFile) {
		if (!ReadText(own, text)) return;        // the editor holds it: the next look
		std::error_code again;                   // the same file before and after, or somebody is writing it
		if (std::filesystem::last_write_time(own, again) != time || again || std::filesystem::file_size(own, again) != size || again || text.size() != size) return;
	}
	OwnTime = time;
	OwnSize = size;
	OwnRead = true;
	if (size > MostFile) { Ctx->LogInfo("Map Tips: skorbis-map-tips.txt is larger than 256 KB and is not read."); return; }
	ParseOwn(text);
	if (!text.empty()) SkConfigCopy(OwnFile);    // the safe copy
	Ctx->LogInfo(("Map Tips: " + std::to_string(Own.size()) + " own tips read, " + std::to_string(OwnBad) + " lines left out.").c_str());
}

// ---- the area ----------------------------------------------------------------------------------------------------------------------------
struct Place { std::uint32_t id = 0; bool town = false; Tab::Bank bank = Tab::Bank::Rotw; };
auto Here(Place& place) noexcept -> bool {
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo me {};
	me.structSize = D2RL::Units::UnitInfoSize;
	if (Units->getLocalPlayer(Ctx, &player) != D2RL::Units::Result::Success || Units->getUnitInfo(Ctx, player, &me) != D2RL::Units::Result::Success || me.levelId == 0) return false;
	place = {me.levelId, (me.flags & D2RL::Units::UnitInTown) != 0, me.bank};
	return true;
}
// the name's key in the game's strings; empty = the loader does not tell
auto Key(const Place& place) -> std::string {
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	if (Tables->getColumnInfo(Ctx, Tab::TableId::Levels, "LevelName", &column) != Tab::Result::Success || column.type != Tab::ColumnType::Ascii
		|| Tables->findRowById(Ctx, place.bank, Tab::TableId::Levels, place.id, &row) != Tab::Result::Success) return {};
	char text[256] {};
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	value.text       = text;
	value.textSize   = sizeof(text);
	return Tables->readColumn(Ctx, &row, &column, &value) == Tab::Result::Success ? text : "";
}

struct Shown { std::string name, tip; bool own = false; };
auto TipFor(const Place& place) -> Shown {
	Shown out;
	const std::string key = Key(place);
	const Area* ours = Find(place.id);
	if (ours != nullptr && !key.empty() && key != ours->key) ours = nullptr;   // another mod's area
	if (const auto it = Own.find(place.id); it != Own.end()) { out.tip = it->second; out.own = true; }
	else if (ours != nullptr && !place.town) out.tip = ours->tip;
	char text[512] {};
	if (!key.empty() && Loc->getStringByKey(Ctx, ("d2r:" + key).c_str(), text, sizeof(text), nullptr) == D2RL::Localization::Result::Success) out.name = text;
	if (out.name.empty()) out.name = ours != nullptr ? ours->name : key;
	return out;
}

void __cdecl OnTooltip(const D2RL::PluginContext* context, Tip::ItemTooltipEvent* event, void*) noexcept {
	if (event == nullptr || event->structSize < Tip::ItemTooltipEventRequiredSize || event->text == nullptr || !On()) return;
	try {
		D2RL::Items::ItemInfo info {};
		info.structSize = D2RL::Items::ItemInfoSize;
		if (ItemSvc->getItemInfo(context, event->item, &info) != D2RL::Items::Result::Success || info.code != D2RL::Items::MakeItemCode("key")) return;
		LookAtFiles();
		Place place;
		if (!Here(place)) return;
		const Shown shown = TipFor(place);
		if (shown.tip.empty()) return;
		std::string text;
		if (!shown.name.empty()) text = "\xEE\x81\xBE" "4" + shown.name + "\n";          // gold
		for (const char c : "\xEE\x81\xBE" "0" + shown.tip) text += c == '\n' ? "\n\xEE\x81\xBE" "0" : std::string(1, c);   // white, every line
		if (text.size() >= event->capacity) return;
		std::memcpy(event->text, text.c_str(), text.size() + 1);
		event->length = static_cast<std::uint32_t>(text.size());
	} catch (...) {
		event->text[0] = '\0';
		event->length  = 0;
	}
}

// ---- console, Options > Extensions ---------------------------------------------------------------------------------------------------
void __cdecl LogState(const D2RL::PluginContext* context, void*) noexcept {
	try {
		if (On()) LookAtFiles();
		std::string line = "Map Tips: " + Status + ", " + (On() ? "on" : "off") + ", " + std::to_string(Own.size()) + " own tips, " + std::to_string(OwnBad) + " lines left out. ";
		Place place;
		if (Status != "ready" || !Here(place)) line += "No area now.";
		else {
			Shown shown = TipFor(place);
			std::replace(shown.tip.begin(), shown.tip.end(), '\n', '|');
			line += "Area " + std::to_string(place.id) + " " + shown.name + " (key \"" + Key(place) + "\"): " + (shown.tip.empty() ? "no tip" : (shown.own ? "own: " : "ours: ") + shown.tip);
		}
		context->WriteConsoleMessage(line.c_str());
		context->LogInfo(line.c_str());
	} catch (...) {}
}
auto SkmaptipCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	return command != nullptr && command->plugin != nullptr && Threads != nullptr
			&& Threads->runOnUiThread(command->plugin, LogState, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("Hover a normal key: its tooltip says where the next way or"),
		X("the goal of this area lies. Not in towns, not in every area."),
		X("Left and right: as your character looks when it comes in."),
		X("Your own tips: skorbis-map-tips.txt, beside the settings file."),
		X("Idea: PyreFly's Map Assistance."),
	};
}
auto Note() -> const char* { return Status == "ready" ? nullptr : "Needs a newer D2RLoader"; }

}  // namespace

void MapTipsSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Map Tips",
		.desc = "Where to go, in the tooltip of keys",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto MapTipsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (!context->RegisterConsoleCommand("skmaptip", SkmaptipCommand, "Skorbis: Map Tips state, the number of this area and its tip."))
		context->LogInfo("Map Tips: console command skmaptip could not be registered.");
	if (context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)
		|| context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)
		|| context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceRequiredSize)
		|| context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd)
		|| context->QueryService(&Loc) != D2RL::ServiceQueryResult::Success || !D2RL::HasLocalizationServiceField(Loc, D2RL::LocalizationServiceRequiredSize)) Status = "off: needs a newer D2RLoader";
	else {
		const Tip::ItemTooltipListener listener {
			.structSize = Tip::ItemTooltipListenerSize,
			.flags      = 0,
			.priority   = 0,
			.slot       = 10,
			.region     = Tip::ItemTooltipRegion::Attributes,
			.position   = Tip::ItemTooltipPosition::Bottom,
			.anchor     = Tip::ItemTooltipAnchor::None,
			.fallback   = Tip::ItemTooltipFallback::Omit,
			.callback   = OnTooltip,
			.userData   = nullptr,
		};
		const bool taken = Events->registerItemTooltipListener(context, &listener, &Listener) == Tip::Result::Success;
		if (!taken) Listener = Tip::InvalidHandle;
		Status = taken ? "ready" : "off: the loader took no tooltip listener";
	}
	MapTipsRefresh();
	context->LogInfo(("Map Tips: " + Status + " (console skmaptip).").c_str());
	return Status == "ready";
}

void MapTipsRefresh() noexcept {   // so the files are there as soon as it is switched on
	try {
		if (Status == "ready" && On()) LookAtFiles();
	} catch (...) {}
}

void MapTipsUnload() noexcept {
	if (Listener != Tip::InvalidHandle) (void)Events->unregisterItemTooltipListener(Ctx, Listener);
	Listener = Tip::InvalidHandle;
}
