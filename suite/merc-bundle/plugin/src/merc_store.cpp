// Skorbis Merc Bundle - saves the extra mercenaries and their gear (part of "several mercenaries").
//
// The first mercenary stays in the game's own save. Everybody else goes into D2RLoader's data file beside it (<name>.d2rlp, the loader
// writes it together with the save):
//   write  every host frame (the loader calls us right before the game saves) and once more when the player leaves: everybody except the one
//          the game puts into its save at that moment, so nobody can be in both. Only a change is handed to the loader.
//   read   once per game, after the player and the first mercenary are in the world. Each one is made by the game's own steps for a saved
//          mercenary and gets his gear from the game's own item reader. Then his gear is written again and compared with the stored bytes.
// The gear is kept in the game's own save format, written by the game's own writer. We never take an item apart.
// Safety:
//   - nothing is written before the stored ones were read; a value that can not be read is never replaced
//   - "good" keeps the last value that was read and came back complete
//   - who can not come back (switch off, no room, a piece missing, a piece that is there twice) is parked under his own key, with all his gear,
//     and tried again in the next game. Only a hire that replaces and a dismissal take somebody out of the file.
//   - the loader's shared data of this plugin remembers who is in the file of which character: a missing file does not go unnoticed

#include "merc.h"
#include "merc_list_api.h"
#include "sk_item_bytes.h"

#include <D2RLPlugin/plugin_communication.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <set>

namespace {

namespace Data = D2RL::PluginData;
namespace Life = D2RL::Lifecycle;
namespace Itm  = D2RL::Items;

constexpr const char* KeyNow = "mercs", *KeyGood = "good", *KeyParked = "parked";

// ---- the game's code, build 3.4.95032: what it does itself with the mercenary of a save -----------------------------------------------------
// The two item calls (write a unit's items as bytes, read them back) live in shared/plugin/sk_item_bytes, with their byte witnesses.

using SkItemBytes::GameCode;
constexpr GameCode MakeSavedCode  {0x530D70, {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x55, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x78, 0x48, 0x8B, 0x05}};   // unit* (game, player, head, save version)
constexpr GameCode GearStatsCode  {0x470C90, {0x45, 0x8B, 0xC1, 0xE9, 0x08, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}};   // (game, unit, 0, 0): counts the gear's stats
constexpr GameCode SendStatsCode  {0x545530, {0x40, 0x56, 0x48, 0x83, 0xEC, 0x20, 0x45, 0x33, 0xC9, 0x45, 0x8D, 0x41, 0x07, 0xE8, 0x5E, 0x9C}};   // (game, player, 1): values and skill levels of the one the lookup names
constexpr GameCode LoadedCode     {0x34ED30, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x85, 0xC9, 0x75, 0x18, 0x88, 0x4C, 0x24, 0x30, 0x48, 0x8D, 0x4C}};   // (unit, 1): the mark the game gives a loaded one
constexpr GameCode RowCode        {0x3965D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41}};   // hireling row (bank, bank != 1, hireling Id, level)
constexpr const GameCode* Called[] = {&MakeSavedCode, &GearStatsCode, &SendStatsCode, &LoadedCode, &RowCode};
constexpr std::uint32_t SaveVersion = SkItemBytes::SaveVersion;
constexpr std::size_t   RowFirstName = 0x14C;

const D2RL::PluginContext*     Ctx    = nullptr;
const D2RL::PluginDataService* Store  = nullptr;
const D2RL::StatService*       Stats  = nullptr;
bool                           Ready  = false;

template <typename Back, typename... Args>
auto Call(const GameCode& code, Args... args) -> Back { return reinterpret_cast<Back(__fastcall*)(Args...)>(Ctx->exeBase + code.rva)(args...); }

using SkItemBytes::Hex;

void Log(const std::string& text) { Ctx->LogInfo(("Stored mercenaries: " + text).c_str()); }

// ---- one stored mercenary -------------------------------------------------------------------------------------------------------------

struct Head { std::uint32_t flags, seed; std::uint16_t name, type; std::uint32_t experience; };   // as in the game's save; name counts from the row's first name
static_assert(sizeof(Head) == 16);
constexpr std::uint32_t HeadDead = 0x10000;

struct Piece { std::uint32_t code, generationSeed, spare; std::int32_t body; };   // generationSeed is the one a save keeps
static_assert(sizeof(Piece) == 16);

struct Stored {
	Head               head {};
	std::string        name;     // only for messages
	std::vector<Piece> pieces;   // what he wears, to see if a piece is missing or there twice
	std::string        items;    // the game's own item list
	auto operator==(const Stored& other) const -> bool {
		return std::memcmp(&head, &other.head, sizeof(head)) == 0 && name == other.name && items == other.items;
	}
};

auto Crc(const char* data, std::size_t size) -> std::uint32_t { return SkItemBytes::Crc32(data, size); }

