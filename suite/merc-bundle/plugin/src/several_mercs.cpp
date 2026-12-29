// Skorbis Merc Bundle - several mercenaries at the same time (on at first, up to five).
//
// The game keeps a mercenary in the player's pet list as pet type 7, at most one, and asks small functions "who is the mercenary?":
// one on the host (the lookup), one on the player's side (the client lookup). With several the answer must be "the one in question":
//   host           the player's command names him: hire (he is replaced; -1 = the new one comes on top), gear, resurrect (by his name).
//                  While such a command runs, the lookup answers with him. D2RLoader's command wrappers tell us when.
//   player's side  the one shown in the window, the portrait and the tooltips: the newest, or the one picked with "skmercb next".
//                  Portraits, page bar and the list to pick from: several_ui.cpp.
//                  The game also keeps its copy of "the" mercenary when he changes the area. A second one was thrown away and built
//                  again without his skill levels. So each of ours is "the" mercenary while a message about him runs.
// Function wraps (D2RLoader's own, shared with other plugins):
//   lookup, client lookup   as above
//   attach                  puts a hired one into the list and removes whoever the lookup finds, so a hire that adds finds nobody
//   limit                   the game runs with its own 1, then the list entry gets our number
//   player died             the list keeps all of them, not only the last one
//   hire question           "will replace your current one" is skipped when the new one comes on top; at the maximum our list asks who leaves
//   XP for a kill           after the game every other living one gets the share a single one gets
// The NPC's menu: several_menu.cpp.
// The wraps go in once, when the switch is on, and stay until the game closes. With the switch off a hire replaces as always, but
// the mercenaries that are there stay (the game would throw them out at its limit of 1).

#include "merc.h"

#include <D2RLPlugin/stats.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#ifdef _WIN32
#include <windows.h>
#include <intrin.h>
#endif

namespace {

namespace Mut = D2RL::Mutations;
namespace Net = D2RL::Network;
namespace Cmd = D2RL::ClientCommands;
namespace Srv = D2RL::ServerCommands;

constexpr int MercType  = 7;   // pettype.txt row
constexpr int MostMercs = 5;

// ---- the game's code, build 3.4.95032 -------------------------------------------------------------------------------------------------

// functions we wrap
constexpr std::uint64_t LookupRva = 0x4FF1A0, AttachRva = 0x544AC0, LimitRva = 0x501830, ClientLookupRva = 0x13ABC0, QuestionRva = 0x113BE0, PlayerDiedRva = 0x501120, KillXpRva = 0x44A3B0;
constexpr unsigned char LookupBytes[16]   = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48};
constexpr unsigned char AttachBytes[16]   = {0x48, 0x85, 0xD2, 0x0F, 0x84, 0x8F, 0x04, 0x00, 0x00, 0x55, 0x56, 0x57, 0x41, 0x55, 0x41, 0x56};
constexpr unsigned char LimitBytes[16]    = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83};
constexpr unsigned char QuestionBytes[16] = {0x40, 0x55, 0x48, 0x8D, 0xAC, 0x24, 0xE0, 0xFD, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x20, 0x03, 0x00};
constexpr unsigned char PlayerDiedBytes[16] = {0x4C, 0x8B, 0xDC, 0x41, 0x57, 0x48, 0x81, 0xEC, 0xE0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x95};
constexpr unsigned char KillXpBytes[16]   = {0x48, 0x85, 0xD2, 0x0F, 0x84, 0x6A, 0x03, 0x00, 0x00, 0x55, 0x56, 0x57, 0x48, 0x81, 0xEC, 0xF0};
constexpr unsigned char ClientLookupBytes[32] = {   // the last 7 bytes point to the player side's pet list
	0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41,
	0x8B, 0xF8, 0x8B, 0xF2, 0x48, 0x85, 0xC9, 0x74, 0x3A, 0x48, 0x8B, 0x1D, 0x30, 0x30, 0x91, 0x02,
};
constexpr std::uint64_t ClientListRva = ClientLookupRva + 0x20 + 0x02913030;

// the client lookup's callers (return addresses) in the hire window: the click on an offer, the command, the question's text
constexpr std::uint64_t HireClickCaller = 0x10B24F, HireSendCaller = 0x115830, HireTextCaller = 0x110C49;
// its callers in the mercenary window (values, skills, slots, the panel with more values), and the moves of an item to or from him. They
// ask for a living one; when the player picked a dead one, the window gets him and the moves get nobody: he is shown, his gear is locked
constexpr std::uint64_t WindowFrom = 0x14ED3A0, WindowTo = 0x14F3200, GiveItemCaller = 0x15C25D, MayWearCaller = 0x159D61;
// its callers in the tooltip of an item: the pieces to compare with, the line that offers it. While the mercenary window is open the game
// compares with him and takes his gear without asking whether there is anybody (nobody = the game crashes). So they get the one the window has
constexpr std::uint64_t CompareCaller = 0x2BCE53, CompareLineCaller = 0x2C4FA0;

// functions we call
struct GameCode { std::uint64_t rva; unsigned char bytes[16]; };
constexpr GameCode GetUnitCode  {0x48FE80, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41}};   // unit* (game, kind, id)
constexpr GameCode DiedCode     {0x4FFB90, {0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x70}};   // (game, player, merc): dead in the list, tells the player name and price
constexpr GameCode ClientOfCode {0x48FDE0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9, 0x74, 0x1E, 0xE8, 0xDD}};   // client* (player)
constexpr GameCode DeadLineCode {0x478A50, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x40, 0xC6, 0x44, 0x24, 0x68, 0x9B, 0x48, 0x8B, 0xF9, 0x66, 0x89}};   // (client, name, price): the menu line "Resurrect"
constexpr GameCode OwnerAiCode  {0x4A5800, {0x48, 0x89, 0x6C, 0x24, 0x18, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x4C, 0x8B}};   // (game, merc, owner id, owner kind, 0, 0)
constexpr GameCode UnlistCode   {0x4FFD30, {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x70, 0x48, 0x8B, 0x05, 0x86, 0xB5}};   // (game, player, id, kill)
constexpr GameCode RoomOfCode   {0x34B440, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9, 0x75, 0x13, 0x88, 0x4C}};   // room* (unit)
constexpr GameCode RoomGoneCode {0x2EF4D0, {0x48, 0x85, 0xC9, 0x74, 0x69, 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57}};   // (room, kind, id): the players near hear of it
constexpr GameCode FreeUnitCode {0x48FAA0, {0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xF1}};   // (game, unit)
constexpr GameCode HireNowCode  {0x115750, {0x40, 0x55, 0x41, 0x56, 0x48, 0x8D, 0xAC, 0x24, 0x88, 0xFD, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x78}};   // (data bank): the player's side hires the offer he clicked
constexpr GameCode PriceCode    {0x3C1AD0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57}};   // int (merc, bank != 1, hireling Id): to resurrect him
constexpr GameCode XpAmountCode {0x44ECE0, {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}};   // int (game, unit, its level, monster's level, monster's XP)
constexpr GameCode GiveXpCode   {0x44F480, {0x40, 0x53, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00}};   // (game, player, merc, his level, XP): also his level-up
constexpr GameCode FindPanelCode {0x846170, {0x48, 0x8B, 0xD1, 0x48, 0x8B, 0x0D, 0xF6, 0x9F, 0xBF, 0x02, 0x48, 0x85, 0xC9, 0x0F, 0x85, 0xDD}};   // panel* (name)
constexpr GameCode FillWindowCode {0x14F2A60, {0x40, 0x55, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x8B, 0x05, 0x59, 0x88, 0x4D, 0x01, 0x48}};   // (mercenary window): what it does when it opens: gear slots, skills and weapon places of the one the client lookup names
constexpr GameCode NewNameCode  {0x115799, {0x48, 0x8D, 0x05, 0x1C, 0x2F, 0x93, 0x02, 0x48, 0x89, 0xB4, 0x24, 0xA0, 0x03, 0x00, 0x00, 0x48}};   // only read: +3 the offers of the hire window, 16 bytes each, name first
constexpr GameCode NewIndexCode {0x1157B0, {0x48, 0x63, 0x3D, 0xC1, 0x30, 0x93, 0x02, 0x4C, 0x89, 0xA4, 0x24, 0x70, 0x03, 0x00, 0x00, 0x48}};   // only read: +3 which one was clicked
constexpr const GameCode* ReadOnly[] = {&NewNameCode, &NewIndexCode};   // addresses are read out of these: the exact bytes
constexpr const GameCode* Called[] = {&PriceCode, &XpAmountCode, &GiveXpCode, &FindPanelCode, &FillWindowCode, &GetUnitCode, &DiedCode, &ClientOfCode, &DeadLineCode, &OwnerAiCode, &UnlistCode, &RoomOfCode, &RoomGoneCode, &FreeUnitCode, &HireNowCode};

