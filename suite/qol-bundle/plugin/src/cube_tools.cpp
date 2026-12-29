// Skorbis QoL Bundle - Cube Tools: the Horadric Cube without opening it. SDK only. Three switches:
//   Into the closed cube   Ctrl + Shift + left click on an item in the inventory, or the player's own key (Controls > Skorbis, no key at first) held + left
//                          click on an item in the inventory or the stash
//   Empty the cube         Shift + right click on the cube: everything inside goes into the inventory, what does not fit stays inside
//   Inventory full         a pickup goes into the cube (cube_pickup.cpp)
//
// The clicks are seen on the UI thread, the host's game thread does the moves with its own fresh look at the items. One item = one item transaction of
// the loader (all or nothing, never over the cursor): the item itself changes its place, nothing is made or destroyed. So at any moment, also when the
// game ends in the middle, every item is in exactly one place. After emptying, the items of the inventory and the cube are compared with those before.
//
// The clicks do not reach the game:
//   key + click    ItemInteractionService asks us before the game handles a click on an item. Without the key it is the game's, as always. It has no
//                  event for worn items, so those are left out.
//   Ctrl + Shift   the same event. The words are the game's own (its tab for runes and gems says "Ctrl + Shift + Left Click to Move to Horadric Cube").
//                  In the inventory alone the game would drop the item, as with Ctrl. Ours only while no other window is open that has its own
//                  meaning for it (stash, vendor, trade, open cube) and a cube lies in the inventory. Good for touchpads: they stop clicks while a
//                  letter is held, not with Ctrl and Shift.
//   right click    an input listener before the game's windows and keys (InputStage::First) takes the button, from down to up, only while the pointer is
//                  on the cube: the loader knows the slot under the pointer and the item in it (WidgetService::getUiFocus), asked at the click.
//                  Everywhere else the right button does what it always does.
//
// The game keeps the inside of the cube with the player, not with the cube: two cubes show the same items. So "the first cube" is every cube. A cube in the
// inventory counts, one in the character's own stash only while the stash window is open (the game's own rule).
// A unique charm of which the game lets you carry only one is not moved while you carry another one (cube_only_one.cpp).
// Host and single player. A guest in a TCP/IP game gets a line and nothing moves.
// The ideas: cube-quick-move by RuffnecKk (MIT), cube-empty and cube-overflow by Wild Healer (their descriptions only), see CREDITS.md. Our own code.

#include "cube_tools.h"
#include "first_clicks.h"
#include "pointer_item.h"
#include "screen_notice.h"
#include "settings_model.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/console.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <mutex>

namespace SkCube { Loader Use; }

namespace {

using namespace SkCube;
namespace Act = D2RL::ItemInteractions;
namespace In  = D2RL::Input;
namespace Wid = D2RL::Widgets;
using P       = D2RL::Panels::StockPanel;

constexpr const char* Sect = "cube_tools";

const D2RL::ItemInteractionService* Actions = nullptr;
const D2RL::InputService*           Input   = nullptr;
const D2RL::ChatCommandService*     Chat    = nullptr;   // null = the answers are only in the log
In::ActionHandle                    Key     = In::InvalidHandle;

const char* NotReady = "not started";    // nullptr = the loader has everything for the two clicks
bool        Emptied  = false;            // UI thread: the right button is ours until it is up

// there only while they are switched on
Act::ListenerHandle Clicks = Act::InvalidHandle;
bool                Emptier = false;   // the click on the cube

auto On(const char* part, bool fallback) noexcept -> bool { return NotReady == nullptr && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true) && CfgBool(Sect, part, fallback); }

// ---- answers ---------------------------------------------------------------------------------------------------------------------------------------

std::mutex               SayLock;
std::vector<std::string> Said;

// UI thread: where the last click of ours was. Its answer comes a moment later
D2RL::Overlay::Point ClickAt {};
std::uint64_t        ClickMs = 0;
void Remember() noexcept {
	In::InputState state {};
	state.structSize = In::InputStateSize;
	if (Input->getInputState(Use.context, &state) != In::Result::Success) return;
	ClickAt = {static_cast<float>(state.pointerX), static_cast<float>(state.pointerY)};
	ClickMs = NowMs();
}

