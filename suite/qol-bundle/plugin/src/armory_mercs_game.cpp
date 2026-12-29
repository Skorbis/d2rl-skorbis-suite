// Skorbis QoL Bundle - Armory, the page "Mercenaries": finds the player's mercenaries and what they wear (see armory_mercs.h). It only reads.
//
// The SDK lists the mercenaries (a monster with a hirelingAct) and their items, but not whose they are (UnitInfo.owner is 0 for them), nor their names. Both stand in the game's own
// list of pets, on the host: player +0x10 -> +0x98 -> one entry of 0x20 bytes for each pet type, 7 = mercenary -> a chain with unit id, mark "dead" and
// the number of the name. No hook and no call: read through withNativePlayer, and only when the game's own code still reads it in exactly this way
// (Witness). When it does not: alone in the game every mercenary is the player's, and his name is that of his kind. With others in the game none is kept.
//
// Texts and names of items: only the player's side (UI thread) can write them. They are collected when Save is clicked and find their item again on the
// host by its number in this game, its kind and its quality. An item that is not known there keeps what an older save says of the very same item, else the
// plain name of its kind.
//
// Host: everything. Guest: the Armory does nothing at all there.

#include "armory.h"
#include "armory_mercs.h"
#include "game_call.h"
#include "qol.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/plugin_data.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

