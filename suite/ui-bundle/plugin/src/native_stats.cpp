// Skorbis UI Bundle - shared helper "native stats" (native_stats.cpp), used by Stat Tooltips.

// The local player's and the mercenary's unit, its states (skills, auras, curses), skill levels, items and the game difficulty.
// The SDK 0.5.0 has no getter for these (checked for 3.4.95032), so game functions are CALLED after a
// byte check - no hook, no patch. Stat values go through the SDK StatService (readUnitStat, Effective). Every call runs inside
// SEH: a bad pointer only makes the read fail. UI thread only. Game build 3.4.95032 (witnesses checked 2026-12-09).

//   0x08B2D0 GetLocalDataContext() -> int (0..7)          0x09A480 GetLocalPlayer(context) -> unit
//   0x13ABC0 GetMercenaryId(owner, petType, index)         0x09A5D0 GetUnit(unitId, unitType) -> unit
//   0x433FFC E8 -> 0x2F5940 GetStatListFromUnitAndState     0x48FF00 GetGameFromUnit (difficulty byte +0x104)
//   0x34A360 / 0x388C10 / 0x38ABA0 / 0x36EF50 unit inventory, first / next item, item code (the mercenary's items)
//   0x33DCD0 SkillById, 0x33D1E0 SkillLevel (loader thunk)
// Approach from MadMike's character-resistance-display (MIT), Buff HUD 1.1.0 (MIT, MindH1ve), RuffnecKk-D2RLoader-Suite (MIT).

#include "bundle.h"

#include <string>

#include <windows.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

constexpr std::uintptr_t GetLocalDataContextRva = 0x08B2D0;
constexpr std::uintptr_t GetLocalPlayerRva      = 0x09A480;
constexpr std::uintptr_t GetUnitRva             = 0x09A5D0;
constexpr std::uintptr_t GetMercenaryIdRva      = 0x13ABC0;

constexpr std::array<std::uint8_t, 32> GetLocalDataContextExpected {
	0x8B, 0x05, 0x2E, 0x84, 0x99, 0x02, 0xC3, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC,
	0x8B, 0x05, 0x76, 0x84, 0x99, 0x02, 0xC3, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC };
constexpr std::array<std::uint8_t, 32> GetLocalPlayerExpected {
	0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x83, 0xF9, 0x08, 0x0F, 0x83, 0x85,
	0x00, 0x00, 0x00, 0x8B, 0xD9, 0x48, 0x89, 0x5C, 0x24, 0x38, 0x48, 0x83, 0xFB, 0x08, 0x72, 0x19 };
constexpr std::array<std::uint8_t, 6> GetUnitExpected { 0x4C, 0x63, 0xCA, 0x48, 0x8D, 0x05 };
constexpr std::array<std::uint8_t, 12> GetMercenaryIdExpected {
	0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48 };

using GetLocalDataContextFn = std::int32_t(__fastcall*)() noexcept;
using GetLocalPlayerFn      = void*(__fastcall*)(std::int32_t context) noexcept;
using GetUnitFn             = void*(__fastcall*)(std::uint32_t unitId, std::int32_t unitType) noexcept;
using GetMercenaryIdFn      = std::int32_t(__fastcall*)(void* owner, std::int32_t petType, std::int32_t index) noexcept;

GetLocalDataContextFn LocalContext {};
GetLocalPlayerFn      LocalPlayer {};
GetUnitFn             UnitById {};
GetMercenaryIdFn      MercId {};
const D2RL::PluginContext* StatCtx = nullptr;
const D2RL::StatService*   StatSvc = nullptr;

// SEH helpers: no C++ objects with destructors inside.
auto PlayerUnit() noexcept -> void* {
	__try {
		const std::int32_t ctx = LocalContext();
		if (ctx < 0 || ctx >= 8) return nullptr;
		return LocalPlayer(ctx);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return nullptr;
	}
}

auto MercUnit(void* player, bool& hasMerc) noexcept -> void* {
	hasMerc = false;
	__try {
		const std::int32_t id = MercId(player, 7, 0);
		if (id < 0) return nullptr;
		hasMerc = true;
		return UnitById(static_cast<std::uint32_t>(id), 1);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return nullptr;
	}
}

