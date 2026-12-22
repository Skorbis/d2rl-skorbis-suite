// Skorbis UI Bundle - module "Charm Inventory" ([charm_inventory]): our OWN charm inventory.
//
// Own rewrite on the D2RLoader SDK after Dimentio's Charm Inventory idea and feature list (his permission; none of his code).
// Our own window per size (1162 x 1713, like the other Skorbis windows).
//   - InventoryService: player page "charms" (keep that id forever - saves), size from [charm_inventory] size (5x4 / 10x4 /
//     6x6 / 10x6 / 10x8 / 10x12), item policy = charms only (item type "char" and below), charm policy = only page charms count (option:
//     inventory charms too), inactive charm tint. All at load only -> size / rule / tint changes need a Diablo II restart.
//   - PanelService: ONE panel per size is written by the data mod (skorbis-ui-bundle/charmpanel_<size>hd.json); we register only
//     the chosen one (localId CharmPanel_<size>, CloseOnEscape + GameplayLeftSlot) and bind its grid skorbis-ui-bundle/CharmGrid.
//   - Button: Inventory Buttons slot "ui.charm" (inventory_slots.cpp) -> CharmInventoryToggle.
//   - InputService: "Open Charm Inventory" + "Move hovered charm to/from Charm Inventory" (Controls > Skorbis, no default key).
//   - Ctrl + Alt + Left Click (ItemInteractionService) from inventory / cube / personal + shared stash -> page, page -> inventory;
//     the move runs on the game thread (UI item handles are stale there: look the charm up again by runtime id / cell).
//   - Tooltip hints (SharedEventService item tooltip, action footer), plugin service "charms" v1, console skcharm.
// Off when Dimentio's d2rl-charm-inv.dll is loaded (two pages would fight over the charm rule) - grey note in Extensions.
//
// SAVE NOTE: the page is stored in the character save. Loaded without the bundle, D2RLoader backs up the save and takes those
// charms out. Retail saves keep ONE ownerless custom page: charms of another charm page plugin land in ours.

#include "bundle.h"
#include "settings_model.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/plugin_communication.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <new>
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {

const char* const Sect = "charm_inventory";
constexpr int64_t HoverWindowMs = 1000;   // the move hotkey acts on the last tooltip item only if it is this recent

struct SizeDef { const char* key; const char* shown; uint32_t w, h; };
constexpr SizeDef Sizes[] = {
	{"half", "5 x 4", 5, 4}, {"default", "10 x 4", 10, 4}, {"six", "6 x 6", 6, 6}, {"10x6", "10 x 6", 10, 6},
	{"double", "10 x 8", 10, 8}, {"triple", "10 x 12", 10, 12},
};

const D2RL::PluginContext*               Ctx       = nullptr;
const D2RL::InventoryService*            Inv       = nullptr;
const D2RL::ItemService*                 ItemSvc   = nullptr;
const D2RL::PanelService*                Panels    = nullptr;
const D2RL::InputService*                Input     = nullptr;
const D2RL::ItemInteractionService*      Clicks    = nullptr;
D2RL::Inventory::PageRegistrationHandle  Page      = D2RL::Inventory::InvalidHandle;
D2RL::Panels::RegistrationHandle         Panel     = D2RL::Panels::InvalidHandle;
D2RL::Input::ActionHandle                OpenKey   = D2RL::Input::InvalidHandle;
D2RL::Input::ActionHandle                MoveKey   = D2RL::Input::InvalidHandle;
bool        Active      = false;   // page + panel registered
bool        FeaturesOn  = false;   // [charm_inventory] enabled && [bundle] enabled at game start
bool        HisPlugin   = false;
bool        SharedWrite = false;
bool        LogMode     = false;
SizeDef     Size        = Sizes[1];   // the default: 10 x 4
std::string PanelId     = "CharmPanel_default";
std::string State       = "not started";   // skcharm state: what happened at load
std::string Tint        = "yellow";
bool        AllowInv    = false;
std::string StartState  = "off";   // start items: listener state / last result

auto Live(const char* key) noexcept -> bool {
	return Active && FeaturesOn && SkorbisBundleOn() && SkorbisCfgBool(Sect, key, true);
}

// last item the game built a tooltip for (UI thread only)
bool                  Hovered     = false;
D2RL::Items::ItemInfo HoveredInfo {};
int64_t               HoveredAtMs = 0;
D2RL::ItemHandle      LastLoggedTip = D2RL::InvalidItemHandle;

auto NowMs() noexcept -> int64_t {
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// charm bases (vanilla itemtypes Equiv "char"): cm1 small, cm2 large, cm3 grand, cs2 crafted sunder charm
auto IsCharmCode(uint32_t code) noexcept -> bool {
	return code == D2RL::Items::MakeItemCode("cm1") || code == D2RL::Items::MakeItemCode("cm2") || code == D2RL::Items::MakeItemCode("cm3")
	    || code == D2RL::Items::MakeItemCode("cs2");
}

auto ContainerName(D2RL::Items::ItemContainer c) noexcept -> const char* {
	switch (c) {
	case D2RL::Items::ItemContainer::Inventory: return "Inventory";
	case D2RL::Items::ItemContainer::Cube: return "Cube";
	case D2RL::Items::ItemContainer::PersonalStash: return "PersonalStash";
	case D2RL::Items::ItemContainer::SharedStash: return "SharedStash";
	case D2RL::Items::ItemContainer::CustomPage: return "CustomPage";
	case D2RL::Items::ItemContainer::Belt: return "Belt";
	case D2RL::Items::ItemContainer::Equipment: return "Equipment";
	case D2RL::Items::ItemContainer::Cursor: return "Cursor";
	default: return "Other";
	}
}

auto ReadItem(const D2RL::PluginContext* c, D2RL::ItemHandle item, D2RL::Items::ItemInfo* info) noexcept -> bool {
	if (ItemSvc == nullptr || item == D2RL::InvalidItemHandle) return false;
	*info            = {};
	info->structSize = D2RL::Items::ItemInfoSize;
	return ItemSvc->getItemInfo(c, item, info) == D2RL::Items::Result::Success;
}

auto PanelOpen(const D2RL::PluginContext* c) noexcept -> bool {
	if (!Active || Panels == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetPanelInfoFieldEnd)) return false;
	D2RL::Panels::PanelInfo info {};
	info.structSize = D2RL::Panels::PanelInfoSize;
	return Panels->getPanelInfo(c, Panel, &info) == D2RL::Panels::Result::Success && info.presentationState == D2RL::Panels::PresentationState::Open;
}

// can this container take part in a Ctrl+Alt move? (source of a move into the page, or the page itself)
auto MovableFrom(D2RL::Items::ItemContainer c) noexcept -> bool {
	switch (c) {
	case D2RL::Items::ItemContainer::Inventory:
	case D2RL::Items::ItemContainer::Cube:
	case D2RL::Items::ItemContainer::PersonalStash:
	case D2RL::Items::ItemContainer::CustomPage: return true;
	case D2RL::Items::ItemContainer::SharedStash: return SharedWrite;   // needs the SharedStashWrite capability
	default: return false;
	}
}

// ---- only one of each unique charm in the page (setting one_of_each_unique) --------------------------------------------------
struct TwinSearch { int32_t record; uint32_t self; bool found; };
auto __cdecl FindTwin(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* userData) noexcept -> D2RL::Inventory::IterationAction {
	auto* s = static_cast<TwinSearch*>(userData);
	if (item->quality != D2RL::Items::Quality::Unique || !IsCharmCode(item->code) || item->qualityRecordId != s->record || item->runtimeId == s->self)
		return D2RL::Inventory::IterationAction::Continue;
	s->found = true;
	return D2RL::Inventory::IterationAction::Stop;
}
// true = info is a unique charm and the page already holds another one of the same kind (UI or game thread)
auto UniqueTwin(const D2RL::PluginContext* c, D2RL::PlayerHandle player, const D2RL::Items::ItemInfo& info) noexcept -> bool {
	if (!FeaturesOn || info.quality != D2RL::Items::Quality::Unique || !IsCharmCode(info.code) || !SkorbisCfgBool(Sect, "one_of_each_unique", true)) return false;
	TwinSearch search {info.qualityRecordId, info.runtimeId, false};
	const D2RL::Inventory::ItemFilter filter {D2RL::Inventory::ItemFilterSize, 0, D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::CustomPage), 0};
	return Inv->forEachInventoryItem(c, player, &filter, FindTwin, &search) == D2RL::Inventory::Result::Success && search.found;
}
auto UniqueTwin(const D2RL::PluginContext* c, const D2RL::Items::ItemInfo& info) noexcept -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	return Inv != nullptr && Inv->getLocalPlayer(c, &player) == D2RL::Inventory::Result::Success && UniqueTwin(c, player, info);
}

