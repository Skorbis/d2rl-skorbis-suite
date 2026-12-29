// Checks plugin/src/vault.cpp + vault_rescue.cpp without the game: a small stand-in for the loader keeps items, saves, the data files and the clock, and
// plays games with and without the bundle, crashes and old saves put back. What the real game does is only known in the game.
// Build and run in an empty folder (S = the SDK's include folder, P = plugin/src):
//   cl /nologo /std:c++20 /EHsc /IS /IP /DPART=1 /Fo1.obj /c test_vault_rescue.cpp, the same with 2 and 3 (/DPART=2 /Fo2.obj ...), cl /nologo /std:c++20 /EHsc /IS /c P\vault_in.cpp P\vault_disk.cpp P\vault_armory.cpp,
//   then cl 1.obj 2.obj 3.obj vault_in.obj vault_disk.obj vault_armory.obj shell32.lib ole32.lib /Fe:t.exe && t.exe
#include <D2RLPlugin/api.h>
#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/diagnostics.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/plugin_data.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <chrono>
#include <filesystem>

extern std::int64_t TestNow;   // 100 ns since 1970
namespace std::chrono {
struct TestClock {
	using period = system_clock::period;
	static auto now() -> system_clock::time_point { return system_clock::time_point(system_clock::duration(TestNow)); }
};
template <typename T, typename A> auto TestCast(const A& a) { return clock_cast<system_clock>(a); }
}  // namespace std::chrono

#if PART == 1
#define system_clock TestClock
#include "vault.cpp"
#elif PART == 2
#define system_clock TestClock
#define clock_cast TestCast
#include "vault_rescue.cpp"
#else

#include "sk_item_bytes.cpp"   // all of it is the real code: the pretend game has its functions at the addresses that code calls
#include "safeguards.h"
#include "vault.h"
#include "armory_vault_api.h"
#include "iron_golem_api.h"

#include <array>
#include <cstdio>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <set>

namespace Data = D2RL::PluginData;
namespace Life = D2RL::Lifecycle;
namespace Itm  = D2RL::Items;
using Box = Itm::ItemContainer;

std::int64_t TestNow = 1'800'000'000LL * 10'000'000 + 5'000'000;
constexpr std::int64_t Sec = 10'000'000;

const D2RL::WidgetService* widgets = nullptr;
const D2RL::ThreadService* threads = nullptr;
void VaultWindowToggle() noexcept {}
auto VaultButtonStatus() -> std::string { return ""; }
namespace Vault {
void RowInit(const D2RL::PluginContext*) noexcept {}
void RowUnload() noexcept {}
}  // namespace Vault

// ---- the world ----
struct Fake { std::string name, bytes; std::uint32_t code = 0, seed = 0, quantity = 1; Box box = Box::Inventory; int tab = -1, x = 0, y = 0; std::uint32_t id = 0; bool merc = false; std::vector<std::string> pile = {}; bool corpse = false; std::vector<Fake> sockets = {}; bool golem = false; };   // golem: an Iron Golem is made of it. merc: worn by the mercenary, x = the slot. pile: a kind on the stash's own page (tab -1), which ones lie there
bool PilesReadable = true;
using Fakes = std::vector<Fake>;
using Store = std::map<std::string, std::string>;
struct Man { Fakes items; std::int64_t gold = 1000; std::int64_t time = 0; bool hard = false; int bank = 3; Store data; std::uint32_t flags = Data::CharacterDataNoFile; };
std::uint32_t                MercAct = 2;                  // of the game's own mercenary
std::map<std::string, Man>   Disk;
std::map<bool, Fakes>        StashDisk;
Store                        SharedDisk, Shared;
Man                          Live;
Fakes                        Stash;
std::string                  Who;
std::uint32_t                Pages = 5;
bool                         New = false, Unreadable = false;
enum class Gear { Fine, NoMerc, NoItems, NoBytes };      // what can not be had of the mercenary: nothing, himself, his items, their bytes
Gear                         MercGear = Gear::Fine;
bool                         MercHere = true;
constexpr std::uint32_t      MercUnit = 50, BodyUnit = 51;
std::uint32_t                GolemUnit = 0;               // his living golem, 0 = none
const SkArmoryVault::Vault*  Vlt = nullptr;                // what the vault offers the Armory
struct { bool cursor = false, destroy = false, answer = false, on = false, make = false, see = false, body = false, data = false, place = false; } No;   // the game refuses: onto the cursor, destroy (and says yes), destroy (does it, says no), onto the body, to make one; "see": his items can not be listed; "body": his corpse can not be read
std::filesystem::path        Folder;
std::vector<std::string>     Lines;
std::deque<std::pair<D2RL::Threads::Callback, void*>> Later;
std::uint32_t                NextUnit = 100;
std::uint64_t                Games = 0;
std::mt19937                 Dice {7};
D2RL::PluginContext          Ctx {};
Data::CharacterDataCallback  OnData = nullptr;
Life::HostGameCallback       OnGame = nullptr;
Life::HostPlayerCallback     OnPlayer = nullptr;
D2RL::Threads::HostFrameCallback OnFrame = nullptr;

auto Code(const char* text) -> std::uint32_t { std::uint32_t c = 0x20202020; std::memcpy(&c, text, std::strlen(text)); return c; }
auto Everything() -> std::vector<Fake*> {
	std::vector<Fake*> out;
	for (auto* list : {&Live.items, &Stash}) for (auto& one : *list) out.push_back(&one);
	return out;
}
void Lay(Fake& one, Box box, int tab, int x, int y) {
	one.box = box; one.tab = tab; one.x = x; one.y = y; one.merc = false;
	SkItemBytes::WritePlace(one.bytes, {0, 0, x, y, box == Box::Inventory ? 1 : box == Box::CustomPage ? SkItemBytes::PagePlugin : 5});
}
// Whose the page of the charms is: 32 bytes that the loader makes from the plugin (Raw, all of them can be anything), and it writes them into every item that
// lies there, behind the first 5 bytes. Nothing in front of them says that they are there. Both seen in the game, 3.4.95032 with loader 1.4.2-beta.
auto Raw(const char* hex) -> std::string { std::string out; for (; hex[0] != 0; hex += 2) out += static_cast<char>(std::stoi(std::string(hex, 2), nullptr, 16)); return out; }
// SHA-256 of "plugin id, zero byte, page id": skorbis-ui-bundle + charms, skorbis-qol-bundle + charms, charm-inv + charm-inv (Dimentio's)
const std::string HolderUi  = Raw("87ddef70577c6085ec6fdbe15868595776a705380249af4a3d4703bbdb2e1a48"), HolderQol = Raw("0a2c22722b7404fa4822b4385d0e373731b2e14cd41dd7e3523f3439575be732"),
	HolderHis = Raw("4de1439f42147475145cfe69436aa34ec602b167a1174de514a3447329fc54b9");
// What the loader makes of an item on a plugin's page: the bit after the first 5 bytes on, then the 256 bits of the owner, then the item goes on one bit later.
auto Owned(const std::string& item, const std::string& owner) -> std::string {
	std::string out = item.substr(0, 5);
	int carry = 1;
	for (const char one : owner) { const int v = static_cast<unsigned char>(one); out.push_back(static_cast<char>((v << 1 | carry) & 0xFF)); carry = v >> 7; }
	out.push_back(static_cast<char>((item[5] & ~1) | carry));
	return out + item.substr(6);
}
std::string       Holder    = HolderUi;
int               Lies      = 0;                           // the bytes of a charm say a place so many cells beside the right one
void Wear(Fake& one, int slot) {   // on the mercenary
	one.box = Box::Equipment; one.tab = -1; one.x = slot; one.y = 0; one.merc = true;
	SkItemBytes::WritePlace(one.bytes, {SkItemBytes::ModeWorn, slot, 0, 0, 0});
}
// The bytes of an item: 8 = how many things are in its sockets (they come after it, each with bytes of its own), 9 = 1: it has no number, 12 to 27 = its number.
constexpr std::size_t ByteFilled = 8, BytePlain = 9, NumberAt = 12, NumberSize = 16, FullSize = 36;
auto Make(const char* code, std::uint32_t seed, Box box, int tab, int x, int y) -> Fake {
	Fake one;
	one.name = std::string("the ") + code + " " + std::to_string(seed);
	one.code = Code(code);
	one.seed = seed;
	one.id   = NextUnit++;
	one.bytes.assign(36, '\0');
	for (std::size_t i = 0; const unsigned char head : {0x10, 0x00, 0x88, 0x00, 0x06, 0x0A}) one.bytes[i++] = static_cast<char>(head);   // as the game writes it
	for (std::size_t i = 12; i < one.bytes.size(); ++i) one.bytes[i] = static_cast<char>(Dice());
	Lay(one, box, tab, x, y);
	return one;
}
auto NumberOf(const std::string& bytes, std::size_t at = 0) -> std::string { return bytes[at + BytePlain] != 0 ? std::string() : bytes.substr(at + NumberAt, NumberSize); }
auto BytesOf(const Fake& f) -> std::string {
	std::string out = f.bytes;
	out[ByteFilled] = static_cast<char>(f.sockets.size());
	for (const auto& one : f.sockets) out += BytesOf(one);
	return out;
}
void Plain(Fake& f) { f.bytes = f.bytes.substr(0, NumberAt) + f.bytes.substr(NumberAt + NumberSize); f.bytes[BytePlain] = 1; }   // a potion without a number of its own
constexpr char RedMark = 0x40;                             // in byte 1: "may not be worn", it was red
constexpr char BrokenMark = 0x01;                          // in byte 1: no durability left
int            Strength = 100;                             // his, and what an item needs (by name)
std::map<std::string, int> Heavy;
auto Refused(const Fake& f) -> bool { const auto at = Heavy.find(f.name); return (f.bytes[1] & (RedMark | BrokenMark)) != 0 || (at != Heavy.end() && at->second > Strength); }   // the loader does not put it on
constexpr char ShopMark = 0x20;                            // in byte 1: bought in a shop or made by the console
auto Info(const Fake& f) -> Itm::ItemInfo {
	Itm::ItemInfo i {};
	i.structSize = Itm::ItemInfoSize;
	i.code = f.code; i.classId = f.code; i.runtimeId = f.id; i.container = f.box; i.inventoryPage = f.box == Box::Inventory ? 0 : 4; i.sharedStashPage = static_cast<std::uint32_t>(f.tab); i.x = f.x; i.y = f.y;
	i.quality = Itm::Quality::Normal; i.quantity = static_cast<int>(f.quantity); i.generationSeed = f.seed; i.unit = f.id; i.width = 1; i.height = 1; i.qualityRecordId = -1;
	if (f.box == Box::Equipment) i.bodyLocation = f.x;
	i.nativeFlags = ((f.bytes[1] & RedMark) != 0 ? Itm::ItemFlagNoEquip : 0U) | ((f.bytes[1] & BrokenMark) != 0 ? Itm::ItemFlagBroken : 0U);
	i.socketCount = i.socketedItemCount = static_cast<std::uint32_t>(f.sockets.size());
	i.handle = f.id; i.owner = f.merc ? MercUnit : f.corpse ? BodyUnit : 1;
	return i;
}

// ---- the game ----
//
// Its list of item numbers, where the game has it: in the game object, pointer + count + room. Every item the reader makes goes on it, each one in a socket too.
// On it already = that one is deleted (an item with all that is in it, or only the rune out of its socket), and the reader still says that all is fine. Only the
// game empties the whole list, before and after it loads a character. No item is taken off it when it is destroyed.
constexpr std::size_t ListAt = 0x1AA68;
struct List { char* first; std::uint64_t count, room; };
std::vector<char>     GameObject;                          // new with every game
std::vector<char>     Numbers;                             // the memory of the list
std::uint64_t         RoomMark = 0;                        // the top bit of "room" has a meaning of its own
D2RL::ConsoleCommandCallback Typed = nullptr;             // skvault
int                   Deleted = 0;                         // by the reader, in this test

auto TheList() -> List& { return *reinterpret_cast<List*>(GameObject.data() + ListAt); }
void NewGameObject() {
	GameObject.assign(0x1B000, 0);
	Numbers.clear();
}
void GameEmpties() { TheList().count = 0; }                // the game itself, around every load
auto OnList(const std::string& number) -> bool {
	const List& list = TheList();
	for (std::uint64_t i = 0; i < list.count; ++i) if (std::memcmp(list.first + i * NumberSize, number.data(), NumberSize) == 0) return true;
	return false;
}
void PutOnList(const std::string& number) {
	List& list = TheList();
	if (list.count == (list.room & ~(1ULL << 63))) {
		Numbers.resize((list.count + 8) * NumberSize * 2);
		list.first = Numbers.data();
		list.room  = (Numbers.size() / NumberSize) | RoomMark;
	}
	std::uint64_t at = 0;                                  // sorted
	while (at < list.count && std::memcmp(list.first + at * NumberSize, number.data(), NumberSize) < 0) ++at;
	std::memmove(list.first + (at + 1) * NumberSize, list.first + at * NumberSize, (list.count - at) * NumberSize);
	std::memcpy(list.first + at * NumberSize, number.data(), NumberSize);
	++list.count;
}

struct Kind { std::string name; std::uint32_t code = 0, seed = 0, quantity = 1; };
std::map<std::string, Kind> Kinds;                         // number (or what stands for it) -> what the stand-in does not have in the bytes. Every item the vault has was written once
auto KeyOf(const std::string& bytes) -> std::string { return NumberOf(bytes).empty() ? bytes.substr(NumberAt, 8) : NumberOf(bytes); }
void Learn(const Fake& f) {
	Kinds[KeyOf(f.bytes)] = {f.name, f.code, f.seed, f.quantity};
	for (const auto& one : f.sockets) Learn(one);
}

// one item with what is in it; false = the game deleted it
auto ReadFake(const std::string& bytes, std::size_t& at, Fake& out) -> bool {
	const std::size_t size = bytes[at + BytePlain] != 0 ? FullSize - NumberSize : FullSize;
	out           = {};
	out.id        = NextUnit++;
	out.bytes     = bytes.substr(at, size);
	const int  in = out.bytes[ByteFilled];
	const auto it = Kinds.find(KeyOf(out.bytes));
	if (it != Kinds.end()) { out.name = it->second.name; out.code = it->second.code; out.seed = it->second.seed; out.quantity = it->second.quantity; }
	out.bytes[1] = static_cast<char>(out.bytes[1] & ~ShopMark);
	at += size;
	const std::string number = NumberOf(out.bytes);
	const bool        good   = number.empty() || !OnList(number);
	if (good && !number.empty()) PutOnList(number);
	for (int i = 0; i < in; ++i) if (Fake one; ReadFake(bytes, at, one)) out.sockets.push_back(std::move(one));
	if (!good) ++Deleted;
	return good;
}
auto __fastcall GameReads(void* game, void*, const char* bytes, std::uint32_t, int size, int, int* used) -> int {
	const std::string list(bytes, static_cast<std::size_t>(size));
	std::size_t       at = 4;
	Fake              one;
	if (No.make) return 1;
	if (game != GameObject.data() || list.compare(0, 4, std::string("JM\x01\0", 4)) != 0) return 2;
	const bool good = ReadFake(list, at, one);
	*used = static_cast<int>(at);
	if (!good) return 0;
	SkItemBytes::Place place;
	(void)SkItemBytes::ReadPlace(one.bytes, place);
	const bool worn = place.mode == SkItemBytes::ModeWorn;
	one.box = worn ? Box::Equipment : Box::Inventory; one.x = worn ? place.body : place.x; one.y = worn ? 0 : place.y;
	if (std::any_of(Live.items.begin(), Live.items.end(), [&](const Fake& f) { return !f.merc && !f.corpse && !f.golem && f.box == one.box && f.x == one.x && f.y == one.y; })) return 0;   // its spot is taken: deleted without a word
	Live.items.push_back(std::move(one));
	return 0;
}
auto __fastcall GameWrites(void*, void* owner, void* item, char* to, int room, int, int, void*) -> int {
	const auto& one = *static_cast<Fake*>(item);
	if (owner == nullptr || (one.merc && MercGear == Gear::NoBytes)) return 0;
	Learn(one);
	auto bytes = BytesOf(one);
	if (one.box == Box::CustomPage) {
		if (Lies != 0) SkItemBytes::WritePlace(bytes, {0, 0, one.x + Lies, one.y, SkItemBytes::PagePlugin});
		bytes = Owned(bytes, Holder);
	}
	if (static_cast<int>(bytes.size()) > room) return 0;
	std::memcpy(to, bytes.data(), bytes.size());
	return static_cast<int>(bytes.size());
}
auto __fastcall GameWritesAll(void*, void*, char**, char*, int, int, int) -> int { return 1; }   // the vault does not use it
auto __fastcall GamePet(void*, void*, int, int) -> void* { return GolemUnit != 0 ? &GolemUnit : nullptr; }

