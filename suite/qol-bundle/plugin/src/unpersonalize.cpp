// Skorbis QoL Bundle - Remove a Name: a line in Anya's menu takes the name off a personalized item. Free, the reward of her quest stays as it is.
//
//   the line     opens the game's own Personalize window ("our mode" is on until that window is closed)
//   the window   asks the game "may this item be personalized?"; in our mode the answer is: only an item that has a name (one function wrap)
//   the button   would send the game's Personalize command. In our mode it never leaves: the host gets our own work instead, so nothing is personalized and
//                no quest is asked for. Flag and name go from the item on the player's cursor (unpersonalize_item.cpp), it stays the same item
//   then         the loader closes the window, the game puts the item back on the cursor as with Escape, the player's side gets the item again, it goes into the inventory. No room = it stays on the cursor.
// While the window waits for the host Escape does nothing, so it always gets an answer: from the host, or after three seconds from here.
// Single player and the TCP/IP host. Every address is byte-checked; one difference = no line, no wrap.

#include "unpersonalize.h"

#include "qol.h"
#include "settings_model.h"

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/mutations.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/widgets.h>

#include <atomic>
#include <cstring>
#include <mutex>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

namespace Cmd = D2RL::ClientCommands;
namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;
namespace Mts = D2RL::Mutations;
namespace Net = D2RL::Network;
namespace Pan = D2RL::Panels;
namespace Unt = D2RL::Units;
using Handle  = D2RL::Widgets::WidgetHandle;
using WResult = D2RL::Widgets::Result;

constexpr const char*   Sect        = "unpersonalize";
constexpr const char*   LineKey     = "d2r:SkorbisRemoveName";   // the data mod adds this text
constexpr const char*   LineLabel   = "@d2r:SkorbisRemoveName";
constexpr const char*   PanelName   = "ImbueItemsPanel";
constexpr const char*   ButtonRoot  = "skorbis-qol-bundle/RemoveNameButton";   // our button with its own text, over the game's "Personalize"
constexpr const char*   ButtonId    = "RemoveNameButton";
constexpr const char*   StockButton = "ConfirmWithText";
constexpr const char*   PadRoot     = "skorbis-qol-bundle/RemoveNamePad";      // with a controller: our words over the game's button
constexpr const char*   PadId       = "RemoveNamePad";
constexpr std::int32_t  Away        = -6000;                                   // where our button stands while it is not used
constexpr const char*   TitleText   = "Remove Name";
constexpr const char*   HelpText    = "Put in an item that has a name. Only the name comes off.";
constexpr const char*   FailText    = "That did not work, the item is as it was. Take it out and try again.";
constexpr std::uint32_t Anya        = 512;    // MonStats row
constexpr std::uint32_t KindName    = 3;      // the command: 1 imbue, 2 sockets, 3 personalize
constexpr std::uint32_t CommandSize = 21;     // opcode, u32 kind, u32 NPC, u32 item, u32 place found, u16 x, u16 y
constexpr double        Reach       = 50;     // how far from the NPC the game takes this command
constexpr std::uint64_t WaitMs      = 3000;
enum : int { Closed = 0, Empty = 1, ItemIn = 2, Waiting = 3 };   // the game's window state

const D2RL::PluginContext*       Ctx       = nullptr;
const D2RL::InventoryService*    Inventory = nullptr;
const D2RL::ItemService*         ItemSvc   = nullptr;
const D2RL::LocalizationService* Words     = nullptr;
const D2RL::MutationService*     Mut       = nullptr;
const D2RL::NetworkService*      Network   = nullptr;
const D2RL::UnitService*         Units     = nullptr;

using MayNameFn = std::int64_t(__fastcall*)(void* item);
MayNameFn              Next        = nullptr;
Mts::TransactionHandle Transaction = Mts::InvalidTransactionHandle;

std::atomic<const char*>   Off {"not started"};   // nullptr = works; else why not
std::string                OffLog;                // the same for the log, with the place
std::atomic_bool           InMode {false};
std::atomic<std::uint32_t> UiThread {0};

auto On() noexcept -> bool { return CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }
void Log(const std::string& text) { Ctx->LogInfo(("Remove a Name: " + text).c_str()); }

// ---- the wrap --------------------------------------------------------------------------------------------------------------------------
auto __fastcall MayName(void* item) noexcept -> std::int64_t {
	if (!InMode.load(std::memory_order_relaxed) || item == nullptr || GetCurrentThreadId() != UiThread.load(std::memory_order_relaxed)) return Next(item);
	return SkUnname::Named(item) ? 1 : 0;
}

// ---- from the window to the host and back ------------------------------------------------------------------------------------------------
struct Job {
	enum class Step { None, Sent, Working, Done, Refused } step = Step::None;
	std::uint32_t  item   = 0;
	std::uint32_t  npc    = 0;
	std::uintptr_t number = 0;   // every press has its own: work that comes late, for a press that was called back, finds another one and does nothing
	std::string   why;
};
std::mutex Lock;
Job        Now;
std::uint32_t LastSeed = 0;   // the item it worked on last, for skunname