using Unit           = unsigned char;
using LookupFn       = Unit*(__fastcall*)(void* game, Unit* player, int petType, int deadToo);
using AttachFn       = void(__fastcall*)(void* game, Unit* player, Unit* merc, std::uint16_t id, void* offer, int flag);
using LimitFn        = void(__fastcall*)(void* game, Unit* player, int petType, int limit, char trim);
using ClientLookupFn = std::uint32_t(__fastcall*)(Unit* owner, int petType, int deadToo);
using QuestionFn     = void(__fastcall*)();
using PlayerDiedFn   = void(__fastcall*)(void* game, Unit* player, void* entry, int mercenary, int keep);
using KillXpFn       = void(__fastcall*)(void* game, Unit* killer, Unit* killed);

const D2RL::PluginContext*       Ctx      = nullptr;
const D2RL::MutationService*     Mutation = nullptr;
const D2RL::NetworkService*      Wire     = nullptr;
const D2RL::LocalizationService* Words    = nullptr;
const D2RL::PanelService*        Panels   = nullptr;
const D2RL::StatService*         Stats    = nullptr;

LookupFn       NextLookup       = nullptr;
AttachFn       NextAttach       = nullptr;
LimitFn        NextLimit        = nullptr;
ClientLookupFn NextClientLookup = nullptr;
QuestionFn     NextQuestion     = nullptr;
PlayerDiedFn   NextPlayerDied   = nullptr;
KillXpFn       NextKillXp       = nullptr;

template <typename Back, typename... Args>
auto Call(const GameCode& code, Args... args) -> Back { return reinterpret_cast<Back(__fastcall*)(Args...)>(Ctx->exeBase + code.rva)(args...); }

// ---- state ----------------------------------------------------------------------------------------------------------------------------

std::mutex       Lock;
bool             Ready     = false;    // under Lock: asked once
bool             Installed = false;    // under Lock
std::string      Problem;              // under Lock
std::atomic_bool In {false};           // the wraps are in
std::atomic_bool Adding {false};       // the switch: a hire may come on top
std::atomic_int  Most {MostMercs};

std::atomic<std::uint8_t>  Bank {0xFF};   // the game's data bank, told by the host

auto Live() -> bool { return In.load(std::memory_order_relaxed); }
auto MayAdd(int count) -> bool { return Live() && Adding.load(std::memory_order_relaxed) && count < Most.load(std::memory_order_relaxed); }

// who is in question on this thread: a unit id, or
constexpr std::int64_t NoQuestion = -2, Nobody = -1;
thread_local std::int64_t InQuestion = NoQuestion;   // host
thread_local std::int64_t ClientOne  = NoQuestion;   // player's side
thread_local bool         GearWork   = false;        // host: we move his gear, dead or alive

struct Ask {
	std::int64_t& slot;
	std::int64_t  before;
	Ask(std::int64_t& where, std::int64_t who) : slot(where), before(where) { slot = who; }
	~Ask() { slot = before; }
	Ask(const Ask&) = delete;
	auto operator=(const Ask&) -> Ask& = delete;
};

auto StatOf(const Unit* unit, std::uint32_t stat) -> int {
	std::int32_t value = 0;
	return unit != nullptr && Stats->readUnitStat(Ctx, reinterpret_cast<D2RL::Native::Unit*>(const_cast<Unit*>(unit)), stat, 0, D2RL::Stats::ValueKind::Base, &value) == D2RL::Stats::Result::Success ? value : 0;
}
constexpr std::uint32_t LevelStat = 12, ExperienceStat = 13;

// the XP of a kill that runs on this thread now
struct KillRun { Unit* player; Unit* got; bool asked; };   // got = the one the game gives a share
thread_local KillRun* Kill = nullptr;

// the attach that runs on this thread now
struct Running { Unit* player; Unit* merc; bool adds; bool limitSet; };
thread_local Running* Now = nullptr;

auto Id(const Unit* unit) -> std::uint32_t { return unit != nullptr ? *reinterpret_cast<const std::uint32_t*>(unit + 8) : 0xFFFFFFFFU; }
auto Number(std::uint32_t id) -> std::string { return std::to_string(static_cast<std::int32_t>(id)); }

// ---- the host's pet list: player +0x10 -> data +0x98 -> entries of 0x20 bytes, one per pet type ---------------------------------------------

struct Pet { std::uint32_t flags, unit, seed, name, type, pad; Pet* next; };   // flags bit 0 = dead; name = string id
static_assert(offsetof(Pet, next) == 0x18);
struct Group { std::uint32_t unknown; int limit; };
struct Entry { Pet* first; int count, limit; Group* group; void* nextOfGroup; };
static_assert(sizeof(Entry) == 0x20);

auto MercEntry(Unit* player) -> Entry* {
	if (player == nullptr || *reinterpret_cast<std::uint32_t*>(player) != 0) return nullptr;
	auto* data = *reinterpret_cast<unsigned char**>(player + 0x10);
	auto* list = data != nullptr ? *reinterpret_cast<Entry***>(data + 0x98) : nullptr;
	return list != nullptr && *list != nullptr ? *list + MercType : nullptr;
}

auto FindPet(Unit* player, std::uint32_t unit) -> Pet* {
	const Entry* entry = MercEntry(player);
	for (Pet* pet = entry != nullptr ? entry->first : nullptr; pet != nullptr; pet = pet->next) if (pet->unit == unit) return pet;
	return nullptr;
}

auto NameOf(const Pet* pet) -> std::string {
	char          text[128] {};
	std::uint32_t need = 0;
	if (pet != nullptr && Words != nullptr && Words->getStringById(Ctx, pet->name & 0xFFFF, text, sizeof(text), &need) == D2RL::Localization::Result::Success && text[0] != 0) return text;
	return "your mercenary";
}

auto ListText(Unit* player) -> std::string {
	const Entry* entry = MercEntry(player);
	if (entry == nullptr) return "no list";
	std::string text = std::to_string(entry->count) + " of " + std::to_string(entry->limit) + " (";
	for (const Pet* pet = entry->first; pet != nullptr; pet = pet->next) text += (pet == entry->first ? "" : ", ") + std::to_string(pet->unit) + " " + NameOf(pet) + ((pet->flags & 1) != 0 ? " dead" : "");
	return text + ")";
}

// ---- the player side's pet list, the newest first. One who is gone is only marked as dead there, for the whole game -----------------------------

struct ClientPet { std::uint32_t classId; int type; std::uint32_t unit, owner, pad[4]; int dead; std::uint32_t pad2[3]; ClientPet* next; };
static_assert(offsetof(ClientPet, dead) == 0x20 && offsetof(ClientPet, next) == 0x30);