// UI thread. A window on the left lies over the chat: then the text stands at the clicked item (screen_notice.h, set up by Identify All), without a
// click of ours (a pickup) at the top.
void __cdecl SayOnUi(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<std::string> lines;
		{
			const std::lock_guard<std::mutex> guard(SayLock);
			lines.swap(Said);
		}
		for (const auto& text : lines) {
			Use.context->LogInfo(("Cube Tools: " + text).c_str());
			const bool click = ClickMs != 0 && NowMs() - ClickMs < 3000;
			if (SkNotice::Show(text, click ? &ClickAt : nullptr, click)) {
				const std::lock_guard<std::mutex> guard(SkNotice::Lock);
				if (click) continue;
				SkNotice::Shown.anchored = false;   // not at the Identify button
			} else if (Chat != nullptr) (void)Chat->postLocalLine(Use.context, text.c_str());
		}
	} catch (...) {
	}
}

// ---- the work, host's game thread ---------------------------------------------------------------------------------------------------------------------

struct Job {
	bool               empty;             // true = empty the cube, false = this item into the cube
	bool               stash;             // the stash window was open: a cube in there counts
	std::uint64_t      game;              // UI thread only
	std::uint32_t      id, code, page;    // page = the tab of the shared stash
	Itm::ItemContainer container;
	std::int32_t       x, y;
};
std::mutex       JobLock;
std::vector<Job> Jobs;

struct Target { const Job* job; D2RL::ItemHandle item = D2RL::InvalidItemHandle; D2RL::UnitHandle unit = D2RL::InvalidUnitHandle; };
// the clicked item among the host's: the same number, or (shared stash) the same place
auto __cdecl FindTarget(const D2RL::PluginContext*, const Itm::ItemInfo* i, void* userData) noexcept -> Inv::IterationAction {
	auto& t = *static_cast<Target*>(userData);
	const Job& j = *t.job;
	if (i->code != j.code || i->container != j.container) return Inv::IterationAction::Continue;
	const bool samePlace = i->x == j.x && i->y == j.y && (i->container != Itm::ItemContainer::SharedStash || i->sharedStashPage == j.page);
	if (!samePlace) return Inv::IterationAction::Continue;
	if (i->container != Itm::ItemContainer::SharedStash && i->runtimeId != j.id) return Inv::IterationAction::Continue;
	t.item = i->handle;
	t.unit = i->unit;
	return Inv::IterationAction::Stop;
}

auto CubeHere(D2RL::UnitHandle player, bool stash) -> bool {
	std::vector<Thing> have;
	return List(player, Itm::ContainerBit(Itm::ItemContainer::Inventory) | (stash ? Itm::ContainerBit(Itm::ItemContainer::PersonalStash) : 0), have)
		&& std::any_of(have.begin(), have.end(), [](const Thing& t) { return t.code == CubeCode; });
}

auto Move(D2RL::PlayerHandle player, D2RL::ItemHandle item, Itm::ItemContainer to) noexcept -> Itm::Result {
	Itm::ExistingItemOperation op {};
	op.structSize                  = Itm::ExistingItemOperationSize;
	op.kind                        = Itm::ExistingItemOperationKind::Move;
	op.item                        = item;
	op.move.destination.structSize = Itm::ItemDestinationSize;
	op.move.destination.container  = to;
	op.move.destination.placement  = Itm::Placement::Automatic;
	const Itm::ExistingItemTransaction tx {Itm::ExistingItemTransactionSize, 0, player, 1, 0, &op};
	Itm::ExistingItemTransactionResult result {};
	result.structSize = Itm::ExistingItemTransactionResultSize;
	return Use.items->executeExistingItemTransaction(Use.context, &tx, &result);
}

void PutIn(D2RL::PlayerHandle player, D2RL::UnitHandle unit, const Job& job) {
	Target target {&job};
	const Inv::ItemFilter filter {Inv::ItemFilterSize, 0, Itm::ContainerBit(job.container), 0};
	if (Use.inventory->forEachInventoryItem(Use.context, player, &filter, FindTarget, &target) != Inv::Result::Success || target.item == D2RL::InvalidItemHandle) {   // it went somewhere else in the meantime
		Use.context->LogInfo(("Cube Tools: item " + std::to_string(job.id) + " is not there any more, nothing moved.").c_str());
		return;
	}
	const auto fits = Fits(target.unit, unit, Itm::ItemContainer::Cube);
	if (fits == Inv::Result::NoSpace) {
		Tell("No room in the Horadric Cube.");
		return;
	}
	if (CarriedAlready(player, unit, target.unit)) {
		Tell("You can carry only one of this kind: it stays where it is.");
		return;
	}
	const auto r = Move(player, target.item, Itm::ItemContainer::Cube);
	if (r == Itm::Result::Success) {
		Use.context->LogInfo(("Cube Tools: item " + std::to_string(job.id) + " into the cube.").c_str());
		Tell("Put into the Horadric Cube.");
	} else {
		Tell(r == Itm::Result::Busy ? "The game is busy, try again." : "The Horadric Cube does not take this item.");
		Use.context->LogInfo(("Cube Tools: item " + std::to_string(job.id) + " refused (place " + std::to_string(static_cast<unsigned>(fits)) + ", result " + std::to_string(static_cast<unsigned>(r)) + "), nothing moved.").c_str());
	}
}

