// Skorbis QoL Bundle - Deposit: every rune, gem and material in the inventory (and in a Horadric Cube that lies there) goes
// into the stash's Socketables / Materials tabs, in one action. Hotkey (Controls > Skorbis, default Shift+D), inventory
// button (button.cpp), by itself (auto_deposit.cpp) or console "skqol deposit". Only while the stash is open.
//
// After RuffnecKk's Bulk Currency Deposit / Automatic Materials Deposit (MIT, licenses/LICENSE-RuffnecKk-D2RLoader-Suite.txt):
// which items count, the cube rule and the list of dialogs that block it. The moves themselves are D2RLoader's own
// (D2RLoader 1.4.2+), so this file calls no game function of its own.
//
// Everything at once: the host puts all items into the stash in ONE item transaction (all or nothing, never over the cursor).
// When that is not possible - a guest in a TCP/IP game, or the transaction is refused - the items go one at a time with
// Inventory::requestItemMove: the next move starts only after the loader reports the last one as Applied; any other answer
// ends the run. Both ways leave out what the stash has no room for BEFORE anything moves.
// The host counts the stacks before and after. Should they ever differ from what they must be, Deposit stops until the next start, also by itself.
// Everything except DepositRequest / DepositCheck / BatchOnGame runs on the UI thread.

#include "armory.h"
#include "deposit_say.h"
#include "qol.h"
#include "settings_model.h"
#include "stash_stack.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace {

namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;
using Clock = std::chrono::steady_clock;

constexpr std::uint32_t CubeCode      = 0x20786F62;   // "box "
constexpr std::uint32_t RejuvCode     = 0x20737672;   // "rvs "
constexpr std::uint32_t FullRejuvCode = 0x206C7672;   // "rvl "

const D2RL::PluginContext*    Ctx       = nullptr;
const D2RL::InventoryService* Inventory = nullptr;
const D2RL::UnitService*      Units     = nullptr;
const D2RL::InputService*     Input     = nullptr;
const D2RL::ItemService*      ItemSvc   = nullptr;   // null = only one at a time
D2RL::Input::ActionHandle     Action    = D2RL::Input::InvalidHandle;

bool        Ready = false;
std::string NotReady = "not started";   // why, when not Ready
std::atomic_bool Queued {false};
std::atomic_bool Stopped {false};       // counts were not what they must be: off until the next start

std::mutex  LastLock;
std::string Last = "none yet";

struct Candidate {
	D2RL::ItemHandle item;
	std::uint32_t    classId;
	std::int32_t     quantity;
	bool             inCube;
};

// The one running deposit (UI thread only).
struct Run {
	bool                   active = false;
	std::uint64_t          id = 0;
	std::string            source;
	std::vector<Candidate> items;
	std::size_t            next = 0;
	SkDeposit::Outcome     out;        // moved, no room, not readable
	int                    gone = 0;
	Clock::time_point      start {}, lastStep {};
	std::uint64_t          game = 0;
};
Run Current;
std::uint64_t RunCounter = 0;

// A run ends with its game: the loader throws away what waits for the host then, and no answer comes. The same when there is none far beyond the
// loader's own time limit.
auto Running() noexcept -> bool {
	std::uint64_t game = 0;
	return Current.active && GameNumber(game) && game == Current.game && Clock::now() - Current.lastStep < std::chrono::seconds(40);
}

void SetLast(const std::string& text) {   // logs it, but the same refusal only once in a row
	{
		std::lock_guard<std::mutex> guard(LastLock);
		if (Last == text) return;
		Last = text;
	}
	Ctx->LogInfo(("Deposit: " + text).c_str());
}

// ---- may it run? ----------------------------------------------------------------------------------------------------------

