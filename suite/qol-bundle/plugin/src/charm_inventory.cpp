// Skorbis QoL Bundle - module "Charm Inventory" ([charm_inventory]): our OWN charm inventory.
//
// Own rewrite on the D2RLoader SDK after Dimentio's Charm Inventory idea and feature list (his permission; none of his code).
// Our own window per size (1162 x 1713, like the other Skorbis windows).
//   - InventoryService: player page "charms" (keep that id forever - saves), size from [charm_inventory] size (5x4 / 10x4 /
//     6x6 / 10x6 / 10x8 / 10x12), item policy = charms only (item type "char" and below), charm policy = only page charms count (option:
//     inventory charms too), inactive charm tint. All at load only -> size / rule / tint changes need a Diablo II restart.
//   - PanelService: ONE panel per size is written by the data mod (skorbis-qol-bundle/charmpanel_<size>hd.json); we register only
//     the chosen one (localId CharmPanel_<size>, CloseOnEscape + GameplayLeftSlot) and bind its grid skorbis-qol-bundle/CharmGrid.
//   - Button "ui.charm" (charm_button.cpp) -> CharmInventoryToggle.
//   - InputService: "Open Charm Inventory" (Shift+C at first) + "Move hovered charm" (no default key), Controls > Skorbis.
//   - Ctrl + Alt + Left Click (ItemInteractionService) from inventory / cube / personal + shared stash -> page, page -> inventory;
//     the move runs on the game thread (UI item handles are stale there: look the charm up again by runtime id / cell).
//     A charm we would move is never left to the game, also when we can not move it: to the game this click can be "Drop". Then a line says why.
//     Guest in a TCP/IP game: there is no game thread, so this click moves nothing. It is taken all the same, and the tooltip does not name it.
//   - Tooltip hints (SharedEventService item tooltip, action footer), plugin service "charms" (charms_api.h), console skcharm.
//
// THE PAGE COMES FIRST, the window second. The charms lie on the page in the character save: loaded without a plugin that has it, D2RLoader makes a copy of
// the save and takes them out of the character. So this is the last part of the bundle's load (nothing of ours can fail after it), it asks for no window before it
// has the page, and it keeps the page with the module or the bundle switched off (then with the game's own rule for charms). The UI Bundle holds the same page while
// we do not have it; who has it when is decided in charm_page_rule.h, how the two speak is in charm_page_api.h. A page that comes only after our load has no
// window (the loader binds them during the load), but the charms are safe. Dimentio's plugin runs = the page is his, this module is off.
// Retail saves keep ONE ownerless page: charms of another charm page plugin land in ours. Extended saves know whose page it is.

#include "qol.h"
#include "charm_page_api.h"
#include "charm_page_rule.h"
#include "charms_api.h"
#include "identify.h"
#include "settings_model.h"

#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/console.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <new>
#include <string>
#include <utility>
#include <vector>

#include <windows.h>