// ---- the move (game thread): page -> inventory, everything else -> page; all-or-nothing --------------------------------
struct PendingMove {
	D2RL::PlayerHandle         uiPlayer;
	uint32_t                   runtimeId;
	uint32_t                   code;
	D2RL::Items::ItemContainer from;
	int32_t                    x, y;
	const char*                source;   // log only
};

struct CharmSearch {
	const PendingMove* job;
	D2RL::ItemHandle   byId;
	D2RL::ItemHandle   byCell;
	uint32_t           seen;
};

auto __cdecl FindCharm(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* userData) noexcept -> D2RL::Inventory::IterationAction {
	auto* s = static_cast<CharmSearch*>(userData);
	if (s == nullptr || item == nullptr) return D2RL::Inventory::IterationAction::Stop;
	++s->seen;
	if (item->code != s->job->code) return D2RL::Inventory::IterationAction::Continue;
	if (item->runtimeId == s->job->runtimeId) { s->byId = item->handle; return D2RL::Inventory::IterationAction::Stop; }
	if (item->container == s->job->from && item->x == s->job->x && item->y == s->job->y) s->byCell = item->handle;
	return D2RL::Inventory::IterationAction::Continue;
}

auto Locate(const D2RL::PluginContext* c, D2RL::PlayerHandle player, const PendingMove& job, CharmSearch* s) noexcept -> D2RL::Inventory::Result {
	*s = {&job, D2RL::InvalidItemHandle, D2RL::InvalidItemHandle, 0};
	const D2RL::Inventory::ItemFilter filter {D2RL::Inventory::ItemFilterSize, 0, D2RL::Items::AllItemContainers, 0};
	return Inv->forEachInventoryItem(c, player, &filter, FindCharm, s);
}

void __cdecl RunMove(const D2RL::PluginContext* c, void* userData) noexcept {
	auto* move = static_cast<PendingMove*>(userData);
	if (move == nullptr) return;
	const PendingMove job = *move;
	delete move;
	const bool toPage = job.from != D2RL::Items::ItemContainer::CustomPage;

	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	const auto pr = Inv->getLocalPlayer(c, &player);
	CharmSearch search {};
	auto er = pr == D2RL::Inventory::Result::Success ? Locate(c, player, job, &search) : pr;
	if (search.byId == D2RL::InvalidItemHandle && search.byCell == D2RL::InvalidItemHandle && job.uiPlayer != D2RL::InvalidPlayerHandle) {
		player = job.uiPlayer;
		er     = Locate(c, player, job, &search);
	}
	const D2RL::ItemHandle item = search.byId != D2RL::InvalidItemHandle ? search.byId : search.byCell;
	char line[220];
	std::snprintf(line, sizeof(line), "Charm Inventory move (%s): local player %u, item scan %u (%u items), found %s.", job.source, static_cast<unsigned>(pr),
		static_cast<unsigned>(er), search.seen, search.byId != D2RL::InvalidItemHandle ? "by id" : (search.byCell != D2RL::InvalidItemHandle ? "by cell" : "NOTHING"));
	c->LogInfo(line);
	if (item == D2RL::InvalidItemHandle) return;
	if (D2RL::Items::ItemInfo info {}; toPage && ReadItem(c, item, &info) && UniqueTwin(c, player, info)) {
		c->LogInfo("Charm Inventory move: this unique charm is in the Charm Inventory already (only one of each) - nothing moved.");
		return;
	}

	D2RL::Items::ExistingItemOperation op {};
	op.structSize                        = D2RL::Items::ExistingItemOperationSize;
	op.kind                              = D2RL::Items::ExistingItemOperationKind::Move;
	op.item                              = item;
	op.move.destination.structSize       = D2RL::Items::ItemDestinationSize;
	op.move.destination.container        = toPage ? D2RL::Items::ItemContainer::CustomPage : D2RL::Items::ItemContainer::Inventory;
	op.move.destination.placement        = D2RL::Items::Placement::Automatic;
	op.move.destination.customPageHandle = toPage ? Page : 0;
	const D2RL::Items::ExistingItemTransaction tx {D2RL::Items::ExistingItemTransactionSize, 0, player, 1, 0, &op};
	D2RL::Items::ExistingItemTransactionResult result {};
	result.structSize = D2RL::Items::ExistingItemTransactionResultSize;
	const auto r = ItemSvc->executeExistingItemTransaction(c, &tx, &result);
	if (r == D2RL::Items::Result::Success)
		std::snprintf(line, sizeof(line), "Charm Inventory move (%s): %s -> %s.", job.source, ContainerName(job.from), toPage ? "Charm Inventory" : "Inventory");
	else
		std::snprintf(line, sizeof(line), "Charm Inventory move (%s): %s -> %s FAILED (result %u, failure index %u) - no room? Nothing moved.", job.source,
			ContainerName(job.from), toPage ? "Charm Inventory" : "Inventory", static_cast<unsigned>(r), result.failureIndex);
	c->LogInfo(line);
}

