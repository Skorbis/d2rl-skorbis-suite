// Skorbis QoL Bundle - Act IV Pillars ([act4_pillars], on at first): the pillars in the hall of the Pandemonium Fortress and those at the foot of the stairs
// are always see-through, not only while you stand behind them. Only looks, only on this PC.
//
// How the game does it (D2R 3.4.95032): once per picture it lays 20 x 20 tiles round the player (0x6B5C20): no wall, a wall, a wall that hides the player.
// Then every pillar and wall of the scenery with a WallTransparencyComponent looks up its tile there and fades in or out (0x69C7E0). Our wrap calls the game's
// function and then marks the walls of these pillars as "hides the player" too. The look and the speed of the fade are the game's own, so all are alike.
// Why no SDK way and no data mod: nothing in the SDK reaches the scenery, and the file of the town can only say which tile a pillar belongs to.
#include "qol.h"
#include "function_wrap.h"
#include "game_call.h"
#include "settings_model.h"

#include <atomic>
#include <cstdint>

namespace {

constexpr const char*   Sect     = "act4_pillars";
constexpr std::uint32_t Fortress = 103;   // levels.txt
constexpr int           Side     = 20;    // tiles round the player, each way

// The walls of the pillars, counted from the corner of the town's map (fortress.json, wallTileLocalCoord): the row in the hall, the three free columns at the
// foot of the stairs with their arches. The columns at both ends belong to the sheds and stay as they are.
struct Area { std::int32_t x0, x1, y0, y1; };
constexpr Area Pillars[] {{7, 7, 10, 10}, {15, 15, 7, 10}};

const D2RL::PluginContext*  Ctx = nullptr;
const D2RL::MutationService* Mut = nullptr;
std::string      NotReady = "Not started";   // empty = the loader has what it needs
std::string      WrapOff;                    // why the wrap is not there
std::atomic_bool On {false};
std::atomic_int  Wrapped {0};                // 0 = not tried yet, 1 = there, -1 = refused
std::atomic_int  Marked {-1};                // walls marked in the last picture in the fortress, -1 = not there yet
D2RL::Mutations::TransactionHandle Transaction = D2RL::Mutations::InvalidTransactionHandle;

// ---- the game (D2R 3.4.95032) ---------------------------------------------------------------------------------------------------------------------
constexpr std::uint64_t WallsRva = 0x6B5C20;   // (the scenery of the area) -> nothing that is used
constexpr std::uint8_t  WallsBytes[] {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x8D, 0x6C, 0x24, 0xD1, 0x48, 0x81,
	0xEC, 0xA8, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0x81, 0xF0, 0x02, 0x00, 0x00, 0x4C, 0x8B, 0xE9, 0x4D,
	0x85, 0xC0, 0x7E, 0x11, 0x48, 0x8B, 0x89, 0xE8, 0x02, 0x00, 0x00, 0xBA, 0xFF, 0x00, 0x00, 0x00};
// further down in it: the list of rooms, the room's place and the corner of the tiles; all places that we read stand in these bytes
constexpr std::uint64_t RoomsRva = 0x6B5D10;
constexpr std::uint8_t  RoomsBytes[] {0xB8, 0x02, 0x00, 0x00, 0xB0, 0x02, 0x00, 0x00, 0x4C, 0x89, 0x65, 0x7F, 0x49, 0x03, 0xCC, 0x48,
	0x89, 0x4D, 0x6F, 0x4C, 0x3B, 0xE1, 0x0F, 0x84, 0xF9, 0x02, 0x00, 0x00, 0x4C, 0x89, 0xB4, 0x24,
	0xA0, 0x00, 0x00, 0x00, 0x4C, 0x89, 0xBC, 0x24, 0x98, 0x00, 0x00, 0x00, 0x0F, 0x1F, 0x40, 0x00,
	0x49, 0x8B, 0x7C, 0x24, 0x08, 0x48, 0x85, 0xFF};
constexpr std::uint64_t PlaceRva = 0x6B5D90;
constexpr std::uint8_t  PlaceBytes[] {0x8B, 0x57, 0x60, 0x41, 0x2B, 0x95, 0x28, 0x1E, 0x00, 0x00, 0x03, 0x53, 0x08, 0x83, 0xFA, 0x13,
	0x0F, 0x87, 0x7A, 0x01, 0x00, 0x00, 0x44, 0x8B, 0x47, 0x64, 0x45, 0x2B, 0x85, 0x2C, 0x1E, 0x00,
	0x00, 0x44, 0x03, 0x43, 0x0C, 0x41, 0x83, 0xF8, 0x13, 0x0F, 0x87, 0x61, 0x01, 0x00, 0x00, 0x8D,
	0x04, 0x92, 0x41, 0x8D, 0x0C, 0x80, 0x4C, 0x63, 0xF9, 0x49, 0x8D, 0xB5, 0xE8, 0x02, 0x00, 0x00,
	0x4C, 0x89, 0x7D, 0x67, 0x4C, 0x3B, 0x7E, 0x08, 0x72, 0x1A, 0x48, 0x8D, 0x45, 0x67, 0x48, 0x89,
	0x75, 0xB7, 0x48, 0x8D, 0x4D, 0xAF, 0x48, 0x89, 0x45, 0xAF, 0xE8, 0xB1, 0xA4, 0xFE, 0xFF, 0x84};
using WallsFn = void*(__fastcall*)(void* scenery);
std::atomic<WallsFn> Next {nullptr};

template <class T> auto At(const void* base, std::size_t offset) noexcept -> T { return *reinterpret_cast<const T*>(static_cast<const char*>(base) + offset); }

// after the game's own function, on its thread: everything read here was read by it a moment ago, but the area of the room and the corner of its map
void Mark(void* scenery) noexcept {
	auto* const cells = At<std::uint8_t*>(scenery, 0x2E8);
	if (cells == nullptr || At<std::int64_t>(scenery, 0x2F0) != Side * Side) return;
	const auto* room  = At<const char*>(scenery, 0x2B0);
	const auto  rooms = At<std::int64_t>(scenery, 0x2B8);
	for (std::int64_t i = 0; i < rooms; ++i, room += 0x2B0) {
		const auto* const own = At<const void*>(room, 8);
		if (own == nullptr || At<std::int32_t>(own, 0x74) != 2) continue;   // 2 = a room of a fixed map
		const auto* const level  = At<const void*>(own, 0x90);
		if (level == nullptr || At<std::uint32_t>(level, 0x1F8) != Fortress) continue;   // at the gate the rooms of the next area are in the list too
		const auto* const preset = At<const void*>(own, 0x40);
		const auto* const map    = preset != nullptr && At<std::int32_t>(preset, 0) != 0 ? At<const void*>(preset, 8) : nullptr;
		if (map == nullptr) continue;
		const std::int32_t x = At<std::int32_t>(map, 0x18) - At<std::int32_t>(scenery, 0x1E28), y = At<std::int32_t>(map, 0x1C) - At<std::int32_t>(scenery, 0x1E2C);
		int marked = 0;
		for (const Area& one : Pillars)
			for (std::int32_t tx = x + one.x0; tx <= x + one.x1; ++tx)
				for (std::int32_t ty = y + one.y0; ty <= y + one.y1; ++ty) {
					if (tx < 0 || ty < 0 || tx >= Side || ty >= Side) continue;
					std::uint8_t& cell = cells[tx * Side + ty];
					if (cell == 0xFF) continue;   // no wall there
					cell = 1;
					++marked;
				}
		Marked.store(marked, std::memory_order_relaxed);
		return;
	}
}

auto __fastcall Walls(void* scenery) noexcept -> void* {
	const auto next = SkWrap::Original(Next);
	void* const said = next != nullptr ? next(scenery) : nullptr;
	if (scenery != nullptr && On.load(std::memory_order_relaxed)) Mark(scenery);
	return said;
}

auto Install() -> bool {   // once: when the module is on for the first time
	if (Wrapped.load() != 0) return Wrapped.load() > 0;
	Wrapped.store(-1);
	void* next = nullptr;
	if (!SkCall::May(Ctx, WallsRva, WallsBytes)) WrapOff = SkCall::Reason(Ctx, WallsRva, WallsBytes, sizeof(WallsBytes));
	else if (!Ctx->CheckExpectedBytes(RoomsRva, RoomsBytes, sizeof(RoomsBytes))) WrapOff = SkCall::Reason(Ctx, RoomsRva, RoomsBytes, sizeof(RoomsBytes));
	else if (!Ctx->CheckExpectedBytes(PlaceRva, PlaceBytes, sizeof(PlaceBytes))) WrapOff = SkCall::Reason(Ctx, PlaceRva, PlaceBytes, sizeof(PlaceBytes));
	else if (const char* why = SkWrap::Put(Ctx, Mut, WallsRva, reinterpret_cast<void*>(Walls), 0, Transaction, next); why != nullptr) WrapOff = why;
	else {
		Next.store(reinterpret_cast<WallsFn>(next), std::memory_order_release);
		Wrapped.store(1);
		return true;
	}
	Ctx->LogInfo(("Act IV Pillars: off - " + WrapOff + ".").c_str());
	return false;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("In the town of Act IV the pillars in the hall with the"),
		X("stash, and those on the way down to Halbu, are always"),
		X("see-through. In the normal game they are that only while"),
		X("you stand behind them."),
		X("Only looks, only on this PC."),
	};
}
auto Note() -> const char* { return !NotReady.empty() ? NotReady.c_str() : Wrapped.load() < 0 ? "Does not work with this game or D2RLoader version" : nullptr; }

}  // namespace

void Act4PillarsSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Act IV Pillars",
		.desc = "Always see-through in the town",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto Act4PillarsInit(const D2RL::PluginContext* context) noexcept -> bool {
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
	Act4PillarsRefresh();
	return true;
}

void Act4PillarsRefresh() noexcept {
	if (!NotReady.empty()) return;
	try {
		On.store(CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true) && Install());
	} catch (...) {
		On.store(false);
	}
}

void Act4PillarsUnload() noexcept {
	On.store(false);
	SkWrap::Remove(Ctx, Mut, Transaction);
}

auto Act4PillarsStatus() -> std::string {
	const std::string name = "Act IV Pillars: ";
	if (!NotReady.empty()) return name + "off - " + NotReady;
	if (Wrapped.load() < 0) return name + "off - " + WrapOff;
	if (!On.load()) return name + "off";
	const int marked = Marked.load();
	return name + "on, " + (marked < 0 ? std::string("not in the town of Act IV yet") : std::to_string(marked) + " walls near you marked");
}