namespace Armory {

namespace {

namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;
namespace Tab = D2RL::DataTables;
using UR = D2RL::Units::Result;

constexpr std::uint32_t PetMercenary = 7;      // row of pettype.txt
constexpr std::uint32_t StatLevel    = 12;
constexpr std::size_t   MostChain    = 32;     // more pets of this type than that: it is not the list we think it is
constexpr std::size_t   KindName     = 0x36;   // the string number of NameStr in a loaded row of monstats.txt; the loader does not read this column

const D2RL::PluginContext*       Ctx       = nullptr;
const D2RL::UnitService*         Units     = nullptr;
const D2RL::InventoryService*    Inventory = nullptr;
const D2RL::ItemService*         ItemSvc   = nullptr;
const D2RL::StatService*         Stats     = nullptr;
const D2RL::DataTableService*    Tables    = nullptr;
const D2RL::PluginDataService*   Data      = nullptr;
const D2RL::LocalizationService* Words     = nullptr;
bool                             Ready     = false;
std::atomic_bool                 PageOpen {false}, Told {false};   // Told: a slow look was logged since the page opened

using Clock = std::chrono::steady_clock;
auto Ms(Clock::time_point from) -> std::string {
	const auto us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - from).count();
	return std::to_string(us / 1000) + "." + std::to_string(us / 100 % 10) + " ms";
}
void Log(const std::string& text) { Ctx->LogInfo(("Armory, mercenaries: " + text).c_str()); }

// ---- both sides -------------------------------------------------------------------------------------------------------------------------------

struct Hireling { D2RL::UnitHandle unit = D2RL::InvalidUnitHandle; D2RL::Units::UnitInfo info {}; std::uint32_t act = 0; };

auto ActOf(D2RL::UnitHandle unit) -> std::uint32_t {   // 0 = no mercenary
	D2RL::Units::MonsterInfo info {};
	info.structSize = D2RL::Units::MonsterInfoSize;
	return Units->getMonsterInfo(Ctx, unit, &info) == UR::Success ? info.hirelingAct : 0;
}
auto Hirelings() -> std::vector<Hireling> {   // all in the game, whoever they belong to
	D2RL::Units::UnitQuery query {};
	query.structSize = D2RL::Units::UnitQuerySize;
	query.kindMask   = D2RL::Units::KindMonster;
	query.classId    = D2RL::Units::InvalidUnitId;
	query.owner      = D2RL::InvalidUnitHandle;
	query.center     = D2RL::InvalidUnitHandle;
	std::vector<D2RL::Units::UnitInfo> all;
	const auto visit = [](const D2RL::PluginContext*, const D2RL::Units::UnitInfo* info, void* to) noexcept -> D2RL::Units::Visit {
		try {
			static_cast<std::vector<D2RL::Units::UnitInfo>*>(to)->push_back(*info);
		} catch (...) {
			return D2RL::Units::Visit::Stop;
		}
		return D2RL::Units::Visit::Continue;
	};
	std::vector<Hireling> out;
	if (Units->forEachUnit(Ctx, &query, visit, &all, nullptr) != UR::Success) return out;
	for (const auto& info : all) {
		Hireling one {D2RL::InvalidUnitHandle, info, 0};
		if (Units->handleFromIdentity(Ctx, &info.identity, &one.unit) == UR::Success && (one.act = ActOf(one.unit)) != 0) out.push_back(one);
	}
	return out;
}
auto GearOf(D2RL::UnitHandle unit, std::vector<Itm::ItemInfo>& gear) -> bool {
	const auto visit = [](const D2RL::PluginContext*, const Itm::ItemInfo* item, void* to) noexcept -> Inv::IterationAction {
		try {
			if (item->bodyLocation >= BodyFirst && item->bodyLocation <= static_cast<std::int32_t>(MostPieces)) static_cast<std::vector<Itm::ItemInfo>*>(to)->push_back(*item);
		} catch (...) {
			return Inv::IterationAction::Stop;
		}
		return Inv::IterationAction::Continue;
	};
	gear.clear();
	return Inventory->forEachItemOfUnit(Ctx, unit, Itm::ContainerBit(Itm::ItemContainer::Equipment), visit, &gear, nullptr) == Inv::Result::Success;
}

// ---- the game's list of pets: host's game thread ---------------------------------------------------------------------------------------------------------

struct Witness { std::uint64_t rva; std::uint32_t size; unsigned char bytes[56]; };   // build 3.4.95032, only compared, never called
constexpr Witness Witnesses[] = {
	// 0x4FF1A0 looks for the first pet of a type: data +0x98, type x 0x20, first of the chain; mark 1 = dead, next at +0x18 ...
	{0x4FF25C, 51, {0xFE, 0x7D, 0x33, 0x48, 0x8B, 0x8D, 0x98, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x27, 0x48, 0x8B, 0xC7, 0x48, 0xC1, 0xE0, 0x05, 0x48, 0x03, 0x01, 0x74, 0x1B, 0x48, 0x8B, 0x00, 0x48, 0x85, 0xC0,
		0x74, 0x13, 0x90, 0x85, 0xDB, 0x75, 0x2B, 0xF6, 0x00, 0x01, 0x74, 0x26, 0x48, 0x8B, 0x40, 0x18, 0x48, 0x85}},
	{0x4FF2AF, 4, {0x44, 0x8B, 0x40, 0x04}},   // ... and his unit id at +4
	// 0x34B240 gives the data of a player: kind 0 in front, the data at +0x10
	{0x34B261, 5, {0x83, 0x3B, 0x00, 0x74, 0x14}},
	{0x34B27A, 10, {0x48, 0x8B, 0x43, 0x10, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3}},
};
auto ListKnown() -> bool {
	static const bool known = [] {
		for (const auto& one : Witnesses) if (!SkCall::LookAt(Ctx, one.rva, one.bytes, one.size).same) {
			Log("this is not the game build whose list of pets we know: names and owners are not read");
			return false;
		}
		return true;
	}();
	return known;
}

struct Pet { std::uint32_t flags, unit, seed, name, type, pad; std::uint64_t next; };   // flags 1 = dead; name = a string number of the game
static_assert(sizeof(Pet) == 0x20 && offsetof(Pet, next) == 0x18);

template <typename T> auto Peek(std::uint64_t from, T& to) -> bool {   // a wrong address is an answer, not a crash
#ifdef _WIN32
	SIZE_T got = 0;
	return from >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(from), &to, sizeof(to), &got) != 0 && got == sizeof(to);
#else
	(void)from; (void)to;
	return false;
#endif
}
struct PetList { bool good = false; std::vector<Pet> pets; };
void __cdecl ReadPets(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* player, void* to) noexcept {
	auto& out = *static_cast<PetList*>(to);
	try {
		const auto    at   = reinterpret_cast<std::uint64_t>(player);
		std::uint32_t kind = 1;
		std::uint64_t data = 0, list = 0, entries = 0, next = 0;
		if (!Peek(at, kind) || kind != 0 || !Peek(at + 0x10, data) || !Peek(data + 0x98, list)) return;
		if (list != 0 && !Peek(list, entries)) return;
		if (entries != 0 && !Peek(entries + PetMercenary * 0x20ULL, next)) return;
		while (next != 0) {
			Pet pet {};
			if (out.pets.size() >= MostChain || !Peek(next, pet)) return;
			out.pets.push_back(pet);
			next = pet.next;
		}
		out.good = true;   // also without any list: then there is no mercenary
	} catch (...) {
		out.good = false;
	}
}

