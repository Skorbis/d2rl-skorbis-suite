// Skorbis Safeguards Bundle - the automatic rescue (see vault.h).
//
//   a character leaves    a copy of every item (worn, inventory, belt, cube, stash, own pages of a plugin, the mercenary's) goes into the character's
//                         own data file, which the loader saves together with the character; a copy of the shared stash into the shared data
//   a character comes     the copies are compared with what the game loaded. What is gone was deleted by the game (its place, its item type or its
//                         mod is missing now) and comes into the vault
// Safety:
//   - while a game runs both copies count as "open": after a crash nothing is compared, so an item that was sold or moved never comes twice
//   - the character's copy counts only when the loader says that save and data file are from the same moment
//   - somebody played without this bundle after the copy was made (the time inside the save tells): then the vault can not know why an item is gone.
//     Nothing comes in by itself, the player is asked: see "was somebody here without us" and "Not sure"
//   - what was already brought into the vault from a copy is remembered in the same file as the vault: the same copy never gives an item twice
//   - hidden pages of the shared stash (fewer pages set in the loader) stay in the stash file, so they are no loss and are left alone
//   - the Iron Golem's item has its own rules, see "the Iron Golem" below
//   - the Merc Bundle keeps its extra mercenaries and their gear itself; only the one the game saves is ours
//   - the gear of a dead mercenary can not always be read when the character leaves: see "the mercenary's gear" below
//   - an item that is there but can not be read is there: it never counts as lost
//   - what the Armory put into the vault (vault_in.h) is no loss: an old copy can still have it. Those entries are looked at first, see "worn gear from Equip"

