// Skorbis Safeguards Bundle - the automatic rescue (see vault.h).
//
//   a character leaves    a copy of every item (worn, inventory, belt, cube, stash, own pages of a plugin, the mercenary's) goes into the character's
//                         own data file, which the loader saves together with the character; a copy of the shared stash into the shared data
//   a character comes     the copies are compared with what the game loaded. What is gone was deleted by the game (its place, its item type or its
//                         mod is missing now) and comes into the vault
// Safety:
//   - while a game runs both copies count as "open": after a crash nothing is compared, so an item that was sold or moved never comes twice
//   - the character's copy counts only when the loader says that save and data file are from the same moment
//   - what was already brought into the vault from a copy is remembered in the same file as the vault: the same copy never gives an item twice
//   - hidden pages of the shared stash (fewer pages set in the loader) stay in the stash file, so they are no loss and are left alone
//   - the Merc Bundle keeps its extra mercenaries and their gear itself; only the one the game saves is ours

#include "merc_list_api.h"
#include "sk_item_bytes.h"
#include "vault.h"
#include "safeguards.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/plugin_data.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>

namespace Vault {

namespace {

namespace Data = D2RL::PluginData;
namespace Life = D2RL::Lifecycle;
namespace Itm  = D2RL::Items;

const D2RL::ChatCommandService*         Chat    = nullptr;
const D2RL::PluginCommunicationService* Comm    = nullptr;
const SkMercs::Table*                   MercApi = nullptr;
bool                                    AskedMerc = false, Ready = false;
std::string                             WhyNot;

constexpr int         StatGold = 14, StatGoldStash = 15;
constexpr int         WaitFrames = 10;                  // the Merc Bundle brings its extra ones back in the first frames
constexpr std::size_t ChunkSize  = 60'000;              // a value of a character has at most 64 KiB

// ---- this game ----------------------------------------------------------------------------------------------------------------------------

enum class Phase { None, Waiting, Running, Off };
std::atomic<Phase>         Now {Phase::None};
D2RL::PlayerHandle         Player = D2RL::InvalidPlayerHandle;
std::uint32_t              FileFlags = 0;
int                        Frames = 0;
bool                       NewCharacter = false, Trying = false;
std::mutex                 WhoLock;
std::string                Name;
std::vector<std::uint32_t> Got;                         // taken out by this character, as in his own data
std::vector<Item>          Hidden;                      // of the last shared copy: on pages that are hidden now
std::string                LastLook = "no game yet";

auto CharacterOf() -> Data::Target { return {Data::TargetSize, Data::Scope::Character, 0, 0, Player}; }

auto CharRead(const std::string& key, std::string& value) -> bool {
	const Data::Target who  = CharacterOf();
	std::uint32_t      size = 0;
	value.clear();
	const auto r = Sv.data->getData(Sv.context, &who, key.c_str(), nullptr, 0, &size);
	if (r != Data::Result::BufferTooSmall && r != Data::Result::Success) return false;
	value.resize(size);
	return size == 0 || Sv.data->getData(Sv.context, &who, key.c_str(), value.data(), size, &size) == Data::Result::Success;
}

auto CharWrite(const std::string& key, const std::string& value) -> bool {
	const Data::Target who = CharacterOf();
	const auto         r   = Sv.data->setData(Sv.context, &who, key.c_str(), value.data(), static_cast<std::uint32_t>(value.size()));
	if (r != Data::Result::Success) Log("could not write " + key + " for the character, result " + std::to_string(static_cast<unsigned>(r)) + ", " + std::to_string(value.size()) + " bytes");
	return r == Data::Result::Success;
}

void CharRemove(const std::string& key) {
	const Data::Target who = CharacterOf();
	(void)Sv.data->removeData(Sv.context, &who, key.c_str());
}

// a key takes printable ASCII only, at most 64
auto KeyName(const std::string& name) -> std::string {
	std::string key;
	for (const char c : name) {
		if (c > ' ' && c < 127 && c != '%') key += c;
		else key += "%" + SkItemBytes::Hex(std::string(1, c));
	}
	if (key.size() > 44) key = key.substr(0, 34) + "~" + std::to_string(SkItemBytes::Crc32(name.data(), name.size()) % 100'000'000U);
	return key;
}

// ---- the names and tooltips as the game shows them: the player's side only, a few in every look ---------------------------------------------------

struct ShownText { std::string name, tip, state; };               // state = what the tooltip was read for: another state, another text
std::mutex                                                NameLock;
std::map<std::pair<std::uint32_t, std::uint32_t>, ShownText> Names;    // unit id + code
std::unordered_map<std::string, std::pair<std::string, std::string>> OldWords;   // of the last copies: same bytes -> name, tooltip (a very short game has not read them all)
std::atomic_bool                                          NamesQueued {false};

struct Named { std::uint32_t id, code; D2RL::UnitHandle unit; std::string state; };

auto StateOf(const Itm::ItemInfo& i) -> std::string {
	constexpr std::uint32_t flags = Itm::ItemFlagIdentified | Itm::ItemFlagBroken | Itm::ItemFlagSocketed | Itm::ItemFlagEthereal | Itm::ItemFlagPersonalized | Itm::ItemFlagRuneword;
	std::string             out;
	for (const std::uint32_t one : {static_cast<std::uint32_t>(i.quality), static_cast<std::uint32_t>(i.quantity), static_cast<std::uint32_t>(i.durability), static_cast<std::uint32_t>(i.maximumDurability), i.socketCount, i.socketedItemCount, i.nativeFlags & flags}) Put(out, one);
	return out;
}

auto __cdecl CollectNamed(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	try {
		auto& list = *static_cast<std::vector<Named>*>(user);
		if (item->socketParent == 0 && item->unit != D2RL::InvalidUnitHandle) list.push_back({item->runtimeId, item->code, item->unit, StateOf(*item)});
	} catch (...) {
		return D2RL::Inventory::IterationAction::Stop;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

auto Mercs() -> std::vector<D2RL::Units::UnitInfo> {   // of the side that asks; alone in the game every mercenary is ours
	std::vector<D2RL::Units::UnitInfo> all, out;
	D2RL::Units::UnitQuery             query {};
	query.structSize = D2RL::Units::UnitQuerySize;
	query.kindMask   = D2RL::Units::KindMonster;
	query.classId    = D2RL::Units::InvalidUnitId;
	(void)Sv.units->forEachUnit(Sv.context, &query, [](const D2RL::PluginContext*, const D2RL::Units::UnitInfo* info, void* user) noexcept -> D2RL::Units::Visit {
		try {
			static_cast<std::vector<D2RL::Units::UnitInfo>*>(user)->push_back(*info);
		} catch (...) {
			return D2RL::Units::Visit::Stop;
		}
		return D2RL::Units::Visit::Continue;
	}, &all, nullptr);
	std::uint32_t players = 0;
	(void)Sv.units->forEachPlayer(Sv.context, [](const D2RL::PluginContext*, const D2RL::Units::PlayerInfo*, void*) noexcept -> D2RL::Units::Visit { return D2RL::Units::Visit::Continue; }, nullptr, &players);
	D2RL::UnitHandle local = D2RL::InvalidUnitHandle;
	(void)Sv.units->getLocalPlayer(Sv.context, &local);
	for (const auto& one : all) {
		D2RL::UnitHandle         unit = D2RL::InvalidUnitHandle;
		D2RL::Units::MonsterInfo info {};
		info.structSize = D2RL::Units::MonsterInfoSize;
		if (players > 1 && one.owner != local) continue;
		if (Sv.units->handleFromIdentity(Sv.context, &one.identity, &unit) == D2RL::Units::Result::Success && Sv.units->getMonsterInfo(Sv.context, unit, &info) == D2RL::Units::Result::Success && info.hirelingAct != 0) out.push_back(one);
	}
	return out;
}

void __cdecl ReadNames(const D2RL::PluginContext*, void*) noexcept {
	NamesQueued.store(false);
	try {
		D2RL::UnitHandle   unit = D2RL::InvalidUnitHandle;
		D2RL::PlayerHandle who  = D2RL::InvalidPlayerHandle;
		if (Sv.units->getLocalPlayer(Sv.context, &unit) != D2RL::Units::Result::Success || Sv.units->toPlayerHandle(Sv.context, unit, &who) != D2RL::Units::Result::Success) return;
		std::vector<Named> list;
		(void)Sv.inventory->forEachInventoryItem(Sv.context, who, nullptr, CollectNamed, &list);
		for (const auto& merc : Mercs()) {
			D2RL::UnitHandle one = D2RL::InvalidUnitHandle;
			if (Sv.units->handleFromIdentity(Sv.context, &merc.identity, &one) == D2RL::Units::Result::Success) (void)Sv.inventory->forEachItemOfUnit(Sv.context, one, Itm::AllItemContainers, CollectNamed, &list, nullptr);
		}
		static std::vector<char> tip(16 * 1024);
		const auto               began = std::chrono::steady_clock::now();
		int                      read  = 0;
		for (const auto& item : list) {
			{
				std::lock_guard<std::mutex> guard(NameLock);
				if (const auto at = Names.find({item.id, item.code}); at != Names.end() && at->second.state == item.state) continue;
			}
			ShownText        now;
			char          text[400] {};
			std::uint32_t size = 0;
			if (Sv.items->getItemName(Sv.context, item.unit, text, sizeof(text), &size) != Itm::Result::Success) continue;
			now.name  = text;
			now.state = item.state;
			tip[0]    = 0;
			const auto r = Sv.items->getItemTooltipForUnit(Sv.context, item.unit, tip.data(), static_cast<std::uint32_t>(tip.size()), &size);
			if (r == Itm::Result::Success) now.tip = tip.data();
#ifdef SKORBIS_TEST
			std::string shown;
			for (const char c : now.tip) shown += c == '\n' ? std::string(" | ") : c == '\xEE' ? std::string("<") : static_cast<unsigned char>(c) == 0x81 || static_cast<unsigned char>(c) == 0xBE ? std::string() : std::string(1, c);
			Log("TEST tip " + std::to_string(static_cast<unsigned>(r)) + " " + std::to_string(now.tip.size()) + " bytes: " + shown);
#endif
			{
				std::lock_guard<std::mutex> guard(NameLock);
				Names[{item.id, item.code}] = std::move(now);
			}
			++read;
			if (std::chrono::steady_clock::now() - began > std::chrono::milliseconds(4)) break;   // the rest in the next look
		}
#ifdef SKORBIS_TEST
		if (read > 0) Log("TEST read " + std::to_string(read) + " of " + std::to_string(list.size()) + " in " + std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - began).count()) + " us");
#endif
	} catch (...) {
	}
}

void WordsFor(const Itm::ItemInfo& info, const std::string& same, Item& item) {
	std::lock_guard<std::mutex> guard(NameLock);
	if (const auto at = Names.find({info.runtimeId, info.code}); at != Names.end()) {
		item.name = at->second.name;
		item.tip  = at->second.tip;
	}
	if (!item.name.empty() && !item.tip.empty()) return;
	const auto old = OldWords.find(same);
	if (old == OldWords.end()) return;
	if (item.name.empty()) item.name = old->second.first;
	if (item.tip.empty()) item.tip = old->second.second;
}

// ---- every item of the player, as the game would save it ------------------------------------------------------------------------------------

struct Seen { Item item; std::string same; };   // same = the bytes that do not change between two games
struct Sight {
	std::vector<Seen> own, shared, special, mercs;   // special = the gem / rune / material pages; mercs = the extra ones, only looked at
	int               tabs = 0;                      // shared pages that are there now, 0 = the stash can not be read
	int               firstMercs = 0;
	std::uint32_t     refused = 0;
	std::int64_t      gold = -1;
};

struct Found { std::vector<Itm::ItemInfo> list; };
auto __cdecl Collect(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	try {
		if (item->socketParent == 0) static_cast<Found*>(user)->list.push_back(*item);
	} catch (...) {
		return D2RL::Inventory::IterationAction::Stop;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

auto Native(D2RL::UnitHandle unit) -> void* {
	void* found = nullptr;
	(void)Sv.units->withNativeUnit(Sv.context, unit, [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* u, void* user) noexcept { *static_cast<void**>(user) = u; }, &found);
	return found;
}

auto Make(void* game, void* owner, const Itm::ItemInfo& info, bool merc, Seen& out) -> bool {
	if (!SkItemBytes::WriteOneItem(Sv.context, game, owner, Native(info.unit), out.item.bytes)) return false;
	auto& f = out.item.facts;
	f.container = static_cast<std::uint32_t>(info.container); f.body = info.bodyLocation; f.x = info.x; f.y = info.y;
	if (!PlaceFits(out.item)) return false;
	f.code = info.code; f.classId = info.classId; f.quality = static_cast<std::uint32_t>(info.quality); f.generationSeed = info.generationSeed;
	f.quantity = static_cast<std::uint32_t>(info.quantity); f.sockets = info.socketCount; f.filled = info.socketedItemCount;
	f.width = info.width; f.height = info.height; f.graphic = info.graphic; f.flags = info.nativeFlags;
	f.page = info.inventoryPage; f.tab = static_cast<std::int32_t>(info.sharedStashPage);
	f.record = info.qualityRecordId >= 0 && (info.quality == Itm::Quality::Unique || info.quality == Itm::Quality::Set) ? static_cast<std::uint32_t>(info.qualityRecordId) + 1 : 0;
	f.merc = merc ? 1 : 0; f.version = SkItemBytes::SaveVersion;
	out.item.who = Name;
	out.same     = SkItemBytes::Comparable(out.item.bytes);
	WordsFor(info, out.same, out.item);
	return true;
}

auto SharedTabs(D2RL::UnitHandle player) -> int {
	int count = 0;
	for (; count < 1000; ++count) {
		Itm::ItemPlace place {};
		place.structSize = Itm::ItemPlaceSize;
		place.owner      = player;
		place.container  = Itm::ItemContainer::SharedStash;
		place.page       = static_cast<std::uint32_t>(count);
		D2RL::Inventory::ContainerInfo info {};
		info.structSize = D2RL::Inventory::ContainerInfoSize;
		if (Sv.inventory->getContainerInfo(Sv.context, &place, &info) != D2RL::Inventory::Result::Success) break;
	}
	return count;
}

auto IsExtraMerc(std::uint32_t unitId) -> bool {
	if (!AskedMerc) {
		AskedMerc = true;
		if (Comm != nullptr) {
			D2RL::PluginCommunication::AcquireServiceRequest request {};
			request.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
			request.providerPluginId = SkMercs::ProviderId;
			request.name             = SkMercs::ServiceName;
			request.minimumVersion   = SkMercs::Version;
			request.minimumTableSize = sizeof(SkMercs::Table);
			D2RL::PluginCommunication::AcquiredService got {};
			got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
			if (Comm->acquireService(Sv.context, &request, &got) == D2RL::PluginCommunication::Result::Success) MercApi = static_cast<const SkMercs::Table*>(got.table);
		}
	}
	return MercApi != nullptr && MercApi->isExtra(unitId);
}

auto Look(void* game, void* player, D2RL::UnitHandle unit, Sight& sight) -> bool {
	Found found;
	if (Sv.inventory->forEachInventoryItem(Sv.context, Player, nullptr, Collect, &found) != D2RL::Inventory::Result::Success) return false;
	sight.tabs = SharedTabs(unit);
	for (const auto& info : found.list) {
		switch (info.container) {
		case Itm::ItemContainer::Unknown: case Itm::ItemContainer::Trade: case Itm::ItemContainer::Ground: case Itm::ItemContainer::Socket: case Itm::ItemContainer::AdvancedStash: case Itm::ItemContainer::Vendor: continue;
		default: break;
		}
		Seen one;
		if (!Make(game, player, info, false, one)) {
			++sight.refused;
			continue;
		}
		if (info.container != Itm::ItemContainer::SharedStash) sight.own.push_back(std::move(one));
		else if (static_cast<std::int32_t>(info.sharedStashPage) >= 0) sight.shared.push_back(std::move(one));
		else sight.special.push_back(std::move(one));
	}
	const auto mercs = Mercs();
	for (const auto& merc : mercs) if (!IsExtraMerc(merc.identity.id)) ++sight.firstMercs;
	for (const auto& merc : mercs) {
		D2RL::UnitHandle handle = D2RL::InvalidUnitHandle;
		if (Sv.units->handleFromIdentity(Sv.context, &merc.identity, &handle) != D2RL::Units::Result::Success) continue;
		Found       gear;
		void* const native = Native(handle);
		(void)Sv.inventory->forEachItemOfUnit(Sv.context, handle, Itm::ContainerBit(Itm::ItemContainer::Equipment), Collect, &gear, nullptr);
		// two that nobody claims: another mod has several mercenaries and we can not know who saves them, so their gear is only looked at
		const bool ours = sight.firstMercs == 1 && !IsExtraMerc(merc.identity.id);
		for (const auto& info : gear.list) {
			Seen one;
			if (Make(game, native, info, true, one)) (ours ? sight.own : sight.mercs).push_back(std::move(one));
			else ++sight.refused;
		}
	}
	std::int32_t carried = 0, stash = 0;
	if (Sv.stats->readStat(Sv.context, unit, StatGold, 0, D2RL::Stats::ValueKind::Base, &carried) == D2RL::Stats::Result::Success
		&& Sv.stats->readStat(Sv.context, unit, StatGoldStash, 0, D2RL::Stats::ValueKind::Base, &stash) == D2RL::Stats::Result::Success) sight.gold = static_cast<std::int64_t>(carried) + stash;
	return true;
}

// ---- compare ----------------------------------------------------------------------------------------------------------------------------------

// Which of the old ones are not there any more. One item answers for one: first the same seed, then the same bytes, then the same kind of
// item in the same spot (a value inside may have changed: then it is there, not gone).
auto Missing(const std::vector<Item>& before, const std::vector<const Seen*>& now) -> std::vector<std::size_t> {
	std::vector<bool>        used(now.size(), false), found(before.size(), false);
	std::vector<std::string> same(before.size());
	for (std::size_t i = 0; i < before.size(); ++i) same[i] = SkItemBytes::Comparable(before[i].bytes);
	const auto match = [&](const auto& key, const auto& keyNow, const auto& skip) {
		std::unordered_multimap<std::string, std::size_t> index;
		for (std::size_t n = 0; n < now.size(); ++n) if (!used[n]) if (auto text = keyNow(*now[n]); !text.empty()) index.emplace(std::move(text), n);
		for (std::size_t i = 0; i < before.size(); ++i) {
			if (found[i] || skip(before[i])) continue;
			const std::string text = key(i);
			if (text.empty()) continue;
			if (const auto at = index.find(text); at != index.end()) {
				used[at->second] = true;
				found[i]         = true;
				index.erase(at);
			}
		}
	};
	const auto none = [](const Item&) { return false; };
	const auto seed = [](const Facts& f) { return f.generationSeed == 0 ? std::string() : std::to_string(f.code) + "/" + std::to_string(f.generationSeed); };
	const auto spot = [](const Facts& f) { return std::to_string(f.code) + "/" + std::to_string(f.container) + "/" + std::to_string(f.merc) + "/" + std::to_string(f.tab) + "/" + std::to_string(f.body) + "/" + std::to_string(f.x) + "/" + std::to_string(f.y); };
	match([&](std::size_t i) { return seed(before[i].facts); }, [&](const Seen& s) { return seed(s.item.facts); }, none);
	match([&](std::size_t i) { return same[i]; }, [&](const Seen& s) { return s.same; }, none);
	match([&](std::size_t i) { return spot(before[i].facts); }, [&](const Seen& s) { return spot(s.item.facts); }, none);
	std::vector<std::size_t> out;
	for (std::size_t i = 0; i < before.size(); ++i) if (!found[i]) out.push_back(i);
	return out;
}

struct CopyHead { std::uint32_t valid, chunks; std::uint64_t number; std::int64_t gold; };
static_assert(sizeof(CopyHead) == 24);

auto ReadCopy(CopyHead& head, std::vector<Item>& items) -> bool {
	std::string value, all;
	if (!CharRead("copy", value) || value.size() != sizeof(head)) return false;
	std::memcpy(&head, value.data(), sizeof(head));
	if (head.valid != 1) return false;
	for (std::uint32_t i = 0; i < head.chunks; ++i) {
		if (!CharRead("copy." + std::to_string(i), value)) return false;
		all += value;
	}
	return Unpack(all, items);
}

void CloseCopy() {   // "open": the character plays
	const CopyHead head {};
	std::string    value;
	Put(value, head);
	(void)CharWrite("copy", value);
}

auto Count(std::size_t n, const char* one, const char* many) -> std::string { return std::to_string(n) + " " + (n == 1 ? one : many); }

void Compare(void* game, void* player, D2RL::UnitHandle unit) {
	Sight sight;
	if (!Look(game, player, unit, sight)) {
		Now = Phase::Off;
		LastLook = "your items could not be read, no rescue in this game";
		Log(LastLook);
		return;
	}
	const std::string mode = Mode(), who = KeyName(Name), doneKey = "d." + mode + "." + who;

	// 1. what this character took out in his last game
	std::string value;
	Got.clear();
	if (!NewCharacter && CharRead("got", value)) for (std::size_t at = 0; at + 4 <= value.size(); at += 4) {
		std::uint32_t id = 0;
		std::memcpy(&id, value.data() + at, 4);
		Got.push_back(id);
	}
	Settle(Name, Got);
	Got.clear();
	CharRemove("got");

	std::vector<const Seen*> now;
	for (const auto* list : {&sight.own, &sight.shared, &sight.special, &sight.mercs}) for (const auto& one : *list) now.push_back(&one);

	// 2. the character's copy, 3. the shared stash's copy
	CopyHead          head {};
	std::vector<Item> before, all;
	std::string       note;
	bool              ownCopy = false;
	if (NewCharacter) note = "new character";
	else if (FileFlags != 0) note = (FileFlags & Data::CharacterDataNoFile) != 0 ? "first time with Safeguards" : "save and data file are not from the same moment (" + std::to_string(FileFlags) + "), nothing is compared";
	else if (!(ownCopy = ReadCopy(head, before))) note = "no closed copy";
	const std::size_t own = ownCopy ? before.size() : 0;
	if (ownCopy) all = before;

	Hidden.clear();
	const std::string stashKey = "s." + mode;
	std::string       closed;
	std::vector<Item> stash;
	const bool        stashCopy = sight.tabs > 0 && SharedRead(stashKey + ".ok", closed) && closed == "1" && SharedRead(stashKey, value) && Unpack(value, stash);
	if (stashCopy) for (auto& one : stash) {
		if (one.facts.tab >= sight.tabs) Hidden.push_back(std::move(one));
		else all.push_back(std::move(one));
	}

	{
		std::lock_guard<std::mutex> guard(NameLock);
		OldWords.clear();
		for (const auto* list : {&all, &Hidden}) for (const auto& one : *list) if (!one.name.empty()) OldWords[SkItemBytes::Comparable(one.bytes)] = {one.name, one.tip};
	}

	// brought in from this very copy already (the game ended without a save after that)
	std::set<std::uint32_t> done;
	if (ownCopy && SharedRead(doneKey, value) && value.size() >= 8 && std::memcmp(value.data(), &head.number, 8) == 0)
		for (std::size_t at = 8; at + 4 <= value.size(); at += 4) {
			std::uint32_t index = 0;
			std::memcpy(&index, value.data() + at, 4);
			done.insert(index);
		}

	// an item of the shared stash that another character has: not lost
	std::set<std::pair<std::uint32_t, std::uint32_t>> elsewhere;
	if (stashCopy) {
		std::vector<std::string> keys;
		const Data::Target       shared {Data::TargetSize, Data::Scope::Shared, 0, 0, 0};
		(void)Sv.data->forEachKey(Sv.context, &shared, [](const D2RL::PluginContext*, const char* key, std::uint32_t, void* user) noexcept -> bool {
			try {
				if (std::strncmp(key, "f.", 2) == 0) static_cast<std::vector<std::string>*>(user)->push_back(key);
			} catch (...) {
				return false;
			}
			return true;
		}, &keys);
		for (const auto& key : keys) {
			if (key == "f." + mode + "." + who || !SharedRead(key, value)) continue;
			for (std::size_t at = 0; at + 8 <= value.size(); at += 8) {
				std::pair<std::uint32_t, std::uint32_t> one;
				std::memcpy(&one.first, value.data() + at, 4);
				std::memcpy(&one.second, value.data() + at + 4, 4);
				elsewhere.insert(one);
			}
		}
	}

	std::vector<std::string> names;
	std::size_t              saved = 0, failed = 0;
	bool                     mercGone = false;
	for (const auto index : Missing(all, now)) {
		const auto& one = all[index];
		if (index < own && done.count(static_cast<std::uint32_t>(index)) != 0) continue;
		if (one.facts.merc != 0 && sight.firstMercs == 0) {
			mercGone = true;   // he is not here at all: say it, but his gear is still the game's only truth when he comes back
			Log("the mercenary is not here, his " + one.name + " was not brought into the vault: " + SkItemBytes::Hex(one.bytes));
			continue;
		}
		if (HasSeed(one.facts.code, one.facts.generationSeed)) {
			Log(WordsOf(one).name + " is gone, but it is in the vault already");
			continue;
		}
		if (index >= own && one.facts.generationSeed != 0 && elsewhere.count({one.facts.code, one.facts.generationSeed}) != 0) {
			Log(WordsOf(one).name + " is gone from the shared stash, but another character has it");
			continue;
		}
		if (Add(one) == 0) {
			++failed;
			continue;
		}
		++saved;
		if (index < own) done.insert(static_cast<std::uint32_t>(index));
		if (names.size() < 5) names.push_back(WordsOf(one).name);
	}
	std::int64_t gold = 0;
	constexpr std::uint32_t GoldDone = 0xFFFFFFFFU;
	if (ownCopy && head.gold >= 0 && sight.gold >= 0 && head.gold > sight.gold && done.count(GoldDone) == 0) {
		Item coins;
		coins.facts.code      = GoldCode;
		coins.facts.quantity  = static_cast<std::uint32_t>(head.gold - sight.gold);
		coins.facts.container = static_cast<std::uint32_t>(Itm::ItemContainer::PersonalStash);
		coins.name            = "Gold";
		coins.who             = Name;
		if (Add(coins) != 0) {
			gold = head.gold - sight.gold;
			done.insert(GoldDone);
		} else ++failed;
	}
	if (ownCopy && !done.empty()) {
		value.assign(reinterpret_cast<const char*>(&head.number), 8);
		for (const auto index : done) Put(value, index);
		(void)SharedWrite(doneKey, value);
	}
	// a piece could not be written into the vault: both copies stay closed, so the next start tries again
	if (failed == 0) {
		if (stashCopy) (void)SharedWrite(stashKey + ".ok", "0");
		CloseCopy();
	}
	Now = failed == 0 ? Phase::Running : Phase::Off;

	LastLook = Name + ": " + Count(own, "item", "items") + " in the last copy" + (note.empty() ? "" : " (" + note + ")") + ", shared stash " + (stashCopy ? Count(stash.size(), "item", "items") + " (" + std::to_string(Hidden.size()) + " on hidden pages)" : std::string("no closed copy"))
		+ ", here " + std::to_string(sight.own.size()) + " + " + std::to_string(sight.shared.size()) + " on " + std::to_string(sight.tabs) + " pages + " + std::to_string(sight.special.size()) + " + extra mercenaries " + std::to_string(sight.mercs.size())
		+ ", not readable " + std::to_string(sight.refused) + ", mercenary " + std::to_string(sight.firstMercs) + ", into the vault " + std::to_string(saved) + (gold > 0 ? " and " + std::to_string(gold) + " gold" : "") + (failed > 0 ? ", FAILED " + std::to_string(failed) : "");
	Log(LastLook);
	if (failed > 0) Tell("Safeguards: CAREFUL, " + Count(failed, "item", "items") + " the game could not keep can not be written into the vault. Leave the game and start it again, nothing is overwritten.");
	if (!NewCharacter && (FileFlags & (Data::CharacterDataSaveMismatch | Data::CharacterDataDamaged)) != 0)
		Tell("Safeguards: your save and its data file (.d2rlp) are not from the same moment, was an older save put back? So nothing is compared this time and nothing comes into the vault. Older saves are in Saved Games, Diablo II Resurrected, D2RLoader Backups.");
	if (mercGone) Tell("Safeguards: CAREFUL, your mercenary did not come with you. His gear is in your last save, see D2RLoader Backups.");
	if (saved > 0 || gold > 0) {
		std::string text;
		for (const auto& name : names) text += (text.empty() ? "" : ", ") + name;
		if (saved > names.size()) text += " and " + std::to_string(saved - names.size()) + " more";
		if (gold > 0) text += (text.empty() ? "" : ", ") + std::to_string(gold) + " gold";
		Tell("Safeguards: the game could not keep " + text + ". Safe in the vault now. Take it out there: Options > Controls > Skorbis > Safeguarded Items, or skvault open in the console.");
	}
}

void Leave(void* game, void* player, D2RL::UnitHandle unit) {
	Sight sight;
	if (!Look(game, player, unit, sight)) {
		Log("leaving: the items could not be read, no copy");
		return;
	}
	const std::string mode = Mode();
	std::vector<Item> list;
	std::string       seeds;
	for (const auto& one : sight.own) {
		list.push_back(one.item);
		if (one.item.facts.generationSeed == 0) continue;
		Put(seeds, one.item.facts.code);
		Put(seeds, one.item.facts.generationSeed);
	}
	std::string       all;
	std::uint32_t     chunks = 0;
	bool              ok     = false;
	for (const bool tips : {true, false}) {   // the loader keeps 1 MiB for a character: when it gets too much, the items without their tooltips
		all    = Pack(list, tips);
		chunks = static_cast<std::uint32_t>((all.size() + ChunkSize - 1) / ChunkSize);
		ok     = true;
		for (std::uint32_t i = 0; i < chunks && ok; ++i) ok = CharWrite("copy." + std::to_string(i), all.substr(i * ChunkSize, ChunkSize));
		if (ok) break;
	}
	std::string old;
	for (std::uint32_t i = chunks; CharRead("copy." + std::to_string(i), old); ++i) CharRemove("copy." + std::to_string(i));
	if (ok) {
		const CopyHead head {1, chunks, static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count()), sight.gold};
		std::string    value;
		Put(value, head);
		ok = CharWrite("copy", value);
	}
	(void)SharedWrite("f." + mode + "." + KeyName(Name), seeds);
	bool        stashOk = false;
	std::size_t shared  = 0;
	if (sight.tabs > 0) {
		std::vector<Item> stash;
		for (const auto& one : sight.shared) stash.push_back(one.item);
		for (const auto& one : Hidden) if (one.facts.tab >= sight.tabs) stash.push_back(one);
		shared  = stash.size();
		stashOk = (SharedWrite("s." + mode, Pack(stash)) || SharedWrite("s." + mode, Pack(stash, false))) && SharedWrite("s." + mode + ".ok", "1");
	}
	Log(Name + " leaves: copy of " + Count(list.size(), "item", "items") + ", " + std::to_string(all.size()) + " bytes" + (ok ? "" : " NOT WRITTEN") + ", gold " + std::to_string(sight.gold) + ", shared stash " + Count(shared, "item", "items") + " on "
		+ std::to_string(sight.tabs) + " pages" + (stashOk ? "" : " NOT WRITTEN") + ", not readable " + std::to_string(sight.refused) + ", mercenary " + std::to_string(sight.firstMercs));
}

// ---- when -------------------------------------------------------------------------------------------------------------------------------------

struct Step { bool leave; };

void __cdecl OnUnit(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* user) noexcept {
	try {
		D2RL::UnitHandle        unit = D2RL::InvalidUnitHandle;
		D2RL::Units::PlayerInfo info {};
		info.structSize = D2RL::Units::PlayerInfoSize;
		if (Sv.units->handleFromPlayer(Sv.context, Player, &unit) != D2RL::Units::Result::Success) return;
		const auto began = std::chrono::steady_clock::now();
		if (static_cast<const Step*>(user)->leave) Leave(game, player, unit);
		else {
			D2RL::Units::SessionInfo session {};
			session.structSize = D2RL::Units::SessionInfoSize;
			if (Sv.units->getPlayerInfo(Sv.context, unit, &info) != D2RL::Units::Result::Success || Sv.units->getSessionInfo(Sv.context, &session) != D2RL::Units::Result::Success) {
				Now = Phase::Off;
				Log("the character can not be read, no rescue in this game");
				return;
			}
			{
				std::lock_guard<std::mutex> guard(WhoLock);
				Name = info.name;
			}
			Open(((info.flags & D2RL::Units::PlayerHardcore) != 0 ? "hc" : "sc") + std::to_string(static_cast<unsigned>(session.bank)));
			Compare(game, player, unit);
		}
		Log("that took " + std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - began).count()) + " us");
	} catch (...) {
		Now = Phase::Off;
	}
}

void Run(bool leave) {
	Step step {leave};
	(void)Sv.units->withNativePlayer(Sv.context, Player, OnUnit, &step);
}

void __cdecl OnFrame(const D2RL::PluginContext*, const D2RL::Threads::HostFrameEvent*, void*) noexcept {
	try {
		if (Now == Phase::None || Now == Phase::Off) return;
		++Frames;
		if (Frames % 25 == 1 && !NamesQueued.exchange(true) && Sv.threads->runOnUiThread(Sv.context, ReadNames, nullptr) != D2RL::Threads::Result::Success) NamesQueued.store(false);
		if (Now != Phase::Waiting || Frames < WaitFrames) return;
		if (Trying) {   // the last try never came to its end
			Now = Phase::Off;
			Log("the look at the start failed, nothing is compared or written in this game");
			return;
		}
		Trying = true;
		Run(false);
		Trying = false;
	} catch (...) {
	}
}

bool HaveData = false;
void ChatWaits();

void __cdecl OnGameStarted(const D2RL::PluginContext*, const Life::HostGameEvent*, void*) noexcept {
	Now      = Phase::None;
	HaveData = false;
	Trying   = false;
	try {
		std::lock_guard<std::mutex> guard(NameLock);
		Names.clear();
		OldWords.clear();
	} catch (...) {
	}
}

void __cdecl OnData(const D2RL::PluginContext*, const Data::CharacterDataEvent* event, void*) noexcept {
	if (HaveData) return;   // a guest joins: the first one of a game is the player at this computer
	HaveData     = true;
	Player       = event->player;
	FileFlags    = event->flags;
	NewCharacter = false;
}

void __cdecl OnPlayer(const D2RL::PluginContext*, const Life::HostPlayerEvent* event, void*) noexcept {
	try {
		if (!HaveData || event->player != Player) return;
		if (event->kind == Life::HostEventKind::PlayerJoined) ChatWaits();
		if (event->kind == Life::HostEventKind::PlayerLoaded) NewCharacter = (event->flags & Life::HostPlayerNewCharacter) != 0;
		if (event->kind == Life::HostEventKind::PlayerJoined && Now == Phase::None) {
			Frames = 0;
			Now    = Phase::Waiting;
		}
		if (event->kind != Life::HostEventKind::PlayerLeaving) return;
		if (Now == Phase::Running) Run(true);   // the save comes right after this
		Now      = Phase::None;
		HaveData = false;
	} catch (...) {
	}
}

// ---- chat lines: the game clears the chat while a character enters, so a line from the first seconds waits ---------------------------------------

using Clock = std::chrono::steady_clock;
std::mutex               ChatLock;
std::vector<std::string> Lines;
Clock::time_point        Asked {};                       // not before this
bool                     Pumping = false;

void ChatWaits() {
	std::lock_guard<std::mutex> guard(ChatLock);
	Asked = Clock::now() + std::chrono::seconds(6);
}

void __cdecl PumpChat(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<std::string> now;
		{
			std::lock_guard<std::mutex> guard(ChatLock);
			if (Clock::now() < Asked && Sv.threads->runOnUiThread(Sv.context, PumpChat, nullptr) == D2RL::Threads::Result::Success) return;
			now.swap(Lines);
			Pumping = false;
		}
		for (std::string text : now) while (!text.empty()) {   // a line has at most 255 bytes
			std::size_t cut = text.size() > 240 ? text.rfind(' ', 240) : text.size();
			if (cut == std::string::npos || cut == 0) cut = (std::min)(text.size(), std::size_t {240});
			(void)Chat->postLocalLine(Sv.context, text.substr(0, cut).c_str());
			const auto next = text.find_first_not_of(' ', cut);
			text.erase(0, next == std::string::npos ? text.size() : next);
		}
	} catch (...) {
	}
}