// value = mark, format, save version, count, checksum of the rest | per mercenary: head, sizes, name, pieces, items
struct Top { char mark[4]; std::uint32_t format, version, count, crc; };
static_assert(sizeof(Top) == 20);
constexpr char          Mark[4]  = {'S', 'K', 'M', 'C'};
constexpr std::uint32_t Format   = 1;
constexpr std::size_t   MostList = 64, MostPieces = 16, MostItems = 32 * 1024;

template <typename T> void Put(std::string& to, const T& value) { to.append(reinterpret_cast<const char*>(&value), sizeof(value)); }

auto Pack(const std::vector<Stored>& list) -> std::string {
	std::string body;
	for (const auto& one : list) {
		Put(body, one.head);
		Put(body, static_cast<std::uint32_t>(one.name.size()));
		Put(body, static_cast<std::uint32_t>(one.pieces.size()));
		Put(body, static_cast<std::uint32_t>(one.items.size()));
		body += one.name;
		for (const auto& piece : one.pieces) Put(body, piece);
		body += one.items;
	}
	Top top {{Mark[0], Mark[1], Mark[2], Mark[3]}, Format, SaveVersion, static_cast<std::uint32_t>(list.size()), Crc(body.data(), body.size())};
	std::string out;
	Put(out, top);
	return out + body;
}

auto Unpack(const std::string& value, std::vector<Stored>& list) -> bool {
	std::size_t at = 0;
	const auto take = [&](void* to, std::size_t size) {
		if (size > value.size() - at) return false;
		std::memcpy(to, value.data() + at, size);
		at += size;
		return true;
	};
	list.clear();
	Top top {};
	if (!take(&top, sizeof(top)) || std::memcmp(top.mark, Mark, sizeof(Mark)) != 0 || top.format != Format || top.version > SaveVersion || top.version < 0x60 || top.count > MostList
		|| top.crc != Crc(value.data() + at, value.size() - at)) return false;
	for (std::uint32_t i = 0; i < top.count; ++i) {
		Stored        one;
		std::uint32_t name = 0, pieces = 0, items = 0;
		if (!take(&one.head, sizeof(one.head)) || !take(&name, 4) || !take(&pieces, 4) || !take(&items, 4) || name > 256 || pieces > MostPieces || items > MostItems) return false;
		one.name.resize(name);
		one.pieces.resize(pieces);
		one.items.resize(items);
		if (!take(one.name.data(), name) || !take(one.pieces.data(), pieces * sizeof(Piece)) || !take(one.items.data(), items)) return false;
		list.push_back(std::move(one));
	}
	return at == value.size();
}

// ---- this game (game thread only) -----------------------------------------------------------------------------------------------------

enum class Phase { None, Waiting, Writing, Locked };   // Waiting: not read yet, so nothing is written. Locked: can not be read, never touched
Phase               Now = Phase::None;
D2RL::PlayerHandle  Player = D2RL::InvalidPlayerHandle;
std::uint32_t       FileFlags = 0;
bool                Joined = false, NewCharacter = false, ToldWriteFailed = false, LookedOff = false, Trying = false;
std::string         LastValue, LastParked;        // what the loader has from us
std::string         Memo;                         // who is in the file, as written into the shared data
std::vector<Stored> Parked;
bool                LeftLocked = false;            // they could not be read in this game, and he has left: "none" is not known
struct Live { std::uint32_t unit; Stored copy; };
std::vector<Live>   Extras;                       // as written last, the list's order
Live                First {0, {}};                // the game's own one, only to keep him when he is lost
std::uint32_t       Frames = 0, Writes = 0;
std::int64_t        Slowest = 0, Spent = 0;       // microseconds

auto CharacterOf() -> Data::Target { return {Data::TargetSize, Data::Scope::Character, 0, 0, Player}; }

auto ReadValue(const char* key, std::string& value) -> Data::Result {
	const Data::Target who  = CharacterOf();
	std::uint32_t      size = 0;
	value.clear();
	auto r = Store->getData(Ctx, &who, key, nullptr, 0, &size);
	if (r != Data::Result::BufferTooSmall && r != Data::Result::Success) return r;
	value.resize(size);
	return size == 0 ? Data::Result::Success : Store->getData(Ctx, &who, key, value.data(), size, &size);
}

auto WriteValue(const char* key, const std::string& value) -> bool {
	const Data::Target who = CharacterOf();
	const auto         r   = Store->setData(Ctx, &who, key, value.data(), static_cast<std::uint32_t>(value.size()));
	if (r == Data::Result::Success) return true;
	if (!ToldWriteFailed) {
		ToldWriteFailed = true;
		KeeperTell("Mercenary: CAREFUL, your extra mercenaries can not be saved now (" + std::string(key) + ", result " + std::to_string(static_cast<unsigned>(r)) + "). Take their gear before you leave.");
	}
	return false;
}

