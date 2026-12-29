// Skorbis QoL Bundle - Chests without Keys ([open_chests], off at first): a locked chest opens without a key and uses up none.
//
// The game asks one function for the key: it takes one away from the player and answers yes, or answers no when he has none (0x4712A0). While the
// module is on, our wrap answers yes for a chest and takes nothing. All else stays the game's: the chest is still a locked one when it opens, so it
// gives what it gives with a key (a locked chest rolls once more than an open one). An Assassin needs no key anyway, the game never asks for her.
// Why no SDK way: the loader's event for a used object can only allow, refuse or replace the whole chest, and the lock is looked at inside.
// The loader has its own version of this function and sends the game's calls there; that one goes through the wraps of the old address too (seen in the game).
//
// Only chests: the game's function for chests is number 4 in objects.txt. Its function for doors (8) asks for a key too, that one stays as it is, and
// so does everything a quest uses. The event for a used object comes first and says who uses what; without it, the wrap changes nothing.
// Multiplayer: the host decides, for every player of the game. As a guest it does nothing.
#include "qol.h"
#include "function_wrap.h"
#include "game_call.h"
#include "settings_model.h"
#include "timed_states.h"

#include <D2RLPlugin/world.h>

#include <atomic>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace {

namespace Unt = D2RL::Units;
namespace Wor = D2RL::World;

constexpr const char*   Sect    = "open_chests";
constexpr std::uint32_t ChestFn = 4;   // objects.txt OperateFn

const D2RL::PluginContext*   Ctx   = nullptr;
const D2RL::WorldService*    World = nullptr;
const D2RL::MutationService* Mut   = nullptr;

std::string      NotReady = "Not started";   // empty = the loader has what it needs
std::string      WrapOff;                    // why the wrap is not there
std::atomic_bool On {false};
std::atomic_int  Wrapped {0};                // 0 = not tried yet, 1 = there, -1 = refused
std::atomic_uint Opened {0};
D2RL::Mutations::TransactionHandle Transaction = D2RL::Mutations::InvalidTransactionHandle;
Wor::ListenerHandle                Listener = 0;

void Log(const std::string& text) noexcept { Ctx->LogInfo(("Chests without Keys: " + text).c_str()); }

// ---- the game (D2R 3.4.95032): (game, player) -> 1 = a key was taken, 0 = he has none ------------------------------------------------------------
constexpr std::uint64_t KeyRva = 0x4712A0;
constexpr std::uint8_t  KeyBytes[] {0x48, 0x8B, 0xC4, 0x53, 0x55, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x60, 0x48, 0x8B, 0xEA, 0x4C, 0x8B,
	0xF1, 0x48, 0x85, 0xC9, 0x75, 0x11, 0x88, 0x48, 0x08, 0x48, 0x8D, 0x48, 0x08, 0xE8, 0x6E, 0xBE};
constexpr std::uint32_t KeyRevision = 1;     // the loader's own version of this function, as listed for 1.4.2; another one = no wrap
using KeyFn = std::uint64_t(__fastcall*)(void* game, void* player);
std::atomic<KeyFn> Next {nullptr};

// the chest a player is opening right now; host's game thread only, so plain values. Every used object sets it anew
struct { D2RL::UnitHandle player = D2RL::InvalidUnitHandle; DWORD thread = 0; } Opening;

