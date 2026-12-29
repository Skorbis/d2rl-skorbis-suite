// The charm page with the real DLLs of both bundles in one pretend loader: no game.
//   charm_page_both_tests <d2rl-skorbis-ui-bundle.dll> <d2rl-skorbis-qol-bundle.dll> [<d2rl-skorbis-ui-bundle.dll of Skorbis Suite 0.1.0>] [fail=<folder of the two test DLLs>]
// Every start is a fresh pair of DLLs. The pretend loader has one page for the save (as normal saves have), knows whose it is, takes the rule for charms only while the
// owner loads, and refuses any step on request. A service function that no test needs answers "refused", so every other module of the QoL Bundle starts in a
// loader that gives it nothing.
// Files: only below the temp folder. The bundles keep copies of their settings under Saved Games: every DLL gets another answer to "where is that" before its
// load (SavedHere), or the test stops. The pretend mod has a name that no folder has, and the end of the test looks that none was made in the real place.
#include "../src/charm_page_api.h"
#include "../src/charm_page_rule.h"
#include "../src/charms_api.h"
#include "../src/extensions_api.h"
#include "../src/inventory_slots_api.h"
#include "../src/item_lock_api.h"

#include <D2RLPlugin/resource.h>
#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <shlobj.h>

namespace fs   = std::filesystem;
namespace Inv  = D2RL::Inventory;
namespace Itm  = D2RL::Items;
namespace Pan  = D2RL::Panels;
namespace Pc   = D2RL::PluginCommunication;
namespace Life = D2RL::Lifecycle;
namespace Act  = D2RL::ItemInteractions;
using Rule     = Inv::PlayerPageCharmPolicy;