auto TakeStep() -> Job {
	const std::lock_guard<std::mutex> hold(Lock);
	return Now;
}
void SetJob(Job job) {
	const std::lock_guard<std::mutex> hold(Lock);
	Now = std::move(job);
}

struct Command { std::uint32_t kind, npc, item; };
auto Read(const std::uint8_t* bytes, std::uint32_t size, Command& c) noexcept -> bool {
	if (bytes == nullptr || size != CommandSize) return false;
	std::memcpy(&c.kind, bytes + 1, 4);
	std::memcpy(&c.npc, bytes + 5, 4);
	std::memcpy(&c.item, bytes + 9, 4);
	return true;
}

// ---- host, game thread -------------------------------------------------------------------------------------------------------------------
struct Work {
	D2RL::ItemHandle handle;
	Itm::ItemInfo    info;
	void*            game   = nullptr;
	void*            player = nullptr;
	std::string      why    = "the loader does not give the item";
	SkUnname::Result result = SkUnname::Result::Refused;
	bool             began  = false;
};

void __cdecl OnItem(const D2RL::PluginContext*, D2RL::Native::Unit* item, void* user) noexcept {
	auto& work = *static_cast<Work*>(user);
	work.began = true;
	try {
		work.result = SkUnname::TakeNameOff({Ctx, work.game, work.player}, item, work.info, work.why);
	} catch (...) {
		work.why    = "out of memory";
		work.result = SkUnname::Named(item) ? SkUnname::Result::Refused : SkUnname::Result::Wrong;
	}
}
void __cdecl OnPlayer(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* user) noexcept {
	auto& work  = *static_cast<Work*>(user);
	work.game   = game;
	work.player = player;
	if (ItemSvc->editNativeItem(Ctx, work.handle, OnItem, &work) != Itm::Result::Success && work.began) work.result = SkUnname::Result::Wrong;   // it broke off in the middle
}

auto NpcNear(D2RL::UnitHandle player, std::uint32_t npc) -> bool {
	const D2RL::Lifecycle::UnitIdentity who {D2RL::Lifecycle::UnitType::Monster, npc, Anya, 0};
	D2RL::UnitHandle handle = D2RL::InvalidUnitHandle;
	Unt::UnitInfo a {}, b {};
	a.structSize = b.structSize = Unt::UnitInfoSize;
	if (Units->handleFromIdentity(Ctx, &who, &handle) != Unt::Result::Success || Units->getUnitInfo(Ctx, handle, &a) != Unt::Result::Success || Units->getUnitInfo(Ctx, player, &b) != Unt::Result::Success) return false;
	const double x = static_cast<double>(a.x) - b.x, y = static_cast<double>(a.y) - b.y;
	return ((a.flags | b.flags) & Unt::UnitDeadOrDying) == 0 && a.levelId == b.levelId && x * x + y * y <= Reach * Reach;
}

// "" = done
auto HostWork(const Job& job) -> std::string {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::UnitHandle   local = D2RL::InvalidUnitHandle, same = D2RL::InvalidUnitHandle;
	if (Units->getLocalPlayer(Ctx, &local) != Unt::Result::Success || Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success
		|| Units->handleFromPlayer(Ctx, player, &same) != Unt::Result::Success || local != same) return "the host does not know the player of this PC";
	if (!NpcNear(local, job.npc)) return "Anya is not near";
	Work work {};
	work.info.structSize = Itm::ItemInfoSize;
	if (Inventory->getCursorItem(Ctx, player, &work.handle) != Inv::Result::Success || ItemSvc->getItemInfo(Ctx, work.handle, &work.info) != Itm::Result::Success || work.info.runtimeId != job.item
		|| work.info.container != Itm::ItemContainer::Cursor) return "the item is not the one the player holds";
	if (Units->withNativePlayer(Ctx, player, OnPlayer, &work) != Unt::Result::Success && !work.began) return "the loader does not give the player";
	if (work.result == SkUnname::Result::Wrong) {
		Off.store("Off until a restart: an item was not as expected (log)");
		Log("off until Diablo II starts again: " + work.why + ".");
	}
	if (work.result == SkUnname::Result::Refused) return work.why;
	const std::lock_guard<std::mutex> hold(Lock);
	LastSeed = work.info.generationSeed;
	return "";
}

// the player's side gets its items again: the item without the name
void __cdecl Resend(const D2RL::PluginContext*, void*) noexcept {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	const bool ok = Inventory->getLocalPlayer(Ctx, &player) == Inv::Result::Success && Inventory->resendInventory(Ctx, player) == Inv::Result::Success;
	if (!ok) Ctx->LogInfo("Remove a Name: the loader could not send the items again, the old name is shown until the next game.");
}

