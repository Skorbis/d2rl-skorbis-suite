// Skorbis QoL Bundle - Armory: the skill keys (F1 ..., 16 of them). D2RLoader's own services, and one game function that is only called.
//
// Reading: the loader has no list of them, but both ways they travel pass by. At the start of a game the host sends one server command 0x7B for every
// key that has a skill, and the client sends command 0x48 for every change. Before all that the loader says "a new host game": all keys are empty.
// Setting: the same command 0x48 (UI thread, NetworkService::sendClientCommand), so the host checks it like one of the player and saves it.
// A command that never arrives or comes back with another result than 0 is noticed; a silent "no" of the host is not, the key is empty in the next game then.
// Showing: the client keeps its own copy (16 entries at 0x2A488D0) that only its own window and 0x7B write. The loader can not send a server command and
// has no call for that copy, so we call the function behind 0x7B (0x118A30: key, left hand, skill, item, 0 = the keyboard's keys). It writes this one
// entry and sends nothing. Other game code: the keys are set all the same, and the game shows them from the next game on.
// Only as the host: a guest gets no "new host game", so nothing is known, saved or set there. The buttons of a controller are other keys, on this PC only.

#include "armory.h"
#include "game_call.h"
#include "qol.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>

#ifdef _WIN32
#include <windows.h>
#endif