namespace {

int         Checks = 0, Faults = 0;
std::string Case;
void Check(bool ok, const std::string& what) {
	++Checks;
	if (!ok) { ++Faults; std::printf("  FAULT: %s: %s\n", Case.c_str(), what.c_str()); std::fflush(stdout); }
}

// ---- the pretend loader ----------------------------------------------------------------------------------------------------------------------------------------
fs::path    Temp;
std::string ModName;   // no folder has this name

struct Service { std::string name; const void* table; std::uint32_t version, size; };
struct Plug {
	std::string  id;
	fs::path     dll;
	std::string  toml;                        // its settings file; "" = none
	bool         full = false;                // all services (else no shared events: the UI Bundle stops after the page)
	std::map<std::string, int> refuse;        // step -> how often it is refused, -1 = always
	// filled by the loader
	HMODULE             module = nullptr;
	D2RL::PluginContext context {};
	std::wstring        config;
	std::string         log;
	Pc::PluginState     state = Pc::PluginState::Loading;
	std::vector<Service> services;
	std::vector<Life::PluginLoadCompleteCallback>   atEnd;
	std::vector<Life::CharacterCreatedCallback>     created;
	std::vector<Life::GameplayEventCallback>        level;
	std::vector<Act::ItemInteractionCallback>       clicks;
	std::map<std::string, D2RL::ConsoleCommandCallback> commands;
	std::map<std::string, D2RL::Input::ActionCallback>  keys;
	std::map<std::uint64_t, std::string> panels, bound;   // handle -> name; handle -> grid
	std::set<std::string> layouts;
	std::string         console;
	int                 configWrites = 0;
	bool                fails = false;        // its load must answer "no"
};
struct Item { D2RL::ItemHandle handle; std::uint32_t id; const char* code; Itm::Quality quality; std::int32_t record; Itm::ItemContainer where; };

struct World {
	bool pad = false;                        // a controller is used
	std::vector<std::unique_ptr<Plug>> plugs;
	Plug* loading = nullptr;   // whose load runs
	bool  ended   = false;
	// the one page of a normal save
	Plug* owner = nullptr;
	Inv::PageRegistrationHandle handle = 0, last = 100;
	std::uint32_t w = 0, h = 0;
	bool  sized = false;
	Rule  work = Rule::StockInventoryOnly;
	Inv::ItemPolicyCallback admits = nullptr;
	int   conflicts = 0;
	// the character
	std::vector<Item>  items;
	D2RL::ItemHandle   cursor = D2RL::InvalidItemHandle;
	int                moves = 0, refusedMoves = 0, made = 0;
	std::vector<std::string> chat;
	std::vector<std::pair<Plug*, std::function<void()>>> ui, game;
	std::vector<std::string> buttons;                  // registered in the slots
	std::vector<std::pair<std::string, bool>> shown;
	bool  slots = false;                               // the pretend service "inventory-slots"
	int   functionsSet = 0, functionsTaken = 0;        // the QoL Bundle at the service "charm-page"
	const SkCharmPage::Table* realPage = nullptr;
	std::uint64_t next = 1000;
	bool  guest = false, noQueue = false, closed = false;   // a guest in a TCP/IP game; the game thread takes no work; the windows are closed
	bool  modFolder = false, keepFiles = false;             // Saved Games has the folder of the mod; the files of the start before are still there
};
World W;
// ---- the controller's menu: a row of tabs, one frame, the inventory in the middle or, beside another window, at the right ----
enum class Tab { None, Character, Inventory, Armory, Mercenary, SkillTree, Stash };   // Stash = the chest: a frame with two titles, no row of tabs
struct Menu {
	bool on = false, controller = true, inGame = true;
	Tab  tab = Tab::None;
	bool ours = false, mouse = false;            // our two windows
	int  routes = 0, opens = 0, closes = 0, toggles = 0, stockClosed = 0;
	std::uint64_t clock = 0;
	// what the game does with our window
	Pan::Result answer = Pan::Result::Success;
	bool stays = false;                          // it lies on when the tab is left: nobody but us closes it
	bool noFrame = false, noRow = false, middle = false;   // the frame or the tabs go when it opens; the inventory does not move
	int  drops = 0;                              // the game closes it after so many ms
	int  flicker = 0;                            // the whole menu closes for so many ms when it opens
	std::uint64_t dropAt = 0, backAt = 0;
	bool noListener = false;
	// The place of the inventory, as seen in the game: -704 = the middle, set when the tab Inventory opens; -8 = the right half, set when that tab closes. The stash, the
	// Armory and the others set NOTHING. adds = another way it could be done: always -8, and the way to the middle is added while drawing.
	float x = -8, plateAt = -6000;
	bool  adds = false, noPlate = false;
	int   moves = 0;
	std::vector<std::pair<Plug*, Pan::UiStateCallback>> listeners;
	struct Later { std::uint64_t at; Plug* plug; std::function<void()> call; };
	std::vector<Later> later;
	auto Gone() const -> bool { return backAt != 0; }
};
Menu M;
std::vector<D2RL::SharedEvents::ItemTooltipCallback> Tips;   // of the QoL Bundle

auto PlugOf(const D2RL::PluginContext* context) -> Plug* {
	for (const auto& p : W.plugs) if (&p->context == context) return p.get();
	return nullptr;
}
auto Find(const char* id) -> Plug* { for (const auto& p : W.plugs) if (p->id == id) return p.get(); return nullptr; }
auto Refused(Plug* p, const char* step) -> bool {
	const auto it = p->refuse.find(step);
	if (it == p->refuse.end() || it->second == 0) return false;
	if (it->second > 0) --it->second;
	return true;
}

using R = Inv::Result;
void DropPage() { W.owner = nullptr; W.handle = 0; W.sized = false; W.admits = nullptr; W.work = Rule::StockInventoryOnly; W.w = W.h = 0; }
auto __cdecl Register(const D2RL::PluginContext* c, const Inv::PlayerPageRegistration* page, Inv::PageRegistrationHandle* handle) noexcept -> R {
	Plug* p = PlugOf(c);
	*handle = Inv::InvalidHandle;
	Check(std::strcmp(page->logicalId, "charms") == 0, "the page has its old name");
	if (Refused(p, "register")) return R::Unavailable;
	if (W.owner != nullptr) { ++W.conflicts; return R::Conflict; }
	DropPage();
	W.owner = p;
	*handle = W.handle = ++W.last;
	return R::Success;
}
auto __cdecl Unregister(const D2RL::PluginContext* c, Inv::PageRegistrationHandle handle) noexcept -> R {
	if (W.owner == nullptr || handle != W.handle) return R::NotFound;
	if (W.owner != PlugOf(c)) return R::OwnerMismatch;
	if (Refused(W.owner, "unregister")) return R::Busy;
	DropPage();
	return R::Success;
}
auto Mine(const D2RL::PluginContext* c, Inv::PageRegistrationHandle handle) -> bool { return W.owner != nullptr && W.owner == PlugOf(c) && handle == W.handle; }
auto __cdecl Registration(const D2RL::PluginContext* c, Inv::PageRegistrationHandle handle, Inv::PageRegistrationInfo* info) noexcept -> R {
	if (!Mine(c, handle)) return R::NotFound;
	info->state = W.loading == W.owner ? Inv::PageRegistrationState::Staged : Inv::PageRegistrationState::Active;
	return R::Success;
}
auto __cdecl Configure(const D2RL::PluginContext* c, Inv::PageRegistrationHandle handle, const Inv::PlayerPageConfiguration* cells) noexcept -> R {
	if (!Mine(c, handle)) return R::NotFound;
	if (Refused(W.owner, "size")) return R::Unavailable;
	W.sized = true; W.w = cells->width; W.h = cells->height;
	return R::Success;
}
auto __cdecl ConfigurationInfo(const D2RL::PluginContext* c, Inv::PageRegistrationHandle handle, Inv::PlayerPageConfigurationInfo* info) noexcept -> R {
	if (!Mine(c, handle)) return R::NotFound;
	info->width = W.w; info->height = W.h; info->flags = Inv::PlayerPageConfigurationInfoFlagSaveLoadProtected;
	return R::Success;
}
auto __cdecl ItemPolicy(const D2RL::PluginContext* c, const Inv::PlayerPageItemPolicy* policy) noexcept -> R {
	if (!Mine(c, policy->page)) return R::NotFound;
	if (Refused(W.owner, "items")) return R::Unavailable;
	W.admits = policy->callback;
	return R::Success;
}
auto __cdecl CharmPolicy(const D2RL::PluginContext* c, const Inv::PlayerPageCharmPolicyConfiguration* rule) noexcept -> R {
	if (!Mine(c, rule->page)) return R::NotFound;
	if (W.loading != W.owner) return R::Busy;   // only while the page is staged
	if (Refused(W.owner, "charms")) return R::Unavailable;
	W.work = rule->policy;
	return R::Success;
}
constexpr D2RL::PlayerHandle Player = 5;
auto __cdecl LocalPlayer(const D2RL::PluginContext*, D2RL::PlayerHandle* player) noexcept -> R { *player = Player; return R::Success; }
auto CodeOf(const char* c) -> std::uint32_t { return Itm::MakeItemCode(c[0], c[1], c[2], ' '); }
auto InfoOf(const Item& one) -> Itm::ItemInfo {
	Itm::ItemInfo info {};
	info.structSize      = Itm::ItemInfoSize;
	info.handle          = one.handle;
	info.code            = CodeOf(one.code);
	info.runtimeId       = one.id;
	info.container       = one.where;
	info.quality         = one.quality;
	info.qualityRecordId = one.record;
	return info;
}
auto __cdecl EachItem(const D2RL::PluginContext* c, D2RL::PlayerHandle, const Inv::ItemFilter* filter, Inv::ItemCallback visit, void* user) noexcept -> R {
	for (const Item& one : W.items) {
		if (filter != nullptr && (filter->containerMask & Itm::ContainerBit(one.where)) == 0) continue;
		const Itm::ItemInfo info = InfoOf(one);
		if (visit(c, &info, user) == Inv::IterationAction::Stop) break;
	}
	return R::Success;
}
auto __cdecl CursorItem(const D2RL::PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle* item) noexcept -> R {
	*item = W.cursor;
	return W.cursor != D2RL::InvalidItemHandle ? R::Success : R::NotFound;
}
auto __cdecl ItemInfoOf(const D2RL::PluginContext*, D2RL::ItemHandle item, Itm::ItemInfo* info) noexcept -> Itm::Result {
	for (const Item& one : W.items) if (one.handle == item) { *info = InfoOf(one); return Itm::Result::Success; }
	return Itm::Result::StaleHandle;
}
// what the loader does before an item goes into the page: it asks the owner
auto Admits(bool charm, Inv::ItemPlacementReason reason) -> Inv::ItemPolicyDecision {
	if (W.admits == nullptr) return Inv::ItemPolicyDecision::Allow;
	const Inv::ItemTypeFourCC    charmTypes[] = {Inv::MakeItemTypeFourCC("scha"), Inv::MakeItemTypeFourCC("char")}, ring[] = {Inv::MakeItemTypeFourCC("ring")};
	const Inv::ItemPolicyRequest rq {Inv::ItemPolicyRequestSize, 0, W.handle, reason, charm ? 2U : 1U, charm ? charmTypes : ring};
	return W.admits(&W.owner->context, &rq, nullptr);
}
auto __cdecl Transaction(const D2RL::PluginContext* c, const Itm::ExistingItemTransaction* tx, Itm::ExistingItemTransactionResult*) noexcept -> Itm::Result {
	const auto& op = tx->operations[0];
	for (Item& one : W.items) {
		if (one.handle != op.item) continue;
		const auto to = op.kind == Itm::ExistingItemOperationKind::Move ? op.move.destination.container : op.place.container;
		if (to == Itm::ItemContainer::CustomPage) {
			const auto page = op.kind == Itm::ExistingItemOperationKind::Move ? op.move.destination.customPageHandle : op.place.customPageHandle;
			if (!Mine(c, page) || Admits(std::strcmp(one.code, "rin") != 0, Inv::ItemPlacementReason::Unknown) != Inv::ItemPolicyDecision::Allow) { ++W.refusedMoves; return Itm::Result::PolicyRejected; }
		}
		one.where = to;
		++W.moves;
		return Itm::Result::Success;
	}
	return Itm::Result::StaleHandle;
}
auto __cdecl Create(const D2RL::PluginContext*, D2RL::PlayerHandle, const Itm::ItemCreateSpec*, D2RL::ItemHandle* item) noexcept -> Itm::Result { ++W.made; *item = 999; return Itm::Result::Success; }
auto __cdecl OfType(const D2RL::PluginContext*, D2RL::UnitHandle item, Inv::ItemTypeFourCC, bool* result) noexcept -> Itm::Result { *result = item == 1; return Itm::Result::Success; }   // unit 1 = a charm

auto __cdecl EachPlugin(const D2RL::PluginContext*, Pc::PluginListCallback visit, void* user, std::uint32_t*) noexcept -> Pc::Result {
	for (const auto& p : W.plugs) {
		const Pc::PluginListEntry entry {Pc::PluginListEntrySize, p->state, p->id.c_str(), p->id.c_str(), "0.0.0"};
		if (!visit(&entry, user)) break;
	}
	return Pc::Result::Success;
}
auto __cdecl Publish(const D2RL::PluginContext* c, const Pc::PublishServiceRequest* rq) noexcept -> Pc::Result {
	PlugOf(c)->services.push_back({rq->name, rq->table, rq->serviceVersion, rq->tableSize});
	return Pc::Result::Success;
}
// between the QoL Bundle and the real service "charm-page", to see what it does there
void __cdecl PageFunctions(const SkCharmPage::Functions* functions) noexcept { ++(functions != nullptr ? W.functionsSet : W.functionsTaken); W.realPage->setFunctions(functions); }
const SkCharmPage::Table PageBetween {sizeof(SkCharmPage::Table), PageFunctions};
auto __cdecl SlotButton(const char* id, const char*) noexcept -> bool { W.buttons.emplace_back(id); return true; }
auto __cdecl SlotButtonFor(const char* id, const char*, std::uint32_t, std::uint32_t, int) noexcept -> bool { W.buttons.emplace_back(id); return true; }
auto __cdecl SlotOf(const char*) noexcept -> int { return 2; }
auto __cdecl SlotRect(int, bool, SkInvSlots::SlotRect* rect) noexcept -> bool { *rect = {256, 1526, 98, 98}; return true; }
auto __cdecl SlotGeneration() noexcept -> std::uint32_t { return 1; }
auto __cdecl SlotIn(const char*, std::uint32_t) noexcept -> int { return 2; }
auto __cdecl SlotRectIn(std::uint32_t, int, std::int32_t, std::int32_t, SkInvSlots::SlotRect* rect) noexcept -> bool { *rect = {256, 1526, 98, 98}; return true; }
auto __cdecl SlotFramed(std::uint32_t) noexcept -> bool { return true; }
void __cdecl SlotShown(const char* id, bool shown) noexcept { W.shown.emplace_back(id, shown); }
const SkInvSlots::Table Slots {sizeof(SkInvSlots::Table), SlotButton, SlotOf, SlotRect, SlotGeneration, SlotButtonFor, SlotIn, SlotRectIn, SlotFramed, SlotShown};
auto __cdecl Acquire(const D2RL::PluginContext* c, const Pc::AcquireServiceRequest* rq, Pc::AcquiredService* got) noexcept -> Pc::Result {
	const Plug* const from = Find(rq->providerPluginId);
	if (from == nullptr || from->state != Pc::PluginState::Active) return Pc::Result::NotFound;
	Check(!(PlugOf(c)->id == SkCharmPage::UiId && from->id == SkCharmPage::QolId), "the UI Bundle holds no service of the QoL Bundle (a circle)");
	if (W.slots && std::strcmp(rq->name, SkInvSlots::ServiceName) == 0) { got->table = &Slots; got->serviceVersion = 2; got->tableSize = sizeof(Slots); return Pc::Result::Success; }
	for (const Service& s : from->services) {
		if (s.name != rq->name) continue;
		if (s.version < rq->minimumVersion) return Pc::Result::UnsupportedVersion;
		if (s.size < rq->minimumTableSize) return Pc::Result::TableTooSmall;
		got->table = s.table; got->serviceVersion = s.version; got->tableSize = s.size; got->handle = ++W.next;
		if (s.name == SkCharmPage::ServiceName) { W.realPage = static_cast<const SkCharmPage::Table*>(s.table); got->table = &PageBetween; }
		return Pc::Result::Success;
	}
	return Pc::Result::NotFound;
}

auto __cdecl OnEnd(const D2RL::PluginContext* c, const Life::PluginLoadCompleteListener* l, Life::ListenerHandle*) noexcept -> Life::Result { PlugOf(c)->atEnd.push_back(l->callback); return Life::Result::Success; }
auto __cdecl OnGameplay(const D2RL::PluginContext* c, const Life::GameplayEventListener* l, Life::ListenerHandle*) noexcept -> Life::Result {
	if (l->kind == Life::GameplayEventKind::LevelChanged && PlugOf(c)->id == SkCharmPage::UiId) PlugOf(c)->level.push_back(l->callback);
	return Life::Result::Success;
}
auto __cdecl OnCreated(const D2RL::PluginContext* c, const Life::CharacterCreatedListener* l, Life::ListenerHandle*) noexcept -> Life::Result { PlugOf(c)->created.push_back(l->callback); return Life::Result::Success; }
auto __cdecl Say(const D2RL::PluginContext*, const char* text) noexcept -> D2RL::ChatCommands::Result { W.chat.emplace_back(text); return D2RL::ChatCommands::Result::Success; }

using TR = D2RL::Threads::Result;
auto __cdecl OnUi(const D2RL::PluginContext* c, D2RL::Threads::Callback call, void* user) noexcept -> TR { W.ui.emplace_back(PlugOf(c), [=] { call(c, user); }); return TR::Success; }
auto __cdecl OnUiLater(const D2RL::PluginContext* c, std::uint32_t ms, D2RL::Threads::Callback call, void* user) noexcept -> TR {
	if (!M.on) return OnUi(c, call, user);
	M.later.push_back({M.clock + ms, PlugOf(c), [=] { call(c, user); }});
	return TR::Success;
}
auto __cdecl OnGame(const D2RL::PluginContext* c, D2RL::Threads::Callback call, void* user) noexcept -> TR {
	if (W.guest) return TR::Unavailable;   // threads.h: a remote client has no game thread
	if (W.noQueue) return TR::Busy;
	W.game.emplace_back(PlugOf(c), [=] { call(c, user); });
	return TR::Success;
}

using PR = Pan::Result;
auto __cdecl AddPanel(const D2RL::PluginContext* c, const Pan::PanelRegistration* r, Pan::RegistrationHandle* handle) noexcept -> PR {
	if (Refused(PlugOf(c), "panel")) return PR::Unavailable;
	*handle = ++W.next;
	PlugOf(c)->panels[*handle] = r->localId;
	return PR::Success;
}
auto __cdecl DropPanel(const D2RL::PluginContext* c, Pan::RegistrationHandle handle) noexcept -> PR { PlugOf(c)->panels.erase(handle); return PR::Success; }
auto __cdecl BindGrid(const D2RL::PluginContext* c, const Pan::PlayerPageGridBinding* b) noexcept -> PR {
	Plug* p = PlugOf(c);
	if (Refused(p, "bind")) return PR::Unavailable;
	if (W.loading != p || !Mine(c, b->page) || p->panels.count(b->panel) == 0) return PR::Unavailable;
	p->bound[b->panel] = b->childName;
	return PR::Success;
}
auto NameOf(const D2RL::PluginContext* c, Pan::RegistrationHandle handle) -> std::string { const auto& all = PlugOf(c)->panels; const auto it = all.find(handle); return it == all.end() ? "" : it->second; }
auto __cdecl PanelOf(const D2RL::PluginContext* c, Pan::RegistrationHandle handle, Pan::PanelInfo* info) noexcept -> PR {
	const std::string name = NameOf(c, handle);
	const bool open = !M.on ? !W.closed : name.rfind("CharmPad_", 0) == 0 ? M.ours : name.rfind("CharmPanel_", 0) == 0 && M.mouse;
	info->presentationState = open ? Pan::PresentationState::Open : Pan::PresentationState::Closed;
	return PR::Success;
}
auto __cdecl TogglePanel(const D2RL::PluginContext* c, Pan::RegistrationHandle handle) noexcept -> PR {
	const std::string name = NameOf(c, handle);
	if (name.rfind("CharmPad_", 0) == 0) Check(false, "the controller's window is never toggled");
	if (name.rfind("CharmPanel_", 0) == 0) { ++M.toggles; M.mouse = !M.mouse; }
	return name.empty() ? PR::NotFound : PR::Success;
}
constexpr auto Bit(Pan::StockPanel panel) -> std::uint64_t { return 1ULL << static_cast<std::uint32_t>(panel); }
auto Middle() -> bool { return M.tab == Tab::Inventory; }
auto GamesPlace() -> float { return M.adds || !Middle() ? -8.0F : -704.0F; }
auto SeenAt() -> float { return M.x + (M.adds && Middle() ? -696.0F : 0.0F); }
auto WithBag() -> bool { return !M.Gone() && (M.tab == Tab::Inventory || M.tab == Tab::Armory || M.tab == Tab::Mercenary || M.tab == Tab::Stash); }
auto Stock() -> std::uint64_t {
	if (!M.inGame || M.Gone()) return 0;
	switch (M.tab) {
	case Tab::Character: return Bit(Pan::StockPanel::CharacterSheet);
	case Tab::Inventory: case Tab::Armory: return Bit(Pan::StockPanel::PlayerInventory);
	case Tab::Mercenary: return Bit(Pan::StockPanel::PlayerInventory) | Bit(Pan::StockPanel::HirelingInventory);
	case Tab::SkillTree: return Bit(Pan::StockPanel::SkillTree);
	case Tab::Stash: return Bit(Pan::StockPanel::PlayerInventory) | Bit(Pan::StockPanel::Stash);
	default: return 0;
	}
}
void FillState(Pan::UiState* state) {
	state->flags = M.controller ? Pan::UiControllerInput : 0U;
	state->mode  = M.inGame ? Pan::UiMode::Game : Pan::UiMode::Menus;
	state->openStockPanels = Stock() | Bit(Pan::StockPanel::Automap);   // the map does not count
}
auto __cdecl UiStateNow(const D2RL::PluginContext*, Pan::UiState* state) noexcept -> PR { if (!M.on) { state->flags = W.pad ? Pan::UiControllerInput : 0U; return PR::Success; } FillState(state); return PR::Success; }
void Tell(Pan::UiChange change) {   // a window opened or closed
	Pan::UiState state {};
	state.structSize = Pan::UiStateSize;
	FillState(&state);
	Pan::ContainerView   view {Pan::ContainerViewSize};
	Pan::UiStateEvent    e {Pan::UiStateEventSize, change, Pan::StockPanel::Unknown, 0, nullptr, &state, &view};
	for (const auto& [plug, call] : std::vector(M.listeners)) if (plug->module != nullptr) call(&plug->context, &e, nullptr);
}
auto __cdecl OpenPanel(const D2RL::PluginContext* c, Pan::RegistrationHandle handle) noexcept -> PR {
	if (NameOf(c, handle).rfind("CharmPad_", 0) != 0) return PR::Unavailable;
	++M.opens;
	if (M.answer != PR::Success) return M.answer;
	Check(M.tab == Tab::Inventory && M.controller && !M.ours, "opened only over the open tab Inventory, with a controller, and only when it is closed");
	M.ours   = true;
	M.dropAt = M.drops != 0 ? M.clock + static_cast<std::uint64_t>(M.drops) : 0;
	if (M.flicker != 0) { M.ours = false; M.backAt = M.clock + static_cast<std::uint64_t>(M.flicker); }
	Tell(Pan::UiChange::PanelOpened);
	return PR::Success;
}
auto __cdecl ClosePanel(const D2RL::PluginContext* c, Pan::RegistrationHandle handle) noexcept -> PR {
	if (NameOf(c, handle).rfind("CharmPad_", 0) != 0) return PR::Unavailable;
	if (!M.ours) return PR::Success;
	++M.closes;
	M.ours = false;
	Tell(Pan::UiChange::PanelClosed);
	return PR::Success;
}
auto __cdecl CloseStock(const D2RL::PluginContext*, Pan::StockPanel panel) noexcept -> PR {
	if (!M.on || panel != Pan::StockPanel::PlayerInventory) return PR::Refused;
	++M.stockClosed;
	M.tab = Tab::None;
	Tell(Pan::UiChange::PanelClosed);
	return PR::Success;
}
namespace Wid = D2RL::Widgets;
auto Framed() -> bool { return M.inGame && !M.Gone() && M.controller && M.tab != Tab::None && !(M.ours && M.noFrame); }
auto __cdecl FindPanel(const D2RL::PluginContext*, const char* name, Wid::WidgetHandle* handle) noexcept -> Wid::Result {
	const std::string is = name;
	if (!M.on) return static_cast<Wid::Result>(3);
	*handle = is == "ControllerOverlay" ? 1 : is == "PlayerInventoryExpansionLayout" ? 2 : is == "skorbis-qol-bundle/CharmPad_default" ? 3 : is == "skorbis-qol-bundle/ArmoryPad" ? 4 : 0;
	return *handle != 0 ? Wid::Result::Success : Wid::Result::NotFound;
}
auto __cdecl FindWidget(const D2RL::PluginContext*, Wid::WidgetHandle parent, const char* name, Wid::WidgetHandle* handle) noexcept -> Wid::Result {
	const std::string is = name;
	if (!M.on) return static_cast<Wid::Result>(3);
	*handle = parent == 1 ? (is == "Background" ? 11 : is == "UISwitcherTabs" ? 12 : is == "Tabs" ? 13 : is == "skorbis-qol-bundle/CharmTwoWindows" && !M.noPlate ? 14 : 0) : parent == 2 && is == "grid" ? 21 : parent == 3 && is == "skorbis-qol-bundle/CharmGrid" ? 31 : 0;
	return *handle != 0 ? Wid::Result::Success : Wid::Result::NotFound;
}
auto __cdecl WidgetState(const D2RL::PluginContext*, Wid::WidgetHandle handle, Wid::State* state) noexcept -> Wid::Result {
	if (!M.on) return static_cast<Wid::Result>(3);
	const bool inventory = (Stock() & Bit(Pan::StockPanel::PlayerInventory)) != 0;
	state->visible = handle == 1 || handle == 11 ? Framed() : handle == 12 ? Framed() && M.tab != Tab::Stash && !(M.ours && M.noRow) : handle == 13 ? Framed() && M.tab == Tab::Stash : handle == 2 || handle == 21 ? inventory
		: handle == 3 || handle == 31 ? M.ours : handle == 4 && M.tab == Tab::Armory && !M.Gone();
	return Wid::Result::Success;
}
auto __cdecl ScreenRectOf(const D2RL::PluginContext*, Wid::WidgetHandle handle, Wid::ScreenRect* r) noexcept -> Wid::Result {
	if (!M.on) return static_cast<Wid::Result>(3);
	*r = {};
	if (handle == 2) { r->x = 1280 + SeenAt() * 2 / 3; r->y = 452; r->width = 939; r->height = 991; }
	else if (handle == 11) { r->x = 320; r->y = 67; r->width = 1920; r->height = 1175; }
	else if (handle == 21) { r->x = 1280 + SeenAt() * 2 / 3 + 183; r->y = 646; r->width = 653; r->height = 392; }
	else if (handle == 31) { r->x = 480; r->y = 800; r->width = 650; r->height = 260; }
	else return Wid::Result::NotFound;
	return Wid::Result::Success;
}
auto __cdecl LocalRectOf(const D2RL::PluginContext*, Wid::WidgetHandle handle, Wid::Rect* r) noexcept -> Wid::Result {
	if (!M.on || (handle != 2 && handle != 14)) return Wid::Result::NotFound;
	if (handle == 14) { *r = {static_cast<int>(M.plateAt), 0, 2880, 1763}; return Wid::Result::Success; }
	*r = {static_cast<int>(M.x), -608, 1408, 1486};
	return Wid::Result::Success;
}
auto __cdecl MoveTo(const D2RL::PluginContext*, Wid::WidgetHandle handle, const Wid::Rect* r) noexcept -> Wid::Result {
	if (handle == 14) { M.plateAt = static_cast<float>(r->x); return Wid::Result::Success; }
	Check(handle == 2 && r->y == -608 && r->width == 1408 && r->height == 1486, "only the inventory's window is moved, only sideways");
	++M.moves;
	if (!M.middle) M.x = static_cast<float>(r->x);
	return Wid::Result::Success;
}
// A path has ONE handle for the whole plugin: given back here, it is dead for the Armory's window as well (its parts were missing in the game).
auto __cdecl Release(const D2RL::PluginContext*, Wid::WidgetHandle handle) noexcept -> Wid::Result { Check(!M.on || handle != 4, "the handle of the Armory's window is given back under its feet"); return Wid::Result::Success; }
auto __cdecl AddLayout(const D2RL::PluginContext* c, const Pan::ChildLayoutRegistration* r, Pan::ChildLayoutHandle* handle) noexcept -> PR { *handle = ++W.next; PlugOf(c)->layouts.insert(r->localId); return PR::Success; }
auto __cdecl AddRoute(const D2RL::PluginContext* c, const Pan::ControllerRouteRegistration* r, Pan::ControllerRouteHandle* handle) noexcept -> PR {
	*handle = ++W.next;
	if (W.loading != PlugOf(c)) { Check(false, "a tab is only registered during the load"); return PR::Busy; }
	if (Refused(PlugOf(c), "route")) return PR::Unavailable;
	if (NameOf(c, r->panel).rfind("CharmPad_", 0) == 0) ++M.routes;
	return PR::Success;
}
auto __cdecl OnUiState(const D2RL::PluginContext* c, const Pan::UiStateListener* l, Pan::UiStateListenerHandle* handle) noexcept -> PR {
	*handle = ++W.next;
	if (M.noListener) return PR::Unavailable;
	M.listeners.emplace_back(PlugOf(c), l->callback);
	return PR::Success;
}

using SR = D2RL::SharedEvents::Result;
auto __cdecl OnMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageListener*, D2RL::SharedEvents::ListenerHandle* handle) noexcept -> SR { *handle = ++W.next; return SR::Success; }
auto __cdecl OnTooltip(const D2RL::PluginContext* c, const D2RL::SharedEvents::ItemTooltipListener* l, D2RL::SharedEvents::ListenerHandle* handle) noexcept -> SR { if (PlugOf(c)->id == SkCharmPage::QolId) Tips.push_back(l->callback); *handle = ++W.next; return SR::Success; }
auto __cdecl OnClicks(const D2RL::PluginContext* c, const Act::ItemInteractionListener* l, Act::ListenerHandle* handle) noexcept -> Act::Result { *handle = ++W.next; PlugOf(c)->clicks.push_back(l->callback); return Act::Result::Success; }
auto __cdecl AddKey(const D2RL::PluginContext* c, const D2RL::Input::ActionRegistration* a, D2RL::Input::ActionHandle* handle) noexcept -> D2RL::Input::Result {
	*handle = ++W.next;
	PlugOf(c)->keys[a->logicalId] = a->callback;
	return D2RL::Input::Result::Success;
}
auto __cdecl ToPlayer(const D2RL::PluginContext*, D2RL::UnitHandle, D2RL::PlayerHandle* player) noexcept -> D2RL::Units::Result { *player = Player; return D2RL::Units::Result::Success; }
auto __cdecl Session(const D2RL::PluginContext*, D2RL::Units::SessionInfo* info) noexcept -> D2RL::Units::Result {
	info->role = W.guest ? D2RL::Units::SessionRole::MultiplayerClient : D2RL::Units::SessionRole::SinglePlayer;
	return D2RL::Units::Result::Success;
}
auto __cdecl ToItem(const D2RL::PluginContext*, D2RL::UnitHandle unit, D2RL::ItemHandle* item) noexcept -> D2RL::Units::Result { *item = unit; return D2RL::Units::Result::Success; }