#include "game_call.h"
#include "iron_golem_api.h"
#include "merc_list_api.h"
#include "sk_item_bytes.h"
#include "stash_pages.h"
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
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace Vault {

auto SaveTime(const std::string& who) -> std::int64_t;   // seconds since 1970, 0 = there is no such save, -1 = not known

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
std::vector<std::uint32_t> GotBefore;                   // taken out in his last game: stays in his data until the vault without them is on the disk
int                        GotAt = 0;                   // the frame at which it goes, 0 = gone
struct HiddenItem { Item item; bool old = false; };   // old = from a copy that could not be trusted: ask when its page is there again
std::vector<HiddenItem>    Hidden;                      // of the last shared copy: on pages that are hidden now
std::uint64_t              NotLookedAt = 0;             // "copy.old" of the save: this copy was there already in a game that never compared it
int                        CloseAt = 0;                 // the frame at which the character's copy is opened, 0 = it is
std::string                LastLook = "no game yet";
std::vector<std::uint32_t> Ins;                         // "in" of his data: numbers of what Equip put into the vault, as long as the vault does not know that he was saved without it
bool                       InsKnown = false;            // his data could be read

auto CharacterOf() -> Data::Target { return {Data::TargetSize, Data::Scope::Character, 0, 0, Player}; }

auto CharGet(const std::string& key, std::string& value) -> Data::Result {
	const Data::Target who  = CharacterOf();
	std::uint32_t      size = 0;
	value.clear();
	const auto r = Sv.data->getData(Sv.context, &who, key.c_str(), nullptr, 0, &size);
	if (r != Data::Result::BufferTooSmall && r != Data::Result::Success) return r;
	value.resize(size);
	return size == 0 ? Data::Result::Success : Sv.data->getData(Sv.context, &who, key.c_str(), value.data(), size, &size);
}
auto CharRead(const std::string& key, std::string& value) -> bool { return CharGet(key, value) == Data::Result::Success; }
// a list of numbers; false = nobody knows, and that is not "no numbers"
auto CharNumbers(const std::string& key, std::vector<std::uint32_t>& out) -> bool {
	std::string value;
	out.clear();
	const auto r = CharGet(key, value);
	for (std::size_t at = 0; r == Data::Result::Success && at + 4 <= value.size(); at += 4) {
		std::uint32_t id = 0;
		std::memcpy(&id, value.data() + at, 4);
		out.push_back(id);
	}
	return r == Data::Result::Success || r == Data::Result::NotFound;
}

auto CharWrite(const std::string& key, const std::string& value) -> bool {
	const Data::Target who = CharacterOf();
	const auto         r   = Sv.data->setData(Sv.context, &who, key.c_str(), value.data(), static_cast<std::uint32_t>(value.size()));
	if (r != Data::Result::Success) Log("could not write " + key + " for the character, result " + std::to_string(static_cast<unsigned>(r)) + ", " + std::to_string(value.size()) + " bytes");
	return r == Data::Result::Success;
}

auto CharRemove(const std::string& key) -> bool {        // true = it is not there any more
	const Data::Target who = CharacterOf();
	const auto         r   = Sv.data->removeData(Sv.context, &who, key.c_str());
	return r == Data::Result::Success || r == Data::Result::NotFound;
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

constexpr std::uint32_t GolemClass = 291;                // MonStats row of the Iron Golem; the game's own save code asks for the same number
const SkGolem::Table*   GolemApi   = nullptr;           // the switch of the QoL Bundle
auto KeepGolems() -> bool { return GolemApi != nullptr && GolemApi->wanted(); }

// the Iron Golems the player's side sees, for the names of their items only: whose they are the loader can not say (its owner is empty for a golem)
void SeenGolems(std::vector<D2RL::Units::UnitInfo>& out) {
	D2RL::Units::UnitQuery query {};
	query.structSize = D2RL::Units::UnitQuerySize;
	query.kindMask   = D2RL::Units::KindMonster;
	query.classId    = GolemClass;
	(void)Sv.units->forEachUnit(Sv.context, &query, [](const D2RL::PluginContext*, const D2RL::Units::UnitInfo* info, void* user) noexcept -> D2RL::Units::Visit {
		try {
			static_cast<std::vector<D2RL::Units::UnitInfo>*>(user)->push_back(*info);
		} catch (...) {
			return D2RL::Units::Visit::Stop;
		}
		return D2RL::Units::Visit::Continue;
	}, &out, nullptr);
}

// items on the ground near the player: a golem is made of one of them, and later nobody can read its name any more
void NearItems(D2RL::UnitHandle player, std::vector<Named>& list) {
	std::vector<D2RL::Units::UnitInfo> found;
	D2RL::Units::UnitQuery             query {};
	query.structSize = D2RL::Units::UnitQuerySize;
	query.kindMask   = D2RL::Units::KindItem;
	query.classId    = D2RL::Units::InvalidUnitId;
	query.center     = player;
	query.radius     = 40;
	(void)Sv.units->forEachUnit(Sv.context, &query, [](const D2RL::PluginContext*, const D2RL::Units::UnitInfo* info, void* user) noexcept -> D2RL::Units::Visit {
		try {
			static_cast<std::vector<D2RL::Units::UnitInfo>*>(user)->push_back(*info);
		} catch (...) {
			return D2RL::Units::Visit::Stop;
		}
		return D2RL::Units::Visit::Continue;
	}, &found, nullptr);
	for (const auto& one : found) {
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		Itm::ItemInfo    info {};
		info.structSize = Itm::ItemInfoSize;
		if (Sv.units->handleFromIdentity(Sv.context, &one.identity, &unit) != D2RL::Units::Result::Success || Sv.items->getItemInfoForUnit(Sv.context, unit, &info) != Itm::Result::Success) continue;
		if (info.container == Itm::ItemContainer::Ground && info.socketParent == 0) list.push_back({info.runtimeId, info.code, unit, StateOf(info)});
	}
}

void __cdecl ReadNames(const D2RL::PluginContext*, void*) noexcept {
	NamesQueued.store(false);
	try {
		D2RL::UnitHandle   unit = D2RL::InvalidUnitHandle;
		D2RL::PlayerHandle who  = D2RL::InvalidPlayerHandle;
		if (Sv.units->getLocalPlayer(Sv.context, &unit) != D2RL::Units::Result::Success || Sv.units->toPlayerHandle(Sv.context, unit, &who) != D2RL::Units::Result::Success) return;
		std::vector<Named> list;
		// The shared stash can have thousands of items: once a second only until all of them are read, then every ten seconds. What he puts in there
		// was carried by him before, so it is read already.
		static bool         stashLeft = true;
		static unsigned     looks     = 0;
		{
			std::lock_guard<std::mutex> guard(NameLock);
			stashLeft = stashLeft || Names.empty();   // a new game: nothing is read yet
		}
		const bool          withStash = stashLeft || ++looks % 10 == 0;
		const D2RL::Inventory::ItemFilter which {D2RL::Inventory::ItemFilterSize, 0, withStash ? Itm::AllItemContainers : Itm::AllItemContainers & ~Itm::ContainerBit(Itm::ItemContainer::SharedStash), 0};
		(void)Sv.inventory->forEachInventoryItem(Sv.context, who, &which, CollectNamed, &list);
		for (const auto& merc : Mercs()) {
			D2RL::UnitHandle one = D2RL::InvalidUnitHandle;
			if (Sv.units->handleFromIdentity(Sv.context, &merc.identity, &one) == D2RL::Units::Result::Success) (void)Sv.inventory->forEachItemOfUnit(Sv.context, one, Itm::AllItemContainers, CollectNamed, &list, nullptr);
		}
		if (KeepGolems()) {
			NearItems(unit, list);
			std::vector<D2RL::Units::UnitInfo> golems;
			SeenGolems(golems);
			for (const auto& golem : golems) {
				D2RL::UnitHandle one = D2RL::InvalidUnitHandle;
				if (Sv.units->handleFromIdentity(Sv.context, &golem.identity, &one) == D2RL::Units::Result::Success) (void)Sv.inventory->forEachItemOfUnit(Sv.context, one, Itm::AllItemContainers, CollectNamed, &list, nullptr);
			}
		}
		static std::vector<char> tip(16 * 1024);
		const auto               began = std::chrono::steady_clock::now();
		int                      read  = 0;
		if (withStash) stashLeft = false;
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
			if (std::chrono::steady_clock::now() - began > std::chrono::milliseconds(4)) {   // the rest in the next look
				stashLeft = stashLeft || withStash;
				break;
			}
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

enum class Fault { None, NoUnit, Refused, OtherPlace };   // the loader does not give us the item; the game writes nothing; its bytes say another place
struct Seen { Item item; std::string same; Fault fault = Fault::None; };   // same = the bytes that do not change between two games
struct Sight {
	std::vector<Seen> own, shared, special, mercs;   // special = the gem / rune / material pages; mercs = the extra ones, only looked at
	std::vector<Seen> blind;                         // there, but not readable: only what the loader says about them, no bytes
	std::vector<Seen> corpse;                        // on his corpse, readable or not. Only for the entries of Equip
	bool              corpseBlind = false;           // he has a corpse and nobody knows what is on it
	std::map<std::uint32_t, std::uint32_t> piles;    // code -> how many lie on the stash's pages for gems, runes and materials; 0 is written down too
	bool              pilesKnown = false;
	int               tabs = 0;                      // shared pages that are there now, 0 = the stash can not be read
	int               firstMercs = 0;
	std::uint32_t     refused = 0, standIns = 0;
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

auto Make(void* game, void* owner, const Itm::ItemInfo& info, bool merc, Seen& out, bool golem = false) -> bool {
	auto& f = out.item.facts;
	f.container = static_cast<std::uint32_t>(info.container); f.body = info.bodyLocation; f.x = info.x; f.y = info.y;
	if (golem) { f.container = FromGolem; f.body = f.x = f.y = 0; }
	f.code = info.code; f.classId = info.classId; f.quality = static_cast<std::uint32_t>(info.quality); f.generationSeed = info.generationSeed;
	f.quantity = static_cast<std::uint32_t>(info.quantity); f.sockets = info.socketCount; f.filled = info.socketedItemCount;
	f.width = info.width; f.height = info.height; f.graphic = info.graphic; f.flags = info.nativeFlags;
	f.page = golem ? -1 : info.inventoryPage; f.tab = static_cast<std::int32_t>(info.sharedStashPage);
	f.record = info.qualityRecordId >= 0 && (info.quality == Itm::Quality::Unique || info.quality == Itm::Quality::Set) ? static_cast<std::uint32_t>(info.qualityRecordId) + 1 : 0;
	f.merc = merc ? 1 : 0; f.version = SkItemBytes::SaveVersion;
	out.item.who = Name;
	void* const item = Native(info.unit);
	out.fault = item == nullptr ? Fault::NoUnit : !SkItemBytes::WriteOneItem(Sv.context, game, owner, item, out.item.bytes) ? Fault::Refused : !PlaceFits(out.item) ? Fault::OtherPlace : Fault::None;
	if (out.fault != Fault::None) return false;
	out.same     = SkItemBytes::Comparable(out.item.bytes);
	WordsFor(info, out.same, out.item);
	return true;
}

auto SharedTabs(D2RL::UnitHandle player) -> int {
	return StashPages::Count([&](int page) {
		Itm::ItemPlace place {};
		place.structSize = Itm::ItemPlaceSize;
		place.owner      = player;
		place.container  = Itm::ItemContainer::SharedStash;
		place.page       = static_cast<std::uint32_t>(page);
		D2RL::Inventory::ContainerInfo info {};
		info.structSize = D2RL::Inventory::ContainerInfoSize;
		return Sv.inventory->getContainerInfo(Sv.context, &place, &info) == D2RL::Inventory::Result::Success;
	});
}

auto MercService() -> const SkMercs::Table* {
	if (!AskedMerc) {
		AskedMerc = true;
		if (Comm != nullptr) {
			D2RL::PluginCommunication::AcquireServiceRequest request {};
			request.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
			request.providerPluginId = SkMercs::ProviderId;
			request.name             = SkMercs::ServiceName;
			request.minimumVersion   = SkMercs::Version;
			request.minimumTableSize = SkMercs::FirstSize;
			D2RL::PluginCommunication::AcquiredService got {};
			got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
			if (Comm->acquireService(Sv.context, &request, &got) == D2RL::PluginCommunication::Result::Success) MercApi = static_cast<const SkMercs::Table*>(got.table);
		}
	}
	return MercApi;
}
auto IsExtraMerc(std::uint32_t unitId) -> bool { return MercService() != nullptr && MercApi->isExtra(unitId); }

// ---- the Merc Bundle was taken out: what it keeps can be seen nowhere then, so we say it. We can not read its data: the last time it was there it told us how many --------

constexpr const char* MercsKey = "mercs";                  // of the character: how many extra ones, pieces of gear, 1 = the game's own one is an Act 4 mercenary
struct MercNote { std::uint32_t extra = 0, pieces = 0, act4 = 0; };

auto MercBundleThere() -> bool {
#ifdef _WIN32
	return MercService() != nullptr || GetModuleHandleW(L"d2rl-skorbis-merc-bundle.dll") != nullptr;
#else
	return MercService() != nullptr;
#endif
}
auto OwnMercAct() -> std::uint32_t {                      // of the one the game saves, 0 = none
	for (const auto& merc : Mercs()) {
		D2RL::UnitHandle         unit = D2RL::InvalidUnitHandle;
		D2RL::Units::MonsterInfo info {};
		info.structSize = D2RL::Units::MonsterInfoSize;
		if (!IsExtraMerc(merc.identity.id) && Sv.units->handleFromIdentity(Sv.context, &merc.identity, &unit) == D2RL::Units::Result::Success
			&& Sv.units->getMonsterInfo(Sv.context, unit, &info) == D2RL::Units::Result::Success) return info.hirelingAct;
	}
	return 0;
}
void NoteMercs() {
	const auto* const api = MercService();
	MercNote          now, old;
	if (api == nullptr || api->size < sizeof(SkMercs::Table)) return;   // an older one does not say it
	now.extra = api->kept(&now.pieces);
	if (now.extra == SkMercs::NotKnown) return;
	if (OwnMercAct() == 4) now.act4 = 1;
	std::string value, written;
	Put(written, now);
	if (CharRead(MercsKey, value) ? value == written : now.extra == 0 && now.act4 == 0) return;
	(void)CharWrite(MercsKey, written);
}
void TellStoredMercs() {
	static std::set<std::string> told;                       // once for each character until the game is started again
	std::string                  value, text;
	MercNote                     note;
	if (NewCharacter || MercBundleThere() || !CharRead(MercsKey, value) || value.size() < sizeof(note)) return;
	std::memcpy(&note, value.data(), sizeof(note));
	const bool wolf = note.act4 != 0 && OwnMercAct() == 3;   // still him, not one who was hired since
	if (note.extra == 1) text = std::string("your extra mercenary is stored") + (note.pieces > 0 ? ", with all gear," : "") + " until the Skorbis Merc Bundle is back";
	if (note.extra > 1) text = "your " + std::to_string(note.extra) + " extra mercenaries are stored" + (note.pieces > 0 ? ", with all their gear," : "") + " until the Skorbis Merc Bundle is back";
	if (wolf) text += text.empty() ? "your Act 4 mercenary is an Iron Wolf until the Skorbis Merc Bundle is back" : ". Your Act 4 mercenary is an Iron Wolf until then";
	if (text.empty() || !told.insert(Mode() + Name).second) return;
	Tell("Safeguards: " + text + ".");
}

// Not readable, but there. Without its bytes it goes into no copy; at the start it says that the item of the last copy is not gone.
void NotReadable(const Itm::ItemInfo& info, Seen one, Sight& sight, const std::string& more = {}) {
	if (++sight.refused <= 8) Log("not readable: class " + std::to_string(info.classId) + ", container " + std::to_string(static_cast<unsigned>(info.container)) + " at " + std::to_string(info.x) + "," + std::to_string(info.y) + " body " + std::to_string(info.bodyLocation)
		+ ", " + (one.fault == Fault::NoUnit ? std::string("the loader does not give the item") : one.fault == Fault::Refused ? "the game wrote nothing, flags " + std::to_string(info.nativeFlags) : "its bytes say another place: " + SkItemBytes::Hex(one.item.bytes)) + more);
	one.item.bytes.clear();
	one.same.clear();
	sight.blind.push_back(std::move(one));
}

// ---- the mercenary's gear ----
//
// Seen in several games: the mercenary is dead, the character leaves outside town, and nothing of the mercenary's gear can be read in that moment. In town, or
// with a living one, all of it can. The game's save has the gear all the same, so only our copy would miss it. The loader still lists the gear and says
// what each piece is, so two things help:
//   - the game's writer does not look at the owner at all: when the loader does not give us the mercenary himself, the player stands for him
//   - what was read of each piece while the game ran stands in. Only when the loader lists the piece on the same mercenary right now, and it is the same
//     one in every point that is not wear: number in this game, kind, seed, quality, sockets, marks, slot. Its last durability can be a moment old.
// Never for a piece with the mark the game saves no item with (Named). A piece that stands in lies on the mercenary when the save is written, so it is in
// the save, or the game has lost it: it can not come twice.

struct Piece { std::uint32_t merc = 0; Seen seen; };
std::map<std::uint32_t, Piece> Gear;                    // number of the item in this game -> as it was read last
constexpr int                  GearFrames = 50;         // two seconds
long long                      GearSlowest = 0;         // microseconds, for the log

auto SamePiece(const Facts& a, const Facts& b) -> bool {
	constexpr std::uint32_t marks = Itm::ItemFlagIdentified | Itm::ItemFlagSocketed | Itm::ItemFlagEthereal | Itm::ItemFlagPersonalized | Itm::ItemFlagRuneword;
	return a.code == b.code && a.classId == b.classId && a.generationSeed == b.generationSeed && a.quality == b.quality && a.record == b.record && a.sockets == b.sockets && a.filled == b.filled
		&& a.container == b.container && a.body == b.body && ((a.flags ^ b.flags) & marks) == 0;
}

void LookAtMerc(void* game, void* player, const D2RL::Units::UnitInfo& merc, std::vector<Seen>& to, Sight& sight, bool quiet) {
	D2RL::UnitHandle handle = D2RL::InvalidUnitHandle;
	if (Sv.units->handleFromIdentity(Sv.context, &merc.identity, &handle) != D2RL::Units::Result::Success) return;
	Found       gear;
	void* const native = Native(handle);
	const auto  listed = Sv.inventory->forEachItemOfUnit(Sv.context, handle, Itm::ContainerBit(Itm::ItemContainer::Equipment), Collect, &gear, nullptr);
	std::string more;
	if (!quiet) more = ", mercenary " + std::to_string(merc.identity.id) + ((merc.flags & D2RL::Units::UnitDeadOrDying) != 0 ? " dead" : " alive") + ", area " + std::to_string(merc.levelId) + (native == nullptr ? ", the loader does not give him either" : "");
	std::set<std::uint32_t> worn;
	for (const auto& info : gear.list) {
		Seen one;
		worn.insert(info.runtimeId);
		if (Make(game, native != nullptr ? native : player, info, true, one)) {
			Gear[info.runtimeId] = {merc.identity.id, one};
			to.push_back(std::move(one));
			continue;
		}
		const auto last = Gear.find(info.runtimeId);
		const bool same = last != Gear.end() && last->second.merc == merc.identity.id && SamePiece(last->second.seen.item.facts, one.item.facts);
		if (!same && last != Gear.end()) Gear.erase(last);
		if (same && one.fault != Fault::OtherPlace && (info.nativeFlags & Itm::ItemFlagNamed) == 0) {
			Seen before = last->second.seen;
			if (before.item.name.empty() || before.item.tip.empty()) WordsFor(info, before.same, before.item);
			if (++sight.standIns == 1 && !quiet) Log(std::string("the gear of the mercenary is taken as it was read before: ") + (one.fault == Fault::NoUnit ? "the loader does not give the items" : "the game wrote nothing, flags " + std::to_string(info.nativeFlags)) + more);
			to.push_back(std::move(before));
		} else if (!quiet) NotReadable(info, std::move(one), sight, more);
	}
	if (listed == D2RL::Inventory::Result::Success) std::erase_if(Gear, [&](const auto& one) { return one.second.merc == merc.identity.id && worn.count(one.first) == 0; });
	if (!quiet && native == nullptr && !gear.list.empty()) Log("the gear of the mercenary was read without him" + more);
}

void __cdecl OnGear(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void*) noexcept {
	try {
		const auto        began = std::chrono::steady_clock::now();
		Sight             none;
		std::vector<Seen> all;
		for (const auto& merc : Mercs()) LookAtMerc(game, player, merc, all, none, true);
		GearSlowest = (std::max)(GearSlowest, static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - began).count()));
	} catch (...) {
	}
}

// "special" has one item for every kind that can lie on the stash's own pages, also when none is there; how many there are only this service says.
void ReadPiles(D2RL::UnitHandle unit, Sight& sight) {
	if (sight.special.empty() || !D2RL::HasInventoryServiceField(Sv.inventory, D2RL::InventoryServiceAdvancedStashFieldEnd)) return;
	std::map<std::uint32_t, std::uint32_t> classes;         // class -> how many, this season's page and the last one's
	sight.pilesKnown = Sv.inventory->forEachAdvancedStashEntry(Sv.context, unit, [](const D2RL::PluginContext*, const D2RL::Inventory::AdvancedStashEntry* entry, void* user) noexcept -> D2RL::Inventory::IterationAction {
		try {
			(*static_cast<std::map<std::uint32_t, std::uint32_t>*>(user))[entry->classId] += entry->count;
		} catch (...) {
			return D2RL::Inventory::IterationAction::Stop;
		}
		return D2RL::Inventory::IterationAction::Continue;
	}, &classes, nullptr) == D2RL::Inventory::Result::Success;
	if (!sight.pilesKnown) return;
	for (const auto& one : sight.special) {
		const auto at = classes.find(one.item.facts.classId);
		sight.piles[one.item.facts.code] = at == classes.end() ? 0 : at->second;
	}
}

// His corpse is a player unit with the state "player body" (States.txt 7); a query without SkipPlayerHelpers finds it, on the host's side.
constexpr std::uint32_t BodyState = 7;
void Corpses(D2RL::UnitHandle me, std::vector<D2RL::UnitHandle>& bodies, bool& unsure) {
	std::vector<D2RL::Units::UnitInfo> all;
	D2RL::Units::UnitQuery             query {};
	query.structSize = D2RL::Units::UnitQuerySize;
	query.kindMask   = D2RL::Units::KindPlayer;
	query.classId    = D2RL::Units::InvalidUnitId;
	if (Sv.units->forEachUnit(Sv.context, &query, [](const D2RL::PluginContext*, const D2RL::Units::UnitInfo* info, void* user) noexcept -> D2RL::Units::Visit {
		try {
			static_cast<std::vector<D2RL::Units::UnitInfo>*>(user)->push_back(*info);
		} catch (...) {
			return D2RL::Units::Visit::Stop;
		}
		return D2RL::Units::Visit::Continue;
	}, &all, nullptr) != D2RL::Units::Result::Success) unsure = true;
	for (const auto& one : all) {
		D2RL::UnitHandle        unit = D2RL::InvalidUnitHandle;
		D2RL::Units::PlayerInfo who {};
		bool                    body = false;
		who.structSize = D2RL::Units::PlayerInfoSize;
		if (Sv.units->handleFromIdentity(Sv.context, &one.identity, &unit) != D2RL::Units::Result::Success || Sv.stats->hasState(Sv.context, unit, BodyState, &body) != D2RL::Stats::Result::Success) {
			unsure = true;
			continue;
		}
		if (unit == me || !body) continue;
		if (Sv.units->getPlayerInfo(Sv.context, unit, &who) == D2RL::Units::Result::Success && who.name[0] != 0 && Name != who.name) continue;   // another player's
		bodies.push_back(unit);
	}
}

void LookAtCorpses(void* game, void* player, D2RL::UnitHandle me, Sight& sight) {
	std::vector<D2RL::UnitHandle> bodies;
	Corpses(me, bodies, sight.corpseBlind);
	for (const auto body : bodies) {
		Found found;
		if (Sv.inventory->forEachItemOfUnit(Sv.context, body, Itm::AllItemContainers, Collect, &found, nullptr) != D2RL::Inventory::Result::Success || found.list.empty()) sight.corpseBlind = true;
		for (const auto& info : found.list) {
			Seen one;
			if (!Make(game, player, info, false, one)) {
				one.item.bytes.clear();
				one.same.clear();
			}
			sight.corpse.push_back(std::move(one));
		}
	}
	if (!bodies.empty() || sight.corpseBlind) Log("corpses of " + Name + ": " + std::to_string(bodies.size()) + ", " + std::to_string(sight.corpse.size()) + " items on them" + (sight.corpseBlind ? ", NOT all readable" : ""));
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
			NotReadable(info, std::move(one), sight);
			continue;
		}
		if (info.container != Itm::ItemContainer::SharedStash) sight.own.push_back(std::move(one));
		else if (static_cast<std::int32_t>(info.sharedStashPage) >= 0) sight.shared.push_back(std::move(one));
		else sight.special.push_back(std::move(one));
	}
	ReadPiles(unit, sight);
	LookAtCorpses(game, player, unit, sight);
	const auto mercs = Mercs();
	for (const auto& merc : mercs) if (!IsExtraMerc(merc.identity.id)) ++sight.firstMercs;
	for (const auto& merc : mercs) {
		// two that nobody claims: another mod has several mercenaries and we can not know who saves them, so their gear is only looked at
		const bool ours = sight.firstMercs == 1 && !IsExtraMerc(merc.identity.id);
		LookAtMerc(game, player, merc, ours ? sight.own : sight.mercs, sight, false);
	}
	std::int32_t carried = 0, stash = 0;
	if (Sv.stats->readStat(Sv.context, unit, StatGold, 0, D2RL::Stats::ValueKind::Base, &carried) == D2RL::Stats::Result::Success
		&& Sv.stats->readStat(Sv.context, unit, StatGoldStash, 0, D2RL::Stats::ValueKind::Base, &stash) == D2RL::Stats::Result::Success) sight.gold = static_cast<std::int64_t>(carried) + stash;
	return true;
}

// ---- compare ----------------------------------------------------------------------------------------------------------------------------------

// The front of an item's bytes (as Comparable gives them): what it is and the 16 bytes that are only its own. Durability, quantity and stats come behind
// that and may change. Measured on 670 items of real saves: two different ones share 21 bytes at most, the same one with another durability 32 or more.
// A name written on the item stands before the own bytes and makes the front longer.
auto Front(const std::string& same) -> std::string {
	const bool named = same.size() > 3 && (same[3] & 1) != 0;   // bit 24 of the marks: personalized
	return same.substr(0, named ? 44 : 28);
}

// for an item without a seed: what it is, not which one
auto Kind(const Facts& f) -> std::string { return f.generationSeed != 0 ? std::string() : std::to_string(f.code) + "/" + std::to_string(f.quality); }

// Which of the old ones are not there any more. One item answers for one: first the same seed, then the same bytes, then the same front, then the same
// kind of item in the same spot (a value inside may have changed: then it is there, not gone).
// "later" (as long as before, or empty) says whose turn it is: 0 the entries of a copy that can be trusted, 1 the ones that are not sure, 2 what is done
// already. An item that came back out of the vault may stand in a newer copy as well: that entry gets it, not the one that is done.
auto Missing(const std::vector<Item>& before, const std::vector<const Seen*>& now, const std::vector<int>& later = {}) -> std::vector<std::size_t> {
	std::vector<bool>        used(now.size(), false), found(before.size(), false);
	std::vector<std::string> same(before.size());
	for (std::size_t i = 0; i < before.size(); ++i) same[i] = SkItemBytes::Comparable(before[i].bytes);
	const auto match = [&](const auto& key, const auto& keyNow, const auto& other) {
		std::unordered_multimap<std::string, std::size_t> index;
		for (std::size_t n = 0; n < now.size(); ++n) if (!used[n]) if (auto text = keyNow(*now[n]); !text.empty()) index.emplace(std::move(text), n);
		for (const int pass : {0, 1, 2}) for (std::size_t i = 0; i < before.size(); ++i) {
			if (found[i] || (later.empty() ? 0 : later[i]) != pass) continue;
			const std::string text = key(i);
			if (text.empty()) continue;
			for (auto [at, end] = index.equal_range(text); at != end; ++at) {
				if (other(i, *now[at->second])) continue;
				used[at->second] = true;
				found[i]         = true;
				index.erase(at);
				break;
			}
		}
	};
	const auto none = [](std::size_t, const Seen&) { return false; };
	// In the same spot, but for sure another item: in a game without us he can have put a new rune where the old one lay. The own bytes stand at the
	// same place only when nothing before them changed: the marks and what is in the sockets.
	const auto another = [&](std::size_t i, const Seen& s) {
		const Facts& a = before[i].facts, & b = s.item.facts;
		if (later.empty() || later[i] == 0 || !Numbered(before[i]) || !Numbered(s.item)) return false;
		if (a.generationSeed != 0 && b.generationSeed != 0) return a.generationSeed != b.generationSeed;
		return same[i].compare(0, 4, s.same, 0, 4) == 0 && a.filled == b.filled && Front(same[i]) != Front(s.same);
	};
	const auto seed = [](const Facts& f) { return f.generationSeed == 0 ? std::string() : std::to_string(f.code) + "/" + std::to_string(f.generationSeed); };
	const auto spot = [](const Facts& f) { return std::to_string(f.code) + "/" + std::to_string(f.container) + "/" + std::to_string(f.merc) + "/" + std::to_string(f.tab) + "/" + std::to_string(f.body) + "/" + std::to_string(f.x) + "/" + std::to_string(f.y); };
	match([&](std::size_t i) { return seed(before[i].facts); }, [&](const Seen& s) { return seed(s.item.facts); }, none);
	match([&](std::size_t i) { return same[i]; }, [&](const Seen& s) { return s.same; }, none);
	match([&](std::size_t i) { return before[i].facts.generationSeed == 0 && Numbered(before[i]) ? Front(same[i]) : std::string(); }, [&](const Seen& s) { return s.item.facts.generationSeed == 0 && Numbered(s.item) ? Front(s.same) : std::string(); }, none);
	match([&](std::size_t i) { return spot(before[i].facts); }, [&](const Seen& s) { return spot(s.item.facts); }, another);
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

auto WriteGot() -> bool {
	std::string value;
	for (const auto* list : {&GotBefore, &Got}) for (const auto one : *list) Put(value, one);
	return value.empty() ? CharRemove("got") : CharWrite("got", value);
}

void CloseCopy() {   // "open": the character plays
	const CopyHead head {};
	std::string    value;
	Put(value, head);
	(void)CharWrite("copy", value);
}

// ---- was somebody here without us? ------------------------------------------------------------------------------------------------------------------
//
// A game without this bundle knows nothing of our copies: the game saves, the loader writes the data file again with the checksum of the new save and
// keeps our part as it is. So "from the same moment" is true, but the copy is old, and what was sold, used or moved since then would look lost.
// The save itself tells: it holds the time it was written, and our copy is made right before that. Both within a few seconds = nobody else was here.
//   the character's copy     its time is CopyHead::number, compared with the time in his own save
//   the shared stash's copy  its time and more is in "w.<mode>". It is old when the save of the one who left last has another time, or when any other
//                            character of this folder was saved after it. Hardcore and softcore have a stash each, so only the same kind counts, and a
//                            game WITH this bundle in another mode is known by "t.<character>"
//   no time, not readable    not sure either
// Never the date of the file: copying changes it, and the game writes the file again when the character comes into a game.

constexpr std::int64_t Second = 10'000'000, Room = 3 * Second;   // 100 ns. The save has whole seconds and is written up to a moment after the copy
static_assert(std::chrono::system_clock::period::num == 1 && std::chrono::system_clock::period::den == Second);

struct SaveHead { std::string name; std::int64_t time = -1; bool known = false, hardcore = false, over = false; };   // time: seconds since 1970, -1 = not readable; over = dead for ever
std::vector<SaveHead> Saves;                             // of the folder, before the game wrote anything in this game

auto Low(std::string text) -> std::string {              // file names: big and small letters are the same
	for (char& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
	return text;
}
auto NameCrc(const std::string& name) -> std::uint32_t {
	const std::string low = Low(name);
	return SkItemBytes::Crc32(low.data(), low.size());
}

// The first bytes of a save: mark, version (4), the byte with "hardcore" and "died" (20; a softcore character who died once has that too), the time it was written (32). The loader's extended saves ("RD" in the
// version) have the same places. false = not a save this game could have written.
auto ReadHead(const std::filesystem::path& file, SaveHead& head) -> bool {
	std::ifstream in(file, std::ios::binary);
	if (!in) return true;                                // there, but nobody may read it: not known
	unsigned char bytes[36] {};
	in.read(reinterpret_cast<char*>(bytes), sizeof(bytes));
	std::uint32_t mark = 0, version = 0, time = 0;
	std::memcpy(&mark, bytes, 4);
	std::memcpy(&version, bytes + 4, 4);
	std::memcpy(&time, bytes + 32, 4);
	if (in.gcount() != sizeof(bytes) || mark != 0xAA55AA55U || (version < SkItemBytes::SaveVersion)) return false;
	head.known    = true;
	head.hardcore = (bytes[20] & 4) != 0;
	head.over     = (bytes[20] & 12) == 12;
	head.time     = time > 1'500'000'000U ? static_cast<std::int64_t>(time) : -1;
	return true;
}

auto U8(const std::string& text) -> std::filesystem::path { return std::u8string(text.begin(), text.end()); }

// Where the characters lie: the loader knows it, also when a mod has another folder than its name. "" = not known
auto SaveFolder() -> std::filesystem::path {
	const auto* const api = Sv.context->GetApi();
	if (D2RL::HasPluginApiField(api, D2RL::PluginApiGetStoragePathFieldEnd)) {
		std::uint32_t size = 0;
		if (api->getStoragePath(Sv.context, D2RL::Storage::Kind::SaveFolder, nullptr, 0, &size) == D2RL::Storage::Result::BufferTooSmall && size > 1 && size < 32'768) {
			std::wstring path(size, L'\0');
			if (api->getStoragePath(Sv.context, D2RL::Storage::Kind::SaveFolder, path.data(), size, &size) == D2RL::Storage::Result::Success) return std::filesystem::path(path.c_str());
		}
	}
#ifdef _WIN32
	PWSTR                 saved = nullptr;
	std::filesystem::path base;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_SavedGames, 0, nullptr, &saved)) && saved != nullptr) base = saved;
	if (saved != nullptr) CoTaskMemFree(saved);
	const char* const mod = Sv.context->activeMod;
	if (!base.empty() && mod != nullptr && mod[0] != 0) return base / L"Diablo II Resurrected" / L"mods" / U8(mod);
#endif
	return {};
}

