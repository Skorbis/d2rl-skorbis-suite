// Skorbis QoL Bundle - Town Places ([town_places], on at first): people, the place where you arrive and the town portal nearer to each other in the
// towns of Acts 2, 3 and 5.
//
// The host lays out a town once per game, from a map file. Our wrap (0x3E0B20) runs right after that and before the first room is made: the game then
// has a list of the people (its own copy for this one game) and the list of the places to arrive. We write new places into entries that are there. Never
// one more, never one less, so nothing else of the game's random numbers changes. The rooms, the people in them, the quests and the portals then come
// out of these lists as always. No map file is changed and nothing of it goes into a save.
// Why no SDK way: registerLevelGeneratedListener tells only the number of an area, and no service moves a person of the town or a place to arrive.
//
// All or nothing: every person and every entry of a town has to be where the game's own map has them. If not (another mod with its own town map, a game
// patch) this town stays as it is, with one line in the log.
// A person stands still at the new place: his walk is a list of points, and all of them get that place.
// Multiplayer: the host makes the people, the arrival and the portals, for all players. A guest has only the player's own copy of the town, and we leave
// that alone, so as a guest this does nothing.
// "skqol places log" or log_only = true in the toml: only looks and writes into the log what stands where; nothing is moved.
// The places of Acts 2 and 3 and the one beside the waypoint of Act 5: yinyin333333. Cain up at Malah: an idea of Project Diablo 2. See CREDITS.md.
#include "qol.h"
#include "function_wrap.h"
#include "game_call.h"
#include "settings_model.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdio>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace {

constexpr const char* Sect = "town_places";

const D2RL::PluginContext*   Ctx = nullptr;
const D2RL::MutationService* Mut = nullptr;

std::string      NotReady = "Not started";   // empty = the loader has what it needs
std::string      WrapOff;                    // why the wrap is not there
std::atomic_int  Wrapped {0};                // 0 = not tried yet, 1 = there, -1 = refused
std::atomic_bool Moves {false};              // the module is on
std::atomic_bool LookSaved {false}, LookNow {false};   // only look: from the toml, from the console (until Diablo II ends)
D2RL::Mutations::TransactionHandle Transaction = D2RL::Mutations::InvalidTransactionHandle;

auto OnlyLook() noexcept -> bool { return LookSaved.load() || LookNow.load(); }

// ---- the places -----------------------------------------------------------------------------------------------------------------------------------
// People in subtiles, arrivals in tiles (5 subtiles), both from the corner of the town's map.
struct Place { std::int32_t x, y; };
struct Person { const char* name; std::uint32_t cls; Place from, to; };   // cls: row of monstats.txt
struct Arrival { std::int32_t kind; Place from, to; };
constexpr std::int32_t Start = 0, Second = 10, Portal = 11;   // kinds: start of the act or the game, a second one beside it, town portal
constexpr std::size_t  MostPeople = 2, MostArrivals = 4;
struct Layout {
	const char* name;
	int         act;            // index into Acts
	std::size_t people, arrivals;
	Person      person[MostPeople];
	Arrival     arrival[MostArrivals];
};
struct Act { const char* name; const char* key; std::uint32_t level; std::int32_t map; };   // levels.txt, lvlprest.txt
constexpr std::array<Act, 3> Acts {{{"Act 2", "act2", 40, 301}, {"Act 3", "act3", 75, 529}, {"Act 5", "act5", 109, 863}}};
constexpr std::array<Layout, 4> Layouts {{   // Act 2 has two maps, the game picks one per game
	{"LutN", 0, 2, 4, {{"Greiz", 198, {28, 48}, {134, 100}}, {"Drognan", 177, {88, 26}, {24, 62}}},
		{{Second, {33, 9}, {19, 17}}, {Portal, {35, 10}, {22, 19}}, {Portal, {32, 13}, {23, 20}}, {Start, {30, 40}, {19, 18}}}},
	{"LutW", 0, 2, 3, {{"Greiz", 198, {26, 46}, {134, 100}}, {"Drognan", 177, {88, 28}, {24, 62}}},
		{{Second, {33, 9}, {19, 17}}, {Portal, {35, 10}, {22, 19}}, {Start, {30, 40}, {19, 18}}}},
	{"DockTown3", 1, 2, 3, {{"Asheara", 252, {33, 90}, {153, 92}}, {"Alkor", 254, {83, 8}, {150, 48}}},
		{{Portal, {31, 13}, {30, 13}}, {Start, {23, 33}, {29, 14}}, {Second, {26, 33}, {29, 15}}}},
	{"TownWest", 2, 2, 0, {{"Qual-Kehk", 515, {58, 81}, {117, 59}}, {"Cain", 520, {77, 86}, {84, 35}}}, {}},   // the only arrival is beside Malah already
}};
std::array<std::atomic_bool, 3> ActOn {};
enum : int { NotSeen, Moved, Looked, Left, Off };   // the last game's town
std::array<std::atomic_int, 3> Last {};

