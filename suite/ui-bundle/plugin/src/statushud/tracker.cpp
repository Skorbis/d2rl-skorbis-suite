// Status HUD - tracker: finds the local player's buffs, auras, debuffs and stacking buffs every game frame and publishes
// them on the display bus (display_bus.hpp). From Buff HUD 1.1.0 (MindH1ve, MIT, licenses/LICENSE-BuffHUD.txt).
//
// No engine hook. Buff HUD 1.1.0 hooked STATLIST_PostStatList to learn the server player; here a game-thread pump
// (ThreadService::runOnGameThread, re-queued every update) asks for it with two byte-checked CALLS: the current server
// game (0x405790) and the server unit by id (0x48FE80; id = the SDK's LocalPlayerReady playerId). The timers exist only
// on the server copy of the player, so this works when this PC hosts the game (always offline). The state lists are read
// with GetStatListFromUnitAndState (0x2F5940, byte check on its call site 0x433FFC). Game build 3.4.95032.
//
// State list header (probed in game): +0x00 unit it is on, +0x08 owner unit type (0 player, 1 monster), +0x0C owner unit id,
// +0x1C flags (0x20 curse), +0x20 state, +0x24 expire frame (float), +0x28 skill, +0x2C skill level, +0x30 stat array,
// +0x38 stat count (16-byte entries: +4 id | layer << 16, +8 value). Game frame = game +0x170.