auto ReadSaves() -> std::vector<SaveHead> {
	std::vector<SaveHead> out;
	try {
		const auto folder = SaveFolder();
		if (folder.empty()) return out;
		std::error_code none;
		for (std::filesystem::directory_iterator at(folder, none), end; !none && at != end; at.increment(none)) {
			if (Low(at->path().extension().string()) != ".d2s") continue;
			SaveHead   head;
			const auto name = at->path().stem().u8string();
			head.name.assign(name.begin(), name.end());
			if (ReadHead(at->path(), head)) out.push_back(std::move(head));
		}
	} catch (...) {
	}
	return out;
}

auto TimeText(std::int64_t ticks) -> std::string {       // for the log
	const std::time_t seconds = ticks / Second;
	std::tm           parts {};
	char              text[40] {};
	if (ticks <= 0 || gmtime_s(&parts, &seconds) != 0 || std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &parts) == 0) return "not known";
	return std::string(text) + "." + std::to_string(ticks % Second / (Second / 10)) + " UTC";
}
auto WhyText(Why why) -> const char* {
	switch (why) {
	case Why::Sure:      return "SURE, nobody played without Safeguards";
	case Why::Played:    return "NOT SURE, played without Safeguards after the copy";
	case Why::NoTime:    return "NOT SURE, a time is not known";
	case Why::Guest:     return "NOT SURE, he was a guest in another game after the copy";
	case Why::Equip:     return "NOT SURE, put in by Equip";
	case Why::OtherTime: return "NOT SURE, the save is older than the copy (another save or another clock)";
	default:             return "NOT SURE, the last game did not get to compare this copy";
	}
}
auto Compared(std::int64_t save, std::uint64_t copied) -> Why {
	if (save < 0 || copied == 0) return Why::NoTime;
	const std::int64_t later = save * Second - static_cast<std::int64_t>(copied);
	return later > Room ? Why::Played : later < -Room ? Why::OtherTime : Why::Sure;
}

// "c.<character>": when he was last seen as a guest in somebody else's game (100 ns since 1970). His save is written there without our copy, so the copy
// is old then too, but nobody played without this bundle.
auto GuestAfter(const std::string& who, std::uint64_t copied) -> bool {
	std::string   value;
	std::uint64_t seen = 0;
	if (!SharedRead("c." + KeyName(who), value) || value.size() != 8) return false;
	std::memcpy(&seen, value.data(), 8);
	return seen > copied;
}

auto JudgeOwn(const CopyHead& head) -> Why {
	const auto         at   = std::find_if(Saves.begin(), Saves.end(), [](const SaveHead& s) { return Low(s.name) == Low(Name); });
	const std::int64_t save = at == Saves.end() ? -1 : at->time;
	Why                why  = NotLookedAt == head.number ? Why::NotLooked : Compared(save, head.number);
	if (why == Why::Played && GuestAfter(Name, head.number)) why = Why::Guest;
	Log("copy of " + Name + ": made " + TimeText(static_cast<std::int64_t>(head.number)) + ", his save " + (save < 0 ? std::string("not readable") : TimeText(save * Second)) + " -> " + WhyText(why));
	return why;
}

// "w.<mode>": when and by whom the shared stash's copy was made, which of its items were not sure already, and the times of all other saves then.
// It belongs to exactly one copy (checksum): an older version of this bundle writes the copy without it.
struct StashNote { std::uint64_t number = 0; std::string who; std::set<std::uint32_t> old; std::map<std::uint32_t, std::uint32_t> saves; };

auto WriteStashNote(const std::string& mode, const std::string& stash, const StashNote& note) -> bool {
	std::string value;
	Put(value, std::uint32_t {1});
	Put(value, note.number);
	Put(value, SkItemBytes::Crc32(stash.data(), stash.size()));
	Put(value, static_cast<std::uint32_t>(note.who.size()));
	value += note.who;
	Put(value, static_cast<std::uint32_t>(note.old.size()));
	for (const auto one : note.old) Put(value, one);
	Put(value, static_cast<std::uint32_t>(note.saves.size()));
	for (const auto& [name, time] : note.saves) {
		Put(value, name);
		Put(value, time);
	}
	return SharedWrite("w." + mode, value);
}

auto ReadStashNote(const std::string& mode, const std::string& stash, StashNote& note) -> bool {
	std::string value;
	std::size_t at = 0;
	const auto  take = [&](auto& to) {
		if (value.size() - at < sizeof(to)) return false;
		std::memcpy(&to, value.data() + at, sizeof(to));
		at += sizeof(to);
		return true;
	};
	std::uint32_t form = 0, crc = 0, count = 0;
	note = {};
	if (!SharedRead("w." + mode, value) || !take(form) || form != 1 || !take(note.number) || !take(crc) || crc != SkItemBytes::Crc32(stash.data(), stash.size()) || !take(count) || count > value.size() - at) return false;
	note.who = value.substr(at, count);
	at += count;
	if (!take(count)) return false;
	for (std::uint32_t i = 0, one = 0; i < count; ++i) {
		if (!take(one)) return false;
		note.old.insert(one);
	}
	if (!take(count)) return false;
	for (std::uint32_t i = 0, name = 0, time = 0; i < count; ++i) {
		if (!take(name) || !take(time)) return false;
		note.saves[name] = time;
	}
	return true;
}

// "t.<character>": his last game with this bundle, when he left and in which mode
struct LastGame { std::uint64_t left = 0; std::string mode; };
auto LastGameOf(const std::string& key) -> LastGame {
	std::string value;
	LastGame    out;
	if (!SharedRead("t." + key, value) || value.size() < 8) return out;
	std::memcpy(&out.left, value.data(), 8);
	out.mode = value.substr(8);
	return out;
}

auto JudgeStash(const std::string& mode, bool noted, const StashNote& note) -> Why {
	Why         why  = noted ? Why::Sure : Why::NoTime;
	std::string who;
	bool        last = false;
	if (noted) for (const auto& save : Saves) {
		if (save.known && save.hardcore != (mode.rfind("hc", 0) == 0)) continue;
		Why now = Why::Sure;
		if (Low(save.name) == Low(note.who)) {
			last = true;
			now  = Compared(save.time, note.number);
		} else if (save.time < 0) now = Why::NoTime;
		else {
			// later than the copy, or later than he was at that moment (the clock of the computer was set back)
			const auto then = note.saves.find(NameCrc(save.name));
			if (save.time * Second > static_cast<std::int64_t>(note.number) + Room || (then != note.saves.end() && save.time > static_cast<std::int64_t>(then->second))) {
				const auto game = LastGameOf(KeyName(save.name));
				if (game.mode.empty() || game.mode == mode || Compared(save.time, game.left) != Why::Sure) now = Why::Played;
			}
		}
		if (now == Why::Played && GuestAfter(save.name, note.number)) now = Why::Guest;
		if (now == Why::Sure || (why == Why::Played && now != Why::Played)) continue;
		why = now;
		who = save.name + ", save " + (save.time < 0 ? std::string("not readable") : TimeText(save.time * Second));
	}
	// one who was there then has no save any more: before he was deleted he can have played without us
	if (noted && why == Why::Sure) for (const auto& [name, time] : note.saves) {
		if (std::any_of(Saves.begin(), Saves.end(), [&](const SaveHead& s) { return NameCrc(s.name) == name; })) continue;
		why = Why::NoTime;
		who = "a character is gone since then";
		break;
	}
	if (noted && !last && why == Why::Sure) {
		why = Why::NoTime;
		who = note.who + ", no save there";
	}
	Log("copy of the shared stash: made " + TimeText(static_cast<std::int64_t>(note.number)) + (noted ? " by " + note.who : std::string(", nobody wrote down when")) + ", " + std::to_string(Saves.size()) + " saves in the folder" + (who.empty() ? "" : " (" + who + ")") + " -> " + WhyText(why));
	return why;
}

auto Count(std::size_t n, const char* one, const char* many) -> std::string { return std::to_string(n) + " " + (n == 1 ? one : many); }

// ---- the Iron Golem ------------------------------------------------------------------------------------------------------------------------------
//
// The item a golem is made of lies in the golem's own inventory. When the golem is gone, the game deletes it; with the switch of the QoL Bundle on
// it comes into the vault instead. Gone = dead, or not in the game any more, while the character still plays: killed, unsummoned, another golem
// in its place, the player died.
//   Save and Exit     the golem lives on in the save, so nothing goes into the vault. The game does not save it for a character without the skill
//                     (a golem from an item's charges): "golem" in the character's own data says what lived at the moment of the save, and what is
//                     not there at the next start comes into the vault then.
//   after a crash     the save can still have the golem, or the item as it was before. "g.<mode>.<character>" in the shared data lists what came
//                     from his golems: at his next start each one he has himself is dropped from the vault. Until his game was saved nobody else can
//                     take it out.

struct Tracked { D2RL::Lifecycle::UnitIdentity golem {}; std::uint32_t runtimeId = 0; bool known = false; int tries = 0, missing = 0, wait = 0; Seen seen; };
struct Brought { std::uint32_t id, left; };               // left = when he left the game after that (seconds since 1970), 0 = not yet
std::vector<Tracked> Mine;                               // his living golems
std::vector<Item>    OldGolems;                          // "golem" of the last save

// The one place we ask "which golem is his": unit* (game, player, pet type, 1), the first pet of that type, a dying one too. The game's save code
// (0x534F60) asks exactly this, so we never see another golem than the one it writes. No service of the SDK names the owner of a golem.
constexpr std::uint64_t PetRva     = 0x4FF1A0;
constexpr std::uint8_t  PetBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x4C, 0x8B, 0xF1, 0x49, 0x63, 0xF8};
using PetFn = D2RL::Native::Unit*(__fastcall*)(void* game, void* player, int type, int dyingToo);
PetFn                PetOf    = nullptr;
constexpr int        PetGolem = 3;