void RemoveValue(const char* key) {
	const Data::Target who = CharacterOf();
	(void)Store->removeData(Ctx, &who, key);
}

// Who is in the file of this character, as text, kept for all characters in the loader's shared data: only to warn when the file is gone.
auto MemoKey() -> std::string {
	D2RL::UnitHandle        unit = D2RL::InvalidUnitHandle;
	D2RL::Units::PlayerInfo info {};
	info.structSize = D2RL::Units::PlayerInfoSize;
	if (Units->handleFromPlayer(Ctx, Player, &unit) != D2RL::Units::Result::Success || Units->getPlayerInfo(Ctx, unit, &info) != D2RL::Units::Result::Success) return "";
	std::string key = "file of ";
	for (const char* c = info.name; *c != 0 && key.size() < 60; ++c) {   // a key takes printable ASCII only
		if (*c > ' ' && *c < 127) { key += *c; continue; }
		char hex[4];
		std::snprintf(hex, sizeof(hex), "%%%02X", static_cast<unsigned char>(*c));
		key += hex;
	}
	return key;
}

auto ReadMemo() -> std::string {
	const std::string  key = MemoKey();
	const Data::Target all {Data::TargetSize, Data::Scope::Shared, 0, 0, 0};
	char               text[1024] {};
	std::uint32_t      size = 0;
	return !key.empty() && Store->getData(Ctx, &all, key.c_str(), text, sizeof(text) - 1, &size) == Data::Result::Success ? std::string(text, size) : std::string();
}

void WriteMemo(std::string text) {
	const std::string  key = MemoKey();
	const Data::Target all {Data::TargetSize, Data::Scope::Shared, 0, 0, 0};
	if (key.empty()) return;
	if (text.size() > 1000) text.resize(1000);
	if (text.empty()) (void)Store->removeData(Ctx, &all, key.c_str());
	else (void)Store->setData(Ctx, &all, key.c_str(), text.data(), static_cast<std::uint32_t>(text.size()));
}

// straight from the unit: the loader's unit list does not have one who was made in this frame
auto Gear(void* merc) -> std::vector<Piece> {
	std::vector<Piece> out;
	D2RL::UnitHandle   unit  = D2RL::InvalidUnitHandle;
	const auto         visit = [](const D2RL::PluginContext*, const Itm::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
		try {
			if (item->socketParent == 0) static_cast<std::vector<Piece>*>(user)->push_back({item->code, item->generationSeed, 0, item->bodyLocation});
		} catch (...) {
			return D2RL::Inventory::IterationAction::Stop;
		}
		return D2RL::Inventory::IterationAction::Continue;
	};
	if (Units->handleFromNative(Ctx, static_cast<const D2RL::Native::Unit*>(merc), &unit) == D2RL::Units::Result::Success)
		(void)Inventory->forEachItemOfUnit(Ctx, unit, Itm::ContainerBit(Itm::ItemContainer::Equipment), visit, &out, nullptr);
	return out;
}

auto IsDead(void* merc) -> bool {
	D2RL::UnitHandle      unit = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo info {};
	info.structSize = D2RL::Units::UnitInfoSize;
	return Units->handleFromNative(Ctx, static_cast<const D2RL::Native::Unit*>(merc), &unit) == D2RL::Units::Result::Success
		&& Units->getUnitInfo(Ctx, unit, &info) == D2RL::Units::Result::Success && (info.flags & D2RL::Units::UnitDeadOrDying) != 0;
}

auto FirstName(void* game, int type) -> int {
	const auto  bank = static_cast<const std::uint8_t*>(game)[0x106];
	const auto* row  = Call<const unsigned char*>(RowCode, static_cast<int>(bank), bank != 1 ? 1 : 0, type, 1);
	return row != nullptr ? *reinterpret_cast<const std::uint16_t*>(row + RowFirstName) : -1;
}

// false = he can not be written; the last copy stays
auto Copy(void* game, const ListedMerc& merc, Stored& out, const Stored* before = nullptr) -> bool {
	void* const unit  = SeveralUnit(game, merc.unit);
	const int   first = FirstName(game, static_cast<int>(merc.type));
	if (unit == nullptr || first < 0) return false;
	out      = {};
	out.name = merc.name;
	std::int32_t experience = 0;
	(void)Stats->readUnitStat(Ctx, reinterpret_cast<D2RL::Native::Unit*>(unit), 13, 0, D2RL::Stats::ValueKind::Base, &experience);
	out.head = {merc.dead || IsDead(unit) ? HeadDead : 0U, merc.seed, static_cast<std::uint16_t>(merc.nameId - first), static_cast<std::uint16_t>(merc.type), static_cast<std::uint32_t>(experience)};
	if (!SkItemBytes::WriteUnitItems(Ctx, game, unit, 1, MostItems, out.items)) return false;   // 1 = as for a mercenary
	out.pieces = before != nullptr && before->items == out.items ? before->pieces : Gear(unit);   // the same bytes = the same gear
	std::uint16_t written = 0;
	std::memcpy(&written, out.items.data() + 2, sizeof(written));
	return written == out.pieces.size() && out.pieces.size() <= MostPieces;
}