namespace {

const char* const Sect = "charm_inventory";
auto BundleOn() noexcept -> bool { return CfgBool("bundle", "enabled", true); }
constexpr int64_t HoverWindowMs = 1000;   // the move hotkey acts on the last tooltip item only if it is this recent

const D2RL::PluginContext*               Ctx       = nullptr;
const D2RL::InventoryService*            Inv       = nullptr;
const D2RL::ItemService*                 ItemSvc   = nullptr;
const D2RL::SharedEventService*          Events    = nullptr;
const D2RL::PluginCommunicationService*  Comm      = nullptr;
const D2RL::UnitService*                 UnitsSvc  = nullptr;   // only for the service "charms" v2
const D2RL::InputService*                Input     = nullptr;
const D2RL::ItemInteractionService*      Clicks    = nullptr;
const D2RL::ChatCommandService*          Chat      = nullptr;   // nullptr = the lines only in the log
D2RL::Inventory::PageRegistrationHandle  Page      = D2RL::Inventory::InvalidHandle;
D2RL::Panels::RegistrationHandle         Panel     = D2RL::Panels::InvalidHandle;
D2RL::Input::ActionHandle                OpenKey   = D2RL::Input::InvalidHandle;
D2RL::Input::ActionHandle                MoveKey   = D2RL::Input::InvalidHandle;
SkCharmPage::Grip Grip;            // the page (charm_page_rule.h). Written while the plugins load, only read afterwards
SkCharmPage::Qol  Got = SkCharmPage::Qol::Off;
bool        OldUi       = false;   // an older UI Bundle runs, with a Charm Inventory of its own
bool        Active      = false;   // page + panel registered: the module runs
bool        FeaturesOn  = false;   // [charm_inventory] enabled && [bundle] enabled at game start
bool        HisPlugin   = false;
bool        SharedWrite = false;
bool        LogMode     = false;
SkCharmPage::SizeDef Size = SkCharmPage::Sizes[1];   // the default: 10 x 4
std::string PanelId     = "CharmPanel_default";
std::string State       = "not started";   // skcharm state: what happened at load
bool        Started     = false;   // the last step of the load is done: before it nobody knows whether we are on or off
std::string Tint        = "yellow";
bool        TakeOnly    = false;   // the size is not known in this start: the biggest page, and nothing new goes in (PageAdmits)
SkCharmPage::Work Rule  = SkCharmPage::Work::Page;   // which charms work, once the loader took it (Grip.charms)
std::atomic_bool  Safe {false};    // no window, but the charms are on a page: ours or the one the UI Bundle holds
D2RL::Inventory::PlayerPageInactiveCharmTint TintNow = D2RL::Inventory::PlayerPageInactiveCharmTint::Yellow;
std::atomic<const SkCharmPage::Table*> UiPage {nullptr};   // the UI Bundle has our functions
std::string StartState  = "off";   // start items: listener state / last result

auto Live(const char* key) noexcept -> bool {
	return Active && FeaturesOn && BundleOn() && CfgBool(Sect, key, true);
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

// UI thread. Not sure = no guest: then the move says itself that it did not work
auto IsGuest(const D2RL::PluginContext* c) noexcept -> bool {
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	return UnitsSvc != nullptr && D2RL::HasUnitServiceField(UnitsSvc, D2RL::UnitServiceGetSessionInfoFieldEnd) && UnitsSvc->getSessionInfo(c, &session) == D2RL::Units::Result::Success
		&& session.role == D2RL::Units::SessionRole::MultiplayerClient;
}

// Why nothing moved, at the mouse or in the chat. A moment later on the UI thread: not in the middle of a click.
constexpr const char* NoSizeText = "The size of the Charm Inventory is not known. You can only take charms out.";
void __cdecl SayOnUi(const D2RL::PluginContext* c, void* text) noexcept {
	const char* const line = static_cast<const char*>(text);
	try {
		if (!NoticeAtMouse(line) && Chat != nullptr) (void)Chat->postLocalLine(c, line);
	} catch (...) {}
}
void Say(const D2RL::PluginContext* c, const char* text) noexcept {   // a text that stays
	c->LogInfo(text);
	(void)Threads->runOnUiThread(c, SayOnUi, const_cast<char*>(text));
}

auto ReadItem(const D2RL::PluginContext* c, D2RL::ItemHandle item, D2RL::Items::ItemInfo* info) noexcept -> bool {
	if (ItemSvc == nullptr || item == D2RL::InvalidItemHandle) return false;
	*info            = {};
	info->structSize = D2RL::Items::ItemInfoSize;
	return ItemSvc->getItemInfo(c, item, info) == D2RL::Items::Result::Success;
}

auto ToggleWindow(const D2RL::PluginContext* c) noexcept -> D2RL::Panels::Result;   // UI thread; charm_one_tab.inc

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
	if (!FeaturesOn || info.quality != D2RL::Items::Quality::Unique || !IsCharmCode(info.code) || !CfgBool(Sect, "one_of_each_unique", true)) return false;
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
	if (toPage && TakeOnly) {
		c->LogInfo("Charm Inventory move: the size of the page is not known in this start, charms can only be taken out - nothing moved.");
		return;
	}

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
	if (D2RL::Items::ItemInfo at {}; ItemLockCharmStays(ReadItem(c, item, &at) ? at.container : job.from)) {   // a charm for sure: the click and the hotkey looked
		c->LogInfo("Charm Inventory move: the charms are locked (Lock) - nothing moved.");
		return;
	}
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
	if (r == D2RL::Items::Result::Success) return;   // a full page answers Conflict (seen in the game)
	Say(c, r != D2RL::Items::Result::Conflict && r != D2RL::Items::Result::NoSpace ? "The charm was not moved. Try it again." : toPage ? "There is no room for it in the Charm Inventory." : "There is no room for it in your inventory.");
}

auto QueueMove(const D2RL::PluginContext* c, D2RL::PlayerHandle uiPlayer, const D2RL::Items::ItemInfo& info, const char* source) noexcept -> bool {
	if (ItemSvc == nullptr || Inv == nullptr) return false;
	auto* move = new (std::nothrow) PendingMove {uiPlayer, info.runtimeId, info.code, info.container, info.x, info.y, source};
	if (move == nullptr) return false;
	if (Threads->runOnGameThread(c, RunMove, move) != D2RL::Threads::Result::Success) {
		delete move;
		Say(c, IsGuest(c) ? "As a guest you can not move charms this way." : "The charm was not moved. Try it again.");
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
		if (ReadItem(c, e->item, &info) && IsCharmCode(info.code)) {
			if (TakeOnly) {   // the page would refuse it, and nobody knows what the game does then
				Say(c, NoSizeText);
				return Decision::Consume;
			}
			if (UniqueTwin(c, info)) return Decision::Consume;
		}
	}
	if (!Live("ctrl_alt_click")) return Decision::Continue;
	if (e->action != Action::Activate || (e->modifiers & ctrlAlt) != ctrlAlt || !MovableFrom(e->container)) return Decision::Continue;
	D2RL::Items::ItemInfo info {};
	if (!ReadItem(c, e->item, &info) || !IsCharmCode(info.code)) return Decision::Continue;   // not a charm: the game decides
	info.container = e->container;
	// ours from here on, whatever becomes of it: the game would drop the charm
	if (TakeOnly && e->container != D2RL::Items::ItemContainer::CustomPage) Say(c, NoSizeText);
	else (void)QueueMove(c, e->player, info, "Ctrl+Alt+click");
	return Decision::Consume;
}

// ---- tooltip hints (+ the hovered item for the move hotkey) ---------------------------------------------------------------
void AppendText(D2RL::SharedEvents::ItemTooltipEvent* e, const char* text) noexcept {
	if (e->text == nullptr || e->capacity == 0) return;
	const size_t have = e->length, add = std::strlen(text);
	if (have + add + 1 > e->capacity) return;
	std::memcpy(e->text + have, text, add + 1);
	e->length = static_cast<uint32_t>(have + add);
}

const D2RL::LocalizationService* Loc = nullptr;
auto GameText(const D2RL::PluginContext* c, const char* key) -> std::string {
	if (Loc == nullptr) return {};
	char buf[512] {};
	uint32_t need = 0;
	return Loc->getStringByKey(c, key, buf, sizeof(buf), &need) == D2RL::Localization::Result::Success ? std::string(buf) : std::string();
}

// The "Ctrl + Left Click to ..." line on D2RLoader 1.4.2+: the loader itself writes "Move" while a page window is open - on every
// item, also where Ctrl + Left Click does nothing. The SDK 0.6.0 footer edit puts it right: a charm says Move, another item in the
// inventory loses the line.
std::atomic<bool> FooterSdk {false};
std::string       FooterDrop, FooterMove;   // the game's two texts in its language (UI thread)
std::uint64_t     FooterSeen = 0, FooterMoves = 0, FooterRemoved = 0;

void __cdecl OnFooter(const D2RL::PluginContext* c, D2RL::SharedEvents::ItemTooltipEditEvent* e, void*) noexcept {
	constexpr uint32_t removeEnd = static_cast<uint32_t>(offsetof(D2RL::SharedEvents::ItemTooltipEditEvent, remove) + sizeof(uint32_t));
	if (c == nullptr || e == nullptr || e->structSize < removeEnd || e->part != D2RL::SharedEvents::ItemTooltipEditPart::ActionFooter) return;
	if (!Active || !FeaturesOn || !BundleOn() || e->text == nullptr || e->replacement == nullptr || FooterMove.empty() || !PanelOpen(c)) return;
	D2RL::Items::ItemInfo info {};
	if (!ReadItem(c, e->item, &info)) return;
	const bool ours = info.container == D2RL::Items::ItemContainer::CustomPage, inv = info.container == D2RL::Items::ItemContainer::Inventory;
	if (!ours && !inv) return;
	++FooterSeen;
	try {
		std::string text(e->text, e->length);
		const bool charm = IsCharmCode(info.code) && !(inv && (TakeOnly || UniqueTwin(c, info)));   // a charm that cannot go in gets no Move line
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
	if (!D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceHoverDisplayFieldEnd)) return false;
	D2RL::SharedEvents::ItemTooltipEditListener l {};
	l.structSize = D2RL::SharedEvents::ItemTooltipEditListenerSize;
	l.flags      = D2RL::SharedEvents::ItemTooltipEditIncludeNamedParts;
	l.callback   = OnFooter;
	D2RL::SharedEvents::ListenerHandle h = D2RL::SharedEvents::InvalidHandle;
	return Events->registerItemTooltipEditListener(c, &l, &h) == D2RL::SharedEvents::Result::Success;
}

void __cdecl FetchTexts(const D2RL::PluginContext* c, void*) noexcept {   // UI thread; asked again with a charm's tooltip until the game has its texts
	if (!FooterMove.empty()) return;
	try {
		FooterDrop = GameText(c, "d2r:InventoryItemTooltipAppenderDrop");
		FooterMove = GameText(c, "d2r:InventoryItemTooltipAppenderMove");
	} catch (...) {}
}

void __cdecl OnTooltip(const D2RL::PluginContext* c, D2RL::SharedEvents::ItemTooltipEvent* e, void*) noexcept {
	if (!Active || !FeaturesOn || c == nullptr || e == nullptr || e->structSize < D2RL::SharedEvents::ItemTooltipEventRequiredSize) return;
	D2RL::Items::ItemInfo info {};
	if (!ReadItem(c, e->item, &info)) return;
	if (FooterSdk.load() && FooterMove.empty()) (void)Threads->runOnUiThread(c, FetchTexts, nullptr);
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
	if (TakeOnly) return;   // it can not go in now
	const bool open = PanelOpen(c);
	if (info.container != D2RL::Items::ItemContainer::CustomPage && UniqueTwin(c, info)) {
		AppendText(e, "Already one in the Charm Inventory");
		return;
	}
	if (IsGuest(c)) return;   // our click moves nothing there
	if (PadInUse()) return;   // there A picks a charm up, and the game says so in its line at the bottom
	// the game's own footer already says "Ctrl + Left Click to Move" here (OnFooter) - no second line
	const bool gameSaysMove = open && FooterSdk.load();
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
		if (MovableFrom(info.container) && CfgBool(Sect, "ctrl_alt_click", true)) AppendText(e, "Ctrl + Alt + Left Click to Move to Charm Inventory");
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
	if (TakeOnly && HoveredInfo.container != D2RL::Items::ItemContainer::CustomPage) {
		Say(c, NoSizeText);
		return false;
	}
	return QueueMove(c, D2RL::InvalidPlayerHandle, HoveredInfo, source);
}

auto __cdecl MoveKeyPressed(const D2RL::PluginContext* c, const D2RL::Input::ActionEvent* e, void*) noexcept -> D2RL::Input::ActionResult {
	if (!Active || !FeaturesOn || !BundleOn() || e == nullptr || e->kind != D2RL::Input::ActionEventKind::Pressed) return D2RL::Input::ActionResult::Ignored;
	return MoveHovered(c, "hotkey") ? D2RL::Input::ActionResult::Handled : D2RL::Input::ActionResult::Ignored;
}

auto __cdecl OpenKeyPressed(const D2RL::PluginContext* c, const D2RL::Input::ActionEvent* e, void*) noexcept -> D2RL::Input::ActionResult {
	if (!Active || !FeaturesOn || !BundleOn() || e == nullptr || e->kind != D2RL::Input::ActionEventKind::Pressed) return D2RL::Input::ActionResult::Ignored;
	(void)ToggleWindow(c);
	return D2RL::Input::ActionResult::Handled;
}

// ---- plugin service "charms" (charms_api.h) ------------------------------------------------------------------------------
auto __cdecl ServiceIsOpen(const D2RL::PluginContext*) noexcept -> bool { return Ctx != nullptr && PanelOpen(Ctx); }
auto __cdecl ServiceToggle(const D2RL::PluginContext*) noexcept -> bool {
	return Ctx != nullptr && Active && FeaturesOn && ToggleWindow(Ctx) == D2RL::Panels::Result::Success;
}
auto __cdecl ServiceMoveHovered(const D2RL::PluginContext*) noexcept -> bool { return Ctx != nullptr && MoveHovered(Ctx, "service"); }

auto ServiceReady() noexcept -> bool {
	return Ctx != nullptr && Active && FeaturesOn && ItemSvc != nullptr && UnitsSvc != nullptr && D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequirementsFieldEnd)
		&& D2RL::HasUnitServiceField(UnitsSvc, D2RL::UnitServiceToItemHandleFieldEnd) && D2RL::HasInventoryServiceField(Inv, D2RL::InventoryServiceAdvancedStashFieldEnd);
}
auto __cdecl ServiceReadPage(D2RL::UnitHandle player, SkCharms::Page* page) noexcept -> bool {
	if (page == nullptr || page->structSize < sizeof(SkCharms::Page) || player == D2RL::InvalidUnitHandle || Ctx == nullptr) return false;
	SkCharms::Page out {sizeof(SkCharms::Page), 0, 0, 0, 0, 0};
	const bool counts = Grip.charms && Rule != SkCharmPage::Work::Inventory;   // else the game's own rule
	out.flags = (counts ? SkCharms::PageCounts : 0U) | (!counts || Rule == SkCharmPage::Work::Both ? SkCharms::InventoryCounts : 0U) | (CfgBool(Sect, "one_of_each_unique", true) ? SkCharms::OneOfEach : 0U);
	if (ServiceReady() && !TakeOnly) {   // not usable: the Armory leaves it alone from the start
		D2RL::Items::ItemPlace place {};
		place.structSize       = D2RL::Items::ItemPlaceSize;
		place.owner            = player;
		place.container        = D2RL::Items::ItemContainer::CustomPage;
		place.placement        = D2RL::Items::Placement::Exact;
		place.customPageHandle = Page;
		D2RL::Inventory::ContainerInfo info {};
		info.structSize = D2RL::Inventory::ContainerInfoSize;
		if (Inv->getContainerInfo(Ctx, &place, &info) == D2RL::Inventory::Result::Success && info.width > 0 && info.height > 0) {
			out.flags |= SkCharms::PageUsable;
			out.width = info.width; out.height = info.height; out.freeCells = info.freeCells;
		}
	}
	*page = out;
	return true;
}
// The item, player and page handles of a transaction belong to the plugin that runs it, so all of them are made here. The Lock is not
// asked: this is no move by hand, and its owner is the only one who uses it.
auto __cdecl ServiceMoveItem(D2RL::UnitHandle player, D2RL::UnitHandle item, const D2RL::Items::ItemPlace* place, SkCharms::MoveResult* result) noexcept -> bool {
	namespace It = D2RL::Items;
	using R = It::Result;
	if (result == nullptr || result->structSize < sizeof(SkCharms::MoveResult)) return false;
	const auto say = [&](R r) { result->result = static_cast<std::uint32_t>(r); return r == R::Success; };
	result->started = 0;
	if (player == D2RL::InvalidUnitHandle || item == D2RL::InvalidUnitHandle || place == nullptr || place->structSize != It::ItemPlaceSize || place->owner != player) return say(R::InvalidArgument);
	if (!ServiceReady()) return say(R::Unavailable);
	D2RL::PlayerHandle        who = D2RL::InvalidPlayerHandle;
	It::ExistingItemOperation op {};
	op.structSize = It::ExistingItemOperationSize;
	op.kind       = It::ExistingItemOperationKind::Place;
	op.place      = *place;
	op.place.customPageHandle = 0;
	if (UnitsSvc->toPlayerHandle(Ctx, player, &who) != D2RL::Units::Result::Success || UnitsSvc->toItemHandle(Ctx, item, &op.item) != D2RL::Units::Result::Success) return say(R::StaleHandle);
	if (place->container == It::ItemContainer::CustomPage) {
		bool charm = false;
		if (TakeOnly || ItemSvc->isItemOfType(Ctx, item, D2RL::Inventory::MakeItemTypeFourCC("char"), &charm) != R::Success || !charm) return say(R::PolicyRejected);
		op.place.customPageHandle = Page;
	}
	const It::ExistingItemTransaction tx {It::ExistingItemTransactionSize, 0, who, 1, 0, &op};
	It::ExistingItemTransactionResult back {};
	back.structSize = It::ExistingItemTransactionResultSize;
	result->started = 1;
	return say(ItemSvc->executeExistingItemTransaction(Ctx, &tx, &back));
}
const SkCharms::Table CharmService {sizeof(SkCharms::Table), SkCharms::Version, ServiceIsOpen, ServiceToggle, ServiceMoveHovered, ServiceReadPage, ServiceMoveItem};