// ---- tables and names --------------------------------------------------------------------------------------------------------------------------------------

auto StringOf(std::uint32_t id) -> std::string {
	char          text[400] {};
	std::uint32_t need = 0;
	return Words != nullptr && id <= 0xFFFF && Words->getStringById(Ctx, id, text, sizeof(text), &need) == D2RL::Localization::Result::Success ? text : "";
}
auto PlainName(const Itm::ItemInfo& info) -> std::string {   // when the player's side did not say the name: the runeword or the kind of item
	if ((info.nativeFlags & Itm::ItemFlagRuneword) != 0) if (auto name = StringOf(info.prefixIds[0]); info.prefixIds[0] != 0 && !name.empty()) return name;
	char code[5] {};
	std::memcpy(code, &info.code, 4);
	for (char& c : code) if (c == ' ') c = 0;
	char          text[400] {};
	std::uint32_t need = 0;
	return Words != nullptr && code[0] != 0 && Words->getStringByKey(Ctx, code, text, sizeof(text), &need) == D2RL::Localization::Result::Success ? NameFor(text) : "";
}

auto Cell(const Tab::RowView& row, const std::string& name, std::string& word, std::int64_t& number) -> bool {
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	if (Tables->getColumnInfo(Ctx, row.tableId, name.c_str(), &column) != Tab::Result::Success) return false;
	char             text[128] {};
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	value.text       = text;
	value.textSize   = sizeof(text);
	if (Tables->readColumn(Ctx, &row, &column, &value) != Tab::Result::Success) return false;
	word   = column.type == Tab::ColumnType::Ascii ? text : "";
	number = column.size == 1 ? static_cast<std::uint8_t>(value.integer) : column.size == 2 ? static_cast<std::uint16_t>(value.integer) : value.integer;
	return true;
}
// "Desert Mercenary" and his portrait, from monstats.txt and pettype.txt of the game he is in, as the game's own portraits do it
void ReadKind(Tab::Bank bank, SavedMerc& merc) {
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	if (ListKnown() && Tables->getRow(Ctx, bank, Tab::TableId::MonStats, merc.classId, &row) == Tab::Result::Success && row.row != nullptr && row.rowSize >= KindName + 2) {
		std::uint16_t id = 0;
		std::memcpy(&id, static_cast<const unsigned char*>(row.row) + KindName, sizeof(id));
		merc.type = StringOf(id);
	}
	row = {};
	row.structSize = Tab::RowViewSize;
	if (Tables->getRow(Ctx, bank, Tab::TableId::PetType, PetMercenary, &row) != Tab::Result::Success) return;
	std::string  word;
	std::int64_t number = 0;
	if (Cell(row, "baseicon", word, number)) merc.icon = word;
	for (int i = 1; i <= 4; ++i) {
		const auto n = std::to_string(i);
		if (!Cell(row, "micon" + n, word, number) || word.empty()) continue;
		const std::string icon = word;
		if (Cell(row, "mclass" + n, word, number) && number == static_cast<std::int64_t>(merc.classId)) { merc.icon = icon; break; }
	}
	if (merc.icon.size() > MostWord || !std::all_of(merc.icon.begin(), merc.icon.end(), [](unsigned char c) { return c > 32 && c < 127 && c != '.' && c != ':'; })) merc.icon.clear();
}

// ---- the player's mercenaries now: host's game thread -----------------------------------------------------------------------------------------------------