#include "status_hud.h"
#include "display_bus.hpp"
#include "services.hpp"
#include "timer_metadata.hpp"
#include "../game_call.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace BuffPanel::Systems::BuffTracker {
namespace {

using Internal::TimerMetadata;

// ---- byte-checked game calls (3.4.95032) ----------------------------------------------------------------------------
constexpr std::uintptr_t ServerGameRva = 0x405790;   // () -> the current server game
constexpr std::uint8_t ServerGameBytes[] {
	0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x15, 0x85, 0x68, 0x69, 0x02, 0x33, 0xC9, 0x48, 0x8D, 0x42,
	0x01, 0x48, 0x83, 0xF8, 0x01, 0x48, 0x0F, 0x47, 0xCA, 0xE8, 0x42, 0x0B, 0x00, 0x00 };
constexpr std::uintptr_t ServerUnitRva = 0x48FE80;   // (game, unit type, unit id) -> server unit
constexpr std::uint8_t ServerUnitBytes[] {
	0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41,
	0x8B, 0xD8, 0x8B, 0xF2, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xC9, 0x75, 0x13, 0x88, 0x4C, 0x24, 0x38,
	0x48, 0x8D, 0x4C, 0x24, 0x38, 0xE8, 0x46, 0xD1, 0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01, 0xCC, 0x83,
	0xFE, 0x05, 0x75, 0x09 };
constexpr std::uintptr_t StateListCallRva = 0x433FFC;   // E8 rel32 -> 0x2F5940
constexpr std::uint8_t StateListCallBytes[] { 0xE8, 0x3F, 0x19, 0xEC, 0xFF };
constexpr std::uintptr_t StateListRva = 0x2F5940;       // (unit, state) -> its stat list or null

using ServerGameFn = void*(__fastcall*)() noexcept;
using ServerUnitFn = void*(__fastcall*)(void* game, std::int32_t type, std::uint32_t id) noexcept;
using StateListFn  = void*(__fastcall*)(void* unit, std::int32_t state) noexcept;

ServerGameFn ServerGame {};
ServerUnitFn ServerUnit {};
StateListFn  StateList {};

constexpr std::size_t GameFrameOffset   = 0x170;
constexpr std::size_t FlagsOffset       = 0x1C;
constexpr std::size_t StateOffset       = 0x20;
constexpr std::size_t ExpireOffset      = 0x24;
constexpr std::size_t SkillOffset       = 0x28;
constexpr std::size_t LevelOffset       = 0x2C;
constexpr std::size_t HeaderBytes       = 0x30;
constexpr std::uint32_t CurseFlag       = 0x20;
constexpr std::uint32_t SharedStashProxyState = 186;   // states.txt sharedstash: the loader's stash proxy unit

const D2RL::PluginContext* Context {};
const D2RL::ThreadService* Threads {};
const D2RL::LifecycleService* Lifecycle {};
const D2RL::StatService* Stats {};
const D2RL::UnitService* Units {};
const D2RL::CombatService* Combat {};
std::array<D2RL::Lifecycle::ListenerHandle, 3> GameplayListeners {};

std::atomic<std::uint64_t> Session {};
std::atomic<std::uint32_t> PlayerId { 0xFFFFFFFFu };
std::atomic<bool> PumpQueued {};
std::atomic<std::uint64_t> PumpRuns {};
std::atomic<std::uint64_t> PumpMisses {};   // no server game / player this update
std::atomic<bool> MissLogged {};

// ---- SEH wrappers (no C++ objects inside) ---------------------------------------------------------------------------
auto CallServerPlayer(std::uint32_t id, void*& game) noexcept -> void* {
	__try {
		game = ServerGame();
		if (game == nullptr) return nullptr;
		return ServerUnit(game, 0, id);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		game = nullptr;
		return nullptr;
	}
}

auto ListOf(void* unit, std::uint32_t state) noexcept -> void* {
	__try {
		return StateList(unit, static_cast<std::int32_t>(state));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return nullptr;
	}
}

auto Copy(const void* from, std::size_t offset, void* to, std::size_t size) noexcept -> bool {
	if (from == nullptr) return false;
	__try {
		std::memcpy(to, static_cast<const std::uint8_t*>(from) + offset, size);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

template <typename T>
auto ReadField(const void* base, std::size_t offset, T& value) noexcept -> bool {
	return Copy(base, offset, &value, sizeof(T));
}

auto UnitStat(void* unit, std::int32_t stat, std::int32_t& out) noexcept -> bool {
	out = 0;
	if (Stats == nullptr) return false;
	__try {
		return Stats->readUnitStat(Context, static_cast<D2RL::Native::Unit*>(unit), static_cast<std::uint32_t>(stat), 0, D2RL::Stats::ValueKind::Effective, &out)
			== D2RL::Stats::Result::Success;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

auto ReadMetadata(void* list, TimerMetadata& m) noexcept -> bool {
	std::uint8_t head[HeaderBytes] {};
	if (!Copy(list, 0, head, sizeof(head))) return false;
	std::memcpy(&m.flags, head + FlagsOffset, 4);
	std::memcpy(&m.state, head + StateOffset, 4);
	std::memcpy(&m.expireFrameFloat, head + ExpireOffset, 4);
	std::memcpy(&m.skill, head + SkillOffset, 4);
	return true;
}

// The level the state was cast at (item procs carry the item's level). 0 = unknown.
auto ReadCastLevel(void* list) noexcept -> std::int32_t {
	std::uint32_t level {};
	if (!ReadField(list, LevelOffset, level) || level == 0 || level > 99) return 0;
	return static_cast<std::int32_t>(level);
}

// ---- the level a buff was cast at ----------------------------------------------------------------------------------------
// Many lists carry no level (Shout, Battle Orders, Battle Command ...). Then it is the caster's own level at the moment the buff is
// first seen or cast again; it stays as it is when his skill level changes later (Skill Shrine, Battle Command, other gear).
// Battle Command raises itself: its level counts from the update before it was there.
constexpr std::uint32_t BattleCommandSkill = 155;
std::int32_t BattleCommandBefore {};

struct CastInfo { std::int32_t level; bool proc; };
auto CastInfoOf(void* player, std::uint32_t skill, std::int32_t listLevel) noexcept -> CastInfo {
	if (skill == 0) return { 0, false };
	const std::int32_t own = skill == BattleCommandSkill ? BattleCommandBefore : NativeUnitSkillLevel(player, static_cast<std::int32_t>(skill));
	if (listLevel > 0) return { listLevel, own != listLevel };
	return { own > 0 && own <= 99 ? own : 0, false };
}

// ---- who made a state: you, a mercenary, a summon, another player ---------------------------------------------------------
// Every mercenary has an act in hireling.txt (the SDK looks it up), an extra one of the Merc Bundle too.
auto IsMercenary(std::uint32_t unitId) noexcept -> bool {
	if (Units == nullptr) return false;
	const auto identity = D2RL::Units::Identity(D2RL::Lifecycle::UnitType::Monster, unitId);
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	D2RL::Units::MonsterInfo info {};
	info.structSize = D2RL::Units::MonsterInfoSize;
	return Units->handleFromIdentity(Context, &identity, &unit) == D2RL::Units::Result::Success
		&& Units->getMonsterInfo(Context, unit, &info) == D2RL::Units::Result::Success
		&& info.structSize >= D2RL::Units::MonsterInfoHirelingActFieldEnd && info.hirelingAct != 0;
}

auto UnitOf(void* game, std::int32_t type, std::uint32_t id) noexcept -> void* {
	__try {
		return game != nullptr ? ServerUnit(game, type, id) : nullptr;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return nullptr;
	}
}

// The list keeps the unit that made it FIRST: when somebody else casts the same buff while it runs, the game only puts in the new numbers.
// So the last casts are noted here (SDK event, game thread) and one of the last moments goes before the list's owner.
struct LastCast { std::uint32_t skill, type, id; std::int32_t level; std::uint32_t frame; };
std::array<LastCast, 16> LastCasts {};
std::size_t LastCastNext {};
std::uint32_t FrameNow {};                       // of the last update
constexpr std::uint32_t CastWindowFrames = 12;   // from the cast to the update that sees the buff

auto FindCast(std::uint32_t skill, std::uint32_t now) noexcept -> const LastCast* {
	const LastCast* best = nullptr;
	for (std::size_t i = 0; i < LastCasts.size(); ++i) {   // newest first
		const auto& cast = LastCasts[(LastCastNext + LastCasts.size() - 1 - i) % LastCasts.size()];
		if (cast.skill == skill && skill != 0 && now - cast.frame <= CastWindowFrames) { best = &cast; break; }
	}
	return best;
}

// Level, proc and source of a timer buff. Only a unit that is not you changes anything: then it is that one's level.
void SetCast(Core::BuffDisplayEntry& entry, void* game, void* player, void* list, std::uint32_t skill, std::uint32_t now) noexcept {
	std::int32_t listLevel = ReadCastLevel(list);
	std::uint32_t type = 0xFFFFFFFFu, id {}, playerId {};
	const bool known = ReadField(list, 0x08, type) && ReadField(list, 0x0C, id) && ReadField(player, 0x08, playerId);
	if (const LastCast* cast = FindCast(skill, now); cast != nullptr) {
		type = cast->type;
		id = cast->id;
		if (listLevel == 0 && !(type == 0 && id == playerId) && cast->level > 0) listLevel = cast->level;
	}
	if (!known || type > 1 || (type == 0 && id == playerId)) {
		const auto cast = CastInfoOf(player, skill, listLevel);
		entry.skillLevel = cast.level;
		entry.itemProc = cast.proc ? 1 : 0;
		entry.sourceKind = 0;
		entry.ownerId = playerId;
		entry.ownerMerc = 0;
		return;
	}
	const std::int32_t level = listLevel > 0 || skill == 0 ? listLevel
		: NativeUnitSkillLevel(UnitOf(game, static_cast<std::int32_t>(type), id), static_cast<std::int32_t>(skill));
	entry.skillLevel = level > 0 && level <= 99 ? level : 0;
	entry.itemProc = 0;
	entry.sourceKind = type == 1 ? 2 : 3;
	entry.ownerId = id;
	entry.ownerMerc = type == 1 && IsMercenary(id) ? 1 : 0;
}

auto IsFrameInFuture(std::uint32_t future, std::uint32_t now) noexcept -> bool {
	return static_cast<std::int32_t>(future - now) > 0;
}

auto ExpiryOf(float expireFloat, std::uint32_t now) noexcept -> std::uint32_t {
	if (!std::isfinite(expireFloat)) return 0;
	const double rounded = std::floor(static_cast<double>(expireFloat) + 0.5);
	if (rounded <= 0.0 || rounded >= 4294967296.0) return 0;
	const auto deadline = static_cast<std::uint32_t>(rounded);
	const auto left = deadline - now;
	return static_cast<std::int32_t>(left) > 0 && left <= Internal::MaximumTimerFrames ? deadline : 0;
}

// A stat's value inside one state list.
auto ListStatValue(void* list, std::uint16_t stat, std::int32_t& value) noexcept -> bool {
	void* stats {};
	std::uint16_t count {};
	if (!ReadField(list, 0x30, stats) || !ReadField(list, 0x38, count) || stats == nullptr || count == 0 || count > 64) return false;
	for (std::uint16_t i = 0; i < count; ++i) {
		std::uint32_t id {};
		std::int32_t v {};
		if (!ReadField(stats, i * 16u + 4u, id) || !ReadField(stats, i * 16u + 8u, v)) return false;
		if ((id & 0xFFFFu) == stat) {
			value = v;
			return true;
		}
	}
	return false;
}

// All numbers of one state list as one: the same again = nothing was written into it. 0 = not readable or none.
auto ListNumbers(void* list) noexcept -> std::uint64_t {
	void* stats {};
	std::uint16_t count {};
	if (!ReadField(list, 0x30, stats) || !ReadField(list, 0x38, count) || stats == nullptr || count == 0 || count > 64) return 0;
	std::uint64_t hash = 14695981039346656037ULL;
	for (std::uint16_t i = 0; i < count; ++i) {
		std::uint64_t entry {};   // id | layer << 16, value
		if (!ReadField(stats, i * 16u + 4u, entry)) return 0;
		hash = (hash ^ entry) * 1099511628211ULL;
	}
	return hash;
}

// Numeric key per (state, skill); a tag keeps the scans' keys apart.
auto BuffKey(std::uint32_t state, std::uint32_t skill) noexcept -> std::uint64_t {
	std::uint64_t hash = 14695981039346656037ULL;
	constexpr char tag[] = "buff-panel:auto-statlist-buff";
	for (const unsigned char ch : tag) {
		if (ch == 0) break;
		hash ^= ch;
		hash *= 1099511628211ULL;
	}
	for (unsigned shift = 0; shift < 32; shift += 8) { hash ^= static_cast<std::uint8_t>(state >> shift); hash *= 1099511628211ULL; }
	for (unsigned shift = 0; shift < 32; shift += 8) { hash ^= static_cast<std::uint8_t>(skill >> shift); hash *= 1099511628211ULL; }
	return hash == 0 ? 1 : hash;
}

// ---- whitelist (buff_rows.inc) -------------------------------------------------------------------------------------
struct BuffRow { char name[48]; std::uint32_t stateId; char displayType[16]; std::uint32_t valueStat; std::uint32_t maxStat;
	std::uint32_t skillId; std::uint8_t valueShift; std::uint8_t enabled; };
constexpr BuffRow BuffRows[] = {
#include "buff_rows.inc"
};

// shrines and potions have no skill, Delirium's has only the picture of a normal attack: own icon (st_<look>_NN,
// tools/gen_shrine_icons.py). -1 = a skill's buff
constexpr auto StateIconFrame(std::uint32_t state) noexcept -> int {
	switch (state) {
	case 128: return 0;    // Armor Shrine
	case 129: return 2;    // Combat
	case 130: return 4;    // Resist Lightning
	case 131: return 6;    // Resist Fire
	case 132: return 8;    // Resist Cold
	case 133: return 10;   // Resist Poison
	case 134: return 12;   // Skill
	case 135: return 14;   // Mana Recharge
	case 136: return 16;   // Stamina
	case 137: return 18;   // Experience
	case 178: return 20;   // Antidote Potion
	case 179: return 22;   // Thawing Potion
	case 180: return 24;   // Stamina Potion
	case 177: return 26;   // Delirium
	default: return -1;
	}
}

struct BuffDefinition {
	std::uint32_t stateId {};
	Core::BuffDisplayMode displayMode { Core::BuffDisplayMode::Timer };
	std::int32_t valueStatId {};
	std::int32_t maxStatId {};
	std::int32_t sourceSkillId {};
	std::uint8_t valueShift {};
};
std::vector<BuffDefinition> Definitions;

auto BuildWhitelist() noexcept -> bool {
	Definitions.clear();
	for (const auto& row : BuffRows) {
		if (row.enabled == 0) continue;
		BuffDefinition d {};
		d.stateId = row.stateId;
		const std::string_view type { row.displayType };
		if (type == "timer") {
			d.displayMode = Core::BuffDisplayMode::Timer;
			d.sourceSkillId = static_cast<std::int32_t>(row.skillId);
		} else if (type == "resource") {
			if (row.valueStat == 0 || row.maxStat == 0 || row.skillId == 0 || row.valueShift > 30) return false;
			d.displayMode = Core::BuffDisplayMode::Resource;
			d.valueStatId = static_cast<std::int32_t>(row.valueStat);
			d.maxStatId = static_cast<std::int32_t>(row.maxStat);
			d.sourceSkillId = static_cast<std::int32_t>(row.skillId);
			d.valueShift = row.valueShift;
		} else {
			return false;
		}
		Definitions.push_back(d);
	}
	std::sort(Definitions.begin(), Definitions.end(), [](const BuffDefinition& a, const BuffDefinition& b) { return a.stateId < b.stateId; });
	return !Definitions.empty();
}

// ---- timer buffs (whitelist): discovered every frame, renewed to a later expiry (an earlier one only right after a cast),
// removed when the list is gone ----
struct TimerRecord { std::uint64_t key {}; std::uint32_t stateId {}; std::uint32_t skillId {}; std::uint32_t expireFrame {}; std::uint64_t numbers {}; };
std::array<TimerRecord, Core::MaximumPublishedBuffs> TimerRecords {};

void RefreshTimers(void* game, void* player, std::uint32_t now) noexcept {
	for (auto& rec : TimerRecords) {
		if (rec.key == 0) continue;
		if (!IsFrameInFuture(rec.expireFrame, now)) { rec = {}; continue; }   // natural end: the renderer drops it
		void* list = ListOf(player, rec.stateId);
		if (list == nullptr) {
			(void)Core::BuffDisplays().Remove(rec.key);
			rec = {};
			continue;
		}
		TimerMetadata m {};
		std::uint32_t skill {}, expiry {};
		if (!ReadMetadata(list, m) || !Internal::ResolveTimer(m, rec.stateId, rec.skillId, now, skill, expiry, StateIconFrame(rec.stateId) >= 0) || skill != rec.skillId) continue;
		const auto moved = static_cast<std::int32_t>(expiry - rec.expireFrame);
		if (moved < 3 && (moved > -3 || FindCast(skill, now) == nullptr)) continue;   // a later expiry = recast, an earlier one only with a cast seen
		const auto numbers = ListNumbers(list);
		const auto snapshot = Core::BuffDisplays().Snapshot();
		for (std::size_t j = 0; j < snapshot.count; ++j) {
			const auto& e = snapshot.entries[j];
			if (e.key != rec.key || e.displayMode != Core::BuffDisplayMode::Timer) continue;
			auto updated = e;
			updated.expireGameFrame = expiry;
			SetCast(updated, game, player, list, skill, now);
			// only the end was moved (Buff Refresh of the QoL Bundle): the same buff of the same level, no item has cast it now
			if (updated.itemProc != 0 && e.itemProc == 0 && updated.skillLevel == e.skillLevel) updated.itemProc = 0;
			// a shout has no level in its list: a weaker cast that left all numbers alone did not take its place, the stronger one goes on
			if (moved > 0 && ReadCastLevel(list) == 0 && updated.skillLevel < e.skillLevel && numbers != 0 && numbers == rec.numbers) {
				updated = e;
				updated.expireGameFrame = expiry;
			}
			(void)Core::BuffDisplays().Upsert(updated);
			break;
		}
		rec.expireFrame = expiry;
		rec.numbers     = numbers;
	}
}

void DiscoverTimers(void* game, void* player, std::uint32_t now) noexcept {
	auto snapshot = Core::BuffDisplays().Snapshot();
	for (const auto& d : Definitions) {
		if (d.displayMode != Core::BuffDisplayMode::Timer) continue;
		void* list = ListOf(player, d.stateId);
		if (list == nullptr) continue;
		TimerMetadata m {};
		std::uint32_t skill {}, expiry {};
		if (!ReadMetadata(list, m)
			|| !Internal::ResolveTimer(m, d.stateId, d.sourceSkillId > 0 ? static_cast<std::uint32_t>(d.sourceSkillId) : 0u, now, skill, expiry, StateIconFrame(d.stateId) >= 0)) {
			continue;
		}
		const auto key = BuffKey(d.stateId, skill);
		bool published = false;
		for (std::size_t i = 0; i < snapshot.count; ++i) {
			if (snapshot.entries[i].key == key && snapshot.entries[i].displayMode == Core::BuffDisplayMode::Timer) { published = true; break; }
		}
		if (published) continue;
		Core::BuffDisplayEntry entry {};
		entry.key = key;
		entry.stateId = d.stateId;
		SetCast(entry, game, player, list, skill, now);
		if (const int frame = StateIconFrame(d.stateId); frame >= 0) {
			entry.iconAtlas = Core::BuffIconAtlas::State;
			entry.iconFrame = static_cast<std::uint16_t>(frame);
		} else {
			entry.sourceSkillId = static_cast<std::int32_t>(skill);
		}
		entry.displayMode = Core::BuffDisplayMode::Timer;
		entry.expireGameFrame = expiry;
		entry.priority = 100;
		if (!Core::BuffDisplays().Upsert(entry)) continue;
		for (auto& rec : TimerRecords) {
			if (rec.key == 0 || rec.key == key) { rec = { key, d.stateId, skill, expiry, ListNumbers(list) }; break; }
		}
		snapshot = Core::BuffDisplays().Snapshot();
	}
}

// ---- absorb pools (Bone Armor, Cyclone Armor ...): current / maximum from the player's stats while the state is on ----
void RefreshResources(void* player) noexcept {
	const auto snapshot = Core::BuffDisplays().Snapshot();
	for (const auto& d : Definitions) {
		if (d.displayMode != Core::BuffDisplayMode::Resource) continue;
		const auto key = BuffKey(d.stateId, static_cast<std::uint32_t>(d.sourceSkillId));
		const Core::BuffDisplayEntry* existing = nullptr;
		for (std::size_t i = 0; i < snapshot.count; ++i) {
			if (snapshot.entries[i].key == key) { existing = &snapshot.entries[i]; break; }
		}
		std::int32_t rawCurrent {}, rawMaximum {};
		if (ListOf(player, d.stateId) == nullptr || !UnitStat(player, d.valueStatId, rawCurrent) || !UnitStat(player, d.maxStatId, rawMaximum)
			|| rawCurrent <= 0 || rawMaximum <= 0) {
			if (existing != nullptr) (void)Core::BuffDisplays().Remove(key);
			continue;
		}
		const std::int32_t current = rawCurrent >> d.valueShift;
		const std::int32_t maximum = rawMaximum >> d.valueShift;
		if (existing != nullptr && existing->currentValue == current && existing->maximumValue == maximum) continue;
		Core::BuffDisplayEntry entry {};
		entry.key = key;
		entry.stateId = d.stateId;
		entry.sourceSkillId = d.sourceSkillId;
		// a pool only shrinks: more points or another maximum = cast again
		const bool recast = existing == nullptr || current > existing->currentValue || maximum != existing->maximumValue;
		entry.skillLevel = recast ? CastInfoOf(player, static_cast<std::uint32_t>(d.sourceSkillId), 0).level : existing->skillLevel;
		entry.displayMode = Core::BuffDisplayMode::Resource;
		entry.valueStatId = d.valueStatId;
		entry.maxStatId = d.maxStatId;
		entry.currentValue = current;
		entry.maximumValue = maximum;
		entry.priority = 100;
		(void)Core::BuffDisplays().Upsert(entry);
	}
}

// ---- auras, Druid forms and debuffs: fixed state list, read every frame -----------------------------------------------
struct ExtraState {
	std::uint32_t state;
	std::int32_t skill;   // icon / name skill when the list carries none
	std::uint8_t kind;    // 1 aura, 2 debuff, 3 aura when the player made it else debuff (Conviction), 4 buff (form)
	bool timer;           // show the list's own countdown
};
constexpr ExtraState ExtraStates[] = {
	// Paladin auras (also from items, the Act 2 mercenary and party members)
	{ 33, 98, 1, false },  { 34, 99, 1, false },  { 3, 100, 1, false },  { 35, 102, 1, false }, { 36, 103, 1, false },
	{ 37, 104, 1, false }, { 4, 105, 1, false },  { 40, 108, 1, false }, { 45, 109, 1, false }, { 5, 110, 1, false },
	{ 42, 113, 1, false }, { 43, 114, 1, false }, { 41, 115, 1, false }, { 46, 118, 1, false }, { 47, 119, 1, false },
	{ 48, 120, 1, false }, { 49, 122, 1, false }, { 50, 124, 1, false }, { 8, 125, 1, false },
	{ 28, 123, 3, false },  // Conviction: own aura, or an enemy's (debuff)
	// Druid spirits' auras (Spirit of Barbs, Heart of Wolverine, Oak Sage)
	{ 147, 246, 1, false }, { 148, 236, 1, false }, { 149, 226, 1, false },
	// Druid forms: on 3.4 the form list carries no skill id -> skill from here, countdown from the list
	{ 139, 223, 4, true }, { 140, 228, 4, true },
	{ 177, 350, 4, true },   // Delirium (the runeword's bone fetish): the same, and its level is only in the stats
	// debuffs: enemy Holy Freeze, curses (states.txt curse = 1; shrines are buffs)
	{ 44, 114, 2, false },
	{ 9, 66, 2, true },   { 19, 72, 2, true },  { 23, 71, 2, true },  { 27, 137, 2, true }, { 55, 76, 2, true },
	{ 56, 77, 2, true },  { 57, 86, 2, true },  { 58, 82, 2, true },  { 59, 81, 2, true },  { 60, 87, 2, true },
	{ 61, 91, 2, true },  { 89, 146, 2, true }, { 113, 309, 2, true }, { 114, 310, 2, true }, { 141, 295, 2, true },
	{ 156, 264, 2, true },
};
constexpr std::size_t ExtraCount = std::size(ExtraStates);
constexpr std::int32_t DeliriumSkill = 350;     // "Delerium Change", only as an item proc
constexpr std::uint16_t SkillLevelStat = 351;   // the level the game notes in the state's own stats
constexpr std::uint32_t GraceFrames = 8;   // an aura list can be re-made between pulses - don't blink

// monster / item skill rows -> the player skill with the same icon, name and tooltip
auto DisplaySkill(std::int32_t skill) noexcept -> std::int32_t {
	switch (skill) {
	case 296: return 246;   // Barbs Aura -> Spirit of Barbs
	case 297: return 236;   // Wolverine Aura -> Heart of Wolverine
	case 298: return 226;   // Oak Sage Aura -> Oak Sage
	case 365: return 114;   // MonHolyFreeze
	case 368: return 102;   // MonHolyFire
	case 369: return 118;   // MonHolyShock
	case 420: return 100;   // Tainted Resist Fire
	case 428: return 103;   // HeraldThorns
	default: return skill;
	}
}

struct ScanRecord { std::uint64_t key {}; std::uint32_t lastSeen {}; Core::BuffDisplayEntry published {}; };
std::array<ScanRecord, ExtraCount> ExtraRecords {};
std::array<std::uint32_t, ExtraCount> ExtraLogged {};   // first sighting per state goes to the log

void ScanAurasAndDebuffs(void* player, std::uint32_t now) noexcept {
	std::uint32_t playerId {};
	const bool havePlayerId = ReadField(player, 0x08, playerId);
	for (std::size_t i = 0; i < ExtraCount; ++i) {
		const auto& def = ExtraStates[i];
		auto& rec = ExtraRecords[i];
		void* list = ListOf(player, def.state);
		std::uint32_t listState {};
		if (list == nullptr || !ReadField(list, StateOffset, listState) || listState != def.state) {
			if (rec.key != 0 && now - rec.lastSeen > GraceFrames) {
				(void)Core::BuffDisplays().Remove(rec.key);
				rec = {};
			}
			continue;
		}
		std::uint32_t ownerType = 0xFFFFFFFFu, ownerId = 0xFFFFFFFFu, flags {}, skill {}, level {};
		float expireFloat {};
		(void)ReadField(list, 0x08, ownerType);
		(void)ReadField(list, 0x0C, ownerId);
		(void)ReadField(list, FlagsOffset, flags);
		(void)ReadField(list, SkillOffset, skill);
		(void)ReadField(list, LevelOffset, level);
		(void)ReadField(list, ExpireOffset, expireFloat);

		const bool ownerIsPlayer = havePlayerId && ownerType == 0 && ownerId == playerId;
		std::uint8_t source = 4;
		if (ownerIsPlayer) source = 0;
		else if (ownerType == 0) source = 3;
		else if (ownerType == 1) source = 2;

		std::uint8_t category = def.kind == 2 ? Core::BuffCategoryDebuff : Core::BuffCategoryAura;
		if (def.kind == 3) category = ownerIsPlayer ? Core::BuffCategoryAura : Core::BuffCategoryDebuff;
		if (def.kind == 4) category = Core::BuffCategoryBuff;

		std::int32_t shownSkill = (skill > 0 && skill <= 4095) ? DisplaySkill(static_cast<std::int32_t>(skill)) : def.skill;
		if (category == Core::BuffCategoryDebuff && def.timer) shownSkill = def.skill;   // curses: one state = one curse skill

		const std::uint32_t expiry = category != Core::BuffCategoryAura && def.timer ? ExpiryOf(expireFloat, now) : 0;

		if (ExtraLogged[i] != def.state + 1u && Context != nullptr) {
			ExtraLogged[i] = def.state + 1u;
			D2RL::LogInfoF(Context, "Status HUD: %s state %u skill %u level %u owner %u/%u (player %u) flags %08X expire %.0f (frame %u).",
				category == Core::BuffCategoryAura ? "aura" : category == Core::BuffCategoryBuff ? "buff" : "debuff", def.state, skill, level,
				ownerType, ownerId, playerId, flags, static_cast<double>(expireFloat), now);
		}

		Core::BuffDisplayEntry entry {};
		entry.key = BuffKey(def.state, 0x5EB0u);
		entry.stateId = def.state;
		entry.sourceSkillId = shownSkill;
		entry.skillLevel = (level > 0 && level <= 99) ? static_cast<std::int32_t>(level) : 0;
		entry.displayMode = Core::BuffDisplayMode::Timer;
		entry.expireGameFrame = expiry;
		entry.priority = category == Core::BuffCategoryAura ? 300 : category == Core::BuffCategoryBuff ? 100 : 0;   // auras first, debuffs last
		entry.category = category;
		entry.sourceKind = source;
		if (const int frame = StateIconFrame(def.state); frame >= 0) {
			entry.iconAtlas = Core::BuffIconAtlas::State;
			entry.iconFrame = static_cast<std::uint16_t>(frame);
		}
		entry.ownerId = ownerId;

		rec.lastSeen = now;
		const auto& p = rec.published;
		if (source == 2) {   // the same owner stays what he is
			entry.ownerMerc = rec.key == entry.key && p.sourceKind == 2 && p.ownerId == ownerId ? p.ownerMerc : IsMercenary(ownerId) ? 1 : 0;
		}
		if (category == Core::BuffCategoryBuff) {   // Druid forms, Delirium
			if (rec.key == entry.key && p.expireGameFrame == entry.expireGameFrame) {
				entry.skillLevel = p.skillLevel;
				entry.itemProc = p.itemProc;
			} else {
				std::int32_t stored {};
				if (entry.skillLevel == 0 && def.skill == DeliriumSkill && ListStatValue(list, SkillLevelStat, stored)) entry.skillLevel = stored;
				const auto cast = CastInfoOf(player, static_cast<std::uint32_t>(shownSkill), entry.skillLevel);
				entry.skillLevel = cast.level;
				entry.itemProc = cast.proc && def.skill == DeliriumSkill ? 1 : 0;
			}
		}
		if (rec.key == entry.key && p.sourceSkillId == entry.sourceSkillId && p.skillLevel == entry.skillLevel
			&& p.expireGameFrame == entry.expireGameFrame && p.category == entry.category && p.sourceKind == entry.sourceKind
			&& p.ownerId == entry.ownerId) {
			continue;
		}
		if (Core::BuffDisplays().Upsert(entry)) {
			rec.key = entry.key;
			rec.published = entry;
		}
	}
}

// ---- stacking buffs: Frenzy, Maul, Feral Rage (stat 169) and the Assassin charge-ups (318-323) ------------------------
struct StackState { std::uint32_t state; std::int32_t skill; std::uint16_t stat; };
constexpr StackState StackStates[] = {
	{ 94, 147, 169 },    // Frenzy
	{ 117, 233, 169 },   // Maul
	{ 120, 232, 169 },   // Feral Rage
	{ 122, 254, 318 },   // Tiger Strike
	{ 123, 265, 319 },   // Cobra Strike
	{ 124, 280, 320 },   // Phoenix Strike
	{ 125, 259, 321 },   // Fists of Fire
	{ 126, 274, 322 },   // Blades of Ice
	{ 127, 269, 323 },   // Claws of Thunder
};
constexpr std::size_t StackCount = std::size(StackStates);
std::array<ScanRecord, StackCount> StackRecords {};

void ScanStackBuffs(void* player, std::uint32_t now) noexcept {
	for (std::size_t i = 0; i < StackCount; ++i) {
		const auto& def = StackStates[i];
		auto& rec = StackRecords[i];
		void* list = ListOf(player, def.state);
		std::uint32_t listState {};
		if (list == nullptr || !ReadField(list, StateOffset, listState) || listState != def.state) {
			if (rec.key != 0 && now - rec.lastSeen > GraceFrames) {
				(void)Core::BuffDisplays().Remove(rec.key);
				rec = {};
			}
			continue;
		}
		std::uint32_t skill {}, level {};
		float expireFloat {};
		(void)ReadField(list, SkillOffset, skill);
		(void)ReadField(list, LevelOffset, level);
		(void)ReadField(list, ExpireOffset, expireFloat);
		std::int32_t value {};
		std::int32_t stacks = ListStatValue(list, def.stat, value) ? std::abs(value) : 0;
		if (stacks > 999) stacks = 999;

		Core::BuffDisplayEntry entry {};
		entry.key = BuffKey(def.state, 0x57ACu);
		entry.stateId = def.state;
		entry.sourceSkillId = (skill > 0 && skill <= 4095) ? static_cast<std::int32_t>(skill) : def.skill;
		entry.skillLevel = (level > 0 && level <= 99) ? static_cast<std::int32_t>(level) : 0;
		entry.displayMode = Core::BuffDisplayMode::Timer;
		entry.expireGameFrame = ExpiryOf(expireFloat, now);
		entry.stacks = static_cast<std::uint16_t>(stacks > 0 ? stacks : 1);
		entry.showStacks = stacks > 0 ? 1 : 0;
		entry.priority = 100;
		entry.category = Core::BuffCategoryBuff;

		rec.lastSeen = now;
		const auto& p = rec.published;
		if (rec.key == entry.key && p.expireGameFrame == entry.expireGameFrame && p.stacks == entry.stacks) {
			entry.skillLevel = p.skillLevel;
			entry.itemProc = p.itemProc;
		} else {
			const auto cast = CastInfoOf(player, static_cast<std::uint32_t>(entry.sourceSkillId), entry.skillLevel);
			entry.skillLevel = cast.level;
			entry.itemProc = cast.proc ? 1 : 0;
		}
		if (rec.key == entry.key && p.sourceSkillId == entry.sourceSkillId && p.skillLevel == entry.skillLevel
			&& p.expireGameFrame == entry.expireGameFrame && p.stacks == entry.stacks && p.showStacks == entry.showStacks) {
			continue;
		}
		if (Core::BuffDisplays().Upsert(entry)) {
			rec.key = entry.key;
			rec.published = entry;
		}
	}
}

void ClearRecords() noexcept {
	TimerRecords = {};
	ExtraRecords = {};
	StackRecords = {};
	LastCasts = {};
	FrameNow = 0;
	BattleCommandBefore = 0;
}

// ---- the game-thread pump --------------------------------------------------------------------------------------------
void QueuePump() noexcept;

void __cdecl Pump(const D2RL::PluginContext* context, void*) noexcept {
	PumpQueued.store(false, std::memory_order_release);
	if (context == nullptr || context != Context) return;
	const auto session = Session.load(std::memory_order_acquire);
	const auto id = PlayerId.load(std::memory_order_acquire);
	if (session == 0) return;
	PumpRuns.fetch_add(1, std::memory_order_relaxed);
	void* game = nullptr;
	void* player = id != 0xFFFFFFFFu ? CallServerPlayer(id, game) : nullptr;
	std::uint32_t now {}, unitType = 0xFFFFFFFFu;
	if (player == nullptr || !ReadField(player, 0, unitType) || unitType != 0 || !ReadField(game, GameFrameOffset, now) || now == 0
		|| ListOf(player, SharedStashProxyState) != nullptr) {
		PumpMisses.fetch_add(1, std::memory_order_relaxed);
		if (id != 0xFFFFFFFFu && !MissLogged.exchange(true) && Context != nullptr) {
			D2RL::LogInfoF(Context, "Status HUD: no server copy of player %u yet (server game %s) - waiting.", id, game != nullptr ? "found" : "missing");
		}
		QueuePump();
		return;
	}
	FrameNow = now;
	Core::BuffDisplays().PublishGameFrame(session, now);
	RefreshResources(player);
	RefreshTimers(game, player, now);
	DiscoverTimers(game, player, now);
	ScanAurasAndDebuffs(player, now);
	ScanStackBuffs(player, now);
	BattleCommandBefore = NativeUnitSkillLevel(player, static_cast<std::int32_t>(BattleCommandSkill));
	QueuePump();
}

void QueuePump() noexcept {
	if (Context == nullptr || Threads == nullptr || Session.load(std::memory_order_acquire) == 0) return;
	bool expected = false;
	if (!PumpQueued.compare_exchange_strong(expected, true, std::memory_order_acq_rel, std::memory_order_relaxed)) return;
	if (Threads->runOnGameThread(Context, &Pump, nullptr) != D2RL::Threads::Result::Success) {
		PumpQueued.store(false, std::memory_order_release);
	}
}

// Who cast one of the timer buffs. Game thread, right after the effect.
void __cdecl OnCastDone(const D2RL::PluginContext* context, const D2RL::Combat::SkillResultEvent* event, void*) noexcept {
	using Outcome = D2RL::Combat::SkillCastOutcome;
	if (event == nullptr || context != Context || Units == nullptr || FrameNow == 0) return;
	if (event->outcome != Outcome::Done && event->outcome != Outcome::Handled) return;
	const std::uint32_t skill = event->cast.skillId;
	if (std::none_of(Definitions.begin(), Definitions.end(), [&](const BuffDefinition& d) {
			return d.displayMode == Core::BuffDisplayMode::Timer && d.sourceSkillId > 0 && static_cast<std::uint32_t>(d.sourceSkillId) == skill; })
		&& std::none_of(TimerRecords.begin(), TimerRecords.end(), [&](const TimerRecord& rec) { return rec.key != 0 && rec.skillId == skill; })) return;   // most rows name no skill, the running buff does
	D2RL::Units::UnitInfo unit {};
	unit.structSize = D2RL::Units::UnitInfoSize;
	if (Units->getUnitInfo(context, event->cast.caster, &unit) != D2RL::Units::Result::Success) return;
	LastCasts[LastCastNext] = { skill, static_cast<std::uint32_t>(unit.identity.type), unit.identity.id, event->cast.level, FrameNow };
	LastCastNext = (LastCastNext + 1) % LastCasts.size();
}

void __cdecl OnGameplayEvent(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	if (event == nullptr) return;
	switch (event->kind) {
	case D2RL::Lifecycle::GameplayEventKind::GameJoined:
		ClearRecords();
		PlayerId.store(0xFFFFFFFFu, std::memory_order_release);
		Session.store(event->sessionGeneration, std::memory_order_release);
		MissLogged.store(false);
		PumpQueued.store(false, std::memory_order_release);   // a session change drops queued game work
		break;
	case D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady:
		PlayerId.store(event->playerId, std::memory_order_release);
		Session.store(event->sessionGeneration, std::memory_order_release);
		QueuePump();
		break;
	case D2RL::Lifecycle::GameplayEventKind::GameLeft:
		Session.store(0, std::memory_order_release);
		PlayerId.store(0xFFFFFFFFu, std::memory_order_release);
		PumpQueued.store(false, std::memory_order_release);
		ClearRecords();
		break;
	default:
		break;
	}
}

}  // namespace

auto TrackerStatus() noexcept -> std::string {
	char line[200] {};
	std::snprintf(line, sizeof(line), "tracker: player %u, pump runs %llu, no server player %llu, whitelist %zu",
		PlayerId.load(), static_cast<unsigned long long>(PumpRuns.load()), static_cast<unsigned long long>(PumpMisses.load()), Definitions.size());
	return line;
}

bool Initialize(const D2RL::PluginContext* context) noexcept {
	Shutdown();
	if (context == nullptr || context->exeBase == 0) return false;
	Context = context;
	const auto& services = Core::Services();
	Threads = services.threads;
	Lifecycle = services.lifecycle;
	if (context->QueryService(&Stats) != D2RL::ServiceQueryResult::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceRequiredSize)) Stats = nullptr;
	Combat = D2RL::HasCombatServiceField(services.combat, D2RL::CombatServiceRegisterSkillResultListenerFieldEnd) ? services.combat : nullptr;
	Units = D2RL::HasUnitServiceField(services.units, D2RL::UnitServiceRequiredSize) ? services.units : nullptr;
	if (Threads == nullptr || Lifecycle == nullptr || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRequiredSize)
		|| !D2RL::HasLifecycleServiceField(Lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		context->LogError("Status HUD: thread or lifecycle service missing - tracker off.");
		Shutdown();
		return false;
	}
	const bool bytesOk = SkCall::May(context, ServerGameRva, ServerGameBytes)
		&& SkCall::May(context, ServerUnitRva, ServerUnitBytes)
		&& context->CheckExpectedBytes(StateListCallRva, StateListCallBytes, sizeof(StateListCallBytes));
	if (!bytesOk) {
		std::string& why = StatusHudOffNote();
		if (!SkCall::May(context, ServerGameRva, ServerGameBytes)) why = SkCall::Reason(context, ServerGameRva, ServerGameBytes, sizeof(ServerGameBytes));
		else if (!SkCall::May(context, ServerUnitRva, ServerUnitBytes)) why = SkCall::Reason(context, ServerUnitRva, ServerUnitBytes, sizeof(ServerUnitBytes));
		else why = SkCall::Reason(context, StateListCallRva, StateListCallBytes, sizeof(StateListCallBytes));
		context->LogError("Status HUD: the server game / server unit / state list calls do not match this game build - off.");
		Shutdown();
		return false;
	}
	ServerGame = reinterpret_cast<ServerGameFn>(context->exeBase + ServerGameRva);
	ServerUnit = reinterpret_cast<ServerUnitFn>(context->exeBase + ServerUnitRva);
	StateList  = reinterpret_cast<StateListFn>(context->exeBase + StateListRva);
	if (!BuildWhitelist()) {
		context->LogError("Status HUD: buff whitelist rejected - off.");
		Shutdown();
		return false;
	}
	constexpr std::array kinds {
		D2RL::Lifecycle::GameplayEventKind::GameJoined,
		D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady,
		D2RL::Lifecycle::GameplayEventKind::GameLeft,
	};
	for (std::size_t i = 0; i < kinds.size(); ++i) {
		const D2RL::Lifecycle::GameplayEventListener listener {
			.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
			.flags = 0,
			.kind = kinds[i],
			.reserved = 0,
			.callback = &OnGameplayEvent,
			.userData = nullptr,
		};
		if (Lifecycle->registerGameplayEventListener(Context, &listener, &GameplayListeners[i]) != D2RL::Lifecycle::Result::Success) {
			context->LogError("Status HUD: gameplay listeners refused - off.");
			Shutdown();
			return false;
		}
	}
	const D2RL::Combat::SkillResultListener casts {
		.structSize = D2RL::Combat::SkillResultListenerSize, .flags = 0, .priority = 0, .reserved = 0, .callback = &OnCastDone, .userData = nullptr };
	D2RL::Combat::ListenerHandle handle {};
	if (Combat == nullptr || Combat->registerSkillResultListener(Context, &casts, &handle) != D2RL::Combat::Result::Success)
		context->LogWarn("Status HUD: this D2RLoader does not report casts - a buff cast again by somebody else keeps its first name.");
	D2RL::LogInfoF(context, "Status HUD tracker on: %zu whitelisted buffs, %zu auras / debuffs, %zu stacking buffs, no engine hook (server game + unit calls).",
		Definitions.size(), ExtraCount, StackCount);
	return true;
}

void Shutdown() noexcept {
	Session.store(0, std::memory_order_release);
	PlayerId.store(0xFFFFFFFFu, std::memory_order_release);
	PumpQueued.store(false, std::memory_order_release);
	GameplayListeners = {};
	ClearRecords();
	ServerGame = nullptr;
	ServerUnit = nullptr;
	StateList = nullptr;
	Threads = nullptr;
	Lifecycle = nullptr;
	Units = nullptr;
	Combat = nullptr;
	Context = nullptr;
}

}  // namespace BuffPanel::Systems::BuffTracker