// one press of the button; user = its number
void __cdecl OnHost(const D2RL::PluginContext*, void* user) noexcept {
	try {
		Job job;
		{
			const std::lock_guard<std::mutex> hold(Lock);
			if (Now.step != Job::Step::Sent || Now.number != reinterpret_cast<std::uintptr_t>(user)) return;   // called back, or another game
			Now.step = Job::Step::Working;
			job = Now;
		}
		std::string why;
		try {
			why = HostWork(job);
		} catch (...) {
			why = "out of memory";
		}
		const bool done = why.empty();
		{
			const std::lock_guard<std::mutex> hold(Lock);
			if (Now.number == job.number) {
				Now.step = done ? Job::Step::Done : Job::Step::Refused;
				Now.why  = std::move(why);
				return;
			}
		}
		if (done) Resend(Ctx, nullptr);   // the window was closed meanwhile, nobody waits for the answer
	} catch (...) {
	}
}

// ---- the window, UI thread ------------------------------------------------------------------------------------------------------------------
std::uint64_t Game = 0;          // which game it is, 0 = none
std::uint64_t WaitsSince = 0, TextsAt = 0, LineAt = 0;
bool          SeenOpen = false, Failed = false;
std::uint32_t DoneItem = 0;      // its name is off, the window has to close now
std::uint64_t DoneAt = 0;
bool          Told = false;
std::string   OldTitle, OldHelp;
Pan::NpcMenuEntryHandle Line = 0;

struct After {                   // the window is closed, the item is on the cursor
	std::uint32_t item  = 0;     // 0 = nothing to do
	std::uint64_t since = 0;
	bool          asked = false;
} Rest;

auto WindowState() noexcept -> int { return *reinterpret_cast<const volatile int*>(Ctx->exeBase + SkUnname::StateRva); }
void OpenWindow() noexcept { (void)reinterpret_cast<bool(__fastcall*)()>(Ctx->exeBase + SkUnname::OpenRva)(); }
auto ItemInside() noexcept -> std::uint32_t { return *reinterpret_cast<const volatile std::uint32_t*>(Ctx->exeBase + SkUnname::InsideRva); }
// The loader closes it through the game's own panel code; the window's own close function puts an item that is inside back on the cursor and ends the talk.
auto CloseWindow() noexcept -> bool { return Panels->closeStockPanel(Ctx, Pan::StockPanel::Imbue) == Pan::Result::Success && WindowState() == Closed; }
// ends the waiting: the item is in the window again, Escape and the button work
void GiveBack(std::uint32_t item) noexcept {
	std::uint8_t message[8] {0x58, 0, 0, 0, 0, 4, 0, 0};
	std::memcpy(message + 1, &item, sizeof(item));
	reinterpret_cast<void(__fastcall*)(const void*)>(Ctx->exeBase + SkUnname::AnswerRva)(message);
}