struct Mine { SavedMerc merc; std::vector<Itm::ItemInfo> gear; };   // merc without its gear
auto FindMine(D2RL::UnitHandle me, D2RL::PlayerHandle player, std::vector<Mine>& out, bool kinds) -> bool {   // false = nobody can say which ones are the player's. kinds = with type and portrait
	out.clear();
	D2RL::Units::UnitInfo self {};
	self.structSize   = D2RL::Units::UnitInfoSize;
	const bool banked = Units->getUnitInfo(Ctx, me, &self) == UR::Success;
	const auto add    = [&](D2RL::UnitHandle unit, std::uint32_t act, bool dead, const std::string& name) {
		Mine one;
		one.merc.name = name;
		one.merc.dead = dead;
		one.merc.act  = act <= 255 ? act : 0;
		D2RL::Units::UnitInfo info {};
		info.structSize = D2RL::Units::UnitInfoSize;
		if (unit != D2RL::InvalidUnitHandle && Units->getUnitInfo(Ctx, unit, &info) == UR::Success) {
			one.merc.classId = info.identity.classId;
			one.merc.dead    = dead || (info.flags & D2RL::Units::UnitDeadOrDying) != 0;
			std::int32_t level = 0;
			if (Stats->readStat(Ctx, unit, StatLevel, 0, D2RL::Stats::ValueKind::Effective, &level) == D2RL::Stats::Result::Success && level > 0) one.merc.level = static_cast<std::uint32_t>((std::min)(level, 9999));
			if (banked && kinds) ReadKind(self.bank, one.merc);
			one.merc.known = GearOf(unit, one.gear);
		} else one.merc.known = false;   // he is in the list, but not in the world
		if (one.merc.name.empty()) one.merc.name = !one.merc.type.empty() ? one.merc.type : "Mercenary";
		out.push_back(std::move(one));
	};
	if (PetList list; ListKnown() && Units->withNativePlayer(Ctx, player, ReadPets, &list) == UR::Success && list.good) {
		for (const auto& pet : list.pets) {
			const auto       identity = D2RL::Units::Identity(D2RL::Lifecycle::UnitType::Monster, pet.unit);
			D2RL::UnitHandle unit     = D2RL::InvalidUnitHandle;
			if (Units->handleFromIdentity(Ctx, &identity, &unit) != UR::Success) unit = D2RL::InvalidUnitHandle;
			add(unit, unit != D2RL::InvalidUnitHandle ? ActOf(unit) : 0, (pet.flags & 1) != 0, StringOf(pet.name & 0xFFFF));
		}
		return true;
	}
	std::uint32_t players = 0;
	const auto    count   = [](const D2RL::PluginContext*, const D2RL::Units::PlayerInfo*, void*) noexcept { return D2RL::Units::Visit::Continue; };
	if (Units->forEachPlayer(Ctx, count, nullptr, &players) != UR::Success || players != 1) return false;
	for (const auto& one : Hirelings()) add(one.unit, one.act, false, "");
	return true;
}

// ---- the store --------------------------------------------------------------------------------------------------------------------------------------------

class CharacterStore final : public MercStore {
public:
	explicit CharacterStore(D2RL::PlayerHandle player) : target_ {D2RL::PluginData::TargetSize, D2RL::PluginData::Scope::Character, 0, 0, player} {}
	auto Get(const std::string& key, std::string& value) -> bool override {
		using R = D2RL::PluginData::Result;
		std::uint32_t size = 0;
		const auto    r    = Data->getData(Ctx, &target_, key.c_str(), nullptr, 0, &size);
		if ((r != R::BufferTooSmall && r != R::Success) || size == 0 || size > 65536) return false;
		value.assign(size, '\0');
		return Data->getData(Ctx, &target_, key.c_str(), value.data(), size, &size) == R::Success;
	}
	auto Set(const std::string& key, const std::string& value) -> bool override {
		const auto r = Data->setData(Ctx, &target_, key.c_str(), value.data(), static_cast<std::uint32_t>(value.size()));
		if (r != D2RL::PluginData::Result::Success) Log(key + " with " + std::to_string(value.size()) + " bytes was not taken, result " + std::to_string(static_cast<unsigned>(r)));
		bytes += value.size();
		return r == D2RL::PluginData::Result::Success;
	}
	auto Remove(const std::string& key) -> bool override {
		const auto r = Data->removeData(Ctx, &target_, key.c_str());
		return r == D2RL::PluginData::Result::Success || r == D2RL::PluginData::Result::NotFound;
	}
	std::size_t bytes = 0;

private:
	D2RL::PluginData::Target target_;
};

// what was read last, while the page is open. Game thread
struct Memory { D2RL::UnitHandle me = D2RL::InvalidUnitHandle; int index = -1; std::string head; std::shared_ptr<const MercSet> set; };
Memory Last;

}  // namespace