// The code of the pretend game: a jump at each address we call, and the bytes of the places we look at.
char*                   Code0 = nullptr;                    // its first byte
constexpr std::uint64_t WitnessList = 0x422AD3, WitnessZero = 0x483C27;
constexpr unsigned char BytesList[] = {0x49, 0x8D, 0x8F, 0x68, 0xAA, 0x01, 0x00, 0x49, 0x8B, 0xD5, 0xE8}, BytesZero[] = {0x49, 0x89, 0xB6, 0x70, 0xAA, 0x01, 0x00};
bool                    Hooked = false;                    // another plugin has a hook where the first witness stands
void Program() {
	Code0 = static_cast<char*>(VirtualAlloc(nullptr, 0x1000000, MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	const auto at   = [](std::uint64_t rva) { VirtualAlloc(Code0 + rva, 64, MEM_COMMIT, PAGE_EXECUTE_READWRITE); return Code0 + rva; };
	const auto jump = [&](std::uint64_t rva, void* to) {
		char* const code = at(rva);
		std::memcpy(code, "\x48\xB8", 2); std::memcpy(code + 2, &to, 8); std::memcpy(code + 10, "\xFF\xE0", 2);
	};
	jump(SkItemBytes::ReadItems.rva, reinterpret_cast<void*>(GameReads));
	jump(SkItemBytes::WriteItem.rva, reinterpret_cast<void*>(GameWrites));
	jump(SkItemBytes::WriteItems.rva, reinterpret_cast<void*>(GameWritesAll));
	jump(0x4FF1A0, reinterpret_cast<void*>(GamePet));
	std::memcpy(at(WitnessList), BytesList, sizeof(BytesList));
	std::memcpy(at(WitnessZero), BytesZero, sizeof(BytesZero));
}
void Witness(bool good) { Code0[WitnessList + 3] = static_cast<char>(good ? 0x68 : 0x70); }   // wrong = another version of the game, where the list is somewhere else
auto __cdecl CheckBytes(const D2RL::PluginContext*, std::uint64_t rva, const void* bytes, std::uint32_t size) noexcept -> bool {
	for (const auto one : {SkItemBytes::ReadItems.rva, SkItemBytes::WriteItem.rva, SkItemBytes::WriteItems.rva, std::uint64_t {0x4FF1A0}}) if (rva == one) return true;   // there our jumps stand
	return (rva == WitnessList || rva == WitnessZero) && std::memcmp(Code0 + rva, bytes, size) == 0;
}

// ---- the loader ----
auto StoreOf(const Data::Target* t) -> Store& { return t->scope == Data::Scope::Shared ? Shared : Live.data; }
auto Services(D2RL::ServiceId id) -> const void* {
	static D2RL::PluginDataService data {};
	static D2RL::UnitService       units {};
	static D2RL::InventoryService  bag {};
	static D2RL::ItemService       items {};
	static D2RL::StatService       stats {};
	static D2RL::ThreadService     thread {};
	static D2RL::LifecycleService  life {};
	static D2RL::ChatCommandService chat {};
	static D2RL::PluginCommunicationService comm {};
	static bool ready = false;
	if (!ready) {
		ready = true;
		const auto size = [](auto&... one) { ((one.serviceSize = sizeof(one), one.serviceVersion = std::remove_cvref_t<decltype(one)>::AbiVersion), ...); };
		size(data, units, bag, items, stats, thread, life, chat);
		data.setData = [](const D2RL::PluginContext*, const Data::Target* t, const char* key, const void* bytes, std::uint32_t size) noexcept { if (No.data && std::strcmp(key, "got") == 0) return Data::Result::LimitReached; StoreOf(t)[key].assign(static_cast<const char*>(bytes), size); return Data::Result::Success; };
		data.getData = [](const D2RL::PluginContext*, const Data::Target* t, const char* key, void* to, std::uint32_t room, std::uint32_t* size) noexcept {
			const auto at = StoreOf(t).find(key);
			if (at == StoreOf(t).end()) return Data::Result::NotFound;
			*size = static_cast<std::uint32_t>(at->second.size());
			if (to == nullptr || room < *size) return Data::Result::BufferTooSmall;
			std::memcpy(to, at->second.data(), *size);
			return Data::Result::Success;
		};
		data.removeData = [](const D2RL::PluginContext*, const Data::Target* t, const char* key) noexcept { StoreOf(t).erase(key); return Data::Result::Success; };
		data.forEachKey = [](const D2RL::PluginContext* c, const Data::Target* t, Data::KeyCallback call, void* user) noexcept { for (const auto& [k, v] : StoreOf(t)) if (!call(c, k.c_str(), static_cast<std::uint32_t>(v.size()), user)) break; return Data::Result::Success; };
		data.registerCharacterDataListener = [](const D2RL::PluginContext*, const Data::CharacterDataListener* l, Data::CharacterDataListenerHandle*) noexcept { OnData = l->callback; return Data::Result::Success; };
		using UR = D2RL::Units::Result;
		units.getLocalPlayer = [](const D2RL::PluginContext*, D2RL::UnitHandle* u) noexcept { *u = 1; return UR::Success; };
		units.toPlayerHandle = [](const D2RL::PluginContext*, D2RL::UnitHandle, D2RL::PlayerHandle* p) noexcept { *p = 2; return UR::Success; };
		units.handleFromPlayer = [](const D2RL::PluginContext*, D2RL::PlayerHandle, D2RL::UnitHandle* u) noexcept { *u = 1; return UR::Success; };
		units.toItemHandle = [](const D2RL::PluginContext*, D2RL::UnitHandle u, D2RL::ItemHandle* i) noexcept { *i = u; return UR::Success; };
		units.forEachUnit = [](const D2RL::PluginContext* c, const D2RL::Units::UnitQuery* q, D2RL::Units::UnitCallback call, void* user, std::uint32_t*) noexcept {
			D2RL::Units::UnitInfo merc {};
			merc.identity = {Life::UnitType::Monster, MercUnit, 338, 0};
			if (q->kindMask == D2RL::Units::KindPlayer) {
				D2RL::Units::UnitInfo man {};
				man.identity = {Life::UnitType::Player, 1, 0, 0};
				(void)call(c, &man, user);
				man.identity.id = BodyUnit;
				if (std::any_of(Live.items.begin(), Live.items.end(), [](const Fake& f) { return f.corpse; })) (void)call(c, &man, user);
				return UR::Success;
			}
			if (MercHere && q->kindMask == D2RL::Units::KindMonster && q->classId == D2RL::Units::InvalidUnitId) (void)call(c, &merc, user);
			return UR::Success;
		};
		units.handleFromIdentity = [](const D2RL::PluginContext*, const Life::UnitIdentity* i, D2RL::UnitHandle* u) noexcept { *u = i->id; return UR::Success; };
		units.handleFromNative = [](const D2RL::PluginContext*, const D2RL::Native::Unit* n, D2RL::UnitHandle* u) noexcept { *u = GolemUnit; return static_cast<const void*>(n) == &GolemUnit ? UR::Success : UR::NotFound; };
		units.getUnitInfo = [](const D2RL::PluginContext*, D2RL::UnitHandle u, D2RL::Units::UnitInfo* i) noexcept { if (u != GolemUnit || u == 0) return UR::NotFound; i->identity = {Life::UnitType::Monster, GolemUnit, 291, 0}; i->flags = 0; return UR::Success; };
		units.getMonsterInfo = [](const D2RL::PluginContext*, D2RL::UnitHandle, D2RL::Units::MonsterInfo* i) noexcept { i->hirelingAct = MercAct; return UR::Success; };
		units.forEachPlayer = [](const D2RL::PluginContext*, D2RL::Units::PlayerCallback, void*, std::uint32_t* n) noexcept { *n = 1; return UR::Success; };
		units.getPlayerInfo = [](const D2RL::PluginContext*, D2RL::UnitHandle, D2RL::Units::PlayerInfo* i) noexcept { std::snprintf(i->name, sizeof(i->name), "%s", Who.c_str()); i->flags = Live.hard ? D2RL::Units::PlayerHardcore : 0; return UR::Success; };
		units.getSessionInfo = [](const D2RL::PluginContext*, D2RL::Units::SessionInfo* i) noexcept { i->bank = static_cast<D2RL::DataTables::Bank>(Live.bank); i->generation = Games; return UR::Success; };
		units.withNativePlayer = [](const D2RL::PluginContext* c, D2RL::PlayerHandle, D2RL::Units::NativePlayerCallback call, void* user) noexcept { call(c, reinterpret_cast<D2RL::Native::Game*>(GameObject.data()), reinterpret_cast<D2RL::Native::Unit*>(8), user); return UR::Success; };
		units.withNativeUnit = [](const D2RL::PluginContext* c, D2RL::UnitHandle u, D2RL::Units::NativeUnitCallback call, void* user) noexcept {
			if (u == MercUnit && MercGear == Gear::Fine) call(c, reinterpret_cast<D2RL::Native::Game*>(GameObject.data()), reinterpret_cast<D2RL::Native::Unit*>(16), user);
			for (auto* one : Everything()) if (one->id == u && !(one->merc && MercGear == Gear::NoItems)) call(c, reinterpret_cast<D2RL::Native::Game*>(GameObject.data()), reinterpret_cast<D2RL::Native::Unit*>(one), user);
			return UR::Success;
		};
		using BR = D2RL::Inventory::Result;
		bag.forEachInventoryItem = [](const D2RL::PluginContext* c, D2RL::PlayerHandle, const D2RL::Inventory::ItemFilter*, D2RL::Inventory::ItemCallback call, void* user) noexcept {
			if (Unreadable || No.see) return BR::Unavailable;
			for (auto* one : Everything()) if (!one->merc && !one->corpse && !one->golem && one->tab < static_cast<int>(Pages)) { const auto info = Info(*one); (void)call(c, &info, user); }
			return BR::Success;
		};
		bag.forEachItemOfUnit = [](const D2RL::PluginContext* c, D2RL::UnitHandle u, std::uint32_t, D2RL::Inventory::ItemCallback call, void* user, std::uint32_t*) noexcept {
			if (u == BodyUnit && No.body) return BR::Unavailable;
			for (auto& one : Live.items) if (u == GolemUnit ? one.golem : u == BodyUnit ? one.corpse : u == MercUnit ? one.merc : one.box == Box::Inventory) { const auto info = Info(one); (void)call(c, &info, user); }
			return BR::Success;
		};
		bag.forEachAdvancedStashEntry = [](const D2RL::PluginContext* c, D2RL::UnitHandle, D2RL::Inventory::AdvancedStashCallback call, void* user, std::uint32_t*) noexcept {
			if (!PilesReadable) return BR::Unavailable;
			for (auto& one : Stash) if (one.tab < 0 && !one.pile.empty()) {
				D2RL::Inventory::AdvancedStashEntry e {};
				e.structSize = sizeof(e); e.classId = one.code; e.count = static_cast<std::uint32_t>(one.pile.size());
				(void)call(c, &e, user);
			}
			return BR::Success;
		};
		bag.getContainerInfo = [](const D2RL::PluginContext*, const Itm::ItemPlace* p, D2RL::Inventory::ContainerInfo* i) noexcept {
			if (p->container == Box::SharedStash) return p->page < Pages ? BR::Success : BR::NotFound;
			i->width = 10; i->height = 4; i->freeCells = 40;
			for (auto& one : Live.items) if (one.box == Box::Inventory) --i->freeCells;
			return BR::Success;
		};
		bag.getItemAtPlace = [](const D2RL::PluginContext*, const Itm::ItemPlace* p, D2RL::UnitHandle* u) noexcept { if (No.place) return BR::Unavailable;
			for (auto& one : Live.items) if (one.box == Box::Inventory && one.x == static_cast<int>(p->x) && one.y == static_cast<int>(p->y)) { *u = one.id; return BR::Success; }
			return BR::NotFound;
		};
		bag.getCursorItem = [](const D2RL::PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle* i) noexcept { for (auto& one : Live.items) if (one.box == Box::Cursor) { *i = one.id; return BR::Success; } return BR::NotFound; };
		bag.getEquippedItem = [](const D2RL::PluginContext*, D2RL::PlayerHandle, std::int32_t body, D2RL::ItemHandle* i) noexcept { for (auto& one : Live.items) if (one.box == Box::Equipment && !one.merc && !one.corpse && one.x == body) { *i = one.id; return BR::Success; } return BR::NotFound; };
		bag.getGoldLimits = [](const D2RL::PluginContext*, D2RL::UnitHandle, D2RL::Inventory::GoldLimits* l) noexcept { l->carried = 1'000'000; return BR::Success; };
		bag.resendInventory = [](const D2RL::PluginContext*, D2RL::PlayerHandle) noexcept { return BR::Success; };
		items.getItemInfoForUnit = [](const D2RL::PluginContext*, D2RL::UnitHandle u, Itm::ItemInfo* i) noexcept { for (auto* one : Everything()) if (one->id == u) { *i = Info(*one); return Itm::Result::Success; } return Itm::Result::NotFound; };
		items.getItemName = [](const D2RL::PluginContext*, D2RL::UnitHandle u, char* to, std::uint32_t size, std::uint32_t*) noexcept { for (auto* one : Everything()) if (one->id == u) { std::snprintf(to, size, "%s", one->name.c_str()); return Itm::Result::Success; } return Itm::Result::NotFound; };
		items.forEachSocketedItem = [](const D2RL::PluginContext*, D2RL::UnitHandle u, Itm::SocketedItemCallback, void*, std::uint32_t* n) noexcept { for (auto* one : Everything()) if (one->id == u) { *n = static_cast<std::uint32_t>(one->sockets.size()); return Itm::Result::Success; } return Itm::Result::NotFound; };
		items.getItemTooltipForUnit = items.getItemName;
		items.getItemRequirements = [](const D2RL::PluginContext*, D2RL::UnitHandle u, D2RL::UnitHandle, Itm::ItemRequirements* r) noexcept { for (auto* one : Everything()) if (one->id == u) { const auto at = Heavy.find(one->name); r->strength = at != Heavy.end() ? static_cast<std::uint32_t>(at->second) : 0; r->dexterity = 0; r->failedMask = 0; r->usable = 1; return Itm::Result::Success; } return Itm::Result::NotFound; };
		items.getItemInfo = [](const D2RL::PluginContext*, D2RL::ItemHandle u, Itm::ItemInfo* i) noexcept { for (auto* one : Everything()) if (one->id == u) { *i = Info(*one); return Itm::Result::Success; } return Itm::Result::NotFound; };
		items.executeExistingItemTransaction = [](const D2RL::PluginContext*, const Itm::ExistingItemTransaction* tx, Itm::ExistingItemTransactionResult*) noexcept {
			const auto& op = tx->operations[0];
			for (auto& one : Live.items) if (one.id == op.item) {
				if (std::any_of(Live.items.begin(), Live.items.end(), [&](const Fake& f) { return f.id != one.id && !f.merc && !f.corpse && !f.golem && f.box == op.place.container && (f.box == Box::Cursor || (f.box == Box::Equipment && f.x == static_cast<int>(op.place.x))); })) return Itm::Result::NoSpace;
				if (op.place.container == Box::Cursor) { if (No.cursor) return Itm::Result::Unavailable; one.box = Box::Cursor; one.x = one.y = 0; }
				if (op.place.container == Box::Equipment) { if (No.on || Refused(one)) return Itm::Result::NoSpace; one.box = Box::Equipment; one.x = static_cast<int>(op.place.x); one.y = 0; SkItemBytes::WritePlace(one.bytes, {SkItemBytes::ModeWorn, one.x, 0, 0, 0}); }
				return Itm::Result::Success;
			}
			return Itm::Result::StaleHandle;
		};
		items.destroyItem = [](const D2RL::PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle i, Itm::SocketedItemPolicy) noexcept {
			if (!No.destroy) std::erase_if(Live.items, [&](const Fake& f) { return f.id == i; });
			return No.answer ? Itm::Result::Unavailable : Itm::Result::Success;
		};
		stats.hasState = [](const D2RL::PluginContext*, D2RL::UnitHandle u, std::uint32_t state, bool* on) noexcept { *on = u == BodyUnit && state == 7; return D2RL::Stats::Result::Success; };
		comm.serviceSize = sizeof(comm); comm.serviceVersion = D2RL::PluginCommunicationService::AbiVersion;
		comm.acquireService = [](const D2RL::PluginContext*, const D2RL::PluginCommunication::AcquireServiceRequest* r, D2RL::PluginCommunication::AcquiredService* got) noexcept {
			static const SkArmoryVault::Table table {sizeof(SkArmoryVault::Table), [](const SkArmoryVault::Vault* v) noexcept { Vlt = v; }};
			static const SkGolem::Table golem {sizeof(SkGolem::Table), []() noexcept { return true; }, [](bool) noexcept {}};
			got->structSize = sizeof(*got);
			if (std::strcmp(r->name, SkGolem::ServiceName) == 0) { got->table = &golem; return D2RL::PluginCommunication::Result::Success; }
			if (std::strcmp(r->name, SkArmoryVault::ServiceName) != 0) return D2RL::PluginCommunication::Result::NotFound;
			got->table = &table;
			return D2RL::PluginCommunication::Result::Success;
		};
		stats.readStat = [](const D2RL::PluginContext*, D2RL::UnitHandle, std::uint32_t stat, std::uint32_t, D2RL::Stats::ValueKind, std::int32_t* v) noexcept { *v = stat == 14 ? static_cast<std::int32_t>(Live.gold) : stat == 0 ? Strength : 0; return D2RL::Stats::Result::Success; };
		stats.addStat = [](const D2RL::PluginContext*, D2RL::UnitHandle, std::uint32_t, std::uint32_t, std::int32_t by, std::int32_t*) noexcept { Live.gold += by; return D2RL::Stats::Result::Success; };
		thread.runOnUiThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback call, void* user) noexcept { Later.push_back({call, user}); return D2RL::Threads::Result::Success; };
		thread.runOnGameThread = thread.runOnUiThread;
		thread.registerHostFrameCallback = [](const D2RL::PluginContext*, const D2RL::Threads::HostFrameCallbackRegistration* r, D2RL::Threads::CallbackHandle*) noexcept { OnFrame = r->callback; return D2RL::Threads::Result::Success; };
		life.registerHostGameListener = [](const D2RL::PluginContext*, const Life::HostGameListener* l, Life::ListenerHandle*) noexcept { OnGame = l->callback; return Life::Result::Success; };
		life.registerHostPlayerListener = [](const D2RL::PluginContext*, const Life::HostPlayerListener* l, Life::ListenerHandle*) noexcept { OnPlayer = l->callback; return Life::Result::Success; };
		chat.postLocalLine = [](const D2RL::PluginContext*, const char*) noexcept { return std::remove_cvref_t<decltype(chat.postLocalLine(nullptr, nullptr))> {}; };
	}
	threads = &thread;
	static D2RL::DiagnosticsService look {};
	look.serviceSize = sizeof(look); look.serviceVersion = D2RL::DiagnosticsService::AbiVersion;
	look.enumerateModificationRanges = [](const D2RL::PluginContext*, const D2RL::Diagnostics::HookQuery* q, D2RL::Diagnostics::ModificationRange* to, std::uint32_t, std::uint32_t* n) noexcept {
		*n = q->rva == WitnessList ? 1 : 0;
		if (*n == 0) return D2RL::Diagnostics::Result::Success;
		to->structSize = sizeof(*to); to->rva = q->rva; to->size = q->expectedSize; to->state = D2RL::Diagnostics::ModificationState::Tracked; to->kind = D2RL::Diagnostics::ModificationKind::InlineHook; to->callThrough = D2RL::Diagnostics::CallThroughState::Yes;
		std::snprintf(to->ownerPluginId, sizeof(to->ownerPluginId), "some-plugin");
		return D2RL::Diagnostics::Result::Success;
	};
	switch (id) {
	case D2RL::PluginDataService::Id: return &data;
	case D2RL::UnitService::Id: return &units;
	case D2RL::InventoryService::Id: return &bag;
	case D2RL::ItemService::Id: return &items;
	case D2RL::StatService::Id: return &stats;
	case D2RL::ThreadService::Id: return &thread;
	case D2RL::LifecycleService::Id: return &life;
	case D2RL::ChatCommandService::Id: return &chat;
	case D2RL::PluginCommunicationService::Id: return &comm;
	case D2RL::DiagnosticsService::Id: return Hooked ? &look : nullptr;
	default: return nullptr;
	}
}

// ---- playing ----
void WriteSave(const std::string& who, const Man& man) {
	std::string head(200, '\0');
	const std::uint32_t mark = 0xAA55AA55, version = 0x69, time = static_cast<std::uint32_t>(man.time);
	std::memcpy(head.data(), &mark, 4);
	std::memcpy(head.data() + 4, &version, 4);
	head[20] = man.hard ? 4 : 0;
	std::memcpy(head.data() + 32, &time, 4);
	std::ofstream(Folder / (who + ".d2s"), std::ios::binary) << head;
	std::filesystem::last_write_time(Folder / (who + ".d2s"), std::chrono::clock_cast<std::chrono::file_clock>(std::chrono::system_clock::time_point(std::chrono::system_clock::duration(TestNow))));   // the clock of the pretend world
}
void Work() { for (int i = 0; i < 50 && !Later.empty(); ++i) { const auto one = Later.front(); Later.pop_front(); one.first(&Ctx, one.second); } }
std::deque<std::pair<std::int64_t, Store>> Past;           // the shared data as it was in this game: the loader writes it at most five seconds late
void Frames(int n) {
	for (int i = 0; i < n; ++i) {
		const D2RL::Threads::HostFrameEvent e {};
		OnFrame(&Ctx, &e, nullptr);
		TestNow += Sec / 25;
		Work();
		if (i % 25 == 24 && (Past.empty() || Past.back().second != Shared)) Past.push_back({TestNow, Shared});
	}
}
void Save() {   // the game saves, the loader writes both files with it
	Live.time  = TestNow / Sec;
	Live.flags = 0;
	Disk[Who]  = Live;
	StashDisk[Live.hard] = Stash;
	WriteSave(Who, Live);
}
// The game dies while it writes: 0 before, 1 after .d2s, 2 after .d2rlp, 3 after .d2i. The loader's shared data is not written any more.
void DieInSave(int after) {
	const std::int64_t time = TestNow / Sec;
	if (after >= 1) {
		Man& man = Disk[Who];
		man.items = Live.items; man.gold = Live.gold; man.time = time; man.hard = Live.hard;
		man.flags = after == 1 ? Data::CharacterDataSaveMismatch : 0U;
		WriteSave(Who, man);
	}
	if (after >= 2) Disk[Who].data = Live.data;
	if (after >= 3) StashDisk[Live.hard] = Stash;
	Later.clear();
}
void Event(Life::HostEventKind kind) {
	Life::HostPlayerEvent e {};
	e.kind = kind; e.player = 2; e.flags = New ? Life::HostPlayerNewCharacter : 0;
	OnPlayer(&Ctx, &e, nullptr);
}
void Start(const std::string& who, int frames = 12) {
	++Games;
	TestNow += 60 * Sec;
	Who    = who;
	Live   = Disk[who];
	Stash  = StashDisk[Live.hard];
	Shared = SharedDisk;            // the program starts again
	Vault::Open("none");
	Past.clear();
	NewGameObject();
	GameEmpties();
	for (auto* one : Everything()) one->id = NextUnit++;   // loaded: each was on the list, and none is any more
	GameEmpties();
	GolemUnit = std::any_of(Live.items.begin(), Live.items.end(), [](const Fake& f) { return f.golem; }) ? NextUnit++ : 0;
	Life::HostGameEvent g {};
	g.kind = Life::HostEventKind::HostGameStarted;
	OnGame(&Ctx, &g, nullptr);
	Data::CharacterDataEvent d {};
	d.player = 2; d.flags = Live.flags;
	OnData(&Ctx, &d, nullptr);
	Event(Life::HostEventKind::PlayerLoaded);
	Event(Life::HostEventKind::PlayerJoined);
	Frames(frames);
	New = false;
}
void Exit() {
	TestNow += 60 * Sec;
	Event(Life::HostEventKind::PlayerLeaving);
	TestNow += Sec / 100;
	Save();
	SharedDisk = Shared;
	Later.clear();
}
void Guest() {   // somebody joins: the game loads his character with an empty list, and empties it again
	GameEmpties();
	PutOnList(std::string(NumberSize, 'g'));
	GameEmpties();
}
void Late() {   // the program ends now: what is older than five seconds is on the disk
	for (const auto& [time, data] : Past) if (time <= TestNow - 5 * Sec) SharedDisk = data;
}
void Crash(bool sharedWritten = true) { if (sharedWritten) SharedDisk = Shared; Later.clear(); }
void Without(const std::string& who, const std::function<void()>& play) {   // a game without the bundle
	TestNow += 300 * Sec;
	Who   = who;
	Live  = Disk[who];
	Stash = StashDisk[Live.hard];
	play();
	Save();
}
auto Has(Fakes& list, const std::string& name) -> int { return static_cast<int>(std::count_if(list.begin(), list.end(), [&](const Fake& f) { return f.name == name; })); }
void Away(Fakes& list, const std::string& name) { list.erase(std::find_if(list.begin(), list.end(), [&](const Fake& f) { return f.name == name; })); }
void Move(Fakes& from, Fakes& to, const std::string& name, Box box, int tab, int x, int y) {
	const auto at = std::find_if(from.begin(), from.end(), [&](const Fake& f) { return f.name == name; });
	Fake one = *at;
	from.erase(at);
	Lay(one, box, tab, x, y);
	to.push_back(one);
}
// into the stash's own page and out of it again: a new item for the game, new bytes; the name stays, so the test knows which one it was
auto PileOf(std::uint32_t code) -> Fake& { return *std::find_if(Stash.begin(), Stash.end(), [&](const Fake& f) { return f.tab < 0 && f.code == code; }); }
void Deposit(const std::string& name) {
	const auto at = std::find_if(Live.items.begin(), Live.items.end(), [&](const Fake& f) { return f.name == name; });
	const auto code = at->code;
	Live.items.erase(at);
	PileOf(code).pile.push_back(name);
}
auto Withdraw(const char* code, int x, int y) -> std::string {
	auto&             pile = PileOf(Code(code)).pile;
	const std::string name = pile.front();
	pile.erase(pile.begin());
	Fake one = Make(code, 0, Box::Inventory, -1, x, y);
	one.name = name;
	Live.items.push_back(one);
	return name;
}
auto InVault(const std::string& name) -> int { int n = 0; for (const auto& e : Vault::List()) n += e.item.name == name ? 1 : 0; return n; }
auto Waiting(const std::string& name) -> std::uint32_t { for (const auto& e : Vault::Waits(Who)) if (e.item.name == name) return e.id; return 0; }
void Answer(const std::string& name, bool lost) { Vault::Answered({Waiting(name)}, lost); Work(); }
void Take(const std::string& name) { for (const auto& e : Vault::List()) if (e.item.name == name) { Vault::TakeOut(e.id); break; } Work(); }

int Wrong = 0;
void Check(bool ok, const char* what) {
	std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
	if (ok) return;
	++Wrong;
	for (std::size_t i = Lines.size() > 12 ? Lines.size() - 12 : 0; i < Lines.size(); ++i) std::printf("        %s\n", Lines[i].c_str());
}
void World() {   // two softcore characters and a hardcore one, all left with the bundle once
	Deleted = 0;
	Disk.clear(); StashDisk.clear(); SharedDisk.clear(); Shared.clear(); Lines.clear();
	for (const auto& e : std::filesystem::directory_iterator(Folder)) std::filesystem::remove(e.path());
	Man a, b, h;
	a.items = {Make("rin", 11, Box::Inventory, -1, 0, 0), Make("pk3", 0, Box::Inventory, -1, 1, 0), Make("amu", 12, Box::PersonalStash, -1, 3, 3), Make("r07", 0, Box::PersonalStash, -1, 4, 4)};
	b.items = {Make("rin", 21, Box::Inventory, -1, 0, 0)};
	h.items = {Make("rin", 31, Box::Inventory, -1, 0, 0)};
	h.hard  = true;
	StashDisk[false] = {Make("uar", 41, Box::SharedStash, 0, 0, 0), Make("uar", 0, Box::SharedStash, 1, 0, 0), Make("pk3", 99, Box::SharedStash, -1, 0, 0), Make("r07", 98, Box::SharedStash, -1, 1, 0)};
	StashDisk[true]  = {Make("uar", 51, Box::SharedStash, 0, 0, 0)};
	Disk = {{"Ama", a}, {"Barb", b}, {"Hard", h}};
	for (const char* who : {"Hard", "Barb", "Ama"}) { Start(who); Exit(); }
}

auto WaitN(const std::string& n) -> int { int c = 0; for (const auto& e : Vault::Waits(Who)) c += e.item.name == n ? 1 : 0; return c; }
void LostAll() { std::vector<std::uint32_t> ids; for (const auto& e : Vault::Waits(Who)) ids.push_back(e.id); Vault::Answered(ids, true); Work(); }

// The random player: two characters, games with and without the bundle, items that are found, sold, moved, given on, deleted by the game, answers that are
// true, crashes at any moment. Counted: items there twice (or in the vault although sold), two questions for one item, lost ones nobody tells about.
// ---- worn gear from Equip: the real code of the vault, its file on the real disk ----
auto Body(const std::string& name, int slot) -> Fake& {
	auto& one = *std::find_if(Live.items.begin(), Live.items.end(), [&](const Fake& f) { return f.name == name; });
	one.box = Box::Equipment; one.tab = -1; one.x = slot; one.y = 0; one.corpse = false;
	SkItemBytes::WritePlace(one.bytes, {SkItemBytes::ModeWorn, slot, 0, 0, 0});
	return one;
}
std::string Said;
auto PutUp(const std::string& name) -> SkArmoryVault::Put {
	char why[200] {};
	auto out = SkArmoryVault::Put::No;
	for (const auto& one : Live.items) if (one.name == name) { out = Vlt->put(one.id, why, sizeof(why)); break; }
	Said = why;
	return out;
}
auto GoesBack(std::uint32_t number, char* why, std::uint32_t room) -> bool { return Vlt->back(number, why, room) == SkArmoryVault::Back::Worn; }   // he wears it again
auto Coming() -> int { int n = 0; for (const auto& e : Vault::Filed()) n += e.state == Vault::State::Coming && !e.back ? 1 : 0; return n; }
auto Noted() -> int { int n = 0; for (const auto& e : Vault::Filed()) n += e.back ? 1 : 0; return n; }   // taken back: a note until his next start
auto Everywhere(const std::string& name) -> int {   // on the disk, and in the vault in any state
	int n = 0;
	for (auto& [who, man] : Disk) n += Has(man.items, name);
	for (auto& [hard, list] : StashDisk) n += Has(list, name);
	for (const auto& e : Vault::Filed()) n += e.item.name == name ? 1 : 0;
	return n + InVault(name) - static_cast<int>([&] { int c = 0; for (const auto& e : Vault::Filed()) c += e.item.name == name && e.state == Vault::State::Here ? 1 : 0; return c; }());
}
void Equip() {
	using SkArmoryVault::Put;
	const char* const X = "the rin 11";
	const auto        in = [&] { World(); Start("Ama"); Body(X, 6); return PutUp(X) == Put::In; };
	const auto        settled = [&](const char* what) { Exit(); Start("Barb"); Exit(); Start("Ama"); Exit(); Check(Everywhere(X) == 1, what); };
	char              why[200] {};
	Check(Vlt != nullptr, "Equip: the vault offers itself to the Armory");
	Check(in() && Has(Live.items, X) == 0 && Vault::List().empty() && Coming() == 1, "Equip: in, not in the list yet");
	Vault::TakeOut(Vault::Filed()[0].id); Work();
	Check(Has(Live.items, X) == 0 && Vault::LastAnswer().find("left the game and came back") != std::string::npos, "... and nobody can take it out yet");
	Exit(); Start("Barb"); Check(Vault::List().empty() && Coming() == 1, "... the other one comes first: it waits on");
	Exit(); Start("Ama"); Check(InVault(X) == 1 && Coming() == 0 && Vault::Waits("Ama").empty() && Live.data.count("in") == 0, "... he comes back: it can be taken out, no question");
	Take(X); Check(Has(Live.items, X) == 1 && Vault::List().empty(), "... taken out");
	Body(X, 6); Check(PutUp(X) == Put::No && Has(Live.items, X) == 1 && Said.find("a moment ago") != std::string::npos, "... not in again in the same game, and it says why");
	Exit(); Start("Ama"); Check(Vault::Filed().empty() && Has(Live.items, X) == 1 && Vault::List().empty(), "... saved with him: the entry is gone");
	Body(X, 6); Check(PutUp(X) == Put::In, "... and in again in the next game"); settled("... once");

	// refused at a later step: back
	Check(in(), "Equip: in, a later step is refused");
	for (std::uint32_t id = 1; id < NextUnit; ++id) if (GoesBack(id, why, sizeof(why))) break;
	Check(Has(Live.items, X) == 1 && Coming() == 0 && Noted() == 1 && Live.data.count("in") == 0 && Vault::Status().find("from Equip") == std::string::npos && std::any_of(Live.items.begin(), Live.items.end(), [&](const Fake& f) { return f.name == X && f.box == Box::Equipment && f.x == 6; }), "... he wears it again, nothing in the vault");
	settled("... once");
	// the game does not do what it says
	const auto odd = [&](bool& what, const char* text, Put must) {
		World(); Start("Ama"); Body(X, 6);
		what = true;
		const auto got = PutUp(X);
		No = {};
		Check(got == must && Has(Live.items, X) + Coming() == 1, text);
		settled("... once");
	};
	odd(No.destroy, "Equip: the game says it is destroyed, but it is not", Put::No);
	odd(No.answer, "Equip: the game says no, but it is gone", Put::In);
	odd(No.cursor, "Equip: not onto the cursor: destroyed from the body", Put::In);
	World(); Start("Ama"); Body(X, 6); No.destroy = No.on = true; Check(PutUp(X) == Put::Unknown && Coming() == 1, "Equip: not destroyed and not on again: it is on the cursor"); No = {};
	{ std::uint32_t old = 0; for (const auto& f : Live.items) if (f.name == X) old = f.id; Check(GoesBack(old, why, sizeof(why)) && Coming() == 0, "... the next try puts it on"); } settled("... once");
	Check(in(), "Equip: in, and the game can not make it again"); No.make = true; bool back = false; for (std::uint32_t id = 1; id < NextUnit; ++id) back = back || GoesBack(id, why, sizeof(why)); No = {};
	Check(!back && Coming() == 1 && Has(Live.items, X) == 0, "... it stays in the vault"); settled("... once");

	// the game dies in a save, with it in the vault: at every file, everybody comes first once
	for (int after = 0; after <= 3; ++after) for (const int first : {0, 1, 2, 3}) {
		(void)in(); Frames(130); DieInSave(after);
		if (first == 1) { Start("Barb"); Exit(); }
		if (first >= 2) Without(first == 2 ? "Barb" : "Ama", [] {});
		Start("Ama");
		const bool asks = after == 1 || (after >= 2 && first >= 2);
		Check(after == 0 ? Has(Live.items, X) == 1 && Vault::Filed().empty() : asks ? WaitN(X) == 1 && InVault(X) == 0 : InVault(X) == 1 && WaitN(X) == 0, ("Equip: dead in a save, " + std::to_string(after) + " files, first " + std::to_string(first)).c_str());
		if (asks) { Answer(X, true); Check(InVault(X) == 1, "... I lost it: in the vault"); }
		settled("... once");
	}
	// it came from the shared stash, and .d2i was not written
	for (const bool other : {false, true}) {
		World(); Start("Ama"); Move(Stash, Live.items, "the uar 41", Box::Inventory, -1, 5, 1); Body("the uar 41", 3); Check(PutUp("the uar 41") == Put::In, "Equip: from the shared stash, worn, in"); DieInSave(2);
		Start(other ? "Barb" : "Ama"); Check(Has(Stash, "the uar 41") == 1 && Vault::Filed().empty() && Vault::List().empty() && Vault::Waits(Who).empty(), "... it lies in the old stash: not in the vault, and the rescue brings none");
	}
	// ... somebody takes it from there without us, and another one comes with us before him
	World(); Start("Ama"); Move(Stash, Live.items, "the uar 41", Box::Inventory, -1, 5, 1); Body("the uar 41", 3); (void)PutUp("the uar 41"); DieInSave(2);
	Without("Barb", [] { Move(Stash, Live.items, "the uar 41", Box::Inventory, -1, 5, 1); }); Start("Hard"); Exit(); Start("Ama"); Check(InVault("the uar 41") == 0 && WaitN("the uar 41") == 1, "... taken without us: a question");
	Exit(); Start("Barb"); Exit(); Start("Ama"); Check(Vault::Filed().empty() && Vault::List().empty(), "... the other one was here with it: no question any more");
	// taken out, dead between his save and his data
	(void)in(); Exit(); Start("Ama"); Take(X); DieInSave(1); Start("Ama"); Check(Has(Live.items, X) == 1 && Vault::Filed().empty(), "Equip: taken out, saved, his data not: he has it");
	(void)in(); Exit(); Start("Ama"); Take(X); Crash(); Start("Ama"); Check(Has(Live.items, X) == 0 && InVault(X) == 1, "... not saved: in the vault again");
	// sold after that
	(void)in(); Exit(); Start("Ama"); Take(X); Exit(); Start("Ama"); Away(Live.items, X); Exit(); Start("Ama"); Check(Vault::Filed().empty() && Vault::List().empty() && Vault::Waits("Ama").empty(), "... saved, sold: forgotten");
	// an older save is put back
	for (const bool data : {true, false}) {
		World(); Start("Ama"); Body(X, 6); Exit(); const Man old = Disk["Ama"]; Start("Ama"); (void)PutUp(X); Exit(); Start("Ama"); Exit();
		const Store newer = Disk["Ama"].data; Disk["Ama"] = old; if (!data) { Disk["Ama"].data = newer; Disk["Ama"].flags = Data::CharacterDataSaveMismatch; } WriteSave("Ama", Disk["Ama"]);
		Start("Ama"); Check(Has(Live.items, X) == 1 && Vault::List().empty() && Vault::Filed().empty(), "Equip: an older save is put back: he has it, not the vault");
	}
	{   // the copies of the rescue still have it: he crashed right after the start, so his copy is not opened yet
		World(); Start("Ama"); Body(X, 6); Exit(); Start("Ama", 11); (void)PutUp(X); const Man was = Disk["Ama"]; DieInSave(2); Disk["Ama"].data["copy"] = was.data.at("copy"); Start("Ama");
		Check(InVault(X) == 1 && WaitN(X) == 0, "Equip: an old copy still has it: not brought in a second time");
	}
	// Equip taken back, and what the game saved in between
	const auto takeBack = [&] { char no2[200] {}; for (std::uint32_t id = 1; id < NextUnit; ++id) if (GoesBack(id, no2, sizeof(no2))) return true; return false; };
	const auto none = [&] { return Vault::Filed().empty() && Vault::List().empty() && Vault::Waits(Who).empty(); };
	for (const bool other : {false, true}) {
		(void)in(); Save(); Check(takeBack() && Noted() == 1, "Equip: in, saved by itself, taken back"); Crash();
		if (other) { Start("Barb"); Check(Noted() == 1 && Vault::List().empty() && Vault::Waits("Barb").empty(), "... killed, the other one comes first: it waits on"); Crash(); }
		Start("Ama"); Check(Has(Live.items, X) == 0 && InVault(X) == 1 && Vault::Waits("Ama").empty(), "... killed: the save does not have it, so the vault does, no question"); settled("... once");
	}
	(void)in(); (void)takeBack(); Save(); Crash(); Start("Ama"); Check(Has(Live.items, X) == 1 && none(), "Equip: taken back, saved, killed: he has it, nothing in the vault, no question");
	(void)in(); Save(); (void)takeBack(); Away(Live.items, X); Exit(); Start("Ama"); Check(none(), "Equip: taken back, sold, saved: forgotten, no question"); Exit(); Start("Barb"); Check(none(), "... for the other one too");
	(void)in(); Save(); (void)takeBack(); Away(Live.items, X); DieInSave(1); Start("Ama"); Check(InVault(X) == 0 && WaitN(X) == 1, "Equip: taken back, sold, dead between his save and his data: a question, not a second one"); Answer(X, false); Check(none(), "... sold: forgotten");
	(void)in(); (void)takeBack(); Check(PutUp(X) == Put::In && Coming() == 1 && Noted() == 0 && Vault::Filed().size() == 1, "Equip: taken back, and in again in the same game: one entry"); Exit(); Start("Ama"); Check(InVault(X) == 1 && Vault::Waits("Ama").empty(), "... it can be taken out"); settled("... once");
	(void)in(); Save(); (void)takeBack(); (void)PutUp(X); (void)takeBack(); Crash(); Start("Ama"); Check(InVault(X) == 1 && Vault::Waits("Ama").empty(), "Equip: in, saved, back, in, back, killed: in the vault, no question"); settled("... once");
	{   // the copies of the rescue still have it
		World(); Start("Ama"); Body(X, 6); Exit(); Start("Ama", 11); (void)PutUp(X); const Man was = Disk["Ama"]; DieInSave(2); (void)takeBack(); Later.clear(); Disk["Ama"].data["copy"] = was.data.at("copy"); Start("Ama");
		Check(InVault(X) == 1 && WaitN(X) == 0, "Equip: taken back, killed, an old copy still has it: once, not brought in from the copy"); settled("... once");
	}
	// It goes missing out of the shared stash, and the one who had it last has not come since: only he can say if it was saved with him
	for (const bool out : {true, false}) {
		if (out) { (void)in(); Exit(); Start("Ama"); Exit(); Start("Barb"); Take(X); Frames(30); }
		else { World(); Start("Ama"); Move(Live.items, Stash, X, Box::SharedStash, 1, 0, 0); Exit(); Start("Barb"); Move(Stash, Live.items, X, Box::Inventory, -1, 5, 1); Body(X, 6); (void)PutUp(X); (void)takeBack(); Frames(30); }
		Move(Live.items, Stash, X, Box::SharedStash, 1, 0, 0); Exit(); Away(StashDisk[false], X); Start("Ama");
		Check(WaitN(X) == 1 && InVault(X) == 0, out ? "Equip: taken out by the other one, saved, gone from the shared stash: a question" : "Equip: taken back by the other one, saved, gone from the shared stash: a question");
		Answer(X, true); Check(WaitN(X) == 1 && InVault(X) == 0 && Vault::LastAnswer().find("Start that character once") != std::string::npos, "... lost: he must come first");
		Exit(); Start("Barb"); Check(WaitN(X) == 1 && InVault(X) == 0 && Vault::Filed().empty(), "... he comes: the question stays"); Answer(X, true); Check(InVault(X) == 1 && WaitN(X) == 0, "... lost: in the vault"); settled("... once");
	}
	// two runewords on the same base, both in, both back
	World(); Start("Ama"); { Fake one = Make("crs", 0, Box::Inventory, -1, 6, 0), two = Make("crs", 0, Box::Inventory, -1, 7, 0); one.name = "Spirit A"; two.name = "Spirit B"; Live.items.push_back(one); Live.items.push_back(two); } Frames(30); Body("Spirit A", 4); Body("Spirit B", 11);
	{
		const auto id = [](const char* n) { return std::find_if(Live.items.begin(), Live.items.end(), [&](const Fake& f) { return f.name == n; })->id; };
		const auto a = id("Spirit A"), b = id("Spirit B");
		Check(PutUp("Spirit A") == Put::In && PutUp("Spirit B") == Put::In && Coming() == 2, "Equip: two runewords on the same base: both in");
		Check(GoesBack(b, why, sizeof(why)) && GoesBack(a, why, sizeof(why)) && std::count_if(Live.items.begin(), Live.items.end(), [](const Fake& f) { return (f.name == "Spirit A" && f.x == 4) || (f.name == "Spirit B" && f.x == 11); }) == 2, "... each comes back as itself, at its place");
		Exit(); Start("Ama"); Check(none() && Has(Live.items, "Spirit A") == 1 && Has(Live.items, "Spirit B") == 1, "... saved: both with him, no question");
	}
	// he is turned into another version of the game, or a hardcore one has his name: nobody else could end that
	for (const int how : {0, 1, 2, 3}) {
		(void)in(); Save(); if (how == 3) (void)takeBack(); Exit(); if (how == 2) { Disk["Ama"] = Man {}; Disk["Ama"].hard = true; WriteSave("Ama", Disk["Ama"]); } else Disk["Ama"].bank = 2;
		if (how == 1) { Start("Barb"); Check(Coming() == 1 && WaitN(X) == 0, "... another one first: it waits on"); Exit(); }
		if (how != 2) { Start("Ama"); Check(none() && Live.data.count("in") == 0, how == 3 ? "Equip: taken back, saved, then turned into another version: nothing for him" : "Equip: in, then he is turned into another version of the game: nothing for him"); Exit(); }
		Start("Barb"); if (how == 3) { Check(none(), "... nor for the others"); continue; }
		Check(WaitN(X) == 1 && InVault(X) == 0, how == 2 ? "Equip: in, he is gone and a hardcore one has his name: the others are asked" : "... the others are asked"); Answer(X, true); Check(InVault(X) == 1, "... lost: in the vault"); Exit();
	}
	(void)in(); Exit(); Disk["Ama"].bank = 2; { Fake dead = Make("rin", 77, Box::Inventory, -1, 0, 0); dead.corpse = true; Disk["Ama"].items.push_back(dead); } No.body = true; Start("Ama"); Check(Live.data.count("in") == 1, "Equip: turned into another version, his corpse can not be read: his number stays"); No = {}; Exit(); Start("Ama"); Exit(); Start("Barb"); Check(WaitN(X) == 1, "... readable: the others are asked");
	{   // his corpse was not readable when he came as another version, then he wears it again: the old note goes on with the new put
		(void)in(); Save(); (void)takeBack(); Save(); Crash(); Disk["Ama"].bank = 2; { auto& mine = *std::find_if(Disk["Ama"].items.begin(), Disk["Ama"].items.end(), [&](const Fake& f) { return f.name == X; }); mine.corpse = true; } Disk["Ama"].flags = Data::CharacterDataSaveMismatch; No.body = true; Start("Ama"); No = {};
		Body(X, 6); Frames(30); Check(PutUp(X) == Put::In && Vault::Filed().size() == 1 && Vault::Filed()[0].id == 1'000'000, "Equip: taken back, turned into another version, corpse not readable, worn, in again: one entry, the old number"); Exit();
		Start("Barb"); Check(none(), "... nobody else is asked"); Exit(); Start("Ama"); Check(InVault(X) == 1 && Vault::Waits("Ama").empty(), "... it can be taken out");
	}
	{   // the runes were put in in this game, then only the older save is put back: base and runes look different
		World(); const Man older = [&] { Man m = Disk["Ama"]; Away(m.items, X); Fake base = Make("rin", 0, Box::Inventory, -1, 0, 0); base.name = "base"; m.items.push_back(base); return m; }();
		Start("Ama"); Body(X, 6); (void)PutUp(X); Exit(); const Store newer = Disk["Ama"].data; Disk["Ama"] = older; Disk["Ama"].data = newer; Disk["Ama"].flags = Data::CharacterDataSaveMismatch; WriteSave("Ama", Disk["Ama"]);
		Start("Ama"); Check(WaitN(X) == 1 && InVault(X) == 0, "Equip: changed in the same game, the older save is put back: a question"); Answer(X, false); Check(none(), "... its parts are there: forgotten");
	}
	{   // "got" can not be written, and it goes on to somebody else
		(void)in(); Exit(); Start("Ama"); No.data = true; Take(X); No = {}; Check(Has(Live.items, X) == 1, "Equip: taken out, the number can not be written"); { Live.data.erase("got"); } Away(Live.items, X); Save(); Crash(); Start("Ama");
		Check(InVault(X) == 0 && WaitN(X) == 1, "... gone at his next start: a question, not a second one");
	}
	{   // an older version of this bundle was here: it counts on from a number of the file, and its entries have such numbers
		const auto high = [](std::uint32_t id, const char* from) { char key[32]; std::snprintf(key, sizeof(key), "v.sc3.%08x", id); SharedDisk[key] = SharedDisk.at(from); SharedDisk.erase(from); };
		const auto number = [&](const char* n) { for (const auto& e : Vault::List()) if (e.item.name == n) return e.id; return 0U; };
		(void)in(); Exit(); SharedDisk["next"] = std::string("\x41\x42\x0F\x00", 4); SharedDisk["v.hc3.00000009"] = "x"; Away(Disk["Ama"].items, "the amu 12"); Start("Ama");
		Check(InVault("the amu 12") == 1 && number("the amu 12") == 10 && InVault(X) == 1, "Equip: an older version was here: what the game deletes still comes into the vault, with a free number");
		Exit(); high(1'000'000, "v.sc3.0000000a"); SharedDisk["next"] = std::string("\x41\x42\x0F\x00", 4); SharedDisk["a.sc3"] = std::string("\x40\x42\x0F\x00", 4); Start("Ama");
		Check(InVault("the amu 12") == 1 && InVault(X) == 1 && number(X) == 1'000'000 && number("the amu 12") == 10 && SharedDisk.count("v.sc3.000f4240") == 1 && Shared.count("v.sc3.000f4240") == 0 && Shared["a.sc3"] == std::string("\x0A\0\0\0", 4), "... an entry of the older version has the number of one in the file: both are there, it gets another one");
		Take("the amu 12"); Check(Has(Live.items, "the amu 12") == 1 && InVault(X) == 1, "... and it can be taken out");
		Exit(); high(1'000'003, "v.sc3.0000000a"); Start("Ama"); Check(InVault("the amu 12") == 0 && WaitN("the amu 12") == 0 && Vault::Waits("Ama").empty() && Has(Live.items, "the amu 12") == 1, "... taken out in the older version, he has it: nothing");
	}
	// a corpse
	for (const bool seen : {true, false}) {
		World(); Start("Ama"); Body(X, 6).corpse = true; Exit(); const Man old = Disk["Ama"]; Start("Ama"); Body(X, 6); (void)PutUp(X); Exit();
		const Store newer = Disk["Ama"].data; Disk["Ama"] = old; Disk["Ama"].data = newer; Disk["Ama"].flags = Data::CharacterDataSaveMismatch; WriteSave("Ama", Disk["Ama"]); No.body = !seen;
		Start("Ama"); Check(seen ? Vault::Filed().empty() : Coming() == 1 && Vault::List().empty(), seen ? "Equip: only the old save put back, it lies on his corpse: not in the vault" : "... the corpse can not be read: it waits"); No = {};
		Exit(); Start("Ama"); Check(Vault::Filed().empty(), "... readable: not in the vault");
	}
	// nobody can bring it back
	(void)in(); DieInSave(3); Disk.erase("Ama"); std::filesystem::remove(Folder / "Ama.d2s"); Start("Barb"); Check(WaitN(X) == 1, "Equip: he was deleted: the others are asked"); Answer(X, true); Check(InVault(X) == 1, "... lost: in the vault");
	(void)in(); DieInSave(3); { Man fresh; Disk["Ama"] = fresh; } std::filesystem::remove(Folder / "Ama.d2s"); New = true; Start("Ama"); Check(WaitN(X) == 1, "Equip: deleted, a new one with his name: asked, not dropped");
	(void)in(); DieInSave(3); { Man m = Disk["Ama"]; Disk.erase("Ama"); std::filesystem::remove(Folder / "Ama.d2s"); Disk["Amb"] = m; WriteSave("Amb", m); } Start("Amb"); Check(InVault(X) == 1, "Equip: he has another name now: it can be taken out");
	// ... it can be taken out already when he gets the other name, and a save from before the Equip comes back under that name; "seen" = he was here with it once
	for (const bool seen : {true, false}) {
		World(); Start("Ama"); Body(X, 6); Exit(); const Man old = Disk["Ama"]; Start("Ama"); const bool went = PutUp(X) == Put::In; Exit(); Start("Ama"); const bool there = InVault(X) == 1; Exit();
		{ Man m = Disk["Ama"]; Disk.erase("Ama"); std::filesystem::remove(Folder / "Ama.d2s"); Disk["Amb"] = m; WriteSave("Amb", m); }
		if (seen) { Start("Amb"); Check(InVault(X) == 1 && Has(Live.items, X) == 0, "Equip: it can be taken out, then he gets another name: still there"); Exit(); }
		Disk["Amb"] = old; WriteSave("Amb", old); Start("Amb");
		Check(went && there && Has(Live.items, X) == 1 && Vault::List().empty() && Vault::Filed().empty(), seen ? "... an older save is put back under the new name: he has it, not the vault" : "Equip: another name and an older save at once: he has it, not the vault");
		Exit(); Start("Barb"); Check(InVault(X) == 0, "... nor for the other one");
	}
	// refused, and nothing changes
	const auto no = [&](const char* text, const char* must) { const auto got = PutUp(X); Check(got == Put::No && Has(Live.items, X) == 1 && Coming() == 0 && Said.find(must) != std::string::npos, (std::string(text) + " (" + Said + ")").c_str()); };
	World(); Start("Ama"); no("Equip: not worn: refused", "do not wear");
	World(); Start("Ama"); Body(X, 6); { Fake twin = *std::find_if(Live.items.begin(), Live.items.end(), [&](const Fake& f) { return f.name == X; }); twin.id = NextUnit++; twin.name = "twin"; Lay(twin, Box::Inventory, -1, 7, 3); Live.items.push_back(twin); } no("Equip: a second one like it: refused", "second one");
	World(); Start("Barb"); Live.items.push_back(Make("rin", 11, Box::Inventory, -1, 4, 0)); Exit(); Start("Ama"); Body(X, 6); no("Equip: another character has one like it: refused", "another character");
	World(); Start("Ama"); Body(X, 6); Body("the pk3 0", 9).box = Box::Cursor; no("Equip: an item in the hand: refused", "cursor");
	World(); Start("Ama"); Body(X, 6); No.see = true; no("Equip: his items can not be read: refused", ""); No = {};
	// the file is damaged: nothing goes in, and it is left alone
	(void)in(); Exit(); { std::ofstream(Folder / "armory.skvault", std::ios::binary) << "something else"; } Start("Barb"); Body("the rin 21", 6);
	Check(PutUp("the rin 21") == Put::No && Has(Live.items, "the rin 21") == 1 && Said.find("armory.skvault") != std::string::npos, "Equip: the file is damaged: refused, and it says why"); Exit();
	{ std::ifstream file(Folder / "armory.skvault"); std::string text; std::getline(file, text); Check(text == "something else", "... and it is not written"); }
	World(); Start("Ama");   // good again for what follows
	Check(Vault::FileGood(), "... a new file works");
}

// ---- a second time in one game, and things in sockets --------------------------------------------------------------------------------------------------------
auto Find(const std::string& name) -> Fake* { for (auto& f : Live.items) if (f.name == name) return &f; return nullptr; }
auto Slot(const std::string& name) -> std::uint32_t { const auto* f = Find(name); return f != nullptr ? f->id : 0; }
auto Thing(const char* name, const char* code, std::uint32_t seed, int x, std::initializer_list<const char*> runes = {}) -> Fake {
	Fake one = Make(code, seed, Box::Inventory, -1, x, 0);
	one.name = name;
	for (const char* rune : runes) { one.sockets.push_back(Make("r07", 0, Box::Inventory, -1, 0, 0)); one.sockets.back().name = rune; }
	return one;
}
auto NumbersIn(const std::string& bytes) -> std::vector<std::string> {   // of an item and of everything in it
	std::vector<std::string> out;
	for (std::size_t at = 0; at + FullSize - NumberSize <= bytes.size(); at += bytes[at + BytePlain] != 0 ? FullSize - NumberSize : FullSize) if (auto n = NumberOf(bytes, at); !n.empty()) out.push_back(std::move(n));
	return out;
}
// how often each number is there: with him, in the shared stash, with the others; "usable" = and what can be taken out, else what is on its way into the vault or asked about too
auto Census(bool usable) -> std::map<std::string, int> {
	std::map<std::string, int> out;
	const auto add = [&](const std::string& bytes) { for (auto& n : NumbersIn(bytes)) ++out[n]; };
	for (const auto* list : {&Live.items, &Stash}) for (const auto& f : *list) add(BytesOf(f));
	for (const auto& [who, man] : Disk) if (who != Who) for (const auto& f : man.items) add(BytesOf(f));
	for (const auto& e : Vault::List()) if (!usable || Vault::WaitsFor(e).empty()) add(e.item.bytes);   // of a golem whose owner must come first: nobody can take it out
	if (!usable) {
		for (const auto& e : Vault::Filed()) if ((e.state == Vault::State::Coming && !e.back) || e.state == Vault::State::Waiting || ((e.state == Vault::State::Out || e.back) && e.to != Who)) add(e.item.bytes);   // Out, back: only his next start can tell
		for (const auto& e : Vault::Waits(Who)) if (e.id < 1'000'000) add(e.item.bytes);
		Vault::Entry e;
		for (std::uint32_t id = 1; id < 300; ++id) if (Vault::Find(id, e) && e.state == Vault::State::Out && e.to != Who) add(e.item.bytes);
	}
	return out;
}
auto AllOnce() -> bool { const auto all = Census(true); return std::all_of(all.begin(), all.end(), [](const auto& n) { return n.second == 1; }); }
auto Whole(const std::string& name, std::size_t runes, int slot = 0) -> bool { const auto* f = Find(name); return f != nullptr && f->sockets.size() == runes && (slot == 0 || (f->box == Box::Equipment && f->x == slot)) && AllOnce(); }
void Rescued(const std::vector<Fake>& list) {   // the game deleted them, so they are in the vault; he is in his next game
	World();
	for (const auto& one : list) Disk["Ama"].items.push_back(one);
	Start("Ama"); Frames(60); Exit();
	for (const auto& one : list) Away(Disk["Ama"].items, one.name);
	Start("Ama"); Frames(30);
}
void Golem(const std::string& name) { auto* f = Find(name); f->golem = true; f->box = Box::Unknown; GolemUnit = NextUnit++; Frames(5); }   // his Iron Golem is made of it
void GolemGone() { std::erase_if(Live.items, [](const Fake& f) { return f.golem; }); GolemUnit = 0; Frames(15); }
void Unsocket(const std::string& name, int x) { auto* f = Find(name); Fake rune = f->sockets.back(); f->sockets.pop_back(); rune.id = NextUnit++; Lay(rune, Box::Inventory, -1, x, 3); Live.items.push_back(rune); }
void Socket(const std::string& rune, const std::string& name) { Fake one = *Find(rune); Away(Live.items, rune); Find(name)->sockets.push_back(one); }
auto Logged(const char* text) -> int { return static_cast<int>(std::count_if(Lines.begin(), Lines.end(), [&](const std::string& l) { return l.find(text) != l.npos; })); }

// "Take all out": 45 rings in the vault, 38 free cells
void AllOut() {
	const auto name = [](int i) { return "the rin " + std::to_string(200 + i); };
	const auto full = [&](int count) {
		World(); Start("Ama");
		for (int i = 0; i < count; ++i) Live.items.push_back(Make("rin", static_cast<std::uint32_t>(200 + i), Box::PersonalStash, -1, i % 10, 5 + i / 10));
		Frames(60);   // their names are read
		Exit();
		std::erase_if(Disk["Ama"].items, [](const Fake& f) { return f.seed >= 200; });
		Start("Ama");
		return static_cast<int>(Vault::List().size()) == count;
	};
	const auto ids   = [] { std::vector<VaultAll::One> out; for (const auto& e : Vault::List()) out.push_back({e.id, e.item.name == "Gold" ? 0 : 1, e.item.name == "Gold" ? 0 : 1}); return out; };
	const auto steps = [](int n) { for (; n > 0; --n) { Vault::TakeNext(); Work(); } };
	const auto once  = [&](int count) { for (int i = 0; i < count; ++i) if (Everywhere(name(i)) != 1) return false; return true; };
	const auto out   = [&](int count) { int n = 0; for (int i = 0; i < count; ++i) n += Has(Live.items, name(i)); return n; };
	const auto said  = [](const std::string& text) { return Vault::LastAnswer() + "." == text; };
	Check(full(45), "all out: 45 in the vault");
	Vault::TakeAll(ids()); steps(60);
	Check(out(45) == 38 && Vault::List().size() == 7 && said("38 items taken out. No room for 7 more, they stay in the vault."), "... as many as fit, the rest stays and is counted");
	Vault::TakeAll(ids()); steps(3);
	Check(out(45) == 38 && said("No room for 7 items, they stay in the vault."), "... once more: nothing happens");
	Exit(); Check(once(45), "... saved: each of them once"); Start("Ama"); Check(out(45) == 38 && Vault::List().size() == 7, "... also at the next start");
	Check(full(5), "5 in the vault"); Vault::TakeAll(ids()); Vault::TakeAll(ids()); steps(9);
	Check(out(5) == 5 && Vault::List().empty() && said("All 5 items taken out."), "clicked twice: each once");
	bool good = true;
	for (int saved = 0; saved < 3; ++saved) for (int n = 0; n <= 6; ++n) {   // killed after n of them: not saved, saved, saved and the vault not written
		good = good && full(6); SharedDisk = Shared;
		Vault::TakeAll(ids()); steps(n);
		if (saved > 0) Save();
		Crash(saved < 2); Start("Ama");
		good = good && out(6) == (saved > 0 ? n : 0) && static_cast<int>(Vault::List().size()) == 6 - (saved > 0 ? n : 0);
		Exit(); good = good && once(6);
	}
	Check(good, "the game is killed after 0 to 6 of 6: each of them once, in the vault or with him");
	good = full(3); Vault::TakeAll(ids()); Vault::TakeNext(); Exit(); Start("Barb"); steps(5);
	Check(good && out(3) == 0 && Vault::List().size() == 3, "he leaves in the middle and another one comes: that one gets nothing");
	good = full(4); Vault::TakeAll(ids()); steps(2); Vault::TakeNoMore(); steps(5);
	Check(good && out(4) == 2 && Vault::List().size() == 2 && said("2 items taken out. 2 are left in the vault."), "the window closes: the rest stays");
	good = full(3); Vault::TakeAll(ids()); Vault::TakeNext(); Vault::TakeNoMore(); Work();
	Check(good && out(3) == 1 && said("1 item taken out. 2 are left in the vault."), "... while one is on its way: it counts");
	good = full(3); Live.items.push_back(Make("rin", 201, Box::Inventory, -1, 5, 0)); Vault::TakeAll(ids()); steps(6);
	Check(good && Has(Live.items, name(1)) == 1 && Has(Live.items, name(0)) == 1 && Has(Live.items, name(2)) == 1 && InVault(name(1)) == 1 && said("2 items taken out. 1 is left in the vault, the chat says why."), "he has one like it: that one stays, the others come");
	good = full(4); Vault::TakeAll(ids()); steps(1);          // the third one is clicked by hand while it runs
	const auto third = ids()[1].id; Lines.clear(); Vault::TakeOut(third); Work(); steps(6);
	Check(good && out(4) == 4 && Vault::List().empty() && said("All 3 items taken out.") && Logged("there is no number") == 0, "one is clicked by hand meanwhile: not asked for again, not counted as left");
	good = full(4); Vault::TakeAll(ids()); steps(1);          // the same, but its click is on its way together with the next one
	const auto two = ids(); Lines.clear(); Vault::TakeOut(two[0].id); Vault::TakeOut(two[1].id); Vault::TakeNext(); Work(); steps(6);
	Check(good && out(4) == 4 && Vault::List().empty() && Logged("there is no number") == 0 && said("All 3 items taken out."), "... clicked in the same moment");
	World(); Without("Ama", [] { Live.gold -= 300; }); Start("Ama"); Answer("Gold", true); const auto purse = Live.gold;
	Lines.clear(); Vault::TakeAll(ids()); steps(4);
	Check(Live.gold == purse + 300 && Vault::List().empty() && Logged("gold") - Logged("take all") == 1, "only gold: taken out, said once");
	good = full(3); No.make = true; Vault::TakeAll(ids()); steps(6); No = {};
	Check(good && out(3) == 0 && Vault::List().size() == 3 && said("Nothing taken out. 3 are left in the vault, the chat says why."), "the game makes none: all stay");
	Exit(); Check(once(3), "... and are there once");
}

// The Merc Bundle was taken out, and the last game with it said what it keeps
void MercsStored() {
	const auto note = [](std::uint32_t extra, std::uint32_t pieces, std::uint32_t act4) { std::string out; for (const auto n : {extra, pieces, act4}) out.append(reinterpret_cast<const char*>(&n), 4); return out; };
	const auto line = [](const char* text) { return static_cast<int>(std::count_if(Lines.begin(), Lines.end(), [&](const std::string& l) { return l.find(text) != std::string::npos; })); };
	World(); Disk["Ama"].data["mercs"] = note(3, 12, 1); MercAct = 3; Start("Ama");
	Check(line("Safeguards: your 3 extra mercenaries are stored, with all their gear, until the Skorbis Merc Bundle is back. Your Act 4 mercenary is an Iron Wolf until then.") == 1, "extra mercenaries and the Iron Wolf: one line");
	Exit(); Start("Ama"); Check(line("extra mercenaries are stored") == 1, "... only once"); Exit();
	Disk["Barb"].data["mercs"] = note(1, 0, 1); MercAct = 2; Start("Barb");
	Check(line("Safeguards: your extra mercenary is stored until the Skorbis Merc Bundle is back.") == 1 && line("Iron Wolf") == 1, "one without gear, and the other one was hired since"); Exit();
	Start("Hard"); Check(line("Skorbis Merc Bundle") == 2, "nothing known: no line"); Exit();
}

void Again() {
	AllOut();
	MercsStored();
	using SkArmoryVault::Put;
	char       why[200] {};
	const auto back = [&](std::uint32_t id) { return GoesBack(id, why, sizeof(why)); };
	const auto spirit = [] { return Thing("Spirit", "crs", 0, 5, {"Tal", "Thul", "Ort", "Amn"}); };
	const auto wearSpirit = [&] { World(); Start("Ama"); Live.items.push_back(spirit()); Body("Spirit", 4); Frames(60); };
	const auto text = [](const std::string& a, int n) { return a + ", time " + std::to_string(n); };

	wearSpirit();
	for (int i = 1; i <= 3; ++i, Frames(30)) {
		const auto id = Slot("Spirit");
		const bool in = PutUp("Spirit") == Put::In && Coming() == 1, good = back(id);
		Check(in && good && Whole("Spirit", 4, 4) && Coming() == 0, text("a. in and back in one game", i).c_str());
	}
	Exit(); Start("Ama"); Check(Vault::Filed().empty() && Whole("Spirit", 4), "a. ... once, with all runes");

	Rescued({spirit()}); Take("Spirit"); Check(Whole("Spirit", 4), "b. taken out"); Frames(30);
	if (Find("Spirit") != nullptr) { Body("Spirit", 4); Save(); const auto id = Slot("Spirit"); const bool in = PutUp("Spirit") == Put::In; Check(in && back(id) && Whole("Spirit", 4, 4), "b. ... worn, saved, in and back in the same game"); }
	Exit(); Start("Ama"); Exit(); Start("Ama"); Check(AllOnce() && Has(Live.items, "Spirit") + InVault("Spirit") == 1, "b. ... once");

	World(); Start("Ama"); Live.items.push_back(spirit()); Live.items.push_back(Thing("Crescent", "bsd", 0, 6, {"Shael", "Um", "Tir"})); Live.items.push_back(Thing("Buckler", "buc", 555, 7, {"Ruby"})); Body("Spirit", 4); Body("Crescent", 11); Body("Buckler", 5); Frames(60);
	for (int i = 1; i <= 2; ++i, Frames(30)) {
		const auto a = Slot("Spirit"), b = Slot("Crescent"), c = Slot("Buckler");
		const bool in = PutUp("Spirit") == Put::In && PutUp("Crescent") == Put::In && PutUp("Buckler") == Put::In;
		const bool good = back(c), good2 = back(b), good3 = back(a);
		Check(in && good && good2 && good3 && Whole("Spirit", 4, 4) && Whole("Crescent", 3, 11) && Whole("Buckler", 1, 5), text("c. three pieces in one Equip and back", i).c_str());
	}
	{   // what the Merc Bundle read for its extra mercenaries when the game began is on the list
		wearSpirit(); for (const auto& n : NumbersIn(BytesOf(*Find("Spirit")))) PutOnList(n);
		const auto id = Slot("Spirit"); const bool in = PutUp("Spirit") == Put::In; Check(in && back(id) && Whole("Spirit", 4, 4), "c. read by somebody else in this game: in and back");
	}

	Rescued({Thing("Armor", "uar", 700, 5, {"Jah", "Ith", "Ber"})});
	for (int i = 1; i <= 3; ++i) {
		Take("Armor"); Check(Whole("Armor", 3) && InVault("Armor") == 0, text("d. Iron Golem: its item is taken out", i).c_str());
		if (Find("Armor") == nullptr) break;
		Frames(30); Golem("Armor"); GolemGone(); Check(InVault("Armor") == 1 && Has(Live.items, "Armor") == 0 && AllOnce(), "d. ... a golem of it, gone: in the vault");
	}
	Take("Armor"); Exit(); Start("Ama"); Exit(); Start("Ama"); Check(AllOnce() && Has(Live.items, "Armor") == 1 && InVault("Armor") == 0, "d. ... saved: once");

	for (const bool golem : {true, false}) {   // a rune that came out of the vault in this game sits in another item now
		Rescued({Thing("X", "uar", 701, 5, {"Jah"})}); Live.items.push_back(Thing("Y", "xar", 702, 6)); Take("X"); Frames(30);
		if (Find("X") == nullptr || Find("X")->sockets.empty()) { Check(false, "e. X taken out"); continue; }
		Unsocket("X", 8); Socket("Jah", "Y"); Frames(30);
		if (golem) { Golem("Y"); GolemGone(); Take("Y"); }
		else { Body("Y", 3); Frames(30); const auto id = Slot("Y"); if (PutUp("Y") == Put::In) (void)back(id); }
		const bool here = Find("Y") != nullptr, stays = !here && (golem ? InVault("Y") == 1 : Coming() == 1);
		Check((here ? Find("Y")->sockets.size() == 1 : stays) && AllOnce(), golem ? "e. its rune in another item, a golem of that, taken out: never without the rune" : "e. its rune in another item, Equip in and back: never without the rune");
		Check(here, "e. ... and it comes at once");
		Exit(); Start("Ama"); Exit(); Start("Ama"); Check(AllOnce() && Census(true).size() >= 3 && (Find("Y") != nullptr ? Find("Y")->sockets.size() == 1 : InVault("Y") == 1), "e. ... later too");
	}

	for (const bool equip : {false, true}) {   // from the console or a shop: the reader takes that mark off
		Fake one = Thing("Moon", "bsd", 0, 5, {"Shael", "Um", "Tir"});
		for (auto* f : {&one, &one.sockets[0], &one.sockets[1], &one.sockets[2]}) f->bytes[1] |= ShopMark;
		if (equip) { World(); Start("Ama"); Live.items.push_back(one); Body("Moon", 4); Frames(60); const auto id = Slot("Moon"); Lines.clear(); (void)PutUp("Moon"); (void)back(id); }
		else { Rescued({one}); Lines.clear(); Take("Moon"); }
		Check(Whole("Moon", 3) && Logged("DIFFERENT") == 0 && Logged("the same") == 1, equip ? "f. Equip: the mark of a shop is no difference" : "f. taken out: the mark of a shop is no difference");
	}

	wearSpirit();
	for (int i = 1; i <= 2; ++i, Frames(30)) { const auto id = Slot("Spirit"); const bool in = PutUp("Spirit") == Put::In; Guest(); Check(in && back(id) && Whole("Spirit", 4, 4), text("g. a guest joins between in and back", i).c_str()); }

	enum class At { Bag, Stash, Cursor, Merc, Golem };
	for (const At at : {At::Bag, At::Stash, At::Cursor, At::Merc, At::Golem}) for (const std::uint32_t seed : {703U, 0U}) {   // a copied character
		Rescued({Thing("Twin", "uar", seed, 5, {"Jah"})});
		Fake two = Thing("Twin", "uar", seed, 5, {"Jah"}); for (const auto& e : Vault::List()) if (e.item.name == "Twin") { two.bytes = e.item.bytes.substr(0, FullSize); two.sockets[0].bytes = e.item.bytes.substr(FullSize); }
		if (at == At::Stash) { Lay(two, Box::SharedStash, 2, 5, 5); Stash.push_back(two); } else { Lay(two, Box::Inventory, -1, 5, 0); Live.items.push_back(two); }
		auto* f = Find("Twin");
		if (at == At::Cursor) f->box = Box::Cursor;
		if (at == At::Merc) Wear(*f, 3);
		if (at == At::Golem) Golem("Twin");
		Take("Twin"); Check(InVault("Twin") == 1 && Has(Live.items, "Twin") + Has(Stash, "Twin") == 1 && Vault::LastAnswer().find("would delete one of the two") != std::string::npos, ("h. he has one like it (" + std::to_string(static_cast<int>(at)) + ", " + std::to_string(seed) + "): no second one").c_str());
	}
	{   // two in the vault with one number (copied characters)
		Fake one = Thing("Twin", "uar", 704, 5, {"Jah"}), two = one; Lay(two, Box::SharedStash, 1, 5, 5);
		World(); Disk["Ama"].items.push_back(one); StashDisk[false].push_back(two); Start("Ama"); Frames(60); Exit(); Away(Disk["Ama"].items, "Twin"); Away(StashDisk[false], "Twin"); Start("Ama"); Frames(30);
		if (InVault("Twin") == 2) { Take("Twin"); Frames(5); Take("Twin"); Check(Has(Live.items, "Twin") == 1 && InVault("Twin") == 1 && Vault::LastAnswer().find("would delete one of the two") != std::string::npos, "h. two alike in the vault: one of them"); }
	}
	{   // potions and the like have no number of their own: two equal ones are nothing special
		Fake one = Thing("Potion", "hp5", 0, 5); Plain(one); Rescued({one}); Live.items.push_back(one); Live.items.back().id = NextUnit++; Take("Potion"); Check(Has(Live.items, "Potion") == 2 && InVault("Potion") == 0, "h. a potion without a number: as always");
	}
	Exit();
}

// The game's code or its list is not as we know it, and what does not come whole.
void Careful() {
	using SkArmoryVault::Back;
	using SkArmoryVault::Put;
	char       why[200] {};
	const auto back = [&](std::uint32_t id) { why[0] = 0; return Vlt->back(id, why, sizeof(why)); };
	const auto armor = [](std::uint32_t seed = 700) { return Thing("Armor", "uar", seed, 5, {"Jah", "Ith", "Ber"}); };
	const auto says = [](const char* text) { return Vault::LastAnswer().find(text) != std::string::npos; };
	const auto worn = [&](const Fake& one, int slot) { World(); Start("Ama"); Live.items.push_back(one); Body(one.name, slot); Frames(60); };
	const auto lastStart = [] { int n = 0; for (const auto& l : Lines) n += l.find("it can NOT be emptied") != l.npos ? 1 : 0; return n; };

	enum class Odd { Code, Hook, Count, Room, Pointer, Object };
	for (const Odd odd : {Odd::Code, Odd::Hook, Odd::Count, Odd::Room, Odd::Pointer}) {   // it can not be emptied
		const std::string which = " (" + std::to_string(static_cast<int>(odd)) + ")";
		List good {};
		const auto bad = [&](bool on) {
			auto& list = TheList();
			if (odd == Odd::Code) Witness(!on);
			if (odd == Odd::Hook) Hooked = on;
			if (on) good = list;
			if (odd == Odd::Count) list.count = on ? 2'000'000 : good.count;
			if (odd == Odd::Room) list.room = on ? (1ULL << 63) : good.room;
			if (odd == Odd::Pointer) list.first = on ? reinterpret_cast<char*>(0x123456789000) : good.first;
		};
		// the reader itself needs a good list here, so the odd ones are only looked at
		const bool plays = odd == Odd::Code || odd == Odd::Hook;
		Rescued({armor()}); PutOnList(std::string(NumberSize, 'x'));
		bad(true);
		const List was = TheList();
		const auto look = SkItemBytes::LookAtList(&Ctx, GameObject.data());
		Check(!look.good && !look.why.empty() && std::memcmp(&was, &TheList(), sizeof(was)) == 0, ("i. the list can not be emptied: it says so" + which + ": " + look.why).c_str());
		Check(!Vlt->may(why, sizeof(why)) && std::strstr(why, "could not give it back") != nullptr, "i. ... Equip puts nothing into the vault");
		if (plays) {
			Take("Armor"); Check(Whole("Armor", 3) && OnList(std::string(NumberSize, 'x')) && TheList().count == 5, "i. ... taken out the first time: as always, and nothing was written");
			Body("Armor", 3); Frames(30); Check(PutUp("Armor") == Put::No && Whole("Armor", 3, 3), "i. ... worn, Equip: refused, nothing changes");
			Golem("Armor"); GolemGone(); Take("Armor"); Check(InVault("Armor") == 1 && Has(Live.items, "Armor") == 0 && says("a second time in the same game. Leave the game once") && Deleted == 0, "i. ... a second time in this game: not tried, and it says why");
			bad(false); Take("Armor"); Check(Whole("Armor", 3) && !OnList(std::string(NumberSize, 'x')), "i. ... good again: it comes");
			Exit(); Lines.clear(); bad(true); Start("Ama"); Check(lastStart() == 1, "i. ... a line at the start says it"); bad(false);
			Exit(); Lines.clear(); Start("Ama"); Check(lastStart() == 0 && Logged("it can be emptied before") == 1, "i. ... and that it can be emptied");
			// in the vault already when the code is another one: one try all the same, and a look at it
			worn(armor(), 3); { const auto id = Slot("Armor"); const bool in = PutUp("Armor") == Put::In; bad(true); Check(in && back(id) == Back::Worn && Whole("Armor", 3, 3), "i. ... Equip has it already: tried once, it comes"); bad(false); }
			worn(armor(), 3); { const auto id = Slot("Armor"); const auto numbers = NumbersIn(BytesOf(*Find("Armor"))); const bool in = PutUp("Armor") == Put::In; PutOnList(numbers[0]); bad(true); const auto first = back(id); const int asked = Deleted; Check(in && first == Back::No && back(id) == Back::No && Deleted == asked && Coming() == 1 && Has(Live.items, "Armor") == 0, "i. ... and it does not come: asked once, it stays"); bad(false); }
			worn(armor(), 3); { const auto id = Slot("Armor"); const auto numbers = NumbersIn(BytesOf(*Find("Armor"))); const bool in = PutUp("Armor") == Put::In; PutOnList(numbers[2]); bad(true); Check(in && back(id) == Back::No && std::strstr(why, "stays in the vault") != nullptr && Coming() == 1 && Has(Live.items, "Armor") == 0 && AllOnce(), "i. ... it comes without a rune: destroyed again, it stays, whole"); bad(false); }
			Exit(); Start("Ama"); Take("Armor"); Check(Whole("Armor", 3), "i. ... and comes with all runes in the next game");
		} else bad(false);
	}
	{   // the memory itself
		NewGameObject(); auto look = SkItemBytes::LookAtList(&Ctx, GameObject.data()); Check(look.good && look.count == 0, "j. a new game has no list yet: fine");
		RoomMark = 1ULL << 63; PutOnList(std::string(NumberSize, 'a')); PutOnList(std::string(NumberSize, 'b')); look = SkItemBytes::LookAtList(&Ctx, GameObject.data()); Check(look.good && look.count == 2, "j. the top bit of its room is no room"); RoomMark = 0;
		Check(!SkItemBytes::LookAtList(&Ctx, reinterpret_cast<void*>(0x20)).good && !SkItemBytes::LookAtList(&Ctx, reinterpret_cast<void*>(0x123456780000)).good, "j. no game object there: no, and no crash");
		Check(SkItemBytes::LookAtList(&Ctx, nullptr).good, "j. without a game only the code is looked at");
		const auto whole = GameObject; auto after = GameObject; std::memset(after.data() + 0x1AA70, 0, 8);
		const auto making = SkItemBytes::MakeUnitItems(&Ctx, GameObject.data(), &Live, "xx");
		Check(making.emptied && making.list.count == 2 && GameObject == after && whole != after, "j. these 8 bytes and no others are written");
	}
	{   // the same but for the mark of a shop
		Fake f = armor(); for (auto* one : {&f, &f.sockets[0], &f.sockets[2]}) one->bytes[1] |= ShopMark;
		const std::string stored = BytesOf(f); std::string now = stored; for (std::size_t i = 0; i < 4; ++i) now[i * FullSize + 1] &= ~ShopMark;
		Check(SkItemBytes::SameButShop(stored, now, 3) && SkItemBytes::SameButShop(stored, stored, 3), "k. the mark of a shop is taken off: the same");
		Check(!SkItemBytes::SameButShop(now, stored, 3), "k. ... there now and not before: not the same");
		Check(!SkItemBytes::SameButShop(stored, now.substr(0, 3 * FullSize), 3) && !SkItemBytes::SameButShop(stored, now, 0), "k. ... shorter, or more marks than things: not the same");
		std::string other = now; other[2 * FullSize + 20] ^= 1; Check(!SkItemBytes::SameButShop(stored, other, 3), "k. ... another bit: not the same");
	}
	const auto twins = [&](std::uint32_t seed) { Fake f = armor(seed); f.sockets[1].bytes = f.sockets[0].bytes; return f; };   // two runes in it have one number: the game takes one of them, whatever the list says
	for (const std::uint32_t seed : {710U, 0U}) {
		worn(twins(seed), 3); { const auto id = Slot("Armor"); const bool in = PutUp("Armor") == Put::In; Check(in && back(id) == Back::No && Coming() == 1 && Has(Live.items, "Armor") == 0, "l. Equip: it does not come whole: destroyed again, it stays in the vault"); }
		Exit(); Start("Ama"); Check(InVault("Armor") == 1, "l. ... it can be taken out in the next game"); Take("Armor"); Check(InVault("Armor") == 1 && Has(Live.items, "Armor") == 0 && says("Leave the game once and come back, then take it out"), "l. ... taken out, not whole either: it stays, and it says so");
		Rescued({twins(seed)}); Take("Armor"); Check(InVault("Armor") == 1 && Has(Live.items, "Armor") == 0 && says("stays in the vault. Leave the game once"), "l. taken out: the same for what the game could not keep");
		Fake* const hand = &Live.items.front(); hand->box = Box::Cursor; Take("Armor"); Check(InVault("Armor") == 1 && Has(Live.items, "Armor") == 0 && hand->box == Box::Cursor, "l. ... with something in his hand"); Lay(*hand, Box::Inventory, -1, 0, 0);
		// the game does not destroy it: never two
		No.destroy = true; Take("Armor"); No = {}; Check(InVault("Armor") == 0 && Has(Live.items, "Armor") == 1 && says("CAREFUL") && Logged("NOT WHOLE") > 0, "m. taken out, not whole, not to be destroyed: it counts as taken out, with a warning");
		Exit(); Start("Ama"); Exit(); Start("Ama"); Check(InVault("Armor") + Has(Live.items, "Armor") == 1, "m. ... once");
		worn(twins(seed), 3); { const auto id = Slot("Armor"); const bool in = PutUp("Armor") == Put::In; No.destroy = true; const auto got = back(id); No = {}; Check(in && got == Back::Unwhole && Coming() == 1 && back(id) == Back::No && Vault::List().empty() && Has(Live.items, "Armor") == 1, "m. Equip: the same: never 'worn again', nobody can take it out"); }
		for (auto& f : Live.items) if (f.box == Box::Cursor) Lay(f, Box::Inventory, -1, 6, 0);
		Exit(); Start("Ama"); if (WaitN("Armor") == 1) Answer("Armor", false); Check(InVault("Armor") + Has(Live.items, "Armor") == 1 && Vault::Filed().empty(), "m. ... his next start decides: once");
	}
	{   // its place is taken: later
		worn(armor(), 3); const auto id = Slot("Armor"); const bool in = PutUp("Armor") == Put::In; Fake other = Thing("Other", "uar", 720, 6); Live.items.push_back(other); Body("Other", 3);
		Check(in && back(id) == Back::NotYet && Coming() == 1, "n. its place is not free: not yet"); Lay(*Find("Other"), Box::Inventory, -1, 6, 0); Check(back(id) == Back::Worn && Whole("Armor", 3, 3), "n. ... free again: worn");
	}
	{   // X in the vault, the game saves, X back, a rune out of it, X in again, the game dies: that save has neither X nor the rune
		worn(armor(), 3); auto id = Slot("Armor"); (void)PutUp("Armor"); Save(); const bool good = back(id) == Back::Worn; Unsocket("Armor", 8); Frames(30);
		Check(good && PutUp("Armor") == Put::No && Said.find("leave the game and come back first") != std::string::npos && Whole("Armor", 2, 3), "o. taken back, a rune out of it, Equip again: refused"); Crash(); Start("Ama");
		Check(InVault("Armor") == 1 && AllOnce(), "o. ... killed: it is in the vault"); Take("Armor"); Check(Whole("Armor", 3), "o. ... with all runes");
		worn(armor(), 3); id = Slot("Armor"); (void)PutUp("Armor"); (void)back(id); Find("Armor")->bytes[34] ^= 1; for (auto& f : Find("Armor")->sockets) f.bytes[1] |= ShopMark; Frames(30); Check(PutUp("Armor") == Put::In, "o. another durability: taken");
	}
	{   // a golem of a piece that Equip had in its hands, then the game dies: two notes of one item
		Rescued({}); Live.items.push_back(armor()); Body("Armor", 3); Frames(30); (void)PutUp("Armor"); Exit(); Start("Ama"); Frames(30); Take("Armor"); Frames(30); Golem("Armor"); GolemGone(); Crash(); Start("Ama");
		Check(InVault("Armor") == 1 && AllOnce(), "p. from Equip, taken out, a golem of it, gone, killed before a save: once in the vault");
	}
	{   // a golem of a piece from the shared stash, killed before a save, and another one takes it from there
		World(); Start("Barb"); Move(Stash, Live.items, "the uar 41", Box::Inventory, -1, 5, 0); Frames(30); Golem("the uar 41"); GolemGone(); const bool in = InVault("the uar 41") == 1; Crash(); Start("Ama");
		Check(in && InVault("the uar 41") == 0 && Has(Stash, "the uar 41") == 1, "p. a golem of a piece from the shared stash, killed: it lies there again, not in the vault"); Move(Stash, Live.items, "the uar 41", Box::Inventory, -1, 5, 0); Exit(); Start("Barb"); Check(InVault("the uar 41") == 0 && AllOnce(), "p. ... nor when its owner comes");
	}
	{   // the same with his own piece: the game saves while the golem lives and again without it, then dies. The other one is a copy of him and has one like it
		World(); Fake copy = armor(); Start("Barb"); Lay(copy, Box::Inventory, -1, 5, 0); Live.items.push_back(copy); Exit(); Disk["Ama"].items.push_back(copy); Start("Barb"); Golem("Armor"); GolemGone(); Save(); Crash();
		Start("Ama"); Check(InVault("Armor") == 1 && Has(Live.items, "Armor") == 1, "p. a golem of his own piece, saved, killed: a copied character comes first and does not take it out of the vault"); Take("Armor"); Check(InVault("Armor") == 1, "p. ... and can not have a second one");
		Exit(); Start("Barb"); Check(InVault("Armor") == 1 && Has(Live.items, "Armor") == 0, "p. ... its owner comes: it is there");
	}
	// the golem is gone, the game saves by itself and is killed before the loader has written its shared data (up to five seconds)
	for (const int frames : {0, 100, 300}) {
		World(); Start("Ama"); Frames(200); Golem("the rin 11"); Save(); GolemGone(); Save(); Frames(frames); Late(); Crash(false); Start("Ama");
		Check(InVault("the rin 11") == 1 && AllOnce(), std::string("p. golem gone, saved, killed before the vault was written, frames " + std::to_string(frames)).c_str()); Exit(); Start("Barb"); Check(InVault("the rin 11") == 1, "p. ... for the other one too"); Take("the rin 11"); Exit(); Start("Ama"); Exit(); Start("Barb");
		Check(Has(Live.items, "the rin 11") == 1 && InVault("the rin 11") == 0 && AllOnce(), "p. ... taken out by the other one: once");
	}
	// ... and taken out again at once, saved, killed: his data must not bring it a second time
	World(); Start("Ama"); Frames(200); Golem("the rin 11"); GolemGone(); Take("the rin 11"); Save(); Late(); Crash(false); Start("Ama"); Check(Has(Live.items, "the rin 11") == 1 && InVault("the rin 11") == 0 && AllOnce(), "p. golem gone, taken out at once, saved, killed: he has it, the vault not");
	World(); Start("Ama"); Frames(200); Golem("the rin 11"); GolemGone(); Take("the rin 11"); Away(Live.items, "the rin 11"); Exit(); Start("Ama"); Check(InVault("the rin 11") == 0 && WaitN("the rin 11") == 0, "p. golem gone, taken out, sold: forgotten");
	// a copied character who never played with the bundle wears one like the piece that Equip put in
	for (const int when : {0, 1, 2}) {   // 0 = it can be taken out already, 1 = its owner was not back yet, 2 = nor saved: he was killed
		const char* const X = "the rin 11";
		World(); Man copy = Disk["Ama"]; copy.data.clear(); copy.flags = Data::CharacterDataNoFile; Disk["Copy"] = copy; WriteSave("Copy", copy);
		Start("Ama"); Body(X, 6); const bool in = PutUp(X) == Put::In; if (when == 2) { Save(); Late(); Crash(false); } else Exit();
		if (when == 0) { Start("Ama"); Exit(); }
		Start("Copy"); Take(X); Check(in && Has(Live.items, X) == 1 && Vault::Filed().size() == 1, std::string("s. a copied character comes, way " + std::to_string(when)).c_str()); Exit(); Start("Ama");
		if (WaitN(X) == 1) Answer(X, true);
		Check(InVault(X) == 1 && Has(Live.items, X) == 0, "s. ... it is there for its owner");
	}
	// one like it lies on his corpse
	{ Fake twin = armor(); Rescued({twin}); twin.id = NextUnit++; Live.items.push_back(twin); Body("Armor", 3).corpse = true; Take("Armor"); Check(InVault("Armor") == 1 && Has(Live.items, "Armor") == 1, "h. one like it lies on his corpse: no second one"); }
	// its place can not be read right after it was made
	for (const bool equip : {false, true}) {
		if (equip) { worn(armor(), 3); (void)PutUp("Armor"); Exit(); Start("Ama"); } else Rescued({armor()});
		No.place = true; Take("Armor"); No = {}; Check(InVault("Armor") == 0 && Has(Live.items, "Armor") == 1 && says("is in your inventory"), "t. its place can not be read after it was made: he has it, the vault not"); Exit(); Start("Barb"); Check(InVault("Armor") == 0, "t. ... nor for the other one");
	}
	{   // it was red when Equip took it off: the loader never puts such a piece on
		Fake red = armor(); red.bytes[1] |= RedMark; worn(red, 3); const auto id = Slot("Armor"); const bool in = PutUp("Armor") == Put::In; Check(in && back(id) == Back::Worn && Whole("Armor", 3, 3), "r. a red piece in and back: worn as it was, not on the cursor");
	}
	{   // broken: the loader does not put such a piece on either
		Fake old = armor(); old.bytes[1] |= BrokenMark; worn(old, 3); const auto id = Slot("Armor"); const bool in = PutUp("Armor") == Put::In; Check(in && back(id) == Back::Worn && Whole("Armor", 3, 3) && Logged("is broken and is worn as it was") == 1, "r. a broken piece in and back: worn as it was, not on the cursor");
		Exit(); Start("Ama"); Check(Whole("Armor", 3, 3) && Vault::Filed().empty() && Vault::List().empty(), "r. ... saved: once");
	}
	for (const int strength : {60, 100}) {   // too heavy when it comes back: the points of the build are still there
		worn(armor(), 3); Heavy["Armor"] = 90; const auto id = Slot("Armor"); const bool in = PutUp("Armor") == Put::In; Strength = strength; Lines.clear();
		Check(in && back(id) == Back::Worn && Whole("Armor", 3, 3) && Logged("onto the cursor") == (strength == 100 ? 1 : 0) && Logged("too heavy now") == (strength == 60 ? 1 : 0), strength == 60 ? "r. too heavy when it comes back: worn, not on the cursor" : "r. ... strong enough: off and on, so that it counts");
		Strength = 100; Heavy.clear(); Exit(); Start("Ama"); Check(Whole("Armor", 3, 3) && Vault::Filed().empty() && Vault::List().empty(), "r. ... saved: once");
	}
	{   // the loader says no although it was asked before: it is on the cursor, asked again it is only put on, never made a second time
		worn(armor(), 3); const auto id = Slot("Armor"); const bool in = PutUp("Armor") == Put::In; No.on = true; const auto first = back(id), second = back(id); const bool held = Has(Live.items, "Armor") == 1 && Find("Armor")->box == Box::Cursor; No = {};
		Check(in && first == Back::NotYet && second == Back::NotYet && held && back(id) == Back::Worn && Whole("Armor", 3, 3) && Logged("is made again") == 1, "r. the loader does not put it on: on the cursor, later worn, made once");
	}
	{   // the list in the console
		World(); Start("Ama"); const auto told = [] { Lines.clear(); D2RL::ConsoleCommandContext c {}; c.args = ""; (void)Typed(nullptr, &c, nullptr); return Logged("The vault is empty.") * 10 + Logged("Nothing can be taken out now."); };
		Check(told() == 10, "q. skvault: the vault is empty"); Body("the rin 11", 6); Frames(30); (void)PutUp("the rin 11"); Check(told() == 1, "q. ... something is on its way into it: nothing can be taken out now");
	}
	Exit();
}

// Random players again: here every number is counted, of items and of the runes in them. Runes wander from item to item, golems are made and die, guests join, Equip
// goes there and back, the game dies. "wrong" = the game's code is another one now and then, so the list can not be emptied.
struct Wander {
	std::mt19937 r; bool crash = false, wrong = false;
	std::vector<std::string> trace;
	std::map<std::string, std::string> names;              // number -> name
	std::set<std::string>    alive, saved;                  // what there is; ... when the game was saved last
	int  bad = 0, seq = 0, equips = 0, backs = 0, golems = 0, takes = 0, refused = 0, moves = 0;
	bool dirty = false;                                     // something went into or out of a socket since the last save
	int  R(int n) { return static_cast<int>(r() % static_cast<unsigned>(n)); }
	void T(std::string t) { trace.push_back(std::move(t)); }
	void Keep(const char* when) { Save(); saved = alive; dirty = false; T(std::string("  saved ") + when); }
	static auto Loose(const Fake& f) -> bool { return !f.golem && !f.merc && !f.corpse && f.box != Box::Cursor; }
	auto Pick(const std::function<bool(const Fake&)>& good) -> Fake* {
		std::vector<Fake*> out;
		for (auto& f : Live.items) if (Loose(f) && good(f)) out.push_back(&f);
		return out.empty() ? nullptr : out[static_cast<std::size_t>(R(static_cast<int>(out.size())))];
	}
	static auto IsRune(const Fake& f) -> bool { return f.code == Code("r07"); }
	int spot = 0;
	void Spread(Fake& f) {   // a free cell in the bag, else somewhere in the stash
		for (int i = R(20), n = 0; n < 20; ++n, i = (i + 1) % 20) if (std::none_of(Live.items.begin(), Live.items.end(), [&](const Fake& o) { return &o != &f && o.box == Box::Inventory && o.x == i % 10 && o.y == i / 10; })) return Lay(f, Box::Inventory, -1, i % 10, i / 10);
		++spot; Lay(f, Box::PersonalStash, -1, spot % 10, spot / 10 % 10);
	}
	void Look(const std::string& when) {
		const auto usable = Census(true), all = Census(false);
		const auto wrongOne = [&](const std::string& n, const char* what) { ++bad; T("*** " + std::string(what) + " " + names[n] + ", " + when); for (std::size_t z = Lines.size() > 16 ? Lines.size() - 16 : 0; z < Lines.size(); ++z) T("      | " + Lines[z].substr(0, 260)); };
		if (bad != 0) return;
		for (const auto& [n, count] : usable) if (count > 1) return wrongOne(n, "TWICE");
		for (const auto& n : alive) if (all.count(n) == 0) return wrongOne(n, "GONE");
	}
	void New(bool rune) {
		Fake f = ::Make(rune ? "r07" : R(3) ? "uar" : "crs", rune ? 0 : R(3) ? 5000U + static_cast<unsigned>(seq) : 0, Box::Inventory, -1, 0, 0);
		if (f.code == Code("crs")) f.seed = 0;
		f.name = (rune ? "rune" : f.seed != 0 ? "item" : "word") + std::to_string(++seq);
		if (R(4) == 0) f.bytes[1] |= ShopMark;
		Spread(f);
		names[NumberOf(f.bytes)] = f.name; alive.insert(NumberOf(f.bytes));
		Live.items.push_back(f);
		T("  new " + f.name);
	}
	void Equip(const std::string& first = {}) {
		struct One { std::string name; std::uint32_t id; };
		std::vector<One> in;
		int slot = 1;
		if (std::any_of(Live.items.begin(), Live.items.end(), [](const Fake& f) { return f.box == Box::Cursor; })) return;
		std::vector<std::string> chosen;
		if (const auto* f = first.empty() ? nullptr : Find(first); f != nullptr && Loose(*f) && f->box != Box::Equipment) {
			while (std::any_of(Live.items.begin(), Live.items.end(), [&](const Fake& o) { return o.box == Box::Equipment && !o.merc && o.x == slot; })) ++slot;
			if (slot > 10) return;
			(void)Body(first, slot); chosen.push_back(first);
		}
		for (int n = first.empty() ? 1 + R(3) : R(2); n > 0; --n) if (auto* f = Pick([&](const Fake& one) { return !IsRune(one) && one.box != Box::Equipment; }); f != nullptr) {
			while (std::any_of(Live.items.begin(), Live.items.end(), [&](const Fake& o) { return o.box == Box::Equipment && !o.merc && o.x == slot; })) ++slot;
			if (slot > 10) break;
			(void)Body(f->name, slot); chosen.push_back(f->name);
		}
		for (auto& f : Live.items) if (f.box == Box::Equipment && !f.merc && R(2) && std::find(chosen.begin(), chosen.end(), f.name) == chosen.end()) chosen.push_back(f.name);
		Frames(30);
		if (R(4) == 0) Keep("before Equip");
		const auto faults = [&] { No = {}; if (R(8) == 0) switch (R(5)) { case 0: No.cursor = true; break; case 1: No.destroy = !wrong; break; case 2: No.answer = true; break; case 3: No.on = true; break; default: No.make = true; } };
		bool all = true;
		for (const auto& n : chosen) {
			const auto id = Slot(n);
			faults(); const auto got = PutUp(n); No = {};
			T("  EQUIP " + n + ": " + (got == SkArmoryVault::Put::In ? "in" : got == SkArmoryVault::Put::No ? "no, " + Said : "not known, " + Said));
			if (got != SkArmoryVault::Put::No) { in.push_back({n, id}); ++equips; }
			Look("after in");
			if (got != SkArmoryVault::Put::In) { all = false; break; }
		}
		if (R(5) == 0) Keep("with it in the vault");
		if (R(4) == 0) Guest();
		if (wrong && R(4) == 0) Witness(false);
		if (all && R(3) == 0) return;
		for (auto it = in.rbegin(); it != in.rend(); ++it) {
			char why[200] {};
			faults(); bool good = GoesBack(it->id, why, sizeof(why)); No = {};
			if (!good && R(2)) good = GoesBack(it->id, why, sizeof(why));
			backs += good;
			if (good) made.insert(it->name);
			T("  ... " + it->name + (good ? ": worn again" : std::string(": not back, ") + why));
			Look("after back");
			if (const auto* f = Find(it->name); good && (f == nullptr || f->box != Box::Equipment)) { ++bad; T("*** NOT WORN " + it->name); }
		}
		for (auto& f : Live.items) if (f.box == Box::Cursor) Spread(f);
	}
	void Short() {   // the shortest way to a rune that was made in this game and is made once more, in another item
		Fake* const from = Pick([&](const Fake& one) { return !one.sockets.empty() && made.count(one.name) != 0; });
		if (from == nullptr) return;
		const std::string a = from->name;
		Fake* const to = Pick([&](const Fake& one) { return !IsRune(one) && one.name != a && one.sockets.size() < 4; });
		if (to == nullptr) return;
		const std::string b = to->name;
		Unsocket(a, 0); Spread(Live.items.back()); const std::string rune = Live.items.back().name; Socket(rune, b); dirty = true; ++moves;
		T("  " + rune + " out of " + a + " into " + b);
		if (R(2)) return Equip(b);
		if (GolemUnit != 0 || Find(b)->box == Box::Equipment) return;
		Frames(30); Keep("before the golem"); T("  a golem of " + b + ", gone"); Golem(b); GolemGone(); ++golems;
	}
	std::set<std::string> made;                             // came out of the vault in this game
	void Act() {
		if (R(5) == 0) { Short(); return Look("after the short way"); }
		if (wrong && R(6) == 0) { const bool good = R(2); Witness(good); T(std::string("  the game's code is ") + (good ? "right" : "WRONG")); }
		switch (R(12)) {
		case 0: case 1: if (Live.items.size() < 14) New(R(2) == 0); break;
		case 2: case 3:   // a rune into an item
			if (auto* rune = Pick(IsRune), *f = Pick([](const Fake& one) { return !IsRune(one) && one.sockets.size() < 4; }); rune != nullptr && f != nullptr) { const std::string a = rune->name, b = f->name; Socket(a, b); dirty = true; ++moves; T("  " + a + " into " + b); }
			break;
		case 4:           // ... and out of it
			if (auto* f = Pick([](const Fake& one) { return !one.sockets.empty(); }); f != nullptr) { const std::string b = f->name; Unsocket(b, 0); Spread(Live.items.back()); dirty = true; ++moves; T("  " + Live.items.back().name + " out of " + b); }
			break;
		case 5: case 6: Equip(); break;
		case 7: case 8: {
			const auto list = Vault::List();
			if (list.empty()) break;
			const auto& e = list[static_cast<std::size_t>(R(static_cast<int>(list.size())))];
			if (e.item.name == "Gold") break;
			for (auto& f : Live.items) if (f.box == Box::Inventory && R(3) == 0) { ++spot; Lay(f, Box::PersonalStash, -1, spot % 10, spot / 10 % 10); }
			if (!wrong && R(10) == 0) No.make = true;
			Vault::TakeOut(e.id); Work(); No = {};
			const bool out  = Vault::List().size() < list.size();
			if (out) made.insert(e.item.name);
			takes += out; refused += !out;
			T("  take " + std::to_string(e.id) + " " + e.item.name + ": " + Vault::LastAnswer());
			break;
		}
		case 9:
			if (GolemUnit != 0) { T("  the golem is gone"); GolemGone(); ++golems; }
			else if (auto* f = Pick([](const Fake& one) { return !IsRune(one) && one.box != Box::Equipment; }); f != nullptr) { const auto n = f->name; Frames(30); if (dirty) Keep("before the golem"); T("  a golem of " + n); Golem(n); }   // dirty: see Run
			break;
		case 10: if (R(2)) { Guest(); T("  a guest joins"); } else Keep("by itself"); break;
		default:
			if (R(3) == 0) { if (auto* f = Pick([](const Fake&) { return true; }); f != nullptr) { T("  sell " + f->name); for (const auto& n : NumbersIn(BytesOf(*f))) alive.erase(n); Away(Live.items, std::string(f->name)); } }
			else if (R(2)) { if (auto* f = Pick([](const Fake& one) { return one.box != Box::Equipment; }); f != nullptr) { const auto n = f->name; ++spot; T("  " + n + " -> shared stash"); Move(Live.items, Stash, n, Box::SharedStash, R(4), spot % 10, spot / 10 % 10); } }
			else { std::vector<std::string> out; for (const auto& f : Stash) if (f.tab >= 0) out.push_back(f.name); if (!out.empty()) { const auto n = out[static_cast<std::size_t>(R(static_cast<int>(out.size())))]; T("  " + n + " <- shared stash"); Move(Stash, Live.items, n, Box::PersonalStash, -1, 0, 0); Spread(Live.items.back()); } }
		}
		Frames(R(3) == 0 ? 60 : 12);
		Look("in the game");
	}
	void Answers() {
		for (const auto& e : Vault::Waits(Who)) {
			if (e.item.name == "Gold") continue;
			// he knows what he had when the game was saved, and what he sold. What came after that save can be there in parts, as it was before
			const auto all   = Census(true);
			const auto parts = NumbersIn(e.item.bytes);
			const bool lost  = !parts.empty() && alive.count(parts[0]) != 0 && std::none_of(parts.begin(), parts.end(), [&](const std::string& n) { return all.count(n) != 0; });
			T("  asked about " + std::to_string(e.id) + " " + e.item.name + (lost ? ": lost" : ": not lost"));
			Vault::Answered({e.id}, lost); Work();
		}
	}
	void Run(int games) {
		::World(); Witness(true);
		for (auto* list : {&Disk["Ama"].items, &Disk["Barb"].items, &StashDisk[false]}) for (const auto& f : *list) if (const auto n = NumberOf(f.bytes); f.tab >= 0 || list != &StashDisk[false]) { names[n] = f.name; alive.insert(n); }
		saved = alive;
		for (int g = 0; g < games && bad == 0; ++g) {
			const std::string who = R(3) ? "Ama" : "Barb";
			T("game of " + who); Witness(!wrong || R(3) != 0); made.clear(); Start(who); Frames(20);
			Answers(); Look("at the start");
			for (const auto& [n, c] : Census(true)) if (names.count(n) != 0) alive.insert(n);   // sold after the last save, then the game died: there again
			dirty = false; saved = alive;
			for (int k = 2 + R(14); k > 0 && bad == 0; --k) Act();
			if (GolemUnit != 0 && R(2)) { GolemGone(); T("  the golem is gone"); }
			if (crash && R(3) == 0) {   // what is new since the last save or was sold since then: nobody can say
				T("  DIES"); Crash(true);
				std::set<std::string> both;
				for (const auto& n : saved) if (alive.count(n) != 0) both.insert(n);
				alive = both;
				continue;
			}
			Exit(); T("  leaves");
		}
		Witness(true);
		for (const char* who : {"Ama", "Barb", "Ama"}) if (bad == 0) { T(std::string("last, ") + who); Start(who); Frames(20); Answers(); Look("at the end"); Exit(); }
	}
};
// ---- the page of the charms: another plugin can hold it at every start, and the vault must see the same charms ----
auto CopyOfHim() -> std::string {   // all of his copy, as it is on the disk
	std::string all;
	for (int i = 0; Disk[Who].data.count("copy." + std::to_string(i)) != 0; ++i) all += Disk[Who].data.at("copy." + std::to_string(i));
	return all;
}
void Page() {
	const std::vector<std::pair<const char*, std::string>> holders = {{"UI Bundle", HolderUi}, {"QoL Bundle", HolderQol}, {"Dimentio's plugin", HolderHis}};
	// real bytes of one and the same charm, from the logs: held by the QoL Bundle and by Dimentio's plugin
	const std::string plain = Raw("10008800060a28b8b09f0000000030a60000b010b0309b43f9f1388885526d1ca4a74212ca1840e6ff1f"), rest = plain.substr(6);
	const std::string qol = Raw("1000880006155844e456e808f491446871ba1c6e6e6264c399a83baec7a57e6872aeb6ce650a") + rest, his = Raw("10008800069bc2873e8528e8ea28b8fcd386d4469d8c0562cf422f9aca294689e652f8a9720b") + rest;
	Check(Owned(plain, HolderQol) == qol && Owned(plain, HolderHis) == his, "the pretend loader writes an owner as the real one does");
	const bool same = SkItemBytes::WithoutOwner(qol) == plain && SkItemBytes::WithoutOwner(his) == plain && SkItemBytes::WithoutOwner(Owned(plain, HolderUi)) == plain && SkItemBytes::Comparable(qol) == SkItemBytes::Comparable(his);
	Check(same, "a charm of the real game: the same item, whoever holds its page");
	Check(SkItemBytes::WithoutOwner(plain) == plain, "... and nothing is taken out of one without the 32 bytes");
	const auto world = [] {
		World();
		auto& his = Disk["Ama"].items;
		for (const auto& f : {Make("cs2", 501, Box::CustomPage, -1, 0, 0), Make("cm1", 502, Box::CustomPage, -1, 5, 0), Make("cm1", 0, Box::CustomPage, -1, 6, 0), Make("cm1", 0, Box::CustomPage, -1, 9, 7)}) his.push_back(f);
		his[his.size() - 2].name = "small one"; his.back().name = "small two";
	};
	const std::vector<std::string> charms = {"the cs2 501", "the cm1 502", "small one", "small two"};
	const auto quiet = [] { return Vault::Waits(Who).empty() && Vault::List().empty(); };
	const auto inCopy = [&] { const auto copy = CopyOfHim(); return std::count_if(charms.begin(), charms.end(), [&](const std::string& c) { return copy.find(c) != std::string::npos; }); };
	const auto blind = [] { return std::any_of(Lines.begin(), Lines.end(), [](const std::string& l) { return l.find("not readable: class") != std::string::npos; }); };
	const auto say = [](const std::string& text, bool ok) { Check(ok, text.c_str()); };
	for (const auto& [who, bytes] : holders) {
		int bad = 0;
		Holder = bytes; Lines.clear(); world(); Start("Ama"); Exit();
		say(std::string(who) + " holds the page: all charms are read, all are in the copy", !blind() && inCopy() == 4 && quiet());
		for (const auto& [next, others] : holders) {
			for (const auto& lost : charms) {
				Holder = bytes; world(); Start("Ama"); Exit(); Holder = others; Start("Ama");
				bool ok = quiet(); Exit(); Start("Ama"); ok = ok && quiet(); Exit();
				Away(Disk["Ama"].items, lost); Start("Ama");
				ok = ok && InVault(lost) == 1 && Vault::List().size() == 1 && Vault::Waits("Ama").empty(); Exit(); Holder = bytes; Start("Ama");
				ok = ok && InVault(lost) == 1 && Vault::List().size() == 1 && Vault::Waits("Ama").empty();
				Take(lost); ok = ok && Has(Live.items, lost) == 1 && InVault(lost) == 0; Exit(); Holder = others; Start("Ama");
				ok = ok && Has(Live.items, lost) == 1 && quiet();
				if (!ok) { ++bad; say(std::string(who) + ", then " + next + ": " + lost + " is deleted by the game", false); }
			}
		}
		say(std::string(who) + " first, then each of the others: nothing comes in, a charm the game deleted comes in once and out once", bad == 0);
	}
	// today's players have copies without the charms (they could not be read), and copies of the UI Bundle
	for (const auto& [who, bytes] : holders) {
		Holder = bytes; Lines.clear(); world(); Lies = 1; Start("Ama");
		say(std::string(who) + ": bytes that say another place are still refused", blind() && quiet()); Exit();
		say("... they are in no copy", inCopy() == 0); Start("Ama"); bool ok = quiet(); Exit();
		Lies = 0; Start("Ama"); ok = ok && quiet(); Exit(); ok = ok && inCopy() == 4;
		say("... they can be read again: nothing doubled, no question, all in the next copy", ok);
		Lies = 1; Start("Ama"); say("... and not again: none of them is taken for gone", quiet());
		Save(); Crash(); Start("Ama"); say("... also after a crash", Vault::List().empty() && Vault::Waits("Ama").empty()); Exit(); Lies = 0; Start("Ama"); say("... and back", quiet());
	}
	// a random player: moves charms on the page and into the bag, another holder at every start, crashes, the game deletes one
	std::mt19937 dice(5);
	int          wrong = 0, lost = 0;
	for (int round = 0; round < 1500; ++round) {
		world(); std::set<std::string> gone;
		Holder = holders[dice() % holders.size()].second; Lines.clear();
		for (int game = 0; game < 6; ++game) {
			Start("Ama");
			for (int i = 0; i < 3; ++i) { const auto& one = charms[dice() % 4]; if (Has(Live.items, one) == 1) { const bool page = dice() % 3 != 0; Move(Live.items, Live.items, one, page ? Box::CustomPage : Box::Inventory, -1, static_cast<int>(&one - charms.data()) + 5, page ? static_cast<int>(dice() % 12) : 2); } }
			if (dice() % 4 == 0) { if (dice() % 2 == 0) Save(); Crash(dice() % 2 == 0); } else {
				Exit();
				if (const auto& one = charms[dice() % 4]; dice() % 3 == 0 && Has(Disk["Ama"].items, one) == 1) { Away(Disk["Ama"].items, one); gone.insert(one); ++lost; }
			}
			Holder = holders[dice() % holders.size()].second;
		}
		Start("Ama");
		for (const auto& one : charms) if (Has(Live.items, one) + InVault(one) + (Waiting(one) != 0 ? 1 : 0) != 1 || (gone.count(one) == 0 && Has(Live.items, one) != 1)) ++wrong;
		Exit();
	}
	say("1500 random players, " + std::to_string(lost) + " charms deleted by the game: each charm is there once, with him, in the vault or in a question (" + std::to_string(wrong) + " wrong)", wrong == 0 && lost > 1000);
	Holder = HolderUi;
}

void Wanders(unsigned first, unsigned seeds) {
	for (const bool wrong : {false, true}) for (const bool crash : {false, true}) {
		int bad = 0, shown = 0, equips = 0, backs = 0, golems = 0, takes = 0, refused = 0, moves = 0;
		for (unsigned i = first; i < first + seeds; ++i) {
			Lines.clear();
			Wander w {std::mt19937(i), crash, wrong};
			w.Run(8);
			bad += w.bad != 0; equips += w.equips; backs += w.backs; golems += w.golems; takes += w.takes; refused += w.refused; moves += w.moves;
			if (w.bad == 0 || shown++ >= 1) continue;
			std::printf("---- wandering runes %u, crashes %d, wrong code %d\n", i, crash ? 1 : 0, wrong ? 1 : 0);
			for (const auto& line : w.trace) std::printf("%s\n", line.c_str());
		}
		std::printf("     %u wandering runes, %s, %s: %d with something lost or doubled; %d into the vault by Equip, %d back, %d golems gone, %d taken out, %d not, %d times a rune in or out\n", seeds, crash ? "crashes" : "no crashes", wrong ? "the code is wrong now and then" : "the code is right", bad, equips, backs, golems, takes, refused, moves);
		Check(bad == 0, (std::string("random: every item and every rune once, ") + (crash ? "crashes, " : "") + (wrong ? "the code is wrong now and then" : "the code is right")).c_str());
	}
	No = {}; Witness(true);
}

struct Fuzz {
	std::mt19937 r; bool crash; bool equip = false;
	std::map<std::string, std::string> why, whyDisk;   // name -> sold / lost
	std::vector<std::string> names, trace;
	std::set<std::string> put, kept;                        // Equip put these into the vault once; these were in a save once (found and killed before = never there)
	void Keep() { for (const auto& n : names) if (World(n) > 0) kept.insert(n); }
	bool old = false;                                       // took out what is not Equip's: the loader's shared data can be five seconds late, a hole of its own that is not looked at here
	bool here = false, kill = false; int puts = 0, backs = 0, kills = 0, vanished = 0;
	int seq = 0; int doubles = 0, silent = 0, wrongq = 0, silentRunes = 0;
	std::set<std::string> seen, copied;
	int R(int n) { return static_cast<int>(r() % static_cast<unsigned>(n)); }
	void T(std::string t) { trace.push_back(std::move(t)); }
	// runes go through the stash's own page and get new bytes there: nobody can say which one is which, so they are counted
	std::set<std::string> runes;
	auto IsRune(const std::string& n) const -> bool { return runes.count(n) != 0; }
	auto LostRunes() -> int { return static_cast<int>(std::count_if(runes.begin(), runes.end(), [&](const std::string& n) { const auto at = why.find(n); return at != why.end() && at->second == "lost"; })); }
	auto VaultRunes() -> int { int c = 0; for (const auto& e : Vault::List()) c += e.item.facts.code == Code("r07") ? 1 : 0; return c; }
	static auto Any(std::mt19937& r, Fakes& list, bool rune = false) -> std::string {   // one that lies on a normal page, "" = none
		std::vector<std::string> out;
		for (auto& f : list) if ((&list == &Live.items || f.tab >= 0) && (!rune || (f.code == Code("r07") && !f.merc))) out.push_back(f.name);
		return out.empty() ? "" : out[r() % out.size()];
	}
	auto World(const std::string& n) -> int { int c = 0; for (auto& [w, m] : Disk) c += Has(m.items, n); for (auto& [h, l] : StashDisk) c += Has(l, n); return c; }
	int spot = 0;
	void Auto(const char* when) {   // the game saves by itself; the shared data is not always on the disk then
		Save(); Keep(); whyDisk = why;
		T(std::string("  saves by itself ") + when);
	}
	void EquipOne() {   // the Armory: worn gear into the vault, often taken back, the game saves and dies wherever it likes
		std::vector<std::string> can;
		for (const auto& f : Live.items) if (!f.merc && !f.corpse && f.code != Code("r07")) can.push_back(f.name);
		int slot = 1 + R(10);
		const auto taken = [&] { return std::any_of(Live.items.begin(), Live.items.end(), [&](const Fake& f) { return !f.merc && !f.corpse && f.box == Box::Equipment && f.x == slot; }); };
		if (can.empty() || taken()) return;
		const auto n = can[static_cast<std::size_t>(R(static_cast<int>(can.size())))];
		(void)Body(n, slot);
		if (R(6) == 0) Auto("before Equip");
		const auto faults = [&] { No = {}; if (R(6) == 0) switch (R(5)) { case 0: No.cursor = true; break; case 1: No.destroy = true; break; case 2: No.answer = true; break; case 3: No.on = true; break; default: No.make = true; } };
		for (int again = R(4) == 0 ? 2 : 1; again > 0; --again) {
			const auto id = std::find_if(Live.items.begin(), Live.items.end(), [&](const Fake& f) { return f.name == n; })->id;
			Frames(30);                                         // its name is read by then
			faults();
			const auto got = PutUp(n);
			No = {};
			T("  EQUIP " + n + ": " + (got == SkArmoryVault::Put::In ? "in" : got == SkArmoryVault::Put::No ? "no, " + Said : "not known"));
			if (got == SkArmoryVault::Put::No) return;
			put.insert(n); ++puts;
			if (R(3) == 0) Auto("with it in the vault");
			if (crash && R(8) == 0) { kill = true; return; }
			if (R(3) == 0 && got == SkArmoryVault::Put::In) return;
			char why2[200] {};
			bool good = false;
			for (int i = 0; i < 3 && !good; ++i) { if (i < 2) faults(); good = GoesBack(id, why2, sizeof(why2)); No = {}; }
			backs += good ? 1 : 0;
			T("  ... taken back: " + std::string(good ? "worn again" : "no, ") + why2);
			if (crash && R(4) == 0) { kill = true; return; }
			if (R(3) == 0) Auto("after that");
			if (!good) return;
		}
	}
	void Act() {
		if (equip && here && R(3) == 0) return EquipOne();
		if (R(4) == 0) MercGear = static_cast<Gear>(R(4));
		if (R(5) == 0 && !Live.items.empty()) {   // the mercenary gets one or gives one back; a dead one, whose gear can not be read, gets nothing
			auto& f = Live.items[static_cast<std::size_t>(R((int)Live.items.size()))];
			const int slot = 1 + R(10);
			++spot;
			if (f.merc) { Lay(f, Box::PersonalStash, -1, spot % 10, spot / 10 % 10); T("  " + f.name + " <- mercenary"); }
			else if (MercGear == Gear::Fine && std::none_of(Live.items.begin(), Live.items.end(), [&](const Fake& one) { return one.merc && one.x == slot; })) { Wear(f, slot); T("  " + f.name + " -> mercenary"); }
			return;
		}
		if (R(5) == 0) { ++seq; const bool seed = R(2); auto f = ::Make(seed ? "rin" : "r07", seed ? 1000 + seq : 0, Box::Inventory, -1, spot % 10, 3); f.name = "I" + std::to_string(seq); names.push_back(f.name); if (!seed) runes.insert(f.name); Live.items.push_back(f); T("  new " + f.name + (seed ? " seeded" : " seedless")); ++spot; return; }
		if (equip && R(6) == 0) { ++seq; ++spot; auto f = ::Make("crs", 0, Box::Inventory, -1, spot % 10, 3); f.name = "R" + std::to_string(seq); names.push_back(f.name); Live.items.push_back(f); T("  new " + f.name + " runeword, no seed"); return; }   // all on the same base
		if (R(4) == 0) {   // the stash's own page
			auto& pile = PileOf(Code("r07")).pile;
			if (R(2) && !pile.empty()) { ++spot; T("  " + Withdraw("r07", spot % 10, 3) + " <- page of runes"); }
			else if (const auto n = Any(r, Live.items, true); !n.empty()) { Deposit(n); T("  " + n + " -> page of runes"); }
			return;
		}
		const int k = R(4); ++spot;
		if (k == 0 && !Live.items.empty()) { auto n = Live.items[R((int)Live.items.size())].name; Away(Live.items, n); why[n] = "sold"; T("  sell " + n); }
		if (const auto n = Any(r, Stash); k == 1 && !n.empty()) { Away(Stash, n); why[n] = "sold"; T("  drop from stash " + n); }
		if (k == 2 && !Live.items.empty()) { auto n = Live.items[R((int)Live.items.size())].name; Move(Live.items, Stash, n, Box::SharedStash, R(4), spot % 10, spot / 10 % 10); T("  " + n + " -> stash"); }
		if (const auto n = Any(r, Stash); k == 3 && !n.empty() && std::count_if(Live.items.begin(), Live.items.end(), [](auto& f) { return f.box == Box::Inventory; }) < 30) { Move(Stash, Live.items, n, Box::PersonalStash, -1, spot % 10, spot / 10 % 10); T("  " + n + " -> own"); }
	}
	auto In(const std::string& n) -> bool { return World(n) + Has(Live.items, n) + Has(Stash, n) > 0; }
	void Talk() {
		for (const auto& e : Vault::Waits(Who)) {
			if (e.item.name == "Gold" || R(2) == 0) continue;
			const auto n = e.item.name;
			if (e.item.facts.code == Code("r07")) {   // he knows how many he lost
				const bool lost = LostRunes() > VaultRunes();
				T("  answer rune " + n + (lost ? " lost" : " sold")); Vault::Answered({e.id}, lost); Work();
				continue;
			}
			if (In(n)) continue;   // he knows another one has it
			if (InVault(n)) { T("  [asked about " + n + " although it is in the vault]"); }
			const bool lost = why.count(n) != 0 ? why[n] == "lost" : put.count(n) != 0;   // not sold and nowhere: Equip had it
			T("  answer " + n + (lost ? " lost" : " sold")); Vault::Answered({e.id}, lost); Work();
		}
		if (R(4) == 0) {   // "Take all out", and the game can end before it is through
			std::vector<VaultAll::One> ids;
			std::vector<std::string>   which;
			for (const auto& e : Vault::List()) if (e.item.name != "Gold" && e.item.facts.code != Code("r07")) { ids.push_back({e.id, 1, 1}); which.push_back(e.item.name); old = old || e.id < 1'000'000; }
			T("  take all, " + std::to_string(ids.size()));
			Vault::TakeAll(ids);
			for (int i = R(8); i >= 0; --i) { Vault::TakeNext(); Work(); }
			if (R(2) == 0) Vault::TakeNoMore();
			for (const auto& n : which) if (InVault(n) == 0) why.erase(n);
			for (auto& f : Live.items) if (f.box == Box::Inventory) { ++spot; Lay(f, Box::PersonalStash, -1, spot % 10, spot / 10 % 10); }
		}
		if (R(3) == 0) for (const auto& e : Vault::List()) if (e.item.name != "Gold") { T("  take " + e.item.name);
			const bool rune = e.item.facts.code == Code("r07");
			if (!rune) why.erase(e.item.name);
			const auto had = Live.items.size();
			old = old || e.id < 1'000'000;
			Vault::TakeOut(e.id); Work();
			if (rune && Live.items.size() > had) for (const auto& n : runes) if (why.count(n) != 0 && why[n] == "lost") { why.erase(n); Live.items.back().name = n; T("    that is " + n + " now"); break; }
			 for (auto& f : Live.items) if (f.box == Box::Inventory) { ++spot; Lay(f, Box::PersonalStash, -1, spot % 10, spot / 10 % 10); } break; }
	}
	void Look(int round) {
		if (const int vault = VaultRunes(), lost = LostRunes(); vault > lost && seen.insert("runes").second) { ++doubles; T("*** DOUBLED runes: " + std::to_string(vault) + " in the vault, " + std::to_string(lost) + " lost, who " + Who); for (std::size_t z = Lines.size() > 14 ? Lines.size() - 14 : 0; z < Lines.size(); ++z) T("      | " + Lines[z].substr(0, 260)); }
		for (const auto& n : names) {
			if (IsRune(n)) continue;
			int c = Has(Live.items, n) + Has(Stash, n) + InVault(n); for (auto& [w, m] : Disk) if (w != Who) c += Has(m.items, n);
			const auto w = why.count(n) ? why[n] : "";
			const bool world = c - InVault(n) > 0;
			if ((c > 1 || (w == "sold" && InVault(n) > 0)) && seen.insert(n).second) { ++doubles; T("*** DOUBLED " + n + " count " + std::to_string(c) + " why " + w + " live " + std::to_string(Has(Live.items, n)) + " stash " + std::to_string(Has(Stash, n)) + " vault " + std::to_string(InVault(n)) + " who " + Who); for (std::size_t z = Lines.size() > 14 ? Lines.size() - 14 : 0; z < Lines.size(); ++z) T("      | " + Lines[z].substr(0, 260)); }
			if (WaitN(n) > 1 && seen.insert("q" + n).second) { ++wrongq; T("*** TWO QUESTIONS " + n + " who " + Who); for (const auto& l : Lines) if (l.find(n) != l.npos || l.find(" leaves") != l.npos || l.find("copy of") != l.npos) T("      | " + l.substr(0, 200)); }
			(void)world; (void)round;
		}
	}
	// Is it in a copy that is compared at a later start? After a crash the copies count as open, and nobody can know what the game deletes then.
	auto Covered(const std::string& n) -> bool {
		const auto in = [&](const std::string& bytes) { return bytes.find(n + "Ama") != bytes.npos || bytes.find(n + "Barb") != bytes.npos; };   // name and character stand side by side
		for (auto& [who, man] : Disk) {
			std::string all;
			for (int i = 0; man.data.count("copy." + std::to_string(i)) != 0; ++i) all += man.data["copy." + std::to_string(i)];
			if (man.data.count("copy") != 0 && man.data["copy"][0] == 1 && in(all)) return true;
		}
		return SharedDisk["s.sc3.ok"] == "1" && in(SharedDisk["s.sc3"]);
	}
	void Run(int rounds) {
		::World(); runes = {"the r07 0"}; why.clear(); copied.clear(); names = {"the rin 11", "the amu 12", "the r07 0", "the rin 21", "the uar 41", "the uar 0"};
		for (int i = 0; i < rounds; ++i) {
			const std::string who = R(2) ? "Ama" : "Barb";
			whyDisk = why; Keep();
			if (R(5) == 0) {   // the game deletes one, between two games
				auto& l = R(2) ? StashDisk[false] : Disk[who].items;
				if (const auto n = [&] { std::vector<std::string> out; for (auto& f : l) if (&l == &Disk[who].items || f.tab >= 0) out.push_back(f.name); return out.empty() ? std::string() : out[static_cast<std::size_t>(R((int)out.size()))]; }(); !n.empty()) { Away(l, n); why[n] = "lost"; whyDisk = why; if (Covered(n)) copied.insert(n); else copied.erase(n); T("GAME DELETES " + n + (Covered(n) ? "" : ", it is in no copy")); }
			}
			if (R(5) < 2) { T("without " + who); here = false; Without(who, [&] { for (int k = R(6); k > 0; --k) Act(); }); Later.clear(); continue; }
			MercGear = R(3) ? Gear::Fine : static_cast<Gear>(R(4));
			T("with " + who + ", gear " + std::to_string(static_cast<int>(MercGear))); old = false; Start(who); here = true; Look(i);
			if (crash && R(5) == 0) {
				const bool s = R(2); if (R(2)) Act(); kill = false; if (s) { Save(); whyDisk = why; } const bool fl = R(2);
				T(std::string("  crash at once, saved ") + (s ? "1" : "0") + " shared " + (fl ? "1" : "0")); Crash(fl); why = whyDisk; continue;
			}
			for (int k = R(6); k > 0 && !kill; --k) { Act(); if (kill) break; if (R(3) == 0) Talk(); Frames(R(200)); }
			if (kill) { kill = false; ++kills; const bool fl = R(2) || old; T(std::string("  KILLED, shared ") + (fl ? "1" : "0")); if (!fl) Late(); Crash(fl); why = whyDisk; continue; }
			if (crash && R(5) == 0) {
				SharedDisk = Shared; const bool s = R(2); if (s) { Save(); whyDisk = why; for (int k = R(3); k > 0; --k) Act(); kill = false; } T(std::string("  crash later, saved ") + (s ? "1" : "0")); Crash(true); why = whyDisk; continue;
			}
			Frames(80); Exit(); T("  leaves");
		}
		MercGear = Gear::Fine;
		Start("Ama"); Look(-1); Exit(); Start("Barb"); Look(-1);
		// lost ones nobody knows about
		std::set<std::string> known; for (const auto& who : {"Ama", "Barb"}) { Exit(); Start(who); for (const auto& e : Vault::Waits(Who)) known.insert(e.item.name); for (const auto& e : Vault::List()) known.insert(e.item.name); }
		std::set<std::uint32_t> asked; for (const auto& who : {"Ama", "Barb"}) { Exit(); Start(who); for (const auto& e : Vault::Waits(Who)) if (e.item.facts.code == Code("r07")) asked.insert(e.id); }
		if (const int lost = static_cast<int>(std::count_if(runes.begin(), runes.end(), [&](const std::string& n) { return why.count(n) != 0 && why[n] == "lost" && copied.count(n) != 0; })); lost > VaultRunes() + static_cast<int>(asked.size())) { ++silentRunes; T("*** RUNE LOST, NOT ASKED"); }
		for (const auto& [n, w] : why) if (!IsRune(n) && w == "lost" && copied.count(n) && !known.count(n) && Has(Live.items, n) + Has(Stash, n) == 0) { ++silent; T("*** SILENTLY LOST " + n); for (const auto& l : Lines) if (l.find(n) != l.npos || l.find("copy of") != l.npos) T("      | " + l.substr(0, 170)); }
		Exit();
		for (const auto& n : put) if (why.count(n) == 0 && kept.count(n) != 0 && Everywhere(n) + WaitN(n) == 0) { ++vanished; T("*** GONE " + n); for (const auto& l : Lines) if (l.find(n) != l.npos) T("      | " + l.substr(0, 260)); }
	}
};

// t.exe [seeds] [first]: how many random players, each once without and once with crashes
int main(int argc, char** argv) {
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	Folder = std::filesystem::current_path() / "saves";
	std::filesystem::create_directories(Folder);
	static D2RL::PluginApi api {};
	api.apiSize = sizeof(api);
	api.logInfo = [](const D2RL::PluginContext*, const char* text) noexcept { if (std::getenv("SAY") != nullptr) std::printf("%s\n", text); Lines.push_back(text); };
	api.logWarn = api.logError = api.logInfo;
	api.checkExpectedBytes = CheckBytes;
	api.registerConsoleCommand = [](const D2RL::PluginContext*, const D2RL::ConsoleCommandRegistration* command) noexcept { Typed = command->callback; return true; };
	api.queryService = [](const D2RL::PluginContext*, D2RL::ServiceId id, std::uint32_t, const void** out) noexcept { *out = Services(id); return *out != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable; };
	api.getStoragePath = [](const D2RL::PluginContext*, D2RL::Storage::Kind, wchar_t* to, std::uint32_t room, std::uint32_t* size) noexcept {
		const std::wstring path = Folder.wstring();
		*size = static_cast<std::uint32_t>(path.size() + 1);
		if (to == nullptr || room < *size) return D2RL::Storage::Result::BufferTooSmall;
		std::memcpy(to, path.c_str(), *size * sizeof(wchar_t));
		return D2RL::Storage::Result::Success;
	};
	Ctx.contextSize = sizeof(Ctx);
	Ctx.api         = &api;
	Program();
	NewGameObject();
	Ctx.exeBase = reinterpret_cast<std::uintptr_t>(Code0);
	(void)Services(D2RL::ThreadService::Id);
	VaultInit(&Ctx);
	Work();
	Check(Vault::Works(), "it starts");

	const auto quiet = [] { return Vault::Waits(Who).empty() && Vault::List().empty(); };
	if (std::getenv("PAGE") != nullptr) {    // only the page of the charms
		Page();
		std::printf("%d wrong\n", Wrong);
		return Wrong == 0 ? 0 : 1;
	}
	if (std::getenv("AGAIN") != nullptr) {
		Again();
		Careful();
		Wanders(argc > 2 ? static_cast<unsigned>(std::atoi(argv[2])) : 0, argc > 1 ? static_cast<unsigned>(std::atoi(argv[1])) : 300);
		std::printf("%d wrong\n", Wrong);
		return Wrong == 0 ? 0 : 1;
	}

	World(); Start("Ama");
	Check(quiet(), "nothing happened: nothing in the vault, no question");

	World(); Disk["Ama"].items.erase(Disk["Ama"].items.begin()); Start("Ama");
	Check(InVault("the rin 11") == 1 && Vault::Waits("Ama").empty(), "the game deleted one, the bundle was always there: in the vault by itself");
	Exit(); Start("Ama");
	Check(InVault("the rin 11") == 1, "... and once only at the next start");

	World(); Away(StashDisk[false], "the uar 0"); Start("Barb");
	Check(InVault("the uar 0") == 1 && Vault::Waits("Barb").empty(), "the same in the shared stash, seen by the other character");

	World();
	Without("Ama", [] {
		Away(Live.items, "the rin 11");                                                         // sold
		Away(Live.items, "the pk3 0");                                                          // into the Materials tab
		Move(Live.items, Live.items, "the amu 12", Box::Inventory, -1, 5, 2);                    // another place
		Move(Live.items, Stash, "the r07 0", Box::SharedStash, 2, 1, 1);                         // into the shared stash
		Away(Stash, "the uar 41");                                                              // dropped
		Live.gold -= 300;
	});
	Start("Ama");
	Check(Vault::List().empty() && Vault::Waits("Ama").size() == 4, "played without: nothing goes in, 4 questions (ring, key, armor, gold)");
	Check(Waiting("the amu 12") == 0 && Waiting("the r07 0") == 0, "what only moved is no question");
	Exit(); Start("Ama");
	Check(Vault::List().empty() && Vault::Waits("Ama").size() == 4, "the questions wait, none came twice");
	Exit(); Start("Barb");
	Check(Vault::Waits("Barb").size() == 1 && Waiting("the uar 41") != 0, "the other character is asked about the shared stash only");
	Answer("the uar 41", false); Exit(); Start("Ama");
	Check(Vault::Waits("Ama").size() == 3 && Vault::List().empty(), "his answer counts for all");
	{ const auto id = Waiting("the rin 11"); Vault::TakeOut(id); Work(); }
	Check(Has(Live.items, "the rin 11") == 0, "a waiting item can not be taken out");
	Answer("the rin 11", true);
	Check(InVault("the rin 11") == 1 && Waiting("the rin 11") == 0, "I lost it: in the vault");
	Crash(false); Start("Ama");
	Check(InVault("the rin 11") == 0 && Waiting("the rin 11") != 0, "crash before it was written: it is asked again");
	Answer("the rin 11", true); Crash(); Start("Ama");
	Check(InVault("the rin 11") == 1 && Waiting("the rin 11") == 0, "crash after it was written: in the vault, once");
	Take("the rin 11");
	Check(Has(Live.items, "the rin 11") == 1 && InVault("the rin 11") == 0, "taken out");
	Save(); Crash(); Start("Ama");
	Check(Has(Live.items, "the rin 11") == 1 && InVault("the rin 11") == 0, "crash after a save: once, with him");
	Answer("Gold", true);
	Check(InVault("Gold") == 1 && Vault::Waits("Ama").size() == 1, "gold: in the vault");
	Answer("the pk3 0", false); Exit(); Start("Ama");
	Check(Vault::Waits("Ama").empty() && InVault("the pk3 0") == 0, "sold: forgotten, also at the next start");

	// lost, taken out and saved, but the shared data was not written any more
	World(); Without("Ama", [] { Away(Live.items, "the rin 11"); }); Start("Ama"); Frames(300); Exit(); Start("Ama");
	Answer("the rin 11", true); Take("the rin 11"); Save(); Crash(false); Start("Ama");
	Check(Has(Live.items, "the rin 11") == 1 && quiet(), "answer, taken out and saved, then a crash before the vault was written: once");

	World(); Without("Ama", [] { Away(Live.items, "the rin 11"); }); Start("Ama"); Save(); Crash(false); Start("Ama");
	Check(Waiting("the rin 11") != 0, "crash in the first seconds, the character saved, the question not: asked again");
	World(); Disk["Ama"].items.erase(Disk["Ama"].items.begin()); Start("Ama"); Save(); Crash(false); Start("Ama");
	Check(Waiting("the rin 11") != 0 || InVault("the rin 11") == 1, "the same with an item the game deleted: not lost");

	World(); Without("Barb", [] { Move(Stash, Live.items, "the uar 41", Box::Inventory, -1, 4, 0); }); Start("Ama");
	Check(Waiting("the uar 41") != 0, "another character took it out of the shared stash: a question");
	Exit(); Start("Barb");
	Check(quiet(), "he comes: the question goes away by itself");
	Exit(); Start("Ama");
	Check(quiet(), "... for all");
	World(); Without("Barb", [] { Move(Stash, Live.items, "the uar 0", Box::Inventory, -1, 4, 0); }); Start("Ama"); Answer("the uar 0", true);
	Check(InVault("the uar 0") == 1, "wrong answer: he has it, but it is in the vault");
	Exit(); Start("Barb");
	Check(InVault("the uar 0") == 0 && Has(Live.items, "the uar 0") == 1, "he comes: the vault gives its copy up");

	World(); Without("Ama", [] { Move(Live.items, Stash, "the r07 0", Box::SharedStash, 3, 0, 0); });
	Without("Barb", [] { Move(Stash, Live.items, "the r07 0", Box::Inventory, -1, 7, 0); });
	Start("Ama"); Check(Waiting("the r07 0") != 0, "given to another one by the shared stash: a question"); Exit();
	Start("Barb"); Exit(); Start("Ama"); Check(quiet(), "he was seen with it: no question any more");

	{   // old save put back, with and without its data file
		World(); const Man old = Disk["Ama"]; Without("Ama", [] { Away(Live.items, "the rin 11"); }); Start("Ama"); Exit();
		Disk["Ama"] = old; WriteSave("Ama", old); Start("Ama");
		Check(quiet() && Has(Live.items, "the rin 11") == 1, "old save with its data file put back: it is there again, no question");
		World(); const Man first = Disk["Ama"]; Start("Ama"); Live.items.push_back(Make("jew", 77, Box::Inventory, -1, 9, 0)); Exit();
		const Store newer = Disk["Ama"].data; Disk["Ama"] = first; Disk["Ama"].data = newer; Disk["Ama"].flags = Data::CharacterDataSaveMismatch; WriteSave("Ama", first); Start("Ama");
		Check(quiet(), "old save without its data file: nothing is compared"); Exit(); Start("Ama"); Check(quiet(), "... and the new copy is fine");
	}

	World(); Without("Ama", [] { Move(Live.items, Stash, "the r07 0", Box::SharedStash, 3, 0, 0); Stash.back().bytes[34] ^= 1; }); Start("Ama");
	Check(quiet(), "another durability and another place: it is there, no question");

	World(); Without("Ama", [] { Away(Live.items, "the rin 11"); }); Start("Ama");
	Live.items.push_back(Make("rin", 11, Box::Inventory, -1, 2, 2)); Answer("the rin 11", true);
	Check(quiet(), "I lost it, but it is there again: not added");
	World(); Without("Ama", [] { Away(Live.items, "the pk3 0"); }); Start("Ama");
	Live.items.push_back(Make("pk3", 0, Box::Inventory, -1, 2, 2)); Answer("the pk3 0", true);
	Check(InVault("the pk3 0") == 0 && Waiting("the pk3 0") != 0, "I lost the key, but there is one more key now: not added, it waits on");
	Live.items.pop_back(); Answer("the pk3 0", true);
	Check(InVault("the pk3 0") == 1, "the other key laid down: added");

	World(); Without("Hard", [] { Away(Live.items, "the rin 31"); }); Start("Ama");
	Check(quiet(), "a hardcore character played without: nothing for softcore");
	World(); Without("Hard", [] { Away(Live.items, "the rin 31"); }); Away(StashDisk[false], "the uar 41"); Start("Ama");
	Check(InVault("the uar 41") == 1, "... and the softcore stash is still sure"); Exit(); Start("Hard");
	Check(Waiting("the rin 31") != 0 && InVault("the uar 41") == 0, "hardcore: his own question, not the softcore vault");

	// the look fails in one game: his things were not compared, he plays and saves
	World(); Unreadable = true; Start("Ama"); Away(Live.items, "the rin 11"); Exit(); Unreadable = false; Start("Ama");
	Check(InVault("the rin 11") == 0 && Waiting("the rin 11") != 0, "a game whose look failed: a question");
	World(); Start("Ama", 2); Exit(); Start("Ama"); Check(quiet(), "left in the first moment: nothing");

	// crash with the bundle, after a save in the middle
	World(); Start("Ama"); Away(Live.items, "the rin 11"); Frames(200); Save(); Crash(); Start("Ama");
	Check(quiet(), "sold, saved, crash: nothing is compared"); Exit(); Start("Ama"); Check(quiet(), "... and later neither");

	// the clock of the computer was wrong when the copies were made
	World(); TestNow += 3600 * Sec; Start("Ama"); Exit(); TestNow -= 7200 * Sec; Without("Ama", [] { Away(Live.items, "the rin 11"); }); Start("Ama");
	Check(InVault("the rin 11") == 0 && Waiting("the rin 11") != 0, "the clock was set back, his own copy: a question");
	World(); TestNow += 7200 * Sec; Start("Ama"); Exit(); TestNow -= 3600 * Sec; Without("Barb", [] { Away(Stash, "the uar 41"); }); Start("Ama");
	Check(InVault("the uar 41") == 0 && Waiting("the uar 41") != 0, "the clock was set back, the shared stash: a question");

	// from a version that wrote no time for the shared stash
	World(); SharedDisk.erase("w.sc3"); Away(StashDisk[false], "the uar 41"); Start("Ama");
	Check(InVault("the uar 41") == 0 && Waiting("the uar 41") != 0, "old copy of the shared stash without a time: a question"); Exit(); Away(StashDisk[false], "the uar 0"); Start("Ama");
	Check(InVault("the uar 0") == 1 && Waiting("the uar 41") != 0, "the next copy has one: sure again");

	// a page of the shared stash is hidden when the old copy is looked at, and comes back later
	World(); Without("Ama", [] { Away(Stash, "the uar 0"); }); Pages = 1; Start("Ama"); Check(quiet(), "sold from a page that is hidden now: nothing yet"); Exit(); Pages = 5; Start("Ama");
	Check(InVault("the uar 0") == 0 && Waiting("the uar 0") != 0, "the page is there again: a question, not into the vault");

	World(); Without("Ama", [] { Away(Live.items, "the rin 11"); }); Start("Ama"); Exit(); Without("Ama", [] { Away(Live.items, "the pk3 0"); }); Start("Ama");
	Check(Vault::Waits("Ama").size() == 2 && Vault::List().empty(), "twice without it, no answer in between: both questions");

	World(); Disk.erase("Ama"); std::filesystem::remove(Folder / "Ama.d2s"); Away(StashDisk[false], "the uar 41"); Start("Barb");
	Check(Waiting("the uar 41") != 0, "the one who left last is deleted: a question");

	// "for all" and a new character with an old name
	World(); Without("Ama", [] { Away(Live.items, "the rin 11"); Away(Live.items, "the pk3 0"); Away(Stash, "the uar 41"); }); Start("Ama");
	{ std::vector<std::uint32_t> ids; for (const auto& e : Vault::Waits("Ama")) ids.push_back(e.id); Vault::Answered(ids, true); Vault::Answered(ids, true); Work(); }
	Check(Vault::List().size() == 3 && Vault::Waits("Ama").empty(), "one answer for all, clicked twice: each once");
	World(); Without("Ama", [] { Away(Live.items, "the rin 11"); }); Start("Ama"); Exit(); { Man fresh; Disk["Ama"] = fresh; New = true; } Start("Ama");
	Check(quiet(), "a new character with the old name is not asked");

	// an item that was only put into the shared stash without the bundle, and another character came before its owner
	for (const std::string n : {"the rin 11", "the r07 0", "the amu 12"}) {
		std::printf("     %s\n", n.c_str());
		World(); Without("Ama", [&] { Move(Live.items, Stash, n, Box::SharedStash, 3, 0, 0); }); Start("Barb"); Exit(); Start("Ama");
		Check(Has(Stash, n) == 1 && InVault(n) == 0 && WaitN(n) == 0, "only moved, the other one with the bundle, then he: once, no question");
		World(); Without("Ama", [&] { Move(Live.items, Stash, n, Box::SharedStash, 3, 0, 0); }); Start("Barb"); Exit(); Pages = 1; Start("Ama");
		Check(InVault(n) == 0 && WaitN(n) == 0, "... and its page is hidden then"); Exit(); Pages = 5; Start("Ama");
		Check(Has(Stash, n) == 1 && InVault(n) == 0 && WaitN(n) == 0, "... and there again");
		World(); Without("Ama", [&] { Move(Live.items, Stash, n, Box::SharedStash, 3, 0, 0); }); Start("Barb"); Exit(); Without("Barb", [&] { Away(Stash, n); }); Start("Ama");
		Check(WaitN(n) == 1, "moved, then sold by the other one without the bundle: one question, not two"); LostAll(); Check(InVault(n) == 1, "... all lost: once in the vault");
		World(); Without("Ama", [&] { Move(Live.items, Stash, n, Box::SharedStash, 3, 0, 0); }); Start("Barb"); Exit(); Away(StashDisk[false], n); Start("Barb");
		Check(InVault(n) == 1 && WaitN(n) == 0, "moved, then really lost: in the vault"); Exit(); Start("Ama"); Check(InVault(n) == 1 && WaitN(n) == 0, "... once, also when its old owner comes");
	}
	{   // two that can not be told apart, one in the bag and one in the shared stash
		const auto twins = [] { World(); auto one = Disk["Ama"].items[3]; Lay(one, Box::SharedStash, 2, 0, 0); StashDisk[false].push_back(one); Start("Ama"); Exit(); Start("Ama"); Exit(); };
		twins(); Start("Ama"); Check(quiet(), "two equal runes, both there: nothing");
		twins(); Start("Barb"); Exit(); Away(Disk["Ama"].items, "the r07 0"); Start("Ama"); Check(InVault("the r07 0") == 1, "one of two equal runes deleted by the game: in the vault");
		twins(); Without("Ama", [] { Away(Live.items, "the r07 0"); }); Start("Barb"); Exit(); Start("Ama"); Check(WaitN("the r07 0") == 1 && InVault("the r07 0") == 0, "one of two gone without the bundle: one question");
		twins(); Without("Ama", [] { Away(Live.items, "the r07 0"); Away(Stash, "the r07 0"); }); Start("Ama"); Check(WaitN("the r07 0") == 2, "both gone: two questions"); LostAll(); Check(InVault("the r07 0") == 2, "... both lost: both in the vault");
	}
	World(); Start("Barb"); Move(Stash, Live.items, "the uar 41", Box::Inventory, -1, 5, 0); Exit(); Start("Barb"); Move(Live.items, Stash, "the uar 41", Box::SharedStash, 0, 0, 0); Frames(300); Save(); Crash();
	Start("Ama"); Exit(); Away(StashDisk[false], "the uar 41"); Start("Ama");
	Check(InVault("the uar 41") == 1, "really lost from the shared stash, an old list says another one had it once: in the vault");
	World(); Without("Barb", [] { Away(Stash, "the uar 41"); }); Disk.erase("Barb"); std::filesystem::remove(Folder / "Barb.d2s"); Start("Ama");
	Check(InVault("the uar 41") == 0 && WaitN("the uar 41") == 1, "sold without the bundle by one who is deleted now: a question");
	World(); Disk["Ama"].items.erase(Disk["Ama"].items.begin()); Start("Ama"); Frames(300); Take("the rin 11"); Exit(); SharedDisk = Shared; Start("Ama", 20); Save(); Crash(false); Start("Ama");
	Check(Has(Live.items, "the rin 11") == 1 && InVault("the rin 11") == 0, "taken out, next game crashes in its first seconds after a save: once");
	World(); Without("Ama", [] { Away(Live.items, "the rin 11"); }); Start("Ama"); Exit();
	{ Man m = Disk["Ama"]; Disk.erase("Ama"); std::filesystem::remove(Folder / "Ama.d2s"); m.flags = Data::CharacterDataSaveMismatch; Disk["Amb"] = m; WriteSave("Amb", m); }
	Start("Amb"); Check(WaitN("the rin 11") == 1, "the character got another name: his question goes with him");
	// runes and keys through the stash's own page: new bytes, so they are counted
	const auto moved = [] { Deposit("the r07 0"); (void)Withdraw("r07", 2, 2); Move(Live.items, Stash, "the r07 0", Box::SharedStash, 3, 0, 0); };
	World(); Without("Ama", moved); Start("Ama"); Check(quiet(), "a rune through the stash's page, then onto a shared page: no question"); Exit(); Start("Barb"); Check(quiet(), "... nor for the other one"); Exit(); Start("Ama"); Check(quiet(), "... nor later");
	World(); Without("Ama", moved); Start("Barb"); Check(quiet(), "the same, the other one comes first: no question"); Exit(); Start("Ama"); Check(quiet(), "... nor for its owner"); Exit(); Away(StashDisk[false], "the r07 0"); Start("Ama");
	Check(InVault("the r07 0") == 1 && WaitN("the r07 0") == 0, "... then the game deletes it: in the vault by itself");
	World(); Without("Ama", [] { Deposit("the r07 0"); Deposit("the pk3 0"); }); Start("Ama"); Check(quiet(), "rune and key left on the stash's page: no question"); Exit(); Start("Barb"); Check(quiet(), "... nor for the other one"); Exit();
	Without("Barb", [] { (void)Withdraw("r07", 3, 3); }); Start("Ama"); Check(quiet(), "taken from there by the other one: nothing is known of that one"); Exit();
	World(); Without("Ama", [] { Deposit("the r07 0"); (void)Withdraw("r07", 2, 2); Away(Live.items, "the r07 0"); }); Start("Ama"); Check(WaitN("the r07 0") == 1 && Vault::Waits("Ama").size() == 1, "through the stash's page and then sold: one question");
	Live.items.push_back(Make("r07", 0, Box::Inventory, -1, 5, 0)); Answer("the r07 0", true); Check(InVault("the r07 0") == 0 && WaitN("the r07 0") == 1, "... I lost it, but there is one more now: not added");
	Deposit("the r07 0"); Answer("the r07 0", true); Check(InVault("the r07 0") == 0, "... also when that one lies on the stash's page"); PileOf(Code("r07")).pile.clear(); Answer("the r07 0", true); Check(InVault("the r07 0") == 1, "... it is gone again: added");
	World(); Without("Ama", moved); Without("Barb", [] { Away(Stash, "the r07 0"); }); Start("Barb"); Exit(); Start("Ama"); Check(WaitN("the r07 0") == 1, "moved, sold by the other one, he comes first: one question for its owner");
	World(); Without("Ama", moved); PilesReadable = false; Start("Ama"); Check(WaitN("the r07 0") == 1 && Vault::List().empty(), "the stash's pages can not be read: a question, as nothing can be counted"); PilesReadable = true;
	World(); Disk["Ama"].data.erase("copy.kinds"); SharedDisk.erase("k.sc3"); Without("Ama", moved); Start("Ama"); Check(WaitN("the r07 0") == 1, "a copy of an older version has no counts: a question"); Exit(); Start("Ama"); Check(WaitN("the r07 0") == 1 && Vault::List().empty(), "... once");
	{   // three runes of a kind, one goes through the page, one is sold, one stays
		World(); for (const char* n : {"rune A", "rune B"}) { Fake one = Make("r07", 0, Box::Inventory, -1, n[5] - 'A' + 3, 0); one.name = n; Disk["Ama"].items.push_back(one); } Start("Ama"); Exit();
		Without("Ama", [] { Deposit("rune A"); (void)Withdraw("r07", 6, 1); Away(Live.items, "rune B"); }); Start("Ama");
		Check(Vault::Waits("Ama").size() == 1 && Vault::List().empty(), "one of three through the page, one sold: one question, not two"); LostAll(); Check(Vault::List().size() == 1, "... lost: one in the vault"); Exit(); Start("Ama"); Check(Vault::List().size() == 1 && Vault::Waits("Ama").empty(), "... and later");
	}
	World(); Without("Ama", [] { Away(Live.items, "the pk3 0"); Move(Stash, Live.items, "the uar 0", Box::Inventory, -1, 6, 0); }); Pages = 1; Start("Ama"); Check(WaitN("the pk3 0") == 1, "fewer keys, pages hidden: a question"); Pages = 5;

	World(); { Fake one = Make("hp5", 0, Box::Inventory, -1, 8, 0); Disk["Ama"].items.push_back(one); } Start("Ama"); Exit(); Without("Ama", [] { Away(Live.items, "the hp5 0"); }); Start("Ama");
	Check(quiet(), "a potion was drunk without the bundle: no question");
	World(); { Fake one = Make("hp5", 0, Box::Inventory, -1, 8, 0); Disk["Ama"].items.push_back(one); } Start("Ama"); Exit(); Away(Disk["Ama"].items, "the hp5 0"); Start("Ama");
	Check(InVault("the hp5 0") == 1, "a potion the game deleted: in the vault as before");

	// the mercenary's gear, and what can not be read of it when the character leaves
	const auto geared = [] {
		MercGear = Gear::Fine; MercHere = true;
		World();
		Fake pike = Make("pax", 61, Box::Inventory, -1, 0, 0), helm = Make("urn", 0, Box::Inventory, -1, 0, 0);   // one with a seed, one without
		Wear(pike, 4); Wear(helm, 1);
		Disk["Ama"].items.push_back(pike); Disk["Ama"].items.push_back(helm);
		Start("Ama"); Frames(60);
	};
	const auto gone = [] { Away(Disk["Ama"].items, "the pax 61"); Away(Disk["Ama"].items, "the urn 0"); };
	const auto both = [](int n) { return InVault("the pax 61") == n && InVault("the urn 0") == n && Vault::Waits(Who).empty(); };
	for (const auto& [gear, what] : {std::pair {Gear::Fine, "all of it readable"}, std::pair {Gear::NoMerc, "the mercenary not to be had"}, std::pair {Gear::NoItems, "his items not to be had"}, std::pair {Gear::NoBytes, "the game writes nothing"}}) {
		std::printf("     %s\n", what);
		geared(); MercGear = gear; Frames(200); Exit(); MercGear = Gear::Fine; Start("Ama");
		Check(both(0) && Vault::List().empty(), "his gear came back: nothing in the vault");
		geared(); MercGear = gear; Frames(200); Exit(); MercGear = Gear::Fine; gone(); Start("Ama");
		Check(both(1), "the game deleted his gear: both pieces in the vault"); Exit(); Start("Ama"); Check(both(1), "... once");
		geared(); Exit(); MercGear = gear; Start("Ama");
		Check(both(0) && Vault::List().empty(), "readable when he left, not at the start: it is there, nothing in the vault");
		Frames(100); Exit(); MercGear = Gear::Fine; Start("Ama"); Check(both(0) && Vault::List().empty(), "... and at the next start neither");
		geared(); MercGear = gear; Frames(100); Away(Live.items, "the pax 61"); Exit(); MercGear = Gear::Fine; Start("Ama");
		Check(both(0), "a piece he does not wear any more when he leaves: not in the copy, not in the vault");
		geared(); MercGear = gear; Move(Live.items, Stash, "the pax 61", Box::SharedStash, 2, 0, 0); Exit(); MercGear = Gear::Fine; Start("Barb"); Move(Stash, Live.items, "the pax 61", Box::Inventory, -1, 6, 0); Exit(); Start("Ama");
		Check(both(0), "a piece went to another character by the shared stash: once");
	}
	geared(); MercGear = Gear::NoItems; { for (auto& one : Live.items) if (one.name == "the pax 61") one.seed = 62; } Exit(); MercGear = Gear::Fine; gone(); Start("Ama");
	Check(InVault("the pax 61") == 0 && InVault("the urn 0") == 1, "the same number, but another item: what was read before does not stand in");
	geared(); MercGear = Gear::NoItems; { for (auto& one : Live.items) if (one.name == "the pax 61") Wear(one, 5); } Exit(); MercGear = Gear::Fine; gone(); Start("Ama");
	Check(InVault("the pax 61") == 0, "in another slot than it was read in: neither");
	MercGear = Gear::NoItems; World(); { Fake pike = Make("pax", 61, Box::Inventory, -1, 0, 0); Wear(pike, 4); Disk["Ama"].items.push_back(pike); } Start("Ama"); Frames(100); Exit(); MercGear = Gear::Fine; Away(Disk["Ama"].items, "the pax 61"); Start("Ama");
	Check(InVault("the pax 61") == 0 && Vault::List().empty(), "never read in the whole game: not in the copy (only the log says it)");
	for (const Gear gear : {Gear::NoItems, Gear::NoBytes}) {
		geared(); Exit(); Without("Ama", [] { for (auto& one : Live.items) if (one.name == "the pk3 0") Wear(one, 9); }); MercGear = gear; Start("Ama");
		Check(quiet(), "a key put on him without the bundle, not readable at the start: it is counted, no question");
		Exit(); MercGear = Gear::Fine; Start("Ama"); Check(quiet(), "... nor when it is readable again");
		geared(); Exit(); Without("Ama", [] { Away(Live.items, "the pk3 0"); }); Start("Ama"); { Fake key = Make("pk3", 0, Box::Inventory, -1, 0, 0); Wear(key, 9); Live.items.push_back(key); } MercGear = gear; Answer("the pk3 0", true);
		Check(InVault("the pk3 0") == 0 && Vault::LastAnswer().find("answer again in town") != std::string::npos, "I lost it, but there is one like it that can not be read: not added, and it says so");
	}
	geared(); Exit(); MercHere = false; gone(); Start("Ama");
	Check(both(0), "he did not come at all: his gear is not brought in"); MercHere = true;

	World(); Away(Disk["Ama"].items, "the amu 12"); Start("Ama"); Crash(); Start("Barb"); Take("the amu 12"); Move(Live.items, Stash, "the amu 12", Box::SharedStash, 2, 2, 2); Exit(); Start("Ama");
	Check(InVault("the amu 12") == 0 && Vault::Waits("Ama").empty() && Has(Stash, "the amu 12") == 1, "rescued, crash, the other one takes it out and lays it into the shared stash: once");
	World(); Away(Disk["Barb"].items, "the rin 21"); Start("Barb"); Take("the rin 21"); Save(); Crash(); Away(Disk["Barb"].items, "the rin 21"); Start("Barb");
	Check(InVault("the rin 21") == 0 && WaitN("the rin 21") == 1, "rescued, taken out, saved, crash, deleted by the game at once: a question");
	// the same copy at several starts, because the games between them crashed before a save
	World(); Away(Disk["Barb"].items, "the rin 21"); Start("Barb"); Take("the rin 21"); Save(); Crash(); Start("Barb"); Crash(); Away(Disk["Barb"].items, "the rin 21"); Start("Barb");
	Check(InVault("the rin 21") + WaitN("the rin 21") == 1, "rescued, taken out, crash, crash, deleted by the game again: not lost, once");
	World(); Away(Disk["Barb"].items, "the rin 21"); Start("Barb"); Crash(); Start("Barb"); Crash(); Start("Barb");
	Check(InVault("the rin 21") == 1 && WaitN("the rin 21") == 0, "rescued, crash, crash: once in the vault");

	{   // runes everywhere: four in the bag, two of them go into the stash's own page, one onto a shared page
		const auto runes = [] { int c = 0; for (const auto& e : Vault::List()) c += e.item.facts.code == Code("r07") ? 1 : 0; return c; };
		const auto asks  = [] { int c = 0; for (const auto& e : Vault::Waits(Who)) c += e.item.facts.code == Code("r07") ? 1 : 0; return c; };
		const auto is    = [&](int vault, int asked, const char* what) { Check(runes() == vault && asks() == asked, what); };
		const auto rune  = [](const char* n, int x, int y) { Fake f = Make("r07", 0, Box::Inventory, -1, x, y); f.name = n; return f; };
		const auto says  = [](const char* text) { return Vault::LastAnswer().find(text) != std::string::npos; };
		const auto rich  = [&] { World(); Start("Ama"); for (const char* n : {"x0", "x1", "x2", "x3"}) Live.items.push_back(rune(n, n[1] - '0', 2)); Deposit("x0"); Deposit("x1"); Move(Live.items, Stash, "x2", Box::SharedStash, 1, 3, 3); Frames(80); Exit(); };
		const auto away  = [](Fakes& list, const char* n) { Away(list, n); };
		rich(); away(Disk["Ama"].items, "x3"); Start("Ama"); is(1, 0, "runes: his own deleted by the game: in the vault"); Exit(); Start("Ama"); is(1, 0, "... once");
		rich(); away(StashDisk[false], "x2"); Start("Barb"); is(1, 0, "runes: one of the shared stash deleted by the game, seen by the other one: in the vault");
		rich(); away(Disk["Ama"].items, "x3"); away(Disk["Ama"].items, "the r07 0"); away(StashDisk[false], "x2"); Start("Ama"); is(3, 0, "runes: three deleted: three");
		rich(); Start("Barb"); Live.items.push_back(rune("y", 5, 2)); Deposit("y"); Exit(); away(Disk["Ama"].items, "x3"); Start("Ama"); is(1, 0, "runes: deleted, and the other one put one more into the stash: still in the vault");
		rich(); Without("Barb", [&] { away(Stash, "x2"); }); away(Disk["Ama"].items, "x3"); Start("Ama"); is(1, 1, "runes: his own deleted, one of the stash used without the bundle: one in the vault, one question");
		rich(); Without("Ama", [] { Deposit("x3"); }); Start("Ama"); is(0, 0, "runes: one more into the stash's page: no question");
		for (const bool first : {true, false}) {   // a character without a copy that can be used, with a rune of his own
			rich(); { Man c; c.items = {rune("c0", 0, 0)}; Disk["Cara"] = c; WriteSave("Cara", c); }
			Without("Barb", [&] { away(Stash, "x2"); });
			if (!first) Disk["Ama"].flags = Data::CharacterDataSaveMismatch;
			Start(first ? "Cara" : "Ama"); is(0, 1, first ? "runes: one of the stash used without the bundle, a new character with a rune comes first: a question" : "runes: the same, his save and data file do not fit together: a question");
			Exit(); Start("Barb"); is(0, 1, "... one for all"); LostAll(); is(1, 0, "... lost: in the vault, once"); Exit(); Start("Ama"); is(1, 0, "... also later");
		}
		rich(); { Man c; c.items = {rune("c0", 0, 0)}; Disk["Cara"] = c; WriteSave("Cara", c); } Without("Barb", [] {}); Start("Cara"); is(0, 0, "runes: nothing is gone, a new character with a rune: no question");
		rich(); Start("Ama"); Frames(300); Save(); Crash(); Without("Barb", [&] { away(Stash, "x2"); }); Start("Ama"); is(0, 0, "runes: open copies after a crash: nothing");
		rich(); Disk["Ama"].data.erase("copy.kinds"); SharedDisk.erase("k.sc3"); away(Disk["Ama"].items, "x3"); Start("Ama"); is(1, 0, "runes: an older copy without counts, deleted by the game: in the vault");
		rich(); Disk["Ama"].data.erase("copy.kinds"); SharedDisk.erase("k.sc3"); Without("Ama", [] { Deposit("x3"); }); Start("Ama"); is(0, 1, "runes: an older copy, one went into the stash's page: a question"); LostAll();
		is(0, 1, "... I lost it: not added, it can lie there"); Check(says("3 the r07") || says("3 x3"), "... and it says how many lie there"); PileOf(Code("r07")).pile.clear(); LostAll(); is(1, 0, "... none lies there any more: added");
		rich(); Without("Ama", [&] { away(Live.items, "x3"); }); Start("Ama"); is(0, 1, "runes: used without the bundle: a question"); Live.items.push_back(rune("z", 7, 2)); Deposit("z"); LostAll(); is(0, 1, "... one more in the stash's page: not added"); Check(says("one more"), "... and it says one");
		PilesReadable = false; LostAll(); is(0, 1, "... the page can not be read at the answer: not added"); Check(says("can not be read now"), "... and it says so"); PilesReadable = true;
		rich(); Without("Ama", [&] { away(Live.items, "x3"); }); Start("Ama"); for (int i = 0; i < 3; ++i) Live.items.push_back(rune("f", i, 5)); Exit(); Start("Ama"); LostAll(); is(0, 1, "runes: three found since: not added"); Check(says("3 more"), "... and it says three");
		away(Live.items, "f"); LostAll(); is(0, 1, "... one laid down: not yet"); Check(says("2 more"), "... two more to go"); away(Live.items, "f"); away(Live.items, "f"); LostAll(); is(1, 0, "... all laid down: in the vault");
		rich(); Without("Barb", [&] { away(Stash, "x2"); }); Start("Ama"); Exit(); Start("Barb"); Live.items.push_back(rune("b0", 0, 5)); LostAll(); is(1, 0, "runes: a question of the stash answered by another one, who has a rune: in the vault");
		rich(); away(Disk["Ama"].items, "x3"); Start("Ama"); Take("x3"); Deposit("the r07 0"); Save(); Crash(); Start("Ama"); is(0, 0, "runes: taken out, one into the stash's page, saved, crash: nothing"); Exit(); Start("Ama"); is(0, 0, "... nor later");
		rich(); PilesReadable = false; Start("Ama"); Exit(); PilesReadable = true; Without("Ama", [] { Deposit("x3"); }); Start("Ama"); is(0, 1, "runes: the page was not readable when he left: a question");
		rich(); Without("Ama", [] { Deposit("x3"); }); PilesReadable = false; Start("Ama"); is(0, 1, "runes: the page is not readable at the start: a question"); LostAll(); is(0, 1, "... I lost it, still not readable: not added"); PilesReadable = true; LostAll(); is(0, 1, "... readable again, and it lies there: not added");
	}
	{   // more ways with the mercenary's gear and the list of done ones
		const auto item = [](const char* n) -> Fake& { return *std::find_if(Live.items.begin(), Live.items.end(), [&](const Fake& f) { return f.name == n; }); };
		for (const Gear gear : {Gear::NoMerc, Gear::NoItems, Gear::NoBytes}) {
			geared(); Exit(); MercGear = gear; Start("Ama"); Crash(); MercGear = Gear::Fine; Start("Ama"); Check(quiet(), "not readable at the start, crash, readable: nothing");
			geared(); Exit(); gone(); Start("Ama"); Take("the pax 61"); Wear(item("the pax 61"), 4); Frames(60); MercGear = gear; Frames(500); Exit(); MercGear = Gear::Fine; Start("Ama");
			Check(InVault("the pax 61") == 0 && Vault::Waits(Who).empty(), "rescued, on him again, not readable when he left: nothing"); Exit(); Away(Disk["Ama"].items, "the pax 61"); Start("Ama"); Check(InVault("the pax 61") == 1, "... deleted again: in the vault once");
			geared(); Exit(); gone(); Start("Ama"); Take("the pax 61"); Take("the urn 0"); Save(); Crash(); MercGear = gear; Start("Ama"); Crash(); Start("Ama"); Check(quiet(), "rescued, taken out, saved, two crashes: once"); Exit(); MercGear = Gear::Fine; Start("Ama"); Check(quiet(), "... and later");
			geared(); Move(Live.items, Stash, "the urn 0", Box::SharedStash, 1, 5, 5); MercGear = gear; Exit(); MercGear = Gear::Fine; Start("Barb"); Move(Stash, Live.items, "the urn 0", Box::Inventory, -1, 6, 0); Exit(); Start("Ama"); Check(quiet(), "a piece without a seed into the shared stash in the last moment, the other one takes it: once");
		}
		geared(); MercGear = Gear::NoItems; { Fake two = item("the pax 61"); Lay(two, Box::Inventory, -1, 7, 1); two.name += " bag"; Live.items.push_back(two); } Exit(); Away(Disk["Ama"].items, "the pax 61"); MercGear = Gear::Fine; Start("Ama");
		Check(Vault::List().empty(), "listed on him and in the bag, in the save once: nothing in the vault");
		geared(); Away(Live.items, "the urn 0"); { Fake helm = Make("urn", 0, Box::Inventory, -1, 0, 0); helm.name = "helm B"; Wear(helm, 1); Live.items.push_back(helm); } MercGear = Gear::NoItems; Exit(); MercGear = Gear::Fine; Start("Ama"); Check(quiet(), "another helm in the slot in the last moment: the old one is not brought back");
		geared(); item("the pax 61").bytes[30] ^= 0x7F; const char now = item("the pax 61").bytes[30]; Frames(60); MercGear = Gear::NoItems; Frames(60); Exit(); MercGear = Gear::Fine; gone(); Start("Ama");
		{ const auto list = Vault::List(); Check(std::any_of(list.begin(), list.end(), [&](const Vault::Entry& e) { return e.item.name == "the pax 61" && e.item.bytes[30] == now; }), "changed and read once more, then not readable: the vault has the new state"); }
		World(); Away(Disk["Ama"].items, "the rin 11"); Start("Ama"); Take("the rin 11"); Save(); Crash(); Start("Ama"); Move(Live.items, Stash, "the rin 11", Box::SharedStash, 2, 2, 2); Save(); Crash(); Start("Barb"); Move(Stash, Live.items, "the rin 11", Box::Inventory, -1, 6, 0); Exit(); Start("Ama"); Check(quiet(), "rescued, taken out, crash, on to another one by the stash: once");
		for (const bool written : {true, false}) {
			World(); Away(Disk["Ama"].items, "the rin 11"); Start("Ama"); Take("the rin 11"); Save(); Crash(); Start("Ama"); Away(Live.items, "the rin 11"); Save(); Crash(written); Start("Ama"); Check(quiet(), "rescued, taken out, crash, sold, saved, crash: not brought back");
			World(); Away(StashDisk[false], "the uar 41"); Start("Ama"); Take("the uar 41"); Save(); Crash(); Start("Ama"); Away(Live.items, "the uar 41"); Save(); Crash(written); Start("Ama"); Check(quiet(), "... the same from the shared stash"); Exit(); Start("Barb"); Check(quiet(), "... seen by the other one");
		}
	}

	Equip();
	Page();
	Again();
	Careful();

	const unsigned seeds = argc > 1 ? static_cast<unsigned>(std::atoi(argv[1])) : 300;
	const unsigned first = argc > 2 ? static_cast<unsigned>(std::atoi(argv[2])) : 0;
	for (const bool equip : {false, true}) for (const bool crash : {false, true}) {
		int gone = 0, puts = 0, backs = 0, kills = 0;
		int doubled = 0, silent = 0, twice = 0, runes = 0, shown = 0;
		for (unsigned i = first; i < first + seeds; ++i) {
			Lines.clear();
			Fuzz f {std::mt19937(i), crash, equip};
			f.Run(14);
			doubled += f.doubles; silent += f.silent; twice += f.wrongq; gone += f.vanished; puts += f.puts; backs += f.backs; kills += f.kills; runes += f.silentRunes;
			if (f.doubles + f.silent + (equip ? 0 : f.wrongq) + f.vanished + (std::getenv("RUNES") != nullptr ? f.silentRunes : 0) == 0 || shown++ >= 3) continue;
			std::printf("---- random player %u, crashes %d, Equip %d\n", i, crash ? 1 : 0, equip ? 1 : 0);
			for (const auto& line : f.trace) std::printf("%s\n", line.c_str());
		}
		std::printf("     %u random players %s crashes: %d doubled, %d lost without a word, %d asked twice; %d times a rune was lost and only the log says it\n", seeds, crash ? "with" : "without", doubled, silent, twice, runes);
		// with Equip two questions for one item are only counted: when one is answered with "lost", the other one goes
		if (equip) std::printf("     ... Equip: %d times into the vault, %d times back, %d times killed there: %d items gone\n", puts, backs, kills, gone);
		Check(doubled + silent + (equip ? 0 : twice) + gone == 0, equip ? (crash ? "random players with Equip and crashes" : "random players with Equip") : crash ? "random players with crashes" : "random players without crashes");
		Check(!equip || seeds < 20 || (puts > static_cast<int>(seeds) && backs > static_cast<int>(seeds) / 2 && (!crash || kills > static_cast<int>(seeds) / 10)), "... and they used it");
	}
	Wanders(first, seeds);
	std::printf("%d wrong\n", Wrong);
	return Wrong == 0 ? 0 : 1;
}
#endif