struct HisGolem { bool there = false, dying = false; D2RL::Lifecycle::UnitIdentity unit {}; };
auto GolemOf(void* game, void* player) -> HisGolem {
	HisGolem              out;
	D2RL::UnitHandle      handle = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo info {};
	info.structSize = D2RL::Units::UnitInfoSize;
	const D2RL::Native::Unit* const unit = PetOf != nullptr ? PetOf(game, player, PetGolem, 1) : nullptr;
	if (unit == nullptr || Sv.units->handleFromNative(Sv.context, unit, &handle) != D2RL::Units::Result::Success || Sv.units->getUnitInfo(Sv.context, handle, &info) != D2RL::Units::Result::Success || info.identity.classId != GolemClass) return out;
	out.there = true;
	out.dying = (info.flags & D2RL::Units::UnitDeadOrDying) != 0;
	out.unit  = info.identity;
	return out;
}

constexpr int        GolemGone = 10;                     // frames nobody finds it: then it is gone, not on the way to another area

auto GolemKey(const std::string& who) -> std::string { return "g." + Mode() + "." + KeyName(who); }

auto ReadBrought(const std::string& key) -> std::vector<Brought> {
	std::string          value;
	std::vector<Brought> out;
	if (SharedRead(key, value)) for (std::size_t at = 0; at + sizeof(Brought) <= value.size(); at += sizeof(Brought)) {
		Brought one {};
		std::memcpy(&one, value.data() + at, sizeof(one));
		out.push_back(one);
	}
	return out;
}

auto WriteBrought(const std::vector<Brought>& list) -> bool {
	std::string value;
	for (const auto& one : list) Put(value, one);
	if (!value.empty()) return SharedWrite(GolemKey(Name), value);
	SharedRemove(GolemKey(Name));
	return true;
}

// The loader writes the vault at most 5 seconds later, the character with every save: until the vault is on the disk for sure his own data keeps what came in.
// Is it in the vault at his next start, it does not come a second time.
struct Fresh { Item item; int at; };
std::vector<Fresh>   JustIn;
constexpr int        FreshFrames = 10 * 25;

// what lives now, into the character's own data: the loader saves it together with the character, also when the game saves by itself
void KeepAlive() {
	std::vector<Item> list;
	for (const auto& one : JustIn) list.push_back(one.item);
	for (const auto& one : Mine) if (one.known) list.push_back(one.seen.item);
	std::string old;
	if (list.empty()) {
		if (CharRead("golem", old)) CharRemove("golem");
		return;
	}
	std::string value = Pack(list);
	if (value.size() > ChunkSize) value = Pack(list, false);
	if (!CharRead("golem", old) || old != value) (void)CharWrite("golem", value);
}

auto BringGolem(Item item) -> bool {
	const std::string name = WordsOf(item).name;
	if (HasItem(item)) {
		Log("the golem's " + name + " is in the vault already");
		return true;
	}
	const auto id = Add(item);
	if (id == 0) return false;
	auto list = ReadBrought(GolemKey(Name));
	list.push_back({id, 0});
	(void)WriteBrought(list);
	JustIn.push_back({item, Frames});
	Tell("Iron Golem: " + name + " is in the vault now.");
	return true;
}

void ReadGolem(void* game, void* player, Tracked& one) {
	D2RL::UnitHandle golem = D2RL::InvalidUnitHandle;
	Found            found;
	++one.tries;
	if (Sv.units->handleFromIdentity(Sv.context, &one.golem, &golem) != D2RL::Units::Result::Success) return;
	const auto r = Sv.inventory->forEachItemOfUnit(Sv.context, golem, Itm::AllItemContainers, Collect, &found, nullptr);
	one.known    = !found.list.empty() && Make(game, player, found.list.front(), false, one.seen, true);
	if (one.known) {
		one.runtimeId = found.list.front().runtimeId;
		Log("Iron Golem " + std::to_string(one.golem.id) + " is made of " + WordsOf(one.seen.item).name + ", seed " + std::to_string(one.seen.item.facts.generationSeed) + ", item " + std::to_string(one.runtimeId) + ", container "
			+ std::to_string(static_cast<unsigned>(found.list.front().container)) + ", " + SkItemBytes::Hex(one.seen.item.bytes));
	} else if (one.tries == 25) Log("Iron Golem " + std::to_string(one.golem.id) + ": no item found, list result " + std::to_string(static_cast<unsigned>(r)) + ", " + std::to_string(found.list.size()) + " items");
}

struct GolemStep { bool now; };                          // now = the character leaves: do not wait

void LookAtGolems(void* game, void* player, bool now) {
	bool changed = false;
	if (const auto his = GolemOf(game, player); his.there && !his.dying && std::none_of(Mine.begin(), Mine.end(), [&](const Tracked& t) { return t.golem.id == his.unit.id; })) {
		Tracked one;
		one.golem = his.unit;
		Mine.push_back(std::move(one));
	}
	for (auto at = Mine.begin(); at != Mine.end();) {
		D2RL::UnitHandle      unit = D2RL::InvalidUnitHandle;
		D2RL::Units::UnitInfo info {};
		info.structSize = D2RL::Units::UnitInfoSize;
		auto found = at->golem.type == D2RL::Lifecycle::UnitType::Invalid ? D2RL::Units::Result::NotFound : Sv.units->handleFromIdentity(Sv.context, &at->golem, &unit);
		if (found == D2RL::Units::Result::Success) found = Sv.units->getUnitInfo(Sv.context, unit, &info);
		if (found != D2RL::Units::Result::Success && found != D2RL::Units::Result::NotFound) {   // not readable is not gone
			++at;
			continue;
		}
		const bool dead = found == D2RL::Units::Result::Success && (info.flags & D2RL::Units::UnitDeadOrDying) != 0;
		if (found == D2RL::Units::Result::Success && !dead) {
			at->missing = 0;
			if (!at->known && at->tries < 25) {
				ReadGolem(game, player, *at);
				changed = changed || at->known;
			}
			++at;
			continue;
		}
		++at->missing;
		if (!dead && !now && at->missing < GolemGone) {
			++at;
			continue;
		}
		if (at->wait > 0 && !now) {                          // the vault could not be written a moment ago
			--at->wait;
			++at;
			continue;
		}
		Log("Iron Golem " + std::to_string(at->golem.id) + (dead ? " is dead" : " is gone") + (at->known ? "" : ", its item was never read"));
		if (at->known) {
			if (at->seen.item.name.empty() || at->seen.item.tip.empty()) {
				Itm::ItemInfo words {};
				words.runtimeId = at->runtimeId;
				words.code      = at->seen.item.facts.code;
				WordsFor(words, at->seen.same, at->seen.item);
			}
			if (!BringGolem(at->seen.item)) {              // the vault can not be written: it stays in the list, so in the character's data too
				at->wait = 250;
				Tell("Safeguards: CAREFUL, the item of your Iron Golem can not be written into the vault. It is tried again.");
				++at;
				continue;
			}
		}
		at      = Mine.erase(at);
		changed = true;
	}
	if (changed) KeepAlive();
}

void __cdecl OnGolems(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* user) noexcept {
	try {
		LookAtGolems(game, player, static_cast<const GolemStep*>(user)->now);
	} catch (...) {
	}
}

void WatchGolems() {
	if (std::erase_if(JustIn, [](const Fresh& one) { return Frames - one.at >= FreshFrames; }) != 0) KeepAlive();
	if (!KeepGolems()) {
		if (Mine.empty()) return;
		Mine.clear();                                      // switched off in the middle of a game: as the game does it
		KeepAlive();
		return;
	}
	GolemStep step {false};
	(void)Sv.units->withNativePlayer(Sv.context, Player, OnGolems, &step);
}

// 1. the golem that came with the save, 2. what the vault has of his golems and he has himself, 3. a golem the game did not save
void __cdecl AskForGolems(const D2RL::PluginContext*, void*) noexcept {
	if (Comm == nullptr || GolemApi != nullptr) return;
	D2RL::PluginCommunication::AcquireServiceRequest request {};
	request.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	request.providerPluginId = SkGolem::ProviderId;
	request.name             = SkGolem::ServiceName;
	request.minimumVersion   = SkGolem::Version;
	request.minimumTableSize = sizeof(SkGolem::Table);
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (Comm->acquireService(Sv.context, &request, &got) != D2RL::PluginCommunication::Result::Success || got.table == nullptr) return;
	const auto* const api   = static_cast<const SkGolem::Table*>(got.table);
	const bool        works = Ready && PetOf != nullptr;
	if (works) GolemApi = api;
	api->vaultHere(works);
}

void GolemsAtStart(void* game, void* player) {
	Mine.clear();
	JustIn.clear();
	OldGolems.clear();
	std::string value;
	if (!NewCharacter && FileFlags == 0 && CharRead("golem", value) && !Unpack(value, OldGolems)) OldGolems.clear();
	{
		std::lock_guard<std::mutex> guard(NameLock);        // the name of a golem's item: only the last game knew it
		for (const auto& one : OldGolems) if (!one.name.empty()) OldWords[SkItemBytes::Comparable(one.bytes)] = {one.name, one.tip};
	}
	if (const auto his = GolemOf(game, player); his.there && !his.dying) {
		Tracked one;
		one.golem = his.unit;
		ReadGolem(game, player, one);
		Mine.push_back(std::move(one));
	}
}

void GolemEntriesAtStart(const std::vector<const Seen*>& now) {
	// Another character's golem, and his game ended before it was saved: what lies in the shared stash was never made into a golem then. Only there: this one's own
	// things say nothing about it, a copied character has one like it
	for (const auto& entry : List()) if (!WaitsFor(entry).empty() && std::any_of(now.begin(), now.end(), [&](const Seen* s) { return s->item.facts.container == static_cast<std::uint32_t>(Itm::ItemContainer::SharedStash) && SameItem(s->item, entry.item); }))
		Drop(entry.id, "it is here: the game of " + entry.item.who + " ended before it was saved");
	const auto list = ReadBrought(GolemKey(Name));
	if (list.empty()) return;
	const auto           entries = List();
	std::vector<Brought> open;
	std::string          value;
	std::uint32_t        saved = 0;                          // "left" is in his own data only when that save was written: a lost connection leaves without one
	if (FileFlags == 0 && CharRead("left", value) && value.size() == 4) std::memcpy(&saved, value.data(), 4);
	for (const auto& one : list) {
		Entry entry;
		if (!Find(one.id, entry)) continue;                  // taken out and saved
		if (entry.state == State::Here) {
			if (std::any_of(now.begin(), now.end(), [&](const Seen* s) { return SameItem(s->item, entry.item); })) {
				Drop(one.id, Name + " still has it: the game ended before it was saved");
				continue;
			}
			Entry other;
			if (std::any_of(entries.begin(), entries.end(), [&](const Entry& e) { return e.id != one.id && (VaultIn::Ours(e.id) || e.id < one.id) && Find(e.id, other) && other.state == State::Here && SameItem(e.item, entry.item); })) {
				Drop(one.id, "it is in the vault already");
				continue;
			}
		}
		if (one.left == 0 || saved < one.left) open.push_back({one.id, 0});   // until his next save
	}
	(void)WriteBrought(open);
}

void GolemsLost(const std::vector<const Seen*>& now) {
	for (const auto index : Missing(OldGolems, now)) {
		Log("the golem of the last game did not come back, its " + WordsOf(OldGolems[index]).name + " goes into the vault");
		if (BringGolem(OldGolems[index])) continue;
		Tracked one;                                         // tried again by LookAtGolems, and it stays in the character's data
		one.golem.id   = 0xFFFFFFFEU;
		one.golem.type = D2RL::Lifecycle::UnitType::Invalid;
		one.known     = true;
		one.seen.item = OldGolems[index];
		one.seen.same = SkItemBytes::Comparable(one.seen.item.bytes);
		Mine.push_back(std::move(one));
	}
	KeepAlive();                                             // always: what is in the vault now must not be in the next save as a living golem
}

void GolemsLeave(void* game, void* player, std::string& seeds) {
	if (KeepGolems()) LookAtGolems(game, player, true);
	JustIn.clear();                                          // the loader writes the vault right after him, and from here on somebody else can take it out
	KeepAlive();
	for (const auto& one : Mine) if (one.known && one.seen.item.facts.generationSeed != 0) {
		Put(seeds, one.seen.item.facts.code);
		Put(seeds, one.seen.item.facts.generationSeed);
	}
	auto list = ReadBrought(GolemKey(Name));
	if (list.empty()) return;
	if (const auto his = GolemOf(game, player); his.there && his.dying) {   // the save that comes now may still have it: his next start tells
		Log("a dying Iron Golem goes into the save");
		return;
	}
	const auto  now = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
	std::string value;
	Put(value, now);
	(void)CharWrite("left", value);
	for (auto& one : list) one.left = now;
	(void)WriteBrought(list);
}

// ---- "Not sure" ----------------------------------------------------------------------------------------------------------------------------------------
//
// Missing, and the copy is old: the entry waits in the shared data (State::Waiting) until the player says what happened, through as many games as it
// takes. It is never judged again from that copy: which copy and which place in it stands in the entry and in the list of done ones.
// It leaves the list by itself when the item is there again: by its seed, or by the number every item has in its bytes. A rune, gem or key that was put
// on the stash's page for them and taken out again can be a new item for the game. So for these kinds we count as well: one more than at the time of
// the question can be this one or another one. Then it stays in the list, and "I lost it" does not add it.

struct Source { std::uint32_t index; Why why; };          // place in its copy, and can that copy be trusted
using Seens = std::vector<const Seen*>;
using Mark  = ItemMark;
using Marks = std::map<Mark, std::uint64_t>;

auto MarkOf(const Item& item, const std::string& same) -> Mark {
	if (!Numbered(item)) return {0, 0, 0};
	if (item.facts.generationSeed != 0) return {1, item.facts.code, item.facts.generationSeed};
	const std::string front = Front(same);
	return {2, item.facts.code, SkItemBytes::Crc32(front.data(), front.size())};
}
auto MarkOf(const Item& item) -> Mark { return MarkOf(item, SkItemBytes::Comparable(item.bytes)); }

void Gather(const Sight& sight, Seens& all, Seens& shared) {
	for (const auto* list : {&sight.own, &sight.shared, &sight.special, &sight.mercs, &sight.blind}) for (const auto& one : *list) all.push_back(&one);
	for (const auto& one : Mine) if (one.known) all.push_back(&one.seen);
	for (const auto* list : {&sight.shared, &sight.special}) for (const auto& one : *list) shared.push_back(&one);
	for (const auto& one : sight.blind) if (one.item.facts.container == static_cast<std::uint32_t>(Itm::ItemContainer::SharedStash)) shared.push_back(&one);
}

// what was brought in or asked about from one copy: its number (8 bytes), then the places
auto ReadDone(const std::string& key, std::uint64_t number) -> std::set<std::uint32_t> {
	std::string             value;
	std::set<std::uint32_t> out;
	if (!SharedRead(key, value) || value.size() < 8 || std::memcmp(value.data(), &number, 8) != 0) return out;
	for (std::size_t at = 8; at + 4 <= value.size(); at += 4) {
		std::uint32_t index = 0;
		std::memcpy(&index, value.data() + at, 4);
		out.insert(index);
	}
	return out;
}
void WriteDone(const std::string& key, std::uint64_t number, const std::set<std::uint32_t>& done) {
	std::string value;
	Put(value, number);
	for (const auto index : done) Put(value, index);
	(void)SharedWrite(key, value);
}