// UI thread, at a click on Save
auto MercWordsNow() -> std::shared_ptr<const MercWordList> {
	if (!Ready) return nullptr;
	const auto start = Clock::now();
	auto       out   = std::make_shared<MercWordList>();
	for (const auto& merc : Hirelings()) {
		std::vector<Itm::ItemInfo> gear;
		if (!GearOf(merc.unit, gear)) continue;
		for (const auto& info : gear) {
			MercWords one {info.unit, info.code, static_cast<std::uint32_t>(info.quality), info.graphic, "", TextOf(info.unit), info.socketCount > 0 ? SocketsFor(info.unit) : Sockets {}};
			char          name[400] {};
			std::uint32_t size = 0;
			if (ItemSvc->getItemName(Ctx, info.unit, name, sizeof(name), &size) == Itm::Result::Success) one.name = NameFor(name);
			out->push_back(std::move(one));
		}
	}
	Log("the player's side knows " + std::to_string(out->size()) + " worn pieces, texts written in " + Ms(start));
	return out;
}

// game thread, after the build itself is saved
auto MercsSave(D2RL::UnitHandle me, D2RL::PlayerHandle player, int index, const Build& build, const MercWordList* words, SocketNote& note) -> Kept {
	if (!Ready) return Kept::NoRoom;
	const auto        start = Clock::now();
	CharacterStore    store(player);
	std::vector<Mine> mine;
	MercSet           set;
	set.kept = FindMine(me, player, mine, true) ? Kept::Good : Kept::Whose;
	if (mine.size() > static_cast<std::size_t>(MostMercs)) {
		Log(std::to_string(mine.size()) + " mercenaries, only the first " + std::to_string(MostMercs) + " are kept");
		mine.resize(static_cast<std::size_t>(MostMercs));
	}
	int  silent = 0, pieces = 0;
	bool looked = false;
	std::vector<MercPiece> before;   // from all builds, read only when a text is missing
	for (auto& one : mine) {
		for (const auto& info : one.gear) {
			Sockets   sockets = info.socketCount > 0 ? SocketsFor(info.unit) : Sockets {};
			MercPiece piece;
			Item      item;
			item.id      = info.unit;
			item.key     = KeyFor(info);
			item.graphic = info.graphic;
			if (words != nullptr) for (const auto& word : *words) if (word.unit == info.unit && word.code == info.code && word.quality == static_cast<std::uint32_t>(info.quality)) {
				item.graphic = word.graphic;   // the host's own copy always says 0
				item.name    = word.name;
				piece.text   = word.text;
				sockets      = WithPictures(std::move(sockets), word.sockets);
			}
			JewelPictures(me, info.unit, sockets);
			if (sockets.known) note[SocketPlace(static_cast<int>(set.mercs.size()), info.bodyLocation)] = std::move(sockets);
			if (piece.text.empty() || item.name.empty()) {
				if (!std::exchange(looked, true)) for (int i = 0; i < Builds; ++i) {
					auto old = LoadMercs(store, i, nullptr);   // also those this save is about to replace
					for (auto& merc : old.mercs) for (auto& worn : merc.gear) before.push_back(std::move(worn));
				}
				for (const auto& old : before) if (item.key.seed != 0 && old.item.key == item.key) {   // the same rolls and sockets too
					if (item.name.empty()) item.name = old.item.name;
					if (piece.text.empty()) piece.text = old.text;
				}
			}
			if (item.name.empty()) item.name = PlainName(info);
			if (piece.text.empty()) ++silent;
			++pieces;
			piece.item = {info.bodyLocation, item.key, item.name, PictureFor(me, item), static_cast<int>(info.width), static_cast<int>(info.height)};
			one.merc.gear.push_back(std::move(piece));
		}
		set.mercs.push_back(std::move(one.merc));
	}
	const auto        read = Clock::now();
	const std::string took = Ms(start);
	const Kept        kept = KeepMercs(store, index, build, set);
	Last = {};
	constexpr const char* Names[] = {"?", "kept", "?", "not kept: other players are in the game and the list of pets can not be read", "not kept: the loader did not take them"};
	Log("build " + std::to_string(index + 1) + ": " + std::to_string(set.mercs.size()) + " with " + std::to_string(pieces) + " pieces, " + std::to_string(silent) + " without a text, " + Names[static_cast<std::size_t>(kept)] + "; read in "
		+ took + ", stored " + std::to_string(store.bytes) + " bytes in " + Ms(read));
	return kept;
}

