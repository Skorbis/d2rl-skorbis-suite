// Skorbis Merc Bundle - no gear of a mercenary gets lost. The host moves it inside item transactions (all or nothing per item):
//   return_gear        worn in a slot that is switched off -> into the inventory, as soon as the mercenary appears. No room = he keeps it.
//   hire_to_inventory  a new mercenary replaces the old one -> the old one's gear goes into the inventory, the rest on the ground.
//                      With D2RLoader's option drop_mercenary_equipment_on_hire the loader drops it all and we pick up what fits after the
//                      hire. Never move that gear before: the loader has planned its drop by then and the game hangs. With the option
//                      off nothing is planned and the game would destroy the gear, so we move it before the hire.
// Only in a game with one player: the loader does not say whose mercenary is whose.

#include "merc.h"
#include "several_texts.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <map>
#include <mutex>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

namespace Act = D2RL::ItemInteractions;
namespace Itm = D2RL::Items;

const D2RL::PluginContext*      Ctx     = nullptr;
const D2RL::ItemService*        ItemSvc = nullptr;
const D2RL::ChatCommandService* Chat    = nullptr;

bool             Ready = false, HireReady = false;
std::atomic_bool ToldNoRoom {false};   // once per game

auto On(const char* key) -> bool { return Ready && CfgBool("bundle", "enabled", true) && CfgBool("gear_keeper", "enabled", true) && CfgBool("gear_keeper", key, true); }

// ---- chat lines: the game clears the chat while a character enters, so a line from the first seconds waits ------------------------------

using Clock = std::chrono::steady_clock;
std::mutex               ChatLock;
std::vector<std::string> Lines;
Clock::time_point        Entered {};
bool                     Pumping = false;

// the game refuses a line of more than 255 bytes: a longer text goes on in the next line, cut at a space
void PostInParts(std::string text) {
	constexpr std::size_t Most = 240;
	while (!text.empty()) {
		std::size_t cut = text.size();
		if (cut > Most) {
			cut = text.rfind(' ', Most);
			if (cut == std::string::npos || cut == 0) cut = Most;
		}
		const std::string part = text.substr(0, cut);
		text.erase(0, text.find_first_not_of(' ', cut) == std::string::npos ? text.size() : text.find_first_not_of(' ', cut));
		if (const auto r = Chat->postLocalLine(Ctx, part.c_str()); r != D2RL::ChatCommands::Result::Success)
			Ctx->LogInfo(("Chat line not shown, result " + std::to_string(static_cast<unsigned>(r)) + ": " + part).c_str());
	}
}

void __cdecl PumpChat(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<std::string> now;
		{
			std::lock_guard<std::mutex> guard(ChatLock);
			if (Clock::now() - Entered < std::chrono::seconds(6) && Threads->runOnUiThread(Ctx, PumpChat, nullptr) == D2RL::Threads::Result::Success) return;
			now.swap(Lines);
			Pumping = false;
		}
		for (const auto& line : now) PostInParts(line);
	} catch (...) {
	}
}

void Tell(const std::string& text) {
	Ctx->LogInfo(text.c_str());
	if (Chat == nullptr) return;
	std::lock_guard<std::mutex> guard(ChatLock);
	Lines.push_back(text);
	if (!Pumping) Pumping = Threads->runOnUiThread(Ctx, PumpChat, nullptr) == D2RL::Threads::Result::Success;
}

// ---- moving -----------------------------------------------------------------------------------------------------------------------

auto Player(D2RL::UnitHandle& unit, D2RL::PlayerHandle& player) -> bool {
	return Units->getLocalPlayer(Ctx, &unit) == D2RL::Units::Result::Success && Units->toPlayerHandle(Ctx, unit, &player) == D2RL::Units::Result::Success;
}

auto Place(D2RL::PlayerHandle player, D2RL::UnitHandle owner, D2RL::UnitHandle piece, Itm::ItemContainer where) -> Itm::Result {
	Itm::ExistingItemOperation op {};
	op.structSize       = Itm::ExistingItemOperationSize;
	op.kind             = Itm::ExistingItemOperationKind::Place;
	if (Units->toItemHandle(Ctx, piece, &op.item) != D2RL::Units::Result::Success) return Itm::Result::NotFound;
	op.place            = {};
	op.place.structSize = Itm::ItemPlaceSize;
	op.place.owner      = where == Itm::ItemContainer::Ground ? D2RL::InvalidUnitHandle : owner;
	op.place.container  = where;
	const Itm::ExistingItemTransaction tx {Itm::ExistingItemTransactionSize, 0, player, 1, 0, &op};
	Itm::ExistingItemTransactionResult result {};
	result.structSize = Itm::ExistingItemTransactionResultSize;
	return ItemSvc->executeExistingItemTransaction(Ctx, &tx, &result);
}

