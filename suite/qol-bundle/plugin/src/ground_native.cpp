// Skorbis QoL Bundle - what the SDK cannot tell about drops on the ground: is a drop hidden by the Loot Filter, and where does its label stand.
// No hook, nothing is written: one call of a game function and one read of the game's own label list. D2R 3.4.95032, byte-checked:
//   0x1C1120 LootFilter shows this item? (filter, item unit) -> bool   the filter object: 0x2358E20 (getter 0x1BF9D0)
//   the filter object holds every profile of the save folder: +0 number of lists, +8 the lists, +0x10 number of profiles, +0x20 name of the active one.
//            a profile: +0 next in its list, +8 name in capitals, +0x30 its rules*, count; a rule = 0x108 bytes: +0 on, +8 name, +0x30 type (0 = show),
//            +0x100 gold is in it, +0x104 the amount. A text = char*, length. (0x1BF800 finds the active profile, 0x1BFE30 looks if a rule meets an item)
//   0x29EF670 / 0x29F26F0 the labels on the screen, mouse / controller (getters 0x15178F0 / 0x1519B40): records*, count
//   record (0x144 / 0x148 bytes): +0 int x, y, w, h (screen pixels), +0x10 unit id, +0x24 text
//   0x9A5D0 GetUnit(id, type) -> unit
//   0x14FE105 the call in the labels' Draw that asks for controller mode (0x77E10)
//   0x4903D0 the mark of a super chest (object unit) -> bit 0; asked on the host's game thread with 0x405790 the host's game and
//            0x48FE80 its unit (game, type, id). 0x58E2F0 (a chest opens) reads the same mark; map presets set it (0x50FD50).
// How the game decides: one show rule that is on and meets the item = shown, wherever it stands in the list; else one hide rule that is on and
// meets it = hidden; else shown. "Does THIS rule meet the item?" is asked with the same function: it gets a filter object of our own with a copy of
// that one rule as a hide rule, so hidden = it meets the item. The game's own objects are only read.
// UI thread only (but for the chest question). When a check fails: every drop counts as shown, no labels are reported.

#include "qol.h"
#include "game_call.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

constexpr std::uintptr_t ShownRva = 0x1C1120, FilterRva = 0x2358E20, FilterLeaRva = 0x1BF9F7, MouseRva = 0x29EF670, MouseLeaRva = 0x1517917,
	PadRva = 0x29F26F0, PadLeaRva = 0x1519B67, PadModeRva = 0x77E10, PadModeCallRva = 0x14FE105;
constexpr std::array<std::uint8_t, 22> ShownExpected {0x48, 0x89, 0x5C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x8B, 0xDA, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xD2};
constexpr std::array<std::uint8_t, 7>  FilterLeaExpected {0x48, 0x8D, 0x05, 0x22, 0x94, 0x19, 0x02};
constexpr std::array<std::uint8_t, 7>  MouseLeaExpected {0x48, 0x8D, 0x05, 0x52, 0x7D, 0x4D, 0x01};
constexpr std::array<std::uint8_t, 7>  PadLeaExpected {0x48, 0x8D, 0x05, 0x82, 0x8B, 0x4D, 0x01};
constexpr std::array<std::uint8_t, 5>  PadModeCallExpected {0xE8, 0x06, 0x9D, 0xB7, 0xFE};

using ShownFn   = std::uint8_t(__fastcall*)(void* filter, void* unit) noexcept;
using PadModeFn = std::uint8_t(__fastcall*)() noexcept;
constexpr std::uintptr_t UnitRva = 0x9A5D0;
constexpr std::array<std::uint8_t, 6> UnitExpected {0x4C, 0x63, 0xCA, 0x48, 0x8D, 0x05};
using UnitFn = void*(__fastcall*)(std::uint32_t id, std::int32_t type) noexcept;
UnitFn         UnitById = nullptr;
ShownFn        Shown   = nullptr;
PadModeFn      PadMode = nullptr;
std::uintptr_t Base    = 0;
bool           LabelsOk = false;

struct LabelList { std::uint8_t* records; std::uint64_t count; };