namespace Armory {

namespace {

namespace Net  = D2RL::Network;
namespace Life = D2RL::Lifecycle;

constexpr std::uint64_t ShowRva = 0x118A30;
constexpr std::uint8_t  ShowBytes[] {   // all 261: the place of the keyboard's entries and their size are in here
	0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x60, 0x80, 0xBC, 0x24, 0x90, 0x00, 0x00, 0x00, 0x00, 0x41, 0x8B,
	0xD9, 0x41, 0x8B, 0xF8, 0x48, 0x63, 0xE9, 0x0F, 0xB6, 0xF2, 0x74, 0x7A, 0xE8, 0xB1, 0xF3, 0xF5, 0xFF, 0x84, 0xC0, 0x74, 0x71, 0x48, 0x8D, 0x4C, 0x24, 0x44, 0x89, 0x7C, 0x24, 0x38,
	0x89, 0x5C, 0x24, 0x3C, 0x40, 0x88, 0x74, 0x24, 0x40, 0xE8, 0xB6, 0xA3, 0x26, 0x00, 0x0F, 0x10, 0x44, 0x24, 0x38, 0x8B, 0x5C, 0x24, 0x50, 0x0F, 0x11, 0x44, 0x24, 0x28, 0xF2, 0x0F,
	0x10, 0x44, 0x24, 0x48, 0xF2, 0x0F, 0x11, 0x44, 0x24, 0x20, 0xE8, 0x27, 0x0B, 0x00, 0x00, 0x0F, 0x10, 0x44, 0x24, 0x28, 0x48, 0x8D, 0x15, 0x5B, 0x75, 0xEE, 0xFF, 0x48, 0x63, 0xC8,
	0x48, 0x03, 0xCD, 0x48, 0x6B, 0xC1, 0x1C, 0x0F, 0x11, 0x84, 0x10, 0x90, 0x8A, 0xA4, 0x02, 0xF2, 0x0F, 0x10, 0x44, 0x24, 0x20, 0xF2, 0x0F, 0x11, 0x84, 0x10, 0xA0, 0x8A, 0xA4, 0x02,
	0x89, 0x9C, 0x10, 0xA8, 0x8A, 0xA4, 0x02, 0xE8, 0x3E, 0x04, 0x00, 0x00, 0xEB, 0x49, 0x48, 0x8D, 0x4C, 0x24, 0x44, 0x89, 0x7C, 0x24, 0x38, 0x89, 0x5C, 0x24, 0x3C, 0x40, 0x88, 0x74,
	0x24, 0x40, 0xE8, 0x45, 0xA3, 0x26, 0x00, 0x0F, 0x10, 0x44, 0x24, 0x38, 0x48, 0x8D, 0x15, 0x09, 0x75, 0xEE, 0xFF, 0x8B, 0x44, 0x24, 0x50, 0xF2, 0x0F, 0x10, 0x4C, 0x24, 0x48, 0x48,
	0x6B, 0xCD, 0x1C, 0x0F, 0x11, 0x84, 0x11, 0xD0, 0x88, 0xA4, 0x02, 0xF2, 0x0F, 0x11, 0x8C, 0x11, 0xE0, 0x88, 0xA4, 0x02, 0x89, 0x84, 0x11, 0xE8, 0x88, 0xA4, 0x02, 0x48, 0x8B, 0x5C,
	0x24, 0x70, 0x48, 0x8B, 0x6C, 0x24, 0x78, 0x48, 0x8B, 0xB4, 0x24, 0x80, 0x00, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x60, 0x5F, 0xC3,
};
using ShowFn = void(__fastcall*)(std::int32_t key, std::uint8_t left, std::uint32_t skill, std::uint32_t item, std::uint8_t controller);

constexpr std::uint32_t NoItem = 0xFFFFFFFF, NoKeySkill = 0x7FFF, LeftBit = 0x8000;
constexpr std::uint32_t SetSize = 9, SyncSize = 8;

const D2RL::PluginContext*  Ctx     = nullptr;
const D2RL::NetworkService* Network = nullptr;
const D2RL::UnitService*    Units   = nullptr;
ShowFn                      Show    = nullptr;
bool                        Ready   = false;

std::mutex Lock;
bool       Known = false;   // a game of ours, seen from its start
SkillKeys  Now;
KeyWait    Waiting;

auto KeyOf(std::uint32_t skill, std::uint32_t item) -> SkillKey {
	if (item != NoItem) return {KeyLeave, false, item, static_cast<std::int32_t>(skill & NoKeySkill)};   // charges: they go with their item
	if ((skill & NoKeySkill) == NoKeySkill) return {KeyEmpty, false};
	return {static_cast<std::int32_t>(skill & NoKeySkill), (skill & LeftBit) != 0};
}
auto Two(const std::uint8_t* at) -> std::uint32_t { return at[0] | static_cast<std::uint32_t>(at[1]) << 8; }
auto Four(const std::uint8_t* at) -> std::uint32_t { return Two(at) | Two(at + 2) << 16; }
void Seen(std::uint32_t key, std::uint32_t skill, std::uint32_t item) {
	if (key >= KeyCount) return;
	const std::lock_guard<std::mutex> guard(Lock);
	Now[key] = KeyOf(skill, item);
	Waiting.Arrived(static_cast<int>(key));
}

void __cdecl OnHostGame(const D2RL::PluginContext*, const Life::HostGameEvent* event, void*) noexcept {   // before the first player is in
	if (event == nullptr) return;
	try {
		const std::lock_guard<std::mutex> guard(Lock);
		Known = event->kind == Life::HostEventKind::HostGameStarted;
		Now.fill({KeyEmpty, false});
		Waiting = {};
	} catch (...) {
	}
}
void __cdecl OnSync(const D2RL::PluginContext*, const Net::ServerCommandEvent* event, void*) noexcept {   // client: always its own keys
	if (event == nullptr || event->size != SyncSize || !Net::HasServerCommandFlag(event->flags, Net::ServerCommandFlags::Handled)) return;
	try {
		Seen(event->bytes[1], Two(event->bytes + 2), Four(event->bytes + 4));
	} catch (...) {
	}
}
void __cdecl OnSet(const D2RL::PluginContext*, const Net::ClientCommandEvent* event, void*) noexcept {   // host: of every player
	if (event == nullptr || event->size != SetSize) return;
	D2RL::UnitHandle local = D2RL::InvalidUnitHandle, who = D2RL::InvalidUnitHandle;
	if (Units->getLocalPlayer(Ctx, &local) != D2RL::Units::Result::Success || Units->handleFromPlayer(Ctx, event->player, &who) != D2RL::Units::Result::Success || who != local) return;
	try {
		if (!Net::HasClientCommandFlag(event->flags, Net::ClientCommandFlags::Handled) || event->result != 0) {   // taken = 0. A "no" of the game's own rules may still come as 0
			Ctx->LogInfo(("Armory: the host did not take skill key " + std::to_string(Two(event->bytes + 3) + 1) + " (flags " + std::to_string(static_cast<unsigned>(event->flags)) + ", result " + std::to_string(event->result) + ")").c_str());
			return;   // it goes on waiting: the chat says so later
		}
		Seen(Two(event->bytes + 3), Two(event->bytes + 1), Four(event->bytes + 5));
	} catch (...) {
	}
}

// UI thread: the thread the game sends its own commands from, and the one its skill window writes the entries on
void __cdecl SendAll(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::uint64_t          game = 0;
		std::vector<KeyChange> keys;
		if (!GameNumber(game)) return;
		{
			const std::lock_guard<std::mutex> guard(Lock);
			if (game != Waiting.game) return;   // another game since then
			keys = Waiting.keys;
		}
		std::size_t sent = 0;
		for (const auto& [key, to] : keys) {
			const std::uint32_t skill = to.skill < 0 ? NoKeySkill | LeftBit : static_cast<std::uint32_t>(to.skill) | (to.left ? LeftBit : 0U);   // empty = FFFF, as the game writes it
			const std::uint8_t  bytes[SetSize] {D2RL::ClientCommands::SetHotkeyOpcode, static_cast<std::uint8_t>(skill), static_cast<std::uint8_t>(skill >> 8), static_cast<std::uint8_t>(key), 0, 0xFF, 0xFF, 0xFF, 0xFF};
			if (const auto r = Network->sendClientCommand(Ctx, bytes, SetSize); r != Net::Result::Success) {
				Ctx->LogInfo(("Armory: skill key " + std::to_string(key + 1) + " was not sent (result " + std::to_string(static_cast<unsigned>(r)) + ")").c_str());
				continue;
			}
			++sent;
			if (Show != nullptr) Show(key, to.skill < 0 || to.left ? 1 : 0, to.skill < 0 ? NoItem : static_cast<std::uint32_t>(to.skill), NoItem, 0);   // an empty one: all FF, left
		}
		if (sent < keys.size()) {
			{
				const std::lock_guard<std::mutex> guard(Lock);
				Waiting = {};
			}
			Tell(sent == 0 ? "But the skill keys could not be set. The rest is done." : "But some skill keys could not be set. The rest is done.");
		}
		if (sent > 0 && Show == nullptr) Tell("The game shows your new skill keys from the next game on.");
	} catch (...) {
	}
}

}  // namespace