auto ToInventory(D2RL::PlayerHandle player, D2RL::UnitHandle owner, D2RL::UnitHandle piece) -> Itm::Result {
	return Place(player, owner, piece, Itm::ItemContainer::Inventory);
}

void Add(std::string& list, int bodyLocation) { list += (list.empty() ? "" : ", ") + BodyName(bodyLocation); }

void LogRefused(int bodyLocation, Itm::Result r) {
	Ctx->LogInfo(("Gear keeper: " + BodyName(bodyLocation) + " did not go into the inventory (" + (r == Itm::Result::NoSpace ? std::string("no room") : "result " + std::to_string(static_cast<unsigned>(r))) + ").").c_str());
}

// ---- a slot that is switched off ------------------------------------------------------------------------------------------------

void __cdecl ReturnGear(const D2RL::PluginContext*, void*) noexcept {
	try {
		if (!On("return_gear") || !AloneInGame(Ctx)) return;
		D2RL::UnitHandle local = D2RL::InvalidUnitHandle;
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		if (!Player(local, player)) return;
		std::string back, stays;
		for (const auto& merc : FindMercs(Ctx)) SeveralAs(merc.id, [&] {
			for (const auto& piece : GearOf(Ctx, merc)) {
				if (!SlotOff(piece.bodyLocation)) continue;
				const auto r = ToInventory(player, local, piece.unit);
				Add(r == Itm::Result::Success ? back : stays, piece.bodyLocation);
				if (r != Itm::Result::Success) LogRefused(piece.bodyLocation, r);
			}
		});
		if (!back.empty()) Tell("Mercenary: slot switched off, back in your inventory: " + back + ".");
		if (!stays.empty() && !ToldNoRoom.exchange(true)) Tell("Mercenary: slot switched off, but no room in your inventory for: " + stays + ". Make room and enter the game again.");
	} catch (...) {
	}
}

// One call for each reason and no "queued" flag: the loader throws the call away when the game ends, and the flag would stay.
void QueueReturn() noexcept { (void)Threads->runOnGameThread(Ctx, ReturnGear, nullptr); }

// a mercenary appears: game entered, resurrected, hired, act changed
void __cdecl OnUnitAppeared(const D2RL::PluginContext* context, const D2RL::Lifecycle::UnitAppearedEvent* event, void*) noexcept {
	D2RL::Units::MonsterInfo info {};
	info.structSize = D2RL::Units::MonsterInfoSize;
	if (Units->getMonsterInfo(context, event->unit, &info) == D2RL::Units::Result::Success && info.hirelingAct != 0) QueueReturn();
}

// something was put on (Ctrl + Click can reach a slot that is switched off)
void __cdecl OnItemChange(const D2RL::PluginContext*, const Act::ItemChangeEvent* event, void*) noexcept {
	if (event->to.container == Itm::ItemContainer::Equipment && event->to.owner != event->player && SlotOff(static_cast<int>(event->to.x))) QueueReturn();
}

void __cdecl OnHostPlayer(const D2RL::PluginContext*, const D2RL::Lifecycle::HostPlayerEvent*, void*) noexcept {
	ToldNoRoom.store(false);
	std::lock_guard<std::mutex> guard(ChatLock);
	Entered = Clock::now();
}

// ---- hiring a new one -------------------------------------------------------------------------------------------------------------

std::vector<MercItem> OldGear;       // game thread: what the replaced one wore
int                   Waits = 0;