struct Widget {
	Handle h = D2RL::Widgets::InvalidHandle;
	Widget() = default;
	Widget(const Widget&) = delete;
	auto operator=(const Widget&) -> Widget& = delete;
	~Widget() { if (h != D2RL::Widgets::InvalidHandle) (void)Widgets->releaseHandle(Ctx, h); }
};
auto Find(Handle parent, const char* name, Widget& w) -> bool { return Widgets->findWidget(Ctx, parent, name, &w.h) == WResult::Success; }
void Show(Handle widget, bool shown) {
	(void)Widgets->setWidgetVisible(Ctx, widget, shown);
	(void)Widgets->setWidgetEnabled(Ctx, widget, shown);
}
// writes the text when another one is there; keeps that one in "old" the first time
void Put(Handle panel, const char* name, const char* text, std::string* old) {
	Widget w;
	char   is[512] {};
	if (!Find(panel, name, w) || Widgets->getText(Ctx, w.h, is, sizeof(is), nullptr) != WResult::Success || std::strcmp(is, text) == 0) return;
	if (old != nullptr && old->empty()) *old = is;
	(void)Widgets->setText(Ctx, w.h, text);
}
// With a controller the window has no title of its own: the names of the open windows are tabs of the panel ControllerOverlay, each with a text box "Text0"
// to "Text7". The game writes them when a window opens. The button stays the game's, with the focus and the press: the SDK changes no text of a button,
// so a picture of it with our words lies on top.
std::string OldTab;   // the game's word that was there; empty = nothing of ours is in the tabs
// writes "to" where "from" is; false = one is there and could not be written
auto Tabs(const char* from, const char* to, bool& found) -> bool {
	Widget overlay;
	found = false;
	const auto r = Widgets->findPanel(Ctx, "ControllerOverlay", &overlay.h);
	if (r != WResult::Success) return r == WResult::NotFound;
	bool good = true;
	for (const char* bar : {"Tabs", "UISwitcherTabs"}) {
		Widget tabs;
		if (!Find(overlay.h, bar, tabs)) continue;
		for (int i = 0; i < 8; ++i) {
			Widget w;
			char   is[256] {};
			if (!Find(tabs.h, ("Text" + std::to_string(i)).c_str(), w) || Widgets->getText(Ctx, w.h, is, sizeof(is), nullptr) != WResult::Success || std::strcmp(is, from) != 0) continue;
			found = true;
			good  = Widgets->setText(Ctx, w.h, to) == WResult::Success && good;
		}
	}
	return good;
}
void TabsOurs() {
	char game[128] {};
	bool found = false;
	if (Words->getStringByKey(Ctx, "d2r:Personalizeui", game, sizeof(game), nullptr) != D2RL::Localization::Result::Success || std::strcmp(game, TitleText) == 0) return;
	(void)Tabs(game, TitleText, found);
	if (found) OldTab = game;
}
void TabsBack() {   // OnUpdate tries again until it worked or the bar is gone
	bool found = false;
	if (Tabs(TitleText, std::string(OldTab).c_str(), found)) OldTab.clear();
}
void PadTexts(Handle panel, Handle root) {
	Widget stock, cover, label;
	D2RL::Widgets::Rect at {}, size {};
	TabsOurs();
	if (Widgets->getWidgetRect(Ctx, root, &size) != WResult::Success) return;
	const bool button = Find(panel, StockButton, stock) && Find(root, "PadButton", cover) && Find(root, "PadButtonText", label) && Widgets->getWidgetRect(Ctx, stock.h, &at) == WResult::Success;
	if (button) {
		for (const Handle ours : {cover.h, label.h}) {
			D2RL::Widgets::Rect rect {};
			if (Widgets->getWidgetRect(Ctx, ours, &rect) != WResult::Success) continue;
			rect.x = at.x;
			rect.y = at.y;
			(void)Widgets->setWidgetRect(Ctx, ours, &rect);
		}
	}
	(void)Widgets->setWidgetVisible(Ctx, cover.h, button);
	(void)Widgets->setWidgetVisible(Ctx, label.h, button);
	size.x = 0;
	(void)Widgets->setWidgetRect(Ctx, root, &size);
	(void)Widgets->setWidgetVisible(Ctx, root, true);
}
void OurTexts() {
	Widget panel, root, stock, pad;
	if (Widgets->findPanel(Ctx, PanelName, &panel.h) != WResult::Success) return;
	Put(panel.h, "Title", TitleText, &OldTitle);
	Put(panel.h, "TopText", Failed ? FailText : HelpText, &OldHelp);
	if (Find(panel.h, PadRoot, pad)) {
		PadTexts(panel.h, pad.h);
		return;
	}
	if (!Find(panel.h, ButtonRoot, root) || !Find(panel.h, StockButton, stock)) return;   // an older data mod: the game's button, it does the same
	D2RL::Widgets::Rect at {}, size {};
	if (Widgets->getWidgetRect(Ctx, stock.h, &at) != WResult::Success || Widgets->getWidgetRect(Ctx, root.h, &size) != WResult::Success) return;
	const D2RL::Widgets::Rect rect {at.x, at.y, size.width, size.height};
	(void)Widgets->setWidgetRect(Ctx, root.h, &rect);
	Show(root.h, true);
	Show(stock.h, false);
}
void StockTexts() {
	Widget panel, root, stock, pad;
	if (!OldTab.empty()) TabsBack();
	if (Widgets->findPanel(Ctx, PanelName, &panel.h) == WResult::Success) {
		if (Find(panel.h, PadRoot, pad)) {
			D2RL::Widgets::Rect at {};
			if (Widgets->getWidgetRect(Ctx, pad.h, &at) == WResult::Success) {
				at.x = Away;
				(void)Widgets->setWidgetRect(Ctx, pad.h, &at);
			}
			(void)Widgets->setWidgetVisible(Ctx, pad.h, false);
		}
		if (!OldTitle.empty()) Put(panel.h, "Title", OldTitle.c_str(), nullptr);
		if (!OldHelp.empty()) Put(panel.h, "TopText", OldHelp.c_str(), nullptr);
		if (Find(panel.h, ButtonRoot, root) && Find(panel.h, StockButton, stock)) {
			D2RL::Widgets::Rect at {};   // away, not only hidden: the game shows it again when it opens the window for somebody else
			if (Widgets->getWidgetRect(Ctx, root.h, &at) == WResult::Success) {
				at.x = Away;
				(void)Widgets->setWidgetRect(Ctx, root.h, &at);
			}
			Show(root.h, false);
			Show(stock.h, true);
		}
	}
	OldTitle.clear();
	OldHelp.clear();
}

