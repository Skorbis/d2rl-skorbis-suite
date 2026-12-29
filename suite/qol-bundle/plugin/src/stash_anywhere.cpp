// Skorbis QoL Bundle - Stash Anywhere: the stash opens and closes with a key (Controls > Skorbis) or a button in the inventory (stash_button.cpp),
// wherever the player is.
//
// The window is the game's own (PanelService::openStockPanel), so every tab, the page grid, the search and the buttons are there. Nothing is moved
// by us: each move is the command the game sends at the chest, and the host does it as at the chest. Only one thing is different away from the chest:
// the host asks "is a stash chest within 50 steps?" for every place in the stash. Two places in the game ask that (D2R 3.4.95032):
//   0x474700  may this place be used? (inventory change, place, force) -> yes / no. All item moves of the stash go through it, the own and the
//             shared pages. WRAPPED: for a command of the player who opened the stash here, a place on the stash page counts as near. Every other
//             check of the game stays: a dead player, a page that does not exist, an item that is not there.
//   0x4BA580  gold in and out (command 0x27): it looks for the chest itself, in the middle of the function. The command is taken before it
//             (NetworkService::wrapClientCommandSet) and done here with the same checks and the same steps: the page belongs to the player (0x4F6130),
//             both numbers are what the player saw, the limits; then the two stats, and the new gold of a shared page is sent to the player (0x47DFD0).
// "Opened here" ends when the window closes (the window of a cube that lies in the stash belongs to it), with two seconds more for the commands on their way. A move after that is refused by the host as far away
// from the chest: the item stays where it was. The host keeps no "open stash", so nothing can be left in between: an item is always in one place.
// "Only the Chronicle tab" (its own switch): the window of our key or button shows that tab of the UI Bundle alone, and Chronicle items only go in.
// The tab, its grey neighbours and the refusals on the screen are the UI Bundle's (service "chronicle-only", chronicle_only_api.h). The host has two locks:
//   far from a chest nothing counts as near but the Chronicle tab's own move, so the game itself refuses the rest;
//   near a real chest the game would say yes, so for every command of this player a place on the stash page is refused here with the game's own "no",
//   and the commands that are about the stash alone (shared pages, stacks, gold) do not even reach the game.
// Using the real chest ends the mode at once: there everything is as always. No UI Bundle or no Chronicle tab = the stash does not open.
// The way with a remote session and what the host checks: RuffnecKk's Remote Stash (MIT, licenses/LICENSE-RuffnecKk-D2RLoader-Suite.txt).

#include "qol.h"
#include "chronicle_only_api.h"
#include "game_call.h"
#include "screen_notice.h"
#include "settings_model.h"

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/mutations.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/world.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