// the loader's option, from its own settings file (no function for it); missing = its default, on
auto LoaderDropsGear() -> bool {
#ifdef _WIN32
	wchar_t path[MAX_PATH * 4] {};
	const DWORD length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
	std::wstring file(path, length);
	const std::size_t slash = file.find_last_of(L"\\/");
	if (slash == std::wstring::npos) return true;
	std::ifstream in(file.substr(0, slash) + L"\\d2rloader\\config\\d2rloader.toml");
	for (std::string line; std::getline(in, line);) {
		const std::size_t at = line.find_first_not_of(" \t");
		if (at == std::string::npos || line.compare(at, 33, "drop_mercenary_equipment_on_hire ") != 0) continue;
		return line.substr(0, line.find('#')).find("false") == std::string::npos;
	}
#endif
	return true;
}

void TellMoved(const std::string& inventory, const std::string& ground) {
	if (!inventory.empty()) Tell("Mercenary: the old one's gear is in your inventory: " + inventory + ".");
	if (!ground.empty()) Tell("Mercenary: no room in your inventory, on the ground next to you: " + ground + ".");
}

// before the hire when the loader drops nothing itself, and before a dismissal; false = a piece is still worn
auto MoveGearNow(const std::vector<MercItem>& gear, const char* failed) -> bool {
	D2RL::UnitHandle local = D2RL::InvalidUnitHandle;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (!Player(local, player)) return false;
	std::string inventory, ground, stays;
	for (const auto& piece : gear) {
		auto r = ToInventory(player, local, piece.unit);
		if (r == Itm::Result::Success) { Add(inventory, piece.bodyLocation); continue; }
		LogRefused(piece.bodyLocation, r);
		r = Place(player, local, piece.unit, Itm::ItemContainer::Ground);
		Add(r == Itm::Result::Success ? ground : stays, piece.bodyLocation);
	}
	TellMoved(inventory, ground);
	if (!stays.empty()) Tell(std::string("Mercenary: ") + failed + ", this gear has nowhere to go: " + stays + ".");
	return stays.empty();
}

// the next game updates after the hire: the dropped gear goes from the ground into the inventory
void __cdecl PickUpGear(const D2RL::PluginContext*, void*) noexcept {
	try {
		D2RL::UnitHandle local = D2RL::InvalidUnitHandle;
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		if (!Player(local, player)) { OldGear.clear(); return; }
		std::vector<MercItem> dropped;
		for (const auto& piece : OldGear) {
			Itm::ItemInfo info {};
			info.structSize = Itm::ItemInfoSize;
			D2RL::ItemHandle item = D2RL::InvalidItemHandle;
			if (Units->toItemHandle(Ctx, piece.unit, &item) == D2RL::Units::Result::Success && ItemSvc->getItemInfo(Ctx, item, &info) == Itm::Result::Success
				&& info.container == Itm::ItemContainer::Ground) dropped.push_back(piece);
		}
		if (dropped.empty() && ++Waits < 25 && Threads->runOnGameThread(Ctx, PickUpGear, nullptr) == D2RL::Threads::Result::Success) return;   // not yet
		OldGear.clear();
		std::string inventory, ground;
		for (const auto& piece : dropped) {
			const auto r = ToInventory(player, local, piece.unit);
			Add(r == Itm::Result::Success ? inventory : ground, piece.bodyLocation);
			if (r != Itm::Result::Success) LogRefused(piece.bodyLocation, r);
		}
		TellMoved(inventory, ground);
	} catch (...) {
	}
}

auto __cdecl OnNpcService(const D2RL::PluginContext*, const D2RL::World::NpcServiceEvent* event, D2RL::World::OperationEdit* decision, void*) noexcept -> D2RL::World::Result {
	if (event->kind != D2RL::World::NpcServiceKind::Hire) return D2RL::World::Result::Success;
	if (SeveralHireAdds()) return D2RL::World::Result::Success;   // nobody goes, nobody's gear moves
	try {
		if (!On("hire_to_inventory") || !AloneInGame(Ctx)) return D2RL::World::Result::Success;
		OldGear.clear();
		Waits = 0;
		std::uint32_t named = 0;   // with several only the one who goes
		const bool    one   = SeveralNamed(&named);
		for (const auto& merc : FindMercs(Ctx)) if (!one || merc.id == named) for (const auto& piece : GearOf(Ctx, merc)) OldGear.push_back(piece);
		if (OldGear.empty()) return D2RL::World::Result::Success;
		if (!LoaderDropsGear()) {
			if (!MoveGearNow(OldGear, "not hired")) decision->action = D2RL::World::OperationDecision::Deny;
			OldGear.clear();
			return D2RL::World::Result::Success;
		}
		(void)Threads->runOnGameThread(Ctx, PickUpGear, nullptr);
	} catch (...) {
	}
	return D2RL::World::Result::Success;
}

}  // namespace