void KeysInit(const D2RL::PluginContext* context) noexcept {   // always, also with the Armory off: it may be switched on in the middle of a game. Only looks
	Ctx = context;
	using Q = D2RL::ServiceQueryResult;
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (Threads == nullptr || context->QueryService(&Network) != Q::Success || !D2RL::HasNetworkServiceField(Network, D2RL::NetworkServiceSendClientCommandFieldEnd)
		|| context->QueryService(&Units) != Q::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetLocalPlayerFieldEnd)
		|| context->QueryService(&lifecycle) != Q::Success || !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRegisterHostGameListenerFieldEnd)) return;
	Life::HostGameListener game {};
	game.structSize = Life::HostGameListenerSize;
	game.events     = Life::HostEventBit(Life::HostEventKind::HostGameStarted) | Life::HostEventBit(Life::HostEventKind::HostGameEnding);
	game.callback   = OnHostGame;
	Net::ServerCommandObserverRegistration sync {};
	sync.structSize = Net::ServerCommandObserverRegistrationSize;
	sync.opcodes    = D2RL::ClientCommands::MakeOpcodeMask(D2RL::ServerCommands::SynchHotkeysOpcode);
	sync.callback   = OnSync;
	Net::ClientCommandObserverRegistration set {};
	set.structSize = Net::ClientCommandObserverRegistrationSize;
	set.opcodes    = D2RL::ClientCommands::MakeOpcodeMask(D2RL::ClientCommands::SetHotkeyOpcode);
	set.callback   = OnSet;
	Life::ListenerHandle             gameHandle = 0;   // the loader takes them away again when the plugin unloads
	Net::ServerCommandObserverHandle syncHandle = 0;
	Net::ClientCommandObserverHandle setHandle  = 0;
	Ready = Network->observeServerCommands(context, &sync, &syncHandle) == Net::Result::Success && Network->observeClientCommands(context, &set, &setHandle) == Net::Result::Success
		&& lifecycle->registerHostGameListener(context, &game, &gameHandle) == Life::Result::Success;   // last: without it nothing is ever known
	if (SkCall::May(context, ShowRva, ShowBytes)) Show = reinterpret_cast<ShowFn>(context->exeBase + ShowRva);
}
auto KeysStatus() -> std::string { return !Ready ? "skill keys: off - needs D2RLoader 1.4.2 or newer" : Show == nullptr ? "skill keys: on, shown from the next game on (other game code)" : "skill keys: on"; }