auto QueueMove(const D2RL::PluginContext* c, D2RL::PlayerHandle uiPlayer, const D2RL::Items::ItemInfo& info, const char* source) noexcept -> bool {
	if (ItemSvc == nullptr || Inv == nullptr) return false;
	auto* move = new (std::nothrow) PendingMove {uiPlayer, info.runtimeId, info.code, info.container, info.x, info.y, source};
	if (move == nullptr) return false;
	if (threads->runOnGameThread(c, RunMove, move) != D2RL::Threads::Result::Success) {
		delete move;
		c->LogInfo("Charm Inventory move: could not queue the move on the game thread (TCP/IP client?) - nothing moved.");
		return false;
	}
	return true;
}

// ---- Ctrl + Alt + Left Click ---------------------------------------------------------------------------------------------
auto __cdecl OnItemClick(const D2RL::PluginContext* c, const D2RL::ItemInteractions::ItemInteractionEvent* e, void*) noexcept -> D2RL::ItemInteractions::Decision {
	using namespace D2RL::ItemInteractions;
	if (!Active || c == nullptr || e == nullptr || e->structSize < ItemInteractionEventRequiredSize) return Decision::Continue;
	if (LogMode) {
		char line[200];
		std::snprintf(line, sizeof(line), "skcharm log: click action=%u container=%s page=%d cell=(%d,%d) input=%u modifiers=0x%X.", static_cast<unsigned>(e->action),
			ContainerName(e->container), e->inventoryPage, e->cellX, e->cellY, static_cast<unsigned>(e->inputSource), e->modifiers);
		c->LogInfo(line);
	}
	const uint32_t ctrlAlt = ModifierBit(Modifier::Control) | ModifierBit(Modifier::Alt);
	// the game's own Ctrl + Left Click into the open page: not for a second charm of the same unique
	if (e->action == Action::Activate && (e->modifiers & ctrlAlt) == ModifierBit(Modifier::Control) && e->container == D2RL::Items::ItemContainer::Inventory && PanelOpen(c)) {
		D2RL::Items::ItemInfo info {};
		if (ReadItem(c, e->item, &info) && UniqueTwin(c, info)) return Decision::Consume;
	}
	if (!Live("ctrl_alt_click")) return Decision::Continue;
	if (e->action != Action::Activate || (e->modifiers & ctrlAlt) != ctrlAlt || !MovableFrom(e->container)) return Decision::Continue;
	D2RL::Items::ItemInfo info {};
	if (!ReadItem(c, e->item, &info) || !IsCharmCode(info.code)) return Decision::Continue;   // not a charm: the game decides
	info.container = e->container;
	return QueueMove(c, e->player, info, "Ctrl+Alt+click") ? Decision::Consume : Decision::Continue;
}

// ---- tooltip hints (+ the hovered item for the move hotkey) ---------------------------------------------------------------
void AppendText(D2RL::SharedEvents::ItemTooltipEvent* e, const char* text) noexcept {
	if (e->text == nullptr || e->capacity == 0) return;
	const size_t have = e->length, add = std::strlen(text);
	if (have + add + 1 > e->capacity) return;
	std::memcpy(e->text + have, text, add + 1);
	e->length = static_cast<uint32_t>(have + add);
}

// for the drop line hook (charm_drop_line.cpp): the last tooltip item + every charm class id seen (UI thread)
std::uint32_t TipId = 0, TipClass = 0;
bool          TipCharm = false;
std::uint32_t CharmClasses[8] {};
int           CharmClassCount = 0;
std::uint64_t DropDecisions = 0, DropYes = 0;

void NoteCharmClass(std::uint32_t cls) noexcept {
	for (int i = 0; i < CharmClassCount; ++i) if (CharmClasses[i] == cls) return;
	if (CharmClassCount < 8) CharmClasses[CharmClassCount++] = cls;
}

// hook question: is this item (unit id, class id) a charm whose footer should say Move? Only while our window is open: then
// the stock Drop branch can only be an inventory or page item (stash / cube cannot be open beside our left window).
// "our window is open" for the hook: the hook runs inside the game's tooltip builder, where an SDK call crashed (getPanelInfo
// -> loader -> unit lookup with a bad context). So a frame callback asks the UI thread every ~50 ms and the hook only reads this.
std::atomic<bool> OpenCache {false};
std::atomic<bool> OpenQueued {false};
std::atomic<bool> DropFixOn {true};
const D2RL::OverlayService*   Overlay = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;
std::chrono::steady_clock::time_point LastOpenPoll {};

const D2RL::LocalizationService* Loc = nullptr;
auto GameText(const D2RL::PluginContext* c, const char* key) -> std::string {
	if (Loc == nullptr) return {};
	char buf[512] {};
	uint32_t need = 0;
	return Loc->getStringByKey(c, key, buf, sizeof(buf), &need) == D2RL::Localization::Result::Success ? std::string(buf) : std::string();
}

// The "Ctrl + Left Click to ..." line on D2RLoader 1.4.2+: the loader itself writes "Move" while a page window is open - on every
// item, also where Ctrl + Left Click does nothing. The SDK 0.6.0 footer edit puts it right: a charm says Move, another item in the
// inventory loses the line. Older loaders: the hook in charm_drop_line.cpp.
std::atomic<bool> FooterSdk {false};
std::string       FooterDrop, FooterMove;   // the game's two texts in its language (UI thread)
std::uint64_t     FooterSeen = 0, FooterMoves = 0, FooterRemoved = 0;

void __cdecl OnFooter(const D2RL::PluginContext* c, D2RL::SharedEvents::ItemTooltipEditEvent* e, void*) noexcept {
	constexpr uint32_t removeEnd = static_cast<uint32_t>(offsetof(D2RL::SharedEvents::ItemTooltipEditEvent, remove) + sizeof(uint32_t));
	if (c == nullptr || e == nullptr || e->structSize < removeEnd || e->part != D2RL::SharedEvents::ItemTooltipEditPart::ActionFooter) return;
	if (!Active || !FeaturesOn || !SkorbisBundleOn() || e->text == nullptr || e->replacement == nullptr || FooterMove.empty() || !PanelOpen(c)) return;
	D2RL::Items::ItemInfo info {};
	if (!ReadItem(c, e->item, &info)) return;
	const bool ours = info.container == D2RL::Items::ItemContainer::CustomPage, inv = info.container == D2RL::Items::ItemContainer::Inventory;
	if (!ours && !inv) return;
	++FooterSeen;
	try {
		std::string text(e->text, e->length);
		const bool charm = IsCharmCode(info.code) && !(inv && UniqueTwin(c, info));   // a charm that cannot go in gets no Move line
		const std::size_t move = text.find(FooterMove), drop = FooterDrop.empty() ? std::string::npos : text.find(FooterDrop);
		if (charm) {
			if (move != std::string::npos || drop == std::string::npos) return;   // already right
			text.replace(drop, FooterDrop.size(), FooterMove);
			++FooterMoves;
		} else {
			if (move == std::string::npos) return;
			std::size_t from = text.rfind('\n', move), to = text.find('\n', move);   // the whole line (a colour code can stand before the text)
			from = from == std::string::npos ? 0 : from + 1;
			if (to == std::string::npos) { to = text.size(); if (from > 0) --from; } else ++to;
			text.erase(from, to - from);
			++FooterRemoved;
			if (text.empty()) { e->remove = 1; return; }
		}
		if (text.size() + 1 > e->replacementCapacity) return;
		std::memcpy(e->replacement, text.c_str(), text.size() + 1);
		e->replacementLength = static_cast<uint32_t>(text.size());
	} catch (...) {}
}
auto RegisterFooter(const D2RL::PluginContext* c) noexcept -> bool {
	// the hover listener came with the same SDK: without it the loader does not know the footer part
	if (!D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceHoverDisplayFieldEnd)) return false;
	D2RL::SharedEvents::ItemTooltipEditListener l {};
	l.structSize = D2RL::SharedEvents::ItemTooltipEditListenerSize;
	l.flags      = D2RL::SharedEvents::ItemTooltipEditIncludeNamedParts;
	l.callback   = OnFooter;
	D2RL::SharedEvents::ListenerHandle h = D2RL::SharedEvents::InvalidHandle;
	return events->registerItemTooltipEditListener(c, &l, &h) == D2RL::SharedEvents::Result::Success;
}