auto PublishService(const D2RL::PluginContext* c) -> std::string {
	if (Comm == nullptr) return "no communication service";
	D2RL::PluginCommunication::PublishServiceRequest rq {};
	rq.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
	rq.name           = SkCharms::ServiceName;
	rq.serviceVersion = SkCharms::Version;
	rq.tableSize      = sizeof(CharmService);
	rq.table          = &CharmService;
	const auto r = Comm->publishService(c, &rq);
	return r == D2RL::PluginCommunication::Result::Success ? "published" : "refused " + std::to_string(static_cast<unsigned>(r));
}
// ---- page policy -----------------------------------------------------------------------------------------------------
// The request names only the item's types, so the charm itself is read from the cursor (every placement by hand comes from there;
// Ctrl + Left Click is checked in OnItemClick, our own moves in RunMove).
auto __cdecl CharmPolicy(const D2RL::PluginContext* c, const D2RL::Inventory::ItemPolicyRequest* rq, void*) noexcept -> D2RL::Inventory::ItemPolicyDecision {
	const bool charm = D2RL::Inventory::ItemPolicyRequestMatchesType(rq, D2RL::Inventory::MakeItemTypeFourCC("char"));
	switch (SkCharmPage::PageAdmits(TakeOnly, rq->reason == D2RL::Inventory::ItemPlacementReason::SavedItemRestore, charm)) {
	case SkCharmPage::Admit::Yes: {
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		D2RL::ItemHandle held = D2RL::InvalidItemHandle;
		D2RL::Items::ItemInfo info {};
		if (rq->reason == D2RL::Inventory::ItemPlacementReason::LocalMove && Inv->getLocalPlayer(c, &player) == D2RL::Inventory::Result::Success
			&& Inv->getCursorItem(c, player, &held) == D2RL::Inventory::Result::Success && ReadItem(c, held, &info) && UniqueTwin(c, player, info)) {
			return D2RL::Inventory::ItemPolicyDecision::Reject;
		}
		return D2RL::Inventory::ItemPolicyDecision::Allow;
	}
	case SkCharmPage::Admit::StayOnly: return D2RL::Inventory::ItemPolicyDecision::RemoveOnly;
	default:                           return D2RL::Inventory::ItemPolicyDecision::Reject;
	}
}