// ---- the game (D2R 3.4.95032) ---------------------------------------------------------------------------------------------------------------------
// (bank, level, grid of rooms, flags, map, 1 = one room). One caller, 0x3DCB20, which makes the rooms after it. The bytes hold an address of this build,
// so another build does not pass.
constexpr std::uint64_t LayRva = 0x3E0B20;
constexpr std::uint8_t  LayBytes[] {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xAC, 0x24, 0x28, 0xF8, 0xFF, 0xFF, 0x48, 0x81, 0xEC,
	0xD8, 0x08, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x85, 0xA7, 0x5E, 0x02, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x85, 0xC0, 0x07, 0x00, 0x00, 0x4C, 0x8B, 0xBD};
using LayFn = void(__fastcall*)(std::uint64_t bank, std::byte* level, void* grid, std::uint64_t flags, std::byte* map, std::uint64_t one);
std::atomic<LayFn> Next {nullptr};

// level: +4 bit 0x10 = the player's own copy, +0x34 the arrivals {tile x, tile y, kind}, +0x1F8 number of the area, +0x200 how many arrivals
// map: +8 its row of lvlprest.txt (first the number), +0x18 / +0x1C corner in tiles, +0x58 first person or object
// person: +4 class, +8 x, +0x10 next, +0x18 walk {how many, points {what, x, y}}, +0x20 type (1 = monster), +0x24 y; x and y with the corner in them
constexpr std::int32_t MostGates = 32, MostEntries = 4096;
constexpr std::uint32_t MostPoints = 64;
struct Gate { std::int32_t x, y, kind; };
struct Step { std::int32_t what, x, y; };
struct Walk { std::uint32_t count, unused; Step* steps; };

template <class T> auto At(std::byte* base, std::size_t offset) noexcept -> T& { return *reinterpret_cast<T*>(base + offset); }

struct Seen { const char* name; std::uint32_t cls; Place at; std::uint32_t points; std::byte* entry; };
struct Town {
	bool          own = false;       // the player's own copy
	std::int32_t  map = 0, entries = 0, gates = 0;
	Place         corner {};
	std::size_t   people = 0;
	Seen          person[8] {};
	Gate          gate[MostGates] {};
	const char*   odd = nullptr;     // something is not as we know it
};

auto Known(int act, std::uint32_t cls) noexcept -> const char* {
	for (const auto& layout : Layouts)
		for (std::size_t i = 0; layout.act == act && i < layout.people; ++i) if (layout.person[i].cls == cls) return layout.person[i].name;
	return nullptr;
}