// ---- writing ----------------------------------------------------------------------------------------------------------------------------

auto Pieces(std::size_t count) -> std::string { return std::to_string(count) + (count == 1 ? " piece" : " pieces"); }
auto Names(const std::vector<Stored>& list) -> std::string {
	std::string text;
	for (const auto& one : list) text += (text.empty() ? "" : ", ") + one.name + " (" + Pieces(one.pieces.size()) + ")";
	return text;
}

// Not running now, and why: the box of the bundle, that of the module, both, or neither (it could not start)
auto BackWhen() -> std::string {
	const bool bundle = CfgBool("bundle", "enabled", true), several = CfgBool("several_mercenaries", "enabled", true);
	if (bundle && several) return "\"Several mercenaries\" is on but could not start (console: skmercb). They come back when it runs again.";
	return std::string("They come back when you switch ") + (bundle ? "" : "the Skorbis Merc Bundle") + (!bundle && !several ? " and " : "") + (several ? "" : "\"Several mercenaries\"") + " on.";
}

void WriteParked() {
	const std::string value = Parked.empty() ? std::string() : Pack(Parked);
	if (value == LastParked) return;
	if (value.empty()) RemoveValue(KeyParked);
	else if (!WriteValue(KeyParked, value)) return;
	LastParked = value;
	Log("parked now: " + (Parked.empty() ? std::string("nobody") : Names(Parked)));
}

void Write(void* game, void* player) {
	const auto        began = std::chrono::steady_clock::now();
	const auto        mercs = SeveralList(player);
	std::vector<Live> next;
	for (std::size_t i = 1; i < mercs.size(); ++i) {   // the first one of the list is the game's own
		Stored     copy;
		const auto old = std::find_if(Extras.begin(), Extras.end(), [&](const Live& one) { return one.unit == mercs[i].unit; });
		if (!Copy(game, mercs[i], copy, old != Extras.end() ? &old->copy : nullptr)) {
			if (!ToldWriteFailed) {
				ToldWriteFailed = true;
				KeeperTell("Mercenary: CAREFUL, " + mercs[i].name + " can not be saved now. Take the gear before you leave.");
			}
			if (old == Extras.end()) continue;
			copy = old->copy;
		}
		next.push_back({mercs[i].unit, std::move(copy)});
	}
	// Gone without a hire or a dismissal, and not the game's own one now: keep him.
	for (const auto& old : Extras) {
		const bool there = std::any_of(mercs.begin(), mercs.end(), [&](const ListedMerc& one) { return one.unit == old.unit; });
		if (there || SeveralGone(old.unit)) continue;
		Log(old.copy.name + " left without a hire or a dismissal, parked");
		Parked.push_back(old.copy);
	}
	// The game's own one too, when he falls out of the list in a way nobody knows: he is in no save then. Only while our wraps tell who was
	// replaced or dismissed.
	if (SeveralLive() && !mercs.empty()) {
		const auto there = [&](std::uint32_t unit) { return std::any_of(mercs.begin(), mercs.end(), [&](const ListedMerc& one) { return one.unit == unit; }); };
		if (!First.copy.name.empty() && !there(First.unit) && !SeveralGone(First.unit)) {
			Log(First.copy.name + ", the first one, left without a hire or a dismissal, parked");
			Parked.push_back(First.copy);
			First = {0, {}};
		}
		if (Stored copy; Copy(game, mercs[0], copy, First.unit == mercs[0].unit ? &First.copy : nullptr)) First = {mercs[0].unit, std::move(copy)};
	}
	Extras = std::move(next);
	WriteParked();
	std::vector<Stored> list;
	for (const auto& one : Extras) list.push_back(one.copy);
	const std::string value = Pack(list);
	if (!list.empty() || !Parked.empty() || !LastValue.empty()) {   // else there never was one: an old note about a missing file stays
		std::vector<Stored> all = list;
		all.insert(all.end(), Parked.begin(), Parked.end());
		if (const std::string who = Names(all); who != Memo) {
			WriteMemo(who);
			Memo = who;
		}
	}
	if (value != LastValue && (!list.empty() || !LastValue.empty())) {
		std::vector<Stored> before;
		const bool          sameGear = Unpack(LastValue, before) && before.size() == list.size()
			&& std::equal(before.begin(), before.end(), list.begin(), [](const Stored& a, const Stored& b) { return a.name == b.name && a.items.size() == b.items.size(); });
		if (WriteValue(KeyNow, value)) {
			LastValue = value;
			++Writes;
			if (!sameGear) Log("in the file: " + (list.empty() ? std::string("nobody") : Names(list)) + ", " + std::to_string(value.size()) + " bytes");
		}
	}
	const auto took = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - began).count();
	Slowest = (std::max)(Slowest, static_cast<std::int64_t>(took));
	Spent += took;
	++Frames;
}