// ---- the page, for charm_page_rule.h -------------------------------------------------------------------------------------------------------------------
struct ThePage {
	auto Do(SkCharmPage::Step step) const noexcept -> std::uint32_t {
		namespace I = D2RL::Inventory;
		if (Inv == nullptr) return static_cast<std::uint32_t>(I::Result::Unavailable);
		switch (step) {
		case SkCharmPage::Step::Register: {
			const I::PlayerPageRegistration page {I::PlayerPageRegistrationSize, 0, SkCharmPage::PageId};
			return static_cast<std::uint32_t>(Inv->registerPlayerPage(Ctx, &page, &Page));
		}
		case SkCharmPage::Step::Size: {
			const I::PlayerPageConfiguration cells {I::PlayerPageConfigurationSize, 0, Size.w, Size.h};
			return static_cast<std::uint32_t>(Inv->configurePlayerPage(Ctx, Page, &cells));
		}
		case SkCharmPage::Step::Items: {
			I::PlayerPageItemPolicy policy {};
			policy.structSize = I::PlayerPageItemPolicySize;
			policy.page       = Page;
			policy.callback   = CharmPolicy;
			return static_cast<std::uint32_t>(Inv->configurePlayerPageItemPolicy(Ctx, &policy));
		}
		case SkCharmPage::Step::Charms: {
			I::PlayerPageCharmPolicyConfiguration charms {};
			charms.structSize = I::PlayerPageCharmPolicyConfigurationSize;
			charms.flags      = static_cast<std::uint32_t>(TintNow);
			charms.page       = Page;
			// module off = the vanilla rule (inventory charms count, page charms inactive); the page stays, so nothing is lost
			charms.policy = Rule == SkCharmPage::Work::Page ? I::PlayerPageCharmPolicy::PlayerPageOnly : Rule == SkCharmPage::Work::Both ? I::PlayerPageCharmPolicy::StockInventoryAndPlayerPage
				: I::PlayerPageCharmPolicy::StockInventoryOnly;
			return static_cast<std::uint32_t>(Inv->configurePlayerPageCharmPolicy(Ctx, &charms));
		}
		default: return static_cast<std::uint32_t>(I::Result::InvalidArgument);
		}
	}
	auto Back() const noexcept -> bool {
		if (Inv->unregisterPlayerPage(Ctx, Page) != D2RL::Inventory::Result::Success) return false;
		Page = D2RL::Inventory::InvalidHandle;
		return true;
	}
	auto Alive() const noexcept -> bool {
		D2RL::Inventory::PageRegistrationInfo info {};
		info.structSize = D2RL::Inventory::PageRegistrationInfoSize;
		return Inv != nullptr && Inv->getRegistrationInfo(Ctx, Page, &info) == D2RL::Inventory::Result::Success
			&& (info.state == D2RL::Inventory::PageRegistrationState::Staged || info.state == D2RL::Inventory::PageRegistrationState::Active);
	}
};
struct TheUi {   // the UI Bundle, if it is one that holds the page
	bool active;
	auto There() const -> bool { return active && !SkCharmPage::Exports(SkCharmPage::UiId, SkCharmPage::UiLetGoExport).empty(); }
	auto LetsGo() const -> SkCharmPage::LetGo { return static_cast<SkCharmPage::LetGo>(SkCharmPage::Ask(SkCharmPage::UiId, SkCharmPage::UiLetGoExport)); }
	auto Takes() const -> bool { return SkCharmPage::Ask(SkCharmPage::UiId, SkCharmPage::UiTakeExport) == 1; }
	auto Holds() const -> bool { return SkCharmPage::Ask(SkCharmPage::UiId, SkCharmPage::UiHeldExport) == 1; }
};