void __cdecl PollOpen(const D2RL::PluginContext* c, void*) noexcept {
	if (!CharmDropLineHasTexts()) {
		try { CharmDropLineSetTexts(GameText(c, "d2r:InventoryItemTooltipAppenderDrop"), GameText(c, "d2r:InventoryItemTooltipAppenderMove")); } catch (...) {}
	}
	if (FooterSdk.load() && FooterMove.empty()) {
		try {
			FooterDrop = GameText(c, "d2r:InventoryItemTooltipAppenderDrop");
			FooterMove = GameText(c, "d2r:InventoryItemTooltipAppenderMove");
		} catch (...) {}
	}
	OpenCache.store(PanelOpen(c));
	DropFixOn.store(Live("drop_line_fix"));
	OpenQueued.store(false);
}
void __cdecl OnFrame(const D2RL::PluginContext* c, const D2RL::Overlay::Frame* frame, void*) noexcept {
	if (frame == nullptr || !Active) return;
	const auto now = std::chrono::steady_clock::now();
	if (now - LastOpenPoll < std::chrono::milliseconds(50) || OpenQueued.exchange(true)) return;
	LastOpenPoll = now;
	if (threads->runOnUiThread(c, PollOpen, nullptr) != D2RL::Threads::Result::Success) OpenQueued.store(false);
}

auto __cdecl DecideMove(std::uint32_t unitId, std::uint32_t classId) noexcept -> bool {
	++DropDecisions;
	if (!DropFixOn.load() || !OpenCache.load()) return false;   // no SDK calls in here (see OpenCache)
	bool charm = false;
	if (unitId == TipId && classId == TipClass) charm = TipCharm;
	else for (int i = 0; i < CharmClassCount; ++i) if (CharmClasses[i] == classId) charm = true;
	if (charm) ++DropYes;
	return charm;
}

void __cdecl OnTooltip(const D2RL::PluginContext* c, D2RL::SharedEvents::ItemTooltipEvent* e, void*) noexcept {
	if (!Active || !FeaturesOn || c == nullptr || e == nullptr || e->structSize < D2RL::SharedEvents::ItemTooltipEventRequiredSize) return;
	D2RL::Items::ItemInfo info {};
	if (!ReadItem(c, e->item, &info)) return;
	TipId = info.runtimeId;
	TipClass = info.classId;
	TipCharm = IsCharmCode(info.code);
	if (TipCharm) NoteCharmClass(info.classId);
	if (IsCharmCode(info.code) && MovableFrom(info.container)) {
		Hovered     = true;
		HoveredInfo = info;
		HoveredAtMs = NowMs();
	} else Hovered = false;
	if (LogMode && e->item != LastLoggedTip) {
		LastLoggedTip = e->item;
		char line[160];
		std::snprintf(line, sizeof(line), "skcharm log: tooltip item container=%s cell=(%d,%d) charm=%s.", ContainerName(info.container), info.x, info.y,
			IsCharmCode(info.code) ? "yes" : "no");
		c->LogInfo(line);
	}
	if (!IsCharmCode(info.code) || !Live("tooltip_hints")) return;
	const bool open = PanelOpen(c);
	if (info.container != D2RL::Items::ItemContainer::CustomPage && UniqueTwin(c, info)) {
		AppendText(e, "Already one in the Charm Inventory");
		return;
	}
	// the game's own footer already says "Ctrl + Left Click to Move" here (OnFooter, or the hook on an older loader) - no second line
	const bool gameSaysMove = open && (FooterSdk.load() || (CharmDropLineOn() && Live("drop_line_fix")));
	switch (info.container) {
	case D2RL::Items::ItemContainer::CustomPage:
		if (!gameSaysMove) AppendText(e, "Ctrl + Left Click to Move to Inventory");
		break;
	case D2RL::Items::ItemContainer::Inventory:
		if (!gameSaysMove) AppendText(e, open ? "Ctrl + Left Click to Move to Charm Inventory" : "Ctrl + Alt + Left Click to Move to Charm Inventory");
		break;
	case D2RL::Items::ItemContainer::Cube:
	case D2RL::Items::ItemContainer::PersonalStash:
	case D2RL::Items::ItemContainer::SharedStash:
		if (MovableFrom(info.container) && SkorbisCfgBool(Sect, "ctrl_alt_click", true)) AppendText(e, "Ctrl + Alt + Left Click to Move to Charm Inventory");
		break;
	default: break;
	}
}

// ---- move hovered charm (hotkey / service) -------------------------------------------------------------------------------
auto MoveHovered(const D2RL::PluginContext* c, const char* source) noexcept -> bool {
	if (!Active || !FeaturesOn || !Hovered || NowMs() - HoveredAtMs > HoverWindowMs) {
		if (LogMode) c->LogInfo("skcharm log: move hovered charm - no recent tooltip item.");
		return false;
	}
	Hovered = false;   // one move per tooltip
	return QueueMove(c, D2RL::InvalidPlayerHandle, HoveredInfo, source);
}

auto __cdecl MoveKeyPressed(const D2RL::PluginContext* c, const D2RL::Input::ActionEvent* e, void*) noexcept -> D2RL::Input::ActionResult {
	if (!Active || !FeaturesOn || !SkorbisBundleOn() || e == nullptr || e->kind != D2RL::Input::ActionEventKind::Pressed) return D2RL::Input::ActionResult::Ignored;
	return MoveHovered(c, "hotkey") ? D2RL::Input::ActionResult::Handled : D2RL::Input::ActionResult::Ignored;
}