// ---- console ------------------------------------------------------------------------------------------------------------------------------------

void Say(const std::string& text) {
	Sv.context->WriteConsoleMessage(text.c_str());
	Sv.context->LogInfo(text.c_str());
}

auto Command(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	try {
		const std::string words = command->argsLength > 0 ? std::string(command->args, command->argsLength) : std::string();
		if (words.rfind("take ", 0) == 0) {
			TakeOut(static_cast<std::uint32_t>(std::strtoul(words.c_str() + 5, nullptr, 10)));
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (words == "open") {
			VaultWindowToggle();
			return D2RL::ConsoleCommandResult::Handled;
		}
		Say("Skorbis Safeguards vault, " + Status());
		const auto list = List();
		for (const auto& one : list) {
			const auto& f = one.item.facts;
			Say("  " + std::to_string(one.id) + "  " + WordsOf(one.item).name + "  -  " + PlaceText(f) + ", " + one.item.who);
		}
		Say(list.empty() ? "  The vault is empty." : "  The window: skvault open. Take one out: skvault take <number>");
	} catch (...) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	return D2RL::ConsoleCommandResult::Handled;
}

}  // namespace

void Log(const std::string& text) { Sv.context->LogInfo(("Vault: " + text).c_str()); }

void Tell(const std::string& text) {
	Sv.context->LogInfo(text.c_str());
	if (Chat == nullptr) return;
	std::lock_guard<std::mutex> guard(ChatLock);
	Lines.push_back(text);
	if (!Pumping) Pumping = Sv.threads->runOnUiThread(Sv.context, PumpChat, nullptr) == D2RL::Threads::Result::Success;
}