const ThePage ThePageNow;

struct Counted { int charms = 0, others = 0; };
auto CountPage(Counted& count) noexcept -> bool {   // UI thread
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (Inv == nullptr || Inv->getLocalPlayer(Ctx, &player) != D2RL::Inventory::Result::Success) return false;
	const D2RL::Inventory::ItemFilter filter {D2RL::Inventory::ItemFilterSize, 0, D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::CustomPage), 0};
	const auto visit = [](const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
		auto& n = *static_cast<Counted*>(user);
		if (item->socketParent == 0) ++(IsCharmCode(item->code) ? n.charms : n.others);
		return D2RL::Inventory::IterationAction::Continue;
	};
	return Inv->forEachInventoryItem(Ctx, player, &filter, visit, &count) == D2RL::Inventory::Result::Success;
}

auto PadWay() -> std::string;   // charm_one_tab.inc
// ---- console: skcharm / skcharm log / skcharm state ----------------------------------------------------------------------
auto StateLine(const D2RL::PluginContext* c) -> std::string {
	std::string pageInfo = "no page of ours";
	if (Inv != nullptr && Grip.registered) {
		D2RL::Inventory::PlayerPageConfigurationInfo pi {};
		pi.structSize = D2RL::Inventory::PlayerPageConfigurationInfoSize;
		const auto r = Inv->getPlayerPageConfigurationInfo(c, Page, &pi);
		pageInfo = r == D2RL::Inventory::Result::Success ? "page held by the QoL Bundle, " + std::to_string(pi.width) + "x" + std::to_string(pi.height) + " state " + std::to_string(static_cast<unsigned>(pi.state))
				+ ", in the save " + ((pi.flags & D2RL::Inventory::PlayerPageConfigurationInfoFlagSaveLoadProtected) != 0 ? "protected" : "NOT PROTECTED")
			: "page info result " + std::to_string(static_cast<unsigned>(r));
	} else if (SkCharmPage::Ask(SkCharmPage::UiId, SkCharmPage::UiHeldExport) == 1) pageInfo = "page held by the UI Bundle (skui)";
	Counted n;
	pageInfo += CountPage(n) ? ", on the page: " + std::to_string(n.charms) + " charms" + (n.others != 0 ? ", " + std::to_string(n.others) + " OTHER ITEMS" : "") : ", no character";
	return "Charm Inventory " SKORBIS_QOL_VERSION ": " + State + " | " + pageInfo + " | size " + Size.key + " (" + Size.shown + "), panel skorbis-qol-bundle/" + PanelId
		+ (!Active ? " none" : PanelOpen(c) ? " OPEN" : " closed") + " | charms that work: " + (!Grip.charms || Rule == SkCharmPage::Work::Inventory ? "the game's own rule (inventory only)" : Rule == SkCharmPage::Work::Both ? "page + inventory" : "page only")
		+ ", tint " + Tint + " | with a controller: " + PadWay() + " | Ctrl+Alt+click " + (Live("ctrl_alt_click") ? "on" : "off") + ", hints " + (Live("tooltip_hints") ? "on" : "off")
		+ ", shared stash " + (SharedWrite ? "yes" : "no") + ", log " + (LogMode ? "on" : "off") + " | UI Bundle " + (OldUi ? "an older one" : UiPage.load() != nullptr ? "connected" : "not connected") + " | start items " + StartState
		+ (FooterSdk.load() ? " | footer: seen " + std::to_string(FooterSeen) + ", Drop->Move " + std::to_string(FooterMoves) + ", line removed " + std::to_string(FooterRemoved) + ", texts " + (FooterMove.empty() ? "missing" : "ok") : "");
}

void __cdecl ReportState(const D2RL::PluginContext* c, void*) noexcept {
	const std::string line = StateLine(c);
	c->WriteConsoleMessage(line.c_str());
	c->LogInfo(line.c_str());
}