auto AreaOf(std::byte* level) noexcept -> std::uint32_t {
	__try {
		return level != nullptr ? At<std::uint32_t>(level, 0x1F8) : 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

// reads only; no C++ objects in here and in Write (__try)
void Read(std::byte* level, std::byte* map, int act, Town& town) noexcept {
	__try {
		town.own   = (At<std::uint32_t>(level, 4) & 0x10) != 0;
		town.gates = At<std::int32_t>(level, 0x200);
		std::byte* const row = map != nullptr ? At<std::byte*>(map, 8) : nullptr;
		if (row == nullptr || town.gates < 0 || town.gates > MostGates) { town.odd = "the area is not built as we know it"; return; }
		town.map    = At<std::int32_t>(row, 0);
		town.corner = {At<std::int32_t>(map, 0x18), At<std::int32_t>(map, 0x1C)};
		for (std::int32_t i = 0; i < town.gates; ++i) {
			const Gate& gate = At<Gate>(level, 0x34 + static_cast<std::size_t>(i) * sizeof(Gate));
			town.gate[i] = {gate.x - town.corner.x, gate.y - town.corner.y, gate.kind};
		}
		for (std::byte* entry = At<std::byte*>(map, 0x58); entry != nullptr; entry = At<std::byte*>(entry, 0x10)) {
			if (++town.entries > MostEntries) { town.odd = "the list of people has no end"; return; }
			if (At<std::int32_t>(entry, 0x20) != 1) continue;
			const auto        cls  = At<std::uint32_t>(entry, 4);
			const char* const name = Known(act, cls);
			if (name == nullptr) continue;
			const Walk* const walk = At<const Walk*>(entry, 0x18);
			if (town.people == std::size(town.person) || (walk != nullptr && (walk->count > MostPoints || (walk->count > 0 && walk->steps == nullptr)))) {
				town.odd = "the people are not listed as we know it";
				return;
			}
			town.person[town.people++] = {name, cls, {At<std::int32_t>(entry, 8) - town.corner.x * 5, At<std::int32_t>(entry, 0x24) - town.corner.y * 5}, walk != nullptr ? walk->count : 0, entry};
		}
		if (town.map != Acts[static_cast<std::size_t>(act)].map) town.odd = "it has another map";
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		town.odd = "it could not be read";
	}
}

// What a map moves: which person and which arrival of the town. missing = the first one that is not where the game's map has it (or is there twice).
struct Plan { std::size_t person[MostPeople] {}, gate[MostArrivals] {}; int found = 0; char missing[64] {}; };
void Compare(const Layout& layout, const Town& town, Plan& plan) noexcept {
	const auto miss = [&plan](const char* what, const Place& at) {
		if (plan.missing[0] == 0) std::snprintf(plan.missing, sizeof(plan.missing), "%s is not at %d, %d", what, at.x, at.y);
	};
	for (std::size_t i = 0; i < layout.people; ++i) {
		const auto& want = layout.person[i];
		int times = 0;
		for (std::size_t k = 0; k < town.people; ++k)
			if (town.person[k].cls == want.cls && town.person[k].at.x == want.from.x && town.person[k].at.y == want.from.y) { plan.person[i] = k; ++times; }
		if (times == 1) ++plan.found;
		else miss(want.name, want.from);
	}
	for (std::size_t i = 0; i < layout.arrivals; ++i) {
		const auto& want = layout.arrival[i];
		int times = 0;
		for (std::int32_t k = 0; k < town.gates; ++k)
			if (town.gate[k].kind == want.kind && town.gate[k].x == want.from.x && town.gate[k].y == want.from.y) { plan.gate[i] = static_cast<std::size_t>(k); ++times; }
		if (times == 1) ++plan.found;
		else miss(want.kind == Portal ? "the town portal" : want.kind == Start ? "the start" : "the second start", want.from);
	}
}

auto Write(const Layout& layout, const Plan& plan, const Town& town, std::byte* level) noexcept -> bool {
	__try {
		for (std::size_t i = 0; i < layout.people; ++i) {
			std::byte* const   entry = town.person[plan.person[i]].entry;
			const std::int32_t x = layout.person[i].to.x + town.corner.x * 5, y = layout.person[i].to.y + town.corner.y * 5;
			At<std::int32_t>(entry, 8)    = x;
			At<std::int32_t>(entry, 0x24) = y;
			const Walk* const walk = At<const Walk*>(entry, 0x18);
			for (std::uint32_t k = 0; walk != nullptr && k < walk->count; ++k) walk->steps[k] = {1, x, y};   // 1 = go there; he is there, so he stands
		}
		for (std::size_t i = 0; i < layout.arrivals; ++i) {
			Gate& gate = At<Gate>(level, 0x34 + plan.gate[i] * sizeof(Gate));
			gate.x = layout.arrival[i].to.x + town.corner.x;
			gate.y = layout.arrival[i].to.y + town.corner.y;
		}
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

// ---- after the game laid out a town; the game's thread of the host (or of the player's own copy) -----------------------------------------------------
template <class... Args> void Say(const char* format, Args... args) noexcept {   // no std::string: nothing is allocated here
	char line[400];
	std::snprintf(line, sizeof(line), format, args...);
	Ctx->LogInfo(line);
}

void AfterTown(int act, std::byte* level, std::byte* map) noexcept {
	const auto& a    = Acts[static_cast<std::size_t>(act)];
	auto&       last = Last[static_cast<std::size_t>(act)];
	const bool  look = OnlyLook(), on = ActOn[static_cast<std::size_t>(act)].load();
	Town town;
	Read(level, map, act, town);
	if (town.own) {
		if (look) Say("Town Places: %s, the player's own copy of the town: left alone.", a.name);
		return;
	}
	if (!look && !on) { last.store(Off); return; }

	const Layout* best = nullptr;
	Plan          plan;
	for (const auto& layout : Layouts) {
		if (layout.act != act || town.odd != nullptr) continue;
		Plan one;
		Compare(layout, town, one);
		if (best != nullptr && one.missing[0] != 0 && one.found <= plan.found) continue;
		best = &layout;
		plan = one;
		if (one.missing[0] == 0) break;
	}
	const char* const wrong = town.odd != nullptr ? town.odd : best == nullptr ? "no map known" : plan.missing[0] != 0 ? plan.missing : nullptr;

	if (look) {
		Say("Town Places: %s, only looking: area %u, map %d, corner at tile %d, %d, %d people and objects, %d arrivals.", a.name, a.level, town.map, town.corner.x, town.corner.y,
			town.entries, town.gates);
		for (std::size_t i = 0; i < town.people; ++i)
			Say("Town Places: %s, %s at %d, %d (%u points to walk to).", a.name, town.person[i].name, town.person[i].at.x, town.person[i].at.y, town.person[i].points);
		for (std::int32_t i = 0; town.odd == nullptr && i < town.gates; ++i)
			Say("Town Places: %s, arrival of kind %d at tile %d, %d.", a.name, town.gate[i].kind, town.gate[i].x, town.gate[i].y);
		if (wrong != nullptr) Say("Town Places: %s would stay as it is: %s.", a.name, wrong);
		else Say("Town Places: %s has the places of the map %s, all found. Nothing was moved.", a.name, best->name);
		last.store(Looked);
		return;
	}
	if (wrong != nullptr) {
		Say("Town Places: %s stays as it is: %s.", a.name, wrong);
		last.store(Left);
		return;
	}
	if (!Write(*best, plan, town, level)) {   // was read a moment ago, so this does not happen
		Say("Town Places: %s could not be changed completely.", a.name);
		last.store(Left);
		return;
	}
	Say("Town Places: %s (map %s): %u people and %u arrivals have their new places.", a.name, best->name, static_cast<unsigned>(best->people), static_cast<unsigned>(best->arrivals));
	last.store(Moved);
}

void __fastcall LayOut(std::uint64_t bank, std::byte* level, void* grid, std::uint64_t flags, std::byte* map, std::uint64_t one) noexcept {
	const auto next = SkWrap::Original(Next);
	if (next == nullptr) return;
	next(bank, level, grid, flags, map, one);
	if (!Moves.load(std::memory_order_relaxed) && !OnlyLook()) return;
	const std::uint32_t area = AreaOf(level);
	for (std::size_t i = 0; i < Acts.size(); ++i) if (Acts[i].level == area) AfterTown(static_cast<int>(i), level, map);
}

auto Install() -> bool {   // once: when the module is on or looks for the first time
	if (Wrapped.load() != 0) return Wrapped.load() > 0;
	Wrapped.store(-1);
	void* next = nullptr;
	if (!SkCall::May(Ctx, LayRva, LayBytes)) WrapOff = SkCall::Reason(Ctx, LayRva, LayBytes, sizeof(LayBytes));
	else if (const char* why = SkWrap::Put(Ctx, Mut, LayRva, reinterpret_cast<void*>(LayOut), 0, Transaction, next); why != nullptr) WrapOff = why;
	else {
		Next.store(reinterpret_cast<LayFn>(next), std::memory_order_release);
		Wrapped.store(1);
		return true;
	}
	Ctx->LogInfo(("Town Places: off - " + WrapOff + ".").c_str());
	return false;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		B("Act 2", Sect, "act2", "true"),
		X("Greiz stands near the town portal, Drognan by the way out"),
		X("of the town, and you arrive near the portal."),
		B("Act 3", Sect, "act3", "true"),
		X("Asheara stands near the town portal, Alkor beside the"),
		X("waypoint, and you arrive near them."),
		B("Act 5", Sect, "act5", "true"),
		X("Qual-Kehk stands beside the waypoint, Cain up at Malah."),
		H("Good to know"),
		X("A change counts from the next new game on. The people who"),
		X("moved stand still. If another mod changes the map of a"),
		X("town, that town stays as it is. In multiplayer the host"),
		X("needs it; then it counts for all."),
	};
}
auto Note() -> const char* { return !NotReady.empty() ? NotReady.c_str() : Wrapped.load() < 0 ? "Does not work with this game or D2RLoader version" : nullptr; }

}  // namespace

void TownPlacesSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Town Places",
		.desc = "People and town portal closer together",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto TownPlacesInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	try {
		if (context->QueryService(&Mut) != D2RL::ServiceQueryResult::Success || !D2RL::HasMutationServiceField(Mut, D2RL::MutationServiceRevertTransactionFieldEnd)) {
			NotReady = "Needs D2RLoader 1.4.2 or newer";
			return false;
		}
		NotReady.clear();
	} catch (...) {
		return false;
	}
	TownPlacesRefresh();
	return true;
}

void TownPlacesRefresh() noexcept {
	if (!NotReady.empty()) return;
	try {
		const bool bundle = CfgBool("bundle", "enabled", true);
		for (std::size_t i = 0; i < Acts.size(); ++i) ActOn[i].store(CfgBool(Sect, Acts[i].key, true));
		const bool on = bundle && CfgBool(Sect, "enabled", true), look = bundle && CfgBool(Sect, "log_only", false);
		const bool there = (on || look || LookNow.load()) && Install();
		Moves.store(on && there);
		LookSaved.store(look && there);
	} catch (...) {
		Moves.store(false);
		LookSaved.store(false);
	}
}

void TownPlacesUnload() noexcept {
	Moves.store(false);
	LookSaved.store(false);
	LookNow.store(false);
	SkWrap::Remove(Ctx, Mut, Transaction);
}

auto TownPlacesLookSwitch() noexcept -> bool {
	try {
		if (!NotReady.empty() || (!LookNow.load() && !Install())) return false;
		LookNow.store(!LookNow.load());
		return true;
	} catch (...) {
		return false;
	}
}

auto TownPlacesStatus() -> std::string {
	const std::string name = "Town Places: ";
	if (!NotReady.empty()) return name + "off - " + NotReady;
	if (Wrapped.load() < 0) return name + "off - " + WrapOff;
	if (!Moves.load() && !OnlyLook()) return name + "off";
	std::string text = name + (OnlyLook() ? "only looking, nothing is moved" : "on");
	for (std::size_t i = 0; i < Acts.size(); ++i) {
		const int last = Last[i].load();
		text += std::string(", ") + Acts[i].name + " " + (last == Moved ? "moved" : last == Looked ? "looked at (see the log)" : last == Left ? "left as it is (see the log)" : last == Off ? "off"
			: OnlyLook() || ActOn[i].load() ? "not seen yet" : "off");
	}
	return text;
}