// every other function of a service that is there: "refused"
auto __cdecl No() noexcept -> std::uint64_t { return 3; }
auto __cdecl False() noexcept -> std::uint64_t { return 0; }
template <class S>
struct Fake {
	S s {};
	Fake() {
		auto* cells = reinterpret_cast<std::uintptr_t*>(&s);
		for (std::size_t i = 1; i < sizeof(S) / sizeof(std::uintptr_t); ++i) cells[i] = reinterpret_cast<std::uintptr_t>(&No);
		s.serviceSize    = sizeof(S);
		s.serviceVersion = S::AbiVersion;
	}
};
Fake<D2RL::InventoryService>           Bag;
Fake<D2RL::ItemService>                Goods;
Fake<D2RL::PluginCommunicationService> Comm;
Fake<D2RL::LifecycleService>           Events;
Fake<D2RL::ChatCommandService>         Chat;
Fake<D2RL::ThreadService>              Threads;
Fake<D2RL::WidgetService>              Widgets;
Fake<D2RL::PanelService>               Panels;
Fake<D2RL::SharedEventService>         Shared;
Fake<D2RL::ItemInteractionService>     Clicks;
Fake<D2RL::InputService>               Input;
Fake<D2RL::LocalizationService>        Words;
Fake<D2RL::UnitService>                Units;
Fake<D2RL::OverlayService>             Overlay;

auto __cdecl Query(const D2RL::PluginContext* c, D2RL::ServiceId id, std::uint32_t, const void** out) noexcept -> D2RL::ServiceQueryResult {
	const std::map<D2RL::ServiceId, const void*> always {{D2RL::ServiceId::Inventory, &Bag.s}, {D2RL::ServiceId::PluginCommunication, &Comm.s}, {D2RL::ServiceId::Lifecycle, &Events.s},
		{D2RL::ChatCommandService::Id, &Chat.s}, {D2RL::ServiceId::Thread, &Threads.s}, {D2RL::ServiceId::Widget, &Widgets.s}};
	const std::map<D2RL::ServiceId, const void*> full {{D2RL::ServiceId::Item, &Goods.s}, {D2RL::ServiceId::Panel, &Panels.s}, {D2RL::ServiceId::SharedEvent, &Shared.s}, {D2RL::ServiceId::ItemInteraction, &Clicks.s},
		{D2RL::ServiceId::Input, &Input.s}, {D2RL::ServiceId::Localization, &Words.s}, {D2RL::UnitService::Id, &Units.s},
		{D2RL::OverlayService::Id, &Overlay.s}};
	*out = nullptr;
	if (id == D2RL::ServiceId::SharedEvent && Refused(PlugOf(c), "events")) return D2RL::ServiceQueryResult::Unavailable;
	if (const auto it = always.find(id); it != always.end()) *out = it->second;
	else if (const auto more = full.find(id); more != full.end() && PlugOf(c)->full) *out = more->second;
	return *out != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable;
}
void __cdecl Log(const D2RL::PluginContext* c, const char* text) noexcept { PlugOf(c)->log += std::string(text) + "\n"; }
auto __cdecl ReadConfig(const D2RL::PluginContext* c, char* out, std::uint32_t size, std::uint32_t*) noexcept -> bool {
	std::ifstream     file(c->pluginConfigPath, std::ios::binary);
	const std::string text {std::istreambuf_iterator<char>(file), {}};
	if (!file || text.size() + 1 > size) return false;
	std::memcpy(out, text.c_str(), text.size() + 1);
	return true;
}
auto __cdecl EnsureConfig(const D2RL::PluginContext* c, const char* text) noexcept -> bool {
	std::error_code ec;
	if (!fs::exists(c->pluginConfigPath, ec)) std::ofstream(c->pluginConfigPath, std::ios::binary) << text;
	return true;
}
auto __cdecl WriteConfig(const D2RL::PluginContext* c, const char* text) noexcept -> bool {
	Plug* p = PlugOf(c);
	++p->configWrites;
	if (Refused(p, "write")) return false;
	std::ofstream file(c->pluginConfigPath, std::ios::binary | std::ios::trunc);
	file << text;
	return file.good();
}
auto __cdecl BytesAre(const D2RL::PluginContext*, std::uint64_t, const void*, std::uint32_t) noexcept -> bool { return false; }        // no function of the game is here
auto __cdecl Command(const D2RL::PluginContext* c, const D2RL::ConsoleCommandRegistration* r) noexcept -> bool {
	for (const auto& p : W.plugs) if (p->commands.count(r->name) != 0) return false;   // the second one of a name
	PlugOf(c)->commands[r->name] = r->callback;
	return true;
}
void __cdecl ToConsole(const D2RL::PluginContext* c, const char* text, D2RL::ConsoleMessageKind) noexcept { PlugOf(c)->console += std::string(text) + "\n"; }
D2RL::PluginApi Api {};

// ---- one start of the game --------------------------------------------------------------------------------------------------------------------------------------
fs::path UiDll, QolDll, OldUiDll;
void*    NoGame = nullptr;   // where the plugins look for the game: only zeros, so no byte check fits
constexpr const char* Ui  = SkCharmPage::UiId;
constexpr const char* Qol = SkCharmPage::QolId;

auto Bundle(const char* id, std::string toml = {}, std::map<std::string, int> refuse = {}) -> Plug {
	Plug p;
	p.id     = id;
	p.dll    = p.id == Ui ? UiDll : QolDll;
	p.toml   = std::move(toml);
	p.refuse = std::move(refuse);
	p.full   = p.id == Qol;
	return p;
}
void RunUi() {   // what waits for the UI thread; it may queue more, a few turns are enough
	for (int turn = 0; turn < 6; ++turn) {
		auto now = std::exchange(W.ui, {});
		for (auto& [plug, call] : now) call();
	}
	W.ui.clear();
}
void RunGame() { for (auto& [plug, call] : std::exchange(W.game, {})) call(); }
void Forget(Plug* p) {   // a plugin leaves: the loader drops what it registered
	std::erase_if(W.ui, [&](const auto& one) { return one.first == p; });
	std::erase_if(W.game, [&](const auto& one) { return one.first == p; });
	std::erase_if(M.later, [&](const auto& one) { return one.plug == p; });
	std::erase_if(M.listeners, [&](const auto& one) { return one.first == p; });
	if (W.owner == p) DropPage();
	p->atEnd.clear(); p->created.clear(); p->level.clear(); p->clicks.clear(); p->services.clear(); p->commands.clear(); p->keys.clear(); p->panels.clear(); p->bound.clear(); p->layouts.clear();
}
void Unload(Plug* p, Pc::PluginState state) {
	if (p->module == nullptr) return;
	const auto unload = reinterpret_cast<D2RL::UnloadPluginFn>(reinterpret_cast<void*>(GetProcAddress(p->module, "D2RLoaderUnloadPlugin")));
	if (unload != nullptr) unload();
	Forget(p);
	const std::wstring name = p->dll.filename().wstring();
	FreeLibrary(p->module);
	p->module = nullptr;
	p->state  = state;
	Check(GetModuleHandleW(name.c_str()) == nullptr, p->id + " leaves the process, the next start gets a fresh DLL");
}