void __cdecl ToggleOnUi(const D2RL::PluginContext* c, void*) noexcept {
	const auto r = ToggleWindow(c);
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
		cmd->plugin->WriteConsoleMessage(LogMode ? "skcharm: log ON (item clicks + tooltip items -> skorbis-qol-bundle.log)." : "skcharm: log OFF.");
		return D2RL::ConsoleCommandResult::Handled;
	}
	if (Threads == nullptr) return D2RL::ConsoleCommandResult::Failed;
	if (args.find("state") != std::string::npos || !Active || !FeaturesOn) {
		return Threads->runOnUiThread(cmd->plugin, ReportState, nullptr) == D2RL::Threads::Result::Success ? D2RL::ConsoleCommandResult::Handled
			: D2RL::ConsoleCommandResult::Failed;
	}
	return Threads->runOnUiThread(cmd->plugin, ToggleOnUi, nullptr) == D2RL::Threads::Result::Success ? D2RL::ConsoleCommandResult::Handled
		: D2RL::ConsoleCommandResult::Failed;
}

void RegisterAction(const D2RL::PluginContext* c, const char* id, const char* name, D2RL::Input::Binding key, D2RL::Input::ActionCallback cb, D2RL::Input::ActionHandle* h) {
	const D2RL::Input::ActionRegistration a {
		.structSize       = D2RL::Input::ActionRegistrationSize,
		.flags            = 0,
		.logicalId        = id,
		.displayName      = name,
		.category         = "Skorbis",
		.defaultPrimary   = key,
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
		const auto r = Events->registerItemTooltipListener(c, &t, &h);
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
	if (c == nullptr || e == nullptr || !Active || !FeaturesOn || ItemSvc == nullptr || !CfgBool(Sect, "start_items", false)) return;
	if (TakeOnly) {
		StartState = "none for the last new character: the size of the page is not known";
		c->LogInfo(("Charm Inventory start items: " + StartState + ".").c_str());
		return;
	}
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
	StartList = CfgText(Sect, "start_item_list", "");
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
	StartState = r == D2RL::Lifecycle::Result::Success ? (CfgBool(Sect, "start_items", false) ? "on (" + (StartList.empty() ? std::string("empty list") : StartList) + ")" : std::string("off"))
		: "listener refused " + std::to_string(static_cast<unsigned>(r));
}

// No "same size for all players" setting: the loader reads [d2rl] match only from a plugin's EMBEDDED default config (SDK
// examples/config-file), a line in our toml changes nothing (tested: fingerprint unchanged).

// ---- Options > Extensions ----------------------------------------------------------------------------------------------
std::string StartRow;   // the X row's text must outlive Items()
auto SizeOptions() -> std::vector<SkModel::Opt> {   // the menu = the size table
	std::vector<SkModel::Opt> v;
	for (const auto& s : SkCharmPage::Sizes) v.push_back({s.key, s.shown});
	return v;
}
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	const std::string list = CfgText(Sect, "start_item_list", "");
	StartRow = "Start item list (edit start_item_list in the toml): " + (list.empty() ? std::string("empty") : list);
	std::vector<SkModel::Item> v {
		R(E("Size", Sect, "size", "default", SizeOptions())),
		X("Make the size smaller only with an empty Charm Inventory."),
		R(B("Inventory charms count too", Sect, "allow_inventory_charms", "false")),
		X("Careful: with this on, or with Charm Inventory off, the game"),
		X("deletes spare unique charms on load. Stash them first."),
		B("Only one of each unique charm", Sect, "one_of_each_unique", "true"),
		R(E("Inactive charm colour", Sect, "inactive_charm_tint", "yellow",
			{{"yellow", "Yellow"}, {"red", "Red"}, {"green", "Green"}, {"blue", "Blue"}, {"pale_red", "Pale red"}, {"default", "Game default"}})),
		B("Ctrl + Alt + Left Click moves charms", Sect, "ctrl_alt_click", "true"),
		B("Tooltip hints", Sect, "tooltip_hints", "true"),
		R(B("Controller: one Inventory tab", Sect, "controller_one_tab", "true")),
		X("Your charms beside the inventory. Off = a tab of their own."),
	};
	v.push_back(B("Start items for new characters", Sect, "start_items", "false"));
	v.push_back(X(StartRow.c_str()));
	v.push_back(X("Idea + window art: Dimentio's Charm Inventory, his permission."));
	return v;
}

auto Note() -> const char* {
	if (HisPlugin) return "Off - untick Dimentio's plugin in D2RMM";
	if (Got == SkCharmPage::Qol::NotGiven) return "Off: UI Bundle holds them, see the log";
	if (Got == SkCharmPage::Qol::Theirs && OldUi) return "Off: update the Skorbis UI Bundle";
	if (TakeOnly && Active) return FeaturesOn ? "Choose the size. Only taking out works" : "Off. Choose the size, it is not known now";
	return Inv == nullptr || Active ? nullptr : Safe.load() ? "Off - see the log. Your charms are safe" : "Off - see the log";
}

#include "charm_one_tab.inc"

// ---- what the UI Bundle asks us (service "charm-page", charm_page_api.h) ----------------------------------------------------------------------------------
auto __cdecl AskActive() noexcept -> bool { return Active && FeaturesOn; }
auto __cdecl AskPageCounts() noexcept -> bool { return Grip.Holds() && Grip.charms && Rule != SkCharmPage::Work::Inventory; }
auto __cdecl AskInventoryCounts() noexcept -> bool { return !AskPageCounts() || Rule == SkCharmPage::Work::Both; }
auto __cdecl AskOpen() noexcept -> bool { return Ctx != nullptr && PanelOpen(Ctx); }
void __cdecl AskCells(std::int32_t* w, std::int32_t* h) noexcept { *w = static_cast<std::int32_t>(Size.w); *h = static_cast<std::int32_t>(Size.h); }
const SkCharmPage::Functions ForUi {sizeof(SkCharmPage::Functions), AskActive, AskPageCounts, AskInventoryCounts, AskOpen, AskCells};