auto PanelVisible(const char* name) -> bool {
	D2RL::Widgets::WidgetHandle panel = D2RL::Widgets::InvalidHandle;
	if (Widgets == nullptr || Widgets->findPanel(Ctx, name, &panel) != D2RL::Widgets::Result::Success) return false;
	D2RL::Widgets::State state {};
	const bool visible = Widgets->getWidgetState(Ctx, panel, &state) == D2RL::Widgets::Result::Success && state.visible;
	(void)Widgets->releaseHandle(Ctx, panel);
	return visible;
}

// nullptr = nothing in the way, else what blocks it (console = started from the console, which is a text box itself)
auto Blocker(bool console) -> const char* {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success) return "the UI state could not be read";
	if (!console && (state.flags & (D2RL::Panels::UiChatOpen | D2RL::Panels::UiTextEntryActive)) != 0) return "a text box is open";
	if ((state.flags & (D2RL::Panels::UiNpcDialogOpen | D2RL::Panels::UiPauseMenuOpen | D2RL::Panels::UiBlocksWorldActions)) != 0) return "a menu or dialog is open";
	static constexpr const char* Dialogs[] = {
		"ChatPanel", "TextInputModal", "DropGoldModal", "ConfirmationModal", "ButtonBindingModal", "KeyBindingDefaultsModal", "AddFriendModal",
		"LootFilterRenameProfileModal", "LootFilterExportProfileModal", "LootFilterDeleteProfileModal", "LootFilterNewProfileModal",
		"LootFilterImportProfileModal", "LootFilterRenameRuleModal", "LootFilterCopyRuleModal", "LootFilterDeleteRuleModal",
	};
	for (const char* name : Dialogs) {
		if (PanelVisible(name)) return "a dialog is open";
	}
	return nullptr;
}

auto CursorEmpty(D2RL::PlayerHandle player) -> bool {
	D2RL::ItemHandle item = D2RL::InvalidItemHandle;
	return Inventory->getCursorItem(Ctx, player, &item) == Inv::Result::NotFound;
}

// ---- what can be moved? -----------------------------------------------------------------------------------------------------

struct Listed { D2RL::ItemHandle item; D2RL::UnitHandle unit; std::uint32_t code; std::int32_t quantity; Itm::ItemContainer container; };

auto __cdecl CollectItem(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* userData) noexcept -> Inv::IterationAction {
	try {
		static_cast<std::vector<Listed>*>(userData)->push_back({item->handle, item->unit, item->code, item->quantity, item->container});
	} catch (...) {
		return Inv::IterationAction::Stop;
	}
	return Inv::IterationAction::Continue;
}

auto Collect(D2RL::PlayerHandle player, bool withCube, std::vector<Candidate>& out) -> bool {
	const Inv::ItemFilter filter {
		.structSize    = Inv::ItemFilterSize,
		.flags         = 0,
		.containerMask = Itm::ContainerBit(Itm::ItemContainer::Inventory) | Itm::ContainerBit(Itm::ItemContainer::Cube),
		.reserved      = 0,
	};
	std::vector<Listed> all;
	if (Inventory->forEachInventoryItem(Ctx, player, &filter, CollectItem, &all) != Inv::Result::Success) return false;
	bool cubeHere = false;
	for (const auto& i : all) cubeHere = cubeHere || (i.code == CubeCode && i.container == Itm::ItemContainer::Inventory);
	for (const auto& i : all) {
		const bool inCube = i.container == Itm::ItemContainer::Cube;
		if (!DepositWants(i.code) || (inCube && !(withCube && cubeHere))) continue;
		std::uint32_t classId = 0;
		if (Inventory->getAdvancedStashClass(Ctx, i.unit, &classId) != Inv::Result::Success) continue;   // not a stash stackable
		out.push_back({i.item, classId, i.quantity > 0 ? i.quantity : 1, inCube});
	}
	return true;
}

// known = false: the tabs could not be read, so nobody can say if there is room
auto Room(std::uint32_t classId, Inv::AdvancedStashEntry& entry, bool& known) -> std::uint32_t {
	known = false;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	return Units->getLocalPlayer(Ctx, &player) == D2RL::Units::Result::Success ? DepositRoom(player, classId, entry, &known) : 0;
}