auto PlaceText(const Facts& f) -> std::string {
	const std::string at = " " + std::to_string(f.x + 1) + "," + std::to_string(f.y + 1);
	if (f.code == GoldCode) return "gold";
	if (f.merc != 0) return "worn by the mercenary";
	switch (static_cast<Itm::ItemContainer>(f.container)) {
	case Itm::ItemContainer::Equipment:     return "worn";
	case Itm::ItemContainer::Cursor:        return "in the hand";
	case Itm::ItemContainer::Belt:          return "belt";
	case Itm::ItemContainer::Inventory:     return "inventory" + at;
	case Itm::ItemContainer::Cube:          return "cube" + at;
	case Itm::ItemContainer::PersonalStash: return "stash" + at;
	case Itm::ItemContainer::SharedStash:   return "shared page " + std::to_string(f.tab + 1) + at;
	case Itm::ItemContainer::CustomPage:    return "a plugin's page" + at;
	default:                                return "other place" + at;
	}
}

// The bytes must say what the loader said about the place, else this game writes items in a way we do not know: hands off.
auto PlaceFits(const Item& item) -> bool {
	SkItemBytes::Place place;
	const auto&        f = item.facts;
	if (!SkItemBytes::ReadPlace(SkItemBytes::WithoutOwner(item.bytes), place)) return false;
	switch (static_cast<Itm::ItemContainer>(f.container)) {
	case Itm::ItemContainer::Inventory: case Itm::ItemContainer::Cube: case Itm::ItemContainer::PersonalStash: case Itm::ItemContainer::SharedStash:
		return place.mode == SkItemBytes::ModeStored && place.x == f.x && place.y == f.y;
	case Itm::ItemContainer::CustomPage: return place.mode == SkItemBytes::ModeStored && place.x == f.x && place.y == f.y && place.page == SkItemBytes::PagePlugin;
	case Itm::ItemContainer::Equipment:  return place.mode == SkItemBytes::ModeWorn && place.body == f.body;
	default:                             return true;
	}
}