// ---- reading ----------------------------------------------------------------------------------------------------------------------------

using Seeds = std::set<std::pair<std::uint32_t, std::uint32_t>>;   // code + the seed a save keeps

// Every item of the player (all places) and of the mercenaries who are here. Asked from the units themselves: in the first frames of a game
// the loader does not know the local player yet. false = could not be read.
auto SeedsHere(void* game, void* player, Seeds& seeds) -> bool {
	std::vector<const void*> units {player};
	for (const auto& merc : SeveralList(player)) units.push_back(SeveralUnit(game, merc.unit));
	const auto visit = [](const D2RL::PluginContext*, const Itm::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
		try {
			if (item->generationSeed != 0) static_cast<Seeds*>(user)->insert({item->code, item->generationSeed});
		} catch (...) {
			return D2RL::Inventory::IterationAction::Stop;
		}
		return D2RL::Inventory::IterationAction::Continue;
	};
	for (const void* one : units) {
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		if (one == nullptr || Units->handleFromNative(Ctx, static_cast<const D2RL::Native::Unit*>(one), &unit) != D2RL::Units::Result::Success) return false;
		if (const auto r = Inventory->forEachItemOfUnit(Ctx, unit, Itm::AllItemContainers, visit, &seeds, nullptr); r != D2RL::Inventory::Result::Success) {
			Log("the items here can not be read, result " + std::to_string(static_cast<unsigned>(r)));
			return false;
		}
	}
	return true;
}

// why he can not come, empty = he is here
auto Bring(void* game, void* player, const Stored& one) -> std::string {
	void* unit = nullptr;
	Head  head = one.head;
	SeveralAdd([&] { unit = Call<void*>(MakeSavedCode, game, player, &head, SaveVersion); });
	if (unit == nullptr) return "the game does not know this one any more";
	const std::uint32_t id   = static_cast<const std::uint32_t*>(unit)[2];
	int                 used = 0, refused = 0;
	SeveralAs(id, [&] {
		refused = SkItemBytes::ReadUnitItems(Ctx, game, unit, one.items, &used);
		Call<void>(GearStatsCode, game, unit, 0, 0);
		auto* native = reinterpret_cast<D2RL::Native::Unit*>(unit);
		if (std::int32_t life = 0; (head.flags & HeadDead) == 0 && Stats->readUnitStat(Ctx, native, 7, 0, D2RL::Stats::ValueKind::Effective, &life) == D2RL::Stats::Result::Success && life > 0)
			(void)Stats->setUnitStat(Ctx, native, 6, 0, life);
		Call<void>(SendStatsCode, game, player, 1);
		Call<void>(LoadedCode, unit, 1);
	});
	if ((head.flags & HeadDead) != 0) SeveralDied(game, player, id);   // the list and the player's menu do not know it yet
	Stored now;
	bool   read = false;
	for (const auto& merc : SeveralList(player)) if (merc.unit == id) read = Copy(game, merc, now);
	const bool whole = refused == 0 && read && used == static_cast<int>(one.items.size());   // the reader took every stored byte
	// The reader takes away the mark "from a shop" (item flag 0x2000), one per item: that alone is no difference.
	constexpr char ShopMark = 0x20;
	bool           sameBytes = whole && now.items.size() == one.items.size();
	for (std::size_t i = 0; sameBytes && i < now.items.size(); ++i) sameBytes = now.items[i] == one.items[i] || ((one.items[i] ^ now.items[i]) == ShopMark && (one.items[i] & ShopMark) != 0);
	const auto there = [&](const Piece& want) {
		return std::any_of(now.pieces.begin(), now.pieces.end(), [&](const Piece& has) { return has.code == want.code && has.generationSeed == want.generationSeed && has.body == want.body; });
	};
	const bool samePieces = whole && now.pieces.size() == one.pieces.size() && std::all_of(one.pieces.begin(), one.pieces.end(), there);
	if (now.head.flags != one.head.flags) Log(one.name + ": dead mark " + std::to_string(one.head.flags) + " became " + std::to_string(now.head.flags));
	if (samePieces && sameBytes) {
		Log(one.name + " is back, " + Pieces(now.pieces.size()) + ", the gear is the same byte for byte");
		return "";
	}
	Log(one.name + ": stored " + Pieces(one.pieces.size()) + " / " + std::to_string(one.items.size()) + " bytes, back " + std::to_string(now.pieces.size()) + " / " + std::to_string(now.items.size())
		+ ", reader result " + std::to_string(refused) + ", read " + std::to_string(used) + " bytes");
	Log("stored: " + Hex(one.items));
	Log("back:   " + Hex(now.items));
	if (samePieces) return "";   // every piece is there, only written another way
	SeveralRemove(game, player, id);
	return "a piece of the gear does not come back";
}