// ---- the run ------------------------------------------------------------------------------------------------------------------

void Finish(const char* stopped) {
	const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - Current.start).count();
	auto&       out = Current.out;
	out.stopped = stopped;
	std::string text = "(" + Current.source + ") " + std::to_string(out.moved) + " of " + std::to_string(Current.items.size()) + " moved in " + std::to_string(ms) + " ms";
	if (out.full > 0) text += ", " + std::to_string(out.full) + " left in place (stash full for them)";
	if (out.unread > 0) text += ", " + std::to_string(out.unread) + " left in place (the stash could not be read for them)";
	if (Current.gone > 0) text += ", " + std::to_string(Current.gone) + " no longer there";
	if (stopped != nullptr) text += std::string(" - stopped: ") + stopped;
	// what was done, on the screen; by itself only when something went in while the stash is open: else a player wonders where it is
	if (out.wrong || (Current.source != "console" && (Current.source != "auto" || (out.moved > 0 && StashOpen())))) StashSay(SkDeposit::Text(out).c_str());
	Current.active = false;
	Current.items.clear();
	SetLast(text + ".");
}

void Step();

void __cdecl OnMoved(const D2RL::PluginContext*, const Inv::ItemMoveResult* result, void* userData) noexcept {
	try {
		if (result == nullptr || !Current.active || Current.id != reinterpret_cast<std::uintptr_t>(userData)) return;
		Current.lastStep = Clock::now();
		switch (result->outcome) {
		case Inv::ItemMoveOutcome::Applied:   ++Current.out.moved; Step(); return;
		case Inv::ItemMoveOutcome::Refused:   Current.out.look = SkDeposit::Refused; Finish("the game refused a move - look at your cursor for the item"); return;   // half of the move can be done
		case Inv::ItemMoveOutcome::TimedOut:  Current.out.look = SkDeposit::NoAnswer; Finish("no answer from the game for the last move, the item may be in the stash or not"); return;
		case Inv::ItemMoveOutcome::Cancelled: Current.out.look = SkDeposit::YouLeft; Finish("you left the game, the last item may be in the stash or not"); return;
		}
		Current.out.look = SkDeposit::NoAnswer;
		Finish("unknown answer from the loader");
	} catch (...) {
		Current.active = false;
	}
}

// ---- everything at once -------------------------------------------------------------------------------------------------------
// The UI thread starts it, the host's game thread does it (with its own fresh look at the items), the UI thread reports it.
struct Batch { std::uint64_t id; bool withCube; int moved, full, unread; bool wrong; Itm::Result result; };
std::mutex BatchLock;
Batch      Job {};

void __cdecl BatchDone(const D2RL::PluginContext*, void*) noexcept {
	try {
		Batch done;
		{
			std::lock_guard<std::mutex> guard(BatchLock);
			done = Job;
		}
		if (!Current.active || Current.id != done.id) return;
		Current.lastStep = Clock::now();
		if (done.wrong || done.result == Itm::Result::Success) {   // wrong counts: not one move more
			Current.out.moved  = done.moved;
			Current.out.full   = done.full;
			Current.out.unread = done.unread;
			Current.out.wrong  = done.wrong;
			Finish(done.wrong ? "the stash does not hold what it must" : nullptr);
			return;
		}
		char line[96];
		std::snprintf(line, sizeof(line), "Deposit: all at once was refused (result %u), going one at a time.", static_cast<unsigned>(done.result));
		Ctx->LogInfo(line);
		Step();
	} catch (...) {
		Current.active = false;
	}
}