namespace {

namespace CC  = D2RL::ClientCommands;
namespace Inv = D2RL::Inventory;
namespace Net = D2RL::Network;
namespace Tip = D2RL::SharedEvents;
using P       = D2RL::Panels::StockPanel;
using Unit    = D2RL::Native::Unit;
using Game    = D2RL::Native::Game;

constexpr const char*   Sect      = "stash_anywhere";
constexpr std::uint32_t StatGold  = 14, StatBank = 15;
constexpr int           StashPage = 4;
constexpr std::uint32_t ChestClass = 0x10B;   // Objects.txt: the stash chest

// ---- the game's functions ------------------------------------------------------------------------------------------------------------------------
constexpr std::uint64_t PlaceRva = 0x474700, FarRva = 0x4747BC, UnitRva = 0x48FE80, SharedRva = 0x4F6130, ClientRva = 0x48FDE0, SendRva = 0x47DFD0;
constexpr std::uint8_t PlaceBytes[] {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x41, 0x0F, 0xB6, 0xF0, 0x48, 0x8B, 0x09, 0x48, 0x8B, 0xFA};
// cmp eax (page), 4 / jne no / test sil (force) / jne yes / cmp [change + 0x20] (a chest is near), sil / je no
constexpr std::uint8_t FarBytes[] {0x83, 0xF8, 0x04, 0x0F, 0x85, 0x76, 0xFF, 0xFF, 0xFF, 0x40, 0x84, 0xF6, 0x75, 0x0A, 0x40, 0x38, 0x73, 0x20, 0x0F, 0x84};
constexpr std::uint8_t UnitBytes[] {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41, 0x8B, 0xD8, 0x8B, 0xF2, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xC9, 0x75, 0x13};
constexpr std::uint8_t SharedBytes[] {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41, 0x8B, 0xF1, 0x49, 0x8B, 0xF8, 0x48, 0x8B, 0xEA, 0x4D, 0x85, 0xC0,
	0x0F, 0x84, 0xC2, 0x00, 0x00, 0x00, 0xBA, 0xBA, 0x00, 0x00, 0x00};
constexpr std::uint8_t ClientBytes[] {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9, 0x74, 0x1E, 0xE8, 0xDD, 0xBB, 0xEB, 0xFF, 0x85, 0xC0, 0x75, 0x15};
constexpr std::uint8_t SendBytes[] {0x40, 0x57, 0x48, 0x83, 0xEC, 0x70, 0x48, 0x8B, 0x05, 0xEB, 0xD2, 0x54, 0x02, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x44, 0x24, 0x60, 0x8B, 0x84, 0x24, 0xA0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xF9, 0x89, 0x44, 0x24, 0x59};

using PlaceFn  = char(__fastcall*)(void* change, const int* place, char force);          // place: 0 = in a grid, page, cell, ...
using UnitFn   = Unit*(__fastcall*)(Game* game, int type, std::uint32_t id);
using SharedFn = std::uint32_t(__fastcall*)(Game* game, Unit* player, Unit* page, int what, char deposit);   // 0 = may be used
using ClientFn = void*(__fastcall*)(Unit* player);
using SendFn   = void(__fastcall*)(void* client, std::uint8_t command, std::uint32_t unit, std::uint16_t stat, std::uint32_t value, std::uint16_t layer);

const D2RL::PluginContext*      Ctx       = nullptr;
const D2RL::InventoryService*   Inventory = nullptr;
const D2RL::UnitService*        Units     = nullptr;
const D2RL::StatService*        Stats     = nullptr;
const D2RL::NetworkService*     Network   = nullptr;
const D2RL::MutationService*    Mut       = nullptr;
const D2RL::InputService*       Input     = nullptr;
const D2RL::SharedEventService* Events    = nullptr;
const D2RL::LocalizationService* Words    = nullptr;
const D2RL::ChatCommandService* Chat      = nullptr;   // null = the answers are only in the log
D2RL::Input::ActionHandle       Action    = D2RL::Input::InvalidHandle;

const char*      NotReady = "not started";   // nullptr = the loader has everything
std::mutex       WhyLock;
std::string      GoldOff;                    // under WhyLock: why gold is refused away from the chest, "" = it works
std::atomic_bool On {false}, Gold {false};
std::atomic_int  Wrapped {0};                // 0 = not tried, 1 = on, -1 = refused
D2RL::Mutations::TransactionHandle Transaction = D2RL::Mutations::InvalidTransactionHandle;
std::atomic<PlaceFn> Next {nullptr};

// ---- opened here? -----------------------------------------------------------------------------------------------------------------------------------
std::atomic_bool           Open {false};     // set by the UI thread, read by the host
std::atomic<std::uint64_t> Until {0};        // after closing: this long for commands on their way
std::atomic<int>           Passed {0}, GoldMoves {0};   // for the log and "skqol stash"
struct Session { std::uint64_t game = 0; std::uint32_t level = 0; bool closeInventory = false; std::uint64_t at = 0; bool seen = false; std::uint64_t gone = 0; std::uint64_t wrongTab = 0; std::uint64_t tried = 0; bool told = false; } Mine;   // UI thread
std::atomic_bool           Strict {false};   // only the Chronicle tab: decided when the stash opens, counts as long as Open, and for the commands on their way
std::atomic<int>           Kept {0};         // what the host refused because of it
std::atomic<const SkChronicleOnly::Table*> Tab {nullptr};   // the UI Bundle's service
const D2RL::PluginCommunicationService*    Comm = nullptr;
const D2RL::WorldService*                  World = nullptr;

auto Active() noexcept -> bool { return (On.load() || Strict.load()) && (Open.load() || NowMs() < Until.load()); }   // Strict: switched off while it is open, the locks stay until it is closed
void Log(const std::string& text) { Ctx->LogInfo(("Stash Anywhere: " + text).c_str()); }
void Tell(const std::string& text) {   // UI thread
	Log(text);
	if (Chat != nullptr) (void)Chat->postLocalLine(Ctx, text.c_str());
}
void Show(const std::string& text) {   // UI thread, while the stash lies over the chat
	if (!SkNotice::Show(text)) {
		Tell(text);
		return;
	}
	Log(text);
	const std::lock_guard<std::mutex> guard(SkNotice::Lock);
	SkNotice::Shown.anchored = false;   // at the top, not at the Identify button
}

// ---- the host (game thread) ---------------------------------------------------------------------------------------------------------------------------
thread_local int Ours = 0;   // a command of the player who opened the stash here is being done
thread_local int Shut = 0;   // the same, but only the Chronicle tab is open: no place in the stash for it

auto __fastcall Place(void* change, const int* place, char force) noexcept -> char {
	PlaceFn next = Next.load(std::memory_order_acquire);
	for (const std::uint64_t start = NowMs(); next == nullptr && NowMs() - start < 200; next = Next.load(std::memory_order_acquire)) std::this_thread::yield();   // the moment between commit and the pointer
	if (next == nullptr) return 0;   // = "not there": nothing is moved
	// forced = the game does not ask, it puts something back: that always goes through
	if (force == 0 && place != nullptr && place[0] == 0 && place[1] == StashPage) {
		if (Shut > 0) {
			Kept.fetch_add(1);
			return 0;   // the answer of the game when no chest is near
		}
		const SkChronicleOnly::Table* const tab = Tab.load();
		if (Ours > 0 || (Active() && tab != nullptr && tab->moving())) {   // the Chronicle tab moves items without a command
			Passed.fetch_add(1);
			return next(change, place, 1);
		}
	}
	return next(change, place, force);
}

struct GoldJob { CC::BankGoldCommand command; std::uint32_t player; Inv::GoldLimits limits; std::string text; bool broken; };

auto Read(Unit* unit, std::uint32_t stat, std::int32_t& value) -> bool { return Stats->readUnitStat(Ctx, unit, stat, 0, D2RL::Stats::ValueKind::Base, &value) == D2RL::Stats::Result::Success; }
auto Write(Unit* unit, std::uint32_t stat, std::int32_t value) -> bool {   // what counts is what is there afterwards
	(void)Stats->setUnitStat(Ctx, unit, stat, 0, value);
	std::int32_t now = -1;
	return Read(unit, stat, now) && now == value;
}

void __cdecl MoveGold(const D2RL::PluginContext*, Game* game, Unit* player, void* userData) noexcept {
	GoldJob& job = *static_cast<GoldJob*>(userData);
	try {
		const auto fn = [](std::uint64_t rva) { return Ctx->exeBase + rva; };
		const CC::BankGoldCommand& c = job.command;
		const bool          deposit = c.amount > 0x7FFFFFFFU;
		const std::uint32_t amount  = (deposit ? ~c.amount : c.amount) + 1;
		if (amount == 0 || amount > 0x7FFFFFFFU) { job.text = "bad amount"; return; }
		const bool shared = c.stashId != job.player;
		Unit* bank = player;
		if (shared) {
			bank = reinterpret_cast<UnitFn>(fn(UnitRva))(game, 0, c.stashId);
			if (bank == nullptr || reinterpret_cast<SharedFn>(fn(SharedRva))(game, player, bank, StashPage, deposit ? 1 : 0) != 0) { job.text = "this page takes no gold"; return; }
		}
		std::int32_t carried = 0, banked = 0;
		if (!Read(player, StatGold, carried) || !Read(bank, StatBank, banked)) { job.text = "the gold could not be read"; return; }
		if (static_cast<std::uint32_t>(carried) != c.carriedGold || static_cast<std::uint32_t>(banked) != c.bankGold) { job.text = "the numbers changed meanwhile"; return; }
		const std::int64_t n = amount, limit = shared ? job.limits.sharedStashTab : job.limits.personalStash;
		if (deposit ? carried < n || banked + n > limit : banked < n || carried + n > job.limits.carried) { job.text = "not enough gold or not enough room"; return; }
		const auto newCarried = static_cast<std::int32_t>(deposit ? carried - n : carried + n), newBanked = static_cast<std::int32_t>(deposit ? banked + n : banked - n);
		// first take, then give; no gold comes from nothing
		Unit* const         from = deposit ? player : bank;
		Unit* const         to   = deposit ? bank : player;
		const std::uint32_t fromStat = deposit ? StatGold : StatBank, toStat = deposit ? StatBank : StatGold;
		if (!Write(from, fromStat, deposit ? newCarried : newBanked) || !Write(to, toStat, deposit ? newBanked : newCarried)) {
			// back: what was given first. If that does not go back, nothing is given back on the other side, or there would be gold twice
			const bool toBack = Write(to, toStat, deposit ? banked : carried), fromBack = toBack && Write(from, fromStat, deposit ? carried : banked);
			job.broken = !toBack || !fromBack;
			job.text   = "the loader refused the change, everything is as before";
			if (job.broken) {
				std::int32_t nowCarried = -1, nowBanked = -1;
				(void)Read(player, StatGold, nowCarried);
				(void)Read(bank, StatBank, nowBanked);
				job.text = std::string("GOLD: a change of ") + std::to_string(amount) + (deposit ? " into the " : " out of the ") + (shared ? "shared stash" : "own stash") + " could not be taken back. Before: carried "
					+ std::to_string(carried) + ", stash " + std::to_string(banked) + "; now: carried " + std::to_string(nowCarried) + ", stash " + std::to_string(nowBanked);
			}
		} else {
			GoldMoves.fetch_add(1);
			job.text = std::to_string(amount) + (deposit ? " gold into the " : " gold out of the ") + (shared ? "shared stash" : "own stash");
		}
		if (shared) {   // the gold of a shared page is not sent by itself
			std::int32_t now = 0;
			void* const client = reinterpret_cast<ClientFn>(fn(ClientRva))(player);
			if (client != nullptr && Read(bank, StatBank, now)) reinterpret_cast<SendFn>(fn(SendRva))(client, 0x20, c.stashId, static_cast<std::uint16_t>(StatBank), static_cast<std::uint32_t>(now), 0);
		}
	} catch (...) {
		job.text = "internal error";
	}
}

void __cdecl TellGold(const D2RL::PluginContext*, void*) noexcept {   // UI thread
	try {
		Tell("Stash Anywhere: a gold change went wrong. Compare your gold, the log has the numbers.");
	} catch (...) {
	}
}

// The gold command while the stash is open here. true = dealt with.
auto DoGold(const Net::ClientCommandRequest& request, D2RL::UnitHandle player) -> bool {
	if (!Gold.load() || request.size != CC::BankGoldCommandSize) return false;
	GoldJob job {};
	std::memcpy(&job.command, request.bytes, sizeof(job.command));
	D2RL::Units::UnitInfo info {};
	info.structSize = D2RL::Units::UnitInfoSize;
	job.limits.structSize = Inv::GoldLimitsSize;
	if (Units->getUnitInfo(Ctx, player, &info) != D2RL::Units::Result::Success || (info.flags & D2RL::Units::UnitDeadOrDying) != 0
		|| Inventory->getGoldLimits(Ctx, player, &job.limits) != Inv::Result::Success) return false;
	job.player = info.identity.id;
	if (Units->withNativePlayer(Ctx, request.player, MoveGold, &job) != D2RL::Units::Result::Success && job.text.empty()) return false;
	Log(job.text + ".");
	if (job.broken) (void)Threads->runOnUiThread(Ctx, TellGold, nullptr);
	return true;
}

// ---- only the Chronicle tab ----
// commands that are about the stash and nothing else
auto StashOnly(std::uint32_t opcode) noexcept -> bool {
	return opcode == CC::SwapItemSharedStashOpcode || opcode == CC::InsertSharedStashItemOpcode || opcode == CC::RemoveSharedStashItemOpcode
		|| opcode == CC::GridSharedStashTransactionOpcode || opcode == CC::AdvancedStashItemOpcode || opcode == CC::BankGoldOpcode;
}
// the item in the hand that the Chronicle tab sent to this very cell
auto ChronicleHand(const Net::ClientCommandRequest& request) noexcept -> bool {
	const SkChronicleOnly::Table* const tab = Tab.load();
	if (tab == nullptr || request.opcode != CC::InsertSharedStashItemOpcode || request.size != CC::SharedStashItemCommandSize) return false;
	CC::SharedStashItemCommand c {};
	std::memcpy(&c, request.bytes, sizeof(c));
	return tab->hand(c.itemId, c.cell);
}
void __cdecl TellNoGold(const D2RL::PluginContext*, void*) noexcept {   // UI thread
	try {
		Show("Gold goes in and out at your stash chest.");
	} catch (...) {
	}
}
// Host, a moment after a refused command: the client gets its items again as the host has them.
void __cdecl ShowItems(const D2RL::PluginContext*, void*) noexcept {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (Inventory->getLocalPlayer(Ctx, &player) == Inv::Result::Success) (void)Inventory->resendInventory(Ctx, player);
}
void Refuse(std::uint32_t opcode) {
	if (Kept.fetch_add(1) < 20) Log("command " + std::to_string(opcode) + " refused: only the Chronicle tab is open.");
	if (opcode == CC::BankGoldOpcode) (void)Threads->runOnUiThread(Ctx, TellNoGold, nullptr);
	else (void)Threads->runOnGameThread(Ctx, ShowItems, nullptr);
}

auto __cdecl OnCommand(const D2RL::PluginContext*, const Net::ClientCommandRequest* request, void*) noexcept -> Net::ClientCommandOutcome {
	using Outcome = Net::ClientCommandOutcome;
	if (request == nullptr || !Active()) return Outcome::PassThrough;
	const bool strict = Strict.load();
	bool       ours   = true;
	try {
		D2RL::PlayerHandle local = D2RL::InvalidPlayerHandle;
		D2RL::UnitHandle   mine = D2RL::InvalidUnitHandle, sender = D2RL::InvalidUnitHandle;
		const bool known = Inventory->getLocalPlayer(Ctx, &local) == Inv::Result::Success && Units->handleFromPlayer(Ctx, local, &mine) == D2RL::Units::Result::Success
			&& Units->handleFromPlayer(Ctx, request->player, &sender) == D2RL::Units::Result::Success;
		if (known ? mine != sender : !strict) return Outcome::PassThrough;   // a guest: as always
		if (strict) {   // nobody knows who sent it: it is held back like the player's own
			if (static bool told = false; !known && !told) {
				told = true;
				Log("a command came whose player could not be read, the stash stays shut for it.");
			}
			ours = ChronicleHand(*request);
			if (!ours && !Open.load()) return Outcome::PassThrough;   // the window is closed: the game asks for the chest itself
			if (!ours && StashOnly(request->opcode)) {
				Refuse(request->opcode);
				return Outcome::Rejected;
			}
		} else if (request->opcode == CC::BankGoldOpcode && DoGold(*request, sender)) return Outcome::Done;
	} catch (...) {
		return strict && Open.load() ? Outcome::Rejected : Outcome::PassThrough;
	}
	int& depth = ours ? Ours : Shut;
	++depth;
	(void)request->callNext(request);
	--depth;
	return Outcome::PassThrough;   // with the result of callNext
}

// The player uses the real chest (game thread): from now on it is the whole stash. Our window may still be open, the chest opens the same one.
auto __cdecl OnOperate(const D2RL::PluginContext*, const D2RL::World::ObjectOperateEvent* event, D2RL::World::OperationEdit*, void*) noexcept -> D2RL::World::Result {
	using R = D2RL::World::Result;
	if (event == nullptr || !Strict.load() || !Active()) return R::Success;
	D2RL::World::ObjectInfo object {};
	object.structSize = D2RL::World::ObjectInfoSize;
	D2RL::PlayerHandle local = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle   mine  = D2RL::InvalidUnitHandle;
	if (World->getObjectInfo(Ctx, event->object, &object) != R::Success || object.classId != ChestClass || Inventory->getLocalPlayer(Ctx, &local) != Inv::Result::Success
		|| Units->handleFromPlayer(Ctx, local, &mine) != D2RL::Units::Result::Success || mine != event->player) return R::Success;
	Open.store(false);
	Until.store(0);
	Strict.store(false);
	if (const auto* const tab = Tab.load(); tab != nullptr) tab->only(false);
	ButtonRefresh();           // Deposit works again
	AutoDepositWholeStash();   // the stash "opens" only now
	Ctx->LogInfo("Stash Anywhere: the real chest is used, every tab is open again.");
	return R::Success;
}

// ---- open and close (UI thread) --------------------------------------------------------------------------------------------------------------------------

auto Ui(D2RL::Panels::UiState& state) -> bool {
	state = {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success;
}
auto Shown(const D2RL::Panels::UiState& state, P panel) -> bool { return (state.openStockPanels & (1ULL << static_cast<std::uint32_t>(panel))) != 0; }

void End() noexcept {
	if (!Open.exchange(false)) return;
	Until.store(NowMs() + 2000);
	if (const auto* const tab = Tab.load(); Strict.load() && tab != nullptr) tab->only(false);
}

// ---- only the Chronicle tab: the service of the UI Bundle ----
void FindTab() {   // every plugin is loaded by the first call
	if (Tab.load() != nullptr || Comm == nullptr) return;
	D2RL::PluginCommunication::AcquireServiceRequest rq {};
	rq.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	rq.providerPluginId = SkChronicleOnly::ProviderId;
	rq.name             = SkChronicleOnly::ServiceName;
	rq.minimumVersion   = SkChronicleOnly::Version;
	rq.minimumTableSize = sizeof(SkChronicleOnly::Table);
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (Comm->acquireService(Ctx, &rq, &got) == D2RL::PluginCommunication::Result::Success && got.table != nullptr) Tab.store(static_cast<const SkChronicleOnly::Table*>(got.table));
}
auto OnlyWanted() -> bool { return CfgBool(Sect, "chronicle_only", false); }
auto TabReason(std::int32_t state) -> const char* {   // nullptr = nothing against it
	switch (state) {
	case SkChronicleOnly::Usable: case SkChronicleOnly::NotSeen: return nullptr;
	case SkChronicleOnly::ModuleOff: return "the Chronicle Tab is off in Options > Extensions";
	case SkChronicleOnly::NoTab:     return "the D2RMM option \"Chronicle tab\" is off";
	case SkChronicleOnly::OldMod:    return "parts of it are missing, install the D2RMM data mod again";
	default:                         return "the Chronicle Tab does not work with this D2RLoader";
	}
}
// why the Chronicle tab can not be opened alone, nullptr = it can (or nobody knows yet: the game has not built the stash window)
auto TabOff() -> const char* {
	FindTab();
	const SkChronicleOnly::Table* const tab = Tab.load();
	if (tab == nullptr) return "needs the Skorbis UI Bundle with its Chronicle Tab";
	if (World == nullptr) return "needs D2RLoader 1.4.2 or newer";
	return TabReason(tab->state());
}
auto HandFull() -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle   item   = D2RL::InvalidItemHandle;
	return Inventory->getLocalPlayer(Ctx, &player) == Inv::Result::Success && Inventory->getCursorItem(Ctx, player, &item) == Inv::Result::Success;
}

// nullptr = may open; tell = the player should read it
auto Blocker(bool console, bool& tell) -> const char* {
	tell = false;
	D2RL::Panels::UiState state {};
	if (!Ui(state) || state.mode != D2RL::Panels::UiMode::Game) return "not in a game";
	if (const char* why = DepositBlocker(console); why != nullptr) return why;
	for (const P panel : {P::Vendor, P::Trade, P::Imbue, P::ScrollOfInifuss}) if (Shown(state, panel)) return "a trade window is open";
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::UnitInfo info {};
	info.structSize = D2RL::Units::UnitInfoSize;
	if (Units->getSessionInfo(Ctx, &session) != D2RL::Units::Result::Success || Units->getLocalPlayer(Ctx, &player) != D2RL::Units::Result::Success
		|| Units->getUnitInfo(Ctx, player, &info) != D2RL::Units::Result::Success) return "no player";
	if ((info.flags & D2RL::Units::UnitDeadOrDying) != 0) return "you are dead";
	tell = true;
	if (session.role != D2RL::Units::SessionRole::SinglePlayer && session.role != D2RL::Units::SessionRole::MultiplayerHost) return "it works only in your own game, not as a guest";
	Mine = {session.generation, info.levelId, Open.load() ? Mine.closeInventory : !Shown(state, P::PlayerInventory), NowMs()};
	return nullptr;
}

// The game closes the inventory together with the stash. keep = it was open before, or the player clicked in it: then it comes back (OnUpdate).
std::uint64_t Reopen = 0;   // UI thread; since when, 0 = nothing to do

// An item in the hand is no reason: the game closes the window and the item stays on the pointer (seen in the game, 3.4.95032).
// false = the game keeps it open, for whatever reason. Then everything stays as it is, the mode "Only the Chronicle tab" and its locks
// too: a stash on the screen must never become the whole one that way.
auto CloseStash(const char* why, bool keep = false, bool quiet = false) -> bool {
	if (Panels->closeStockPanel(Ctx, P::Stash) != D2RL::Panels::Result::Success) {   // Success = it is closed now; the UI state is a moment behind, so it is not asked
		if (!quiet) Show(HandFull() ? "Put the item in your hand down first." : "The game does not close the stash right now.");
		return false;
	}
	Reopen = keep ? NowMs() : 0;
	if (!keep && Open.load() && Mine.closeInventory) (void)Panels->closeStockPanel(Ctx, P::PlayerInventory);
	End();
	Log(std::string("closed (") + why + ").");
	return true;
}
// From OnUpdate: tried again until it works, twice a second, said once.
auto CloseByItself(const char* why, bool cube = false) -> bool {
	if (NowMs() - Mine.tried < 500) return false;
	Mine.tried = NowMs();
	if (cube && Panels->closeStockPanel(Ctx, P::HoradricCube) != D2RL::Panels::Result::Success) return false;
	const bool closed = CloseStash(why, false, Mine.told);
	Mine.told = true;
	return closed;
}

auto InstallWrap() -> bool;

// ---- a click on the real chest while our stash is open: the game does nothing then, its stash is on the screen already. So ours closes, and the click
// is done again as soon as the window is gone: the character walks to the chest and opens it, whole. Should that fail, the next click opens it.
struct { D2RL::Lifecycle::UnitIdentity chest {}; std::uint64_t game = 0, at = 0; std::uint32_t run = 0; } Again;   // UI thread
void __cdecl ClickAgain(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::uint64_t         game = 0;
		D2RL::Panels::UiState state {};
		if (Again.at == 0 || Open.load() || !GameNumber(game) || game != Again.game || !Ui(state)) return;
		if (Shown(state, P::Stash)) {   // it is gone a moment later
			if (NowMs() - Again.at < 1000 && Threads->runOnUiThreadAfter(Ctx, 50, ClickAgain, nullptr) == D2RL::Threads::Result::Success) return;
			Log("the window did not go, so the chest is not clicked again.");
			return;
		}
		D2RL::Input::WorldActionRequest request {};
		request.structSize = D2RL::Input::WorldActionRequestSize;
		request.flags      = Again.run;
		request.button     = D2RL::Input::WorldActionButton::Left;
		const bool done = Units->handleFromIdentity(Ctx, &Again.chest, &request.target) == D2RL::Units::Result::Success && Input->startWorldAction(Ctx, &request) == D2RL::Input::Result::Success;
		Log(done ? "the real chest is clicked again." : "the real chest could not be clicked again, the next click opens it.");
	} catch (...) {
	}
}
void __cdecl OnWorldClick(const D2RL::PluginContext*, D2RL::Input::WorldActionEvent* event, void*) noexcept {
	using namespace D2RL::Input;
	if (event == nullptr || !Open.load() || event->phase != WorldActionPhase::Press || event->button != WorldActionButton::Left || event->decision != WorldActionDecision::Native
		|| (event->flags & static_cast<std::uint32_t>(WorldActionEventFlags::HasTarget)) == 0 || event->target.identity.type != D2RL::Lifecycle::UnitType::Object
		|| event->target.identity.classId != ChestClass) return;
	try {
		std::uint64_t         game = 0;
		D2RL::Panels::UiState state {};
		if (HandFull() || !GameNumber(game) || !Ui(state) || !Shown(state, P::Stash) || !CloseStash("the real chest was clicked", false, true)) return;
		event->decision = WorldActionDecision::Skip;
		Again = {event->target.identity, game, NowMs(), event->actionFlags & static_cast<std::uint32_t>(WorldActionFlags::Run)};
		(void)Threads->runOnUiThreadAfter(Ctx, 50, ClickAgain, nullptr);
	} catch (...) {
	}
}