auto __cdecl OpenKeyPressed(const D2RL::PluginContext* c, const D2RL::Input::ActionEvent* e, void*) noexcept -> D2RL::Input::ActionResult {
	if (!Active || !FeaturesOn || !SkorbisBundleOn() || e == nullptr || e->kind != D2RL::Input::ActionEventKind::Pressed) return D2RL::Input::ActionResult::Ignored;
	(void)Panels->togglePanel(c, Panel);
	return D2RL::Input::ActionResult::Handled;
}

// ---- plugin service "charms" v1 (provider skorbis-ui-bundle) ---------------------------------------------------------
struct SkorbisCharmService {
	using IsOpenFn    = bool(__cdecl*)(const D2RL::PluginContext* caller) noexcept;
	using ToggleFn    = bool(__cdecl*)(const D2RL::PluginContext* caller) noexcept;
	using MoveHoverFn = bool(__cdecl*)(const D2RL::PluginContext* caller) noexcept;
	uint32_t    serviceSize;
	uint32_t    serviceVersion;
	IsOpenFn    isCharmPageOpen;    // UI thread
	ToggleFn    toggleCharmPage;    // UI thread
	MoveHoverFn moveHoveredCharm;   // UI thread or input callback; queues the move, true = queued
};
auto __cdecl ServiceIsOpen(const D2RL::PluginContext*) noexcept -> bool { return Ctx != nullptr && PanelOpen(Ctx); }
auto __cdecl ServiceToggle(const D2RL::PluginContext*) noexcept -> bool {
	return Ctx != nullptr && Active && FeaturesOn && Panels->togglePanel(Ctx, Panel) == D2RL::Panels::Result::Success;
}
auto __cdecl ServiceMoveHovered(const D2RL::PluginContext*) noexcept -> bool { return Ctx != nullptr && MoveHovered(Ctx, "service"); }
const SkorbisCharmService CharmService {sizeof(SkorbisCharmService), 1, ServiceIsOpen, ServiceToggle, ServiceMoveHovered};

auto PublishService(const D2RL::PluginContext* c) -> std::string {
	const D2RL::PluginCommunicationService* comm = nullptr;
	if (c->QueryService(&comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize))
		return "no communication service";
	D2RL::PluginCommunication::PublishServiceRequest rq {};
	rq.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
	rq.name           = "charms";
	rq.serviceVersion = 1;
	rq.tableSize      = sizeof(CharmService);
	rq.table          = &CharmService;
	const auto r = comm->publishService(c, &rq);
	return r == D2RL::PluginCommunication::Result::Success ? "published" : "refused " + std::to_string(static_cast<unsigned>(r));
}

// ---- page policy -----------------------------------------------------------------------------------------------------
// The request names only the item's types, so the charm itself is read from the cursor (every placement by hand comes from there;
// Ctrl + Left Click is checked in OnItemClick, our own moves in RunMove).
auto __cdecl CharmPolicy(const D2RL::PluginContext* c, const D2RL::Inventory::ItemPolicyRequest* rq, void*) noexcept -> D2RL::Inventory::ItemPolicyDecision {
	if (D2RL::Inventory::ItemPolicyRequestMatchesType(rq, D2RL::Inventory::MakeItemTypeFourCC("char"))) {
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		D2RL::ItemHandle held = D2RL::InvalidItemHandle;
		D2RL::Items::ItemInfo info {};
		if (rq->reason == D2RL::Inventory::ItemPlacementReason::LocalMove && Inv->getLocalPlayer(c, &player) == D2RL::Inventory::Result::Success
			&& Inv->getCursorItem(c, player, &held) == D2RL::Inventory::Result::Success && ReadItem(c, held, &info) && UniqueTwin(c, player, info)) {
			return D2RL::Inventory::ItemPolicyDecision::Reject;
		}
		return D2RL::Inventory::ItemPolicyDecision::Allow;
	}
	if (rq != nullptr && rq->reason == D2RL::Inventory::ItemPlacementReason::SavedItemRestore) return D2RL::Inventory::ItemPolicyDecision::RemoveOnly;
	return D2RL::Inventory::ItemPolicyDecision::Reject;
}

// his DLL loaded, or next to ours in the plugins folder (load order is not ours to pick)
auto FindHisPlugin() -> bool {
	if (GetModuleHandleW(L"d2rl-charm-inv.dll") != nullptr) return true;
	HMODULE self = nullptr;
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&FindHisPlugin), &self))
		return false;
	wchar_t buf[MAX_PATH] {};
	if (GetModuleFileNameW(self, buf, MAX_PATH) == 0) return false;
	std::error_code ec;
	return std::filesystem::exists(std::filesystem::path(buf).parent_path() / L"d2rl-charm-inv.dll", ec);
}

// ---- console: skcharm / skcharm log / skcharm state ----------------------------------------------------------------------
auto StateLine(const D2RL::PluginContext* c) -> std::string {
	std::string pageInfo = "no page";
	if (Inv != nullptr && Page != D2RL::Inventory::InvalidHandle && D2RL::HasInventoryServiceField(Inv, D2RL::InventoryServiceGetPlayerPageConfigurationInfoFieldEnd)) {
		D2RL::Inventory::PlayerPageConfigurationInfo pi {};
		pi.structSize = D2RL::Inventory::PlayerPageConfigurationInfoSize;
		const auto r = Inv->getPlayerPageConfigurationInfo(c, Page, &pi);
		pageInfo = r == D2RL::Inventory::Result::Success
			? "page " + std::to_string(pi.width) + "x" + std::to_string(pi.height) + " state " + std::to_string(static_cast<unsigned>(pi.state))
			: "page info result " + std::to_string(static_cast<unsigned>(r));
	}
	return "Charm Inventory " SKORBIS_BUNDLE_VERSION ": " + State + " | size " + Size.key + " (" + Size.shown + "), panel skorbis-ui-bundle/" + PanelId
		+ (PanelOpen(c) ? " OPEN" : " closed") + " | " + pageInfo + " | rule " + (FeaturesOn ? (AllowInv ? "page + inventory" : "page only") : "vanilla")
		+ ", tint " + Tint + " | Ctrl+Alt+click " + (Live("ctrl_alt_click") ? "on" : "off") + ", hints " + (Live("tooltip_hints") ? "on" : "off")
		+ ", shared stash " + (SharedWrite ? "yes" : "no") + ", log " + (LogMode ? "on" : "off") + " | start items " + StartState
		+ (FooterSdk.load() ? " | footer by the SDK: seen " + std::to_string(FooterSeen) + ", Drop->Move " + std::to_string(FooterMoves) + ", line removed "
			+ std::to_string(FooterRemoved) + ", texts " + (FooterMove.empty() ? "missing" : "ok") : "")
		+ " | " + CharmDropLineStatus() + ", decisions " + std::to_string(DropDecisions)
		+ " (move " + std::to_string(DropYes) + "), charm classes " + std::to_string(CharmClassCount) + ", texts " + (CharmDropLineHasTexts() ? "ok" : "missing");
}