// game thread of the host
void __cdecl BatchOnGame(const D2RL::PluginContext*, void*) noexcept {
	Batch job;
	{
		std::lock_guard<std::mutex> guard(BatchLock);
		job = Job;
	}
	job.result = Itm::Result::Unavailable;
	try {
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		std::vector<Candidate> items;
		if (!StashChronicleOnly() && Inventory->getLocalPlayer(Ctx, &player) == Inv::Result::Success && Units->handleFromPlayer(Ctx, player, &unit) == D2RL::Units::Result::Success
			&& Collect(player, job.withCube, items)) {
			std::map<std::uint32_t, std::uint32_t> room, before, more;   // class -> what still fits, how many lay there, how many go in
			std::map<std::uint32_t, bool>          known;                // class -> its stack could be read
			std::vector<Itm::ExistingItemOperation> ops;
			for (const auto& c : items) {
				Inv::AdvancedStashEntry entry {};
				const auto left = room.try_emplace(c.classId, 0);
				if (left.second) {
					left.first->second = DepositRoom(unit, c.classId, entry, &known[c.classId]);
					before[c.classId]  = entry.count;
				}
				if (!known[c.classId]) { ++job.unread; continue; }
				if (left.first->second < static_cast<std::uint32_t>(c.quantity) || ops.size() >= Itm::MaxExistingItemOperations) { ++job.full; continue; }
				left.first->second -= static_cast<std::uint32_t>(c.quantity);
				Itm::ExistingItemOperation op {};
				op.structSize       = Itm::ExistingItemOperationSize;
				op.kind             = Itm::ExistingItemOperationKind::Place;
				op.item             = c.item;
				op.place            = {};
				op.place.structSize = Itm::ItemPlaceSize;
				op.place.owner      = unit;
				op.place.container  = Itm::ItemContainer::AdvancedStash;
				ops.push_back(op);
				++more[c.classId];
			}
			if (ops.empty()) job.result = Itm::Result::Success;   // nothing fits, or nothing could be read
			else {
				const Itm::ExistingItemTransaction tx {Itm::ExistingItemTransactionSize, 0, player, static_cast<std::uint32_t>(ops.size()), 0, ops.data()};
				Itm::ExistingItemTransactionResult result {};
				result.structSize = Itm::ExistingItemTransactionResultSize;
				job.result = ItemSvc->executeExistingItemTransaction(Ctx, &tx, &result);
				job.moved  = job.result == Itm::Result::Success ? static_cast<int>(ops.size()) : 0;
				// the stacks say what happened, not the answer alone. A stack that can not be read now counts as wrong, as in Stash Upgrade
				job.wrong = true;   // should the lists below throw
				std::string wrong;
				for (const auto& [classId, count] : more) {
					Inv::AdvancedStashEntry now {};
					const bool              seen = SkStash::Stack(Inventory, Ctx, unit, classId, now);
					const std::uint32_t     must  = before[classId] + (job.moved > 0 ? count : 0);
					if (!seen || now.count != must) wrong += " class " + std::to_string(classId) + ": " + (seen ? std::to_string(now.count) : std::string("?")) + ", must be " + std::to_string(must) + ";";
				}
				job.wrong = !wrong.empty();
				if (job.wrong) Stopped.store(true);
				Ctx->LogInfo((wrong.empty() ? "Deposit: counted before and after, right." : "Deposit: STOPPED until the next start, the stash does not hold what it must (result " + std::to_string(static_cast<unsigned>(job.result)) + "):" + wrong).c_str());
			}
		}
	} catch (...) {
		job.result = Itm::Result::Unavailable;   // only the lists can throw. Before the move: one at a time. After it: the counts are not known, so it stops
		if (job.wrong) Stopped.store(true);
	}
	{
		std::lock_guard<std::mutex> guard(BatchLock);
		Job = job;
	}
	(void)Threads->runOnUiThread(Ctx, BatchDone, nullptr);
}

auto StartBatch(bool withCube) -> bool {
	if (ItemSvc == nullptr) return false;
	{
		std::lock_guard<std::mutex> guard(BatchLock);
		Job = {Current.id, withCube, 0, 0, 0, false, Itm::Result::Unavailable};
	}
	return Threads->runOnGameThread(Ctx, BatchOnGame, nullptr) == D2RL::Threads::Result::Success;   // a TCP/IP guest has no host thread
}