constexpr std::uint32_t BagAndCube = Itm::ContainerBit(Itm::ItemContainer::Inventory) | Itm::ContainerBit(Itm::ItemContainer::Cube);
auto Ids(const std::vector<Thing>& things) -> std::vector<std::uint32_t> {
	std::vector<std::uint32_t> ids;
	for (const auto& t : things) ids.push_back(t.id);
	std::sort(ids.begin(), ids.end());
	return ids;
}

void TakeOut(D2RL::PlayerHandle player, D2RL::UnitHandle unit) {
	std::vector<Thing> before, after;
	if (!List(unit, BagAndCube, before)) return;
	std::vector<Thing> inside;
	for (const auto& t : before) if (t.container == Itm::ItemContainer::Cube) inside.push_back(t);
	if (inside.empty()) {
		Tell("The Horadric Cube is empty.");
		return;
	}
	// the big ones first: the small ones fit into what is left
	std::stable_sort(inside.begin(), inside.end(), [](const Thing& a, const Thing& b) { return a.width * a.height > b.width * b.height; });
	std::size_t moved = 0, refused = 0, onlyOne = 0;
	for (const auto& t : inside) {
		if (CarriedAlready(player, unit, t.unit)) {
			++onlyOne;
			continue;
		}
		if (Fits(t.unit, unit, Itm::ItemContainer::Inventory) == Inv::Result::NoSpace) continue;
		D2RL::ItemHandle item = D2RL::InvalidItemHandle;
		const auto r = Use.units->toItemHandle(Use.context, t.unit, &item) == D2RL::Units::Result::Success ? Move(player, item, Itm::ItemContainer::Inventory) : Itm::Result::NotFound;
		if (r == Itm::Result::Success) {
			++moved;
			continue;
		}
		++refused;
		Use.context->LogInfo(("Cube Tools: item " + std::to_string(t.id) + " stays in the cube (result " + std::to_string(static_cast<unsigned>(r)) + ").").c_str());
	}
	const bool same = List(unit, BagAndCube, after) && Ids(before) == Ids(after);
	const std::size_t left = inside.size() - moved;
	Use.context->LogInfo(("Cube Tools: cube emptied, " + std::to_string(moved) + " of " + std::to_string(inside.size()) + " items moved; inventory and cube " + std::to_string(before.size())
		+ " items before, " + std::to_string(after.size()) + " after" + (same ? ", the same ones." : " - NOT THE SAME ONES.")).c_str());
	if (left == 0) {
		Tell(std::to_string(moved) + (moved == 1 ? " item" : " items") + " taken out of the Horadric Cube.");
		return;
	}
	const auto stays = [](std::size_t n) { return std::to_string(n) + (n == 1 ? " item stays" : " items stay") + " in the Horadric Cube."; };
	const std::size_t full = left - refused - onlyOne;
	std::string text;
	if (full > 0) text += "Inventory full: " + stays(full) + " ";
	if (onlyOne > 0) text += "You can carry only one of this kind: " + stays(onlyOne) + " ";
	if (refused > 0) text += "The inventory does not take everything: " + stays(refused) + " ";
	text.pop_back();
	Tell(text);
}

void __cdecl RunOnGame(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<Job> jobs;
		{
			const std::lock_guard<std::mutex> guard(JobLock);
			jobs.swap(Jobs);
		}
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
		if (jobs.empty() || !LocalPlayer(player, unit)) return;
		for (const auto& job : jobs) {
			D2RL::ItemHandle hand = D2RL::InvalidItemHandle;
			if (Use.inventory->getCursorItem(Use.context, player, &hand) != Inv::Result::NotFound) Tell("Put the item in your hand down first.");
			else if (!CubeHere(unit, job.stash)) Tell(job.stash ? "You have no Horadric Cube in your inventory or your own stash." : "You have no Horadric Cube in your inventory.");
			else if (job.empty) TakeOut(player, unit);
			else PutIn(player, unit, job);
		}
	} catch (...) {
		Use.context->LogInfo("Cube Tools: stopped by an internal error. What was not moved yet stays where it is.");
	}
}

// ---- the clicks, UI thread ------------------------------------------------------------------------------------------------------------------------------