std::atomic<std::uint32_t>                 Shown {0xFFFFFFFFU};   // picked by the player
std::atomic<std::uint32_t>                 DeadShown {0xFFFFFFFFU};   // he is dead and the window can show him
std::uintptr_t                             UiBundle = 0, UiBundleEnd = 0;   // our UI Bundle writes values into the window too
std::array<std::atomic<std::uint32_t>, 64> Gone {};               // unit id + 1 of the replaced and dismissed ones of this game
std::atomic<std::uint32_t>                 GoneCount {0};

void MarkGone(std::uint32_t unit) { Gone[GoneCount.fetch_add(1) % Gone.size()].store(unit + 1); }
auto IsGone(std::uint32_t unit) -> bool {
	for (const auto& one : Gone) if (one.load(std::memory_order_relaxed) == unit + 1) return true;
	return false;
}

auto ClientList() -> ClientPet* { return *reinterpret_cast<ClientPet**>(Ctx->exeBase + ClientListRva); }

template <typename Visit>
void ForEachClientMerc(const Unit* owner, Visit&& visit) {
	if (owner == nullptr) return;
	for (const ClientPet* pet = ClientList(); pet != nullptr; pet = pet->next) if (pet->type == MercType && pet->owner == Id(owner) && !IsGone(pet->unit)) visit(*pet);
}

auto ClientCount(const Unit* owner) -> int {
	int count = 0;
	ForEachClientMerc(owner, [&](const ClientPet&) { ++count; });
	return count;
}

// the one the player sees: the picked one, else the newest
auto Seen(const Unit* owner, bool deadToo) -> std::uint32_t {
	const std::uint32_t picked = Shown.load(std::memory_order_relaxed);
	std::uint32_t       answer = 0xFFFFFFFFU;
	ForEachClientMerc(owner, [&](const ClientPet& pet) {
		if ((pet.dead == 0 || deadToo) && (answer == 0xFFFFFFFFU || pet.unit == picked)) answer = pet.unit;
	});
	return answer;
}

// ---- the dead ones and what they cost: read on the host, shown in the NPC's menu -----------------------------------------------------------

std::mutex                 BoardLock;
std::vector<DeadMerc>      Board;                          // under BoardLock
std::atomic<std::uint32_t> Resurrect {0xFFFFFFFFU};        // the click on a line: this one, two may have the same name

void UpdateBoard(void* game, Unit* player) {
	std::vector<DeadMerc> dead;
	const Entry* entry = MercEntry(player);
	for (const Pet* pet = entry != nullptr ? entry->first : nullptr; pet != nullptr; pet = pet->next) {
		if ((pet->flags & 1) == 0) continue;
		Unit* const merc = Call<Unit*>(GetUnitCode, game, 1, pet->unit);
		if (merc != nullptr) dead.push_back({pet->unit, pet->name & 0xFFFF, Call<int>(PriceCode, merc, static_cast<const std::uint8_t*>(game)[0x106] != 1 ? 1 : 0, pet->type), NameOf(pet)});
	}
	std::lock_guard<std::mutex> guard(BoardLock);
	Board = std::move(dead);
}

void __cdecl OnHostFrame(const D2RL::PluginContext*, const D2RL::Threads::HostFrameEvent*, void*) noexcept {
	if (!Live()) return;
	D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (Units->getLocalPlayer(Ctx, &unit) != D2RL::Units::Result::Success || Units->toPlayerHandle(Ctx, unit, &player) != D2RL::Units::Result::Success) return;
	(void)Units->withNativePlayer(Ctx, player, [](const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* native, void*) noexcept {
		try {
			UpdateBoard(game, reinterpret_cast<Unit*>(native));
		} catch (...) {
		}
	}, nullptr);
}

void Log(const std::string& text) { Ctx->LogInfo(("Several mercenaries: " + text).c_str()); }

// ---- the player's side ------------------------------------------------------------------------------------------------------------------
// In every wrap: nothing may be thrown into the game.

auto __fastcall ClientLookupWrap(Unit* owner, int petType, int deadToo) noexcept -> std::uint32_t {
	const std::uint32_t found = NextClientLookup(owner, petType, deadToo);
	if (petType != MercType || !In.load(std::memory_order_relaxed)) return found;
	const void* const caller = _ReturnAddress();
	std::uint32_t answer = found;
	if (Live() && owner != nullptr) {
		const auto from  = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(caller) - Ctx->exeBase);
		const bool hires = from == HireClickCaller || from == HireSendCaller || from == HireTextCaller;
		const auto at    = reinterpret_cast<std::uintptr_t>(caller);
		const bool window = (from >= WindowFrom && from < WindowTo) || (at >= UiBundle && at < UiBundleEnd);
		const bool moves = from == GiveItemCaller || from == MayWearCaller;
		const bool compares = from == CompareCaller || from == CompareLineCaller;
		const bool dead  = (window || moves || compares) && DeadShown.load(std::memory_order_relaxed) == Shown.load(std::memory_order_relaxed) && DeadShown.load(std::memory_order_relaxed) != 0xFFFFFFFFU;
		answer = ClientOne >= 0 ? static_cast<std::uint32_t>(ClientOne) : (hires && MayAdd(ClientCount(owner))) || (moves && dead) ? 0xFFFFFFFFU : Seen(owner, deadToo != 0 || dead);
		if (compares && answer == 0xFFFFFFFFU) answer = Seen(owner, true);   // the last one died a moment ago, the window is not closed yet
	}
	return answer;
}

void __cdecl TellReplaced(const D2RL::PluginContext*, void*) noexcept;   // below: the game's question does not say who goes

// opened by a click on an offer in the hire window, nowhere else
void __fastcall QuestionWrap() noexcept {
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	int              count  = MostMercs;
	if (Live() && Bank.load() != 0xFF && Units->getLocalPlayer(Ctx, &player) == D2RL::Units::Result::Success) {
		(void)Units->withNativeUnit(Ctx, player, [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* out) noexcept {
			*static_cast<int*>(out) = ClientCount(reinterpret_cast<const Unit*>(unit));
		}, &count);
	}
	if (!MayAdd(count)) {
		if (Live() && count > 1 && SeveralReplaceOpen()) return;   // our own list asks who leaves
		NextQuestion();
		if (Live() && count > 1 && count <= MostMercs) (void)Threads->runOnUiThread(Ctx, TellReplaced, nullptr);
		return;
	}
	Call<void>(HireNowCode, static_cast<int>(Bank.load()));
}

// remove unit (kind at byte 1, id at 2) and new monster (id at 1): the game keeps the copy of the one its lookup names
auto __cdecl OnServerCommand(const D2RL::PluginContext*, const Net::ServerCommandRequest* request, void*) noexcept -> Net::ServerCommandOutcome {
	if (!In.load(std::memory_order_relaxed) || request->size < 6) return Net::ServerCommandOutcome::PassThrough;
	const bool remove = request->opcode == Srv::RemoveUnitOpcode;
	if (remove && request->bytes[1] != 1) return Net::ServerCommandOutcome::PassThrough;
	std::uint32_t unit = 0;
	std::memcpy(&unit, request->bytes + (remove ? 2 : 1), sizeof(unit));
	const ClientPet* ours = ClientList();
	while (ours != nullptr && (ours->type != MercType || ours->unit != unit)) ours = ours->next;
	if (ours == nullptr || IsGone(unit)) return Net::ServerCommandOutcome::PassThrough;
	const Ask ask(ClientOne, unit);
	(void)request->callNext(request);
	return Net::ServerCommandOutcome::PassThrough;
}

// ---- the host ---------------------------------------------------------------------------------------------------------------------------