void EndMode(const char* why) {
	if (!InMode.exchange(false)) return;
	SetJob({});
	WaitsSince = 0;
	DoneItem = 0;
	Failed = SeenOpen = false;
	StockTexts();
	Log(std::string("window closed (") + why + ").");
}

void __cdecl OnLine(const D2RL::PluginContext*, const Pan::NpcMenuEvent* event, void*) noexcept {
	try {
		if (event == nullptr || event->npcClassId != Anya || Off.load() != nullptr || !On() || Game == 0 || InMode.load()) return;
		if (Rest.item != 0) {   // the last item is not put away yet: it stays on the cursor
			if (!Rest.asked) (void)Threads->runOnGameThread(Ctx, Resend, nullptr);
			Rest = {};
			Log("the window opens again, the last item stays on the cursor.");
		}
		UiThread.store(GetCurrentThreadId());
		SetJob({});
		Failed = SeenOpen = false;
		WaitsSince = TextsAt = 0;
		InMode.store(true);
		OpenWindow();
		if (WindowState() != Empty) { EndMode("it did not open"); return; }
		Log("window opened.");
		OurTexts();
	} catch (...) {
		if (CloseWindow()) InMode.store(false);   // never leave the window open without our mode
	}
}

// the button was pressed: in our mode the game's command never goes out, so its own Personalize can not run for a press made here
auto __cdecl OnSend(const D2RL::PluginContext*, const Net::OutgoingClientCommandRequest* request, void*) noexcept -> Net::OutgoingClientCommandOutcome {
	if (!InMode.load()) return Net::OutgoingClientCommandOutcome::PassThrough;
	try {
		static std::uintptr_t presses = 0;
		Command c {};
		const char* why = nullptr;
		if (!Read(request->bytes, request->size, c) || c.kind != KindName || c.item == 0 || c.item != ItemInside() || WindowState() != Waiting) why = "the window sent something else";
		else if (Off.load() != nullptr) why = "it is off";
		else {
			SetJob({Job::Step::Sent, c.item, c.npc, ++presses, ""});
			if (Threads->runOnGameThread(Ctx, OnHost, reinterpret_cast<void*>(presses)) != D2RL::Threads::Result::Success) why = "the loader does not reach the host";
		}
		if (why != nullptr) SetJob({Job::Step::Refused, c.item, c.npc, 0, why});
	} catch (...) {
	}
	return Net::OutgoingClientCommandOutcome::Done;
}

void __cdecl OnMoved(const D2RL::PluginContext*, const Inv::ItemMoveResult* result, void*) noexcept {
	if (result != nullptr) Ctx->LogInfo(result->outcome == Inv::ItemMoveOutcome::Applied ? "Remove a Name: the item is in the inventory." : "Remove a Name: the item stays on the cursor.");
}