// ---- the line "Ctrl + Left Click to Move to Stack Tab" under an item: not true while only the Chronicle tab is open ----
void __cdecl OnFooter(const D2RL::PluginContext*, Tip::ItemTooltipEditEvent* event, void*) noexcept {
	if (event == nullptr || event->part != Tip::ItemTooltipEditPart::ActionFooter || event->text == nullptr || !StashChronicleOnly()) return;
	try {
		static std::uint64_t asked = 0;   // the words are read once for each opening: the player can change the language
		static std::string   words;
		if (asked != Mine.at) {
			asked = Mine.at;
			char text[256] {};
			words.clear();
			if (Words->getStringByKey(Ctx, "d2r:InventoryItemTooltipAppenderMoveAdvStash", text, sizeof(text), nullptr) == D2RL::Localization::Result::Success) words = text;
			if (const auto key = words.find("%s"); key != std::string::npos) words = key > words.size() - key - 2 ? words.substr(0, key) : words.substr(key + 2);   // the longer part beside the key
		}
		if (words.size() < 4) return;
		const std::string all(event->text, event->length);
		std::string       left;
		for (std::size_t from = 0; from <= all.size();) {
			const std::size_t end  = (std::min)(all.find('\n', from), all.size());
			const std::string line = all.substr(from, end - from);
			if (line.find(words) == std::string::npos) left += (left.empty() ? "" : "\n") + line;
			from = end + 1;
		}
		if (left.size() == all.size()) return;
		if (left.empty()) event->remove = 1;
		else if (left.size() < event->replacementCapacity) {
			std::memcpy(event->replacement, left.c_str(), left.size() + 1);
			event->replacementLength = static_cast<std::uint32_t>(left.size());
		}
	} catch (...) {
	}
}