// What the other characters had when they left their last game with this bundle, and when that was (0 = not known). "f." has the items with a seed,
// "n." the others (code + checksum of the front).
// own = also leave out what he had himself before he was turned into another version of the game.
auto Elsewhere(const std::string& mode, const std::string& who, bool own = false) -> Marks {
	Marks                    out;
	std::vector<std::string> keys;
	std::string              value;
	const Data::Target       shared {Data::TargetSize, Data::Scope::Shared, 0, 0, 0};
	(void)Sv.data->forEachKey(Sv.context, &shared, [](const D2RL::PluginContext*, const char* key, std::uint32_t, void* user) noexcept -> bool {
		try {
			if (std::strncmp(key, "f.", 2) == 0 || std::strncmp(key, "n.", 2) == 0) static_cast<std::vector<std::string>*>(user)->push_back(key);
		} catch (...) {
			return false;
		}
		return true;
	}, &keys);
	for (const auto& key : keys) {
		const auto dot = key.find('.', 2);
		if (key.substr(1) == "." + mode + "." + who || (own && dot != std::string::npos && key.substr(dot + 1) == who) || !SharedRead(key, value)) continue;
		const LastGame      game = dot == std::string::npos ? LastGame {} : LastGameOf(key.substr(dot + 1));
		const std::uint64_t left = dot != std::string::npos && game.mode == key.substr(2, dot - 2) ? game.left : 0;
		for (std::size_t at = 0; at + 8 <= value.size(); at += 8) {
			std::uint32_t code = 0, number = 0;
			std::memcpy(&code, value.data() + at, 4);
			std::memcpy(&number, value.data() + at + 4, 4);
			auto& time = out[{key[0] == 'f' ? 1 : 2, code, number}];
			time = (std::max)(time, left);
		}
	}
	return out;
}

// the stash's own pages for gems, runes and materials: one item each, with a count
auto OnStackPage(const Seen& one) -> bool { return one.item.facts.container == static_cast<std::uint32_t>(Itm::ItemContainer::SharedStash) && one.item.facts.tab < 0; }
auto CountKind(const Seens& list, std::uint32_t code) -> std::uint32_t {
	return static_cast<std::uint32_t>(std::count_if(list.begin(), list.end(), [&](const Seen* s) { return s->item.facts.code == code && !OnStackPage(*s); }));
}

// What is used up all the time is never asked about: nobody could say what became of every potion.
auto UsedUp(const Item& item) -> bool {
	static constexpr char codes[][4] = {"hp1", "hp2", "hp3", "hp4", "hp5", "hpo", "hpf", "mp1", "mp2", "mp3", "mp4", "mp5", "mpo", "mpf", "rps", "rpl", "bps", "bpl", "rvs", "rvl", "vps", "yps", "wms", "tsc", "isc", "aqv", "cqv", "key"};
	return std::any_of(std::begin(codes), std::end(codes), [&](const char* one) { return std::memcmp(one, &item.facts.code, 3) == 0; });
}

// An item can stand in both copies: he put it into the shared stash in a game without this bundle, and another character made the stash's copy after
// that. There is one of it, so his own entry goes. That is only possible when his own copy is old; two copies that can both be trusted never have the
// same item twice. "copy.twins": what the stash had already when his copy was made and can not be told from an item of his; those are really two.
auto ReadTwins(std::uint64_t number) -> std::map<Mark, std::uint32_t> {
	std::map<Mark, std::uint32_t> out;
	std::string                   value;
	if (!CharRead("copy.twins", value) || value.size() < 8 || std::memcmp(value.data(), &number, 8) != 0) return out;
	for (std::size_t at = 8; at + 16 <= value.size(); at += 16) {
		std::uint32_t one[4] {};
		std::memcpy(one, value.data() + at, 16);
		out[{static_cast<int>(one[0]), one[1], one[2]}] = one[3];
	}
	return out;
}
void WriteTwins(std::uint64_t number, const std::vector<Seen>& own, const std::vector<Item>& stash) {
	std::set<Mark>                mine;
	std::map<Mark, std::uint32_t> twins;
	for (const auto& one : own) mine.insert(MarkOf(one.item, one.same));
	mine.erase(Mark {0, 0, 0});
	for (const auto& one : stash) if (const Mark mark = MarkOf(one); mine.count(mark) != 0) ++twins[mark];
	std::string value;
	if (twins.empty()) {
		if (CharRead("copy.twins", value)) CharRemove("copy.twins");
		return;
	}
	Put(value, number);
	for (const auto& [mark, count] : twins) {
		Put(value, static_cast<std::uint32_t>(std::get<0>(mark)));
		Put(value, std::get<1>(mark));
		Put(value, std::get<2>(mark));
		Put(value, count);
	}
	(void)CharWrite("copy.twins", value);
}
// "own" = how many of "all" are his own; they stand first, "from" beside "all"
void OnceOnly(std::vector<Item>& all, std::vector<Source>& from, std::size_t& own, std::uint64_t number) {
	std::map<Mark, std::uint32_t> stash;
	for (std::size_t i = own; i < all.size(); ++i) ++stash[MarkOf(all[i])];
	for (const auto& one : Hidden) ++stash[MarkOf(one.item)];
	stash.erase(Mark {0, 0, 0});
	for (const auto& [mark, count] : ReadTwins(number)) if (const auto at = stash.find(mark); at != stash.end()) at->second -= (std::min)(at->second, count);
	std::vector<Item>   items;
	std::vector<Source> sources;
	std::size_t         left = 0;
	for (std::size_t i = 0; i < all.size(); ++i) {
		if (i < own) {
			if (const auto at = stash.find(MarkOf(all[i])); at != stash.end() && at->second > 0) {
				--at->second;
				Log(WordsOf(all[i]).name + " of " + Name + " was put into the shared stash since his copy was made, it counts there");
				continue;
			}
			++left;
		}
		items.push_back(std::move(all[i]));
		sources.push_back(from[i]);
	}
	all.swap(items);
	from.swap(sources);
	own = left;
}

auto JudgeCrc() -> std::uint32_t { return SkItemBytes::Crc32(Name.data(), Name.size()); }

// Runes, gems, keys and materials: taken out of the stash's page for them they are new items for the game, with a new number in their bytes. So the bytes
// do not say which one is gone, and after a game without this bundle such a kind is only counted, over all places: "copy.kinds" in the character's data
// has every kind's number when his copy was made, "k.<mode>" what lay on those pages when the shared stash's copy was made. Both begin with the number of
// their copy; without them (a copy of an older version) every one that is gone is asked about.
using Kinds = std::map<std::uint32_t, std::uint32_t>;
auto PackKinds(std::uint64_t number, const Kinds& kinds) -> std::string {
	std::string value;
	Put(value, number);
	for (const auto& [code, count] : kinds) {
		Put(value, code);
		Put(value, count);
	}
	return value;
}
auto UnpackKinds(const std::string& value, std::uint64_t number) -> Kinds {
	Kinds out;
	if (value.size() < 8 || std::memcmp(value.data(), &number, 8) != 0) return out;
	for (std::size_t at = 8; at + 8 <= value.size(); at += 8) {
		std::uint32_t one[2] {};
		std::memcpy(one, value.data() + at, 8);
		out[one[0]] = one[1];
	}
	return out;
}
auto KindsNow(const Sight& sight, const Seens& all) -> Kinds {
	Kinds out = sight.piles;
	for (const auto* one : all) if (const auto at = out.find(one->item.facts.code); at != out.end() && !OnStackPage(*one)) ++at->second;
	for (const auto& one : Hidden) if (const auto at = out.find(one.item.facts.code); at != out.end() && one.item.facts.tab >= sight.tabs) ++at->second;
	return out;
}

// how many of a kind can be asked about; a kind that is not in the list is not counted, every one that is gone is asked about
struct Gone { std::uint32_t code; bool mine, ask, done; };
// "loose": what he carries himself and no copy knows, because he has none that can be used. The stash is compared without it.
auto Fewer(const Kinds& now, const Kinds& loose, const Kinds& hisCopy, const Kinds& stashPages, const std::vector<Item>& all, std::size_t own, const std::vector<bool>& there, const std::vector<Gone>& gone) -> Kinds {
	Kinds out;
	for (const auto& [code, count] : now) {
		bool mine = false, stash = false;
		long long sure = 0, done = 0, stashDone = 0;
		for (const auto& one : gone) if (one.code == code) {
			if (one.done) {
				++done;
				stashDone += one.mine ? 0 : 1;
			} else if (one.ask) (one.mine ? mine : stash) = true;
			else if (!one.mine) ++sure;                         // deleted by the game: that one goes into the vault by itself
		}
		if (!mine && !stash) continue;
		const auto his = hisCopy.find(code), pages = stashPages.find(code);
		if ((mine && his == hisCopy.end()) || (stash && pages == stashPages.end())) continue;
		long long fewer = 0;
		if (mine) fewer = static_cast<long long>(his->second) - count - sure - done;
		if (stash) {   // since that copy: the stash as it was then, and what he has of his own
			long long before = pages->second;
			for (std::size_t i = 0; i < all.size(); ++i) if (all[i].facts.code == code && (i >= own || there[i])) ++before;
			for (const auto& one : Hidden) if (one.item.facts.code == code) ++before;
			const auto carried = loose.find(code);
			fewer = (std::max)(fewer, before - (count - (carried == loose.end() ? 0 : carried->second)) - sure - stashDone);
		}
		out[code] = static_cast<std::uint32_t>((std::max)(fewer, 0LL));
	}
	return out;
}

auto SharedOf(const Sight& sight, const Seens& shared, std::uint32_t code, std::uint32_t stacks) -> std::uint32_t {
	const auto pile = sight.piles.find(code);
	return CountKind(shared, code) + (stacks == 2 && pile != sight.piles.end() ? pile->second : 0);
}

auto Question(const Item& item, std::uint64_t number, std::uint64_t copied, const Source& source, const Sight& sight, const Seens& all, const Seens& shared, std::uint32_t equals = 1, bool counted = false) -> Ask {
	Ask ask;
	ask.equals = equals;
	ask.number = number;
	ask.copied = copied;
	ask.index  = source.index;
	ask.why    = source.why;
	ask.judge  = JudgeCrc();
	if (item.facts.code == GoldCode) return ask;
	const Mark mark = MarkOf(item);
	ask.twins  = static_cast<std::uint32_t>(std::count_if(all.begin(), all.end(), [&](const Seen* s) { return s->item.facts.code == item.facts.code && MarkOf(s->item, s->same) == mark; }));
	ask.stacks = std::any_of(all.begin(), all.end(), [&](const Seen* s) { return OnStackPage(*s) && s->item.facts.code == item.facts.code; }) ? (counted ? 2 : 1) : 0;
	if (ask.stacks != 0) {
		ask.others = SharedOf(sight, shared, item.facts.code, ask.stacks);
		ask.mine   = CountKind(all, item.facts.code) - CountKind(shared, item.facts.code);
	}
	return ask;
}

auto InVault(const Mark& mark) -> std::uint32_t {           // what Equip put in counts too when it is not in the list yet or was just taken out; a question does not
	if (std::get<0>(mark) == 0) return 0;
	auto list = List();
	for (auto& one : Filed()) if ((one.state == State::Coming && !one.back) || one.state == State::Out) list.push_back(std::move(one));
	return static_cast<std::uint32_t>(std::count_if(list.begin(), list.end(), [&](const Entry& e) { return e.item.facts.code == std::get<1>(mark) && MarkOf(e.item) == mark; }));
}

auto WroteOn(const Mark& mark) -> const Entry* {           // an entry of Equip with this mark, in any state, also one that was taken back: an old copy that still has it is no loss then
	static std::vector<Entry> list;                         // game thread
	static std::uint32_t      seen = 0;
	if (std::get<0>(mark) == 0) return nullptr;
	if (seen != Generation()) {
		seen = Generation();
		list = Filed();
	}
	const auto at = std::find_if(list.begin(), list.end(), [&](const Entry& e) { return e.item.facts.code == std::get<1>(mark) && MarkOf(e.item) == mark; });
	return at == list.end() ? nullptr : &*at;
}
// He took it out, or Equip was taken back: does the vault have it or does he? Only his next start can tell. Until then nothing about it is decided.
auto Undecided(const Mark& mark) -> const Entry* {
	const Entry* const at = WroteOn(mark);
	return at != nullptr && (at->state == State::Out || at->back) ? at : nullptr;
}

enum class There { No, Yes, Perhaps, Blind };            // Blind: one of its kind, or the stash's page for them, can not be read
struct Again { There there = There::No; const Seen* item = nullptr; std::uint32_t more = 1; bool page = false; };   // Perhaps: how many more; page = so many lie on the stash's page, since when is not known

auto IsThere(const Entry& entry, const Sight& sight, const Seens& all, const Seens& shared) -> Again {
	const auto& f = entry.item.facts;
	if (f.code == GoldCode) return {sight.gold >= 0 && sight.gold == entry.ask.before ? There::Yes : There::No, nullptr};   // to the coin: an older save was put back
	const Mark mark = MarkOf(entry.item);
	if (std::get<0>(mark) != 0) {
		std::uint32_t count = 0;
		const Seen*   last  = nullptr;
		for (const auto* s : all) if (s->item.facts.code == f.code && MarkOf(s->item, s->same) == mark) {
			++count;
			last = s;
		}
		if (count > entry.ask.twins) return {There::Yes, last};
	}
	if (const std::string kind = Kind(f); !kind.empty()) for (const auto* s : all) if (s->fault != Fault::None && Kind(s->item.facts) == kind) return {There::Blind, s};
	if (entry.ask.stacks == 0) return {};
	// what this character carries can be compared only when the question came up in his own game
	const bool  same = entry.ask.judge == JudgeCrc();
	const auto& list = same ? all : shared;
	const auto  mine = same ? CountKind(all, f.code) - CountKind(shared, f.code) : 0;
	const auto  sum  = SharedOf(sight, shared, f.code, entry.ask.stacks) + mine, before = entry.ask.others + (same ? entry.ask.mine : 0);
	if (!sight.pilesKnown) return {There::Blind, nullptr};
	if (sum <= before) {   // asked without counting: it can have gone onto the stash's page before the question came up
		const auto pile = sight.piles.find(f.code);
		if (entry.ask.stacks != 1 || pile == sight.piles.end() || pile->second == 0) return {};
		return {There::Perhaps, nullptr, pile->second, true};
	}
	const auto one = std::find_if(list.rbegin(), list.rend(), [&](const Seen* s) { return s->item.facts.code == f.code && !OnStackPage(*s); });
	return {There::Perhaps, one == list.rend() ? nullptr : *one, sum - before};
}

// ---- worn gear from Equip ----------------------------------------------------------------------------------------------------------------------------
//
// The Armory puts worn gear into the vault when everything is full. Then the character is not saved without it yet, so what is true is found out when he
// comes again: the rules are in vault_in.cpp (Decide), here is only what they need to know.