void __cdecl ReportState(const D2RL::PluginContext* c, void*) noexcept {
	const std::string line = StateLine(c);
	c->WriteConsoleMessage(line.c_str());
	c->LogInfo(line.c_str());
}

void __cdecl ToggleOnUi(const D2RL::PluginContext* c, void*) noexcept {
	const auto r = Panels->togglePanel(c, Panel);
	if (r != D2RL::Panels::Result::Success) {
		char line[96];
		std::snprintf(line, sizeof(line), "skcharm: could not open the Charm Inventory (result %u).", static_cast<unsigned>(r));
		c->WriteConsoleMessage(line);
	}
}

auto SkcharmCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* cmd, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (cmd == nullptr || cmd->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	const std::string args = cmd->args != nullptr ? std::string(cmd->args, cmd->argsLength) : std::string();
	if (args.find("log") != std::string::npos) {
		LogMode = !LogMode;
		cmd->plugin->WriteConsoleMessage(LogMode ? "skcharm: log ON (item clicks + tooltip items -> skorbis-ui-bundle.log)." : "skcharm: log OFF.");
		return D2RL::ConsoleCommandResult::Handled;
	}
	if (args.find("state") != std::string::npos || !Active || !FeaturesOn) {
		return threads->runOnUiThread(cmd->plugin, ReportState, nullptr) == D2RL::Threads::Result::Success ? D2RL::ConsoleCommandResult::Handled
			: D2RL::ConsoleCommandResult::Failed;
	}
	return threads->runOnUiThread(cmd->plugin, ToggleOnUi, nullptr) == D2RL::Threads::Result::Success ? D2RL::ConsoleCommandResult::Handled
		: D2RL::ConsoleCommandResult::Failed;
}

void RegisterAction(const D2RL::PluginContext* c, const char* id, const char* name, D2RL::Input::ActionCallback cb, D2RL::Input::ActionHandle* h) {
	const D2RL::Input::ActionRegistration a {
		.structSize       = D2RL::Input::ActionRegistrationSize,
		.flags            = 0,
		.logicalId        = id,
		.displayName      = name,
		.category         = "Skorbis",
		.defaultPrimary   = {D2RL::Input::Key::None, D2RL::Input::Modifier::None},
		.defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None},
		.callback         = cb,
		.userData         = nullptr,
	};
	if (const auto r = Input->registerAction(c, &a, h); r != D2RL::Input::Result::Success) {
		char line[160];
		std::snprintf(line, sizeof(line), "Charm Inventory: hotkey \"%s\" could not be registered (result %u).", name, static_cast<unsigned>(r));
		c->LogInfo(line);
	}
}

auto RegisterClicksAndTooltip(const D2RL::PluginContext* c) -> std::string {
	std::string s;
	if (c->QueryService(&Clicks) == D2RL::ServiceQueryResult::Success && D2RL::HasItemInteractionServiceField(Clicks, D2RL::ItemInteractionServiceRequiredSize)) {
		uint32_t mask = D2RL::ItemInteractions::DefaultContainerMask;
		if (D2RL::HasItemInteractionServiceField(Clicks, D2RL::ItemInteractionServiceSupportedContainerMaskFieldEnd))
			mask |= Clicks->supportedContainerMask & D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::SharedStash);
		const D2RL::ItemInteractions::ItemInteractionListener l {D2RL::ItemInteractions::ItemInteractionListenerSize, 0, 0, 0, OnItemClick, nullptr, mask, 0};
		D2RL::ItemInteractions::ListenerHandle h = D2RL::ItemInteractions::InvalidHandle;
		const auto r = Clicks->registerListener(c, &l, &h);
		s += r == D2RL::ItemInteractions::Result::Success ? "clicks ok" : "clicks refused " + std::to_string(static_cast<unsigned>(r));
	} else s += "no click service";
	// hint at the bottom of the action footer (under the game's own hints); a loader that refuses it -> description bottom
	const D2RL::SharedEvents::ItemTooltipRegion regions[] = {D2RL::SharedEvents::ItemTooltipRegion::ActionFooter, D2RL::SharedEvents::ItemTooltipRegion::Description};
	const char* names[] = {"footer", "description"};
	for (int i = 0; i < 2; ++i) {
		D2RL::SharedEvents::ItemTooltipListener t {};
		t.structSize = D2RL::SharedEvents::ItemTooltipListenerSize;
		t.region     = regions[i];
		t.position   = D2RL::SharedEvents::ItemTooltipPosition::Bottom;
		t.anchor     = D2RL::SharedEvents::ItemTooltipAnchor::None;
		t.fallback   = D2RL::SharedEvents::ItemTooltipFallback::Omit;
		t.callback   = OnTooltip;
		D2RL::SharedEvents::ListenerHandle h = D2RL::SharedEvents::InvalidHandle;
		const auto r = events->registerItemTooltipListener(c, &t, &h);
		if (r == D2RL::SharedEvents::Result::Success) return s + ", hints " + names[i];
	}
	return s + ", no tooltip listener";
}

// ---- start items for NEW characters (LifecycleService CharacterCreated: inline on the game thread, after the charstats start
// items, before the first save; never for a loaded character). [charm_inventory] start_items + start_item_list =
// "cm1,cm2" (item codes; each a Magic charm with random affixes at the character's level). Each goes into the page
// (automatic placement); a code the page refuses (not a charm) or that does not fit is logged and skipped.
std::string StartList;          // read at load (the row in Extensions shows it)

void __cdecl OnCharacterCreated(const D2RL::PluginContext* c, const D2RL::Lifecycle::CharacterCreatedEvent* e, void*) noexcept {
	if (c == nullptr || e == nullptr || !Active || !FeaturesOn || ItemSvc == nullptr || !SkorbisCfgBool(Sect, "start_items", false)) return;
	int made = 0, failed = 0;
	std::size_t pos = 0;
	while (pos < StartList.size()) {
		std::size_t end = StartList.find(',', pos);
		if (end == std::string::npos) end = StartList.size();
		std::string entry = StartList.substr(pos, end - pos);
		pos = end + 1;
		while (!entry.empty() && entry.front() == ' ') entry.erase(entry.begin());
		while (!entry.empty() && entry.back() == ' ') entry.pop_back();
		if (entry.empty()) continue;
		if (const auto colon = entry.find(':'); colon != std::string::npos) entry = entry.substr(0, colon);   // old ":magic" suffix: ignored
		if (entry.size() < 3 || entry.size() > 4) { ++failed; continue; }
		D2RL::Items::ItemCreateSpec spec {};
		spec.structSize                      = D2RL::Items::ItemCreateSpecSize;
		spec.flags                           = D2RL::Items::ItemCreateFlagBit(D2RL::Items::ItemCreateFlag::StartItem);
		entry.resize(4, ' ');   // 3-letter codes end in a space
		spec.code                            = D2RL::Items::MakeItemCode(entry[0], entry[1], entry[2], entry[3]);
		spec.quality                         = D2RL::Items::Quality::Magic;   // the game makes no Normal-quality charm (tested: Unsupported)
		spec.qualityRecordId                 = D2RL::Items::RandomQualityRecord;
		spec.itemLevel                       = e->level > 0 ? e->level : 1;
		spec.seedMode                        = D2RL::Items::SeedMode::Random;
		spec.quantity                        = D2RL::Items::DefaultValue;
		spec.durability                      = D2RL::Items::DefaultValue;
		spec.stateFlags                      = D2RL::Items::ItemStateIdentified;
		spec.destination.structSize          = D2RL::Items::ItemDestinationSize;
		spec.destination.container           = D2RL::Items::ItemContainer::CustomPage;
		spec.destination.placement           = D2RL::Items::Placement::Automatic;
		spec.destination.customPageHandle    = Page;
		D2RL::ItemHandle h = D2RL::InvalidItemHandle;
		const auto r = ItemSvc->createItem(c, e->player, &spec, &h);
		if (r == D2RL::Items::Result::Success) ++made;
		else {
			++failed;
			c->LogInfo(("Charm Inventory start item \"" + entry + "\" failed (result " + std::to_string(static_cast<unsigned>(r)) + ").").c_str());
		}
	}
	StartState = "last new character: " + std::to_string(made) + " made, " + std::to_string(failed) + " failed";
	c->LogInfo(("Charm Inventory start items: " + StartState + ".").c_str());
}