void NoTab(const char* why) { Tell(std::string("Stash Anywhere shows only the Chronicle tab, and that does not open: ") + why + "."); }

void Toggle(const char* source) {
	if (!On.load()) return;
	D2RL::Panels::UiState state {};
	if (Ui(state) && Shown(state, P::Stash)) {
		if (DepositBlocker(std::strcmp(source, "console") == 0) == nullptr) (void)CloseStash(source, Shown(state, P::PlayerInventory) && (std::strcmp(source, "button") == 0 || (Open.load() && !Mine.closeInventory)));
		return;
	}
	bool tell = false;
	const char* why = Blocker(std::strcmp(source, "console") == 0, tell);
	if (why == nullptr && !InstallWrap()) {
		tell = true;
		why  = "this game version or another plugin does not let it work here";
	}
	const bool only = OnlyWanted();   // counts until this stash is closed
	if (why == nullptr && only && (why = TabOff()) != nullptr) {   // never the whole stash instead
		NoTab(why);
		return;
	}
	if (why == nullptr && only && HandFull() && Tab.load()->state() == SkChronicleOnly::NotSeen) {   // should the tab not be there, the stash is closed again at once: better without an item on the way
		Tell("Stash Anywhere: put the item in your hand down first.");
		return;
	}
	if (why != nullptr) {
		if (tell) Tell(std::string("Stash Anywhere: ") + why + ".");
		else Log(std::string("(") + source + ") refused - " + why + ".");
		return;
	}
	if (Shown(state, P::HoradricCube)) (void)Panels->closeStockPanel(Ctx, P::HoradricCube);   // as at the chest
	Passed.store(0);
	Kept.store(0);
	Strict.store(only);
	if (only) Tab.load()->only(true);
	Open.store(true);   // before the window: no command may come too early
	const auto r = Panels->openStockPanel(Ctx, P::Stash);
	if (r != D2RL::Panels::Result::Success) {
		End();
		Until.store(0);
		Tell("Stash Anywhere: the game does not open the stash right now.");
		Log("openStockPanel answered " + std::to_string(static_cast<unsigned>(r)) + ".");
		return;
	}
	Log(std::string("opened (") + source + "), area " + std::to_string(Mine.level) + (only ? ", only the Chronicle tab." : "."));
	if (!only) return;
	if (const char* const off = TabReason(Tab.load()->opened()); off != nullptr && CloseByItself("no Chronicle tab")) NoTab(off);   // before anything is drawn
}

