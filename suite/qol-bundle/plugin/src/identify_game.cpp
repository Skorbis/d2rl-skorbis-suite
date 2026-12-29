// Skorbis QoL Bundle - Identify All, the rest of an identification.
//
// The loader's item edit identifies the item, and a charm works at once. The game's own function for a scroll (0x46E8C0, called with "tell every
// player") does two things more:
//   Chronicle  an item the game made with the flag 0x10000000 is entered for the players it dropped for, they get the chat line, the flag goes off
//              (0x424970). It enters nothing twice, so only what the game would enter is entered. Flag gone = its record on the item is gone too: left alone.
//   sound      number 6 on the player (0x491960).
// These two are called here, on the host's game thread, for items we identified just now. No hook. Each has its own places in the game's code to
// compare; one that differs is left out with one line in the log, Identify All works on.

#include "identify.h"

#include "game_call.h"

#include <D2RLPlugin/units.h>

#include <cstdio>
#include <mutex>

namespace {

namespace Itm = D2RL::Items;

constexpr std::uint64_t ChronicleRva = 0x424970, SoundRva = 0x491960;
constexpr std::uint32_t ForChronicle = 0x10000000;   // set when the game makes a unique or set item (0x43CFF0)
constexpr std::uint16_t IdentifySound = 6;

using ChronicleFn = void(__fastcall*)(void* game, void* item);
using SoundFn     = void(__fastcall*)(void* unit, std::uint16_t sound, void* source);

struct Place { std::uint64_t rva; bool entry; std::uint8_t size; std::uint8_t bytes[29]; };   // entry = the function we call; none of them is in the loader's list of changed functions
constexpr Place ChroniclePlaces[] {
	{ChronicleRva, true, 26, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xDA, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xC9, 0x74, 0x05, 0x48, 0x85, 0xD2, 0x75, 0x1E}},
	{0x4249A8, false, 21, {0x4C, 0x8D, 0x0D, 0xC1, 0x40, 0x8F, 0x01, 0xBA, 0x00, 0x00, 0x00, 0x10, 0x41, 0xB8, 0x39, 0x02, 0x00, 0x00, 0x48, 0x8B, 0xCB}},   // its test of the flag
	{0x4249C6, false, 13, {0x4C, 0x8B, 0xC3, 0x48, 0x8D, 0x15, 0xE0, 0x16, 0x00, 0x00, 0x48, 0x8B, 0xCF}},   // "for every player: 0x4260B0"
	{0x4260B0, false, 12, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x60}},
};
constexpr Place SoundPlaces[] {
	{SoundRva, true, 29, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x49, 0x8B, 0xF8, 0x0F, 0xB7, 0xF2, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9, 0x75, 0x13}},
	{0x491990, false, 22, {0xBA, 0x01, 0x00, 0x00, 0x00, 0x66, 0x89, 0xB3, 0xB2, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xCB, 0x48, 0x89, 0xBB, 0xB8, 0x00, 0x00, 0x00}},   // number and source on the unit
};

const D2RL::PluginContext* Ctx     = nullptr;
const D2RL::UnitService*   Units   = nullptr;
const D2RL::ItemService*   ItemSvc = nullptr;
ChronicleFn Chronicle = nullptr;
SoundFn     Sound     = nullptr;
std::string ChronicleOff = "not started";   // empty = on

template <typename Fn, std::size_t Size>
void Find(Fn& call, const Place (&places)[Size], const char* what, std::string* why = nullptr) {
	for (const auto& p : places) {
		const bool same = p.entry ? SkCall::May(Ctx, p.rva, p.bytes, p.size) : SkCall::LookAt(Ctx, p.rva, p.bytes, p.size).same;
		if (same) continue;
		char line[160];
		std::snprintf(line, sizeof(line), "Identify All: the game code at 0x%llX is different, so identified items do without: %s.", static_cast<unsigned long long>(p.rva), what);
		Ctx->LogInfo(line);
		if (why != nullptr) *why = SkCall::Reason(Ctx, p.rva, p.bytes, p.size);
		return;
	}
	call = reinterpret_cast<Fn>(Ctx->exeBase + places[0].rva);
	if (why != nullptr) why->clear();
}

struct Todo { D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle; std::vector<Identified> items; bool sound = false; };
struct Pass { const Todo* todo; std::vector<Identified> busy; int entered, unmarked, failed; bool sounded; };

void __cdecl OnItem(const D2RL::PluginContext*, D2RL::Native::Unit* item, void* game) noexcept { Chronicle(game, item); }