auto Stat(void* unit, std::int32_t stat, std::int32_t layer, std::int32_t& out) noexcept -> bool {
	__try {
		return StatSvc->readUnitStat(StatCtx, static_cast<D2RL::Native::Unit*>(unit), static_cast<std::uint32_t>(stat), static_cast<std::uint32_t>(layer),
			D2RL::Stats::ValueKind::Effective, &out) == D2RL::Stats::Result::Success;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

bool playerReady = false;
bool mercReady   = false;

// probe: the stat list a state (skill, aura, curse) attached to the unit (Buff HUD 1.1.0, MIT, MindH1ve).
// Byte check on a call site that targets the function: E8 rel32 at 0x433FFC -> 0x2F5940.
constexpr std::uintptr_t StateListCallRva = 0x433FFC;
constexpr std::array<std::uint8_t, 5> StateListCallExpected { 0xE8, 0x3F, 0x19, 0xEC, 0xFF };
constexpr std::uintptr_t GetStatListFromUnitAndStateRva = 0x2F5940;
using GetStateListFn = void*(__fastcall*)(void* unit, std::int32_t state) noexcept;
GetStateListFn StateList {};

// game difficulty. GetGameFromUnit 0x48FF00 (Buff HUD 1.1.0, MIT; expected bytes copied); the game's difficulty
// byte at +0x104 (RuffnecKk-D2RLoader-Suite doll-explosion, MIT). Used only when the byte is 0, 1 or 2.
constexpr std::uintptr_t GetGameFromUnitRva = 0x48FF00;
constexpr std::array<std::uint8_t, 32> GetGameFromUnitExpected {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0xD9, 0x48, 0x85, 0xC9, 0x75, 0x20, 0x88, 0x4C,
    0x24, 0x30, 0x48, 0x8D, 0x4C, 0x24, 0x30, 0xE8,
    0x44, 0xD9, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01,
};
using GameFromUnitFn = void*(__fastcall*)(void* unit) noexcept;
GameFromUnitFn GameFromUnit {};

auto DifficultyOf(void* unit) noexcept -> int {
	__try {
		void* game = GameFromUnit(unit);
		if (game == nullptr) return -1;
		const std::uint8_t value = *(static_cast<const std::uint8_t*>(game) + 0x104);
		return value <= 2 ? value : -1;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return -1;
	}
}

// walking a unit's items (RuffnecKk-D2RLoader-Suite mass-identify, MIT): RVAs + expected bytes for 3.4.95032 (same as 3.3.93847).
constexpr std::uintptr_t GetUnitInventoryRva = 0x34A360;
constexpr std::uintptr_t GetItemCodeRva      = 0x36EF50;
constexpr std::uintptr_t GetFirstItemRva     = 0x388C10;
constexpr std::uintptr_t GetNextItemRva      = 0x38ABA0;
constexpr std::array<std::uint8_t, 32> GetUnitInventoryExpected {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x56, 0x48, 0x83,
    0xEC, 0x20, 0x48, 0x8B, 0xF1, 0x48, 0x85, 0xC9,
    0x75, 0x13, 0x88, 0x4C, 0x24, 0x30, 0x48, 0x8D,
    0x4C, 0x24, 0x30, 0xE8, 0x70, 0xCC, 0xFF, 0xFF,
};
constexpr std::array<std::uint8_t, 32> GetFirstItemExpected {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0xD9, 0x48, 0x85, 0xC9, 0x74, 0x2E, 0x81, 0x39,
    0x04, 0x03, 0x02, 0x01, 0x74, 0x1C, 0x48, 0x8D,
    0x4C, 0x24, 0x30, 0xC6, 0x44, 0x24, 0x30, 0x00,
};
constexpr std::array<std::uint8_t, 32> GetNextItemExpected {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0xD9, 0x48, 0x85, 0xC9, 0x75, 0x10, 0x88, 0x4C,
    0x24, 0x30, 0x48, 0x8D, 0x4C, 0x24, 0x30, 0xE8,
    0x84, 0x98, 0xFF, 0xFF, 0xEB, 0x67, 0xE8, 0x0D,
};
constexpr std::array<std::uint8_t, 32> GetItemCodeExpected {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83,
    0xEC, 0x20, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xC9,
    0x75, 0x13, 0x88, 0x4C, 0x24, 0x30, 0x48, 0x8D,
    0x4C, 0x24, 0x30, 0xE8, 0x80, 0x83, 0xFF, 0xFF,
};
using UnitFn  = void*(__fastcall*)(void*) noexcept;
using CodeFn  = std::uint32_t(__fastcall*)(void*) noexcept;
UnitFn UnitInventory {};
UnitFn FirstItem {};
UnitFn NextItem {};
CodeFn ItemCode {};

// Fills codes/values for up to max items of the unit; returns the count, -1 on a failed read.
auto WalkItems(void* unit, std::int32_t statId, std::uint32_t* codes, std::int32_t* values, int max) noexcept -> int {
	__try {
		void* inventory = UnitInventory(unit);
		if (inventory == nullptr) return 0;
		int count = 0;
		for (void* item = FirstItem(inventory); item != nullptr && count < max; item = NextItem(item)) {
			codes[count]  = ItemCode(item);
			std::int32_t v = 0;
			values[count] = StatSvc->readUnitStat(StatCtx, static_cast<D2RL::Native::Unit*>(item), static_cast<std::uint32_t>(statId), 0,
				D2RL::Stats::ValueKind::Effective, &v) == D2RL::Stats::Result::Success ? v : 0;
			++count;
		}
		return count;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return -1;
	}
}

auto StateListOf(void* unit, std::int32_t state) noexcept -> void* {
	__try {
		return StateList(unit, state);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return nullptr;
	}
}

auto ReadBytes(const void* from, void* to, std::size_t size) noexcept -> bool {
	__try {
		std::memcpy(to, from, size);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

}  // namespace

auto NativeStatsInit(const D2RL::PluginContext* context) noexcept -> bool {
	StatCtx = context;
	if (context->QueryService(&StatSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasStatServiceField(StatSvc, D2RL::StatServiceRequiredSize)) {
		StatSvc = nullptr;
		context->LogInfo("Native stats: no StatService - game stat totals are off (boxes use the item sums).");
		return false;
	}
	const auto check = [&](std::uintptr_t rva, const std::uint8_t* bytes, std::size_t size) {
		return context->CheckExpectedBytes(rva, bytes, static_cast<std::uint32_t>(size));
	};
	playerReady = check(GetLocalDataContextRva, GetLocalDataContextExpected.data(), GetLocalDataContextExpected.size())
		&& check(GetLocalPlayerRva, GetLocalPlayerExpected.data(), GetLocalPlayerExpected.size());
	mercReady = playerReady
		&& check(GetUnitRva, GetUnitExpected.data(), GetUnitExpected.size())
		&& check(GetMercenaryIdRva, GetMercenaryIdExpected.data(), GetMercenaryIdExpected.size());
	if (playerReady) {
		LocalContext = reinterpret_cast<GetLocalDataContextFn>(context->exeBase + GetLocalDataContextRva);
		LocalPlayer  = reinterpret_cast<GetLocalPlayerFn>(context->exeBase + GetLocalPlayerRva);
	}
	if (mercReady) {
		UnitById = reinterpret_cast<GetUnitFn>(context->exeBase + GetUnitRva);
		MercId   = reinterpret_cast<GetMercenaryIdFn>(context->exeBase + GetMercenaryIdRva);
	}
	if (mercReady && check(GetUnitInventoryRva, GetUnitInventoryExpected.data(), GetUnitInventoryExpected.size())
		&& check(GetFirstItemRva, GetFirstItemExpected.data(), GetFirstItemExpected.size())
		&& check(GetNextItemRva, GetNextItemExpected.data(), GetNextItemExpected.size())
		&& check(GetItemCodeRva, GetItemCodeExpected.data(), GetItemCodeExpected.size())) {
		UnitInventory = reinterpret_cast<UnitFn>(context->exeBase + GetUnitInventoryRva);
		FirstItem     = reinterpret_cast<UnitFn>(context->exeBase + GetFirstItemRva);
		NextItem      = reinterpret_cast<UnitFn>(context->exeBase + GetNextItemRva);
		ItemCode      = reinterpret_cast<CodeFn>(context->exeBase + GetItemCodeRva);
	}
	if (playerReady && check(GetGameFromUnitRva, GetGameFromUnitExpected.data(), GetGameFromUnitExpected.size())) {
		GameFromUnit = reinterpret_cast<GameFromUnitFn>(context->exeBase + GetGameFromUnitRva);
	}
	if (playerReady && check(StateListCallRva, StateListCallExpected.data(), StateListCallExpected.size())) {
		StateList = reinterpret_cast<GetStateListFn>(context->exeBase + GetStatListFromUnitAndStateRva);
	}
	context->LogInfo(playerReady
		? (mercReady ? "Native stats active: player + mercenary stat totals."
		             : "Native stats active for the player only (mercenary functions do not match this game build).")
		: "Native stats: the local-player functions do not match this game build - game stat totals are off.");
	return playerReady;
}

auto ReadPlayerStat(std::int32_t stat, std::int32_t& value) noexcept -> bool {
	if (!playerReady) return false;
	void* player = PlayerUnit();
	return player != nullptr && Stat(player, stat, 0, value);
}

auto ReadMercStat(std::int32_t stat, std::int32_t& value, bool& hasMerc) noexcept -> bool {
	hasMerc = false;
	if (!mercReady) return false;
	void* player = PlayerUnit();
	if (player == nullptr) return false;
	void* merc = MercUnit(player, hasMerc);
	if (!hasMerc) return true;  // no mercenary: a valid answer
	return merc != nullptr && Stat(merc, stat, 0, value);
}

// Console "skbp states" (for bug reports): every state 1..511 attached to the player, with the stat list's header and
// its first stats, written to the plugin log.
auto NativeLogStates(const D2RL::PluginContext* context) noexcept -> void {
	if (StateList == nullptr) {
		context->LogInfo("skbp states: state lookup not available (byte check failed).");
		return;
	}
	void* player = PlayerUnit();
	if (player == nullptr) {
		context->LogInfo("skbp states: no player.");
		return;
	}
	char line[600] {};
	int found = 0;
	for (std::int32_t state = 1; state < 512; ++state) {   // no state 0: the game logs an assertion when asked for it
		void* list = StateListOf(player, state);
		if (list == nullptr) continue;
		++found;
		std::uint8_t head[0x60] {};
		if (!ReadBytes(list, head, sizeof(head))) {
			std::snprintf(line, sizeof(line), "state %d: list %p unreadable", state, list);
			context->LogInfo(line);
			continue;
		}
		std::uint32_t flags = 0, st = 0, expire = 0, skill = 0, level = 0;
		std::memcpy(&flags, head + 0x1C, 4); std::memcpy(&st, head + 0x20, 4); std::memcpy(&expire, head + 0x24, 4);
		std::memcpy(&skill, head + 0x28, 4); std::memcpy(&level, head + 0x2C, 4);
		std::snprintf(line, sizeof(line), "state %d: flags %08X state %u expire %u skill %u level %u", state, flags, st, expire, skill, level);
		context->LogInfo(line);
		std::string hex = "  raw 0x30-0x5F:";
		for (int i = 0x30; i < 0x60; ++i) {
			char b[4];
			std::snprintf(b, sizeof(b), " %02X", head[i]);
			hex += b;
		}
		context->LogInfo(hex.c_str());
		// showed 16-byte entries: u32 a, u32 statId, i32 value, u32 b (value maybe << 16).
		void* stats = nullptr;
		std::uint16_t count = 0;
		std::memcpy(&stats, head + 0x30, 8);
		std::memcpy(&count, head + 0x38, 2);
		if (stats != nullptr && count > 0 && count < 64) {
			std::uint8_t buf[64 * 16] {};
			if (ReadBytes(stats, buf, count * 16u)) {
				std::string words = "  entries:";
				for (int i = 0; i < count; ++i) {
					std::uint32_t w[4] {};
					std::memcpy(w, buf + i * 16, 16);
					char b[64];
					std::snprintf(b, sizeof(b), " (%X %u %X %X)", w[0], w[1], w[2], w[3]);
					words += b;
				}
				context->LogInfo(words.c_str());
			}
		}
	}
	std::snprintf(line, sizeof(line), "skbp states: %d states attached to the player.", found);
	context->LogInfo(line);
	context->WriteConsoleMessage(line);
}

// The unit asked about: the player, or (merc = true) the player's mercenary.
static auto TargetUnit(bool merc) noexcept -> void* {
	void* player = PlayerUnit();
	if (!merc || player == nullptr) return player;
	if (!mercReady) return nullptr;
	bool hasMerc = false;
	return MercUnit(player, hasMerc);
}

auto NativeStateActive(std::int32_t state, bool merc) noexcept -> bool {
	if (StateList == nullptr) return false;
	void* unit = TargetUnit(merc);
	return unit != nullptr && StateListOf(unit, state) != nullptr;
}

// the mercenary's monstats row (unit +0x04 = class id; 271 Rogue, 338 Act 2, 359 Act 3, 560/561 Act 5).
auto NativeMercClass(std::int32_t& classId) noexcept -> bool {
	void* merc = TargetUnit(true);
	if (merc == nullptr) return false;
	std::int32_t buf[2] {};
	if (!ReadBytes(merc, buf, sizeof(buf))) return false;
	if (buf[0] != 1) return false;  // unit type 1 = monster
	classId = buf[1];
	return true;
}

// (Status HUD): the mercenary's unit id (unit +0x08) and the first bytes of its unit data (unit +0x10 -> monster
// data; the hireling's name id lives there - probed with "skstatus merc").
auto NativeMercUnitId(std::uint32_t& unitId) noexcept -> bool {
	void* merc = TargetUnit(true);
	if (merc == nullptr) return false;
	std::uint32_t buf[3] {};
	if (!ReadBytes(merc, buf, sizeof(buf)) || buf[0] != 1) return false;
	unitId = buf[2];
	return true;
}

// a player's name by unit id (unit +0x10 -> player data, name = the first bytes, 0-terminated). False if not loaded.
auto NativePlayerName(std::uint32_t unitId, char* out, int size) noexcept -> bool {
	if (UnitById == nullptr || out == nullptr || size < 2) return false;
	void* unit = nullptr;
	__try {
		unit = UnitById(unitId, 0);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
	if (unit == nullptr) return false;
	void* data = nullptr;
	if (!ReadBytes(static_cast<std::uint8_t*>(unit) + 0x10, &data, sizeof(data)) || data == nullptr) return false;
	char name[32] {};
	if (!ReadBytes(data, name, sizeof(name) - 1)) return false;
	int n = 0;
	while (n < 31 && name[n] != 0) {
		const unsigned char c = static_cast<unsigned char>(name[n]);
		if (c < 0x20 || c > 0x7E) return false;   // not a plain name: wrong field
		++n;
	}
	if (n == 0) return false;
	const int copy = n < size - 1 ? n : size - 1;
	std::memcpy(out, name, static_cast<std::size_t>(copy));
	out[copy] = 0;
	return true;
}

// the local player's name (buffs you cast: "Source: Player (DuduLab)").
auto NativeLocalPlayerName(char* out, int size) noexcept -> bool {
	void* player = PlayerUnit();
	std::uint32_t buf[3] {};
	if (player == nullptr || !ReadBytes(player, buf, sizeof(buf)) || buf[0] != 0) return false;
	return NativePlayerName(buf[2], out, size);
}

// an owner monster (summon / debuff caster) for the Status HUD sources. False if the unit is not loaded.
auto NativeMonsterUnit(std::uint32_t unitId, std::uint32_t& classId, std::uint8_t* data, int size) noexcept -> bool {
	if (UnitById == nullptr) return false;
	void* unit = nullptr;
	__try {
		unit = UnitById(unitId, 1);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
	if (unit == nullptr) return false;
	std::uint32_t head[2] {};
	if (!ReadBytes(unit, head, sizeof(head)) || head[0] != 1) return false;
	classId = head[1];
	if (data == nullptr || size <= 0) return true;
	void* monster = nullptr;
	if (!ReadBytes(static_cast<std::uint8_t*>(unit) + 0x10, &monster, sizeof(monster)) || monster == nullptr) return false;
	return ReadBytes(monster, data, static_cast<std::size_t>(size));
}

auto NativeMercUnitData(std::uint8_t* out, int size) noexcept -> bool {
	void* merc = TargetUnit(true);
	if (merc == nullptr || out == nullptr || size <= 0) return false;
	void* data = nullptr;
	if (!ReadBytes(static_cast<std::uint8_t*>(merc) + 0x10, &data, sizeof(data)) || data == nullptr) return false;
	return ReadBytes(data, out, static_cast<std::size_t>(size));
}

// the player's pets of one pettype.txt row (golem 3, skeleton 4, valkyrie 2, ...). Index -> unit, nullptr at the end.
static auto PetUnit(void* player, std::int32_t petType, std::int32_t index, bool& exists) noexcept -> void* {
	exists = false;
	__try {
		const std::int32_t id = MercId(player, petType, index);
		if (id < 0) return nullptr;
		exists = true;
		return UnitById(static_cast<std::uint32_t>(id), 1);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return nullptr;
	}
}

auto NativePetCount(std::int32_t petType) noexcept -> int {
	if (!mercReady || StatSvc == nullptr) return -1;
	void* player = PlayerUnit();
	if (player == nullptr) return -1;
	int count = 0;
	for (int i = 0; i < 1; ++i) {  // the index is ignored by the game (tested in game): 0 or 1
		bool exists = false;
		PetUnit(player, petType, i, exists);
		if (!exists) break;
		++count;
	}
	return count;
}

// Stat total of pet index of a pet type (false if there is no such pet or it is not loaded on the client).
auto NativePetStat(std::int32_t petType, int index, std::int32_t stat, std::int32_t& value) noexcept -> bool {
	if (!mercReady || StatSvc == nullptr) return false;
	void* player = PlayerUnit();
	if (player == nullptr) return false;
	bool exists = false;
	void* pet = PetUnit(player, petType, index, exists);
	return pet != nullptr && Stat(pet, stat, 0, value);
}

// Monstats class id of pet index (Revive: the raised monster).
auto NativePetClass(std::int32_t petType, int index, std::int32_t& classId) noexcept -> bool {
	if (!mercReady) return false;
	void* player = PlayerUnit();
	if (player == nullptr) return false;
	bool exists = false;
	void* pet = PetUnit(player, petType, index, exists);
	if (pet == nullptr) return false;
	std::int32_t buf[2] {};
	if (!ReadBytes(pet, buf, sizeof(buf)) || buf[0] != 1) return false;
	classId = buf[1];
	return true;
}

auto NativeMercItemStats(std::int32_t statId, std::uint32_t* codes, std::int32_t* values, int max) noexcept -> int {
	if (UnitInventory == nullptr) return -1;
	void* merc = TargetUnit(true);
	if (merc == nullptr) return -1;
	return WalkItems(merc, statId, codes, values, max);
}

// The raw value a state's own stat list holds for statId (entry layout from a probe of the state list; checked by the caller).
auto NativeStateStat(std::int32_t state, std::int32_t statId, std::int32_t& raw, bool merc) noexcept -> bool {
	if (StateList == nullptr) return false;
	void* unit = TargetUnit(merc);
	if (unit == nullptr) return false;
	void* list = StateListOf(unit, state);
	if (list == nullptr) return false;
	std::uint8_t head[0x40] {};
	if (!ReadBytes(list, head, sizeof(head))) return false;
	void* stats = nullptr;
	std::uint16_t count = 0;
	std::memcpy(&stats, head + 0x30, 8);
	std::memcpy(&count, head + 0x38, 2);
	if (stats == nullptr || count == 0 || count >= 64) return false;
	std::uint8_t buf[64 * 16] {};
	if (!ReadBytes(stats, buf, count * 16u)) return false;
	for (int i = 0; i < count; ++i) {
		std::uint32_t id = 0;
		std::memcpy(&id, buf + i * 16 + 4, 4);
		if (id == static_cast<std::uint32_t>(statId)) {
			std::memcpy(&raw, buf + i * 16 + 8, 4);
			return true;
		}
	}
	return false;
}

// every entry of a state's own stat list on the local player.
// Returns the number of entries written (0 when the state is not attached), -1 when unreadable.
auto NativeStateStatList(std::int32_t state, std::int32_t* ids, std::int32_t* values, int max) noexcept -> int {
	if (StateList == nullptr || ids == nullptr || values == nullptr || max <= 0) return -1;
	void* unit = TargetUnit(false);
	if (unit == nullptr) return -1;
	void* list = StateListOf(unit, state);
	if (list == nullptr) return 0;
	std::uint8_t head[0x40] {};
	if (!ReadBytes(list, head, sizeof(head))) return -1;
	void* stats = nullptr;
	std::uint16_t count = 0;
	std::memcpy(&stats, head + 0x30, 8);
	std::memcpy(&count, head + 0x38, 2);
	if (stats == nullptr || count == 0) return 0;
	if (count >= 64) return -1;
	std::uint8_t buf[64 * 16] {};
	if (!ReadBytes(stats, buf, count * 16u)) return -1;
	int n = 0;
	for (int i = 0; i < count && n < max; ++i) {
		std::uint32_t id = 0;
		std::memcpy(&id, buf + i * 16 + 4, 4);
		ids[n] = static_cast<std::int32_t>(id & 0xFFFF);   // low word = stat id (high word = layer)
		std::memcpy(&values[n], buf + i * 16 + 8, 4);
		++n;
	}
	return n;
}

// An item's own stat (sockets and runeword included) through its unit id (SDK ItemInfo.runtimeId, unit type 4).
auto NativeItemStat(std::uint32_t runtimeId, std::int32_t statId, std::int32_t& value) noexcept -> bool {
	if (UnitById == nullptr || StatSvc == nullptr) return false;
	void* item = nullptr;
	__try {
		item = UnitById(runtimeId, 4);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
	return item != nullptr && Stat(item, statId, 0, value);
}

// The units themselves, for the stat book, Orb Values, Item Quantity, Stash Navigation and Mini Views (one
// copy of this byte-checked route for the whole bundle). nullptr = no unit / functions do not match this build.
auto NativePlayerUnit() noexcept -> void* {
	return playerReady && StatSvc != nullptr ? PlayerUnit() : nullptr;
}
auto NativeMercUnit(void* player) noexcept -> void* {
	if (!mercReady || player == nullptr) return nullptr;
	bool hasMerc = false;
	return MercUnit(player, hasMerc);
}
auto NativeItemUnit(std::uint32_t runtimeId) noexcept -> void* {
	if (UnitById == nullptr) return nullptr;
	__try {
		return UnitById(runtimeId, 4);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return nullptr;
	}
}

// One state attached to the player (or the merc): the skill that put it there (state list +0x28, see NativeLogStates)
// and its own stat entries (full id = stat | layer << 16, raw value). Returns the entry count, 0 = not attached, -1 = unreadable.
auto NativeStateEntries(std::int32_t state, bool merc, std::int32_t& skill, std::uint32_t* ids, std::int32_t* values, int max) noexcept -> int {
	skill = -1;
	if (StateList == nullptr || ids == nullptr || values == nullptr || max <= 0) return -1;
	void* unit = TargetUnit(merc);
	if (unit == nullptr) return -1;
	void* list = StateListOf(unit, state);
	if (list == nullptr) return 0;
	std::uint8_t head[0x40] {};
	if (!ReadBytes(list, head, sizeof(head))) return -1;
	std::memcpy(&skill, head + 0x28, 4);
	void* stats = nullptr;
	std::uint16_t count = 0;
	std::memcpy(&stats, head + 0x30, 8);
	std::memcpy(&count, head + 0x38, 2);
	if (stats == nullptr || count == 0) return 0;
	if (count >= 64) return -1;
	std::uint8_t buf[64 * 16] {};
	if (!ReadBytes(stats, buf, count * 16u)) return -1;
	int n = 0;
	for (int i = 0; i < count && n < max; ++i) {
		std::memcpy(&ids[n], buf + i * 16 + 4, 4);
		std::memcpy(&values[n], buf + i * 16 + 8, 4);
		++n;
	}
	return n;
}

// an item's ItemData block (unit + 0x10) - the mini views read the inventory picture variant from it.
auto NativeItemData(std::uint32_t runtimeId, std::uint8_t* out, int size) noexcept -> bool {
	if (UnitById == nullptr || out == nullptr || size <= 0) return false;
	void* item = nullptr;
	__try {
		item = UnitById(runtimeId, 4);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
	if (item == nullptr) return false;
	std::uint32_t head[1] {};
	if (!ReadBytes(item, head, sizeof(head)) || head[0] != 4) return false;
	void* data = nullptr;
	if (!ReadBytes(static_cast<std::uint8_t*>(item) + 0x10, &data, sizeof(data)) || data == nullptr) return false;
	return ReadBytes(data, out, static_cast<std::size_t>(size));
}

// layered reads (e.g. +skills to one skill or tab) and the player's skill levels for the group 4
// tooltips. SkillById 0x33DCD0 and the SkillLevel loader thunk 0x33D1E0 are the same byte-checked functions the Monster
// Display module uses for monster auras.
constexpr std::uintptr_t SkillByIdRva  = 0x33DCD0;
constexpr std::uintptr_t SkillLevelRva = 0x33D1E0;
constexpr std::array<std::uint8_t, 15> SkillByIdExpected {
	0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41, 0x8B, 0xD8, 0x8B, 0xFA };
constexpr std::array<std::uint8_t, 2> SkillLevelExpected { 0xFF, 0x25 };
using SkillByIdFn  = void*(__fastcall*)(void* unit, std::int32_t skillId, std::uint32_t owner) noexcept;
using SkillLevelFn = std::int32_t(__fastcall*)(void* unit, void* skill, std::uint64_t bonus, std::uint64_t unused) noexcept;
SkillByIdFn  SkillById {};
SkillLevelFn SkillLevelOf {};

auto NativeSkillInit(const D2RL::PluginContext* context) noexcept -> void {
	if (!playerReady) return;
	if (context->CheckExpectedBytes(SkillByIdRva, SkillByIdExpected.data(), static_cast<std::uint32_t>(SkillByIdExpected.size()))
		&& context->CheckExpectedBytes(SkillLevelRva, SkillLevelExpected.data(), static_cast<std::uint32_t>(SkillLevelExpected.size()))) {
		SkillById    = reinterpret_cast<SkillByIdFn>(context->exeBase + SkillByIdRva);
		SkillLevelOf = reinterpret_cast<SkillLevelFn>(context->exeBase + SkillLevelRva);
	} else {
		context->LogInfo("Native stats: skill functions do not match this game build - spell levels are off.");
	}
}

auto ReadPlayerStatLayer(std::int32_t stat, std::int32_t layer, std::int32_t& value) noexcept -> bool {
	if (!playerReady) return false;
	void* player = PlayerUnit();
	return player != nullptr && Stat(player, stat, layer, value);
}

auto NativeItemStatLayer(std::uint32_t runtimeId, std::int32_t statId, std::int32_t layer, std::int32_t& value) noexcept -> bool {
	if (UnitById == nullptr || StatSvc == nullptr) return false;
	void* item = nullptr;
	__try {
		item = UnitById(runtimeId, 4);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
	return item != nullptr && Stat(item, statId, layer, value);
}

// The local player's level of a skill: total (hard points + all bonuses) and base (hard points only). False when the
// player does not have the skill or the functions are off.
auto NativePlayerSkillLevel(std::int32_t skillId, std::int32_t& total, std::int32_t& base) noexcept -> bool {
	total = base = 0;
	if (SkillById == nullptr || SkillLevelOf == nullptr) return false;
	void* player = PlayerUnit();
	if (player == nullptr) return false;
	__try {
		void* skill = SkillById(player, skillId, 0xFFFFFFFFU);
		if (skill == nullptr) return false;
		total = SkillLevelOf(player, skill, 1, 0);
		base  = SkillLevelOf(player, skill, 0, 0);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

// A given unit's total level of a skill (the Status HUD asks for the server's copy of the player, on the game thread).
auto NativeUnitSkillLevel(void* unit, std::int32_t skillId) noexcept -> std::int32_t {
	if (unit == nullptr || SkillById == nullptr || SkillLevelOf == nullptr) return 0;
	__try {
		void* skill = SkillById(unit, skillId, 0xFFFFFFFFU);
		return skill != nullptr ? SkillLevelOf(unit, skill, 1, 0) : 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

// The same for the mercenary the window shows: base = his own level.
auto NativeMercSkillLevel(std::int32_t skillId, std::int32_t& total, std::int32_t& base) noexcept -> bool {
	total = base = 0;
	void* merc = SkillById != nullptr && SkillLevelOf != nullptr ? TargetUnit(true) : nullptr;
	if (merc == nullptr) return false;
	__try {
		void* skill = SkillById(merc, skillId, 0xFFFFFFFFU);
		if (skill == nullptr) return false;
		total = SkillLevelOf(merc, skill, 1, 0);
		base  = SkillLevelOf(merc, skill, 0, 0);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

// The mercenary's items, for NativeUnitStatLayer (only valid during this call on the UI thread); -1 = unreadable.
auto NativeMercItems(void** items, std::uint32_t* codes, int max) noexcept -> int {
	void* merc = UnitInventory != nullptr ? TargetUnit(true) : nullptr;
	if (merc == nullptr) return -1;
	__try {
		int count = 0;
		void* inventory = UnitInventory(merc);
		if (inventory == nullptr) return 0;
		for (void* item = FirstItem(inventory); item != nullptr && count < max; item = NextItem(item)) {
			items[count]   = item;
			codes[count++] = ItemCode(item);
		}
		return count;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return -1;
	}
}

auto NativeUnitStatLayer(void* unit, std::int32_t statId, std::int32_t layer, std::int32_t& value) noexcept -> bool {
	return unit != nullptr && StatSvc != nullptr && Stat(unit, statId, layer, value);
}

// 0 Normal, 1 Nightmare, 2 Hell; -1 when it cannot be read.
auto NativeDifficulty() noexcept -> int {
	if (GameFromUnit == nullptr) return -1;
	void* player = PlayerUnit();
	return player == nullptr ? -1 : DifficultyOf(player);
}

// Difficulty byte of the game a SERVER unit belongs to (e.g. the native item given to an editNativeItem callback on
// the game thread); -1 when unreadable.
auto NativeDifficultyOfUnit(void* unit) noexcept -> int {
	if (GameFromUnit == nullptr || unit == nullptr) return -1;
	return DifficultyOf(unit);
}