void __cdecl ToggleOnUi(const D2RL::PluginContext*, void* userData) noexcept {
	try {
		Toggle(static_cast<const char*>(userData));
	} catch (...) {
		End();
		Ctx->LogInfo("Stash Anywhere: stopped by an internal error.");
	}
}

// While it is open: the window was closed in any way, the player died, another area, another game.
void __cdecl OnUpdate(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	if (event == nullptr) return;
	if (Reopen != 0) {
		D2RL::Panels::UiState state {};
		const bool            read = (event->flags & D2RL::Threads::ClientUpdateInGame) != 0 && Ui(state);
		if (!read || Shown(state, P::Stash) || Shown(state, P::PlayerInventory)) {   // the windows close a moment later
			if (!read || NowMs() - Reopen > 600) Reopen = 0;
		} else {
			Reopen = 0;
			(void)Panels->openStockPanel(Ctx, P::PlayerInventory);
		}
	}
	if (!Open.load()) return;
	try {
		if ((event->flags & D2RL::Threads::ClientUpdateInGame) == 0 || event->generation != Mine.game) {
			End();
			Until.store(0);
			return;
		}
		D2RL::Panels::UiState state {};
		if (!Ui(state)) return;
		const bool only = Strict.load();
		if (Shown(state, P::Stash) && !Mine.seen) {   // the state is renewed once per update: the window can come a moment later
			Mine.seen = true;
			if (!Shown(state, P::PlayerInventory)) (void)Panels->openStockPanel(Ctx, P::PlayerInventory);
		}
		// A cube that lies in the stash is opened from there: the stash window closes, the cube's opens. The host still has to find that cube in the
		// stash for every change, so this goes on while its window is there; a moment without any window is the change between the two.
		// (Only the Chronicle tab: no cube is opened from there.)
		const bool cube = !only && Mine.seen && !Shown(state, P::Stash) && Shown(state, P::HoradricCube);
		if (Shown(state, P::Stash) || cube) Mine.gone = 0;
		else {
			if (Mine.gone == 0) Mine.gone = NowMs();
			if (Mine.seen ? NowMs() - Mine.gone > 300 : NowMs() - Mine.at > 1000) {
				End();
				Log("closed, " + std::to_string(Passed.load()) + " places of the stash used.");
			}
			return;
		}
		if (only) {   // the Chronicle tab went away, or it never came: then there is no stash at all
			const char*                         off = TabOff();
			const SkChronicleOnly::Table* const tab = Tab.load();
			if (tab != nullptr && tab->shown()) Mine.wrongTab = 0;
			else if (Mine.wrongTab == 0) Mine.wrongTab = NowMs();
			if (off == nullptr && Mine.wrongTab != 0 && NowMs() - Mine.wrongTab > 1500) off = "the game did not open that tab";
			if (off != nullptr) {
				if (CloseByItself("no Chronicle tab")) NoTab(off);
				return;
			}
		}
		D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
		D2RL::Units::UnitInfo info {};
		info.structSize = D2RL::Units::UnitInfoSize;
		if (Units->getLocalPlayer(Ctx, &player) != D2RL::Units::Result::Success || Units->getUnitInfo(Ctx, player, &info) != D2RL::Units::Result::Success) return;
		const char* const why = (info.flags & D2RL::Units::UnitDeadOrDying) != 0 ? "dead" : info.levelId != 0 && info.levelId != Mine.level ? "another area" : nullptr;
		if (why == nullptr) return;
		(void)CloseByItself(why, cube);
	} catch (...) {
	}
}