void Restore(void* game, void* player) {
	std::string         now, good, parked;
	std::vector<Stored> list, more;
	const auto          gotNow = ReadValue(KeyNow, now), gotGood = ReadValue(KeyGood, good), gotParked = ReadValue(KeyParked, parked);
	Log("file flags " + std::to_string(FileFlags) + " (1 = other save, 2 = damaged, 4 = no file), now " + std::to_string(static_cast<unsigned>(gotNow)) + " / " + std::to_string(now.size()) + " bytes, good "
		+ std::to_string(static_cast<unsigned>(gotGood)) + " / " + std::to_string(good.size()) + ", parked " + std::to_string(static_cast<unsigned>(gotParked)) + " / " + std::to_string(parked.size()));
	const auto none = [](Data::Result r) { return r == Data::Result::NotFound; };
	const auto ok   = [](Data::Result r) { return r == Data::Result::Success; };
	Extras.clear();
	First = {0, {}};
	Parked.clear();
	if (NewCharacter) {   // a new character never had one: what is here belongs to a deleted one with the same name
		for (const char* key : {KeyNow, KeyGood, KeyParked}) RemoveValue(key);
		WriteMemo("");
		Memo.clear();
		LastValue.clear();
		LastParked.clear();
		if (SeveralOn()) Now = Phase::Writing;
		else LookedOff = true;
		return;
	}
	Memo = ReadMemo();
	const bool damaged = (FileFlags & Data::CharacterDataDamaged) != 0;
	if (none(gotNow) && none(gotParked) && (damaged || !Memo.empty()))
		KeeperTell(std::string("Mercenary: CAREFUL, the file with your extra mercenaries (.d2rlp beside your save) ") + (damaged ? "is damaged" : "is missing or empty") + ". Your save is fine. Put the file back from a backup before you hire a new one."
			+ (Memo.empty() ? "" : " In it: " + Memo + "."));
	if ((!ok(gotNow) && !none(gotNow)) || (!ok(gotParked) && !none(gotParked))) {
		Now = Phase::Locked;
		KeeperTell("Mercenary: CAREFUL, your extra mercenaries can not be read in this game. Nothing is changed, you can not hire more. Leave and enter the game again.");
		return;
	}
	bool fromGood = false;
	if (ok(gotNow) && !Unpack(now, list)) {
		if (!ok(gotGood) || !Unpack(good, list)) {
			Now = Phase::Locked;
			KeeperTell("Mercenary: CAREFUL, what is stored about your extra mercenaries can not be read (made by a newer version?). Nothing is changed, you can not hire more.");
			return;
		}
		fromGood = true;
	}
	if (ok(gotParked) && !Unpack(parked, more)) {
		Now = Phase::Locked;
		KeeperTell("Mercenary: CAREFUL, your parked mercenaries can not be read. Nothing is changed, you can not hire more.");
		return;
	}
	for (const auto& one : more) if (std::find(list.begin(), list.end(), one) == list.end()) list.push_back(one);
	if (!SeveralOn()) {   // stays as it is in the file; switched on later in this game = read then
		LookedOff = true;
		if (!list.empty()) {
			KeeperTell("Mercenary: " + std::to_string(list.size()) + " parked with all gear: " + Names(list) + ". " + BackWhen());
		}
		return;
	}
	LastValue  = now;
	LastParked = parked;
	Seeds       here;
	const bool  checked = SeedsHere(game, player, here), otherSave = (FileFlags & Data::CharacterDataSaveMismatch) != 0;
	Log(std::to_string(here.size()) + " items with a seed are here");
	std::string back, noRoom, problems;
	bool        complete = !fromGood;
	for (const auto& one : list) {
		std::string why;
		const auto  mercs = SeveralList(player);
		const bool  twice = std::any_of(one.pieces.begin(), one.pieces.end(), [&](const Piece& piece) { return piece.generationSeed != 0 && here.count({piece.code, piece.generationSeed}) != 0; });
		const bool  himself = std::any_of(mercs.begin(), mercs.end(), [&](const ListedMerc& merc) { return merc.seed == one.head.seed && merc.type == one.head.type; });
		if (himself) why = "is here already";
		else if (twice) why = "a piece of the gear is here already, once that one is gone this mercenary comes back";
		else if (!checked && otherSave) why = "it can not be checked now if the gear is here twice";
		else if (!SeveralRoom(static_cast<int>(mercs.size()))) {
			noRoom += (noRoom.empty() ? "" : ", ") + one.name;
			Parked.push_back(one);
			continue;
		} else why = Bring(game, player, one);
		if (why.empty()) {
			back += (back.empty() ? "" : ", ") + one.name;
			for (const auto& piece : one.pieces) here.insert({piece.code, piece.generationSeed});
			continue;
		}
		complete = false;
		Parked.push_back(one);
		problems += (problems.empty() ? "" : "; ") + one.name + ": " + why;
	}
	SeveralTellDead(game, player);
	Log("back: " + (back.empty() ? std::string("nobody") : back) + ", parked: " + (Parked.empty() ? std::string("nobody") : Names(Parked)) + (problems.empty() ? "" : " (" + problems + ")"));
	if ((FileFlags & Data::CharacterDataSaveMismatch) != 0 && !list.empty())
		KeeperTell("Mercenary: CAREFUL, your save and the file with your extra mercenaries are not from the same moment (a backup, a copy or a crash). Check their gear.");
	if (fromGood) KeeperTell("Mercenary: the newest copy of your extra mercenaries can not be read, the last good one was used. Check their gear.");
	if (!noRoom.empty()) KeeperTell("Mercenary: no room for " + noRoom + ", parked with all gear. Raise the maximum, and they come back in the next game.");
	if (!problems.empty()) KeeperTell("Mercenary: parked with all gear: " + problems + ".");
	Now = Phase::Writing;
	if (complete && !list.empty() && ok(gotNow) && now != good) (void)WriteValue(KeyGood, now);
}