// "Where is Saved Games" for a DLL of ours: below the temp folder. false = it asks in a way the test does not know.
auto WINAPI SavedInTemp(const GUID&, DWORD, HANDLE, PWSTR* out) -> HRESULT {
	const std::wstring path = (Temp / "saved").wstring();
	*out = static_cast<PWSTR>(CoTaskMemAlloc((path.size() + 1) * sizeof(wchar_t)));
	if (*out == nullptr) return E_OUTOFMEMORY;
	std::memcpy(*out, path.c_str(), (path.size() + 1) * sizeof(wchar_t));
	return S_OK;
}
auto SavedHere(HMODULE dll) -> bool {
	auto* const base = reinterpret_cast<std::uint8_t*>(dll);
	const auto* nt   = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
	const auto& dir  = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (dir.VirtualAddress == 0) return true;
	for (const auto* one = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); one->Name != 0; ++one) {
		const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA*>(base + one->OriginalFirstThunk);
		auto*       calls = reinterpret_cast<IMAGE_THUNK_DATA*>(base + one->FirstThunk);
		for (; names->u1.AddressOfData != 0; ++names, ++calls) {
			if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) || std::strcmp(reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name, "SHGetKnownFolderPath") != 0) continue;
			DWORD old = 0;
			if (VirtualProtect(calls, sizeof(*calls), PAGE_READWRITE, &old) == 0) return false;
			calls->u1.Function = reinterpret_cast<ULONGLONG>(&SavedInTemp);
			(void)VirtualProtect(calls, sizeof(*calls), old, &old);
			return true;
		}
	}
	return true;
}
auto ModFolder() -> fs::path { return Temp / "saved" / "Diablo II Resurrected" / "mods" / ModName; }
auto CopyOf(const char* id) -> fs::path { return ModFolder() / "Skorbis" / "config-copies" / (std::string(id) + ".toml"); }
auto FileOf(const char* id) -> fs::path { return Temp / "config" / (std::string(id) + ".toml"); }
auto TextOf(const fs::path& path) -> std::string { std::ifstream file(path, std::ios::binary); return {std::istreambuf_iterator<char>(file), {}}; }
void Put(const fs::path& path, const std::string& text) { fs::create_directories(path.parent_path()); std::ofstream(path, std::ios::binary) << text; }

struct Game {
	// in this order; without = this plugin's load is taken back by the loader after it succeeded (it can not finish it): its unload runs, it counts as failed
	explicit Game(std::vector<Plug> plugs, const char* takenBack = nullptr, World start = {}, bool end = true) {
		W = std::move(start);
		{ const Menu old = std::exchange(M, {}); M.noListener = old.noListener; }
		std::error_code ec;
		if (!W.keepFiles) { fs::remove_all(Temp / "config", ec); fs::remove_all(Temp / "saved", ec); }
		fs::create_directories(Temp / "config");
		fs::create_directories(W.modFolder ? ModFolder() : Temp / "saved");
		Tips.clear();
		for (Plug& p : plugs) {
			auto own    = std::make_unique<Plug>(std::move(p));
			const fs::path file = Temp / "config" / (own->id + ".toml");
			own->config = file.wstring();
			if (own->toml == "<unreadable>") fs::create_directories(file);   // a folder stands where the file should be
			else if (!own->toml.empty()) std::ofstream(file, std::ios::binary) << own->toml;
			W.plugs.push_back(std::move(own));
		}
		for (const auto& p : W.plugs) p->state = Pc::PluginState::Loading;
		for (std::size_t i = 0; i < W.plugs.size(); ++i) {
			Plug* p = W.plugs[i].get();
			p->context.contextSize      = sizeof(p->context);
			p->context.abiVersion       = D2RL_PLUGIN_ABI_VERSION;
			p->context.api              = &Api;
			p->context.pluginId         = p->id.c_str();
			p->context.activeMod        = ModName.c_str();
			p->context.pluginConfigPath = p->config.c_str();
			p->context.exeBase          = reinterpret_cast<std::uintptr_t>(NoGame);
			p->module = LoadLibraryW(p->dll.c_str());
			Check(p->module != nullptr, p->id + ": its DLL is there");
			if (p->module == nullptr) continue;
			if (FindResourceW(p->module, MAKEINTRESOURCEW(D2RL_PLUGIN_MANIFEST_RESOURCE_ID), MAKEINTRESOURCEW(10)) == nullptr) {   // RCDATA. The loader does not load such a DLL at all
				Check(false, p->id + ": it has a plugin manifest");
				continue;
			}
			if (!SavedHere(p->module)) { std::printf("Saved Games can not be put aside for %s: stopped, nothing was run\n", p->id.c_str()); std::fflush(stdout); ExitProcess(3); }
			W.loading       = p;
			const auto load = reinterpret_cast<D2RL::LoadPluginFn>(reinterpret_cast<void*>(GetProcAddress(p->module, "D2RLoaderLoadPlugin")));
			const bool good = load != nullptr && load(&p->context);
			Check(good != p->fails, p->id + (p->fails ? " fails" : " loads"));
			W.loading = nullptr;
			if (!good) { Unload(p, Pc::PluginState::Failed); continue; }
			p->state  = Pc::PluginState::Active;
			if (takenBack != nullptr && p->id == takenBack) Unload(p, Pc::PluginState::Failed);
		}
		if (end) End();
	}
	~Game() {   // the loader takes the one first that uses the other one
		for (const char* id : {Qol, Ui}) if (Plug* p = Find(id); p != nullptr) Unload(p, Pc::PluginState::Failed);
	}
	Game(const Game&) = delete;
	auto operator=(const Game&) -> Game& = delete;
	static void End() {
		for (std::size_t i = 0; i < W.plugs.size(); ++i) for (const auto call : std::vector(W.plugs[i]->atEnd)) call(&W.plugs[i]->context, nullptr, nullptr);
		W.ended = true;
		RunUi();
	}
};

// ---- what must be true after every start -----------------------------------------------------------------------------------------------------------------------
struct Want { const char* owner; std::uint32_t w, h; Rule work; };
auto Name(Rule r) -> const char* { return r == Rule::PlayerPageOnly ? "page only" : r == Rule::StockInventoryAndPlayerPage ? "both" : "the game's own"; }
void See(const Want& want) {
	const bool held = W.owner != nullptr && W.sized;
	Check(held && W.owner->id == want.owner, std::string("the page is with ") + want.owner + ", it is with " + (held ? W.owner->id : "NOBODY"));
	Check(W.w == want.w && W.h == want.h, "cells " + std::to_string(W.w) + " x " + std::to_string(W.h) + ", wanted " + std::to_string(want.w) + " x " + std::to_string(want.h));
	Check(W.work == want.work, std::string("charms that work: ") + Name(W.work) + ", wanted " + Name(want.work));
	Check(Admits(true, Inv::ItemPlacementReason::SavedItemRestore) == Inv::ItemPolicyDecision::Allow, "the charms in the save come in");
	const int ui = SkCharmPage::Ask(Ui, SkCharmPage::UiHeldExport), qol = SkCharmPage::Ask(Qol, SkCharmPage::QolHeldExport);
	Check((ui == 1 ? 1 : 0) + (qol == 1 ? 1 : 0) == 1 && (std::strcmp(want.owner, Ui) == 0 ? ui : qol) == 1, "exactly one says it has the page: UI " + std::to_string(ui) + ", QoL " + std::to_string(qol));
	const Plug* q = Find(Qol);
	const bool connected = q != nullptr && q->module != nullptr && std::strcmp(want.owner, Qol) == 0 && Find(Ui) != nullptr && Find(Ui)->module != nullptr;
	Check(W.functionsSet == (connected ? 1 : 0), std::string("the UI Bundle ") + (connected ? "has" : "does not have") + " the functions of the QoL Bundle");
}
auto Note() -> std::string {   // what Options > Extensions says about the Charm Inventory of the QoL Bundle
	const Plug* q = Find(Qol);
	for (const Service& s : q->services) {
		if (s.name != SkExt::ServiceName) continue;
		const auto* t = static_cast<const SkExt::Table*>(s.table);
		for (int i = 0; i < t->sectionCount(); ++i) {
			SkExt::Section one {};
			if (!t->section(i, &one) || std::strcmp(one.name, "Charm Inventory") != 0) continue;
			std::vector<SkExt::Item> rows(64);
			Check(t->items(i, rows.data(), 64) > 5, "its settings page has rows");
			const char* note = t->note(i);
			return note != nullptr ? note : "";
		}
	}
	return "no such page";
}
auto Console(Plug* p, const char* name, const char* args) -> std::string {
	const auto it = p->commands.find(name);
	if (it == p->commands.end()) return "no command";
	D2RL::ConsoleCommandContext c {};
	c.contextSize = sizeof(c); c.args = args; c.argsLength = static_cast<std::uint32_t>(std::strlen(args)); c.plugin = &p->context;
	p->console.clear();
	(void)it->second(nullptr, &c, nullptr);
	RunUi();
	return p->console;
}
auto State() -> std::string { return Console(Find(Qol), "skcharm", "state"); }
auto Has(const std::string& text, const char* part) -> bool { return text.find(part) != std::string::npos; }
auto Charms(Itm::ItemContainer where) -> int { return static_cast<int>(std::count_if(W.items.begin(), W.items.end(), [&](const Item& i) { return i.where == where; })); }