auto WordsOf(const Item& item) -> Words {
	const auto plain = [](std::string text) {
		while (!text.empty() && (text.back() == ' ' || text.back() == '\r')) text.pop_back();
		if (!text.empty() && text.back() == ')') {   // "(99)": the item level, an option of the loader
			const auto at = text.rfind(" (");
			if (at != std::string::npos && at + 3 < text.size() && std::all_of(text.begin() + static_cast<std::ptrdiff_t>(at) + 2, text.end() - 1, [](char c) { return c >= '0' && c <= '9'; })) text.resize(at);
		}
		return text;
	};
	Words out;
	if (item.facts.code == GoldCode) {
		out.name = std::to_string(item.facts.quantity) + " gold";
	} else if (item.name.empty()) {
		char code[5] {};
		std::memcpy(code, &item.facts.code, 4);
		out.name = std::string("Item ") + code;
	} else if (const auto cut = item.name.rfind('\n'); cut != std::string::npos) {   // the game writes from the bottom up: base, then name
		out.name = plain(item.name.substr(cut + 1));
		out.base = plain(item.name.substr(0, item.name.find('\n')));
	} else out.name = plain(item.name);
	return out;
}

auto Running() noexcept -> bool { return Now == Phase::Running; }

auto Who() -> std::string {
	std::lock_guard<std::mutex> guard(WhoLock);
	return Name;
}