// ---- when -------------------------------------------------------------------------------------------------------------------------------

void __cdecl Step(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void*) noexcept {
	try {
		if (Now == Phase::Waiting && Joined && (SeveralOn() || !LookedOff)) {
			if (Trying) {   // the last try never came to its end: the game failed on one of them. Not again every frame, and nothing is written
				Now = Phase::Locked;
				Log("the game failed while it brought one of them back, locked");
				KeeperTell("Mercenary: CAREFUL, one of your extra mercenaries can not come back in this game. All are safe in the file, nothing is changed, you can not hire more.");
				return;
			}
			Trying = true;
			Restore(game, player);
			Trying = false;
		}
		if (Now == Phase::Writing) Write(game, player);
	} catch (...) {
	}
}

void Run() {
	if (Ready && Player != D2RL::InvalidPlayerHandle && (Now == Phase::Waiting || Now == Phase::Writing) && SeveralReady()) (void)Units->withNativePlayer(Ctx, Player, Step, nullptr);
}

void __cdecl OnFrame(const D2RL::PluginContext*, const D2RL::Threads::HostFrameEvent*, void*) noexcept {
	try {
		Run();
	} catch (...) {
	}
}

void __cdecl OnGameStarted(const D2RL::PluginContext*, const Life::HostGameEvent*, void*) noexcept {
	Now    = Phase::None;
	Trying = false;
}

void __cdecl OnData(const D2RL::PluginContext*, const Data::CharacterDataEvent* event, void*) noexcept {
	if (Now != Phase::None) return;   // a guest joins: the first one of a game is the player at this computer
	Now = Phase::Waiting;
	Player = event->player;
	FileFlags = event->flags;
	Joined = NewCharacter = ToldWriteFailed = LookedOff = LeftLocked = false;
	try {
		LastValue.clear();
		LastParked.clear();
		Parked.clear();
		Extras.clear();
		First = {0, {}};
		Frames = Writes = 0;
		Slowest = Spent = 0;
	} catch (...) {
	}
}

void __cdecl OnPlayer(const D2RL::PluginContext*, const Life::HostPlayerEvent* event, void*) noexcept {
	try {
		if (event->player != Player) return;
		if (event->kind == Life::HostEventKind::PlayerLoaded) NewCharacter = (event->flags & Life::HostPlayerNewCharacter) != 0;
		if (event->kind == Life::HostEventKind::PlayerJoined) Joined = true;
		if (event->kind != Life::HostEventKind::PlayerLeaving) return;
		Run();   // the save comes right after this
		Log("player leaves, " + StoreStatus());
		LeftLocked = Now == Phase::Waiting || Now == Phase::Locked;
		Now = Phase::None;
	} catch (...) {
	}
}

}  // namespace

auto StoreCheck() -> std::string {
	if (!Ready) return "this D2RLoader can not store data for a character (1.4.2 or newer)";
	if (std::string items = SkItemBytes::Check(Ctx); !items.empty()) return items;
	for (const GameCode* code : Called) {
		if (SkCall::May(Ctx, code->rva, code->bytes)) continue;
		char text[96];
		std::snprintf(text, sizeof(text), "the game's code for saved mercenaries is not the one of build 3.4.95032 (0x%llX)", static_cast<unsigned long long>(code->rva));
		return text;
	}
	return "";
}

auto StoreOpen() noexcept -> bool { return Now == Phase::Writing; }

// the "mercenaries" service (merc_list_api.h): the Safeguards Bundle leaves these alone. Also asked while the player leaves, when our own
// part is done already: the list stays until the next character comes.
auto __cdecl IsExtra(std::uint32_t unitId) noexcept -> bool {
	return std::any_of(Extras.begin(), Extras.end(), [&](const Live& one) { return one.unit == unitId; });
}