constexpr const char* Default = "[charm_inventory]\nenabled = true\nsize = \"default\"\n[perfect]\nenabled = true\n";
void BothOrders() {
	Case = "QoL first, then UI";
	{
		Game g({Bundle(Qol, Default), Bundle(Ui)});
		See({Qol, 10, 4, Rule::PlayerPageOnly});
		Check(W.conflicts == 0, "nobody ran into the other one");
		const Plug* q = Find(Qol);
		// the lines at the start come before the Charm Inventory's own step: they say nothing about it that is not true a moment later
		Check(Has(q->log, "Charm Inventory: starting\n") && Has(q->log, "Charm Inventory: active"), "the log says starting, then active");
		Check(!Has(q->log, "button off") && !Has(q->log, "Charm Inventory: not started") && !Has(q->log, "the Charm Inventory is off") && !Has(q->log, "Charm Inventory button: off"), "nothing in the log says that it is off");
		Check(Has(Console(Find(Qol), "skqol", "status"), "Charm Inventory: active"), "skqol status says how it is");
		Check(q->bound.size() == 2, "window and controller tab are bound to the page: " + std::to_string(q->bound.size()));
		for (const auto& [handle, grid] : q->bound) Check(grid == "skorbis-qol-bundle/CharmGrid" && (q->panels.at(handle) == "CharmPanel_default" || q->panels.at(handle) == "CharmPad_default"), "names of the data mod: " + q->panels.at(handle) + " " + grid);
		Check(q->layouts.count("SkCharmBtn") == 1, "the button's layout");
		Check(Note().empty(), "no note: " + Note());
		Check(W.chat.empty(), "no line in the chat");
	}
	Check(W.functionsSet == 1 && W.functionsTaken == 1, Case + ": the unload took the functions back");
	Case = "UI first, then QoL";
	{
		Game g({Bundle(Ui), Bundle(Qol, Default)}, nullptr, {}, false);
		Check(W.owner == Find(Qol) && W.conflicts == 0, "handed over during the load");
		Game::End();
		See({Qol, 10, 4, Rule::PlayerPageOnly});
		Check(Find(Qol)->bound.size() == 2 && Note().empty(), "window, tab, no note");
	}
	for (const bool uiFirst : {false, true}) {
		Case = uiFirst ? "all sizes, UI first" : "all sizes, QoL first";
		for (const auto& size : SkCharmPage::Sizes) {
			const std::string toml = std::string("[charm_inventory]\nsize = \"") + size.key + "\"\nallow_inventory_charms = true\n[perfect]\nenabled = true\n";
			std::vector<Plug> both;
			both.push_back(uiFirst ? Bundle(Ui) : Bundle(Qol, toml));
			both.push_back(uiFirst ? Bundle(Qol, toml) : Bundle(Ui));
			Game g(std::move(both));
			See({Qol, size.w, size.h, Rule::StockInventoryAndPlayerPage});
		}
		Case = uiFirst ? "module off, UI first" : "module off, QoL first";
		for (const char* off : {"[charm_inventory]\nenabled = false\nsize = \"double\"\n[perfect]\nenabled = true\n", "[bundle]\nenabled = false\n[charm_inventory]\nenabled = true\nsize = \"double\"\n[perfect]\nenabled = true\n"}) {
			std::vector<Plug> both;
			both.push_back(uiFirst ? Bundle(Ui) : Bundle(Qol, off));
			both.push_back(uiFirst ? Bundle(Qol, off) : Bundle(Ui));
			Game g(std::move(both));
			See({Qol, 10, 8, Rule::StockInventoryOnly});
			Check(Find(Qol)->keys.count("toggle_charm_inventory") == 0, "off: no hotkey");
		}
	}
}
void Alone() {
	Case = "QoL alone";
	{
		Game g({Bundle(Qol)});
		See({Qol, 10, 4, Rule::PlayerPageOnly});
		Check(Has(State(), "page held by the QoL Bundle, 10x4") && Has(State(), "not connected"), "skcharm state: " + State());
	}
	Case = "UI alone, two charms";
	{
		World w;
		w.items = {{11, 1, "cm1", Itm::Quality::Magic, 0, Itm::ItemContainer::CustomPage}, {12, 2, "cm3", Itm::Quality::Magic, 0, Itm::ItemContainer::CustomPage}};
		Game g({Bundle(Ui)}, nullptr, std::move(w));
		See({Ui, 10, 12, Rule::PlayerPageOnly});
		for (const auto call : Find(Ui)->level) call(&Find(Ui)->context, nullptr, nullptr);
		RunUi();
		Check(W.chat.size() == 1 && W.chat[0] == "Your 2 charms are safe. Install the Skorbis QoL Bundle to see them.", "the line in the chat");
	}
}
// one step of the loader refused: once (the second try works) or always
void Refusals() {
	for (const char* step : {"register", "size", "items", "charms"}) {
		const std::string s = step;
		for (const bool uiFirst : {false, true}) {
			const std::string order = uiFirst ? ", UI first" : ", QoL first";
			const auto start = [&](std::map<std::string, int> ui, std::map<std::string, int> qol) {
				std::vector<Plug> both;
				both.push_back(uiFirst ? Bundle(Ui, {}, ui) : Bundle(Qol, Default, qol));
				both.push_back(uiFirst ? Bundle(Qol, Default, qol) : Bundle(Ui, {}, ui));
				return both;
			};
			Case = s + " refused once to QoL" + order;
			{ Game g(start({}, {{s, 1}})); See({Qol, 10, 4, Rule::PlayerPageOnly}); }
			Case = s + " always refused to QoL" + order;
			{
				Game g(start({}, {{s, -1}}));
				// UI first: it takes the page back outside of its own load, and the loader takes a rule for charms only during the load
				See({Ui, 10, 12, uiFirst ? Rule::StockInventoryOnly : Rule::PlayerPageOnly});
				Check(Note() == "Off - see the log. Your charms are safe", "the note: " + Note());
				Check(Has(State(), "page held by the UI Bundle"), "skcharm state: " + State());
				Check(Find(Qol)->bound.empty() && Find(Qol)->keys.empty() == false, "no window; the keys of the other features are there");
			}
			Case = s + " always refused to UI" + order;
			{ Game g(start({{s, -1}}, {})); See({Qol, 10, 4, Rule::PlayerPageOnly}); }
			Case = s + " refused to both, UI's the first two times" + order;
			if (!uiFirst || s != "register") {   // UI first and no page at all for it: QoL's failure then leaves the end of loading to UI
				Game g(start({{s, 2}}, {{s, -1}}));
				Check(W.owner != nullptr && W.sized, "somebody has the page");
			} else {
				Game g(start({{s, 2}}, {{s, -1}}));
				Check(W.owner == Find(Ui) && W.sized, "UI has the page in the end");
			}
		}
	}
	for (const char* step : {"panel", "bind"}) {
		Case = std::string(step) + " refused: no window, the page stays";
		Game g({Bundle(Qol, Default, {{step, -1}}), Bundle(Ui)});
		See({Qol, 10, 4, Rule::PlayerPageOnly});
		Check(Note() == "Off - see the log. Your charms are safe", "the note: " + Note());
		Check(Has(Find(Qol)->log, "Charm Inventory: off - "), "the log says why");
	}
	Case = "no service for the clicks on the button";
	{
		Game g({Bundle(Qol, Default, {{"events", -1}}), Bundle(Ui)});
		See({Qol, 10, 4, Rule::PlayerPageOnly});
		Check(Has(Find(Qol)->log, "Charm Inventory button: off - this D2RLoader lacks a service it needs."), "the log names the button");
		Check(Has(Console(Find(Qol), "skqol", "status"), "button off - this D2RLoader lacks a service it needs"), "skqol status too");
	}
	Case = "no controller tab";
	{ Game g({Bundle(Qol, Default, {{"route", -1}}), Bundle(Ui)}); See({Qol, 10, 4, Rule::PlayerPageOnly}); Check(Find(Qol)->bound.size() == 2 && Find(Qol)->panels.size() >= 1 && Note().empty(), "the window is there all the same"); }
	Case = "the loader does not take the page back from UI";
	{
		Game g({Bundle(Ui, {}, {{"unregister", -1}}), Bundle(Qol, Default)});
		See({Ui, 10, 12, Rule::PlayerPageOnly});
		Check(Note() == "Off: UI Bundle holds them, see the log", "the note: " + Note());
		Check(W.conflicts == 0, "QoL did not even ask for it");
	}
}
// The loader can not finish QoL's load after it succeeded: its unload runs, everything it registered is gone.
void LoadTakenBack() {
	Case = "QoL's load taken back, QoL first";
	{ Game g({Bundle(Qol, Default), Bundle(Ui)}, Qol); See({Ui, 10, 12, Rule::PlayerPageOnly}); }
	Case = "QoL's load taken back, UI first";
	{ Game g({Bundle(Ui), Bundle(Qol, Default)}, Qol); See({Ui, 10, 12, Rule::StockInventoryOnly}); }
	Case = "UI's load taken back";
	{ Game g({Bundle(Ui), Bundle(Qol, Default)}, Ui); See({Qol, 10, 4, Rule::PlayerPageOnly}); }
	Case = "QoL leaves while the game runs";
	{
		Game g({Bundle(Qol, Default), Bundle(Ui)});
		Unload(Find(Qol), Pc::PluginState::Failed);
		Check(W.functionsTaken == 1, "the functions are taken back before the DLL goes");
		// the UI Bundle asks in its report: nobody of the DLL that is gone may be called
		for (const auto call : Find(Ui)->level) call(&Find(Ui)->context, nullptr, nullptr);
		RunUi();
	}
}
auto One(const char* line) -> bool {   // exactly this line for the player since the last look
	RunUi();
	const auto said = std::exchange(W.chat, {});
	return said.size() == 1 && said[0] == line;
}
auto Tip(D2RL::ItemHandle item) -> std::string {   // what we write into its tooltip
	char text[512] {};
	D2RL::SharedEvents::ItemTooltipEvent e {};
	e.structSize = sizeof(e); e.item = item; e.text = text; e.capacity = sizeof(text);
	for (const auto call : Tips) call(&Find(Qol)->context, &e, nullptr);
	return text;
}
auto Click(Itm::ItemContainer from, D2RL::ItemHandle item, bool alt = true) -> bool {   // Ctrl (+ Alt) + left click; true = somebody took it
	Act::ItemInteractionEvent e {};
	e.structSize = sizeof(e); e.player = Player; e.item = item; e.action = Act::Action::Activate; e.container = from;
	e.modifiers = Act::ModifierBit(Act::Modifier::Control) | (alt ? Act::ModifierBit(Act::Modifier::Alt) : 0U);
	Plug* q = Find(Qol);
	for (const auto call : q->clicks) if (call(&q->context, &e, nullptr) == Act::Decision::Consume) { RunGame(); return true; }
	RunGame();
	return false;
}
template <class T> auto TableOf(const char* name) -> const T* { for (const Service& s : Find(Qol)->services) if (s.name == name) return static_cast<const T*>(s.table); return nullptr; }
auto Bag3() -> World {   // a charm on the page, one in the inventory, a unique twin of one on the page, a ring
	World w;
	w.items = {{11, 1, "cm1", Itm::Quality::Magic, 0, Itm::ItemContainer::CustomPage}, {12, 2, "cm1", Itm::Quality::Unique, 381, Itm::ItemContainer::CustomPage},
		{21, 3, "cm3", Itm::Quality::Magic, 0, Itm::ItemContainer::Inventory}, {22, 4, "cm1", Itm::Quality::Unique, 381, Itm::ItemContainer::Inventory}, {23, 5, "rin", Itm::Quality::Magic, 0, Itm::ItemContainer::Inventory},
		{24, 6, "cm2", Itm::Quality::Unique, 400, Itm::ItemContainer::Inventory}};
	return w;
}
auto NewCharacter() -> int {
	Life::CharacterCreatedEvent e {};
	e.structSize = sizeof(e); e.player = Player; e.level = 1;
	Plug* q = Find(Qol);
	const int before = W.made;
	for (const auto call : q->created) call(&q->context, &e, nullptr);
	return W.made - before;
}
void Moves() {
	using Reason   = Inv::ItemPlacementReason;
	using Decision = Inv::ItemPolicyDecision;
	Case = "moves, the size is known";
	{
		Game g({Bundle(Qol, std::string(Default) + "[charm_inventory]\nstart_items = true\nstart_item_list = \"cm1,cm2\"\n"), Bundle(Ui)}, nullptr, Bag3());
		Check(Admits(true, Reason::LocalMove) == Decision::Allow && Admits(false, Reason::LocalMove) == Decision::Reject && Admits(false, Reason::SavedItemRestore) == Decision::RemoveOnly, "the policy: charms yes, a ring no, a ring in the save can only leave");
		Check(Has(Tip(21), "Ctrl + Left Click to Move to Charm Inventory") && Has(Tip(11), "Ctrl + Left Click to Move to Inventory"), "with the mouse the tooltips name the clicks: " + Tip(21) + ", " + Tip(11));
		W.pad = true;
		Check(Tip(21).empty() && Tip(11).empty(), "with a controller they do not: " + Tip(21) + Tip(11));
		Check(Has(Tip(22), "Already one"), "that a unique charm is there already is said all the same: " + Tip(22));
		W.pad = false;
		W.cursor = 22;
		Check(Admits(true, Reason::LocalMove) == Decision::Reject, "the policy: no second one of a unique charm from the hand");
		W.cursor = 24;
		Check(Admits(true, Reason::LocalMove) == Decision::Allow, "the policy: another unique charm");
		W.cursor = D2RL::InvalidItemHandle;
		Check(Click(Itm::ItemContainer::Inventory, 21) && Charms(Itm::ItemContainer::CustomPage) == 3, "Ctrl + Alt + click puts a charm in");
		(void)Click(Itm::ItemContainer::Inventory, 22);
		Check(Charms(Itm::ItemContainer::CustomPage) == 3, "not the twin");
		Check(!Click(Itm::ItemContainer::Inventory, 23), "not the ring");
		Check(Click(Itm::ItemContainer::CustomPage, 11) && Charms(Itm::ItemContainer::CustomPage) == 2, "and takes one out");
		Check(W.items.size() == 6 && W.moves == 2, "six items as before, two moves");
		Check(NewCharacter() == 2, "start items of a new character");
		const auto* t = TableOf<SkCharms::Table>(SkCharms::ServiceName);
		SkCharms::Page page {sizeof(SkCharms::Page), 0, 0, 0, 0, 0};
		Check(t != nullptr && t->readPage(1, &page) && (page.flags & SkCharms::PageCounts) != 0 && (page.flags & SkCharms::InventoryCounts) == 0, "service: page charms work, those in the inventory do not");
	}
	Case = "moves, the size is not known (settings file not readable)";
	for (const bool uiFirst : {false, true}) {
		std::vector<Plug> both;
		both.push_back(uiFirst ? Bundle(Ui) : Bundle(Qol, "<unreadable>"));
		both.push_back(uiFirst ? Bundle(Qol, "<unreadable>") : Bundle(Ui));
		Game g(std::move(both), nullptr, Bag3());
		See({Qol, 10, 12, Rule::PlayerPageOnly});
		Check(Find(Qol)->configWrites == 0 && fs::is_directory(Temp / "config" / "skorbis-qol-bundle.toml"), "nothing is written");
		Check(Note() == "Choose the size. Only taking out works", "the note: " + Note());
		W.cursor = 24;
		for (const Reason why : {Reason::LocalMove, Reason::Unknown}) Check(Admits(true, why) == Decision::Reject, "the policy: no charm goes in");
		Check(Admits(true, Reason::SavedItemRestore) == Decision::Allow && Admits(false, Reason::SavedItemRestore) == Decision::RemoveOnly, "the policy: what is in the save stays");
		W.cursor = D2RL::InvalidItemHandle;
		Check(Click(Itm::ItemContainer::Inventory, 21) && Charms(Itm::ItemContainer::CustomPage) == 2, "Ctrl + Alt + click puts nothing in, and the game does not get it");
		Check(One("The size of the Charm Inventory is not known. You can only take charms out."), "one line says why");
		Check(Click(Itm::ItemContainer::Inventory, 21, false) && Charms(Itm::ItemContainer::CustomPage) == 2 && One("The size of the Charm Inventory is not known. You can only take charms out."), "Ctrl + click with the window open: the same");
		Check(!Click(Itm::ItemContainer::Inventory, 23, false) && !Click(Itm::ItemContainer::Inventory, 23), "a ring is the game's");
		W.closed = true;
		Check(!Click(Itm::ItemContainer::Inventory, 21, false), "Ctrl + click with the window closed is the game's, as ever");
		W.closed = false;
		Check(Tip(21).empty() && Tip(11).empty(), "no click in the tooltip: " + Tip(21) + Tip(11));
		Check(Click(Itm::ItemContainer::CustomPage, 11) && Charms(Itm::ItemContainer::CustomPage) == 1, "but takes one out");
		Check(W.refusedMoves == 0, "and the loader was not even asked for a move in");
		Check(NewCharacter() == 0, "no start items");
		const auto* t = TableOf<SkCharms::Table>(SkCharms::ServiceName);
		SkCharms::Page page {sizeof(SkCharms::Page), 0, 0, 0, 0, 0};
		Check(t != nullptr && t->readPage(1, &page) && (page.flags & SkCharms::PageUsable) == 0, "service: not usable, the Armory leaves it alone");
		Itm::ItemPlace place {};
		place.structSize = Itm::ItemPlaceSize; place.owner = 1; place.container = Itm::ItemContainer::CustomPage;
		SkCharms::MoveResult r {sizeof(SkCharms::MoveResult), 0, 0, 0};
		Check(t != nullptr && !t->moveItem(1, 1, &place, &r) && r.started == 0 && r.result == static_cast<std::uint32_t>(Itm::Result::PolicyRejected), "service: no move in, refused before the loader is asked");
		Check(W.items.size() == 6, "six items as before");
	}
}
// A click of ours that can not move the charm never goes on to the game: there it can be "Drop".
void NotMoved() {
	Case = "a guest in a TCP/IP game";
	{
		World w = Bag3();
		w.guest = w.closed = true;
		Game g({Bundle(Qol, Default), Bundle(Ui)}, nullptr, std::move(w));
		for (const auto& [from, item] : {std::pair {Itm::ItemContainer::Inventory, 21}, std::pair {Itm::ItemContainer::CustomPage, 11}})
			Check(Click(from, static_cast<D2RL::ItemHandle>(item)) && One("As a guest you can not move charms this way."), "the click is taken, one line says why");
		Check(!Click(Itm::ItemContainer::Inventory, 23), "a ring is the game's");
		Check(W.moves == 0 && Charms(Itm::ItemContainer::CustomPage) == 2 && W.items.size() == 6, "nothing moved");
		Check(Tip(21).empty() && Tip(11).empty(), "the tooltip does not name the click: " + Tip(21) + Tip(11));
		Check(Has(Tip(22), "Already one"), "but still says that there is one already");
		W.guest = false;
		Check(Has(Tip(21), "Ctrl + Alt + Left Click to Move to Charm Inventory") && Has(Tip(11), "Move to Inventory"), "in his own game it does: " + Tip(21));
	}
	Case = "the game thread takes no work";
	{
		World w = Bag3();
		w.noQueue = true;
		Game g({Bundle(Qol, Default), Bundle(Ui)}, nullptr, std::move(w));
		Check(Click(Itm::ItemContainer::Inventory, 21) && One("The charm was not moved. Try it again.") && W.moves == 0, "the click is taken, one line says why");
		W.noQueue = false;
		Check(Click(Itm::ItemContainer::Inventory, 21) && W.moves == 1 && W.chat.empty(), "the next one works, without a line");
	}
}
// the copy of our file, for a player without the Safeguards Bundle
void Copies() {
	const auto start = [](bool folder, bool keep) { World w; w.modFolder = folder; w.keepFiles = keep; return w; };
	const std::string mine = "[charm_inventory]\nenabled = true\nsize = \"triple\"\n[perfect]\nenabled = true\n";
	Case = "copy of the settings";
	{ Game g({Bundle(Qol)}, nullptr, start(false, false)); }
	Check(fs::is_empty(Temp / "saved"), "no folder of the mod: none is made");
	{ Game g({Bundle(Qol)}, nullptr, start(true, true)); }
	Check(!TextOf(CopyOf(Qol)).empty() && TextOf(CopyOf(Qol)) == TextOf(FileOf(Qol)), "the next start makes the copy, although nothing is written");
	{ Game g({Bundle(Qol, mine)}, nullptr, start(true, false)); See({Qol, 10, 12, Rule::PlayerPageOnly}); }
	Check(TextOf(CopyOf(Qol)) == mine, "a file changed by hand is copied at the next start");
	fs::remove(FileOf(Qol));   // a D2RMM Install
	{ Game g({Bundle(Qol)}, nullptr, start(true, true)); See({Qol, 10, 12, Rule::PlayerPageOnly}); Check(Note().empty(), "after an Install the size is there again: " + Note()); }
	Case = "wiped by an Install, no Safeguards Bundle: every setting comes back";
	const std::string more = "# mine\n[map_signs]\nshrines_wells = \"names\"\ndistance = 30\n\n" + mine;
	Put(CopyOf(Qol), more);
	fs::remove(FileOf(Qol));
	{ Game g({Bundle(Qol)}, nullptr, start(true, true)); See({Qol, 10, 12, Rule::PlayerPageOnly}); }
	Check(TextOf(FileOf(Qol)) == more, "the file is the whole copy");
	Check(TextOf(CopyOf(Qol)) == more, "the copy is still the good one, not the defaults");
	Case = "a broken file never gets over its copy";
	Put(CopyOf(Qol), mine);
	Put(FileOf(Qol), "");
	{ Game g({Bundle(Qol)}, nullptr, start(true, true)); See({Qol, 10, 12, Rule::PlayerPageOnly}); Check(Note().empty(), "the size comes from the copy: " + Note()); }
	fs::remove(CopyOf(Qol));
	Put(FileOf(Qol), "");
	{ Game g({Bundle(Qol)}, nullptr, start(true, true)); See({Qol, 10, 12, Rule::PlayerPageOnly}); Check(Note() == "Choose the size. Only taking out works", "nobody knows the size: " + Note()); }
	Check(!fs::exists(CopyOf(Qol)), "no copy of a file that does not know it");
}
// Rules that delete spare unique charms only when the player's settings really say so
void NotSure() {
	const std::string off = "[charm_inventory]\nenabled = false\nsize = \"half\"\n", both = "[charm_inventory]\nallow_inventory_charms = true\nsize = \"half\"\n";
	for (const std::string& ui : {off, both}) {
		Case = "QoL's file not readable, the old settings of the UI Bundle say " + std::string(ui == off ? "off" : "both");
		{ Game g({Bundle(Qol, "<unreadable>"), Bundle(Ui, ui)}); See({Qol, 10, 12, Rule::PlayerPageOnly}); if (ui == off) Check(Note() == "Off. Choose the size, it is not known now", "the note: " + Note()); }
		Case = "UI holds, QoL's file not readable, the UI Bundle's old settings say " + std::string(ui == off ? "off" : "both");
		for (const std::string& text : {std::string("<unreadable>"), std::string("\n"), std::string(300, '\0')}) {
			World w;
			w.keepFiles = true;
			std::error_code ec;
			fs::remove_all(Temp / "config", ec); fs::remove_all(Temp / "saved", ec);
			if (text == "<unreadable>") fs::create_directories(FileOf(Qol)); else Put(FileOf(Qol), text);
			Game g({Bundle(Ui, ui)}, nullptr, std::move(w));
			See({Ui, 10, 12, Rule::PlayerPageOnly});
		}
		Case = "UI holds, QoL's file wiped, its copy is there, the UI Bundle's old settings say " + std::string(ui == off ? "off" : "both");
		{
			World w;
			w.modFolder = w.keepFiles = true;
			std::error_code ec;
			fs::remove_all(Temp / "config", ec);
			Put(CopyOf(Qol), Default);
			Game g({Bundle(Ui, ui)}, nullptr, std::move(w));
			See({Ui, 10, 12, Rule::PlayerPageOnly});
		}
		Case = "UI holds, nothing of the QoL Bundle anywhere: its own old settings";
		{ Game g({Bundle(Ui, ui)}); See({Ui, 10, 12, ui == off ? Rule::StockInventoryOnly : Rule::StockInventoryAndPlayerPage}); }
	}
	Case = "nobody has the page";
	{ Game g({Bundle(Qol, Default, {{"register", -1}})}); Check(W.owner == nullptr && Note() == "Off - see the log", "the note does not say that the charms are safe: " + Note()); }
}
// the settings that came from the UI Bundle, with files
void Settings() {
	const std::string old = "[charm_inventory]\nenabled = true\nsize = \"triple\"\nallow_inventory_charms = true\n";
	for (const bool uiFirst : {false, true}) {
		const auto start = [&](const std::string& ui, const std::string& qol) {
			std::vector<Plug> both;
			both.push_back(uiFirst ? Bundle(Ui, ui) : Bundle(Qol, qol));
			both.push_back(uiFirst ? Bundle(Qol, qol) : Bundle(Ui, ui));
			return both;
		};
		Case = "no file yet, the UI Bundle's says 10 x 12";
		{
			Game g(start(old, ""));
			See({Qol, 10, 12, Rule::StockInventoryAndPlayerPage});
			std::ifstream     file(Temp / "config" / "skorbis-qol-bundle.toml", std::ios::binary);
			const std::string text {std::istreambuf_iterator<char>(file), {}};
			Check(Has(text, "size = \"triple\"") && Has(text, "allow_inventory_charms = true"), "they stand in our new file");
			Check(Note().empty(), "no note: " + Note());
		}
		Case = "a file of an older QoL Bundle, it can not be written";
		{
			auto two = start(old, "[bundle]\nenabled = true\n[lock]\nenabled = true\n");
			for (Plug& p : two) if (p.id == Qol) p.refuse["write"] = -1;
			Game g(std::move(two));
			See({Qol, 10, 12, Rule::StockInventoryAndPlayerPage});
			Check(Find(Qol)->configWrites == 1, "it tried once");
		}
		Case = "our own file wins";
		{ Game g(start(old, "[charm_inventory]\nsize = \"six\"\n[perfect]\nenabled = true\n")); See({Qol, 6, 6, Rule::PlayerPageOnly}); Check(Find(Qol)->configWrites == 0, "nothing to write"); }
	}
}
// both bundles with all their modules: a loader that has every service, and refuses nearly everything
void Whole() {
	for (const bool uiFirst : {false, true}) {
		Case = uiFirst ? "all modules, UI first" : "all modules, QoL first";
		std::vector<Plug> both;
		both.push_back(uiFirst ? Bundle(Ui) : Bundle(Qol, Default));
		both.push_back(uiFirst ? Bundle(Qol, Default) : Bundle(Ui));
		for (Plug& p : both) p.full = true;
		Game g(std::move(both), nullptr, Bag3());
		See({Qol, 10, 4, Rule::PlayerPageOnly});
		Check(Has(State(), "UI Bundle connected") && Has(State(), "on the page: 2 charms"), "skcharm state: " + State());
		std::string ui = Console(Find(Ui), "skui", "");
		Check(Has(ui, "held by the QoL Bundle | QoL Bundle connected") && Has(ui, "on the page: 2 charms"), "skui: " + ui);
		Unload(Find(Qol), Pc::PluginState::Failed);
		ui = Console(Find(Ui), "skui", "");
		Check(Has(ui, "QoL Bundle not there"), "skui when the QoL Bundle has left: " + ui);
	}
}
void Button() {
	Case = "the button in the slots";
	for (const bool off : {false, true}) {
		World w; w.slots = true;
		Game g({Bundle(Qol, off ? "[charm_inventory]\nenabled = false\nsize = \"default\"\n[perfect]\nenabled = true\n" : Default), Bundle(Ui)}, nullptr, std::move(w));
		Check(std::count(W.buttons.begin(), W.buttons.end(), "ui.charm") == 1, "registered once, on or off");
		bool shown = !off, asked = false;
		for (const auto& [id, now] : W.shown) if (id == "ui.charm") { shown = now; asked = true; }
		Check(asked && shown == !off, off ? "off: it does not show itself" : "on: it shows itself");
	}
}
void OldUi() {   // the DLL of Skorbis Suite 0.1.0, with a Charm Inventory of its own
	const auto old = [](const char* toml) { Plug p = Bundle(Ui, toml); p.dll = OldUiDll; p.full = true; return p; };
	const char* const keys = "[charm_inventory]\nenabled = true\nsize = \"double\"\n";
	Case = "UI Bundle 0.1.0 alone";
	{
		Game g({old(keys)});
		Check(W.owner == Find(Ui) && W.w == 10 && W.h == 8 && W.work == Rule::PlayerPageOnly, "it has the page, 10 x 8");
	}
	Case = "new QoL, then UI Bundle 0.1.0";
	{
		World w; w.slots = true;
		Game g({Bundle(Qol), old(keys)}, nullptr, std::move(w));
		Check(W.owner == Find(Qol) && W.w == 10 && W.h == 8 && W.work == Rule::PlayerPageOnly && W.conflicts == 1, "QoL has the page in the size of the old settings; the old one got one conflict: " + std::to_string(W.conflicts));
		Check(Find(Ui)->bound.empty(), "the old one has no window for the page");
		Check(Find(Qol)->bound.size() == 2 && Note().empty(), "ours has: " + Note());
		Check(W.functionsSet == 0, "nobody to give our functions to");
	}
	Case = "UI Bundle 0.1.0, then new QoL";
	{
		Game g({old(keys), Bundle(Qol)});
		Check(W.owner == Find(Ui) && W.w == 10 && W.h == 8 && W.work == Rule::PlayerPageOnly, "the old one keeps the page");
		Check(Find(Qol)->bound.empty() && Find(Qol)->keys.count("toggle_charm_inventory") == 0, "ours has no window and no key");
		Check(Note() == "Off: update the Skorbis UI Bundle", "the note: " + Note());
		Check(Find(Ui)->commands.count("skcharm") == 1, "the command is the old one's");
	}
}