struct EquipSight final : VaultIn::Sight {
	EquipSight(const Vault::Sight& seen, const Seens& now, const Seens& stash) : sight(seen), shared(stash), all(now) { for (const auto& one : seen.corpse) all.push_back(&one); }
	auto Is(const VaultIn::Piece& piece) -> VaultIn::There override {
		Entry entry;
		if (!EntryOf(piece, entry)) return VaultIn::There::Blind;
		entry.ask = {};
		// Not his: only the shared stash counts, a copied character wears one like it. Did he take it from there without us, "Played" has seen that
		const bool his = Low(piece.state == VaultIn::State::Here ? entry.item.who : piece.to) == Low(Name);
		switch (IsThere(entry, sight, his ? all : shared, shared).there) {
		case There::Yes: return VaultIn::There::Yes;
		case There::No:  return VaultIn::There::No;
		default:         return VaultIn::There::Blind;
		}
	}
	auto Gone(const std::string& who, const std::string& mode) -> bool override {   // also when a hardcore character has the name of a softcore one now
		const bool hard = mode.rfind("hc", 0) == 0;
		return SaveTime(who) == 0 || std::any_of(Saves.begin(), Saves.end(), [&](const SaveHead& s) { return Low(s.name) == Low(who) && (s.over || (s.known && s.hardcore != hard)); });
	}
	// Not readable, or as a guest in another game: not sure either. Hardcore and softcore never meet
	auto Played(const std::string& mode, std::int64_t alive) -> bool override {
		const bool hard = mode.rfind("hc", 0) == 0;
		return Saves.empty() || std::any_of(Saves.begin(), Saves.end(), [&](const SaveHead& s) { return (!s.known || s.hardcore == hard) && VaultIn::PlayedSince(alive, s.time); });
	}
	auto Question(const VaultIn::Piece& piece) -> std::string override {
		Entry entry;
		Ask   ask;
		if (EntryOf(piece, entry)) ask.copied = entry.item.facts.when * static_cast<std::uint64_t>(Second);   // when it went in: who has it after that has it now
		ask.number = (std::uint64_t {1} << 62) | piece.id;   // no copy has this number
		ask.why    = Why::Equip;
		ask.judge  = JudgeCrc();
		ask.equals = 1;
		return PackAsk(ask);
	}
	const Vault::Sight& sight;
	const Seens&        shared;
	Seens               all;
};

auto WriteIns() -> bool {
	std::string value;
	for (const auto one : Ins) Put(value, one);
	if (!value.empty()) return CharWrite("in", value);
	return CharRemove("in");
}

void EquipAtStart(const Sight& sight, const Seens& now, const Seens& shared) {
	VaultIn::Comer comer;
	std::vector<std::uint32_t> got;
	comer.who      = Name;
	comer.fresh    = NewCharacter;
	comer.corpse   = sight.corpseBlind;
	comer.apart    = !NewCharacter && (FileFlags & (Data::CharacterDataSaveMismatch | Data::CharacterDataDamaged | Data::CharacterDataNoFile)) != 0;
	comer.inKnown  = InsKnown = CharNumbers("in", Ins);
	comer.gotKnown = CharNumbers("got", got);
	if (NewCharacter) { Ins.clear(); got.clear(); }
	comer.in.insert(Ins.begin(), Ins.end());
	comer.got.insert(got.begin(), got.end());
	EquipSight seen(sight, now, shared);
	for (const auto& one : FileStart(comer, seen)) {
		Entry       entry;
		const auto& before = one.before;
		if (!EntryOf(before, entry)) continue;
		const std::string number = comer.in.count(before.id) != 0 || comer.got.count(before.id) != 0 ? ", number in his data" : ", no number in his data";
		const char* const what   = one.what == VaultIn::Do::End ? "it is not in the vault any more: it is there, or was saved with him" : one.what == VaultIn::Do::Here ? "it can be taken out now" : one.what == VaultIn::Do::Ask ? "not sure, " : "not sure, every character is asked";
		Log("Equip's " + std::to_string(before.id) + " " + WordsOf(entry.item).name + " (" + (before.state == VaultIn::State::Coming ? before.back ? "taken back, " : "coming, " : before.state == VaultIn::State::Out ? "out, " : "") + (before.to.empty() ? "nobody" : before.to) + number + (before.doubt ? ", somebody played without us or could not see" : "")
			+ (one.what == VaultIn::Do::End && before.state == VaultIn::State::Coming ? ", seen again" : "") + "): " + what + (one.what == VaultIn::Do::Ask ? Name + " is asked" : "") + (one.written ? "" : ", NOT WRITTEN") + (one.what == VaultIn::Do::End ? ". Its bytes were " + SkItemBytes::Hex(entry.item.bytes) : ""));
	}
	const std::size_t had = Ins.size();
	std::erase_if(Ins, [](std::uint32_t id) { return !FileComing(id); });
	if (InsKnown && FileGood() && Ins.size() != had) (void)WriteIns();
}

void WaitingAtStart(const Sight& sight, const Seens& all, const Seens& shared, const Marks& elsewhere) {
	for (const auto& entry : Waits(Name)) {
		if (NewCharacter && !entry.to.empty()) {
			Drop(entry.id, "a new character has this name now");
			continue;
		}
		if (const Again again = IsThere(entry, sight, all, shared); again.there == There::Yes) {
			Drop(entry.id, "it is there again" + (again.item != nullptr ? ", " + PlaceText(again.item->item.facts) : std::string()) + ", no question any more");
			continue;
		}
		if (Undecided(MarkOf(entry.item)) != nullptr) continue;   // the question waits too
		if (InVault(MarkOf(entry.item)) >= (std::max)(entry.ask.equals, 1U)) {
			Drop(entry.id, "it is in the vault already, no question any more");
			continue;
		}
		if (const auto at = elsewhere.find(MarkOf(entry.item)); at != elsewhere.end() && at->second > entry.ask.copied) Drop(entry.id, "another character has it, no question any more");
	}
}

// "a.<mode>": the numbers of what came into the vault by the answer "I lost it". The player can be wrong: another character took it out of the shared
// stash without this bundle. When that one comes and has it, the vault's copy would be a second one.
auto ReadAnswered() -> std::vector<std::uint32_t> {
	std::string                value;
	std::vector<std::uint32_t> out;
	if (SharedRead("a." + Mode(), value)) for (std::size_t at = 0; at + 4 <= value.size(); at += 4) {
		std::uint32_t id = 0;
		std::memcpy(&id, value.data() + at, 4);
		out.push_back(id);
	}
	return out;
}
void WriteAnswered(const std::vector<std::uint32_t>& ids) {
	std::string value;
	for (const auto id : ids) Put(value, id);
	if (value.empty()) SharedRemove("a." + Mode());
	else (void)SharedWrite("a." + Mode(), value);
}
void AnsweredAtStart(const Seens& now) {
	const auto                 list = ReadAnswered();
	std::vector<std::uint32_t> open;
	for (const auto id : list) {
		Entry entry;
		if (!Find(id, entry)) continue;                      // taken out and saved
		const Mark mark = entry.item.facts.code == GoldCode ? Mark {0, 0, 0} : MarkOf(entry.item);
		if (entry.state == State::Here && std::get<0>(mark) != 0 && std::any_of(now.begin(), now.end(), [&](const Seen* s) { return s->item.facts.code == entry.item.facts.code && MarkOf(s->item, s->same) == mark; })) {
			Drop(id, Name + " has it");
			Tell("Vault: " + WordsOf(entry.item).name + " was not lost, " + Name + " has it. So it is not in the vault any more.");
			continue;
		}
		open.push_back(id);
	}
	if (open.size() != list.size()) WriteAnswered(open);
}

struct Reply { std::vector<std::uint32_t> ids; bool lost = false; std::string text, chat; };   // chat = the longer way to say it, "" = the same
std::mutex         ReplyLock;
std::vector<Reply> Replies;

void __cdecl OnReply(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* user) noexcept {
	auto& reply = *static_cast<Reply*>(user);
	try {
		Sight            sight;
		Seens            all, shared;
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		if (reply.lost) {
			if (Sv.units->handleFromPlayer(Sv.context, Player, &unit) != D2RL::Units::Result::Success || !Look(game, player, unit, sight)) {
				reply.text = "your items can not be read now, nothing was changed";
				return;
			}
			Gather(sight, all, shared);
		}
		std::size_t done = 0;
		std::string name, why, more;
		for (const auto id : reply.ids) {
			Entry entry;
			if (!Find(id, entry) || entry.state != State::Waiting || (!entry.to.empty() && entry.to != Name)) continue;   // answered already
			const std::string own = WordsOf(entry.item).name;
			if (!reply.lost) {
				Drop(id, "answer: the player sold or used it");
				name = own;
				++done;
				continue;
			}
			const Again again = IsThere(entry, sight, all, shared);
			if (again.there == There::Yes) {
				Drop(id, "answer: lost, but it is there again");
				why = own + " is with you" + (again.item != nullptr ? " (" + PlaceText(again.item->item.facts) + ")" : std::string()) + ", it was not added";
				more.clear();
			} else if (again.there == There::Blind) {
				const std::string where = again.item != nullptr ? PlaceText(again.item->item.facts) : std::string("the stash's page for them");
				Log("answer: " + std::to_string(id) + " " + own + " lost, but not everything of its kind can be read (" + where + "), not added");
				if (again.item != nullptr) {
					why  = "one " + own + " can not be read now, answer again in town";
					more = own + " was not added: one like it is there but can not be read now (" + where + "), and it can be this one. Answer again in town";
				} else {
					why  = "the stash can not be read now, answer again in a moment";
					more = own + " was not added: " + where + " can not be read now, and it can lie there. Answer again in a moment";
				}
			} else if (again.there == There::Perhaps) {
				const std::string where = again.item != nullptr ? PlaceText(again.item->item.facts) : std::string("on the stash's page for them");
				const bool        one   = again.more == 1;
				const std::string n     = one ? "one" : std::to_string(again.more);
				const std::string ask   = one ? "Is that another one? Lay it on the ground for a moment and answer again" : "Are those others? Lay all " + n + " on the ground for a moment and answer again";
				Log("answer: " + std::to_string(id) + " " + own + " lost, but there " + (one ? "is " : "are ") + n + (again.page ? " like it " : " more like it now (") + where + (again.page ? "" : ")") + ", not added");
				if (again.page) {
					why  = "not added: " + n + " " + own + (one ? " lies" : " lie") + " in the stash's own tab";
					more = own + " was not added: " + n + " of the kind " + (one ? "lies" : "lie") + " in the stash's own tab for them, and it can be " + (one ? "this one. " : "one of these. ") + ask;
				} else {
					why  = "not added: you have " + n + " more " + own + " now than before";
					more = own + " was not added: you have " + n + " more now than when it went missing (" + where + "). " + ask;
				}
			} else if (const Entry* const open = Undecided(MarkOf(entry.item)); open != nullptr) {
				Log("answer: " + std::to_string(id) + " " + own + " lost, but " + open->to + " had it and has not come since, not added");
				why = open->to == Name ? "leave the game and come back once, then answer about " + own + " again" : own + " can be with " + open->to + ". Start that character once, then answer again";
				more.clear();
			} else if (InVault(MarkOf(entry.item)) >= (std::max)(entry.ask.equals, 1U)) {
				Drop(id, "answer: lost, but it is in the vault already");
				why = own + " is in the vault already";
				more.clear();
			} else if (entry.item.facts.merc != 0 && sight.firstMercs == 0) {
				Log("answer: " + std::to_string(id) + " " + own + " lost, but the mercenary is not here, not added");
				why = "your mercenary is not here, he can still have " + own + ". Answer when you have one";
				more.clear();
			} else {
				auto answered = ReadAnswered();
				answered.push_back(id);
				WriteAnswered(answered);                         // first: a number that is not in the vault yet does no harm there
				if (!Lost(id)) {
					why = "the vault can not be written now, " + own + " waits on";
					more.clear();
					continue;
				}
				name = own;
				++done;
			}
		}
		if (done == 1) reply.text = reply.lost ? name + " is in the vault now, take it out there" : "the vault has forgotten " + name;
		else if (done > 1) reply.text = Count(done, "item", "items") + (reply.lost ? " are in the vault now, take them out there" : " are forgotten");
		if (!why.empty()) {
			reply.chat = (reply.text.empty() ? "" : reply.text + ". ") + (more.empty() ? why : more);
			reply.text = done == 0 ? why : reply.text + ", others not: see the chat";
		}
		if (reply.text.empty()) reply.text = "there is nothing to answer any more";
	} catch (...) {
		reply.text = "something went wrong, look into the log";
	}
}