auto __fastcall LookupWrap(void* game, Unit* player, int petType, int deadToo) noexcept -> Unit* {
	Unit* const found = NextLookup(game, player, petType, deadToo);
	if (petType != MercType || !In.load(std::memory_order_relaxed)) return found;
	Bank.store(static_cast<const std::uint8_t*>(game)[0x106], std::memory_order_relaxed);
	Unit*      answer   = found;
	const bool attaches = Now != nullptr && Now->player == player;
	if (Live()) {
		if (attaches && Now->limitSet) {
			answer = Now->merc;
		} else if ((attaches && Now->adds) || InQuestion == Nobody) {
			answer = nullptr;
		} else if (const Pet* pet = InQuestion >= 0 ? FindPet(player, static_cast<std::uint32_t>(InQuestion)) : nullptr; pet != nullptr) {
			// a dead one is no living mercenary (resurrect asks for one first, his gear is locked as in the normal game), but attach may remove
			// him and the gear keeper may take his gear
			answer = (pet->flags & 1) != 0 && deadToo == 0 && !attaches && !GearWork ? nullptr : Call<Unit*>(GetUnitCode, game, 1, pet->unit);
		}
	}
	if (Kill != nullptr && !Kill->asked && deadToo == 0) {   // who gets XP: the first one who lives
		if (Live() && InQuestion == NoQuestion && answer == nullptr) {
			const Entry* entry = MercEntry(player);
			for (const Pet* pet = entry != nullptr ? entry->first : nullptr; pet != nullptr && answer == nullptr; pet = pet->next) if ((pet->flags & 1) == 0) answer = Call<Unit*>(GetUnitCode, game, 1, pet->unit);
		}
		*Kill = {player, answer, true};
	}
	return answer;
}

// The game gives the player and one mercenary XP for a kill. After that every other living one gets what he alone would get: the same two
// functions of the game, his own level, and the game's share of 86 / 256 unless he made the kill.
void __fastcall KillXpWrap(void* game, Unit* killer, Unit* killed) noexcept {
	const int      level = StatOf(killed, LevelStat), experience = StatOf(killed, ExperienceStat);   // before: the game may take it away
	KillRun        run {};
	KillRun* const outer = Kill;
	Kill = &run;
	NextKillXp(game, killer, killed);
	Kill = outer;
	if (!run.asked) return;
	try {
		const Entry* entry = Live() ? MercEntry(run.player) : nullptr;
		if (entry == nullptr || entry->count < 2) return;
		std::array<std::uint32_t, 16> living {};
		std::size_t                   count = 0;
		for (const Pet* pet = entry->first; pet != nullptr && count < living.size(); pet = pet->next) if ((pet->flags & 1) == 0 && pet->unit != Id(run.got)) living[count++] = pet->unit;
		for (std::size_t i = 0; experience > 0 && i < count; ++i) {
			Unit* const merc = Call<Unit*>(GetUnitCode, game, 1, living[i]);
			if (merc == nullptr) continue;
			const int own    = StatOf(merc, LevelStat);
			int       amount = Call<int>(XpAmountCode, game, merc, own, level, experience);
			if (merc != killer) amount = amount * 86 / 256;
			const Ask ask(InQuestion, living[i]);   // a level-up sends the values of "the" mercenary
			Call<void>(GiveXpCode, game, run.player, merc, own, amount);
		}
	} catch (...) {
	}
}

void __fastcall LimitWrap(void* game, Unit* player, int petType, int limit, char trim) noexcept {
	NextLimit(game, player, petType, limit, trim);
	if (petType != MercType) return;
	if (Entry* entry = MercEntry(player); entry != nullptr && entry->limit == 1) {
		// Never less than the ones who are there plus the one who comes now: the game throws out whoever is over the limit, with his gear.
		// That also holds when the switch went off or the maximum went down meanwhile.
		int want = entry->count + (Now != nullptr && Now->player == player ? 1 : 0);
		if (Live() && Adding.load(std::memory_order_relaxed) && Most.load() > want) want = Most.load();
		if (want > 1) {
			entry->limit = want;
			if (entry->group != nullptr && entry->group->limit < want) entry->group->limit = want;
		}
	}
	if (Now != nullptr && Now->player == player) Now->limitSet = true;
}

// The player died (keep = 1): the game marks every living mercenary as dead and then lets the list start with him, because it knows only one.
// All before the last one would be out of the list, and out of the save with all they wear. The entries are untouched: the list starts where
// it did. keep = 0 = the player leaves the game: the game frees the entries.
void __fastcall PlayerDiedWrap(void* game, Unit* player, void* list, int mercenary, int keep) noexcept {
	auto* const entry = static_cast<Entry*>(list);
	Pet* const  first = mercenary != 0 && keep != 0 && entry != nullptr ? entry->first : nullptr;
	NextPlayerDied(game, player, list, mercenary, keep);
	if (first == nullptr) return;
	const bool changed = entry->first != first;
	entry->first = first;
	try {
		if (changed) Log("the player died, all stay in the list: " + ListText(player));
	} catch (...) {
	}
}

void __fastcall AttachWrap(void* game, Unit* player, Unit* merc, std::uint16_t id, void* offer, int flag) noexcept {
	if (!In.load(std::memory_order_relaxed)) {
		NextAttach(game, player, merc, id, offer, flag);
		return;
	}
	Running run {player, merc, Live() && InQuestion == Nobody, false};
	std::array<std::uint32_t, 16> before {};
	std::size_t                   known = 0;
	if (const Entry* entry = MercEntry(player); entry != nullptr) for (const Pet* pet = entry->first; pet != nullptr && known < before.size(); pet = pet->next) before[known++] = pet->unit;
	Running* const outer = Now;
	Now = &run;
	NextAttach(game, player, merc, id, offer, flag);
	Now = outer;
	for (std::size_t i = 0; i < known; ++i) if (FindPet(player, before[i]) == nullptr) MarkGone(before[i]);
	Shown.store(0xFFFFFFFFU);   // as in the game: the new one is shown
}

// The player's side knows one line "Resurrect", for the last one it was told. A hire, a resurrect or a dismissal takes it away: tell it
// again when somebody else is still dead.
void TellDead(void* game, Unit* player) {
	const Entry* entry = MercEntry(player);
	for (const Pet* pet = entry != nullptr ? entry->first : nullptr; pet != nullptr; pet = pet->next) {
		if ((pet->flags & 1) == 0) continue;
		if (Unit* merc = Call<Unit*>(GetUnitCode, game, 1, pet->unit); merc != nullptr) {
			Call<void>(DiedCode, game, player, merc);
			return;
		}
	}
}

// ---- the player's commands, on the host ---------------------------------------------------------------------------------------------------

struct HostCommand { const Net::ClientCommandRequest* request; std::int64_t result; };

auto Word(const Net::ClientCommandRequest* request, std::uint32_t at) -> std::uint32_t {
	std::uint32_t value = 0xFFFFFFFFU;
	if (at + sizeof(value) <= request->size) std::memcpy(&value, request->bytes + at, sizeof(value));
	return value;
}

auto WhoIsIt(const Net::ClientCommandRequest* request, Unit* player) -> std::int64_t {
	const Entry* entry = MercEntry(player);
	if (entry == nullptr || entry->count < 1) return NoQuestion;
	if (request->opcode == Cmd::RezzMercenaryTransactionOpcode) {   // NPC at 1, his name at 5, price
		const std::uint32_t name = Word(request, 5) & 0xFFFF;
		if (const Pet* pet = FindPet(player, Resurrect.exchange(0xFFFFFFFFU)); pet != nullptr && (pet->flags & 1) != 0 && (pet->name & 0xFFFF) == name) return pet->unit;   // the line he clicked
		for (const Pet* pet = entry->first; pet != nullptr; pet = pet->next) if ((pet->flags & 1) != 0 && (pet->name & 0xFFFF) == name) return pet->unit;
		return NoQuestion;
	}
	if (request->opcode == Cmd::UseItemOpcode) {   // who gets it at 2, his kind 6 (1 = monster)
		const std::uint32_t target = Word(request, 2);
		return request->size > 6 && request->bytes[6] == 1 && FindPet(player, target) != nullptr ? static_cast<std::int64_t>(target) : NoQuestion;
	}
	const bool          hire  = request->opcode == Cmd::HireMercenaryTransactionOpcode;   // NPC at 1, offer 5, price 9, the one he replaces 13
	const std::uint32_t named = Word(request, hire ? 13 : 5);                             // gear: item at 1, mercenary 5
	if (hire && named == 0xFFFFFFFFU) return MayAdd(entry->count) && StoreOpen() && AloneInGame(Ctx) ? Nobody : NoQuestion;   // only who can be saved
	return FindPet(player, named) != nullptr ? static_cast<std::int64_t>(named) : NoQuestion;
}