auto KeysNow() -> SkillKeys {   // game thread
	bool      late = false;
	SkillKeys keys;
	{
		const std::lock_guard<std::mutex> guard(Lock);
		if (!Ready || !Known) return {};
		keys = Now;
		late = Waiting.Late(NowMs());
		Waiting.Over(keys);
	}
	if (late) Tell("But the game did not take all skill keys. The rest is done.");
	return keys;
}

auto KeysSet(const std::vector<KeyChange>& keys) -> bool {   // game thread
	KeyWait wait {keys, 0, NowMs()};
	if (!Ready || !GameNumber(wait.game)) return false;
	{
		const std::lock_guard<std::mutex> guard(Lock);
		if (!Known) return false;
		Waiting = std::move(wait);
	}
	if (Threads->runOnUiThread(Ctx, SendAll, nullptr) == D2RL::Threads::Result::Success) return true;
	const std::lock_guard<std::mutex> guard(Lock);
	Waiting = {};
	return false;
}

auto KeysText(const SkillKeys& keys) -> std::string {   // "1 Teleport, 2 Attack (left), 4 item"
	std::string text;
	for (std::size_t i = 0; i < keys.size(); ++i) {
		if (keys[i].skill == KeyEmpty) continue;
		const auto name = keys[i].skill == KeyLeave ? std::string("left alone") : SkillName(keys[i].skill);
		text += (text.empty() ? "" : ", ") + std::to_string(i + 1) + " " + (name.empty() ? "skill " + std::to_string(keys[i].skill) : name) + (keys[i].left ? " (left)" : "");
	}
	return text.empty() ? "none" : text;
}