// ---- one at a time ------------------------------------------------------------------------------------------------------------
// Starts the next move; ends the run when nothing is left or something is in the way.
void Step() {
	while (Current.next < Current.items.size()) {
		if (!StashOpen()) { Finish("the stash was closed"); return; }
		if (StashChronicleOnly()) { Finish("only the Chronicle tab is open"); return; }
		if (const char* why = Blocker(Current.source == "console"); why != nullptr) { Finish(why); return; }
		const Candidate c = Current.items[Current.next++];
		Inv::AdvancedStashEntry entry {};
		bool known = false;
		if (Room(c.classId, entry, known) < static_cast<std::uint32_t>(c.quantity)) { ++(known ? Current.out.full : Current.out.unread); continue; }
		Inv::ItemMoveRequest rq {};
		rq.structSize        = Inv::ItemMoveRequestSize;
		rq.item              = c.item;
		rq.target.structSize = Itm::ItemPlaceSize;
		rq.target.container  = Itm::ItemContainer::AdvancedStash;
		rq.target.placement  = Itm::Placement::Automatic;
		rq.callback          = OnMoved;
		rq.userData          = reinterpret_cast<void*>(static_cast<std::uintptr_t>(Current.id));
		std::uint64_t requestId = 0;
		const auto r = Inventory->requestItemMove(Ctx, &rq, &requestId);
		if (r == Inv::Result::Success) return;   // OnMoved goes on
		if (r == Inv::Result::StaleHandle || r == Inv::Result::NotFound) { ++Current.gone; continue; }
		if (r == Inv::Result::NoSpace) { ++Current.out.full; continue; }
		if (r == Inv::Result::Conflict) { Finish("the cursor holds an item or another move is running"); return; }
		char why[64];
		std::snprintf(why, sizeof(why), "the loader did not take a move (result %u)", static_cast<unsigned>(r));
		Finish(why);
		return;
	}
	Finish(nullptr);
}

void Start(const char* source) {
	const std::string from = std::string("(") + source + ") ";
	const bool byItself = std::strcmp(source, "auto") == 0;   // auto deposit: quiet unless something was moved, the cube is left alone
	const auto refuse = [&](const std::string& why) { if (!byItself) SetLast(from + why); };
	if (!DepositOn()) { refuse(DepositStatus() + "."); return; }
	if (Running()) return;   // pressing again does nothing
	if (byItself && Armory::Busy()) return;   // its window took the place of the stash, or an Equip is running: at the next opening
	Current.active = false;
	const auto tell = [&](const char* text) { if (!byItself && std::strcmp(source, "console") != 0) StashSay(text); };   // the player pressed the key or the button
	if (Stopped.load()) {
		refuse("refused - " + DepositStatus() + ".");
		tell(SkDeposit::Stopped);
		return;
	}
	if (!StashOpen()) {
		refuse("refused - open the stash first.");
		tell("Open your stash first.");
		return;
	}
	if (StashChronicleOnly()) {
		refuse("refused - only the Chronicle tab is open here (Stash Anywhere).");
		if (!byItself) StashSay("Only Chronicle items go in here. The rest: at your stash chest.");
		return;
	}
	if (const char* why = Blocker(std::strcmp(source, "console") == 0); why != nullptr) { refuse(std::string("refused - ") + why + "."); return; }
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success) { refuse("refused - no player."); return; }
	if (!CursorEmpty(player)) {
		refuse("refused - the cursor holds an item.");
		tell("Put the item in your hand down first.");
		return;
	}
	const bool withCube = !byItself && CfgBool("deposit", "include_cube_contents", true);
	Run run;
	if (!Collect(player, withCube, run.items)) { refuse("refused - the inventory could not be read."); return; }
	if (run.items.empty()) {
		refuse("nothing to deposit.");
		tell("Nothing to put into the stash.");
		return;
	}
	run.active = true;
	run.id     = ++RunCounter;
	run.source = source;
	(void)GameNumber(run.game);
	run.start  = run.lastStep = Clock::now();
	Current = std::move(run);
	if (!StartBatch(withCube)) Step();
}