struct Same { const void* unit; bool same = false; };
void __cdecl Compare(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept {
	auto& one = *static_cast<Same*>(user);
	one.same = unit != nullptr && static_cast<const void*>(unit) == one.unit;
}

auto __fastcall TakeKey(void* game, void* player) noexcept -> std::uint64_t {
	if (On.load(std::memory_order_relaxed) && player != nullptr && Opening.thread == GetCurrentThreadId() && Opening.player != D2RL::InvalidUnitHandle) {
		const auto who = Opening.player;
		Opening.player = D2RL::InvalidUnitHandle;   // one chest, one answer
		Same one {player};
		if (SkStates::Units->withNativeUnit(Ctx, who, Compare, &one) == Unt::Result::Success && one.same) {
			Opened.fetch_add(1);
			return 1;
		}
	}
	const auto next = SkWrap::Original(Next);
	return next != nullptr ? next(game, player) : 0;
}

auto __cdecl OnOperate(const D2RL::PluginContext*, const Wor::ObjectOperateEvent* event, Wor::OperationEdit*, void*) noexcept -> Wor::Result {
	Opening.player = D2RL::InvalidUnitHandle;
	Unt::SessionInfo session {};
	if (event != nullptr && event->operateFunction == ChestFn && On.load(std::memory_order_relaxed) && SkStates::Hosted(session)) {
		Opening.player = event->player;
		Opening.thread = GetCurrentThreadId();
	}
	return Wor::Result::Success;
}

// ---- the wrap and the listener, once: when the module is on for the first time --------------------------------------------------------------------
auto Refused(const std::string& why) -> bool {
	WrapOff = why;
	Log("off - " + why + ".");
	return false;
}
auto Install() -> bool {
	if (Wrapped.load() != 0) return Wrapped.load() > 0;
	Wrapped.store(-1);
	if (!SkCall::May(Ctx, KeyRva, KeyBytes)) return Refused(SkCall::Reason(Ctx, KeyRva, KeyBytes, sizeof(KeyBytes)));
	void* next = nullptr;
	if (const char* why = SkWrap::Put(Ctx, Mut, KeyRva, reinterpret_cast<void*>(TakeKey), KeyRevision, Transaction, next); why != nullptr) return Refused(why);
	Next.store(reinterpret_cast<KeyFn>(next), std::memory_order_release);
	Wor::ObjectOperateListenerRegistration operate {};
	operate.structSize = Wor::ObjectOperateListenerRegistrationSize;
	operate.callback   = OnOperate;
	if (World->registerObjectOperateListener(Ctx, &operate, &Listener) != Wor::Result::Success) {   // the wrap stays, but it changes nothing without the listener
		Listener = 0;
		return Refused("the loader refused the listener");
	}
	Wrapped.store(1);
	return true;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("Locked chests open without a key, and your keys stay in"),
		X("their stack. A chest gives what it gives with a key."),
		X("It makes the game a little easier."),
		X("In multiplayer the host needs it; then it counts for all."),
	};
}
auto Note() -> const char* { return !NotReady.empty() ? NotReady.c_str() : Wrapped.load() < 0 ? "Does not work with this game or D2RLoader version" : nullptr; }

}  // namespace

void OpenChestsSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Chests without Keys",
		.desc = "Locked chests open without a key",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "false",
		.items = Items,
		.note = Note,
	});
}

auto OpenChestsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	try {
		if (!SkStates::Init(context) || !D2RL::HasUnitServiceField(SkStates::Units, D2RL::UnitServiceWithNativeUnitFieldEnd)
			|| context->QueryService(&World) != D2RL::ServiceQueryResult::Success || !D2RL::HasWorldServiceField(World, D2RL::WorldServiceRegisterObjectOperateListenerFieldEnd)
			|| context->QueryService(&Mut) != D2RL::ServiceQueryResult::Success || !D2RL::HasMutationServiceField(Mut, D2RL::MutationServiceRevertTransactionFieldEnd)) {
			NotReady = "Needs D2RLoader 1.4.2 or newer";
			return false;
		}
		NotReady.clear();
	} catch (...) {
		return false;
	}
	OpenChestsRefresh();
	return true;
}

void OpenChestsRefresh() noexcept {
	if (!NotReady.empty()) return;
	try {
		const bool on = CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", false);
		On.store(on && Install());
	} catch (...) {
		On.store(false);
	}
}

void OpenChestsUnload() noexcept {
	On.store(false);
	if (World != nullptr && Listener != 0) (void)World->unregisterListener(Ctx, Listener);
	Listener = 0;
	SkWrap::Remove(Ctx, Mut, Transaction);
}

auto OpenChestsStatus() -> std::string {
	const std::string name = "Chests without Keys: ";
	if (!NotReady.empty()) return name + "off - " + NotReady;
	if (Wrapped.load() < 0) return name + "off - " + WrapOff;
	return name + (On.load() ? "on, " + std::to_string(Opened.load()) + " locked chest(s) opened without a key since the start" : "off");
}