auto UiNow(D2RL::Panels::UiState& state) noexcept -> bool {
	state = {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Use.context, &state) == D2RL::Panels::Result::Success;
}
auto Shown(const D2RL::Panels::UiState& state, P panel) noexcept -> bool { return (state.openStockPanels & (1ULL << static_cast<std::uint32_t>(panel))) != 0; }

// what the player has to do first, nullptr = nothing
auto First(const D2RL::Panels::UiState& state) -> const char* {
	if (Shown(state, P::Trade)) return "Finish the trade first.";
	if (Shown(state, P::Vendor)) return "Close the vendor first.";
	if (Shown(state, P::Imbue) || Shown(state, P::ScrollOfInifuss)) return "Close this window first.";
	if ((state.flags & D2RL::Panels::UiNpcDialogOpen) != 0) return "Finish the talk first.";
	if (DepositBusy()) return "Wait until the deposit is done.";
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle   hand   = D2RL::InvalidItemHandle;
	if (Use.inventory->getLocalPlayer(Use.context, &player) == Inv::Result::Success && Use.inventory->getCursorItem(Use.context, player, &hand) == Inv::Result::Success) return "Put the item in your hand down first.";
	return nullptr;
}

void Start(const D2RL::Panels::UiState& state, Job job) {
	if (const char* first = First(state); first != nullptr) {
		Tell(first);
		return;
	}
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	if (Use.units->getSessionInfo(Use.context, &session) != D2RL::Units::Result::Success) return;
	if (session.role != D2RL::Units::SessionRole::SinglePlayer && session.role != D2RL::Units::SessionRole::MultiplayerHost) {
		Tell("Cube Tools work only in your own game, not as a guest.");
		return;
	}
	job.stash = StashTakesAll();
	job.game  = session.generation;
	{
		const std::lock_guard<std::mutex> guard(JobLock);
		std::erase_if(Jobs, [&](const Job& j) { return j.game != job.game; });   // the loader throws the call away when a game ends, ours stay here
		if (Jobs.size() >= 32) return;
		Jobs.push_back(job);
	}
	if (Threads->runOnGameThread(Use.context, RunOnGame, nullptr) == D2RL::Threads::Result::Success) return;
	const std::lock_guard<std::mutex> guard(JobLock);
	Jobs.clear();
	Tell("The game is busy, try again.");
}

// Is the key held right now? Asked at the click, so no lost "up" can leave it on.
auto KeyHeld() noexcept -> bool {
	In::InputState state {};
	state.structSize = In::InputStateSize;
	if (Key == In::InvalidHandle || Input->getInputState(Use.context, &state) != In::Result::Success || (state.flags & static_cast<std::uint32_t>(In::InputStateFlags::TextHasKeys)) != 0) return false;
	const auto mouse = [&](In::MouseButton b) { return (state.mouseButtons & (1U << (static_cast<std::uint32_t>(b) - 1))) != 0; };
	if (mouse(In::MouseButton::Right) && !mouse(In::MouseButton::Left)) return false;   // a right click uses the item, that stays the game's
	for (const auto slot : {In::BindingSlot::Primary, In::BindingSlot::Secondary}) {
		In::Binding b {};
		if (Input->getBinding(Use.context, Key, slot, &b) != In::Result::Success || b.key == In::Key::None) continue;
		const bool down = b.key == In::Key::MiddleMouse ? mouse(In::MouseButton::Middle) : b.key == In::Key::MouseBack ? mouse(In::MouseButton::Back)
			: b.key == In::Key::MouseForward ? mouse(In::MouseButton::Forward) : In::IsKeyHeld(state, static_cast<std::uint32_t>(b.key));
		using M = In::Modifier;
		const M m = b.modifier;
		const bool shift = m == M::Shift || m == M::ShiftControl || m == M::ShiftAlt || m == M::ShiftControlAlt, control = m == M::Control || m == M::ShiftControl || m == M::ControlAlt || m == M::ShiftControlAlt,
			alt = m == M::Alt || m == M::ShiftAlt || m == M::ControlAlt || m == M::ShiftControlAlt;
		if (down && (!shift || In::IsKeyHeld(state, 0x10)) && (!control || In::IsKeyHeld(state, 0x11)) && (!alt || In::IsKeyHeld(state, 0x12))) return true;
	}
	return false;
}