void __cdecl StartOnUi(const D2RL::PluginContext*, void* userData) noexcept {
	Queued.store(false);
	try {
		Start(static_cast<const char*>(userData));
	} catch (...) {
		Current.active = false;
		Ctx->LogInfo("Deposit: stopped by an internal error.");
	}
}

// ---- "skqol check" ---------------------------------------------------------------------------------------------------------------

void Say(const std::string& text) {
	Ctx->WriteConsoleMessage(text.c_str());
	Ctx->LogInfo(text.c_str());
}

void __cdecl CheckOnUi(const D2RL::PluginContext*, void*) noexcept {
	try {
		if (!DepositOn()) { Say(DepositStatus()); return; }
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		std::vector<Candidate> items;
		if (Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success || !Collect(player, CfgBool("deposit", "include_cube_contents", true), items)) { Say("Deposit check: not in a game."); return; }
		const char* why = Blocker(true);
		Say("Deposit check: stash " + std::string(StashOpen() ? "open" : "closed") + ", cursor " + (CursorEmpty(player) ? "empty" : "holds an item") + ", "
			+ (why != nullptr ? why : "nothing in the way") + ", " + std::to_string(items.size()) + " item(s) for the stash:");
		std::map<std::uint32_t, std::pair<int, int>> byClass;   // class -> in the inventory, in the cube
		for (const auto& c : items) (c.inCube ? byClass[c.classId].second : byClass[c.classId].first) += c.quantity;
		for (const auto& [classId, n] : byClass) {
			Inv::AdvancedStashEntry e {};
			bool       known = false;
			const auto room  = Room(classId, e, known);
			Say("  item class " + std::to_string(classId) + ": inventory " + std::to_string(n.first) + ", cube " + std::to_string(n.second) + ", stash "
				+ (known ? std::to_string(e.count) + " of " + std::to_string(e.capacity) + ", room for " + std::to_string(room) : std::string("could not be read")));
		}
	} catch (...) {
		Ctx->LogInfo("Deposit check: failed.");
	}
}

auto __cdecl OnAction(const D2RL::PluginContext*, const D2RL::Input::ActionEvent* event, void*) noexcept -> D2RL::Input::ActionResult {
	if (event == nullptr || event->action != Action || event->kind != D2RL::Input::ActionEventKind::Pressed) return D2RL::Input::ActionResult::Ignored;
	return DepositRequest("hotkey") ? D2RL::Input::ActionResult::Handled : D2RL::Input::ActionResult::Ignored;
}

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	if (context->QueryService(&Inventory) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServiceItemMoveFieldEnd)
		|| context->QueryService(&Units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetLocalPlayerFieldEnd)
		|| Panels == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetContainerViewFieldEnd) || Threads == nullptr) {
		return "needs D2RLoader 1.4.2 or newer";
	}
	return nullptr;
}

}  // namespace

auto StashOpen() noexcept -> bool {
	if (Panels == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetContainerViewFieldEnd)) return false;
	D2RL::Panels::ContainerView view {};
	view.structSize = D2RL::Panels::ContainerViewSize;
	if (Panels->getContainerView(Ctx, &view) != D2RL::Panels::Result::Success) return false;
	return view.kind == D2RL::Panels::ContainerKind::PersonalStash || view.kind == D2RL::Panels::ContainerKind::SharedStash
		|| view.kind == D2RL::Panels::ContainerKind::AdvancedStash;
}