auto __cdecl OnAction(const D2RL::PluginContext*, const D2RL::Input::ActionEvent* event, void*) noexcept -> D2RL::Input::ActionResult {
	if (event == nullptr || event->action != Action || event->kind != D2RL::Input::ActionEventKind::Pressed) return D2RL::Input::ActionResult::Ignored;
	return StashAnywhereRequest("hotkey") ? D2RL::Input::ActionResult::Handled : D2RL::Input::ActionResult::Ignored;
}

// ---- start --------------------------------------------------------------------------------------------------------------------------------------------

void SetGoldOff(const std::string& why) {
	const std::lock_guard<std::mutex> guard(WhyLock);
	GoldOff = why;
}

// The wrap, once: when the feature is on for the first time.
auto InstallWrap() -> bool {
	if (Wrapped.load() != 0) return Wrapped.load() > 0;
	using namespace D2RL::Mutations;
	Wrapped.store(-1);
	if (!Ctx->CheckExpectedBytes(FarRva, FarBytes, sizeof(FarBytes)) || !SkCall::May(Ctx, PlaceRva, PlaceBytes)) {
		Log("off - the game code is different.");
		return false;
	}
	if (Mut->beginTransaction(Ctx, &Transaction) != Result::Success) return false;
	const FunctionWrapRequest request {.structSize = FunctionWrapRequestSize, .flags = 0, .priority = 0, .reserved = 0, .functionRva = PlaceRva, .expectedRevision = 0, .reserved2 = 0,
		.wrapper = reinterpret_cast<void*>(Place)};
	OperationHandle one = 0;
	void* next = nullptr;
	CommitResult done {};
	done.structSize = CommitResultSize;
	if (Mut->stageFunctionWrap(Ctx, Transaction, &request, &one) != Result::Success || Mut->commit(Ctx, Transaction, &done) != Result::Success) {
		(void)Mut->cancelTransaction(Ctx, Transaction);
		Transaction = InvalidTransactionHandle;
		Log("off - the loader refused the wrap.");
		return false;
	}
	if (Mut->getFunctionWrapNext(Ctx, Transaction, one, &next) != Result::Success || next == nullptr) {
		(void)Mut->revertTransaction(Ctx, Transaction);
		Transaction = InvalidTransactionHandle;
		Log("off - the loader gave no way back to the game's function.");
		return false;
	}
	Next.store(reinterpret_cast<PlaceFn>(next), std::memory_order_release);
	Wrapped.store(1);
	Gold.store(SkCall::May(Ctx, UnitRva, UnitBytes) && SkCall::May(Ctx, SharedRva, SharedBytes) && SkCall::May(Ctx, ClientRva, ClientBytes) && SkCall::May(Ctx, SendRva, SendBytes));
	SetGoldOff(Gold.load() ? "" : "the game code is different");
	Log(std::string("ready") + (Gold.load() ? "." : ", but gold can not be moved away from the chest: the game code is different."));
	return true;
}

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	using Q = D2RL::ServiceQueryResult;
	if (Threads == nullptr || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd)
		|| Panels == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceCloseStockPanelFieldEnd)
		|| context->QueryService(&Inventory) != Q::Success || !D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServicePlacesFieldEnd)
		|| context->QueryService(&Units) != Q::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativePlayerFieldEnd)
		|| context->QueryService(&Stats) != Q::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceSetStatFieldEnd)
		|| context->QueryService(&Network) != Q::Success || !D2RL::HasNetworkServiceField(Network, D2RL::NetworkServiceWrapClientCommandSetFieldEnd)
		|| context->QueryService(&Mut) != Q::Success || !D2RL::HasMutationServiceField(Mut, D2RL::MutationServiceRevertTransactionFieldEnd)) {
		return "Needs D2RLoader 1.4.2 or newer";
	}
	Net::ClientCommandWrapperSetRegistration commands {};
	commands.structSize = Net::ClientCommandWrapperSetRegistrationSize;
	commands.priority   = -100;   // near the game: other plugins see and may refuse the command first
	commands.callback   = OnCommand;
	// every command that can put an item into the stash or take one out, and the gold
	for (std::uint32_t opcode = CC::FirstGameOpcode; opcode <= CC::LastGameOpcode; ++opcode) {
		const bool item = (opcode >= 0x13 && opcode <= 0x2A) || opcode == 0x45 || opcode == 0x46 || opcode == CC::RearrangeInventoryOpcode || (opcode >= CC::GiveToHireableOpcode && opcode <= 0x63);
		if (item && CC::HasOpcode(CC::AllGameOpcodes(), static_cast<std::uint8_t>(opcode))) CC::SetOpcode(&commands.opcodes, static_cast<std::uint8_t>(opcode));
	}
	Net::ClientCommandWrapperHandle wrapper = 0;
	D2RL::Threads::ClientUpdateCallbackRegistration update {};
	update.structSize    = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
	update.minIntervalMs = 50;
	update.callback      = OnUpdate;
	D2RL::Threads::CallbackHandle updates = D2RL::Threads::InvalidCallbackHandle;
	if (Network->wrapClientCommandSet(context, &commands, &wrapper) != Net::Result::Success
		|| Threads->registerClientUpdateCallback(context, &update, &updates) != D2RL::Threads::Result::Success) return "D2RLoader did not take its listeners";
	return nullptr;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Item> v {
		X("Opens your stash wherever you are, also in a fight. The same"), X("key closes it again. Walking closes it too, as at the chest."),
		X("The hotkey (default Shift+X): Options > Controls > Skorbis."),
	};
	if (StashButtonHere()) v.push_back(B("Stash button in the inventory", Sect, "button", "true"));
	const char* const off = TabOff();
	if (off == nullptr) {
		v.push_back(B("Only the Chronicle tab", Sect, "chronicle_only", "false"));
		v.push_back(X("Chronicle items go in, no other tab, stacks or gold. Take"));
		v.push_back(X("them out at your stash chest, that one stays complete."));
	} else {   // no box to tick; one that is ticked can still be cleared
		static std::string reason;   // UI thread; the text is read right after this call. Two lines: together they are wider than the window
		if (OnlyWanted()) v.push_back(B("Only the Chronicle tab", Sect, "chronicle_only", "false"));
		else v.push_back(X("Only the Chronicle tab: not possible now,"));
		if (OnlyWanted()) v.push_back(X("\x01" "The stash does not open:"));
		reason = (OnlyWanted() ? "\x01" : "") + std::string(off) + ".";
		v.push_back(X(reason.c_str()));
	}
	v.push_back(X("Works in your own game, not as a guest of somebody else."));
	return v;
}
auto Note() -> const char* { return NotReady != nullptr ? NotReady : Wrapped.load() < 0 ? "Off: the game code is different" : nullptr; }