void JoinUi() noexcept {   // when every plugin is loaded. Its handle is held until we unload: the loader unloads us before the UI Bundle then
	if (UiPage.load() != nullptr || Comm == nullptr || !Grip.Holds()) return;   // while it holds the page itself it needs no answers of ours
	D2RL::PluginCommunication::AcquireServiceRequest rq {};
	rq.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	rq.providerPluginId = SkCharmPage::UiId;
	rq.name             = SkCharmPage::ServiceName;
	rq.minimumVersion   = SkCharmPage::Version;
	rq.minimumTableSize = sizeof(SkCharmPage::Table);
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (Comm->acquireService(Ctx, &rq, &got) != D2RL::PluginCommunication::Result::Success || got.table == nullptr) return;   // no UI Bundle or an older one
	const auto* table = static_cast<const SkCharmPage::Table*>(got.table);
	table->setFunctions(&ForUi);
	UiPage.store(table);
}

void LookIfSafe() noexcept {   // the UI Bundle may take the page back as late as at the end of loading
	try { Safe.store(Grip.Holds() || SkCharmPage::Ask(SkCharmPage::UiId, SkCharmPage::UiHeldExport) == 1); } catch (...) {}
}
void __cdecl JoinOnUi(const D2RL::PluginContext*, void*) noexcept {   // all are loaded. Also should the loader not have told us so
	JoinUi();
	LookIfSafe();
}

void LogPage(const char* when) {
	std::string line = std::string("Charm Inventory (") + when + "): ";
	line += Grip.Holds() ? "we have the page, " + std::to_string(Size.w) + " x " + std::to_string(Size.h) + (Grip.items ? "" : ", WITHOUT an item policy") + (Grip.charms ? "" : ", with the game's own rule for charms")
		: Got == SkCharmPage::Qol::Off ? "Dimentio's plugin has the page" : Got == SkCharmPage::Qol::NotGiven ? "the UI Bundle could not give the page back" : OldUi ? "an older UI Bundle has the page" : "we do not have the page";
	if (Grip.failed != SkCharmPage::Step::None) line += ". Step " + std::to_string(static_cast<int>(Grip.failed)) + " was refused (result " + std::to_string(Grip.result) + ")";
	Ctx->LogInfo((line + ".").c_str());
}

void __cdecl OnAllLoaded(const D2RL::PluginContext* c, const D2RL::Lifecycle::PluginLoadCompleteEvent*, void*) noexcept {
	try {
		const auto around = SkCharmPage::LookAround(c, Comm);
		const bool had    = Grip.Holds();
		const bool has    = SkCharmPage::QolAtEnd(around.his, ThePageNow, Grip, TheUi {around.ui});
		OldUi = around.ui && !TheUi {around.ui}.There();
		if (has != had) {
			if (!has) Active = false;
			State = has ? "off - the page came too late for a window, the charms are safe" : "off - the page is gone";
			LogPage("all plugins are loaded");
		} else if (has && OldUi) c->LogInfo("Charm Inventory: the Skorbis UI Bundle is an older one: its Mini Views and stat tooltips do not know our page. Update it.");
		JoinUi();
	} catch (...) { c->LogInfo("Charm Inventory: the look at the end of loading failed."); }
}

// the window of the chosen size + its grid; only while the page is staged = in our load
auto RegisterWindow(const D2RL::PluginContext* context) -> std::string {
	if (!D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceBindPlayerPageGridFieldEnd)) return "this D2RLoader lacks the panel services";
	D2RL::Panels::PanelRegistration pr {};
	pr.structSize = D2RL::Panels::PanelRegistrationSize;
	pr.flags      = D2RL::Panels::PanelFlags::CloseOnEscape | D2RL::Panels::PanelFlags::GameplayLeftSlot;
	pr.localId    = PanelId.c_str();
	if (const auto r = Panels->registerPanel(context, &pr, &Panel); r != D2RL::Panels::Result::Success) {
		Panel = D2RL::Panels::InvalidHandle;
		return "registerPanel " + PanelId + " failed (result " + std::to_string(static_cast<unsigned>(r)) + ")";
	}
	const D2RL::Panels::PlayerPageGridBinding bind {D2RL::Panels::PlayerPageGridBindingSize, 0, Panel, Page, "skorbis-qol-bundle/CharmGrid"};
	if (const auto r = Panels->bindPlayerPageGrid(context, &bind); r != D2RL::Panels::Result::Success) {
		(void)Panels->unregisterPanel(context, Panel);
		Panel = D2RL::Panels::InvalidHandle;
		return "bindPlayerPageGrid failed (result " + std::to_string(static_cast<unsigned>(r)) + ")";
	}
	return {};
}

void ReadSettings() {   // load only
	FeaturesOn = CfgBool(Sect, "enabled", true) && BundleOn();
	const std::string sizeKey = CfgText(Sect, "size", "default");
	for (const auto& one : SkCharmPage::Sizes) if (sizeKey == one.key) Size = one;
	TakeOnly = CfgCharmSizeUnsure();
	if (TakeOnly) Size = *std::rbegin(SkCharmPage::Sizes);
	PanelId  = std::string("CharmPanel_") + Size.key;
	Rule     = SkCharmPage::WorkOf(FeaturesOn, CfgBool(Sect, "allow_inventory_charms", false), !TakeOnly);
	Tint     = CfgText(Sect, "inactive_charm_tint", "yellow");
	using TintE = D2RL::Inventory::PlayerPageInactiveCharmTint;
	TintNow = Tint == "red" ? TintE::Red : Tint == "green" ? TintE::Green : Tint == "blue" ? TintE::Blue : Tint == "pale_red" ? TintE::PaleRed : Tint == "default" ? TintE::Default : TintE::Yellow;
	if (TintNow == TintE::Yellow) Tint = "yellow";
}