void __cdecl OnReplies(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<Reply> now;
		{
			std::lock_guard<std::mutex> guard(ReplyLock);
			now.swap(Replies);
		}
		for (auto& reply : now) {
			if (Now != Phase::Running) reply.text = "you can answer only in your own game, a moment after its start";
			else if (Sv.units->withNativePlayer(Sv.context, Player, OnReply, &reply) != D2RL::Units::Result::Success && reply.text.empty()) reply.text = "the game was not ready, nothing was changed";
			SetAnswer(reply.text);
			Tell("Vault: " + (reply.chat.empty() ? reply.text : reply.chat) + ".");
		}
	} catch (...) {
	}
}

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
	std::set<Mark> savedWithHim;                            // taken out, and his save has it
	for (const auto id : Got) if (Entry entry; Find(id, entry)) savedWithHim.insert(MarkOf(entry.item));
	savedWithHim.erase(Mark {0, 0, 0});
	if (CharRead("me", value) && !value.empty() && value != Name && std::none_of(Saves.begin(), Saves.end(), [&](const SaveHead& s) { return Low(s.name) == Low(value); })) Renamed(value, Name);
	if (value != Name) (void)CharWrite("me", Name);
	GolemsAtStart(game, player);
	std::vector<const Seen*> now, nowShared;
	Mine.reserve(Mine.size() + OldGolems.size());            // "now" points into it, GolemsLost can add to it
	Gather(sight, now, nowShared);
	EquipAtStart(sight, now, nowShared);
	Settle(Name, Got);
	// The vault is written at most 5 seconds later, the character with every save. His list goes when the vault is on the disk for sure: without it a
	// crash in between would put what he took out into the vault again.
	if (!Got.empty()) {
		for (const auto id : Got) NotBefore(id);
		GotAt = Frames + 10 * 25;
	}
	GotBefore.swap(Got);
	Got.clear();

	GolemEntriesAtStart(now);
	AnsweredAtStart(now);

	// 2. the character's copy, 3. the shared stash's copy
	CopyHead          head {};
	std::vector<Item> before, all;
	std::string       note;
	bool              ownCopy = false;
	if (NewCharacter) note = "new character";
	else if (FileFlags != 0) note = (FileFlags & Data::CharacterDataNoFile) != 0 ? "first time with Safeguards" : "save and data file are not from the same moment (" + std::to_string(FileFlags) + "), nothing is compared";
	else if (!(ownCopy = ReadCopy(head, before))) note = "no closed copy";
	std::size_t       own    = ownCopy ? before.size() : 0;
	const Why         ownWhy = ownCopy ? JudgeOwn(head) : Why::Sure;
	if (ownCopy) all = before;
	std::vector<Source> from;                              // beside "all"
	for (std::size_t i = 0; i < own; ++i) from.push_back({static_cast<std::uint32_t>(i), ownWhy});

	Hidden.clear();
	const std::string stashKey = "s." + mode;
	std::string       closed;
	std::vector<Item> stash;
	StashNote         stashNote;
	Why               stashWhy  = Why::Sure;
	std::uint64_t     stashIs   = 0;                       // which copy: its time, or its checksum when it has none; the top bit = not the character's, which can have the same time
	const bool        stashCopy = sight.tabs > 0 && SharedRead(stashKey + ".ok", closed) && closed == "1" && SharedRead(stashKey, value) && Unpack(value, stash);
	if (stashCopy) {
		const bool noted = ReadStashNote(mode, value, stashNote);
		if (!noted) stashNote = {};
		stashWhy = JudgeStash(mode, noted, stashNote);
		stashIs  = (std::uint64_t {1} << 63) | (noted ? stashNote.number : SkItemBytes::Crc32(value.data(), value.size()));
		for (std::size_t i = 0; i < stash.size(); ++i) {
			const auto index = static_cast<std::uint32_t>(i);
			const Why  why   = stashWhy == Why::Sure && stashNote.old.count(index) != 0 ? Why::Played : stashWhy;
			if (stash[i].facts.tab >= sight.tabs) Hidden.push_back({std::move(stash[i]), why != Why::Sure});
			else {
				all.push_back(std::move(stash[i]));
				from.push_back({index, why});
			}
		}
	}

	{
		std::lock_guard<std::mutex> guard(NameLock);
		OldWords.clear();
		const auto keep = [](const Item& one) { if (!one.name.empty()) OldWords[SkItemBytes::Comparable(one.bytes)] = {one.name, one.tip}; };
		for (const auto* list : {&all, &OldGolems}) for (const auto& one : *list) keep(one);
		for (const auto& one : Hidden) keep(one.item);
	}

	// brought in or asked about from this very copy already (the game ended without a save after that)
	const std::string       stashDoneKey = "d." + mode;
	std::set<std::uint32_t> done, stashDone;
	if (ownCopy) done = ReadDone(doneKey, head.number);
	if (stashCopy) stashDone = ReadDone(stashDoneKey, stashIs);

	const auto elsewhere = Elsewhere(mode, who);
	WaitingAtStart(sight, now, nowShared, elsewhere);
	std::set<std::pair<std::uint64_t, std::uint32_t>> asked;      // copy + place in it
	std::set<Mark>                                    askedMarks;
	for (const auto& one : Waits(Name)) {
		asked.insert({one.ask.number, one.ask.index});
		if (const Mark mark = MarkOf(one.item); std::get<0>(mark) != 0) askedMarks.insert(mark);
	}

	GolemsLost(now);
	if (ownWhy != Why::Sure) OnceOnly(all, from, own, head.number);
	std::vector<int>              turn;                      // for Missing
	std::map<Mark, std::uint32_t> equals;                    // how many of one mark the copies have: more than one can not be told apart
	for (std::size_t i = 0; i < all.size(); ++i) {
		turn.push_back((i < own ? done : stashDone).count(from[i].index) != 0 ? 2 : from[i].why != Why::Sure ? 1 : 0);
		++equals[MarkOf(all[i])];
	}
	std::vector<std::string> names;
	std::size_t              saved = 0, failed = 0, waits = 0;
	bool                     mercGone = false;
	const auto missing = Missing(all, now, turn);
	// A crash can leave the same copy in use for another start. One that is done and that he has again (taken out, or it was never gone) is not done any
	// more: when it is gone the next time, that is a new loss. Only for the very same item, and not while the vault has one too. The same when it was
	// saved with him and is gone at the very next start; that is asked, never brought in.
	std::set<Mark> here;
	bool           again = false;
	for (const Seen* one : now) here.insert(MarkOf(one->item, one->same));
	here.erase(Mark {0, 0, 0});
	for (std::size_t i = 0; i < all.size(); ++i) {
		auto& ready = i < own ? done : stashDone;
		if (ready.count(from[i].index) == 0) continue;
		const bool lostAgain = std::binary_search(missing.begin(), missing.end(), i);
		if (lostAgain && (i >= own || from[i].why == Why::Sure)) continue;
		if (const Mark mark = MarkOf(all[i]); (lostAgain ? savedWithHim : here).count(mark) == 0 || InVault(mark) != 0) continue;
		ready.erase(from[i].index);
		again = true;
	}
	const Kinds kinds = KindsNow(sight, now);
	Kinds       fewer;
	{
		std::string       his, pages;
		std::vector<bool> there(all.size(), true);
		std::vector<Gone> gone;
		if (ownCopy) (void)CharRead("copy.kinds", his);
		if (stashCopy) (void)SharedRead("k." + mode, pages);
		for (const auto i : missing) {
			there[i] = false;
			gone.push_back({all[i].facts.code, i < own, from[i].why != Why::Sure, (i < own ? done : stashDone).count(from[i].index) != 0});
		}
		Kinds loose;
		if (!ownCopy) for (const auto& [code, count] : kinds) loose[code] = CountKind(now, code) - CountKind(nowShared, code);
		fewer = Fewer(kinds, loose, UnpackKinds(his, head.number), UnpackKinds(pages, stashNote.number), all, own, there, gone);
	}
	const auto spent = [&](const Item& item) { if (const auto at = fewer.find(item.facts.code); at != fewer.end() && at->second > 0) --at->second; };
	for (const auto index : missing) {
		const auto& one    = all[index];
		const bool  mine   = index < own;
		const auto& source = from[index];
		const Entry* const open = Undecided(MarkOf(one));
		const bool  ask    = source.why != Why::Sure || open != nullptr;
		auto&       ready  = mine ? done : stashDone;
		if (ready.count(source.index) != 0) continue;
		if (one.facts.merc != 0 && sight.firstMercs == 0) {
			mercGone = true;   // he is not here at all: say it, but his gear is still the game's only truth when he comes back
			if (!ask) {
				Log("the mercenary is not here, his " + one.name + " was not brought into the vault: " + SkItemBytes::Hex(one.bytes));
				continue;
			}
		}
		const Mark mark = MarkOf(one);
		if (ask && UsedUp(one)) {
			Log(WordsOf(one).name + " is gone, used up most likely: no question. Its bytes were " + SkItemBytes::Hex(one.bytes));
			ready.insert(source.index);
			continue;
		}
		if (open == nullptr && WroteOn(mark) != nullptr) {
			Log(WordsOf(one).name + " is gone, but Equip put it into the vault");
			if (ask) spent(one);
			continue;
		}
		if (open == nullptr && (ask || one.facts.generationSeed != 0) && InVault(mark) >= equals[mark] && std::get<0>(mark) != 0) {
			Log(WordsOf(one).name + " is gone, but it is in the vault already");
			if (ask) spent(one);
			continue;
		}
		if (askedMarks.count(mark) != 0 && asked.count({mine ? head.number : stashIs, source.index}) == 0) {
			Log(WordsOf(one).name + " is gone, the player is asked about it already");
			if (ask) spent(one);
			continue;
		}
		const std::uint64_t copied = mine ? head.number : stashNote.number;
		if (const auto at = elsewhere.find(mark); at != elsewhere.end()) {
			// He must have had it after the copy was made: an older list only says that it was his once. Not sure and no time known: he has it, most likely
			if ((at->second > copied && (ask || !mine)) || (ask && !mine && at->second == 0)) {
				Log(WordsOf(one).name + " is gone from " + (mine ? "this character" : "the shared stash") + ", but another character has it");
				if (ask) spent(one);
				ready.insert(source.index);
				continue;
			}
		}
		if (ask) {
			const auto count = fewer.find(one.facts.code);
			if (asked.count({mine ? head.number : stashIs, source.index}) == 0) {
				if (count != fewer.end() && count->second == 0) {
					Log(WordsOf(one).name + " is not known again, but none of its kind is missing (" + std::to_string(kinds.at(one.facts.code)) + " in all places): no question");
					ready.insert(source.index);
					continue;
				}
				if (Wait(one, mine ? Name : "", Question(one, mine ? head.number : stashIs, copied, source, sight, now, nowShared, equals[mark], count != fewer.end())) == 0) {
					++failed;
					continue;
				}
				++waits;
			}
			spent(one);
			ready.insert(source.index);
			continue;
		}
		if (Add(one) == 0) {
			++failed;
			continue;
		}
		++saved;
		ready.insert(source.index);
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
		if (ownWhy != Why::Sure) {
			Ask ask   = Question(coins, head.number, head.number, {GoldDone, ownWhy}, sight, now, nowShared);
			ask.before = head.gold;
			if (asked.count({head.number, GoldDone}) != 0) done.insert(GoldDone);
			else if (Wait(coins, Name, ask) != 0) {
				++waits;
				done.insert(GoldDone);
			} else ++failed;
		} else if (Add(coins) != 0) {
			gold = head.gold - sight.gold;
			done.insert(GoldDone);
		} else ++failed;
	}
	if (ownCopy && (again || !done.empty())) WriteDone(doneKey, head.number, done);
	if (stashCopy && (again || !stashDone.empty())) WriteDone(stashDoneKey, stashIs, stashDone);
	// a piece could not be written into the vault: both copies stay closed, so the next start looks again
	CloseAt = 0;
	if (failed == 0) {
		if (stashCopy) (void)SharedWrite(stashKey + ".ok", "0");
		// The loader writes the shared data at most every 5 seconds, the character with every save. Something came in: his copy is opened when the
		// vault is on the disk for sure. A crash before that leaves the old copy closed, and the next start asks.
		if (ownCopy && (saved > 0 || waits > 0 || gold > 0)) CloseAt = Frames + 10 * 25;
		else CloseCopy();
	}
	Now = failed == 0 ? Phase::Running : Phase::Off;

	LastLook = Name + ": " + Count(ownCopy ? before.size() : 0, "item", "items") + " in the last copy" + (note.empty() ? "" : " (" + note + ")") + ", shared stash " + (stashCopy ? Count(stash.size(), "item", "items") + " (" + std::to_string(Hidden.size()) + " on hidden pages)" : std::string("no closed copy"))
		+ ", here " + std::to_string(sight.own.size()) + " + " + std::to_string(sight.shared.size()) + " on " + std::to_string(sight.tabs) + " pages + " + std::to_string(sight.special.size()) + " + extra mercenaries " + std::to_string(sight.mercs.size())
		+ ", not readable " + std::to_string(sight.refused) + ", mercenary " + std::to_string(sight.firstMercs) + ", into the vault " + std::to_string(saved) + (gold > 0 ? " and " + std::to_string(gold) + " gold" : "") + ", not sure " + std::to_string(waits) + ", waiting for an answer " + std::to_string(Waits(Name).size()) + (failed > 0 ? ", FAILED " + std::to_string(failed) : "");
	Log(LastLook);
	std::uint32_t onPages = 0;
	for (const auto& [code, count] : sight.piles) onPages += count;
	Log("the stash's pages for gems, runes and materials: " + (sight.pilesKnown ? std::to_string(onPages) + " items of " + std::to_string(sight.piles.size()) + " kinds" : std::string("not readable")) + ", kinds that are counted now: " + std::to_string(fewer.size()));
	NoteMercs();
	TellStoredMercs();
	if (failed > 0) Tell("Safeguards: CAREFUL, " + Count(failed, "item", "items") + " the game could not keep can not be written into the vault. Leave the game and start it again, then the vault asks you about them.");
	if (!NewCharacter && (FileFlags & (Data::CharacterDataSaveMismatch | Data::CharacterDataDamaged)) != 0)
		Tell("Safeguards: your save and its data file (.d2rlp) are not from the same moment, was an older save put back? So nothing is compared this time and nothing comes into the vault. Older saves are in Saved Games, Diablo II Resurrected, D2RLoader Backups.");
	if (mercGone) Tell("Safeguards: CAREFUL, your mercenary did not come with you. His gear is in your last save, see D2RLoader Backups.");
	if (saved > 0 || gold > 0) {
		std::string text;
		for (const auto& name : names) text += (text.empty() ? "" : ", ") + name;
		if (saved > names.size()) text += " and " + std::to_string(saved - names.size()) + " more";
		if (gold > 0) text += (text.empty() ? "" : ", ") + std::to_string(gold) + " gold";
		Tell("Safeguards: the game could not keep " + text + ". Safe in the vault now. Take it out there: Options > Controls > Skorbis > Vault, or skvault open in the console.");
	}
	if (const std::size_t open = Waits(Name).size(); open > 0)
		Tell("Safeguards: " + Count(open, "item is", "items are") + " missing and the vault can not know why. Say what happened: window Vault, page Not sure (Options > Controls > Skorbis, or skvault open in the console).");
}

void Leave(void* game, void* player, D2RL::UnitHandle unit) {
	FileAlive();                                             // the save comes right after this
	const auto others = ReadSaves();                         // before the time of the copy is taken: nobody can be saved in between unseen
	if (CloseAt != 0) CloseCopy();                           // a new one comes now, and if not: the old one is done
	CloseAt = 0;
	NoteMercs();
	Sight sight;
	if (!Look(game, player, unit, sight)) {
		Log("leaving: the items could not be read, no copy");
		return;
	}
	const std::string mode = Mode();
	std::vector<Item> list;
	std::string       seeds, numbers;
	for (const auto& one : sight.own) {
		list.push_back(one.item);
		if (const Mark mark = MarkOf(one.item, one.same); std::get<0>(mark) == 2) {
			Put(numbers, std::get<1>(mark));
			Put(numbers, std::get<2>(mark));
		}
		if (one.item.facts.generationSeed == 0) continue;
		Put(seeds, one.item.facts.code);
		Put(seeds, one.item.facts.generationSeed);
	}
	GolemsLeave(game, player, seeds);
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
	const auto stamp = static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count());
	if (ok) {
		const CopyHead head {1, chunks, stamp, sight.gold};
		std::string    value;
		Put(value, head);
		ok = CharWrite("copy", value);
	}
	if (ok && CharRead("copy.old", old)) CharRemove("copy.old");
	{
		Seens everything, inStash;
		Gather(sight, everything, inStash);
		if (ok && sight.pilesKnown) (void)CharWrite("copy.kinds", PackKinds(stamp, KindsNow(sight, everything)));
		else if (CharRead("copy.kinds", old)) CharRemove("copy.kinds");
	}
	{
		std::string value;
		Put(value, stamp);
		(void)SharedWrite("t." + KeyName(Name), value + mode);
	}
	(void)SharedWrite("f." + mode + "." + KeyName(Name), seeds);
	(void)SharedWrite("n." + mode + "." + KeyName(Name), numbers);
	bool        stashOk = false;
	std::size_t shared  = 0;
	if (sight.tabs > 0) {
		std::vector<Item> stash;
		StashNote         note;
		note.number = stamp;
		note.who    = Name;
		for (const auto& one : sight.shared) stash.push_back(one.item);
		std::set<Mark> here;
		for (const auto* seen : {&sight.own, &sight.shared, &sight.special, &sight.mercs, &sight.blind}) for (const auto& one : *seen) here.insert(MarkOf(one.item, one.same));
		here.erase(Mark {0, 0, 0});
		for (const auto& one : Hidden) if (one.item.facts.tab >= sight.tabs) {
			if (one.old && here.count(MarkOf(one.item)) != 0) continue;   // it is not on that page any more: he has it in his hands
			if (one.old) note.old.insert(static_cast<std::uint32_t>(stash.size()));
			stash.push_back(one.item);
		}
		for (const auto& one : others) if (one.time >= 0 && one.hardcore == (mode.rfind("hc", 0) == 0) && Low(one.name) != Low(Name)) note.saves[NameCrc(one.name)] = static_cast<std::uint32_t>(one.time);
		if (ok) WriteTwins(stamp, sight.own, stash);
		shared = stash.size();
		for (const bool tips : {true, false}) {
			const std::string value = Pack(stash, tips);
			if (!SharedWrite("s." + mode, value)) continue;
			stashOk = WriteStashNote(mode, value, note) && SharedWrite("s." + mode + ".ok", "1");
			if (sight.pilesKnown) (void)SharedWrite("k." + mode, PackKinds(stamp, sight.piles));
			else SharedRemove("k." + mode);
			break;
		}
	}
	Log(Name + " leaves: copy of " + Count(list.size(), "item", "items") + ", " + std::to_string(all.size()) + " bytes" + (ok ? "" : " NOT WRITTEN") + ", gold " + std::to_string(sight.gold) + ", shared stash " + Count(shared, "item", "items") + " on "
		+ std::to_string(sight.tabs) + " pages, time " + TimeText(static_cast<std::int64_t>(stamp)) + (stashOk ? "" : " NOT WRITTEN") + ", not readable " + std::to_string(sight.refused) + ", mercenary " + std::to_string(sight.firstMercs) + (sight.standIns > 0 ? ", " + std::to_string(sight.standIns) + " of his gear as read before" : "") + ", slowest look at the gear " + std::to_string(GearSlowest) + " us");
}