void __cdecl CheckOnUi(const D2RL::PluginContext*, void*) noexcept {
	const auto say = [](const std::string& line) {
		Ctx->WriteConsoleMessage(line.c_str());
		Ctx->LogInfo(line.c_str());
	};
	try {
		say(StashAnywhereStatus());
		if (NotReady != nullptr) return;
		D2RL::Panels::UiState state {};
		const bool stash = Ui(state) && Shown(state, P::Stash);
		const Session keep = Mine;
		bool tell = false;
		const char* why = Blocker(true, tell);
		Mine = keep;
		say(std::string("  Stash window ") + (stash ? Open.load() ? "open, opened here" : "open at the chest" : Open.load() ? "closed, the cube from it is open" : "closed") + "; " + (Strict.load() && Active() ? "only the Chronicle tab, the host takes nothing else" : Active() ? "the host takes moves here" : "the host asks for a chest") + "; "
			+ (stash ? "the key would close it" : why == nullptr ? "the key would open it" : std::string("the key would not open it - ") + why) + ". " + std::to_string(Passed.load()) + " places used since it was opened, "
			+ std::to_string(GoldMoves.load()) + " gold moves since the start, " + std::to_string(Kept.load()) + " times refused because only the Chronicle tab is open.");
		if (OnlyWanted()) {
			const char* const off = TabOff();
			say(std::string("  Only the Chronicle tab: ") + (off == nullptr ? "on." : std::string("on, but the stash does not open - ") + off + "."));
		}
	} catch (...) {
	}
}

}  // namespace

void StashAnywhereSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Stash Anywhere",
		.desc = "Opens your stash wherever you are",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.note = Note,
	});
}

auto StashAnywhereOn() noexcept -> bool { return On.load(); }
auto StashAnywhereOpen() noexcept -> bool { return Open.load(); }
auto StashChronicleOnly() noexcept -> bool { return Strict.load() && Open.load(); }
void StashSay(const char* text) noexcept {
	try {
		Show(text);
	} catch (...) {
	}
}
auto StashTakesAll() noexcept -> bool { return StashOpen() && !StashChronicleOnly(); }

auto StashAnywhereStatus() -> std::string {
	if (NotReady != nullptr) return std::string("Stash Anywhere: off - ") + NotReady;
	if (!On.load()) return "Stash Anywhere: off - switched off in the settings";
	if (Wrapped.load() < 0) return "Stash Anywhere: off - the game code is different";
	const std::lock_guard<std::mutex> guard(WhyLock);
	return "Stash Anywhere: on, only the Chronicle tab " + std::string(OnlyWanted() ? "on" : "off") + ", button " + StashButtonStatus() + (GoldOff.empty() ? "" : ", no gold away from the chest: " + GoldOff);
}

auto StashAnywhereRequest(const char* source) noexcept -> bool {
	return On.load() && Threads->runOnUiThread(Ctx, ToggleOnUi, const_cast<char*>(source)) == D2RL::Threads::Result::Success;
}

auto StashAnywhereCheck() noexcept -> bool { return Threads != nullptr && Threads->runOnUiThread(Ctx, CheckOnUi, nullptr) == D2RL::Threads::Result::Success; }

void StashAnywhereInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	NotReady = WhyNot(context);
	if (NotReady != nullptr) return;
	if (context->QueryService(&Chat) != D2RL::ServiceQueryResult::Success || !D2RL::HasChatCommandServiceField(Chat, D2RL::ChatCommandServicePostLocalLineFieldEnd)) Chat = nullptr;
	if (context->QueryService(&Input) == D2RL::ServiceQueryResult::Success && D2RL::HasInputServiceField(Input, D2RL::InputServiceRequiredSize)) {
		D2RL::Input::ActionRegistration action {};
		action.structSize       = D2RL::Input::ActionRegistrationSize;
		action.logicalId        = "stash_anywhere";
		action.displayName      = "Open the stash anywhere";
		action.category         = "Skorbis";
		action.defaultPrimary   = {D2RL::Input::Key::X, D2RL::Input::Modifier::Shift};
		action.defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None};
		action.callback         = OnAction;
		if (Input->registerAction(context, &action, &Action) != D2RL::Input::Result::Success) context->LogInfo("Stash Anywhere: the hotkey could not be registered.");
		if (D2RL::HasInputServiceField(Input, D2RL::InputServiceStartWorldActionFieldEnd)) {
			D2RL::Input::WorldActionListenerRegistration click {};
			click.structSize = D2RL::Input::WorldActionListenerRegistrationSize;
			click.callback   = OnWorldClick;
			D2RL::Input::ListenerHandle clicks = D2RL::Input::InvalidListenerHandle;
			if (Input->registerWorldActionListener(context, &click, &clicks) != D2RL::Input::Result::Success) context->LogInfo("Stash Anywhere: no listener for clicks, close the stash before you click the real chest.");
		}
	} else context->LogInfo("Stash Anywhere: no hotkey (this D2RLoader has no input service).");
	if (context->QueryService(&Events) == D2RL::ServiceQueryResult::Success && D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceItemTooltipEditFieldEnd)
		&& context->QueryService(&Words) == D2RL::ServiceQueryResult::Success && D2RL::HasLocalizationServiceField(Words, D2RL::LocalizationServiceRequiredSize)) {
		Tip::ItemTooltipEditListener footer {};
		footer.structSize = Tip::ItemTooltipEditListenerSize;
		footer.flags      = Tip::ItemTooltipEditIncludeNamedParts;
		footer.callback   = OnFooter;
		Tip::ListenerHandle handle = Tip::InvalidHandle;
		(void)Events->registerItemTooltipEditListener(context, &footer, &handle);   // refused = one line too much under an item
	}
	if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
	// without this listener the real chest could stay closed but for one tab: then the mode is not offered
	D2RL::World::ObjectOperateListenerRegistration operate {};
	operate.structSize = D2RL::World::ObjectOperateListenerRegistrationSize;
	operate.callback   = OnOperate;
	D2RL::World::ListenerHandle handle = 0;
	if (context->QueryService(&World) != D2RL::ServiceQueryResult::Success || !D2RL::HasWorldServiceField(World, D2RL::WorldServiceRegisterObjectOperateListenerFieldEnd)
		|| World->registerObjectOperateListener(context, &operate, &handle) != D2RL::World::Result::Success) World = nullptr;
	StashButtonInit(context);
	StashAnywhereRefresh();
}

void StashAnywhereRefresh() noexcept {
	if (NotReady != nullptr) return;
	const bool on = CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true);
	On.store(on);
	try {
		if (on) (void)InstallWrap();
	} catch (...) {
		Wrapped.store(-1);
	}
	StashButtonRefresh();
}

void StashAnywhereUnload() noexcept {
	On.store(false);
	End();
	Until.store(0);
	if (Mut != nullptr && Transaction != D2RL::Mutations::InvalidTransactionHandle) (void)Mut->revertTransaction(Ctx, Transaction);
	Transaction = D2RL::Mutations::InvalidTransactionHandle;
}