void MercsDelete(D2RL::PlayerHandle player, int index) {   // game thread
	if (!Ready) return;
	CharacterStore store(player);
	DropMercs(store, index);
	DropSockets(store, index);
	Last = {};
}
void SocketsKeep(D2RL::PlayerHandle player, int index, const Build& build, const SocketNote& note) {
	if (!Ready) return;
	CharacterStore store(player);
	KeepSockets(store, index, build, note);
}
auto SocketsKept(D2RL::PlayerHandle player, int index, const Build& build) -> SocketNote {
	if (!Ready) return {};
	CharacterStore store(player);
	return LoadSockets(store, index, build);
}

// Game thread, with every look while the page is open. mine = what the player has himself: a piece can have gone back to him.
// The places in the mercenary window, from its row of inventory.txt (as gear_slots.cpp of the Merc Bundle reads it): the only row with a helm and no grid. Not
// readable = all of them. The table does not change while the game runs.
auto PlacesNow() -> std::array<bool, MostPieces + 1> {
	static auto known = EveryPlace();
	static bool read  = false;
	if (read) return known;
	namespace Tab = D2RL::DataTables;
	const auto number = [](const Tab::RowView& row, const std::string& name, std::int64_t& out) {
		Tab::ColumnInfo column {};
		column.structSize = Tab::ColumnInfoSize;
		Tab::ColumnValue value {};
		value.structSize = Tab::ColumnValueSize;
		if (Tables->getColumnInfo(Ctx, Tab::TableId::Inventory, name.c_str(), &column) != Tab::Result::Success) return false;
		value.type = column.type;
		if (Tables->readColumn(Ctx, &row, &column, &value) != Tab::Result::Success) return false;
		out = column.size == 1 ? static_cast<std::int8_t>(value.integer) : column.size == 2 ? static_cast<std::int16_t>(value.integer) : static_cast<std::int32_t>(value.integer);
		return true;
	};
	for (std::uint32_t index = 0; index < 64; ++index) {
		Tab::RowView row {};
		row.structSize = Tab::RowViewSize;
		if (Tables->getRow(Ctx, Tab::Bank::Rotw, Tab::TableId::Inventory, index, &row) != Tab::Result::Success) break;
		std::int64_t head = -1, grid = 0;
		if (!number(row, "headLeft", head) || !number(row, "gridX", grid)) break;
		if (head < 0 || grid > 0) continue;
		auto now = EveryPlace();
		for (const auto& [body, column] : {std::pair {2, "neck"}, {6, "rHand"}, {7, "lHand"}, {8, "belt"}, {9, "feet"}, {10, "gloves"}}) {
			std::int64_t left = -1, width = 0;
			if (!number(row, std::string(column) + "Left", left) || !number(row, std::string(column) + "Width", width)) return known;
			now[static_cast<std::size_t>(body)] = left >= 0 && width > 0;
		}
		known = now;
		read  = true;
		break;
	}
	return known;
}