// after the window: wait until the player's side has the item without the name, then put it away
void AfterStep(std::uint64_t now) {
	if (Rest.item == 0) return;
	const auto end = [](const std::string& text) { Log(text); Rest = {}; };
	const bool late = now - Rest.since > WaitMs;
	if (!Rest.asked) {
		Rest.asked = true;
		(void)Threads->runOnGameThread(Ctx, Resend, nullptr);
		return;
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle   item   = D2RL::InvalidItemHandle;
	Itm::ItemInfo      info {};
	info.structSize = Itm::ItemInfoSize;
	if (Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success || Inventory->getCursorItem(Ctx, player, &item) != Inv::Result::Success || ItemSvc->getItemInfo(Ctx, item, &info) != Itm::Result::Success
		|| info.runtimeId != Rest.item) {
		if (late) end("the item is not on the cursor any more, it is left where it is.");
		return;
	}
	bool named = true;
	(void)Units->withNativeUnit(Ctx, info.unit, [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept { *static_cast<bool*>(user) = SkUnname::Named(unit); }, &named);
	if (named && !late) return;
	if (named) Log("the player's side still shows the old name, until the next game.");
	Inv::ItemMoveRequest rq {};
	rq.structSize        = Inv::ItemMoveRequestSize;
	rq.item              = item;
	rq.target.structSize = Itm::ItemPlaceSize;
	rq.target.container  = Itm::ItemContainer::Inventory;
	rq.target.placement  = Itm::Placement::Automatic;
	rq.callback          = OnMoved;
	std::uint64_t id = 0;
	const auto r = Inventory->requestItemMove(Ctx, &rq, &id);
	if (r == Inv::Result::Conflict && !late) return;   // another move is going on
	if (r == Inv::Result::Success) Rest = {};
	else end(r == Inv::Result::NoSpace ? "no room in the inventory, the item stays on the cursor." : "the item stays on the cursor (result " + std::to_string(static_cast<unsigned>(r)) + ").");
}

void ModeStep(std::uint64_t now) {
	const int  state = WindowState();
	const Job  job   = TakeStep();
	if (job.step == Job::Step::Done) {
		if (state == Waiting) GiveBack(job.item);
		Told = false;
		SetJob({});
		DoneItem = job.item;
		DoneAt   = now;
		StockTexts();
	}
	if (DoneItem != 0) {   // first the window, then our mode: a press can not reach the game's own Personalize
		const bool tries = now - DoneAt <= WaitMs;
		if (WindowState() == Closed || (tries && CloseWindow())) {
			Rest = {DoneItem, now, false};
			EndMode("done");
			return;
		}
		if (tries) return;   // again in the next update
		if (!Told) {
			Told = true;
			Log("the loader does not close the window. The name is off; the window stays ours until it is closed by hand.");
		}
	}
	if (state == Waiting) {
		if (WaitsSince == 0) WaitsSince = now;
		// the host at work is let finish; a press it has not begun is called back, so it can not come after all
		bool give = job.step == Job::Step::Refused;
		if (!give && now - WaitsSince > WaitMs) {
			const std::lock_guard<std::mutex> hold(Lock);
			if (Now.step == Job::Step::None || Now.step == Job::Step::Sent) { Now = {Job::Step::Refused, job.item, job.npc, 0, "no answer from the host"}; give = true; }
		}
		if (give) {
			Log("not done: " + TakeStep().why + ". The item is in the window as it was.");
			SetJob({});
			GiveBack(job.item);
			WaitsSince = 0;
			Failed = true;
			OurTexts();
		}
		return;
	}
	WaitsSince = 0;
	if (state == Closed) { EndMode("by the player or the game"); return; }
	Pan::UiState ui {};
	ui.structSize = Pan::UiStateSize;
	if (Panels->getUiState(Ctx, &ui) == Pan::Result::Success) {
		const bool open = (ui.openStockPanels & (1ULL << static_cast<std::uint32_t>(Pan::StockPanel::Imbue))) != 0;
		if (open) SeenOpen = true;
		else if (SeenOpen) {   // gone without the game's own way out: an item that was inside is on the host's cursor, the player's side has to see it there
			EndMode("another window");
			(void)Threads->runOnGameThread(Ctx, Resend, nullptr);
			return;
		}
	}
	if (now - TextsAt >= 100) {
		TextsAt = now;
		OurTexts();
	}
}

// the line is there while it can work: switched on, and this PC has the host
void LineStep() {
	bool want = Off.load() == nullptr && On() && Game != 0;
	if (want) {
		Unt::SessionInfo session {};
		session.structSize = Unt::SessionInfoSize;
		want = Units->getSessionInfo(Ctx, &session) == Unt::Result::Success && (session.role == Unt::SessionRole::SinglePlayer || session.role == Unt::SessionRole::MultiplayerHost);
	}
	if (want && Line == 0) {
		char text[128];
		if (Words->getStringByKey(Ctx, LineKey, text, sizeof(text), nullptr) != D2RL::Localization::Result::Success) {
			Off.store("Needs the data part of the Skorbis QoL Bundle (D2RMM)");
			Log("off - its text is missing, install the D2RMM mod \"Skorbis QoL Bundle\" again.");
			return;
		}
		Pan::NpcMenuEntryRegistration line {};
		line.structSize = Pan::NpcMenuEntryRegistrationSize;
		line.npcClassId = Anya;
		line.labelKey   = LineLabel;
		line.callback   = OnLine;
		if (Panels->registerNpcMenuEntry(Ctx, &line, &Line) != Pan::Result::Success) {
			Line = 0;
			Off.store("The loader did not take the line in Anya's menu");
			Log("off - the loader did not take the line in Anya's menu.");
		}
	} else if (!want && Line != 0) {
		(void)Panels->unregisterNpcMenuEntry(Ctx, Line);
		Line = 0;
	}
}

void __cdecl OnUpdate(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	try {
		UiThread.store(GetCurrentThreadId());
		const std::uint64_t game = (event->flags & D2RL::Threads::ClientUpdateInGame) != 0 ? event->generation : 0;
		if (game != Game) {
			Game = game;
			Rest = {};
			LineAt = 0;
			EndMode("the game ended");
			SetJob({});
		}
		const auto now = NowMs();
		if (!OldTab.empty() && !InMode.load()) TabsBack();
		if (InMode.load()) ModeStep(now);
		else AfterStep(now);
		if (now - LineAt < 250) return;
		LineAt = now;
		LineStep();
	} catch (...) {
	}
}

char AllItems = 0;   // its address = "skunname all"

// ---- console: skunname, skunname all, skunname code ---------------------------------------------------------------------------------------------------------
void Say(const std::string& text) {
	Ctx->LogInfo(text.c_str());
	Ctx->WriteConsoleMessage(text.c_str());
}
auto Status() -> std::string {
	const char* const off = Off.load();
	return std::string("Remove a Name: ") + (off != nullptr ? "off - " + (OffLog.empty() ? std::string(off) : OffLog) : On() ? "on" : "off - switched off in the settings");
}

struct List {
	bool all = false;
	std::uint32_t seed = 0;
	std::vector<Itm::ItemInfo> items;
	void* game = nullptr;
	void* player = nullptr;
	int   shown = 0;
};
auto __cdecl Collect(const D2RL::PluginContext*, const Itm::ItemInfo* info, void* user) noexcept -> Inv::IterationAction {
	try {
		static_cast<List*>(user)->items.push_back(*info);
	} catch (...) {
		return Inv::IterationAction::Stop;
	}
	return Inv::IterationAction::Continue;
}
void __cdecl ShowItems(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* user) noexcept {
	auto& list  = *static_cast<List*>(user);
	list.game   = game;
	list.player = player;
	struct One { List& list; const Itm::ItemInfo& info; };
	for (const auto& info : list.items) {
		One one {list, info};
		(void)Units->withNativeUnit(Ctx, info.unit, [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* given) noexcept {
			auto& o = *static_cast<One*>(given);
			if (!o.list.all && o.info.container != Itm::ItemContainer::Cursor && !SkUnname::Named(unit) && (o.list.seed == 0 || o.info.generationSeed != o.list.seed)) return;
			++o.list.shown;
			try {
				Say("skunname: " + SkUnname::Describe({Ctx, o.list.game, o.list.player}, unit, o.info));
			} catch (...) {
			}
		}, &one);
	}
}
void __cdecl ItemsOnHost(const D2RL::PluginContext*, void* user) noexcept {
	try {
		List list;
		list.all = user != nullptr;
		{
			const std::lock_guard<std::mutex> hold(Lock);
			list.seed = LastSeed;
		}
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		if (Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success || Inventory->forEachInventoryItem(Ctx, player, nullptr, Collect, &list) != Inv::Result::Success) {
			Say("skunname: the items could not be read.");
			return;
		}
		(void)Units->withNativePlayer(Ctx, player, ShowItems, &list);
		Say("skunname: " + std::to_string(list.shown) + " of " + std::to_string(list.items.size()) + " items shown" + (list.all ? "." : " (on the cursor, with a name, the last one worked on; skunname all = every item)."));
	} catch (...) {
	}
}
auto SkunnameCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr || Ctx == nullptr) return D2RL::ConsoleCommandResult::Failed;
	try {
		const std::string args = command->args != nullptr ? std::string(command->args, command->argsLength) : std::string();
		Say(Status());
		if (args.find("code") != std::string::npos) {
			for (const auto& line : SkUnname::CodeLines(Ctx)) Say("skunname: " + line);
			return D2RL::ConsoleCommandResult::Handled;
		}
		if (Units == nullptr || Transaction == Mts::InvalidTransactionHandle) return D2RL::ConsoleCommandResult::Handled;
		static constexpr const char* Names[] {"closed", "empty", "item inside", "waits for the host"};
		const int state = WindowState();
		Say("skunname: " + std::to_string(SkUnname::CodePlaces()) + " places of the game's code checked and the same; window " + (state >= 0 && state <= 3 ? Names[state] : "?") + ", our mode " + (InMode.load() ? "on" : "off")
			+ ", line in Anya's menu " + (Line != 0 ? "there" : "not there"));
		if (Threads->runOnGameThread(Ctx, ItemsOnHost, args.find("all") != std::string::npos ? &AllItems : nullptr) != D2RL::Threads::Result::Success) Say("skunname: no items, this PC runs no game.");
	} catch (...) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	return D2RL::ConsoleCommandResult::Handled;
}