// ---- the rules of the active Loot Filter ------------------------------------------------------------------------------------------------
// The code that reads the same places: when one of these differs, another build has them elsewhere.
struct CodeBytes { std::uintptr_t rva; std::uint32_t size; std::uint8_t bytes[16]; };
constexpr CodeBytes RuleCode[] = {
	{0x1BF818, 8, {0x48, 0x83, 0x79, 0x10, 0x00, 0x48, 0x8B, 0xF9}},                                        // filter +0x10: number of profiles
	{0x1BF884, 8, {0x4C, 0x8B, 0x47, 0x28, 0x48, 0x8B, 0x57, 0x20}},                                        // filter +0x20, +0x28: name of the active one
	{0x1BF905, 13, {0x48, 0x8B, 0x0F, 0x48, 0x8B, 0x47, 0x08, 0x48, 0xFF, 0xC9, 0x48, 0x23, 0xCB}},         // filter +0, +8: the lists
	{0x1BF931, 4, {0x48, 0x8B, 0x77, 0x10}}, {0x1BF944, 4, {0x48, 0x8B, 0x57, 0x08}}, {0x1BF99A, 4, {0x48, 0x8D, 0x46, 0x30}},   // profile +0x10, +8, +0x30
	{0x1C125F, 11, {0x49, 0x69, 0x76, 0x08, 0x08, 0x01, 0x00, 0x00, 0x49, 0x8B, 0x1E}},                     // rules* + count x 0x108
	{0x1C1275, 3, {0x80, 0x3B, 0x00}}, {0x1C1296, 4, {0x83, 0x7B, 0x30, 0x00}},                             // rule +0, +0x30
	{0x1BFF70, 7, {0x40, 0x38, 0xB3, 0x00, 0x01, 0x00, 0x00}}, {0x1BFFB8, 10, {0x3B, 0x83, 0x04, 0x01, 0x00, 0x00, 0x40, 0x0F, 0x9C, 0xC6}},   // rule +0x100, +0x104: less than
	{0x14B09D8, 4, {0x48, 0x8B, 0x5E, 0x10}}, {0x14B09E1, 4, {0x48, 0x8B, 0x76, 0x08}},                     // rule +0x10, +8: its name
};
constexpr std::size_t RuleSize = 0x108, RuleType = 0x30, RuleGold = 0x100, RuleAmount = 0x104;
constexpr std::uint64_t MostRules = 1000, MostProfiles = 4000;
struct TextRef { const char* text; std::uint64_t length; };
struct FilterHead { std::uint64_t lists; void* const* list; std::uint64_t profiles, load; TextRef active; std::uint64_t more[8]; };
struct ProfileNode { const void* next; TextRef name; std::uint64_t space; char inside[16]; const std::uint8_t* rules; std::uint64_t count; std::uint64_t more[4]; };
static_assert(offsetof(FilterHead, profiles) == 0x10 && offsetof(FilterHead, active) == 0x20 && offsetof(ProfileNode, name) == 8 && offsetof(ProfileNode, rules) == 0x30);
bool RulesOk = false;

auto Peek(void* to, const void* from, std::size_t size) noexcept -> bool {
	__try {
		std::memcpy(to, from, size);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}
auto PeekText(const TextRef& from, std::string& out) -> bool {
	out.clear();
	if (from.length > 256 || (from.text == nullptr && from.length != 0)) return false;
	out.resize(static_cast<std::size_t>(from.length));
	return out.empty() || Peek(out.data(), from.text, out.size());
}
// the game's answer for one rule alone. 1 = shown, 0 = hidden, -1 = it failed
auto AskRule(const std::uint8_t* raw, std::int32_t amount, void* unit) noexcept -> int {
	static char Name[] = "S";
	alignas(16) static std::uint8_t rule[RuleSize];
	static ProfileNode node;
	static void* list[1];
	static FilterHead filter;
	const std::int32_t hide = 1;
	std::memcpy(rule, raw, RuleSize);
	rule[0] = 1;
	std::memcpy(rule + RuleType, &hide, sizeof(hide));
	std::memcpy(rule + RuleAmount, &amount, sizeof(amount));
	node = {};
	node.name  = {Name, 1};
	node.rules = rule;
	node.count = 1;
	list[0] = &node;
	filter = {};
	filter.lists    = 1;   // one list: the place the game works out from the name is always this one
	filter.list     = list;
	filter.profiles = 1;
	filter.active   = {Name, 1};
	__try {
		return Shown(&filter, unit) != 0 ? 1 : 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		RulesOk = false;
		return -1;
	}
}
auto UnitOf(std::uint32_t runtimeId) noexcept -> void* {
	__try {
		return UnitById(runtimeId, 4);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return nullptr;
	}
}

// ---- super chests ------------------------------------------------------------------------------------------------------------------
constexpr std::uintptr_t MarkRva = 0x4903D0, MarkReadRva = 0x4903F1, HostGameRva = 0x405790, HostUnitRva = 0x48FE80;
constexpr std::array<std::uint8_t, 23> MarkExpected {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9, 0x75, 0x20, 0x88, 0x4C, 0x24, 0x30, 0x48, 0x8D, 0x4C, 0x24, 0x30};
constexpr std::array<std::uint8_t, 7>  MarkReadExpected {0x0F, 0xB6, 0x83, 0xC8, 0x00, 0x00, 0x00};
constexpr std::array<std::uint8_t, 25> HostGameExpected {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x15, 0x85, 0x68, 0x69, 0x02, 0x33, 0xC9, 0x48, 0x8D, 0x42, 0x01, 0x48, 0x83, 0xF8, 0x01, 0x48, 0x0F, 0x47, 0xCA};
constexpr std::array<std::uint8_t, 28> HostUnitExpected {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41, 0x8B, 0xD8, 0x8B, 0xF2, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xC9, 0x75, 0x13};
using MarkFn     = std::uint64_t(__fastcall*)(void* unit) noexcept;
using HostGameFn = void*(__fastcall*)() noexcept;
using HostUnitFn = void*(__fastcall*)(void* game, std::int32_t type, std::uint32_t id) noexcept;
MarkFn     Mark     = nullptr;
HostGameFn HostGame = nullptr;
HostUnitFn HostUnit = nullptr;
const D2RL::PluginContext* Ctx = nullptr;
std::mutex ChestLock;
std::unordered_map<std::uint32_t, bool> ChestKnown;   // by unit id
std::unordered_set<std::uint32_t>       ChestAsked;
std::uint64_t ChestAskAt = 0;    // the last question sent
bool          ChestWaits = false;

auto ReadMark(std::uint32_t id) noexcept -> int {   // host game thread; -1 = the host has no such object now
	__try {
		void* const game = HostGame();
		void* const unit = game != nullptr ? HostUnit(game, 2, id) : nullptr;
		if (unit == nullptr || *static_cast<const std::int32_t*>(unit) != 2) return -1;
		return static_cast<int>(Mark(unit) & 1);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return -1;
	}
}
void __cdecl AnswerChests(const D2RL::PluginContext*, void*) noexcept {
	std::vector<std::uint32_t> ids;
	{
		const std::lock_guard<std::mutex> hold(ChestLock);
		ids.assign(ChestAsked.begin(), ChestAsked.end());
		ChestAsked.clear();
		ChestWaits = false;
	}
	for (const auto id : ids) {
		const int mark = ReadMark(id);
		if (mark < 0) continue;
		const std::lock_guard<std::mutex> hold(ChestLock);
		ChestKnown[id] = mark != 0;
	}
}

}  // namespace