// The names of the skill keys for the page Skills. The loader tells nobody the game's own controls, but the game keeps them beside the save: <character>.key = 2 bytes,
// then 10 bytes for each key: u32 action, u16 Windows key number (0xFFFF = none), u16 1 = the first / 0 = the second key of that action, u16 0. Skill 1 to 8 = the
// actions 14 to 21, 9 to 16 = 46 to 53. Only read, never written; when anything is not as expected: F1 to F8, as the game has it at first.
auto KeyText(std::uint32_t key) -> std::string {
	if ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z')) return std::string(1, static_cast<char>(key));
	if (key >= 0x70 && key <= 0x87) return "F" + std::to_string(key - 0x6F);
	if (key >= 0x60 && key <= 0x69) return "N" + std::to_string(key - 0x60);   // short: it stands in the corner of an icon
	if (key >= 0x100 && key <= 0x102) return "M" + std::to_string(key - 0xFD);   // the third mouse button and those after it
	struct Named { std::uint32_t key; const char* name; };
	for (const Named& one : {Named {0x08, "Back"}, {0x09, "Tab"}, {0x0D, "Enter"}, {0x10, "Shift"}, {0x11, "Ctrl"}, {0x12, "Alt"}, {0x14, "Caps"}, {0x20, "Space"}, {0x21, "PgUp"}, {0x22, "PgDn"}, {0x23, "End"}, {0x24, "Home"},
		{0x25, "Left"}, {0x26, "Up"}, {0x27, "Right"}, {0x28, "Down"}, {0x2D, "Ins"}, {0x2E, "Del"}, {0x6A, "N*"}, {0x6B, "N+"}, {0x6D, "N-"}, {0x6E, "N."}, {0x6F, "N/"}}) if (one.key == key) return one.name;
#ifdef _WIN32
	if (const UINT sign = MapVirtualKeyW(key, MAPVK_VK_TO_CHAR) & 0x7FFF; key < 0x100 && sign > 32 && sign < 127) return std::string(1, static_cast<char>(sign));   // the signs of this keyboard
#endif
	return "";
}
auto KeyNames() -> std::array<std::string, KeyCount> {
	std::array<std::string, KeyCount> names {{"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8"}};
	try {
		D2RL::UnitHandle        me = D2RL::InvalidUnitHandle;
		D2RL::Units::PlayerInfo info {};
		info.structSize = D2RL::Units::PlayerInfoSize;
		const auto* const api = Ctx->GetApi();
		std::uint32_t     size = 0;
		if (Units->getLocalPlayer(Ctx, &me) != D2RL::Units::Result::Success || Units->getPlayerInfo(Ctx, me, &info) != D2RL::Units::Result::Success || info.name[0] == 0) return names;
		if (!D2RL::HasPluginApiField(api, D2RL::PluginApiGetStoragePathFieldEnd) || api->getStoragePath(Ctx, D2RL::Storage::Kind::SaveFolder, nullptr, 0, &size) != D2RL::Storage::Result::BufferTooSmall || size < 2 || size > 32'767) return names;
		std::wstring folder(size, L'\0');
		if (api->getStoragePath(Ctx, D2RL::Storage::Kind::SaveFolder, folder.data(), size, &size) != D2RL::Storage::Result::Success) return names;
		const std::string name = info.name;
		std::ifstream     file(std::filesystem::path(folder.c_str()) / std::filesystem::path(std::u8string(name.begin(), name.end()) + u8".key"), std::ios::binary);
		const std::string bytes {std::istreambuf_iterator<char>(file), {}};
		const auto        word = [&](std::size_t at) { return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at])) | static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 1])) << 8; };
		std::array<std::array<std::uint32_t, 2>, KeyCount> keys;
		for (auto& both : keys) both.fill(0xFFFF);
		int found = 0;
		for (std::size_t at = 2; at + 10 <= bytes.size(); at += 10) {
			const std::uint32_t action = word(at) | word(at + 2) << 16, first = word(at + 6);
			const int           skill = action >= 14 && action <= 21 ? static_cast<int>(action) - 14 : action >= 46 && action <= 53 ? static_cast<int>(action) - 38 : -1;
			if (action > 1000 || first > 1) break;   // the end of this list
			if (skill < 0) continue;
			keys[static_cast<std::size_t>(skill)][1 - first] = word(at + 4);
			++found;
		}
		if (found != 2 * KeyCount) {
			Ctx->LogInfo(("Armory: the keys of the skills are not known (" + std::to_string(bytes.size()) + " bytes, " + std::to_string(found) + " found), F1 to F8 are shown.").c_str());
			return names;
		}
		for (std::size_t i = 0; i < names.size(); ++i) names[i] = KeyText(keys[i][0] != 0xFFFF ? keys[i][0] : keys[i][1]);
	} catch (...) {
	}
	return names;
}

}  // namespace Armory