// ---- start -------------------------------------------------------------------------------------------------------------------------------------
auto Services(const D2RL::PluginContext* context) -> bool {
	using Query = D2RL::ServiceQueryResult;
	return Threads != nullptr && D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceUnregisterCallbackFieldEnd)
		&& Panels != nullptr && D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceUnregisterNpcMenuEntryFieldEnd)
		&& Widgets != nullptr && D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceSetWidgetRectFieldEnd)
		&& context->QueryService(&Units) == Query::Success && D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativeUnitFieldEnd)
		&& context->QueryService(&Inventory) == Query::Success && D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServiceSize)
		&& context->QueryService(&ItemSvc) == Query::Success && D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)
		&& context->QueryService(&Network) == Query::Success && D2RL::HasNetworkServiceField(Network, D2RL::NetworkServiceUnwrapOutgoingClientCommandFieldEnd)
		&& context->QueryService(&Words) == Query::Success && D2RL::HasLocalizationServiceField(Words, D2RL::LocalizationServiceRequiredSize)
		&& context->QueryService(&Mut) == Query::Success && D2RL::HasMutationServiceField(Mut, D2RL::MutationServiceRevertTransactionFieldEnd);
}

auto Wrap() -> const char* {
	if (Mut->beginTransaction(Ctx, &Transaction) != Mts::Result::Success) { Transaction = Mts::InvalidTransactionHandle; return "the loader gave no transaction"; }
	const Mts::FunctionWrapRequest request {.structSize = Mts::FunctionWrapRequestSize, .flags = 0, .priority = 0, .reserved = 0, .functionRva = SkUnname::MayNameRva, .expectedRevision = 0, .reserved2 = 0,
		.wrapper = reinterpret_cast<void*>(MayName)};
	Mts::OperationHandle one = 0;
	Mts::CommitResult    done {};
	done.structSize = Mts::CommitResultSize;
	if (Mut->stageFunctionWrap(Ctx, Transaction, &request, &one) != Mts::Result::Success || Mut->commit(Ctx, Transaction, &done) != Mts::Result::Success) {
		(void)Mut->cancelTransaction(Ctx, Transaction);
		Transaction = Mts::InvalidTransactionHandle;
		return "the loader refused the wrap";
	}
	if (Mut->getFunctionWrapNext(Ctx, Transaction, one, reinterpret_cast<void**>(&Next)) != Mts::Result::Success || Next == nullptr) {
		(void)Mut->revertTransaction(Ctx, Transaction);
		Transaction = Mts::InvalidTransactionHandle;
		return "the loader gave no way back to the game's function";
	}
	return nullptr;
}