auto GroundNativeInit(const D2RL::PluginContext* context) noexcept -> bool {
	Base = context->exeBase;
	Ctx  = context;
	const auto check = [&](std::uintptr_t rva, const auto& bytes) { return context->CheckExpectedBytes(rva, bytes.data(), static_cast<std::uint32_t>(bytes.size())); };
	const auto may = [&](std::uintptr_t rva, const auto& bytes) { return SkCall::May(context, rva, bytes.data(), bytes.size()); };   // only called
	if (may(UnitRva, UnitExpected)) UnitById = reinterpret_cast<UnitFn>(Base + UnitRva);
	if (UnitById != nullptr && may(ShownRva, ShownExpected) && check(FilterLeaRva, FilterLeaExpected)) Shown = reinterpret_cast<ShownFn>(Base + ShownRva);
	if (check(MouseLeaRva, MouseLeaExpected) && check(PadLeaRva, PadLeaExpected) && check(PadModeCallRva, PadModeCallExpected)) {
		PadMode  = reinterpret_cast<PadModeFn>(Base + PadModeRva);
		LabelsOk = true;
	}
	if (may(MarkRva, MarkExpected) && check(MarkReadRva, MarkReadExpected) && may(HostGameRva, HostGameExpected) && may(HostUnitRva, HostUnitExpected)) {
		HostGame = reinterpret_cast<HostGameFn>(Base + HostGameRva);
		HostUnit = reinterpret_cast<HostUnitFn>(Base + HostUnitRva);
		Mark     = reinterpret_cast<MarkFn>(Base + MarkRva);
	}
	RulesOk = Shown != nullptr && std::all_of(std::begin(RuleCode), std::end(RuleCode), [&](const CodeBytes& c) { return SkCall::LookAt(context, c.rva, c.bytes, c.size).same; });
	if (!RulesOk) context->LogInfo("Loot Filter rules: off (other game build), Loot Filter Marks do nothing.");
	context->LogInfo(Mark != nullptr ? "Super chests: ready (the game's own mark)." : "Super chests: off (other game build), they show as normal chests.");
	context->LogInfo(Shown != nullptr && LabelsOk ? "Ground items: Loot Filter check and label places ready."
		: Shown != nullptr ? "Ground items: Loot Filter check ready, label places off (other game build)."
		: "Ground items: Loot Filter check off (other game build): signs and effects ignore the Loot Filter.");
	return Shown != nullptr && LabelsOk;
}

auto LootShown(std::uint32_t runtimeId) noexcept -> bool {
	if (Shown == nullptr) return true;
	__try {
		void* const unit = UnitById(runtimeId, 4);
		return unit == nullptr || Shown(reinterpret_cast<void*>(Base + FilterRva), unit) != 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		Shown = nullptr;
		return true;
	}
}