// Ctrl + Shift + click: is it ours now? A cube in the inventory, and no window that has its own meaning for the click. Looked up at most four times a second:
// the tooltip asks all the time.
auto TakesNow() -> bool {
	static std::uint64_t at = 0;
	static bool          yes = false;
	const std::uint64_t  now = NowMs();
	if (at != 0 && now - at < 250) return yes;
	at  = now;
	yes = false;
	D2RL::Panels::UiState state {};
	if (!UiNow(state) || !Shown(state, P::PlayerInventory) || (state.flags & D2RL::Panels::UiNpcDialogOpen) != 0) return false;
	for (const P other : {P::Stash, P::Vendor, P::Trade, P::HoradricCube, P::Imbue, P::ScrollOfInifuss}) if (Shown(state, other)) return false;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
	return yes = LocalPlayer(player, unit) && CubeHere(unit, false);
}
auto ModifierClick(const Act::ItemInteractionEvent& event) -> bool {
	if (event.modifiers != (Act::ModifierBit(Act::Modifier::Shift) | Act::ModifierBit(Act::Modifier::Control)) || event.container != Itm::ItemContainer::Inventory) return false;
	In::InputState state {};
	state.structSize = In::InputStateSize;
	if (Input->getInputState(Use.context, &state) != In::Result::Success) return false;
	const auto mouse = [&](In::MouseButton b) { return (state.mouseButtons & (1U << (static_cast<std::uint32_t>(b) - 1))) != 0; };
	return (!mouse(In::MouseButton::Right) || mouse(In::MouseButton::Left)) && TakesNow();
}

// The key does nothing by itself. While the inventory is open it is ours, so the game does not do something else with the same key.
auto __cdecl OnKey(const D2RL::PluginContext*, const In::ActionEvent* event, void*) noexcept -> In::ActionResult {
	D2RL::Panels::UiState state {};
	return event != nullptr && event->kind == In::ActionEventKind::Pressed && On("into_closed", true) && UiNow(state) && Shown(state, P::PlayerInventory) ? In::ActionResult::Handled : In::ActionResult::Ignored;
}

// before the game handles a click on an item
auto __cdecl OnItemClick(const D2RL::PluginContext*, const Act::ItemInteractionEvent* event, void*) noexcept -> Act::Decision {
	if (event == nullptr || event->action != Act::Action::Activate || event->inputSource == Act::InputSource::Controller) return Act::Decision::Continue;
	const bool key = KeyHeld();
	try {
		if (!key && !ModifierClick(*event)) return Act::Decision::Continue;
	} catch (...) {
		return Act::Decision::Continue;
	}
	D2RL::Panels::UiState state {};
	if (!UiNow(state) || Shown(state, P::HoradricCube)) return Act::Decision::Continue;   // the cube is open: the game's own clicks do it
	Itm::ItemInfo item {};
	item.structSize = Itm::ItemInfoSize;
	if (Use.items->getItemInfo(Use.context, event->item, &item) != Itm::Result::Success) return Act::Decision::Continue;
	if (!key && item.code == CubeCode) return Act::Decision::Continue;   // the cube itself: the game's own click
	Remember();
	try {
		if (StashChronicleOnly() && event->container != Itm::ItemContainer::Inventory) Tell("Take it out at your stash chest.");
		else if (item.code == CubeCode) Tell("The Horadric Cube does not go into itself.");
		else if (ItemLocked(item)) ItemLockRefused(item);   // the host moves it, no command of the player: the lock has to be asked here
		else Start(state, {false, false, 0, item.runtimeId, item.code, item.sharedStashPage, event->container, item.x, item.y});
	} catch (...) {
	}
	return Act::Decision::Consume;   // also when nothing moves: the keys say the click is not meant for the game
}

// Is the cube under the pointer, in the inventory or the own stash?
auto CubeUnderPointer() noexcept -> bool {
	Itm::ItemInfo item {};
	return SkItemUnderPointer(Use.context, Widgets, Use.items, item) && item.code == CubeCode
		&& (item.container == Itm::ItemContainer::Inventory || item.container == Itm::ItemContainer::PersonalStash);
}

// before the game's windows and keys
auto __cdecl OnEmpty(const D2RL::PluginContext*, In::InputEvent* event, void*) noexcept -> In::InputEventResult {
	using R = In::InputEventResult;
	if (event == nullptr || event->code != static_cast<std::uint32_t>(In::MouseButton::Right)) return R::Native;
	if (event->kind == In::InputEventKind::Up || event->kind == In::InputEventKind::Cancel) {
		const bool ours = Emptied;
		Emptied = false;
		return ours ? R::Consume : R::Native;
	}
	if (event->kind != In::InputEventKind::Down) return R::Native;
	Emptied = false;
	using M = In::ModifierState;
	const auto held = [event](M a, M b) { return (event->modifiers & (static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b))) != 0; };
	if (!held(M::LeftShift, M::RightShift) || held(M::LeftControl, M::RightControl) || held(M::LeftAlt, M::RightAlt)) return R::Native;
	D2RL::Panels::UiState state {};
	if (!UiNow(state) || (!Shown(state, P::PlayerInventory) && !Shown(state, P::Stash))
		|| (state.flags & (D2RL::Panels::UiChatOpen | D2RL::Panels::UiTextEntryActive | D2RL::Panels::UiPauseMenuOpen | D2RL::Panels::UiBlocksWorldActions)) != 0 || !CubeUnderPointer()) return R::Native;
	Emptied = true;
	Remember();
	try {
		Start(state, {true, false, 0, 0, 0, 0, Itm::ItemContainer::Cube, 0, 0});
	} catch (...) {
	}
	return R::Consume;
}