auto KeeperTakeGear(std::uint32_t merc) -> bool {
	if (!Ready || !AloneInGame(Ctx)) return false;
	for (const auto& one : FindMercs(Ctx)) {
		if (one.id != merc) continue;
		bool bare = false;
		SeveralAs(merc, [&] { bare = MoveGearNow(GearOf(Ctx, one), "not dismissed") && GearOf(Ctx, one).empty(); });
		return bare;
	}
	return false;
}

void KeeperTell(const std::string& text) { Tell(text); }

auto KeeperReplaceText() -> std::vector<std::string> {
	if (HireReady && On("hire_to_inventory")) return {Txt::GearToInventory, Txt::GearRestFalls};
	if (LoaderDropsGear()) return {Txt::GearFalls, Txt::GearNextToYou};
	return {Txt::GearIsDeleted, Txt::GearTakeItOff};
}

void KeeperForEachItem(const std::function<void(const Itm::ItemInfo&)>& visit) {
	D2RL::UnitHandle local = D2RL::InvalidUnitHandle;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (!Ready || !Player(local, player)) return;
	const auto mercs = FindMercs(Ctx);
	D2RL::Units::UnitQuery query {};
	query.structSize = D2RL::Units::UnitQuerySize;
	query.kindMask   = D2RL::Units::KindItem;
	query.classId    = D2RL::Units::InvalidUnitId;
	query.owner      = D2RL::InvalidUnitHandle;
	query.center     = D2RL::InvalidUnitHandle;
	std::vector<D2RL::Units::UnitInfo> units;
	const auto collect = [](const D2RL::PluginContext*, const D2RL::Units::UnitInfo* info, void* user) noexcept -> D2RL::Units::Visit {
		try {
			static_cast<std::vector<D2RL::Units::UnitInfo>*>(user)->push_back(*info);
		} catch (...) {
			return D2RL::Units::Visit::Stop;
		}
		return D2RL::Units::Visit::Continue;
	};
	(void)Units->forEachUnit(Ctx, &query, collect, &units, nullptr);
	std::size_t unreadable = 0;
	for (const auto& one : units) {
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		D2RL::ItemHandle item = D2RL::InvalidItemHandle;
		Itm::ItemInfo info {};
		info.structSize = Itm::ItemInfoSize;
		if (Units->handleFromIdentity(Ctx, &one.identity, &unit) != D2RL::Units::Result::Success || Units->toItemHandle(Ctx, unit, &item) != D2RL::Units::Result::Success
			|| ItemSvc->getItemInfo(Ctx, item, &info) != Itm::Result::Success) { ++unreadable; continue; }
		if (info.container == Itm::ItemContainer::Ground || info.owner == local
			|| std::any_of(mercs.begin(), mercs.end(), [&](const Merc& merc) { return merc.unit == info.owner; })) visit(info);
	}
	if (unreadable > 0) Ctx->LogInfo(("Items: " + std::to_string(unreadable) + " not readable").c_str());
}

void KeeperCountItems() {
	const auto mercs = FindMercs(Ctx);
	std::map<std::string, std::vector<std::string>> places;
	std::map<std::uint32_t, int> seeds;
	std::size_t mine = 0;
	KeeperForEachItem([&](const Itm::ItemInfo& info) {
		std::string place = info.container == Itm::ItemContainer::Ground ? std::string("ground") : "player, container " + std::to_string(static_cast<unsigned>(info.container));
		for (const auto& merc : mercs) if (info.owner == merc.unit) place = "mercenary " + std::to_string(merc.id) + (merc.dead ? " (dead)" : "");
		std::string code;
		for (int i = 0; i < 4; ++i) if (const char c = static_cast<char>(info.code >> (8 * i)); c > ' ') code += c;
		++mine;
		++seeds[info.generationSeed];
		places[place].push_back(code + "#" + std::to_string(info.generationSeed));
	});
	std::string doubled;
	for (const auto& [seed, count] : seeds) if (count > 1) doubled += " #" + std::to_string(seed) + " x" + std::to_string(count);
	Ctx->LogInfo(("Items: " + std::to_string(mine) + " with the player, his mercenaries and on the ground. Same seed twice:" + (doubled.empty() ? " none" : doubled)).c_str());
	for (auto& [place, list] : places) {
		std::sort(list.begin(), list.end());
		std::string line = "Items: " + place + " = " + std::to_string(list.size()) + ":";
		for (const auto& text : list) line += " " + text;
		Ctx->LogInfo(line.c_str());
	}
}