auto Listen() -> const char* {
	Net::OutgoingClientCommandWrapperRegistration out {Net::OutgoingClientCommandWrapperRegistrationSize, Cmd::UpgradeItemOpcode, OnSend, nullptr};
	Net::OutgoingClientCommandWrapperHandle       outHandle = Net::InvalidOutgoingClientCommandWrapperHandle;
	if (Network->wrapOutgoingClientCommand(Ctx, &out, &outHandle) != Net::Result::Success) return "the loader did not take the command wrapper";
	Pan::ChildLayoutRegistration child {};
	child.structSize = Pan::ChildLayoutRegistrationSize;
	child.flags      = Pan::ChildLayoutFlags::KeyboardMouseOnly;
	child.stockPanel = Pan::StockPanel::Imbue;
	child.localId    = ButtonId;
	Pan::ChildLayoutHandle childHandle = Pan::InvalidChildLayoutHandle;
	if (Panels->registerChildLayout(Ctx, &child, &childHandle) != Pan::Result::Success) Log("the loader did not take the button with our text, the window keeps the game's button.");
	child.flags   = Pan::ChildLayoutFlags::ControllerOnly;
	child.localId = PadId;
	if (Panels->registerChildLayout(Ctx, &child, &childHandle) != Pan::Result::Success) Log("the loader did not take our words for the controller, the window keeps the game's button there.");
	D2RL::Threads::ClientUpdateCallbackRegistration update {};
	update.structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
	update.callback   = OnUpdate;
	D2RL::Threads::CallbackHandle handle = D2RL::Threads::InvalidCallbackHandle;
	return Threads->registerClientUpdateCallback(Ctx, &update, &handle) == D2RL::Threads::Result::Success ? nullptr : "the loader did not take the update callback";
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("Anya gets one more line: Remove Name. Put in an item that"),
		X("has the name of a player, press the button, the name is off."),
		X("Everything else of the item stays. It is free, as often as"),
		X("you like, and the reward of her quest is not used up."),
	};
}
auto Note() -> const char* { return Off.load(); }

}  // namespace

void UnpersonalizeSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Remove a Name",
		.desc = "Anya can take the name off an item again",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto UnpersonalizeStatus() -> std::string { return Status(); }

auto UnpersonalizeInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (!context->RegisterConsoleCommand("skunname", SkunnameCommand, "Skorbis: Remove a Name state and the items with a name; skunname all = every item, with a checksum; skunname code = the places of the game's code."))
		context->LogInfo("Remove a Name: console command skunname could not be registered.");
	try {
		if (!Services(context)) {
			Off.store("Needs D2RLoader 1.4.2 or newer");
			OffLog = "this D2RLoader lacks a service it needs (1.4.2 or newer)";
		} else if (const std::string place = SkUnname::CheckCode(context); !place.empty()) {
			Off.store("Not available with this game or D2RLoader version");
			OffLog = "the game's code is not the one of build 3.4.95032 (" + place + ")";
		} else {
			const char* why = Wrap();
			if (why == nullptr) why = Listen();
			Off.store(why != nullptr ? "Not available with this D2RLoader version" : nullptr);
			if (why != nullptr) {
				OffLog = why;
				UnpersonalizeUnload();
			}
		}
	} catch (...) {
		Off.store("Not started");
	}
	return Off.load() == nullptr;
}

void UnpersonalizeUnload() noexcept {
	InMode.store(false);
	if (Mut != nullptr && Transaction != Mts::InvalidTransactionHandle) (void)Mut->revertTransaction(Ctx, Transaction);
	Transaction = Mts::InvalidTransactionHandle;
}