// The two DLLs for the tester (fail_plugin.cpp): a QoL Bundle that fails at once, and one that fails after it took the page.
fs::path FailAtOnce, FailAfterPage;
void FailDlls() {
	for (const bool after : {false, true}) for (const bool uiFirst : {false, true}) {
		Case = std::string(after ? "test DLL that fails after it took the page" : "test DLL that fails at once") + (uiFirst ? ", UI first" : ", QoL first");
		Plug bad = Bundle(Qol, Default);
		bad.dll   = after ? FailAfterPage : FailAtOnce;
		bad.fails = true;
		std::vector<Plug> two;
		two.push_back(uiFirst ? Bundle(Ui) : bad);
		two.push_back(uiFirst ? bad : Bundle(Ui));
		Game g(std::move(two));
		// UI first and the page was given away: it comes back late, with the game's rule
		See({Ui, 10, 12, after && uiFirst ? Rule::StockInventoryOnly : Rule::PlayerPageOnly});
		const std::string& log = Find(Qol)->log;
		Check(Has(log, "TEST DLL") && Has(log, "it has the page, 10 x 12") == after, "its log says what it did: " + log);
		Check(Has(Find(Ui)->log, "given to the QoL Bundle") == (after && uiFirst), "the UI Bundle's log: " + Find(Ui)->log);
	}
}