void __cdecl RunCommand(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* native, void* user) noexcept {
	auto&       command = *static_cast<HostCommand*>(user);
	const auto* request = command.request;
	auto* const player  = reinterpret_cast<Unit*>(native);
	const std::int64_t who = Live() ? WhoIsIt(request, player) : NoQuestion;
	{
		const Ask ask(InQuestion, who);
		command.result = request->callNext(request);
	}
	if (Live() && (request->opcode == Cmd::HireMercenaryTransactionOpcode || request->opcode == Cmd::RezzMercenaryTransactionOpcode)) {
		TellDead(game, player);
		try {
			UpdateBoard(game, player);
			Log(std::string(request->opcode == Cmd::HireMercenaryTransactionOpcode ? "hire" : "resurrect") + ", now " + ListText(player));
		} catch (...) {
		}
	}
}

auto __cdecl OnClientCommand(const D2RL::PluginContext*, const Net::ClientCommandRequest* request, void*) noexcept -> Net::ClientCommandOutcome {
	if (!In.load(std::memory_order_relaxed)) return Net::ClientCommandOutcome::PassThrough;
	HostCommand command {request, 0};
	(void)Units->withNativePlayer(Ctx, request->player, RunCommand, &command);   // no player: PassThrough runs it as the game does
	return Net::ClientCommandOutcome::PassThrough;
}

// ---- send one away ----------------------------------------------------------------------------------------------------------------------

struct Goodbye { std::uint32_t unit; bool done; char name[64]; };

void __cdecl ReadName(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* player, void* user) noexcept {
	auto& bye = *static_cast<Goodbye*>(user);
	try {
		std::snprintf(bye.name, sizeof(bye.name), "%s", NameOf(FindPet(reinterpret_cast<Unit*>(player), bye.unit)).c_str());
	} catch (...) {
	}
}

// the steps the game itself takes with the old mercenary when a new one is hired
void TakeOut(void* game, Unit* player, Unit* merc) {
	const std::uint32_t unit = Id(merc);
	MarkGone(unit);
	Call<void>(DeadLineCode, Call<void*>(ClientOfCode, player), 0xFFFF, 0);
	Call<void>(OwnerAiCode, game, merc, -1, 1, 0, 0);
	Call<void>(UnlistCode, game, player, unit, 0);
	Call<void>(RoomGoneCode, Call<void*>(RoomOfCode, merc), 1, unit);
	Call<void>(FreeUnitCode, game, merc);
}

void __cdecl RemoveMerc(const D2RL::PluginContext*, D2RL::Native::Game* nativeGame, D2RL::Native::Unit* native, void* user) noexcept {
	auto&       bye    = *static_cast<Goodbye*>(user);
	void* const game   = nativeGame;
	auto* const player = reinterpret_cast<Unit*>(native);
	Unit* const merc   = FindPet(player, bye.unit) != nullptr ? Call<Unit*>(GetUnitCode, game, 1, bye.unit) : nullptr;
	if (merc == nullptr) return;
	TakeOut(game, player, merc);
	TellDead(game, player);
	bye.done = true;
	try {
		Log(std::string(bye.name) + " is dismissed, now " + ListText(player));
	} catch (...) {
	}
}

void __cdecl RedrawWindow(const D2RL::PluginContext* context, void*) noexcept;   // below

void __cdecl DismissOnHost(const D2RL::PluginContext*, void* user) noexcept {
	try {
		D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		if (!Live() || !AloneInGame(Ctx) || Units->getLocalPlayer(Ctx, &unit) != D2RL::Units::Result::Success || Units->toPlayerHandle(Ctx, unit, &player) != D2RL::Units::Result::Success) return;
		Goodbye bye {static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(user)), false, "your mercenary"};
		(void)Units->withNativePlayer(Ctx, player, ReadName, &bye);
		if (!KeeperTakeGear(bye.unit)) return;   // a piece is still on him: he stays
		(void)Units->withNativePlayer(Ctx, player, RemoveMerc, &bye);
		(void)Threads->runOnUiThread(Ctx, RedrawWindow, nullptr);
		KeeperTell(bye.done ? std::string("Mercenary: ") + bye.name + " is dismissed." : std::string("Mercenary: nobody is dismissed, the game does not know this one."));
	} catch (...) {
	}
}

// ---- commands of the player (UI thread) ---------------------------------------------------------------------------------------------------

auto Look() -> SeenMercs {
	SeenMercs        view;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	if (Units->getLocalPlayer(Ctx, &player) != D2RL::Units::Result::Success) return view;
	(void)Units->withNativeUnit(Ctx, player, [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* native, void* user) noexcept {
		auto&             to    = *static_cast<SeenMercs*>(user);
		const Unit* const owner = reinterpret_cast<const Unit*>(native);
		const std::uint32_t any = Seen(owner, true), living = Seen(owner, false);
		to.shown = any == Shown.load(std::memory_order_relaxed) || living == 0xFFFFFFFFU ? any : living;   // a dead one only when the player picked him
		try {
			ForEachClientMerc(owner, [&](const ClientPet& pet) { to.all.insert(to.all.begin(), {pet.unit, pet.dead != 0, true, pet.classId}); });
		} catch (...) {
		}
	}, &view);
	// the player's side puts one who was resurrected at the end: keep their order
	std::sort(view.all.begin(), view.all.end(), [](const SeenMerc& a, const SeenMerc& b) { return a.unit < b.unit; });
	std::uint32_t dead = 0xFFFFFFFFU;
	for (SeenMerc& merc : view.all) {
		if (!merc.dead) continue;
		D2RL::Lifecycle::UnitIdentity who {};
		D2RL::UnitHandle              unit = D2RL::InvalidUnitHandle;
		D2RL::Units::UnitInfo         info {};
		who.type        = D2RL::Lifecycle::UnitType::Monster;
		who.id          = merc.unit;
		who.classId     = merc.classId;
		info.structSize = D2RL::Units::UnitInfoSize;
		merc.here       = Units->handleFromIdentity(Ctx, &who, &unit) == D2RL::Units::Result::Success && Units->getUnitInfo(Ctx, unit, &info) == D2RL::Units::Result::Success;
		if (merc.here && merc.unit == view.shown) dead = merc.unit;
	}
	DeadShown.store(dead);
	return view;
}

// The mercenary window reads his gear once, when it opens. Somebody else in it: the window does that step again and stays open. Closing it would
// flicker, close Advanced Stats and let the game move the mouse.
auto WindowOpen() -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.openStockPanels >> static_cast<unsigned>(D2RL::Panels::StockPanel::HirelingInventory) & 1) != 0;
}

void __cdecl OpenWindow(const D2RL::PluginContext* context, void*) noexcept { (void)Panels->openStockPanel(context, D2RL::Panels::StockPanel::HirelingInventory); }

constexpr std::size_t StatsUnitAt = 0x168;   // the Advanced Stats panel: whose values it shows