auto DepositBlocker(bool console) noexcept -> const char* { return Blocker(console); }
auto DepositReady() noexcept -> bool { return Ready; }
auto DepositBusy() noexcept -> bool { return Running(); }
auto DepositOn() noexcept -> bool { return Ready && CfgBool("bundle", "enabled", true) && CfgBool("deposit", "enabled", true); }
auto DepositStopped() noexcept -> bool { return Stopped.load(); }
auto DepositStatus() -> std::string {
	if (Stopped.load()) return "Deposit: STOPPED until the next start - counts were not what they must be, see the log";
	return DepositOn() ? "Deposit: on" : "Deposit: off - " + (Ready ? std::string("switched off in the settings") : NotReady);
}
auto DepositWants(std::uint32_t code) noexcept -> bool {
	if (code == CubeCode) return false;
	if (code == RejuvCode) return CfgBool("deposit", "rejuvenation_potions", true);
	if (code == FullRejuvCode) return CfgBool("deposit", "full_rejuvenation_potions", true);
	return true;
}
auto DepositRoom(D2RL::UnitHandle player, std::uint32_t classId, Inv::AdvancedStashEntry& entry, bool* known) noexcept -> std::uint32_t {
	const bool read = SkStash::Stack(Inventory, Ctx, player, classId, entry);
	if (known != nullptr) *known = read;
	return read ? SkStash::Room(entry) : 0;
}
auto DepositLast() -> std::string {
	std::lock_guard<std::mutex> guard(LastLock);
	return Last;
}

auto DepositRequest(const char* source) noexcept -> bool {
	if (!DepositOn()) return false;
	if (Queued.exchange(true)) return true;
	if (Threads->runOnUiThread(Ctx, StartOnUi, const_cast<char*>(source)) == D2RL::Threads::Result::Success) return true;
	Queued.store(false);
	return false;
}

auto DepositCheck() noexcept -> bool {
	return Threads != nullptr && Threads->runOnUiThread(Ctx, CheckOnUi, nullptr) == D2RL::Threads::Result::Success;
}

static auto SettingsPage() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		E("Deposit by itself", "deposit", "auto_deposit", "off", {{"off", "Off"}, {"stash_open", "Stash open"}, {"after_pickup", "After pickup"}}),
		X("Stash open: as soon as you open the stash."),
		X("After pickup: straight from the ground into the stash,"), X("wherever you are. A full stack stays in the inventory."),
		B("Deposit button", "deposit", "inventory_button", "true"),
		X("The hotkey works either way (default Shift+D):"), X("Options > Controls > Skorbis."),
		B("Also out of the Horadric Cube", "deposit", "include_cube_contents", "true"),
		X("When the cube is in your inventory. Never by itself."),
		H("Potions the stash takes too"),
		B("Rejuvenation Potions", "deposit", "rejuvenation_potions", "true"),
		B("Full Rejuvenation Potions", "deposit", "full_rejuvenation_potions", "true"),
		X("Potions in the belt always stay."),
	};
}
void DepositSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Deposit",
		.desc = "Runes, gems + materials into the stash",
		.enSection = "deposit",
		.enKey = "enabled",
		.items = SettingsPage,
	});
}

void DepositInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (const char* why = WhyNot(context); why != nullptr) {
		NotReady = why;
		return;
	}
	Ready = true;
	if (context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)) ItemSvc = nullptr;
	if (context->QueryService(&Input) != D2RL::ServiceQueryResult::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceRequiredSize)) {
		context->LogInfo("Deposit: no hotkey (this D2RLoader has no input service).");
		return;
	}
	// The default context (World) keeps the hotkey quiet while a text box has the keys.
	D2RL::Input::ActionRegistration action {};
	action.structSize       = D2RL::Input::ActionRegistrationSize;
	action.logicalId        = "deposit_materials";
	action.displayName      = "Deposit materials";
	action.category         = "Skorbis";
	action.defaultPrimary   = {D2RL::Input::Key::D, D2RL::Input::Modifier::Shift};
	action.defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None};
	action.callback         = OnAction;
	if (Input->registerAction(context, &action, &Action) != D2RL::Input::Result::Success) context->LogInfo("Deposit: the hotkey could not be registered.");
}