void RegisterStartItems(const D2RL::PluginContext* c) {
	StartList = SkorbisCfg(Sect, "start_item_list", "");
	const D2RL::LifecycleService* life = nullptr;
	if (c->QueryService(&life) != D2RL::ServiceQueryResult::Success || !D2RL::HasLifecycleServiceField(life, D2RL::LifecycleServiceCharacterCreatedFieldEnd)) {
		StartState = "no CharacterCreated event in this loader";
		return;
	}
	D2RL::Lifecycle::CharacterCreatedListener l {};
	l.structSize = D2RL::Lifecycle::CharacterCreatedListenerSize;
	l.callback   = OnCharacterCreated;
	D2RL::Lifecycle::ListenerHandle h {};
	const auto r = life->registerCharacterCreatedListener(c, &l, &h);
	StartState = r == D2RL::Lifecycle::Result::Success ? (SkorbisCfgBool(Sect, "start_items", false) ? "on (" + (StartList.empty() ? std::string("empty list") : StartList) + ")" : std::string("off"))
		: "listener refused " + std::to_string(static_cast<unsigned>(r));
}

// No "same size for all players" setting: the loader reads [d2rl] match only from a plugin's EMBEDDED default config (SDK
// examples/config-file), a line in our toml changes nothing (tested: fingerprint unchanged).

// ---- Options > Extensions ----------------------------------------------------------------------------------------------
std::string StartRow;   // the X row's text must outlive Items()
auto SizeOptions() -> std::vector<SkModel::Opt> {   // the menu = the size table
	std::vector<SkModel::Opt> v;
	for (const auto& s : Sizes) v.push_back({s.key, s.shown});
	return v;
}
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	const std::string list = SkorbisCfg(Sect, "start_item_list", "");
	StartRow = "Start item list (edit start_item_list in the toml): " + (list.empty() ? std::string("empty") : list);
	std::vector<SkModel::Item> v {
		R(E("Size", Sect, "size", "default", SizeOptions())),
		X("Make the size smaller only with an empty Charm Inventory page."),
		R(B("Inventory charms count too", Sect, "allow_inventory_charms", "false")),
		X("Careful: with this on, or with Charm Inventory off, the game"),
		X("deletes spare unique charms on load. Stash them first."),
		B("Only one of each unique charm", Sect, "one_of_each_unique", "true"),
		R(E("Inactive charm colour", Sect, "inactive_charm_tint", "yellow",
			{{"yellow", "Yellow"}, {"red", "Red"}, {"green", "Green"}, {"blue", "Blue"}, {"pale_red", "Pale red"}, {"default", "Game default"}})),
		B("Ctrl + Alt + Left Click moves charms", Sect, "ctrl_alt_click", "true"),
		B("Tooltip hints", Sect, "tooltip_hints", "true"),
	};
	// D2RLoader 1.4.2+ writes "Move" itself, so there is no choice to make
	if (!FooterSdk.load()) v.push_back(B("\"Move\" instead of \"Drop\" in charm tooltips", Sect, "drop_line_fix", "true"));
	v.push_back(B("Start items for new characters", Sect, "start_items", "false"));
	v.push_back(X(StartRow.c_str()));
	v.push_back(X("Idea + window art: Dimentio's Charm Inventory, his permission."));
	return v;
}

auto Note() -> const char* {
	return HisPlugin ? "Off - untick Dimentio's plugin in D2RMM" : nullptr;
}

auto Fail(const D2RL::PluginContext* c, const char* what, unsigned r) -> bool {
	State = std::string(what) + " failed (result " + std::to_string(r) + ") - off";
	c->LogInfo(("Charm Inventory: " + State + ".").c_str());
	return false;
}

}  // namespace