auto FillAgain(std::uint32_t shown) -> bool {
	const auto panel = [](const char* name) { return Call<unsigned char*>(FindPanelCode, name); };
	unsigned char* const window = panel("HirelingInventoryPanel");
	if (window == nullptr || shown == 0xFFFFFFFFU || SeveralController()) return false;   // with a controller that step also opens the inventory
	Call<void>(FillWindowCode, window);
	// Advanced Stats of a mercenary goes on with the new one; it writes all values again every frame
	unsigned char* const stats = panel("AdvancedStatsPanel");
	if (stats == nullptr || *reinterpret_cast<Unit**>(stats + StatsUnitAt) == nullptr) return true;
	Unit* me = nullptr, *merc = nullptr;
	D2RL::Lifecycle::UnitIdentity who {};
	D2RL::UnitHandle              unit = D2RL::InvalidUnitHandle, player = D2RL::InvalidUnitHandle;
	for (const SeenMerc& one : Look().all) if (one.unit == shown) who.classId = one.classId;
	who.type = D2RL::Lifecycle::UnitType::Monster;
	who.id   = shown;
	const auto take = [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* native, void* out) noexcept { *static_cast<Unit**>(out) = reinterpret_cast<Unit*>(native); };
	if (Units->getLocalPlayer(Ctx, &player) != D2RL::Units::Result::Success || Units->withNativeUnit(Ctx, player, take, &me) != D2RL::Units::Result::Success
		|| *reinterpret_cast<Unit**>(stats + StatsUnitAt) == me) return true;   // the player's own values
	if (Units->handleFromIdentity(Ctx, &who, &unit) == D2RL::Units::Result::Success && Units->withNativeUnit(Ctx, unit, take, &merc) == D2RL::Units::Result::Success && merc != nullptr)
		*reinterpret_cast<Unit**>(stats + StatsUnitAt) = merc;
	return true;
}

void __cdecl RedrawWindow(const D2RL::PluginContext* context, void*) noexcept {
	try {
		if (!WindowOpen()) return;
		if (FillAgain(Look().shown)) {
			SeveralUiNow();
			return;
		}
		if (Panels->closeStockPanel(context, D2RL::Panels::StockPanel::HirelingInventory) != D2RL::Panels::Result::Success) return;
		if (Look().shown != 0xFFFFFFFFU) (void)Threads->runOnUiThread(context, OpenWindow, nullptr);
	} catch (...) {
	}
}

void __cdecl DismissShown(const D2RL::PluginContext* context, void*) noexcept {
	try {
		if (!Live()) return;
		if (const SeenMercs view = Look(); view.all.size() > 1) (void)Threads->runOnGameThread(context, DismissOnHost, reinterpret_cast<void*>(static_cast<std::uintptr_t>(view.shown)));
	} catch (...) {
	}
}

void ShowOne(std::uint32_t unit) {
	Shown.store(unit);
	(void)Look();   // is he dead?
	RedrawWindow(Ctx, nullptr);
}

void ShowStep(int step) {
	const SeenMercs view = Look();
	if (!Live() || view.all.size() < 2) return;
	const int count = static_cast<int>(view.all.size());
	int       at    = 0;
	while (at < count && view.all[static_cast<std::size_t>(at)].unit != view.shown) ++at;
	for (int i = 0; i < count; ++i) {   // a dead one the player's side has lost can not be shown
		at = (at + step + count) % count;
		if (view.all[static_cast<std::size_t>(at)].here) break;
	}
	ShowOne(view.all[static_cast<std::size_t>(at)].unit);
}

void __cdecl ShowNext(const D2RL::PluginContext*, void*) noexcept { SeveralStep(1); }

auto __cdecl OnNextKey(const D2RL::PluginContext* context, const D2RL::Input::ActionEvent* event, void*) noexcept -> D2RL::Input::ActionResult {
	if (event == nullptr || event->kind != D2RL::Input::ActionEventKind::Pressed || !Live()) return D2RL::Input::ActionResult::Ignored;
	return Threads->runOnUiThread(context, ShowNext, nullptr) == D2RL::Threads::Result::Success ? D2RL::Input::ActionResult::Handled : D2RL::Input::ActionResult::Ignored;
}

// ---- who goes -----------------------------------------------------------------------------------------------------------------------------

void SayWith(std::uintptr_t unitId, const char* before, const char* after) {
	D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (Units->getLocalPlayer(Ctx, &unit) != D2RL::Units::Result::Success || Units->toPlayerHandle(Ctx, unit, &player) != D2RL::Units::Result::Success) return;
	Goodbye who {static_cast<std::uint32_t>(unitId), false, "your mercenary"};
	(void)Units->withNativePlayer(Ctx, player, ReadName, &who);
	KeeperTell(std::string("Mercenary: ") + before + who.name + after);
}

void __cdecl TellReplaced(const D2RL::PluginContext* context, void*) noexcept {
	try {
		const auto unit = Look().shown;
		if (unit != 0xFFFFFFFFU) (void)Threads->runOnGameThread(context, [](const D2RL::PluginContext*, void* user) noexcept {
			try {
				SayWith(reinterpret_cast<std::uintptr_t>(user), "if you say yes, the new one takes the place of ", ".");
			} catch (...) {
			}
		}, reinterpret_cast<void*>(static_cast<std::uintptr_t>(unit)));
	} catch (...) {
	}
}

void DismissYes(std::uint32_t unit) noexcept { (void)Threads->runOnGameThread(Ctx, DismissOnHost, reinterpret_cast<void*>(static_cast<std::uintptr_t>(unit))); }

void __cdecl OnHostPlayer(const D2RL::PluginContext*, const D2RL::Lifecycle::HostPlayerEvent*, void*) noexcept {   // a new game has new unit ids
	for (auto& one : Gone) one.store(0);
	Shown.store(0xFFFFFFFFU);
}

// ---- putting it in ----------------------------------------------------------------------------------------------------------------------