void __cdecl OnPlayer(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* user) noexcept {
	auto& pass = *static_cast<Pass*>(user);
	if (Chronicle != nullptr) for (const auto& i : pass.todo->items) {
		if ((i.flags & ForChronicle) == 0) continue;
		Itm::ItemInfo info {};
		info.structSize = Itm::ItemInfoSize;
		if (ItemSvc->getItemInfo(Ctx, i.item, &info) != Itm::Result::Success || (info.stateFlags & Itm::ItemStateIdentified) == 0) { ++pass.failed; continue; }
		if ((info.nativeFlags & ForChronicle) == 0) { ++pass.unmarked; continue; }
		const auto r = ItemSvc->editNativeItem(Ctx, i.item, OnItem, game);
		if (r == Itm::Result::Success) ++pass.entered;
		else if (r == Itm::Result::Busy) pass.busy.push_back(i);   // room for all of them is reserved
		else ++pass.failed;
	}
	if (pass.todo->sound && Sound != nullptr) Sound(player, IdentifySound, player);
	pass.sounded = true;
}

std::mutex Lock;
Todo       Later;   // was busy: once more in the next game update

void Run(const Todo& todo, bool again);
void __cdecl RunLater(const D2RL::PluginContext*, void*) noexcept {
	try {
		Todo todo;
		{
			const std::lock_guard<std::mutex> guard(Lock);
			std::swap(todo, Later);
		}
		Run(todo, false);
	} catch (...) {
	}
}

void Run(const Todo& todo, bool again) {
	if (todo.items.empty()) return;
	Pass pass {&todo, {}, 0, 0, 0, false};
	pass.busy.reserve(todo.items.size());
	const auto r = Units->withNativePlayer(Ctx, todo.player, OnPlayer, &pass);
	if (r == D2RL::Units::Result::CallbackFault) ++pass.failed;   // somewhere in the middle: not again
	else if (!pass.sounded) pass.busy = todo.items;                // the player could not be had at all
	bool waits = false;
	if (again && !pass.busy.empty()) {
		{
			const std::lock_guard<std::mutex> guard(Lock);
			if (Later.player != todo.player) Later.items.clear();   // of a game that ended before they had their turn
			Later.player = todo.player;
			Later.sound  = todo.sound && !pass.sounded;
			Later.items.insert(Later.items.end(), pass.busy.begin(), pass.busy.end());
		}
		waits = Threads->runOnGameThread(Ctx, RunLater, nullptr) == D2RL::Threads::Result::Success;
	}
	const auto say = [](const std::string& text) { Ctx->LogInfo(("Identify All: " + text).c_str()); };
	if (pass.entered > 0) say(std::to_string(pass.entered) + " of " + std::to_string(todo.items.size()) + " items shown to the Chronicle.");
	if (pass.unmarked > 0) say(std::to_string(pass.unmarked) + " items lost their mark for the Chronicle, they are not entered.");
	if (waits) say("the game was busy, " + std::to_string(pass.busy.size()) + " items are shown to the Chronicle in a moment (result " + std::to_string(static_cast<unsigned>(r)) + ").");
	else if (pass.failed > 0 || !pass.busy.empty())
		say("the Chronicle could not be told about every item (result " + std::to_string(static_cast<unsigned>(r)) + ", " + std::to_string(pass.busy.size() + static_cast<std::size_t>(pass.failed)) + " items).");
}

}  // namespace

void IdentifyGameInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	try {
		using Q = D2RL::ServiceQueryResult;
		if (context->QueryService(&Units) != Q::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativeUnitFieldEnd) || context->QueryService(&ItemSvc) != Q::Success
			|| !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)) {
			ChronicleOff = "this D2RLoader lacks a service it needs";
			return;
		}
		Find(Chronicle, ChroniclePlaces, "the entry in the Chronicle", &ChronicleOff);
		Find(Sound, SoundPlaces, "the sound");
	} catch (...) {
		Chronicle = nullptr;
	}
}

auto IdentifyGameStatus() -> std::string { return Chronicle != nullptr ? "on" : "off - " + ChronicleOff; }

void IdentifyGameFinish(D2RL::PlayerHandle player, const std::vector<Identified>& items, bool sound) noexcept {
	if (Units == nullptr || ItemSvc == nullptr || (Chronicle == nullptr && Sound == nullptr)) return;
	try {
		Run({player, items, sound}, true);
	} catch (...) {
		Ctx->LogInfo("Identify All: the Chronicle could not be told.");
	}
}