auto LootRulesReady() noexcept -> bool { return RulesOk; }

auto LootRules(LootProfile& out) noexcept -> bool {
	if (!RulesOk) return false;
	try {
		out = {};
		FilterHead head {};
		std::string active;
		if (!Peek(&head, reinterpret_cast<const void*>(Base + FilterRva), sizeof(head)) || head.lists > MostProfiles * 4 || head.profiles > MostProfiles || !PeekText(head.active, active)) return false;
		for (char& c : active) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
		if (head.profiles == 0 || head.list == nullptr) return true;
		for (std::uint64_t i = 0; i < head.lists; ++i) {
			const void* at = nullptr;
			if (!Peek(&at, head.list + i, sizeof(at))) return false;
			for (std::uint64_t n = 0; at != nullptr && n <= head.profiles; ++n) {
				ProfileNode node {};
				std::string name;
				if (!Peek(&node, at, offsetof(ProfileNode, more)) || !PeekText(node.name, name)) return false;
				at = node.next;
				if (name == active && !name.empty()) {
					if (node.count > MostRules) return false;
					out.active = name;
					out.raw.resize(static_cast<std::size_t>(node.count) * RuleSize);
					if (!out.raw.empty() && !Peek(out.raw.data(), node.rules, out.raw.size())) return false;
				}
				out.profiles.insert(std::move(name));
			}
		}
		for (std::size_t r = 0; r < out.raw.size(); r += RuleSize) {
			LootRule     rule;
			TextRef      name {};
			std::int32_t type = 0;
			std::memcpy(&name, &out.raw[r + 8], sizeof(name));
			std::memcpy(&type, &out.raw[r + RuleType], sizeof(type));
			if (!PeekText(name, rule.name)) return false;
			rule.on   = out.raw[r] != 0;
			rule.show = type == 0;
			out.rules.push_back(std::move(rule));
		}
		return true;
	} catch (...) {
		return false;
	}
}

auto LootRuleMeets(const LootProfile& profile, std::size_t rule, std::uint32_t runtimeId, bool gold) noexcept -> bool {
	if (!RulesOk || (rule + 1) * RuleSize > profile.raw.size()) return false;
	void* const unit = UnitOf(runtimeId);
	if (unit == nullptr) return false;
	const std::uint8_t* raw = &profile.raw[rule * RuleSize];
	std::int32_t amount = 0;
	std::memcpy(&amount, raw + RuleAmount, sizeof(amount));
	if (!gold) return AskRule(raw, amount, unit) == 0;
	// gold: a show rule means "more than", a hide rule "less than" the amount. More than 100 = not less than 101; the first question only
	// makes sure that rules count for this item at all
	return raw[RuleGold] != 0 && amount < INT_MAX && AskRule(raw, INT_MAX, unit) == 0 && AskRule(raw, amount + 1, unit) == 1;
}

auto GroundLabelsReady() noexcept -> bool { return LabelsOk; }

auto SuperChest(std::uint32_t unitId) noexcept -> int {
	if (Mark == nullptr) return -1;
	const std::uint64_t now = NowMs();
	{
		const std::lock_guard<std::mutex> hold(ChestLock);
		if (const auto at = ChestKnown.find(unitId); at != ChestKnown.end()) return at->second ? 1 : 0;
		ChestAsked.insert(unitId);
		// one question at a time; a lost one (the game ended) counts as answered after a second, a refused one is tried again then
		if (now - ChestAskAt < (ChestWaits ? 1000u : 100u)) return -1;
		ChestAskAt = now;
		ChestWaits = true;
	}
	(void)Threads->runOnGameThread(Ctx, AnswerChests, nullptr);
	return -1;
}
void SuperChestNewGame() noexcept {
	const std::lock_guard<std::mutex> hold(ChestLock);
	ChestKnown.clear();
	ChestAsked.clear();
	ChestWaits = false;
}

auto GroundLabels(GroundLabel* out, int max) noexcept -> int {
	if (!LabelsOk) return 0;
	__try {
		const bool pad  = PadMode() != 0;
		const auto* list = reinterpret_cast<const LabelList*>(Base + (pad ? PadRva : MouseRva));
		const std::size_t size = pad ? 0x148 : 0x144;
		if (list->records == nullptr || list->count > 256) return 0;
		int n = 0;
		for (std::uint64_t i = 0; i < list->count && n < max; ++i) {
			const auto* r = reinterpret_cast<const std::int32_t*>(list->records + i * size);
			if (r[2] <= 0 || r[3] <= 0 || r[4] == -1) continue;
			out[n++] = {static_cast<std::uint32_t>(r[4]), static_cast<float>(r[0]), static_cast<float>(r[1]), static_cast<float>(r[2]), static_cast<float>(r[3])};
		}
		return n;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		LabelsOk = false;
		return 0;
	}
}