// ---- console "skcube": counts, changes nothing. Works with the module off too -------------------------------------------------------------------------

std::vector<std::string> Lines;   // under SayLock

void __cdecl PrintOnUi(const D2RL::PluginContext*, void*) noexcept {
	try {
		const std::lock_guard<std::mutex> guard(SayLock);
		for (const auto& line : Lines) {
			Use.context->WriteConsoleMessage(line.c_str());
			Use.context->LogInfo(line.c_str());
		}
		Lines.clear();
	} catch (...) {
	}
}
auto CodeText(std::uint32_t code) -> std::string {
	std::string s;
	for (int i = 0; i < 4; ++i) if (const char c = static_cast<char>(code >> (8 * i)); c > ' ') s += c;
	return s;
}
auto __cdecl CountShared(const D2RL::PluginContext*, const Itm::ItemInfo*, void* userData) noexcept -> Inv::IterationAction {
	++*static_cast<std::size_t*>(userData);
	return Inv::IterationAction::Continue;
}
void __cdecl CountOnGame(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<std::string> lines {CubeToolsStatus()};
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		D2RL::UnitHandle   unit   = D2RL::InvalidUnitHandle;
		std::vector<Thing> all;
		if (!LocalPlayer(player, unit) || !List(unit, Itm::AllItemContainers, all)) lines.emplace_back("  Your items could not be read.");
		else {
			std::size_t shared = 0;
			const Inv::ItemFilter filter {Inv::ItemFilterSize, 0, Itm::ContainerBit(Itm::ItemContainer::SharedStash), 0};
			(void)Use.inventory->forEachInventoryItem(Use.context, player, &filter, CountShared, &shared);
			const auto count = [&](Itm::ItemContainer c) { return std::count_if(all.begin(), all.end(), [&](const Thing& t) { return t.container == c; }); };
			std::string inside;
			for (const auto& t : all) if (t.container == Itm::ItemContainer::Cube) inside += " " + CodeText(t.code) + "#" + std::to_string(t.id);
			std::vector<std::pair<std::uint32_t, std::uint32_t>> seeds;
			for (const auto& t : all) seeds.emplace_back(t.code, t.seed);
			std::sort(seeds.begin(), seeds.end());
			std::size_t twice = 0;
			for (std::size_t i = 1; i < seeds.size(); ++i) twice += seeds[i] == seeds[i - 1] ? 1 : 0;
			lines.push_back("  Items: " + std::to_string(all.size()) + " with you = inventory " + std::to_string(count(Itm::ItemContainer::Inventory)) + ", cube " + std::to_string(count(Itm::ItemContainer::Cube))
				+ ", own stash " + std::to_string(count(Itm::ItemContainer::PersonalStash)) + ", worn " + std::to_string(count(Itm::ItemContainer::Equipment)) + ", belt " + std::to_string(count(Itm::ItemContainer::Belt))
				+ ", hand " + std::to_string(count(Itm::ItemContainer::Cursor)) + "; shared stash " + std::to_string(shared) + ". Same kind and same seed twice: " + std::to_string(twice) + ".");
			lines.push_back("  Only one may be carried: " + OnlyOneStatus() + ".");
			lines.push_back("  In the cube:" + (inside.empty() ? std::string(" nothing") : inside));
		}
		const std::lock_guard<std::mutex> guard(SayLock);
		Lines = std::move(lines);
	} catch (...) {
		return;
	}
	(void)Threads->runOnUiThread(Use.context, PrintOnUi, nullptr);
}
auto SkcubeCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	if (Threads->runOnGameThread(command->plugin, CountOnGame, nullptr) != D2RL::Threads::Result::Success) command->plugin->WriteConsoleMessage("skcube: no game hosted here.");
	return D2RL::ConsoleCommandResult::Handled;
}