auto MercsNone() -> std::shared_ptr<const MercLook> {
	auto look = std::make_shared<MercLook>();
	look->has = PlacesNow();
	return look;
}
auto MercsSeen(D2RL::UnitHandle me, D2RL::PlayerHandle player, int index, const Build& build, const std::vector<Item>& mine, bool anyway, const SocketNote& note) -> std::shared_ptr<const MercLook> {
	if (!Ready || (!PageOpen.load() && !anyway)) { Last = {}; return nullptr; }
	CharacterStore    store(player);
	const std::string head = MercHeadText(store, index);
	if (Last.set == nullptr || Last.me != me || Last.index != index || Last.head != head) {
		const auto start = Clock::now();
		Last = {me, index, head, std::make_shared<const MercSet>(LoadMercs(store, index, &build))};
		Log("build " + std::to_string(index + 1) + ": " + std::to_string(Last.set->mercs.size()) + " read back in " + Ms(start) + (Last.set->kept == Kept::Good ? "" : ", state " + std::to_string(static_cast<unsigned>(Last.set->kept))));
	}
	const auto begin = Clock::now();
	auto       look  = std::make_shared<MercLook>();
	look->set = Last.set;
	look->has = PlacesNow();
	for (const auto& [place, sockets] : note) if (place >= 100) look->sockets[place] = sockets;   // as saved, like his whole list
	std::vector<Item> items;   // where the saved pieces can be now
	const auto wanted = [&](std::uint32_t code, std::uint32_t quality) {
		for (const auto& merc : Last.set->mercs) for (const auto& piece : merc.gear) if (piece.item.key.code == code && piece.item.key.quality == quality) return true;
		return false;
	};
	if (std::vector<Mine> now; !Last.set->mercs.empty() && FindMine(me, player, now, false)) for (const auto& one : now) for (const auto& info : one.gear) {
		if (!wanted(info.code, static_cast<std::uint32_t>(info.quality))) continue;
		Item item;
		item.id   = info.unit;
		item.key  = KeyFor(info);
		item.spot = {Where::Body, 0, info.bodyLocation, 0};
		items.push_back(std::move(item));
	}
	for (const auto& item : mine) if (item.spot.where != Where::Else && wanted(item.key.code, item.key.quality)) items.push_back(item);
	std::vector<bool> taken(items.size(), false);
	for (std::size_t m = 0; m < Last.set->mercs.size() && m < look->unit.size(); ++m) for (const auto& piece : Last.set->mercs[m].gear) {
		const int at = Find(items, piece.item.key, piece.item.body, taken);
		if (at < 0) continue;
		taken[static_cast<std::size_t>(at)] = true;
		look->unit[m][static_cast<std::size_t>(piece.item.body)] = items[static_cast<std::size_t>(at)].id;
		const int place = SocketPlace(static_cast<int>(m), piece.item.body);
		if (piece.item.key.sockets > 0 && look->sockets.count(place) == 0) look->sockets[place] = SocketsFor(items[static_cast<std::size_t>(at)].id);   // a build from before there was a note
	}
	if (Clock::now() - begin > std::chrono::milliseconds(5) && PageOpen.load() && !Told.exchange(true)) Log("looking which pieces are still there took " + Ms(begin));
	return look;
}

void MercsPage(bool open) noexcept {
	if (!PageOpen.exchange(open) && open) Told.store(false);
}

auto MercsLines(const View& view) -> std::vector<std::string> {   // for the console
	std::vector<std::string> out;
	if (view.mercs == nullptr || view.mercs->set == nullptr) return out;
	constexpr const char* Names[] = {"not saved with this build yet", "", "not readable", "not kept: it was not known which ones are yours", "not kept: no room"};
	const MercSet& set = *view.mercs->set;
	if (set.kept != Kept::Good || set.mercs.empty()) out.push_back(std::string("  Mercenaries: ") + (set.kept == Kept::Good ? "none when it was saved" : Names[static_cast<std::size_t>(set.kept)]));
	for (std::size_t m = 0; m < set.mercs.size(); ++m) {
		const SavedMerc& merc = set.mercs[m];
		std::size_t      texts = 0;
		for (const auto& piece : merc.gear) if (!piece.text.empty()) ++texts;
		out.push_back("  Mercenary " + std::to_string(m + 1) + ": " + merc.name + ", " + merc.type + ", level " + std::to_string(merc.level) + (merc.dead ? ", dead then" : "") + ", "
			+ (merc.known ? std::to_string(merc.gear.size()) + (merc.gear.size() == 1 ? " piece" : " pieces") + ", " + std::to_string(texts) + " with a text, "
				+ std::to_string(std::count_if(view.mercs->unit[m].begin(), view.mercs->unit[m].end(), [](std::uint64_t unit) { return unit != 0; })) + " still there" : std::string("gear not readable then")));
	}
	return out;
}

void MercsInit(const D2RL::PluginContext* context) noexcept {   // the Armory has looked at most of these services before
	using Q = D2RL::ServiceQueryResult;
	Ctx = context;
	if (context->QueryService(&Words) != Q::Success || !D2RL::HasLocalizationServiceField(Words, D2RL::LocalizationServiceRequiredSize)) Words = nullptr;
	Ready = context->QueryService(&Units) == Q::Success && D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativeUnitFieldEnd)
		&& context->QueryService(&Inventory) == Q::Success && D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServiceUnitItemsFieldEnd)
		&& context->QueryService(&ItemSvc) == Q::Success && D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequirementsFieldEnd)
		&& context->QueryService(&Stats) == Q::Success && context->QueryService(&Tables) == Q::Success && D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceReadColumnFieldEnd) && context->QueryService(&Data) == Q::Success;
	if (!Ready) Log("off, this D2RLoader lacks a service");
}

}  // namespace Armory