auto CharmInventoryActive() noexcept -> bool { return Active && FeaturesOn; }
auto CharmInventoryCountsInventory() noexcept -> bool { return AllowInv; }
void CharmInventoryUnload() noexcept {
	CharmDropLineUnload();
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
auto CharmInventoryOpen() noexcept -> bool { return Ctx != nullptr && PanelOpen(Ctx); }
void CharmInventorySize(int& w, int& h) noexcept { w = static_cast<int>(Size.w); h = static_cast<int>(Size.h); }
void CharmInventoryToggle(const D2RL::PluginContext* context) noexcept {
	if (!Active || !FeaturesOn) return;
	const auto r = Panels->togglePanel(context, Panel);
	if (r != D2RL::Panels::Result::Success) {
		char line[120];
		std::snprintf(line, sizeof(line), "Charm Inventory: togglePanel failed (result %u).", static_cast<unsigned>(r));
		context->LogInfo(line);
	}
}

auto CharmInventoryInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Charm Inventory",
		.desc = "Charms in their own window",
		.enSection = Sect,
		.enKey = "enabled",
		.restart = true,
		.items = Items,
		.note = Note,
	});
	if (!context->RegisterConsoleCommand("skcharm", SkcharmCommand, "Skorbis: open/close the Charm Inventory; 'skcharm state'; 'skcharm log' = log item clicks + tooltips."))
		context->LogInfo("Charm Inventory: console command skcharm could not be registered.");

	HisPlugin = FindHisPlugin();
	if (HisPlugin) {
		State = "Dimentio's Charm Inventory (d2rl-charm-inv.dll) is loaded - our module off";
		context->LogInfo(("Charm Inventory: " + State + ".").c_str());
		return false;
	}
	if (context->QueryService(&Inv) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasInventoryServiceField(Inv, D2RL::InventoryServiceConfigurePlayerPageCharmPolicyFieldEnd)) {
		Inv = nullptr;
		State = "this D2RLoader lacks the player page services - off";
		context->LogInfo(("Charm Inventory: " + State + ".").c_str());
		return false;
	}
	if (context->QueryService(&Panels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceBindPlayerPageGridFieldEnd)) {
		Panels = nullptr;
		State = "this D2RLoader lacks the panel services - off";
		context->LogInfo(("Charm Inventory: " + State + ".").c_str());
		return false;
	}
	if (context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)) ItemSvc = nullptr;

	// settings (load only)
	FeaturesOn = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	const std::string sizeKey = SkorbisCfg(Sect, "size", "default");
	for (const auto& s : Sizes) if (sizeKey == s.key) Size = s;
	PanelId  = std::string("CharmPanel_") + Size.key;
	AllowInv = SkorbisCfgBool(Sect, "allow_inventory_charms", false);
	Tint     = SkorbisCfg(Sect, "inactive_charm_tint", "yellow");
	using TintE = D2RL::Inventory::PlayerPageInactiveCharmTint;
	const TintE tint = Tint == "red" ? TintE::Red : Tint == "green" ? TintE::Green : Tint == "blue" ? TintE::Blue
		: Tint == "pale_red" ? TintE::PaleRed : Tint == "default" ? TintE::Default : TintE::Yellow;
	if (Tint != "red" && Tint != "green" && Tint != "blue" && Tint != "pale_red" && Tint != "default") Tint = "yellow";

	// 1) the page (id "charms" - keep it forever)
	const D2RL::Inventory::PlayerPageRegistration reg {D2RL::Inventory::PlayerPageRegistrationSize, 0, "charms"};
	if (const auto r = Inv->registerPlayerPage(context, &reg, &Page); r != D2RL::Inventory::Result::Success) return Fail(context, "registerPlayerPage charms", static_cast<unsigned>(r));
	const D2RL::Inventory::PlayerPageConfiguration cfg {D2RL::Inventory::PlayerPageConfigurationSize, 0, Size.w, Size.h};
	if (const auto r = Inv->configurePlayerPage(context, Page, &cfg); r != D2RL::Inventory::Result::Success) return Fail(context, "configurePlayerPage", static_cast<unsigned>(r));
	D2RL::Inventory::PlayerPageItemPolicy pol {};
	pol.structSize = D2RL::Inventory::PlayerPageItemPolicySize;
	pol.page       = Page;
	pol.callback   = CharmPolicy;
	if (const auto r = Inv->configurePlayerPageItemPolicy(context, &pol); r != D2RL::Inventory::Result::Success) return Fail(context, "item policy (charms only)", static_cast<unsigned>(r));
	D2RL::Inventory::PlayerPageCharmPolicyConfiguration charms {};
	charms.structSize = D2RL::Inventory::PlayerPageCharmPolicyConfigurationSize;
	charms.flags      = static_cast<uint32_t>(tint);
	charms.page       = Page;
	// module off = the vanilla rule (inventory charms count, page charms inactive); the page stays, so nothing is lost
	charms.policy     = !FeaturesOn ? D2RL::Inventory::PlayerPageCharmPolicy::StockInventoryOnly
	                  : AllowInv ? D2RL::Inventory::PlayerPageCharmPolicy::StockInventoryAndPlayerPage : D2RL::Inventory::PlayerPageCharmPolicy::PlayerPageOnly;
	if (const auto r = Inv->configurePlayerPageCharmPolicy(context, &charms); r != D2RL::Inventory::Result::Success) return Fail(context, "charm policy", static_cast<unsigned>(r));

	// 2) the window of the chosen size + its grid
	D2RL::Panels::PanelRegistration pr {};
	pr.structSize = D2RL::Panels::PanelRegistrationSize;
	pr.flags      = D2RL::Panels::PanelFlags::CloseOnEscape | D2RL::Panels::PanelFlags::GameplayLeftSlot;
	pr.localId    = PanelId.c_str();
	if (const auto r = Panels->registerPanel(context, &pr, &Panel); r != D2RL::Panels::Result::Success) return Fail(context, ("registerPanel " + PanelId).c_str(), static_cast<unsigned>(r));
	D2RL::Panels::PlayerPageGridBinding bind {};
	bind.structSize = D2RL::Panels::PlayerPageGridBindingSize;
	bind.panel      = Panel;
	bind.page       = Page;
	bind.childName  = "skorbis-ui-bundle/CharmGrid";
	if (const auto r = Panels->bindPlayerPageGrid(context, &bind); r != D2RL::Panels::Result::Success) return Fail(context, "bindPlayerPageGrid", static_cast<unsigned>(r));
	Active = true;

	if (!FeaturesOn) {
		State = "module off ([charm_inventory] enabled = false or bundle off): vanilla rule, page kept, no button / hotkeys / hints";
		context->LogInfo(("Charm Inventory: " + State + ".").c_str());
		return true;
	}

	// 3) hotkeys, Ctrl+Alt+click, hints, service
	std::string extras;
	if (context->QueryService(&Input) == D2RL::ServiceQueryResult::Success && D2RL::HasInputServiceField(Input, D2RL::InputServiceRequiredSize)) {
		RegisterAction(context, "toggle_charm_inventory", "Open Charm Inventory", OpenKeyPressed, &OpenKey);
		RegisterAction(context, "move_hovered_charm", "Move hovered charm to/from Charm Inventory", MoveKeyPressed, &MoveKey);
		extras = "hotkeys ok";
	} else {
		Input  = nullptr;
		extras = "no input service";
	}
	if (ItemSvc != nullptr) {
		SharedWrite = D2RL::HasItemServiceCapability(ItemSvc, D2RL::Items::ItemServiceCapability::SharedStashWrite);
		extras += ", " + RegisterClicksAndTooltip(context);
	} else extras += ", no item service (no moves / hints)";
	extras += ", service charms " + PublishService(context);
	if (context->QueryService(&Loc) != D2RL::ServiceQueryResult::Success || !D2RL::HasLocalizationServiceField(Loc, D2RL::LocalizationServiceRequiredSize)) Loc = nullptr;
	if (Loc != nullptr && context->QueryService(&Overlay) == D2RL::ServiceQueryResult::Success && D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) {
		const D2RL::Overlay::CallbackRegistration fr {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, -6, OnFrame, nullptr};
		if (Overlay->registerFrameCallback(context, &fr, &FrameCb) == D2RL::Overlay::Result::Success) {
			FooterSdk.store(RegisterFooter(context));
			if (!FooterSdk.load()) (void)CharmDropLineInit(context, DecideMove);   // [charm_inventory] drop_line_fix switches it live
		}
	}
	RegisterStartItems(context);
	extras += ", start items " + StartState;
	State = "active (" + extras + ")";
	context->LogInfo(("Charm Inventory: " + State + "; size " + Size.key + ", panel " + PanelId + ".").c_str());
	return true;
}