auto __cdecl Kept(std::uint32_t* pieces) noexcept -> std::uint32_t {
	if (Now == Phase::Waiting || Now == Phase::Locked || LeftLocked) return SkMercs::NotKnown;
	std::size_t all = 0;
	for (const auto& one : Extras) all += one.copy.pieces.size();
	for (const auto& one : Parked) all += one.pieces.size();
	if (pieces != nullptr) *pieces = static_cast<std::uint32_t>(all);
	return static_cast<std::uint32_t>(Extras.size() + Parked.size());
}

void StorePublish(const D2RL::PluginContext* context) noexcept {
	static constexpr SkMercs::Table        Table {sizeof(SkMercs::Table), IsExtra, Kept};
	const D2RL::PluginCommunicationService* comm = nullptr;
	if (context->QueryService(&comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)) return;
	D2RL::PluginCommunication::PublishServiceRequest request {};
	request.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
	request.name           = SkMercs::ServiceName;
	request.serviceVersion = SkMercs::Version;
	request.tableSize      = sizeof(SkMercs::Table);
	request.table          = &Table;
	if (comm->publishService(context, &request) != D2RL::PluginCommunication::Result::Success) context->LogInfo("Several mercenaries: the service for other plugins could not be published.");
}

auto StoreStatus() -> std::string {
	const char* phase = Now == Phase::None ? "no game" : Now == Phase::Waiting ? "not read yet, nothing is written" : Now == Phase::Writing ? "on" : "LOCKED, can not be read, nothing is written";
	return std::string(phase) + ", " + std::to_string(Extras.size()) + " extra, " + std::to_string(Parked.size()) + " parked, " + std::to_string(LastValue.size()) + " bytes, " + std::to_string(Writes) + " writes in "
		+ std::to_string(Frames) + " frames, " + std::to_string(Frames > 0 ? Spent / Frames : 0) + " us each, slowest " + std::to_string(Slowest);
}

void StoreDump() {
	Log(StoreStatus());
	if (Player == D2RL::InvalidPlayerHandle) return;
	(void)Units->withNativePlayer(Ctx, Player, [](const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void*) noexcept {
		try {
			for (const auto& merc : SeveralList(player)) {
				Stored     one;
				const bool ok = Copy(game, merc, one);
				Log("copy of " + std::to_string(merc.unit) + " " + merc.name + (ok ? "" : " FAILED") + ", " + Pieces(one.pieces.size()) + ": " + Hex(std::string(reinterpret_cast<const char*>(&one.head), sizeof(Head)) + one.items));
			}
		} catch (...) {
		}
	}, nullptr);
}

void StoreInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	using Query = D2RL::ServiceQueryResult;
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (Threads == nullptr || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd) || Units == nullptr || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativeUnitFieldEnd)
		|| Inventory == nullptr || context->QueryService(&Store) != Query::Success || !D2RL::HasPluginDataServiceField(Store, D2RL::PluginDataServiceRequiredSize)
		|| context->QueryService(&Stats) != Query::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceRequiredSize)
		|| context->QueryService(&lifecycle) != Query::Success || !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRegisterUnitAppearedListenerFieldEnd)) return;
	Data::CharacterDataListener       data {};
	Data::CharacterDataListenerHandle dataHandle = 0;
	data.structSize = Data::CharacterDataListenerSize;
	data.callback   = OnData;
	Life::HostPlayerListener player {};
	Life::ListenerHandle     playerHandle = 0;
	player.structSize = Life::HostPlayerListenerSize;
	player.events     = Life::HostEventBit(Life::HostEventKind::PlayerLoaded) | Life::HostEventBit(Life::HostEventKind::PlayerJoined) | Life::HostEventBit(Life::HostEventKind::PlayerLeaving);
	player.callback   = OnPlayer;
	Life::HostGameListener started {};
	started.structSize = Life::HostGameListenerSize;
	started.events     = Life::HostEventBit(Life::HostEventKind::HostGameStarted);
	started.callback   = OnGameStarted;
	D2RL::Threads::HostFrameCallbackRegistration frame {};
	D2RL::Threads::CallbackHandle                frameHandle = 0;
	frame.structSize  = D2RL::Threads::HostFrameCallbackRegistrationSize;
	frame.everyFrames = 1;
	frame.callback    = OnFrame;
	Ready = Store->registerCharacterDataListener(context, &data, &dataHandle) == Data::Result::Success
		&& lifecycle->registerHostGameListener(context, &started, &playerHandle) == Life::Result::Success
		&& lifecycle->registerHostPlayerListener(context, &player, &playerHandle) == Life::Result::Success
		&& Threads->registerHostFrameCallback(context, &frame, &frameHandle) == D2RL::Threads::Result::Success;
}