// ---- settings -------------------------------------------------------------------------------------------------------------------------------------------

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		B("Into the closed cube", Sect, "into_closed", "true"),
		X("Ctrl + Shift + Left Click on an item in the inventory: it goes"), X("into the Horadric Cube there. Ctrl + Left Click drops it, as"), X("always. With the stash open the game has its own clicks."),
		X("Or hold a key of your own and click, there also in the stash."), X("No key at first: Options > Controls > Skorbis."),
		B("Empty the cube", Sect, "empty", "true"),
		X("Shift + Right Click on the cube, in the inventory or your own"), X("stash: everything inside goes into the inventory. What does"), X("not fit stays in the cube."),
		B("Inventory full: pick up into the cube", Sect, "pick_up", "true"),
		X("With the inventory window closed and the cube in your"), X("inventory. Not quest items, potions or scrolls. You carry"), X("more items that way: more than comfort."),
		X("A unique charm you can carry only once is never moved while"), X("you carry another one: the game would delete it."),
		X("Works in your own game, not as a guest of somebody else."),
	};
}
auto Note() -> const char* { return NotReady; }

// the listeners are there only while their part is on
void Listen(bool into, bool empty) noexcept {
	if (into != (Clicks != Act::InvalidHandle)) {
		if (!into) {
			(void)Actions->unregisterListener(Use.context, Clicks);
			Clicks = Act::InvalidHandle;
		} else {
			Act::ItemInteractionListener listener {};
			listener.structSize    = Act::ItemInteractionListenerSize;
			listener.priority      = 100;   // before the Charm Inventory: the key was held on purpose
			listener.callback      = OnItemClick;
			listener.containerMask = Itm::ContainerBit(Itm::ItemContainer::Inventory) | Itm::ContainerBit(Itm::ItemContainer::PersonalStash)
				| (Actions->supportedContainerMask & (D2RL::HasItemServiceCapability(Use.items, Itm::ItemServiceCapability::SharedStashWrite) ? Itm::ContainerBit(Itm::ItemContainer::SharedStash) : 0U));
			if (Actions->registerListener(Use.context, &listener, &Clicks) != Act::Result::Success) {
				Clicks = Act::InvalidHandle;
				Use.context->LogInfo("Cube Tools: D2RLoader did not take the listener for clicks.");
			}
		}
	}
	if (empty == Emptier) return;
	const bool taken = FirstClicks(Use.context, FirstClicksOf::CubeTools, empty ? OnEmpty : nullptr);
	if (!taken) Use.context->LogInfo("Cube Tools: D2RLoader did not take the listener for the click on the cube.");
	Emptier = empty && taken;
	if (!Emptier) Emptied = false;
}

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	using Q = D2RL::ServiceQueryResult;
	Use.context = context;
	if (!D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRequiredSize) || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetContainerViewFieldEnd)
		|| context->QueryService(&Use.inventory) != Q::Success || !D2RL::HasInventoryServiceField(Use.inventory, D2RL::InventoryServicePlacesFieldEnd)
		|| context->QueryService(&Use.items) != Q::Success || !D2RL::HasItemServiceField(Use.items, D2RL::ItemServiceUnitReadsFieldEnd)
		|| context->QueryService(&Use.units) != Q::Success || !D2RL::HasUnitServiceField(Use.units, D2RL::UnitServiceGetSessionInfoFieldEnd)
		|| context->QueryService(&Actions) != Q::Success || !D2RL::HasItemInteractionServiceField(Actions, D2RL::ItemInteractionServiceSupportedContainerMaskFieldEnd)
		|| context->QueryService(&Input) != Q::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceUnregisterListenerFieldEnd)
		|| !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceGetUiFocusFieldEnd)) return "Needs D2RLoader 1.4.2 or newer";
	return nullptr;
}

auto KeySet() noexcept -> bool {
	for (const auto slot : {In::BindingSlot::Primary, In::BindingSlot::Secondary}) {
		In::Binding b {};
		if (Key != In::InvalidHandle && Input->getBinding(Use.context, Key, slot, &b) == In::Result::Success && b.key != In::Key::None) return true;
	}
	return false;
}

}  // namespace