auto Install() -> std::string {
	const std::string other = "the game's mercenary functions are not the ones of build 3.4.95032, or another plugin changed them";
	if (!GameHas(Ctx, LookupRva, LookupBytes) || !GameHas(Ctx, AttachRva, AttachBytes) || !GameHas(Ctx, LimitRva, LimitBytes)
		|| !GameHas(Ctx, ClientLookupRva, ClientLookupBytes) || !GameHas(Ctx, QuestionRva, QuestionBytes)
		|| !GameHas(Ctx, PlayerDiedRva, PlayerDiedBytes) || !GameHas(Ctx, KillXpRva, KillXpBytes)) return other;
	const auto where = [&](const GameCode& code) {
		const std::string owner = SkCall::LookAt(Ctx, code.rva, code.bytes, sizeof(code.bytes)).owner;
		char text[120];
		std::snprintf(text, sizeof(text), owner.empty() ? " (0x%llX)" : " (0x%llX, changed by %s)", static_cast<unsigned long long>(code.rva), owner.c_str());
		return other + text;
	};
	for (const GameCode* code : ReadOnly) if (!GameHas(Ctx, code->rva, code->bytes)) return where(*code);
	for (const GameCode* code : Called) if (!SkCall::May(Ctx, code->rva, code->bytes)) return where(*code);
	if (const std::string store = StoreCheck(); !store.empty()) return store;   // who can not be saved is not hired
	Mut::TransactionHandle transaction = Mut::InvalidTransactionHandle;
	if (Mutation->beginTransaction(Ctx, &transaction) != Mut::Result::Success) return "the loader takes no change now";
	struct Wrap { std::uint64_t rva; void* wrapper; void** next; Mut::OperationHandle operation; };
	std::array<Wrap, 7> wraps {{
		{LookupRva, reinterpret_cast<void*>(&LookupWrap), reinterpret_cast<void**>(&NextLookup), Mut::InvalidOperationHandle},
		{AttachRva, reinterpret_cast<void*>(&AttachWrap), reinterpret_cast<void**>(&NextAttach), Mut::InvalidOperationHandle},
		{LimitRva, reinterpret_cast<void*>(&LimitWrap), reinterpret_cast<void**>(&NextLimit), Mut::InvalidOperationHandle},
		{ClientLookupRva, reinterpret_cast<void*>(&ClientLookupWrap), reinterpret_cast<void**>(&NextClientLookup), Mut::InvalidOperationHandle},
		{QuestionRva, reinterpret_cast<void*>(&QuestionWrap), reinterpret_cast<void**>(&NextQuestion), Mut::InvalidOperationHandle},
		{PlayerDiedRva, reinterpret_cast<void*>(&PlayerDiedWrap), reinterpret_cast<void**>(&NextPlayerDied), Mut::InvalidOperationHandle},
		{KillXpRva, reinterpret_cast<void*>(&KillXpWrap), reinterpret_cast<void**>(&NextKillXp), Mut::InvalidOperationHandle},
	}};
	auto r = Mut::Result::Success;
	for (auto& wrap : wraps) {
		Mut::FunctionWrapRequest request {};
		request.structSize  = Mut::FunctionWrapRequestSize;
		request.functionRva = wrap.rva;
		request.wrapper     = wrap.wrapper;
		if (r == Mut::Result::Success) r = Mutation->stageFunctionWrap(Ctx, transaction, &request, &wrap.operation);
	}
	Mut::CommitResult result {};
	result.structSize = Mut::CommitResultSize;
	if (r == Mut::Result::Success) r = Mutation->commit(Ctx, transaction, &result);
	if (r != Mut::Result::Success) {
		(void)Mutation->cancelTransaction(Ctx, transaction);
		return "the loader refused the wraps (result " + std::to_string(static_cast<unsigned>(r)) + ", reason " + std::to_string(static_cast<unsigned>(result.failureReason)) + ")";
	}
	for (auto& wrap : wraps) {
		if (Mutation->getFunctionWrapNext(Ctx, transaction, wrap.operation, wrap.next) != Mut::Result::Success || *wrap.next == nullptr) {
			(void)Mutation->revertTransaction(Ctx, transaction);
			return "the loader gave no way back into the game";
		}
	}

	Net::ClientCommandWrapperSetRegistration host {};
	host.structSize = Net::ClientCommandWrapperSetRegistrationSize;
	host.opcodes    = Cmd::MakeOpcodeMask(Cmd::UseItemOpcode, Cmd::HireMercenaryTransactionOpcode, Cmd::GiveToHireableOpcode, Cmd::RezzMercenaryTransactionOpcode, Cmd::GridHireableTransactionOpcode);
	host.callback   = OnClientCommand;
	Net::ServerCommandWrapperSetRegistration client {};
	client.structSize = Net::ServerCommandWrapperSetRegistrationSize;
	client.opcodes    = Cmd::MakeOpcodeMask(Srv::RemoveUnitOpcode, Srv::NewMonsterExOpcode);
	client.callback   = OnServerCommand;
	Net::ClientCommandWrapperHandle hostHandle   = Net::InvalidClientCommandWrapperHandle;
	Net::ServerCommandWrapperHandle clientHandle = Net::InvalidServerCommandWrapperHandle;
	const auto hostResult   = Wire->wrapClientCommandSet(Ctx, &host, &hostHandle);
	const auto clientResult = Wire->wrapServerCommandSet(Ctx, &client, &clientHandle);
	if (hostResult != Net::Result::Success || clientResult != Net::Result::Success) {
		if (hostResult == Net::Result::Success) (void)Wire->unwrapClientCommand(Ctx, hostHandle);
		if (clientResult == Net::Result::Success) (void)Wire->unwrapServerCommand(Ctx, clientHandle);
		(void)Mutation->revertTransaction(Ctx, transaction);
		return "the loader did not take the command wrappers (results " + std::to_string(static_cast<unsigned>(hostResult)) + ", " + std::to_string(static_cast<unsigned>(clientResult)) + ")";
	}
	if (HMODULE ui = GetModuleHandleW(L"d2rl-skorbis-ui-bundle.dll"); ui != nullptr) {
		const auto* base  = reinterpret_cast<const unsigned char*>(ui);
		const auto* heads = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
		UiBundle    = reinterpret_cast<std::uintptr_t>(base);
		UiBundleEnd = UiBundle + heads->OptionalHeader.SizeOfImage;
	}
	Log("7 function wraps and 7 command wrappers are in.");
	return "";
}

auto Wanted() -> bool { return CfgBool("bundle", "enabled", true) && CfgBool("several_mercenaries", "enabled", true); }

}  // namespace

auto SeveralLive() noexcept -> bool { return Live(); }

auto SeveralSeen() -> SeenMercs { return Look(); }

void SeveralAsClient(std::uint32_t unit, const std::function<void()>& work) {
	const Ask ask(ClientOne, unit);
	work();
}

auto SeveralDead() -> std::vector<DeadMerc> {
	std::vector<DeadMerc> out;
	const SeenMercs       view = Look();   // the player's side is first to know that somebody lives again
	std::lock_guard<std::mutex> guard(BoardLock);
	for (const DeadMerc& merc : Board) if (std::any_of(view.all.begin(), view.all.end(), [&](const SeenMerc& seen) { return seen.unit == merc.unit && seen.dead; })) out.push_back(merc);
	return out;
}

void SeveralResurrectThis(std::uint32_t unit) noexcept { Resurrect.store(unit); }

void SeveralReplaceNow(std::uint32_t unit) noexcept {
	const Ask ask(ClientOne, unit);   // the command names the one the client lookup answers with
	Call<void>(HireNowCode, static_cast<int>(Bank.load()));
}

auto SeveralNewName() -> std::string {
	const auto at = [](const GameCode& code) {
		std::int32_t offset = 0;
		std::memcpy(&offset, code.bytes + 3, sizeof(offset));
		return Ctx->exeBase + code.rva + 7 + offset;
	};
	const int index = *reinterpret_cast<const std::int32_t*>(at(NewIndexCode));
	char          text[128] {};
	std::uint32_t need = 0;
	if (index < 0 || index > 31 || Words == nullptr) return "";
	const std::uint16_t name = *reinterpret_cast<const std::uint16_t*>(at(NewNameCode) + static_cast<std::uint64_t>(index) * 16);
	return Words->getStringById(Ctx, name, text, sizeof(text), &need) == D2RL::Localization::Result::Success ? text : "";
}

void SeveralDismiss(std::uint32_t unit) noexcept {
	try {
		if (Live() && Look().all.size() > 1) DismissYes(unit);   // the last one is never sent away
	} catch (...) {
	}
}

void SeveralPick(std::uint32_t unit) noexcept {
	try {
		for (const SeenMerc& merc : Look().all) if (merc.unit == unit) {
			ShowOne(unit);
			return;
		}
	} catch (...) {
	}
}

void SeveralStep(int step) noexcept {
	try {
		ShowStep(step);
	} catch (...) {
	}
}

auto SeveralHireAdds() noexcept -> bool { return Live() && InQuestion == Nobody; }

auto SeveralNamed(std::uint32_t* unit) noexcept -> bool {
	if (!Live() || InQuestion < 0) return false;
	*unit = static_cast<std::uint32_t>(InQuestion);
	return true;
}

void SeveralAs(std::uint32_t merc, const std::function<void()>& work) {
	if (!Live()) {
		work();
		return;
	}
	const Ask ask(InQuestion, merc);
	GearWork = true;
	try {
		work();
	} catch (...) {
		GearWork = false;
		throw;
	}
	GearWork = false;
}

auto SeveralReady() noexcept -> bool {
	std::lock_guard<std::mutex> guard(Lock);
	return Ready;
}