void KeeperRefresh() noexcept {
	if (Ready) QueueReturn();
}

auto KeeperHires() -> bool { return HireReady && On("hire_to_inventory") && AloneInGame(Ctx); }

auto KeeperStatus() -> std::string {
	if (!Ready) return "Gear keeper: off - this D2RLoader lacks a service it needs (1.4.2 or newer)";
	if (!CfgBool("bundle", "enabled", true)) return "Gear keeper: off - the bundle is switched off in the settings";
	if (!CfgBool("gear_keeper", "enabled", true)) return "Gear keeper: off - switched off in the settings";
	return std::string("Gear keeper: on - gear from switched off slots ") + (On("return_gear") ? "to the inventory" : "stays (setting)")
		+ ", gear at a new hire " + (!HireReady ? "not handled (loader)" : On("hire_to_inventory") ? "to the inventory, then the ground" : "not handled (setting)");
}

void KeeperInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	using Query = D2RL::ServiceQueryResult;
	if (context->QueryService(&Chat) != Query::Success || !D2RL::HasChatCommandServiceField(Chat, D2RL::ChatCommandServicePostLocalLineFieldEnd)) Chat = nullptr;
	const D2RL::LifecycleService*       lifecycle = nullptr;
	const D2RL::ItemInteractionService* actions   = nullptr;
	const D2RL::WorldService*           world     = nullptr;
	if (Threads == nullptr || Units == nullptr || Inventory == nullptr
		|| context->QueryService(&ItemSvc) != Query::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)
		|| context->QueryService(&lifecycle) != Query::Success || !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRegisterUnitAppearedListenerFieldEnd)
		|| context->QueryService(&actions) != Query::Success || !D2RL::HasItemInteractionServiceField(actions, D2RL::ItemInteractionServiceItemChangeFieldEnd)) return;

	D2RL::Lifecycle::UnitAppearedListener appeared {};
	appeared.structSize = D2RL::Lifecycle::UnitAppearedListenerSize;
	appeared.callback   = OnUnitAppeared;
	D2RL::Lifecycle::ListenerHandle handle = 0;
	Ready = lifecycle->registerUnitAppearedListener(context, &appeared, &handle) == D2RL::Lifecycle::Result::Success;

	D2RL::Lifecycle::HostPlayerListener joined {};
	joined.structSize = D2RL::Lifecycle::HostPlayerListenerSize;
	joined.events     = D2RL::Lifecycle::HostEventBit(D2RL::Lifecycle::HostEventKind::PlayerJoined);
	joined.callback   = OnHostPlayer;
	(void)lifecycle->registerHostPlayerListener(context, &joined, &handle);

	Act::ItemChangeListener change {};
	change.structSize = Act::ItemChangeListenerSize;
	change.callback   = OnItemChange;
	change.kindMask   = 1U << static_cast<std::uint32_t>(Act::ItemChangeKind::Equipped);
	change.sideMask   = 1U << static_cast<std::uint32_t>(Act::ItemSide::Host);
	Act::ListenerHandle changeHandle = Act::InvalidHandle;
	if (actions->registerItemChangeListener(context, &change, &changeHandle) != Act::Result::Success) context->LogInfo("Gear keeper: the loader took no item listener.");

	if (context->QueryService(&world) == Query::Success && D2RL::HasWorldServiceField(world, D2RL::WorldServiceRegisterNpcServiceListenerFieldEnd)) {
		D2RL::World::NpcServiceListenerRegistration hire {};
		hire.structSize = D2RL::World::NpcServiceListenerRegistrationSize;
		hire.callback   = OnNpcService;
		D2RL::World::ListenerHandle hireHandle = 0;
		HireReady = world->registerNpcServiceListener(context, &hire, &hireHandle) == D2RL::World::Result::Success;
	}
}