// ---- when -------------------------------------------------------------------------------------------------------------------------------------

struct Step { bool leave; };
constexpr int AliveFrames = 25 * static_cast<int>(VaultIn::AliveEvery / VaultIn::Second);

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
			const auto list = SkItemBytes::LookAtList(Sv.context, game);
			Log("the game's list of item numbers: " + (list.good ? "it can be emptied before an item is made, " + std::to_string(list.count) + " on it now"
				: "it can NOT be emptied, " + list.why + ". Equip puts nothing into the vault, and nothing comes out twice in one game") + " (where the game empties it: " + SkItemBytes::ListWitness(Sv.context) + ")");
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
		if (Now == Phase::Running) {
			if (CloseAt != 0 && Frames >= CloseAt) {
				CloseAt = 0;
				CloseCopy();
			}
			if (GotAt != 0 && Frames >= GotAt) {
				GotAt = 0;
				GotBefore.clear();
				(void)WriteGot();
			}
			WatchGolems();
			if (Frames % AliveFrames == 0) FileAlive();
			if (Frames % GearFrames == 0) (void)Sv.units->withNativePlayer(Sv.context, Player, OnGear, nullptr);
			return;
		}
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
	Now         = Phase::None;
	HaveData    = false;
	Trying      = false;
	CloseAt     = 0;
	GotAt       = 0;
	NotLookedAt = 0;
	InsKnown    = false;
	try {
		Ins.clear();
		GotBefore.clear();
		Saves.clear();
		Mine.clear();
		OldGolems.clear();
		Gear.clear();
		GameBegins();
		GearSlowest = 0;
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
	Saves        = ReadSaves();   // now: the game writes this character's file again in a moment. ReadSaves throws nothing
}

// From here on the copy counts as "was there in a game": the mark is saved with the character and goes away with the next copy. A game that never gets to
// compare (his items can not be read, he leaves in the first moment) so leaves a copy behind that is not trusted any more.
void MarkCopy() {
	std::string value;
	CopyHead    head {};
	NotLookedAt = 0;
	if (CharRead("copy.old", value) && value.size() == 8) std::memcpy(&NotLookedAt, value.data(), 8);
	if (!CharRead("copy", value) || value.size() != sizeof(head)) return;
	std::memcpy(&head, value.data(), sizeof(head));
	if (head.valid != 1 || head.number == NotLookedAt) return;
	value.clear();
	Put(value, head.number);
	(void)CharWrite("copy.old", value);
}

void __cdecl OnPlayer(const D2RL::PluginContext*, const Life::HostPlayerEvent* event, void*) noexcept {
	try {
		if (!HaveData || event->player != Player) return;
		if (event->kind == Life::HostEventKind::PlayerJoined) ChatWaits();
		if (event->kind == Life::HostEventKind::PlayerLoaded) NewCharacter = (event->flags & Life::HostPlayerNewCharacter) != 0;
		if (event->kind == Life::HostEventKind::PlayerJoined && Now == Phase::None) {
			Frames = 0;
			MarkCopy();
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
		for (const bool lost : {true, false}) if (words.rfind(lost ? "lost " : "sold ", 0) == 0) {
			Answered({static_cast<std::uint32_t>(std::strtoul(words.c_str() + 5, nullptr, 10))}, lost);
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (words == "open") {
			VaultWindowToggle();
			return D2RL::ConsoleCommandResult::Handled;
		}
		Say("Skorbis Safeguards vault, " + Status());
		Say(std::string("  The Iron Golem's item comes into the vault: ") + (KeepGolems() ? "yes" : "no (the switch is in the Skorbis QoL Bundle: Iron Golem)"));
		Say("  " + VaultButtonStatus());
		const auto list = List();
		for (const auto& one : list) {
			const auto& f = one.item.facts;
			Say("  " + std::to_string(one.id) + "  " + WordsOf(one.item).name + "  -  " + PlaceText(f) + ", " + one.item.who);
		}
		const auto notes  = Filed();
		const auto coming = [](const Entry& e) { return e.state == State::Coming && !e.back; };   // in the vault, but not to be taken yet. All other notes are only for the next start
		for (const auto& one : notes) if (coming(one)) Say("  " + std::to_string(one.id) + "  " + WordsOf(one.item).name + "  -  put in by Equip. It can be taken out when " + one.to + " left the game once and came back");
		const auto waits = Mode().empty() ? std::vector<Entry>() : Waits(Who());
		const bool more  = !waits.empty() || std::any_of(notes.begin(), notes.end(), coming);
		Say(list.empty() ? more ? "  Nothing can be taken out now." : "  The vault is empty." : "  The window: skvault open. Take one out: skvault take <number>");
		if (!waits.empty()) Say("  Not sure, please say what happened: skvault lost <number> or skvault sold <number>");
		for (const auto& one : waits) Say("  " + std::to_string(one.id) + "  " + WordsOf(one.item).name + "  -  " + PlaceText(one.item.facts) + ", " + (one.to.empty() ? std::string("for all characters") : one.to));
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
	if (f.container == FromGolem) return "an Iron Golem";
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

// ---- for vault_armory.cpp ----

auto OwnPlayer() -> D2RL::PlayerHandle { return Player; }
auto NotesKnown() -> bool { return InsKnown; }

auto NoteIn(std::uint32_t id, bool on) -> bool {
	const auto before = Ins;
	std::erase(Ins, id);
	if (on) Ins.push_back(id);
	if (WriteIns()) return true;
	Ins = before;
	return false;
}

auto ReadOne(void* game, void* player, const Itm::ItemInfo& info, Item& item) -> bool {
	Seen one;
	if (!Make(game, player, info, false, one)) return false;
	item = std::move(one.item);
	return true;
}

auto MarkFor(const Item& item) -> ItemMark { return MarkOf(item); }

auto LikesOf(void* game, void* player, const Item& item, bool golem) -> Likes {
	Likes            out;
	Found            found;
	const Mark       mark = MarkOf(item);
	D2RL::UnitHandle me   = D2RL::InvalidUnitHandle;
	out.unsure = Sv.units->handleFromPlayer(Sv.context, Player, &me) != D2RL::Units::Result::Success || Sv.inventory->forEachInventoryItem(Sv.context, Player, nullptr, Collect, &found) != D2RL::Inventory::Result::Success;
	// the cursor by itself: an item in the hand must never look like one that is gone
	D2RL::ItemHandle hand = D2RL::InvalidItemHandle;
	const auto       held = Sv.inventory->getCursorItem(Sv.context, Player, &hand);
	if (held == D2RL::Inventory::Result::Success) {
		Itm::ItemInfo info {};
		info.structSize = Itm::ItemInfoSize;
		if (Sv.items->getItemInfo(Sv.context, hand, &info) != Itm::Result::Success) out.unsure = true;
		else if (std::none_of(found.list.begin(), found.list.end(), [&](const Itm::ItemInfo& i) { return i.runtimeId == info.runtimeId; })) found.list.push_back(info);
	} else if (held != D2RL::Inventory::Result::NotFound) out.unsure = true;
	std::vector<D2RL::UnitHandle> others;
	for (const auto& merc : Mercs()) if (D2RL::UnitHandle one = D2RL::InvalidUnitHandle; Sv.units->handleFromIdentity(Sv.context, &merc.identity, &one) == D2RL::Units::Result::Success) others.push_back(one);
	bool blindCorpse = false;                                // that one never got what he wears now
	Corpses(me, others, blindCorpse);
	for (const auto one : others) (void)Sv.inventory->forEachItemOfUnit(Sv.context, one, Itm::AllItemContainers, Collect, &found, nullptr);
	for (const auto& info : found.list) {
		if (info.code != item.facts.code || info.generationSeed != item.facts.generationSeed) continue;
		if (std::get<0>(mark) != 1) {                          // no seed: only its bytes tell
			Seen one;
			if (!Make(game, player, info, false, one)) {
				if (one.item.facts.quality == item.facts.quality) out.unsure = true;
				continue;
			}
			if (MarkOf(one.item, one.same) != mark) continue;
		}
		++out.count;
		out.info = info;
	}
	if (const auto his = golem ? GolemOf(game, player) : HisGolem {}; his.there) {   // also when his switch is off
		Found            made;
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		if (Sv.units->handleFromIdentity(Sv.context, &his.unit, &unit) != D2RL::Units::Result::Success || Sv.inventory->forEachItemOfUnit(Sv.context, unit, Itm::AllItemContainers, Collect, &made, nullptr) != D2RL::Inventory::Result::Success || made.list.empty()) out.unsure = true;
		for (const auto& info : made.list) if (info.code == item.facts.code && info.generationSeed == item.facts.generationSeed) {
			Seen       one;
			const bool read = std::get<0>(mark) == 1 || Make(game, player, info, false, one, true);
			if (!read) out.unsure = true;
			else if (std::get<0>(mark) == 1 || MarkOf(one.item, one.same) == mark) ++out.count;
		}
	}
	return out;
}

auto BackOf(const Item& item) -> std::uint32_t {
	const Mark mark = MarkOf(item);
	for (const auto& one : FileOf(Who())) if (one.back && one.item.facts.code == item.facts.code && MarkOf(one.item) == mark) return one.id;
	return 0;
}

auto KnownElsewhere(const Item& item) -> std::string {
	const Mark mark = MarkOf(item);
	const auto same = [&](const Item& one) { return one.facts.code == item.facts.code && MarkOf(one) == mark; };
	for (const auto& one : Filed()) if (one.state != State::Here && !one.back && same(one.item)) return one.state == State::Waiting ? "the vault is not sure about one like it" : one.state == State::Out ? "it was in there a moment ago, leave the game and come back first" : "one like it is on its way into the vault";
	for (const auto& one : FileOf(Who())) if (!one.back && same(one.item)) return "the vault still waits for one like it";   // from before he was turned into another version of the game
	if (InVault(mark) != 0) return "one like it is in the vault";
	for (const auto& one : Waits(Name)) if (same(one.item)) return "the vault is not sure about one like it";
	for (const auto& one : Hidden) if (same(one.item)) return "one like it lies on a hidden shared page";
	if (Elsewhere(Mode(), KeyName(Name), true).count(mark) != 0) return "another character has one like it";
	return "";
}

auto Who() -> std::string {
	std::lock_guard<std::mutex> guard(WhoLock);
	return Name;
}

// When was the character's save written (seconds since 1970)? 0 = there is none, -1 = not known: only when the save of the one who plays is in that
// folder too we know that we look in the right place.
auto SaveTime(const std::string& who) -> std::int64_t {
#ifdef _WIN32
	try {
		const std::filesystem::path base = SaveFolder();
		if (base.empty()) return -1;
		if (!std::filesystem::exists(base / U8(Who() + ".d2s"))) return -1;
		const auto file = base / U8(who + ".d2s");
		if (!std::filesystem::exists(file)) return 0;
		return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::clock_cast<std::chrono::system_clock>(std::filesystem::last_write_time(file)).time_since_epoch()).count();
	} catch (...) {
	}
#endif
	(void)who;
	return -1;
}

auto WaitsFor(const Entry& entry) -> std::string {
	if (entry.item.facts.container != FromGolem || entry.item.who == Who()) return "";
	for (const auto& one : ReadBrought(GolemKey(entry.item.who))) if (one.id == entry.id) {
		const auto time = SaveTime(entry.item.who);
		if (time == 0 || (one.left != 0 && (time < 0 || time >= one.left))) return "";
		return entry.item.who;
	}
	return "";
}

void Answered(const std::vector<std::uint32_t>& ids, bool lost) {
	{
		std::lock_guard<std::mutex> guard(ReplyLock);
		Replies.push_back({ids, lost, "", ""});
	}
	if (Sv.threads->runOnGameThread(Sv.context, OnReplies, nullptr) == D2RL::Threads::Result::Success) return;
	{
		std::lock_guard<std::mutex> guard(ReplyLock);
		Replies.clear();
	}
	Tell("Vault: you can answer only in your own game.");
}

void Taken(std::uint32_t id) {
	if (Entry entry; Find(id, entry) && std::erase_if(JustIn, [&](const Fresh& one) { return SameItem(one.item, entry.item); }) != 0) KeepAlive();
	Got.push_back(id);
	if (!WriteGot() && VaultIn::Ours(id)) FileDoubt(id);        // else his next start would say: not saved with him
}

void GuestLook() noexcept {
	try {
		static auto              last = std::chrono::steady_clock::time_point {};
		D2RL::Units::SessionInfo session {};
		session.structSize = D2RL::Units::SessionInfoSize;
		if (!Ready || std::chrono::steady_clock::now() - last < std::chrono::seconds(5) || Sv.units->getSessionInfo(Sv.context, &session) != D2RL::Units::Result::Success || session.role != D2RL::Units::SessionRole::MultiplayerClient) return;
		D2RL::UnitHandle        unit = D2RL::InvalidUnitHandle;
		D2RL::Units::PlayerInfo info {};
		info.structSize = D2RL::Units::PlayerInfoSize;
		if (Sv.units->getLocalPlayer(Sv.context, &unit) != D2RL::Units::Result::Success || Sv.units->getPlayerInfo(Sv.context, unit, &info) != D2RL::Units::Result::Success || info.name[0] == 0) return;
		last = std::chrono::steady_clock::now();
		std::string value;
		Put(value, static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count()));
		(void)SharedWrite("c." + KeyName(info.name), value);
	} catch (...) {
	}
}

auto Works() noexcept -> bool { return Ready; }

auto Status() -> std::string {
	if (!Ready) return "OFF: " + WhyNot;
	const auto  mode   = Mode();
	std::size_t coming = 0;
	std::string whose;
	for (const auto& one : Filed()) if (one.state == State::Coming && !one.back) {
		++coming;
		if (whose.find(one.to) == std::string::npos) whose += (whose.empty() ? "" : ", ") + one.to;
	}
	const std::string more = !FileGood() ? ". Equip can put nothing in: armory.skvault can not be read or written" : coming == 0 ? std::string() : ", " + std::to_string(coming) + " more from Equip: " + whose + " must leave the game once and come back first";
	return (mode.empty() ? std::string("no character yet") : (mode.rfind("hc", 0) == 0 ? "hardcore, " : "softcore, ") + Count(List().size(), "entry", "entries")) + more + ". Last look: " + LastLook;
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
		if (SkCall::May(context, PetRva, PetBytes)) PetOf = reinterpret_cast<PetFn>(context->exeBase + PetRva);
		else context->LogInfo("Vault: the game code is different, the Iron Golem's item can not be followed.");
		if (Ready) FileOpen();
		// once every plugin is loaded: the switch for the Iron Golem, and the Armory
		VaultArmoryInit(context);
		if (threads->runOnUiThread(context, AskForGolems, nullptr) != D2RL::Threads::Result::Success) AskForGolems(context, nullptr);
		(void)context->RegisterConsoleCommand("skvault", Command, "Skorbis Safeguards: items the game could not keep. skvault = the list, skvault open = the window, skvault take <number> = one into your inventory, skvault lost <number> / sold <number> = your answer to what the vault is not sure about.");
		context->LogInfo(("Vault: " + std::string(Ready ? "ready" : "OFF: " + WhyNot) + " (console: skvault).").c_str());
	} catch (...) {
		Ready = false;
	}
}