// ---- one tab with a controller ----------------------------------------------------------------------------------------------------------------------------------
void Pass(int ms) {   // time goes by, ten ms a picture
	for (int t = 0; t < ms; t += 10) {
		M.clock += 10;
		if (M.dropAt != 0 && M.clock >= M.dropAt) { M.dropAt = 0; if (M.ours) { M.ours = false; Tell(Pan::UiChange::PanelClosed); } }
		if (M.backAt != 0 && M.clock >= M.backAt) { M.backAt = 0; Tell(Pan::UiChange::PanelOpened); }
		for (auto& [plug, call] : std::exchange(W.ui, {})) call();
		std::vector<Menu::Later> due;
		std::erase_if(M.later, [&](const Menu::Later& one) { if (one.at > M.clock) return false; due.push_back(one); return true; });
		for (const auto& one : due) one.call();
	}
}
void Go(Tab to) {   // LB / RB, the buttons of the pad, B = None
	if (M.ours && to != M.tab && !M.stays) M.ours = false;
	const bool left = M.tab == Tab::Inventory;
	M.tab = to;
	if (left || Middle()) M.x = GamesPlace();
	Tell(to == Tab::None ? Pan::UiChange::PanelClosed : Pan::UiChange::PanelOpened);
}
void Awake(bool stays = false) { W.chat.clear(); M.on = true; M.stays = stays; }
auto Marker() -> bool { return fs::exists(Temp / "config" / "skorbis-charm-one-tab.txt"); }
auto LogOf() -> const std::string& { return Find(Qol)->log; }
auto KeyLine() -> std::string {   // the key is pressed; what the player reads
	Plug* q = Find(Qol);
	W.chat.clear();
	const D2RL::Input::ActionEvent e {.kind = D2RL::Input::ActionEventKind::Pressed};
	Check(q->keys.at("toggle_charm_inventory")(&q->context, &e, nullptr) == D2RL::Input::ActionResult::Handled, "the key is ours");
	Pass(50);
	return W.chat.empty() ? "" : W.chat.back();
}
void Places(const char* when) {   // the inventory and the plate as they must be
	const bool beside = M.tab == Tab::Inventory && M.ours;
	const std::string at = std::string(when) + ": tab " + std::to_string(static_cast<int>(M.tab)) + ", inventory seen at " + std::to_string(SeenAt()) + ", plate at " + std::to_string(M.plateAt);
	if (WithBag()) Check(SeenAt() == (Middle() && !beside ? -704.0F : -8.0F), at);
	if (!beside) Check(M.x == GamesPlace(), "the game's own place, " + at);
	Check((M.plateAt == 0) == beside && (beside || M.plateAt == -6000), at);
}
constexpr const char* OneTabOn = "[charm_inventory]\nenabled = true\nsize = \"default\"\ncontroller_one_tab = true\n[perfect]\nenabled = true\n";
void OneTabWorks() {
	for (const bool stays : {false, true}) for (const bool adds : {false, true}) {
		Case = std::string("one tab") + (stays ? ", our window lies on when the tab is left" : "") + (adds ? ", the game adds the way to the middle" : "");
		Game g({Bundle(Qol, OneTabOn), Bundle(Ui)});
		See({Qol, 10, 4, Rule::PlayerPageOnly});
		Check(M.routes == 0, "no tab of our own");
		Awake(stays); M.adds = adds; M.x = GamesPlace();
		Check(Has(State(), "with a controller: one tab |"), "skcharm state: " + State());
		Go(Tab::Inventory); Pass(3000); Places("after it");
		Check(M.ours && M.opens == 1 && !M.mouse, "it is open beside the inventory, opened once: " + std::to_string(M.opens));
		Check(Has(LogOf(), "openPanel answered 0") && Has(LogOf(), "half a second later") && Has(State(), "one tab, OPEN"), "the log and the state");
		Go(Tab::SkillTree); Pass(300); Places("after it");
		Check(!M.ours, "RB: closed with the tab");
		Go(Tab::Inventory); Pass(700); Places("after it");
		Check(M.ours && M.opens == 2, "back by LB: open again, once");
		Go(Tab::None); Pass(300); Go(Tab::Stash); Pass(700); Places("the stash after the tab");
		Go(Tab::None); Pass(300); Go(Tab::Inventory); Pass(700); --M.opens;
		Go(Tab::Armory); Pass(300); Places("after it");
		Check(!M.ours, "the Armory's tab: closed");
		Pass(2000);
		Check(M.opens == 2, "and it does not come there");
		Go(Tab::Inventory); Pass(700); Places("after it");
		Check(M.ours && M.opens == 3, "back from the Armory");
		Go(Tab::None); Pass(1000); Places("after it");
		Check(!M.ours && M.opens == 3, "B: all closed");
		Go(Tab::Inventory); Pass(700); Places("after it");
		M.ours = false; Tell(Pan::UiChange::PanelClosed); Pass(2000); Places("closed by itself");   // young, so it counts as one bad opening, no more
		Check(M.opens == 4 && !Has(LogOf(), "given up"), "once for each opening");
		Go(Tab::None); Pass(700); Go(Tab::Inventory); Pass(1500); Places("after it");
		Check(M.ours && M.opens == 5 && !Marker() && W.chat.empty(), "the next opening is a new one, no word to the player");
		M.controller = false; Pass(300); Places("with the mouse");
		Check(!M.ours, "from the controller to the mouse: closed, also without a word of the loader");
		M.controller = true; Go(Tab::None); Pass(700); Go(Tab::Inventory); Pass(1500); Places("after it");
		Check(M.ours && M.opens == 6, "with the controller again");
		M.inGame = false; M.tab = Tab::None; if (!stays) M.ours = false;
		Tell(Pan::UiChange::PanelClosed); Pass(1000);
		Check(!M.ours, "Save and Exit while it is open");
		M.inGame = true; Pass(100); Go(Tab::Inventory); Pass(1500); Places("after it");
		Check(M.ours && M.opens == 7, "the next game");
		Check(M.stockClosed == 0, "the inventory was never closed by us");
	}
	Case = "quickly through the tabs";
	{
		Game g({Bundle(Qol, OneTabOn), Bundle(Ui)});
		Awake();
		for (int i = 0; i < 6; ++i) { Go(Tab::Inventory); Pass(400); Go(i % 2 == 0 ? Tab::Armory : Tab::SkillTree); Pass(250); Places("the neighbour"); }
		Go(Tab::Inventory); Pass(1500); Places("at last");
		Check(M.ours && M.opens == 7, "the charms are there after six quick visits: " + std::to_string(M.opens));
		Check(KeyLine() == "The Charm Inventory is open already." && !M.mouse, "the key does not send the player where he is");
		Go(Tab::None); Pass(700); Go(Tab::Inventory); Pass(1500); Places("a new menu");
		Check(M.ours && !Marker(), "and in the next menu");
	}
	Case = "other windows";
	Game g({Bundle(Qol, OneTabOn), Bundle(Ui)});
	Awake();
	for (const Tab one : {Tab::Character, Tab::SkillTree, Tab::Armory, Tab::Mercenary, Tab::Stash}) { Go(one); Pass(1500); Places("other"); Go(Tab::None); Pass(500); }
	Check(M.moves == 0, "nothing is moved for them");
	Go(Tab::Inventory); Pass(30); Go(Tab::Stash); Pass(1500); Places("the stash right after the inventory"); Go(Tab::None); Pass(500);   // the inventory a moment before the stash
	M.controller = false; Go(Tab::Inventory); Pass(1500); Go(Tab::None); Pass(500);
	Check(M.opens == 0 && M.plateAt != 0, "nothing opens there and nothing is moved: " + std::to_string(M.opens));
}
void OneTabFails() {
	struct How { const char* name; std::function<void()> set; int opens; int menus; };
	const std::vector<How> all {
		{"openPanel refused", [] { M.answer = PR::Busy; }, 2, 2},
		{"the game closes it at once", [] { M.drops = 40; }, 2, 2},
		{"the game closes it after 0.8 s", [] { M.drops = 800; }, 2, 2},
		{"the frame goes", [] { M.noFrame = true; }, 1, 1},
		{"the row of tabs goes", [] { M.noRow = true; }, 1, 1},
		{"the inventory stays in the middle", [] { M.middle = true; }, 1, 1},
		{"the data mod has no plate", [] { M.noPlate = true; }, 1, 1},
	};
	for (const How& how : all) {
		Case = std::string("fails: ") + how.name;
		const auto kept = [] { World w; w.keepFiles = true; return w; };   // the next start
		{
			Game g({Bundle(Qol, OneTabOn), Bundle(Ui)});
			Awake(); how.set();
			for (int i = 0; i < 5; ++i) {
				Go(Tab::Inventory); Pass(3000);
				Check(!M.ours && M.opens == (std::min)(i + 1, how.opens), "once for each opening, then never: " + std::to_string(M.opens));
				if (!M.Gone() && M.tab == Tab::Inventory) Places("given up");
				Go(Tab::None); Pass(1000);
			}
			Check(Marker() && Has(LogOf(), "given up") && W.chat.size() == 1, "it says so, once");
			Check(M.stockClosed == (Has(how.name, "goes") ? 1 : 0), "an inventory without frame or tabs is closed too");
			Check(Has(State(), "no window by itself"), "skcharm state: " + State());
			Check(Has(KeyLine(), "open the Inventory, then press the key") && M.toggles == 0, "the key in the world: a line");
			Go(Tab::Inventory); Pass(200);
			Check(KeyLine().empty() && M.mouse, "the key over the inventory: the window for the mouse, so there is always one");
			Check(KeyLine().empty() && !M.mouse, "and closed again");
		}
		{
			Game g({Bundle(Qol, OneTabOn), Bundle(Ui)}, nullptr, kept());
			Check(M.routes == 1, "the next start has the tab of its own");
			Awake(); Go(Tab::Inventory); Pass(2000);
			Check(M.opens == 0 && Has(State(), "a tab of its own (one tab did not work in an earlier start)"), "and nothing by itself: " + State());
			Check(Has(KeyLine(), "open the tab \"Charm Inventory\"") && M.toggles == 0, "the key names the tab");
		}
		{ Game g({Bundle(Qol, "[charm_inventory]\nenabled = true\nsize = \"10x6\"\ncontroller_one_tab = true\n[perfect]\nenabled = true\n"), Bundle(Ui)}, nullptr, kept()); Check(M.routes == 0 && !Marker(), "another size tries it again"); }
	}
	Case = "a corpse";
	{
		Game g({Bundle(Qol, OneTabOn), Bundle(Ui)});
		Awake(); M.answer = PR::Unsupported;
		for (int i = 0; i < 5; ++i) { Go(Tab::Inventory); Pass(1000); Go(Tab::None); Pass(500); }
		Check(M.opens == 5 && !Marker(), "is no fault of the way");
		M.answer = PR::Success; Go(Tab::Inventory); Pass(1000);
		Check(M.ours, "alive again");
	}
	Case = "one bad opening, then a good one";
	{
		Game g({Bundle(Qol, OneTabOn), Bundle(Ui)});
		Awake();
		for (int i = 0; i < 4; ++i) { M.answer = i % 2 == 0 ? PR::Busy : PR::Success; Go(Tab::Inventory); Pass(1500); Go(Tab::None); Pass(500); }
		Check(M.opens == 4 && !Marker(), "is not given up");
	}
	for (const int flicker : {50, 120, 200, 250}) {
		Case = "the menu closes and opens again when our window comes, " + std::to_string(flicker) + " ms";
		Game g({Bundle(Qol, OneTabOn), Bundle(Ui)});
		Awake(); M.flicker = flicker;
		Go(Tab::Inventory); Pass(20000);
		Check(M.opens >= 1 && M.opens <= 3, "no loop: " + std::to_string(M.opens));
	}
	Case = "only watching";
	{
		Game g({Bundle(Qol, "[charm_inventory]\nenabled = true\nsize = \"default\"\ncontroller_one_tab = \"watch\"\n[perfect]\nenabled = true\n"), Bundle(Ui)});
		Check(M.routes == 0, "no tab");
		Awake(); M.noFrame = true; Go(Tab::Inventory); Pass(5000);
		Check(M.ours && M.opens == 1 && M.closes == 0 && M.stockClosed == 0 && !Marker() && Has(LogOf(), "(only watching)"), "it stays, to be looked at");
		M.noFrame = false; Go(Tab::None); Pass(500); M.answer = PR::Busy; Go(Tab::Inventory); Pass(5000);
		Check(M.opens == 2 && !Marker(), "refused: no loop: " + std::to_string(M.opens));
	}
}
void OwnTab() {   // when the tab of its own must be there
	Case = "controller_one_tab not in the file: on at first";
	{ Game g({Bundle(Qol, Default), Bundle(Ui)}); Check(M.routes == 0 && Has(State(), "one tab"), "one tab: " + State()); }
	Case = "controller_one_tab off";
	{
		Game g({Bundle(Qol, "[charm_inventory]\nenabled = true\nsize = \"default\"\ncontroller_one_tab = false\n[perfect]\nenabled = true\n"), Bundle(Ui)});
		Check(M.routes == 1, "the tab");
		Awake(); Go(Tab::Inventory); Pass(2000);
		Check(M.opens == 0 && Has(State(), "a tab of its own (controller_one_tab is off)"), "nothing by itself: " + State());
	}
	Case = "no listener for the windows";
	M.noListener = true;
	{ Game g({Bundle(Qol, OneTabOn), Bundle(Ui)}); Check(M.routes == 1 && Has(State(), "a tab of its own (the loader did not take the listener"), "the tab: " + State()); }
	M.noListener = false;
	Case = "the size is not known";
	{
		Game g({Bundle(Ui), Bundle(Qol, "<unreadable>")});
		Check(M.routes == 1 && Has(State(), "a tab of its own ("), "the tab: " + State());
		Awake(); Go(Tab::Inventory); Pass(2000);
		Check(M.opens == 0, "nothing by itself");
	}
	Case = "module off";
	{
		Game g({Bundle(Qol, "[charm_inventory]\nenabled = false\n[perfect]\nenabled = true\n"), Bundle(Ui)});
		Awake(); Go(Tab::Inventory); Pass(2000);
		Check(M.routes == 0 && M.opens == 0 && M.toggles == 0 && M.stockClosed == 0, "the game's tab as it is");
	}
	Case = "the key";
	Game g({Bundle(Qol, OneTabOn), Bundle(Ui)});
	Awake();
	Check(KeyLine() == "With a controller: open the Inventory." && M.toggles == 0, "with a controller: only a line");
	Check(!Has(Console(Find(Qol), "skcharm", ""), "could not") && M.toggles == 0, "skcharm too");
	M.controller = false;
	Check(KeyLine().empty() && M.mouse, "with the mouse: the window");
	M.controller = true;
	Check(KeyLine().empty() && !M.mouse, "left open, now with a controller: the key closes it");
}
void OneTabRandom() {   // any buttons in any order, with a game that sometimes does not want our window
	Case = "random";
	unsigned seed = 20261228;
	const auto pick = [&](unsigned n) { seed = seed * 1664525U + 1013904223U; return (seed >> 8U) % n; };
	for (int round = 0; round < 60; ++round) {
		Game g({Bundle(Qol, OneTabOn), Bundle(Ui)});
		Awake(pick(2) == 0); M.adds = pick(2) == 0; M.x = GamesPlace();
		int comes = 0;   // how often the tab Inventory came up
		for (int step = 0; step < 250; ++step) {
			if (round % 3 == 0) { M.drops = pick(12) == 0 ? static_cast<int>(pick(1500)) + 10 : 0; M.answer = pick(15) == 0 ? PR::Busy : PR::Success; }
			const Tab to = static_cast<Tab>(pick(7));
			const bool before = M.controller;
			M.controller = pick(12) != 0;
			if (to == Tab::Inventory && (M.tab != to || (M.controller && !before))) ++comes;
			Go(to);
			Pass(static_cast<int>(pick(140)) * 10 + 10);
			if (pick(10) == 0) { M.controller = true; if (M.tab == Tab::Inventory) ++comes; Tell(Pan::UiChange::ContainerChanged); Pass(400); }
			Check(M.opens <= comes, "never more often than the tab came: " + std::to_string(M.opens) + " of " + std::to_string(comes));
			const bool should = M.tab == Tab::Inventory && M.controller;
			if (!should) { Pass(400); Check(!M.ours, "never without the tab"); }
			M.dropAt = 0; Pass(300); Places("any time");
		}
		Go(Tab::None); Pass(1000); M.drops = 0; M.answer = PR::Success; M.controller = true;
		Go(Tab::Inventory); Pass(1000);
		Check(M.ours != Marker(), "at the end it works, or it was given up");
		Check(M.stockClosed == 0, "the inventory was left alone");
		if (round % 3 != 0) Check(!Marker(), "nothing was wrong, nothing given up");
	}
}