void Start(const D2RL::PluginContext* context) {
	if (!context->RegisterConsoleCommand("skcharm", SkcharmCommand, "Skorbis: open/close the Charm Inventory; 'skcharm state'; 'skcharm log' = log item clicks + tooltips."))
		context->LogInfo("Charm Inventory: console command skcharm could not be registered (an older UI Bundle has it too).");
	if (context->QueryService(&Comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) Comm = nullptr;
	const D2RL::LifecycleService* life = nullptr;
	if (context->QueryService(&life) == D2RL::ServiceQueryResult::Success && D2RL::HasLifecycleServiceField(life, D2RL::LifecycleServiceRegisterPluginLoadCompleteListenerFieldEnd)) {
		D2RL::Lifecycle::PluginLoadCompleteListener end {};
		end.structSize = D2RL::Lifecycle::PluginLoadCompleteListenerSize;
		end.callback   = OnAllLoaded;
		D2RL::Lifecycle::ListenerHandle handle {};
		(void)life->registerPluginLoadCompleteListener(context, &end, &handle);
	}
	if (context->QueryService(&Inv) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(Inv, D2RL::InventoryServiceConfigurePlayerPageCharmPolicyFieldEnd)) {
		Inv   = nullptr;
		State = "off - this D2RLoader has no pages for plugins";
		context->LogInfo(("Charm Inventory: " + State + ".").c_str());
		return;
	}
	if (context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)) ItemSvc = nullptr;
	ReadSettings();

	// 1) the page
	const auto around = SkCharmPage::LookAround(context, Comm);
	OldUi     = around.ui && !TheUi {around.ui}.There();
	HisPlugin = around.his;
	Got       = SkCharmPage::QolAtLoad(around.his, ThePageNow, Grip, TheUi {around.ui});
	LogPage("start");
	if (Threads != nullptr) (void)Threads->runOnUiThread(context, JoinOnUi, nullptr);
	if (!Grip.Holds()) {
		const char* const why = Note();
		State = why != nullptr ? why : "off";
		return;
	}

	// 2) the window. Without it the page stays: the charms are safe
	if (const std::string why = RegisterWindow(context); !why.empty()) {
		State = "off - " + why + "; the page is kept, the charms are safe";
		context->LogInfo(("Charm Inventory: " + State + ".").c_str());
		return;
	}
	Active = true;
	if (!FeaturesOn) {
		State = std::string("module off ([charm_inventory] enabled = false or bundle off): ") + (TakeOnly ? "the size is not known, so charms on the page keep working" : "vanilla rule") + ", page kept, no button / hotkeys / hints";
		context->LogInfo(("Charm Inventory: " + State + ".").c_str());
		return;
	}

	// 3) hotkeys, Ctrl+Alt+click, hints, service
	std::string extras;
	if (context->QueryService(&Input) == D2RL::ServiceQueryResult::Success && D2RL::HasInputServiceField(Input, D2RL::InputServiceRequiredSize)) {
		RegisterAction(context, "toggle_charm_inventory", "Open Charm Inventory", {D2RL::Input::Key::C, D2RL::Input::Modifier::Shift}, OpenKeyPressed, &OpenKey);
		RegisterAction(context, "move_hovered_charm", "Move hovered charm", {D2RL::Input::Key::None, D2RL::Input::Modifier::None}, MoveKeyPressed, &MoveKey);
		extras = "hotkeys ok";
	} else {
		Input  = nullptr;
		extras = "no input service";
	}
	const bool shared = context->QueryService(&Events) == D2RL::ServiceQueryResult::Success && D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize);
	if (ItemSvc != nullptr && shared && Threads != nullptr) {
		if (context->QueryService(&Chat) != D2RL::ServiceQueryResult::Success || !D2RL::HasChatCommandServiceField(Chat, D2RL::ChatCommandServicePostLocalLineFieldEnd)) Chat = nullptr;
		SharedWrite = D2RL::HasItemServiceCapability(ItemSvc, D2RL::Items::ItemServiceCapability::SharedStashWrite);
		extras += ", " + RegisterClicksAndTooltip(context);
		if (context->QueryService(&Loc) != D2RL::ServiceQueryResult::Success || !D2RL::HasLocalizationServiceField(Loc, D2RL::LocalizationServiceRequiredSize)) Loc = nullptr;
		if (Loc != nullptr) FooterSdk.store(RegisterFooter(context));
	} else extras += ", no item, tooltip or thread service (no moves / hints)";
	if (context->QueryService(&UnitsSvc) != D2RL::ServiceQueryResult::Success) UnitsSvc = nullptr;
	extras += ", service charms " + PublishService(context);
	if (D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceUnregisterControllerRouteFieldEnd)) extras += ", " + RegisterPad(context);
	RegisterStartItems(context);
	extras += ", start items " + StartState;
	State = std::string("active") + (TakeOnly ? ", charms can only be taken out: the size is not known, see 'Settings' in the log" : "") + " (" + extras + ")";
	context->LogInfo(("Charm Inventory: " + State + "; size " + Size.key + ", panel " + PanelId + ".").c_str());
}

}  // namespace

// The UI Bundle asks this while the plugins load and when it looks who has the page (charm_page_api.h).
D2RL_PLUGIN_EXPORT auto SkorbisQolCharmPageHeld() noexcept -> int { return Ctx != nullptr && Grip.Holds() && ThePageNow.Alive() ? 1 : 0; }

void CharmInventorySettings() noexcept {
	SkModel::RegisterSection({.name = "Charm Inventory", .desc = "Charms in their own window", .enSection = Sect, .enKey = "enabled", .restart = true, .items = Items, .note = Note});
}
void CharmInventoryInit(const D2RL::PluginContext* context) noexcept {   // the last step of the bundle's load
	Ctx = context;
	try { Start(context); } catch (...) { context->LogInfo("Charm Inventory: the start failed."); }
	CharmButtonInit(context);   // also with the module off: the slots of the UI Bundle keep its name, so the player's place for it stays
	Started = true;
	try { PadAfterListener(CharmButtonListens()); } catch (...) { context->LogInfo("Charm Inventory: the look at the controller's tab failed."); }
}
void CharmInventoryUnload() noexcept {   // the first step of the unload: after it nobody asks us any more
	if (const auto* table = UiPage.exchange(nullptr); table != nullptr) table->setFunctions(nullptr);
}
auto CharmInventoryTakeOnly() noexcept -> bool { return TakeOnly; }
auto CharmInventoryTable() noexcept -> const SkCharms::Table* { return Grip.Holds() ? &CharmService : nullptr; }
auto CharmInventoryActive() noexcept -> bool { return Active && FeaturesOn; }
void CharmInventoryToggle() noexcept { if (Ctx != nullptr) ToggleNow(Ctx); }
void CharmInventoryWindows() noexcept { if (OneTab.on) PadKick(); }
auto CharmInventoryStarted() noexcept -> bool { return Started; }
auto CharmInventoryStatus() -> std::string { return !Started ? "Charm Inventory: starting" : "Charm Inventory: " + State + ", button " + CharmButtonStatus() + " (console: skcharm state)"; }