namespace SkCube {

auto LocalPlayer(D2RL::PlayerHandle& player, D2RL::UnitHandle& unit) noexcept -> bool {
	D2RL::Units::UnitInfo info {};
	info.structSize = D2RL::Units::UnitInfoSize;
	return Use.inventory->getLocalPlayer(Use.context, &player) == Inv::Result::Success && Use.units->handleFromPlayer(Use.context, player, &unit) == D2RL::Units::Result::Success
		&& Use.units->getUnitInfo(Use.context, unit, &info) == D2RL::Units::Result::Success && (info.flags & D2RL::Units::UnitDeadOrDying) == 0;
}

static auto __cdecl Collect(const D2RL::PluginContext*, const Itm::ItemInfo* i, void* userData) noexcept -> Inv::IterationAction {
	try {
		const std::uint32_t have = static_cast<std::uint32_t>((std::max)(i->quantity, 0));
		static_cast<std::vector<Thing>*>(userData)->push_back({i->unit, i->code, i->runtimeId, i->container, i->width, i->height, i->traits, i->itemSeed, i->quantity, i->maximumQuantity > have ? i->maximumQuantity - have : 0});
	} catch (...) {
		return Inv::IterationAction::Stop;
	}
	return Inv::IterationAction::Continue;
}
auto List(D2RL::UnitHandle player, std::uint32_t containers, std::vector<Thing>& out) -> bool {
	std::uint32_t seen = 0;
	return Use.inventory->forEachItemOfUnit(Use.context, player, containers, Collect, &out, &seen) == Inv::Result::Success && seen == out.size();
}

auto Fits(D2RL::UnitHandle item, D2RL::UnitHandle player, Itm::ItemContainer grid) noexcept -> Inv::Result {
	Itm::ItemPlace place {}, found {};
	place.structSize = found.structSize = Itm::ItemPlaceSize;
	place.owner      = player;
	place.container  = grid;
	place.placement  = Itm::Placement::Automatic;
	return Use.inventory->findPlacement(Use.context, item, &place, &found);
}

void Tell(const std::string& text) noexcept {
	try {
		const std::lock_guard<std::mutex> guard(SayLock);
		if (std::find(Said.begin(), Said.end(), text) == Said.end()) Said.push_back(text);   // many clicks, one answer
	} catch (...) {
		return;
	}
	(void)Threads->runOnUiThread(Use.context, SayOnUi, nullptr);
}

}  // namespace SkCube

void CubeToolsSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Cube Tools",
		.desc = "Fill and empty the closed Horadric Cube",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto CubeToolsInit(const D2RL::PluginContext* context) noexcept -> bool {
	NotReady = WhyNot(context);
	if (NotReady != nullptr) return false;
	if (context->QueryService(&Chat) != D2RL::ServiceQueryResult::Success || !D2RL::HasChatCommandServiceField(Chat, D2RL::ChatCommandServicePostLocalLineFieldEnd)) Chat = nullptr;
	OnlyOneInit();
	(void)PickupInit();
	In::ActionRegistration action {};
	action.structSize       = In::ActionRegistrationSize;
	action.logicalId        = "cube_put_in";
	action.displayName      = "Cube Tools: hold + click = into the cube";
	action.category         = "Skorbis";
	action.defaultPrimary   = {In::Key::None, In::Modifier::None};
	action.defaultSecondary = {In::Key::None, In::Modifier::None};
	action.callback         = OnKey;
	if (Input->registerAction(context, &action, &Key) != In::Result::Success) {
		Key = In::InvalidHandle;
		context->LogInfo("Cube Tools: the key could not be registered.");
	}
	if (!context->RegisterConsoleCommand("skcube", SkcubeCommand, "Skorbis: Cube Tools: how many items are where, and what is in the cube.")) context->LogInfo("Cube Tools: console command skcube could not be registered.");
	CubeToolsRefresh();
	return true;
}

void CubeToolsRefresh() noexcept {
	if (NotReady != nullptr) return;
	Listen(On("into_closed", true), On("empty", true));
	PickupListen(On("pick_up", true));
}

void CubeToolsUnload() noexcept {
	if (NotReady != nullptr) return;
	Listen(false, false);
	PickupListen(false);
	NotReady = "Not started";
}

auto CubeToolsEmpties() noexcept -> bool { return Emptier; }

auto CubeToolsTakes() noexcept -> bool {
	try {
		return Clicks != Act::InvalidHandle && On("into_closed", true) && TakesNow();
	} catch (...) {
		return false;
	}
}

auto CubeToolsStatus() -> std::string {
	if (NotReady != nullptr) return std::string("Cube Tools: off - ") + NotReady;
	if (!CfgBool("bundle", "enabled", true) || !CfgBool(Sect, "enabled", true)) return "Cube Tools: off - switched off in the settings";
	return "Cube Tools: on, into the closed cube " + std::string(Clicks == Act::InvalidHandle ? "off" : KeySet() ? "on (Ctrl + Shift + click, and a key of your own)" : "on (Ctrl + Shift + click)")
		+ ", Shift + right click empties " + (Emptier ? "on" : "off") + ", pick up into the cube " + PickupStatus();
}