auto SeveralOn() noexcept -> bool { return Live() && Adding.load(std::memory_order_relaxed); }

auto SeveralMaximum() noexcept -> int { return SeveralOn() ? Most.load() : 0; }

auto SeveralList(void* player) -> std::vector<ListedMerc> {
	std::vector<ListedMerc> out;
	const Entry* entry = MercEntry(static_cast<Unit*>(player));
	for (const Pet* pet = entry != nullptr ? entry->first : nullptr; pet != nullptr; pet = pet->next) out.push_back({pet->unit, pet->seed, pet->name & 0xFFFF, pet->type, (pet->flags & 1) != 0, NameOf(pet)});
	return out;
}

auto SeveralGone(std::uint32_t unit) noexcept -> bool { return IsGone(unit); }

auto SeveralRoom(int count) noexcept -> bool { return MayAdd(count); }

auto SeveralUnit(void* game, std::uint32_t unit) -> void* { return Call<Unit*>(GetUnitCode, game, 1, unit); }

void SeveralAdd(const std::function<void()>& work) {
	const Ask ask(InQuestion, Nobody);
	work();
}

void SeveralRemove(void* game, void* player, std::uint32_t unit) {
	if (Unit* merc = Call<Unit*>(GetUnitCode, game, 1, unit); merc != nullptr) TakeOut(game, static_cast<Unit*>(player), merc);
}

void SeveralDied(void* game, void* player, std::uint32_t unit) {
	if (Unit* merc = Call<Unit*>(GetUnitCode, game, 1, unit); merc != nullptr) Call<void>(DiedCode, game, static_cast<Unit*>(player), merc);
}

void SeveralTellDead(void* game, void* player) { TellDead(game, static_cast<Unit*>(player)); }

void SeveralInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	using Query = D2RL::ServiceQueryResult;
	const D2RL::LifecycleService*        lifecycle = nullptr;
	D2RL::Lifecycle::HostPlayerListener  joined {};
	D2RL::Lifecycle::ListenerHandle      handle = 0;
	joined.structSize = D2RL::Lifecycle::HostPlayerListenerSize;
	joined.events     = D2RL::Lifecycle::HostEventBit(D2RL::Lifecycle::HostEventKind::PlayerJoined);
	joined.callback   = OnHostPlayer;
	if (Threads == nullptr || Units == nullptr || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativeUnitFieldEnd)
		|| context->QueryService(&Wire) != Query::Success || !D2RL::HasNetworkServiceField(Wire, D2RL::NetworkServiceWrapServerCommandSetFieldEnd)
		|| context->QueryService(&Stats) != Query::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceReadVitalsFieldEnd)
		|| context->QueryService(&Panels) != Query::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceUnregisterNpcMenuEntryFieldEnd)
		|| context->QueryService(&Mutation) != Query::Success || !D2RL::HasMutationServiceField(Mutation, D2RL::MutationServiceRevertTransactionFieldEnd)
		|| context->QueryService(&lifecycle) != Query::Success || !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRegisterUnitAppearedListenerFieldEnd)
		|| lifecycle->registerHostPlayerListener(context, &joined, &handle) != D2RL::Lifecycle::Result::Success) Mutation = nullptr;
	if (context->QueryService(&Words) != Query::Success || !D2RL::HasLocalizationServiceField(Words, D2RL::LocalizationServiceRequiredSize)) Words = nullptr;
	if (Mutation == nullptr) return;
	SeveralUiRegister(context);
	D2RL::Threads::HostFrameCallbackRegistration frame {};
	D2RL::Threads::CallbackHandle                frameHandle = 0;
	frame.structSize  = D2RL::Threads::HostFrameCallbackRegistrationSize;
	frame.everyFrames = 5;
	frame.callback    = OnHostFrame;
	if (!D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd) || Threads->registerHostFrameCallback(context, &frame, &frameHandle) != D2RL::Threads::Result::Success)
		context->LogInfo("Several mercenaries: the loader took no frame callback, the NPC's menu shows one line to resurrect.");
	const D2RL::InputService* input = nullptr;
	if (context->QueryService(&input) == Query::Success && D2RL::HasInputServiceField(input, D2RL::InputServiceRequiredSize)) {
		D2RL::Input::ActionHandle       key = 0;
		D2RL::Input::ActionRegistration action {};
		action.structSize       = D2RL::Input::ActionRegistrationSize;
		action.logicalId        = "next_mercenary";
		action.displayName      = "Next mercenary";
		action.category         = "Skorbis";
		action.defaultPrimary   = {D2RL::Input::Key::O, D2RL::Input::Modifier::Shift};
		action.defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None};
		action.callback         = OnNextKey;
		if (input->registerAction(context, &action, &key) != D2RL::Input::Result::Success) context->LogInfo("Several mercenaries: the key could not be registered.");
	}
	// Once every plugin is loaded: the UI Bundle checks the first bytes of the client lookup before it calls it, our wrap changes them.
	if (Threads->runOnUiThread(context, [](const D2RL::PluginContext*, void*) noexcept {
		SeveralRefresh();
		try {
			Ctx->LogInfo(SeveralStatus().c_str());
		} catch (...) {
		}
	}, nullptr) != D2RL::Threads::Result::Success) SeveralRefresh();
}

void SeveralRefresh() noexcept {
	try {
		std::lock_guard<std::mutex> guard(Lock);
		const bool want = Wanted();
		const std::string most = CfgText("several_mercenaries", "maximum", "5");
		Most.store(most.empty() || most.size() > 4 || !std::all_of(most.begin(), most.end(), [](char c) { return c >= '0' && c <= '9'; }) ? MostMercs : (std::clamp)(std::atoi(most.c_str()), 1, MostMercs));
		if (want && !Installed && Mutation != nullptr) {
			Problem   = Install();
			Installed = Problem.empty();
			if (Installed) {
				SeveralUiStart(Ctx);
				SeveralMenuStart(Ctx);
			}
		}
		if (!Installed && Mutation != nullptr && CfgBool("bundle", "enabled", true) && CfgBool("gear_keeper", "enabled", true)) SeveralMenuQuestion(Ctx);
		Adding.store(want && Installed);
		In.store(Installed);
		Ready = true;
	} catch (...) {
	}
}

auto SeveralStatus() -> std::string {
	std::lock_guard<std::mutex> guard(Lock);
	const std::string head = "Several mercenaries: ";
	if (Mutation == nullptr) return head + "off - this D2RLoader lacks a service it needs (1.4.2 or newer)";
	if (!Wanted()) return head + "off - switched off in the settings" + (Installed ? ". A hire replaces, the ones you have stay" : "");
	if (!Ready) return head + "starts when all plugins are loaded";
	if (!Installed) return head + "off - " + Problem;
	return head + "on - a hire adds one, up to " + std::to_string(Most.load()) + ". Portraits: " + SeveralUiStatus() + ". NPC menu: " + SeveralMenuStatus() + ". Saving: " + StoreStatus();
}

auto SeveralCommand(const std::string& words) -> bool {
	if (Threads == nullptr) return false;
	if (words == "next") return Threads->runOnUiThread(Ctx, ShowNext, nullptr) == D2RL::Threads::Result::Success;
	if (words == "dismiss") return Threads->runOnUiThread(Ctx, DismissShown, nullptr) == D2RL::Threads::Result::Success;
	if (words == "store") return Threads->runOnGameThread(Ctx, [](const D2RL::PluginContext*, void*) noexcept {
		try {
			StoreDump();
		} catch (...) {
		}
	}, nullptr) == D2RL::Threads::Result::Success;
	if (words == "items") return Threads->runOnGameThread(Ctx, [](const D2RL::PluginContext*, void*) noexcept {
		try {
			KeeperCountItems();
		} catch (...) {
		}
	}, nullptr) == D2RL::Threads::Result::Success;
	return false;
}