// a crash says where: the case, the DLL and the place in it, and the last lines of the logs
auto WINAPI Crash(EXCEPTION_POINTERS* e) -> LONG {
	HMODULE at = nullptr;
	char    name[MAX_PATH] {};
	(void)GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<const char*>(e->ExceptionRecord->ExceptionAddress), &at);
	if (at != nullptr) (void)GetModuleFileNameA(at, name, MAX_PATH);
	std::printf("\nCRASH 0x%08lX in \"%s\": %s + 0x%llX\n", e->ExceptionRecord->ExceptionCode, Case.c_str(), name,
		static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(e->ExceptionRecord->ExceptionAddress) - reinterpret_cast<std::uintptr_t>(at)));
	for (const auto& p : W.plugs) std::printf("log of %s\n%s", p->id.c_str(), p->log.substr(p->log.size() > 600 ? p->log.size() - 600 : 0).c_str());
	std::fflush(stdout);
	return EXCEPTION_EXECUTE_HANDLER;
}

auto SavedGames() -> fs::path {
	PWSTR    path = nullptr;
	fs::path out;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_SavedGames, 0, nullptr, &path)) && path != nullptr) out = path;
	CoTaskMemFree(path);
	return out;
}

}  // namespace

auto main(int argc, char** argv) -> int {
	std::string fail;
	if (argc > 3 && std::strncmp(argv[argc - 1], "fail=", 5) == 0) fail = argv[--argc] + 5;
	if (argc != 3 && argc != 4) { std::printf("charm_page_both_tests <d2rl-skorbis-ui-bundle.dll> <d2rl-skorbis-qol-bundle.dll> [<the UI Bundle's DLL of Skorbis Suite 0.1.0>]\n"); return 2; }
	SetUnhandledExceptionFilter(Crash);
	const std::string me = "skorbis-charm-both-" + std::to_string(GetCurrentProcessId());
	Temp  = fs::temp_directory_path() / me;
	ModName = me + "-no-such-mod";
	fs::create_directories(Temp / "plugins");
	fs::create_directories(Temp / "old");
	UiDll  = Temp / "plugins" / "d2rl-skorbis-ui-bundle.dll";
	QolDll = Temp / "plugins" / "d2rl-skorbis-qol-bundle.dll";
	fs::copy_file(argv[1], UiDll);
	fs::copy_file(argv[2], QolDll);
	if (argc == 4) fs::copy_file(argv[3], OldUiDll = Temp / "old" / "d2rl-skorbis-ui-bundle.dll");

	if (!fail.empty()) {
		for (const char* one : {"at-once", "after-page"}) {
			fs::create_directories(Temp / one);
			fs::copy_file(fs::path(fail) / one / "d2rl-skorbis-qol-bundle.dll", Temp / one / "d2rl-skorbis-qol-bundle.dll");
		}
		FailAtOnce = Temp / "at-once" / "d2rl-skorbis-qol-bundle.dll"; FailAfterPage = Temp / "after-page" / "d2rl-skorbis-qol-bundle.dll";
	}

	NoGame = VirtualAlloc(nullptr, 256ULL << 20U, MEM_RESERVE | MEM_COMMIT, PAGE_READONLY);

	Bag.s.registerPlayerPage = Register; Bag.s.unregisterPlayerPage = Unregister; Bag.s.getRegistrationInfo = Registration; Bag.s.configurePlayerPage = Configure;
	Bag.s.getPlayerPageConfigurationInfo = ConfigurationInfo; Bag.s.configurePlayerPageItemPolicy = ItemPolicy; Bag.s.configurePlayerPageCharmPolicy = CharmPolicy;
	Bag.s.getLocalPlayer = LocalPlayer; Bag.s.forEachInventoryItem = EachItem; Bag.s.getCursorItem = CursorItem;
	Goods.s.getItemInfo = ItemInfoOf; Goods.s.executeExistingItemTransaction = Transaction; Goods.s.createItem = Create; Goods.s.isItemOfType = OfType; Goods.s.capabilities = 0;
	Comm.s.publishService = Publish; Comm.s.acquireService = Acquire; Comm.s.forEachPlugin = EachPlugin;
	Events.s.registerPluginLoadCompleteListener = OnEnd; Events.s.registerGameplayEventListener = OnGameplay; Events.s.registerCharacterCreatedListener = OnCreated;
	Chat.s.postLocalLine = Say;
	Threads.s.runOnUiThread = OnUi; Threads.s.runOnUiThreadAfter = OnUiLater; Threads.s.runOnGameThread = OnGame;
	Panels.s.registerPanel = AddPanel; Panels.s.unregisterPanel = DropPanel; Panels.s.bindPlayerPageGrid = BindGrid; Panels.s.getPanelInfo = PanelOf; Panels.s.togglePanel = TogglePanel;
	Panels.s.registerChildLayout = AddLayout; Panels.s.registerControllerRoute = AddRoute; Panels.s.registerUiStateListener = OnUiState;
	Panels.s.openPanel = OpenPanel; Panels.s.closePanel = ClosePanel; Panels.s.closeStockPanel = CloseStock; Panels.s.getUiState = UiStateNow;
	Widgets.s.findPanel = FindPanel; Widgets.s.findWidget = FindWidget; Widgets.s.getWidgetState = WidgetState; Widgets.s.getWidgetScreenRect = ScreenRectOf; Widgets.s.releaseHandle = Release;
	Widgets.s.getWidgetRect = LocalRectOf; Widgets.s.setWidgetRect = MoveTo;
	Shared.s.registerUiMessageListener = OnMessage; Shared.s.registerItemTooltipListener = OnTooltip;
	Clicks.s.registerListener = OnClicks; Clicks.s.supportedContainerMask = Act::DefaultContainerMask; Clicks.s.reserved = 0;
	Input.s.registerAction = AddKey;
	Units.s.getSessionInfo = Session; Units.s.toPlayerHandle = ToPlayer; Units.s.toItemHandle = ToItem;
	auto* const cells = reinterpret_cast<std::uintptr_t*>(&Api);   // what is not named below: refused; the ones that would change the game: false
	for (std::size_t i = 1; i < sizeof(Api) / sizeof(std::uintptr_t); ++i) cells[i] = reinterpret_cast<std::uintptr_t>(&No);
	for (void* one : {static_cast<void*>(&Api.patchBytes), static_cast<void*>(&Api.patchFill), static_cast<void*>(&Api.patchWrite), static_cast<void*>(&Api.patchRel32), static_cast<void*>(&Api.installInlineHook)})
		*static_cast<std::uintptr_t*>(one) = reinterpret_cast<std::uintptr_t>(&False);
	Api.apiSize = sizeof(Api);
	Api.logInfo = Api.logWarn = Api.logError = Log;
	Api.ensureConfig = EnsureConfig; Api.readConfig = ReadConfig; Api.writeConfig = WriteConfig; Api.checkExpectedBytes = BytesAre;
	Api.registerConsoleCommand = Command; Api.writeConsoleMessage = ToConsole; Api.queryService = Query;

	struct Part { const char* name; void (*run)(); };
	for (const Part& part : {Part {"both orders", BothOrders}, Part {"alone", Alone}, Part {"refusals", Refusals}, Part {"load taken back", LoadTakenBack}, Part {"moves", Moves}, Part {"not moved", NotMoved}, Part {"copies", Copies}, Part {"not sure", NotSure}, Part {"settings", Settings}, Part {"button", Button}, Part {"one tab", OneTabWorks}, Part {"one tab fails", OneTabFails}, Part {"own tab", OwnTab}, Part {"one tab, random", OneTabRandom}, Part {"all modules", Whole},
			Part {"UI Bundle 0.1.0", argc == 4 ? OldUi : nullptr}, Part {"test DLLs", fail.empty() ? nullptr : FailDlls}}) {
		if (part.run == nullptr) continue;
		const int before = Checks, bad = Faults;
		std::printf("%s ...", part.name);
		std::fflush(stdout);
		part.run();
		std::printf(" %d checks, %d faults\n", Checks - before, Faults - bad);
		std::fflush(stdout);
	}
	Case = "files";
	const fs::path mods = SavedGames() / "Diablo II Resurrected" / "mods";
	std::error_code ec;
	Check(!fs::exists(mods / ModName, ec), "nothing was written under the real Saved Games");
	W = {};
	std::printf("%d checks, %d faults\n", Checks, Faults);
	fs::remove_all(Temp, ec);
	return Faults != 0 ? 1 : 0;
}