void Taken(std::uint32_t id) {
	Got.push_back(id);
	std::string value;
	for (const auto one : Got) Put(value, one);
	(void)CharWrite("got", value);
}

auto Status() -> std::string {
	if (!Ready) return "OFF: " + WhyNot;
	const auto mode = Mode();
	return (mode.empty() ? std::string("no character yet") : (mode.rfind("hc", 0) == 0 ? "hardcore, " : "softcore, ") + Count(List().size(), "entry", "entries")) + ". Last look: " + LastLook;
}

}  // namespace Vault

void VaultInit(const D2RL::PluginContext* context) noexcept {
	using namespace Vault;
	using Query = D2RL::ServiceQueryResult;
	Sv.context = context;
	Sv.threads = threads;
	try {
		const D2RL::LifecycleService* lifecycle = nullptr;
		if (context->QueryService(&Sv.data) != Query::Success || !D2RL::HasPluginDataServiceField(Sv.data, D2RL::PluginDataServiceRequiredSize)
			|| context->QueryService(&Sv.units) != Query::Success || !D2RL::HasUnitServiceField(Sv.units, D2RL::UnitServiceWithNativeUnitFieldEnd)
			|| context->QueryService(&Sv.inventory) != Query::Success || !D2RL::HasInventoryServiceField(Sv.inventory, D2RL::InventoryServicePlacesFieldEnd)
			|| context->QueryService(&Sv.items) != Query::Success || !D2RL::HasItemServiceField(Sv.items, D2RL::ItemServiceSize)
			|| context->QueryService(&Sv.stats) != Query::Success || !D2RL::HasStatServiceField(Sv.stats, D2RL::StatServiceSize)
			|| !D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd)
			|| context->QueryService(&lifecycle) != Query::Success || !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRegisterUnitAppearedListenerFieldEnd)) WhyNot = "this D2RLoader can not store data for a character (1.4.2 or newer)";
		else WhyNot = SkItemBytes::Check(context);
		if (WhyNot.empty()) {
			if (context->QueryService(&Chat) != Query::Success) Chat = nullptr;
			if (context->QueryService(&Comm) != Query::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
			Data::CharacterDataListener       data {};
			Data::CharacterDataListenerHandle dataHandle = 0;
			data.structSize = Data::CharacterDataListenerSize;
			data.callback   = OnData;
			Life::ListenerHandle   handle = 0;
			Life::HostGameListener started {};
			started.structSize = Life::HostGameListenerSize;
			started.events     = Life::HostEventBit(Life::HostEventKind::HostGameStarted);
			started.callback   = OnGameStarted;
			Life::HostPlayerListener player {};
			player.structSize = Life::HostPlayerListenerSize;
			player.events     = Life::HostEventBit(Life::HostEventKind::PlayerLoaded) | Life::HostEventBit(Life::HostEventKind::PlayerJoined) | Life::HostEventBit(Life::HostEventKind::PlayerLeaving);
			player.callback   = OnPlayer;
			D2RL::Threads::HostFrameCallbackRegistration frame {};
			D2RL::Threads::CallbackHandle                frameHandle = 0;
			frame.structSize  = D2RL::Threads::HostFrameCallbackRegistrationSize;
			frame.everyFrames = 1;
			frame.priority    = -100;   // after the Merc Bundle
			frame.callback    = OnFrame;
			const auto a = Sv.data->registerCharacterDataListener(context, &data, &dataHandle);
			const auto b = lifecycle->registerHostGameListener(context, &started, &handle);
			const auto c = lifecycle->registerHostPlayerListener(context, &player, &handle);
			const auto d = threads->registerHostFrameCallback(context, &frame, &frameHandle);
			Ready = a == Data::Result::Success && b == Life::Result::Success && c == Life::Result::Success && d == D2RL::Threads::Result::Success;
			if (!Ready) WhyNot = "the loader did not take the listeners (" + std::to_string(static_cast<unsigned>(a)) + " " + std::to_string(static_cast<unsigned>(b)) + " " + std::to_string(static_cast<unsigned>(c)) + " " + std::to_string(static_cast<unsigned>(d)) + ")";
		}
		(void)context->RegisterConsoleCommand("skvault", Command, "Skorbis Safeguards: items the game could not keep. skvault = the list, skvault open = the window, skvault take <number> = one into your inventory.");
		context->LogInfo(("Vault: " + std::string(Ready ? "ready" : "OFF: " + WhyNot) + " (console: skvault).").c_str());
	} catch (...) {
		Ready = false;
	}
}
