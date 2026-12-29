// Skorbis UI Bundle - modules "Inventory Buttons" ([inventory_slots]) and "Stash Buttons" ([stash_slots]).
//
// 4 general button slots under the character inventory grid (98 x 98 at y 1526, x 126 / 256 / 812 / 942 in inventory art
// space; the gold box x 390..772 between them stays free) and 4 at the bottom of our 16x12 stash (98 x 98 at y 1488, x 116 / 260 /
// 1388 / 1532). Options > Extensions: Slot 1..4 = None / any registered button feature that fits this window; a button picked for a
// second slot, also in the other window, moves there (the old slot becomes None - SkModel::Item::unique). Empty slot = nothing drawn.
// Which button really stands where = Places() (inventory_places.h): the settings file may be written by hand.
//
// The registry is shared: the UI bundle publishes the PluginCommunication service "inventory-slots" (inventory_slots_api.h);
// other plugins register their button there and place their OWN child layout with setWidgetRect. This bundle has no button of its own there.
// "Frames around the buttons", one switch for each window: four pictures in the window's own layout (data mod: SkSlotFrame1..4 on the stash,
// SkInvFrame1..4 in the inventory, below everything a plugin adds), shown behind a button. A frame is 137 wide and the slots of the inventory
// stand 130 apart, so with frames the outer two stand 8 further out. The controller's windows have neither slots nor frames.
// SDK only: PanelService child layout, WidgetService find / setWidgetRect / setWidgetVisible, PluginCommunicationService.
// Console "skslots": assignments, registered buttons, what was placed last.

#include "bundle.h"
#include "first_places.h"
#include "inventory_places.h"
#include "inventory_slots_api.h"
#include "mod_files.h"
#include "settings_model.h"

#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/plugin_communication.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace {

constexpr int WindowCount = 2, PlaceCount = WindowCount * SkInvSlots::SlotCount;   // place = window * 4 + slot - 1; the inventory first
using SkPlaces::Sects;
constexpr const char* NoneValue = "none";
constexpr const auto& SlotKeys = SkPlaces::Keys;
constexpr const char* SlotLabels[SkInvSlots::SlotCount] = {"Slot 1 (left, outer)", "Slot 2 (left, inner)", "Slot 3 (right, inner)", "Slot 4 (right, outer)"};
constexpr std::int32_t SlotX[PlaceCount] = {126, 256, 812, 942, 116, 260, 1388, 1532};
constexpr std::int32_t SlotY = 1526, SlotSize = 98, TallH = 1713, TallDy = 206, OuterDx = 8;   // OuterDx: slot 1 and 4 of the inventory with frames
constexpr std::int32_t StashY = 1488, StashW = 1750, FrameW = 137, FrameDx = 20, FrameAway = -5000;   // the same numbers in the data mod

using Clock = std::chrono::steady_clock;
using WH = D2RL::Widgets::WidgetHandle;
constexpr WH None = D2RL::Widgets::InvalidHandle;
const D2RL::PluginContext*               Ctx     = nullptr;
const D2RL::OverlayService*              Overlay = nullptr;
const D2RL::PanelService*                PanelSvc = nullptr;
const D2RL::PluginCommunicationService*  Comm    = nullptr;
D2RL::Overlay::CallbackHandle            FrameCb = D2RL::Overlay::InvalidCallbackHandle;

// ---- registry -----------------------------------------------------------------------------------------------------
struct Entry { std::string id, name; std::uint32_t windows; int home; bool shown; };   // home = its place until the player picks one, -1 = none
std::mutex          RegLock;
std::deque<Entry>   Registry;               // deque: the option texts keep their address
std::atomic<int>    RegCount {0};
std::atomic<std::uint32_t> RegGen {0};

auto ValidId(const char* id) -> bool {
	if (id == nullptr) return false;
	const std::size_t n = std::strlen(id);
	if (n == 0 || n > 63) return false;
	for (std::size_t i = 0; i < n; ++i) {
		const char c = id[i];
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) return false;
	}
	return true;
}

auto WindowIndex(std::uint32_t window) -> int { return window == SkInvSlots::Inventory ? 0 : window == SkInvSlots::Stash ? 1 : -1; }
auto Fits(const Entry& e, int place) -> bool { return (e.windows & (1u << (place / SkInvSlots::SlotCount))) != 0; }

// again = false: a button that is there already only gets its new name (version 1 of the service)
auto Register(const char* id, const char* name, std::uint32_t windows, int home, bool again) noexcept -> bool {
	if (!ValidId(id) || name == nullptr || name[0] == '\0' || std::strcmp(id, NoneValue) == 0) return false;
	try {
		std::lock_guard<std::mutex> g(RegLock);
		for (auto& e : Registry) if (e.id == id) {
			e.name = name;
			if (again) { e.windows = windows; e.home = home; }
			RegGen.fetch_add(1);
			return true;
		}
		if (Registry.size() >= 16) return false;
		Registry.push_back({id, name, windows, home, true});
		RegCount.store(static_cast<int>(Registry.size()));
		RegGen.fetch_add(1);
		return true;
	} catch (...) { return false; }
}
// version 1: the inventory only. Slot 3 shows the first button another plugin registered, so it is there without a visit to the settings.
auto __cdecl RegisterButton(const char* id, const char* name) noexcept -> bool { return Register(id, name, SkInvSlots::Inventory, 2, false); }

auto __cdecl RegisterButtonFor(const char* id, const char* name, std::uint32_t windows, std::uint32_t homeWindow, int homeSlot) noexcept -> bool {
	const int w = WindowIndex(homeWindow);
	if (windows == 0 || (windows & ~(SkInvSlots::Inventory | SkInvSlots::Stash)) != 0 || homeSlot < 0 || homeSlot > SkInvSlots::SlotCount) return false;
	if (homeSlot > 0 && (w < 0 || (windows & homeWindow) == 0)) return false;
	return Register(id, name, windows, homeSlot > 0 ? w * SkInvSlots::SlotCount + homeSlot - 1 : -1, true);
}

// the button at home in a place (call with RegLock held), nullptr = none
auto HomeOf(int place) -> const Entry* {
	for (const auto& e : Registry) if (e.home == place) return &e;
	return nullptr;
}
auto SlotDefault(int place) noexcept -> const char* {
	std::lock_guard<std::mutex> g(RegLock);
	const Entry* e = HomeOf(place);
	return e != nullptr ? e->id.c_str() : NoneValue;
}

auto WindowOn(int w) noexcept -> bool { return SkorbisBundleOn() && SkorbisCfgBool(Sects[w], "enabled", true); }

auto __cdecl Generation() noexcept -> std::uint32_t {
	return SkorbisCfgGeneration() * 1024u + RegGen.load();
}

// Which button stands in which place, "" = none (inventory_places.h).
using PlaceList = SkPlaces::List;
std::mutex    PlacesLock;
PlaceList     PlacesNow;
std::uint32_t PlacesGen = 0;
bool          PlacesKnown = false;
std::string   PlacesSaid;   // what the log has already
auto FileLines() -> SkPlaces::Lines {
	SkPlaces::Lines lines;
	for (int p = 0; p < PlaceCount; ++p) {
		const std::string id = SkorbisCfg(Sects[p / SkInvSlots::SlotCount], SlotKeys[p % SkInvSlots::SlotCount], "?");   // "?" = the file has no such line
		if (id != "?") lines[static_cast<std::size_t>(p)] = id;
	}
	return lines;
}
auto Places() -> PlaceList {
	std::lock_guard<std::mutex> g(PlacesLock);
	const std::uint32_t gen = Generation();
	if (PlacesKnown && PlacesGen == gen) return PlacesNow;
	const auto lines = FileLines();
	std::vector<SkPlaces::Button> buttons;
	{
		std::lock_guard<std::mutex> r(RegLock);
		for (const auto& e : Registry) buttons.push_back({e.id, e.windows, e.home});
	}
	std::vector<SkPlaces::Wrong> wrong;
	const PlaceList out = SkPlaces::Resolve(lines, buttons, &wrong);
	std::string say;
	for (const auto& w : wrong)
		say += std::string(say.empty() ? "" : "; ") + "[" + Sects[w.place / SkInvSlots::SlotCount] + "] " + SlotKeys[w.place % SkInvSlots::SlotCount] + " = \"" + *lines[static_cast<std::size_t>(w.place)] + "\": this button " + w.why;
	if (say != PlacesSaid && !say.empty() && Ctx != nullptr) Ctx->LogInfo(("Button slots, skorbis-ui-bundle.toml: " + say + " - the slot counts as None.").c_str());
	PlacesSaid  = say;
	PlacesNow   = out;
	PlacesGen   = gen;
	PlacesKnown = true;
	return out;
}

// The first places changed once. A settings file that names slots keeps them, and a button that would lose its place gets a line for a free slot. The
// mark says it is done: from then on "none" is the player's wish. No mark written = tried again with the next change of the slots and at the next start.
// (An older profile is settled by Options > Extensions itself, before it is applied.) UI thread or load.
void SettlePlaces() {
	if (!SkorbisCfgReadable() || SkorbisCfg(SkFirst::MarkSection, SkFirst::MarkKey, "") == SkFirst::Mark) return;
	for (const auto& [place, id] : SkPlaces::Settle(FileLines())) {
		const char* const sect = Sects[place / SkInvSlots::SlotCount], * const key = SlotKeys[place % SkInvSlots::SlotCount];
		if (!SkorbisCfgSet(sect, key, id)) return;
		Ctx->LogInfo((std::string("Button slots: new first places, [") + sect + "] " + key + " = \"" + id + "\" (the slots you picked stay as they are).").c_str());
	}
	(void)SkorbisCfgSet(SkFirst::MarkSection, SkFirst::MarkKey, SkFirst::Mark);
}
void SlotsApplied() noexcept { try { SettlePlaces(); } catch (...) {} }

auto __cdecl SlotIn(const char* id, std::uint32_t window) noexcept -> int {
	const int w = WindowIndex(window);
	if (id == nullptr || id[0] == '\0' || w < 0 || !WindowOn(w)) return 0;
	try {
		const auto places = Places();
		for (int s = 0; s < SkInvSlots::SlotCount; ++s) if (places[static_cast<std::size_t>(w * SkInvSlots::SlotCount + s)] == id) return s + 1;
	} catch (...) {}
	return 0;
}
// version 1: the slot in the inventory; 0 = none / module or bundle off
auto __cdecl SlotOf(const char* id) noexcept -> int { return SlotIn(id, SkInvSlots::Inventory); }

// The inventory has frames only with the pictures of the data mod: with an older one the buttons keep their size and place. Looked up once at the start.
std::atomic_bool InvFrames {true};
auto __cdecl Framed(std::uint32_t window) noexcept -> bool {
	const int w = WindowIndex(window);
	return w >= 0 && (w != 0 || InvFrames.load()) && WindowOn(w) && SkorbisCfgBool(Sects[w], "frames", false);
}

auto __cdecl SlotRectFn(int slot, bool tall, SkInvSlots::SlotRect* rect) noexcept -> bool {
	if (rect == nullptr || slot < 1 || slot > SkInvSlots::SlotCount) return false;
	const std::int32_t out = !Framed(SkInvSlots::Inventory) ? 0 : slot == 1 ? -OuterDx : slot == SkInvSlots::SlotCount ? OuterDx : 0;
	*rect = {SlotX[slot - 1] + out, SlotY - (tall ? 0 : TallDy), SlotSize, SlotSize};
	return true;
}

auto __cdecl SlotRectIn(std::uint32_t window, int slot, std::int32_t panelWidth, std::int32_t panelHeight, SkInvSlots::SlotRect* rect) noexcept -> bool {
	if (window == SkInvSlots::Inventory) return SlotRectFn(slot, panelHeight >= TallH - 2, rect);
	if (window != SkInvSlots::Stash || rect == nullptr || slot < 1 || slot > SkInvSlots::SlotCount || panelWidth < StashW - 2 || panelHeight < TallH - 2) return false;
	*rect = {SlotX[SkInvSlots::SlotCount + slot - 1], StashY, SlotSize, SlotSize};
	return true;
}

auto __cdecl SetShown(const char* id, bool shown) noexcept -> void {
	if (id == nullptr) return;
	std::lock_guard<std::mutex> g(RegLock);
	for (auto& e : Registry) if (e.id == id && e.shown != shown) { e.shown = shown; RegGen.fetch_add(1); }
}

const SkInvSlots::Table Api {sizeof(SkInvSlots::Table), RegisterButton, SlotOf, SlotRectFn, Generation, RegisterButtonFor, SlotIn, SlotRectIn, Framed, SetShown};
bool Published = false;

// ---- the windows ----
constexpr const char* InvPanels[2] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};
std::array<WH, 2> InvH {None, None};
std::atomic<bool> PollQueued {false};
Clock::time_point LastPoll {};
std::mutex LogLock;

// For widgets below a panel only. A panel's handle is one for the whole plugin and other modules keep it (floating_numbers.cpp, mini_views.cpp): never release it.
void Drop(WH& h) {
	if (h != None) (void)widgets->releaseHandle(Ctx, h);
	h = None;
}

// a panel; not there any more = looked up again
auto Visible(const D2RL::PluginContext* c, WH& h) -> bool {
	D2RL::Widgets::State st {};
	const auto r = widgets->getWidgetState(c, h, &st);
	if (r == D2RL::Widgets::Result::StaleHandle) { h = None; return false; }
	return r == D2RL::Widgets::Result::Success && st.visible;
}

// ---- frames behind the buttons, one set for each window that has them ----
struct FrameSet {
	int         window;       // 0 = inventory, 1 = stash
	const char* widget;       // name of the pictures in the data mod, + 1..4
	std::array<WH, SkInvSlots::SlotCount> h {};
	bool        done = false; // placed since the window opened, for gen
	int         gen = -1, tries = 0;
	std::string said = "window not opened yet";   // LogLock
};
constexpr const char* StashPanel = "BankExpansionLayout";
WH StashH = None;
FrameSet StashFrames {.window = 1, .widget = "SkSlotFrame"};
std::array<FrameSet, 2> InvFrameSets {{{.window = 0, .widget = "SkInvFrame"}, {.window = 0, .widget = "SkInvFrame"}}};   // like InvPanels

// the window is closed (or built anew): the frames are placed again when it is there. gone = its widgets are gone too.
void ForgetFrames(FrameSet& f, bool gone) {
	if (gone) for (auto& h : f.h) Drop(h);
	f.done  = false;
	f.tries = 0;
}

void PlaceFrames(const D2RL::PluginContext* c, FrameSet& f, WH panel) {
	const auto        places = Places();
	const std::size_t first  = static_cast<std::size_t>(f.window * SkInvSlots::SlotCount);
	std::array<bool, SkInvSlots::SlotCount> used {};
	{
		std::lock_guard<std::mutex> g(RegLock);
		for (std::size_t s = 0; s < used.size(); ++s)
			for (const auto& e : Registry) if (e.shown && e.id == places[first + s]) used[s] = true;
	}
	bool tall = true;   // the stash has slots only in our tall window
	if (f.window == 0) {
		D2RL::Widgets::Rect size {};
		tall = widgets->getWidgetRect(c, panel, &size) == D2RL::Widgets::Result::Success && size.height >= TallH - 2;
	}
	const bool framed = Framed(f.window == 0 ? SkInvSlots::Inventory : SkInvSlots::Stash);
	std::string log;
	int found = 0;
	for (int s = 0; s < SkInvSlots::SlotCount; ++s) {
		WH& h = f.h[static_cast<std::size_t>(s)];
		if (h == None && widgets->findWidget(c, panel, (f.widget + std::to_string(s + 1)).c_str(), &h) != D2RL::Widgets::Result::Success) h = None;
		if (h == None) continue;
		SkInvSlots::SlotRect at {SlotX[first + static_cast<std::size_t>(s)], StashY, SlotSize, SlotSize};
		if (f.window == 0) (void)SlotRectFn(s + 1, tall, &at);
		const bool on = framed && used[static_cast<std::size_t>(s)];
		const D2RL::Widgets::Rect r {on ? at.x - FrameDx : FrameAway, at.y, FrameW, SlotSize};
		if (widgets->setWidgetRect(c, h, &r) == D2RL::Widgets::Result::StaleHandle || widgets->setWidgetVisible(c, h, on) == D2RL::Widgets::Result::StaleHandle) { Drop(h); continue; }
		++found;
		if (on) log += " " + std::to_string(s + 1);
	}
	// not there: the layout is still loading, or this window has none (the controller's, the game's own stash, an older data mod)
	f.done = found == SkInvSlots::SlotCount || ++f.tries > 20;
	std::lock_guard<std::mutex> g(LogLock);
	f.said = found < SkInvSlots::SlotCount ? "this window has no frames" : !framed ? "off" : log.empty() ? "on, no slot used" : "on, slots" + log;
}

// the window is open: place the frames when it just opened or something changed
void PollFrames(const D2RL::PluginContext* c, FrameSet& f, WH panel) {
	const int gen = static_cast<int>(Generation() & 0x7fffffff);
	if (f.done && f.gen == gen) return;
	f.gen = gen;
	PlaceFrames(c, f, panel);
}

void PollStash(const D2RL::PluginContext* c) {
	if (StashH == None && widgets->findPanel(c, StashPanel, &StashH) != D2RL::Widgets::Result::Success) StashH = None;
	if (StashH == None || !Visible(c, StashH)) ForgetFrames(StashFrames, StashH == None);
	else PollFrames(c, StashFrames, StashH);
}

// From the mouse to a controller and back the game builds the open windows anew, a moment later: place everything again for a second.
int PadBefore = -1, Settle = 0;
void LookForPad(const D2RL::PluginContext* c) {
	if (!D2RL::HasPanelServiceField(PanelSvc, D2RL::PanelServiceGetUiStateFieldEnd)) return;
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (PanelSvc->getUiState(c, &state) != D2RL::Panels::Result::Success) return;
	const int pad = (state.flags & D2RL::Panels::UiControllerInput) != 0 ? 1 : 0;
	if (pad != PadBefore) Settle = PadBefore < 0 ? 0 : 20;
	PadBefore = pad;
	if (Settle == 0) return;
	--Settle;
	ForgetFrames(StashFrames, false);
	for (auto& f : InvFrameSets) ForgetFrames(f, false);
}

void __cdecl PollUi(const D2RL::PluginContext* c, void*) noexcept {
	PollQueued.store(false);
	LookForPad(c);
	try { PollStash(c); } catch (...) {}
	for (int p = 0; p < 2; ++p) {
		WH& inv = InvH[static_cast<std::size_t>(p)];
		if (inv == None && widgets->findPanel(c, InvPanels[p], &inv) != D2RL::Widgets::Result::Success) inv = None;
		if (inv == None || !Visible(c, inv)) {
			ForgetFrames(InvFrameSets[static_cast<std::size_t>(p)], inv == None);
			continue;
		}
		try { PollFrames(c, InvFrameSets[static_cast<std::size_t>(p)], inv); } catch (...) {}
	}
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame* frame, void*) noexcept {
	if (frame == nullptr) return;
	const auto now = Clock::now();
	if (now - LastPoll > std::chrono::milliseconds(50) && !PollQueued.exchange(true)) {
		LastPoll = now;
		if (threads->runOnUiThread(context, PollUi, nullptr) != D2RL::Threads::Result::Success) PollQueued.store(false);
	}
}

// ---- settings ---------------------------------------------------------------------------------------------------
auto SlotItems(int w) -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Opt> opts {{NoneValue, "None"}};
	{
		std::lock_guard<std::mutex> g(RegLock);
		for (const auto& e : Registry) if (Fits(e, w * SkInvSlots::SlotCount)) opts.push_back({e.id.c_str(), e.name.c_str()});
	}
	std::vector<Item> v;
	for (int s = 0; s < SkInvSlots::SlotCount; ++s) {
		Item i = E(SlotLabels[s], Sects[w], SlotKeys[s], SlotDefault(w * SkInvSlots::SlotCount + s), opts);
		i.unique = NoneValue;
		v.push_back(i);
	}
	return v;
}
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	auto v = SlotItems(0);
	v.push_back(B("Frames around the buttons", Sects[0], "frames", "false"));
	v.push_back(X("A button can only be in one slot, here or on the stash:"));
	v.push_back(X("picking it in a second slot moves it there."));
	v.push_back(X("Empty slots show nothing. Slots 2 + 3 sit next to the gold box."));
	return v;
}
auto StashItems() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	auto v = SlotItems(1);
	v.push_back(B("Frames around the buttons", Sects[1], "frames", "false"));
	v.push_back(X("A button can only be in one slot, here or in the inventory:"));
	v.push_back(X("picking it in a second slot moves it there."));
	v.push_back(X("Empty slots show nothing. Mouse and keyboard only."));
	return v;
}

// ---- console ------------------------------------------------------------------------------------------------
void __cdecl LogNow(const D2RL::PluginContext* c, void*) noexcept {
	try {
		const auto say = [c](const std::string& line) {
			c->WriteConsoleMessage(line.c_str());
			c->LogInfo(line.c_str());
		};
		const auto places = Places();
		for (int w = 0; w < WindowCount; ++w) {
			std::string slots;
			for (int s = 0; s < SkInvSlots::SlotCount; ++s) {
				const auto& id = places[static_cast<std::size_t>(w * SkInvSlots::SlotCount + s)];
				slots += std::string(s ? ", " : "") + std::to_string(s + 1) + "=" + (id.empty() ? NoneValue : id);
			}
			say(std::string(w == 0 ? "Inventory" : "Stash") + " Buttons " + (WindowOn(w) ? "on" : "off") + ": " + slots);
		}
		std::string reg, frames, invFrames, said;
		{
			std::lock_guard<std::mutex> g(RegLock);
			for (const auto& e : Registry)
				reg += (reg.empty() ? "" : ", ") + e.id + " \"" + e.name + "\" (" + (e.windows == SkInvSlots::Inventory ? "inventory" : e.windows == SkInvSlots::Stash ? "stash" : "both") + (e.shown ? ")" : ", hidden)");
		}
		{
			std::lock_guard<std::mutex> g(LogLock);
			frames = StashFrames.said;
			for (std::size_t p = 0; p < InvFrameSets.size(); ++p) invFrames += std::string(p ? " | " : "") + InvPanels[p] + ": " + InvFrameSets[p].said;
		}
		{
			std::lock_guard<std::mutex> g(PlacesLock);
			said = PlacesSaid;
		}
		say(std::string("  service ") + (Published ? "published" : "NOT published") + " | buttons: " + reg);
		if (!said.empty()) say("  in the settings file, counted as None: " + said);
		say("  frames on the stash: " + frames);
		say("  frames in the inventory: " + (InvFrames.load() ? invFrames : std::string("none, the installed data mod is older than this plugin and has no pictures for them")));
	} catch (...) {}
}

auto SkslotsCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	SkorbisCfgReload();
	return threads->runOnUiThread(command->plugin, LogNow, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

}  // namespace

auto InventorySlotsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	try { InvFrames.store(SkMod::LayoutNames(L"playerinventoryexpansionlayouthd.json", "SkInvFrame1") != SkMod::Tri::No); } catch (...) {}
	SlotsApplied();
	SkModel::RegisterSection({
		.name = "Stash Buttons",
		.desc = "4 button slots at the bottom of the stash",
		.enSection = Sects[1],
		.enKey = "enabled",
		.apply = SlotsApplied,
		.items = StashItems,
		.dataPanel = StashPanel,
		.dataWidget = "SkSlotFrame1",
	});
	SkModel::RegisterSection({
		.name = "Inventory Buttons",
		.desc = "4 button slots under the inventory grid",
		.enSection = Sects[0],
		.enKey = "enabled",
		.apply = SlotsApplied,
		.items = Items,
		.dataPanel = "PlayerInventoryExpansionLayout|PlayerInventoryOriginalLayout",
		.dataWidget = "SkInvFrame1",
	});
	// the shared registry for other plugins
	if (context->QueryService(&Comm) == D2RL::ServiceQueryResult::Success && D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceRequiredSize)) {
		D2RL::PluginCommunication::PublishServiceRequest rq {};
		rq.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
		rq.name           = SkInvSlots::ServiceName;
		rq.serviceVersion = SkInvSlots::Version;
		rq.tableSize      = sizeof(SkInvSlots::Table);
		rq.table          = &Api;
		Published = Comm->publishService(context, &rq) == D2RL::PluginCommunication::Result::Success;
	}
	if (!Published) context->LogInfo("Inventory Buttons: service inventory-slots NOT published (other plugins cannot use the slots).");
	if (context->QueryService(&PanelSvc) != D2RL::ServiceQueryResult::Success) PanelSvc = nullptr;
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)
		|| !D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceReleaseHandleFieldEnd)) {
		context->LogInfo("Inventory Buttons: needs the overlay service + setWidgetRect / releaseHandle - no frames around the buttons.");
		return Published;
	}
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, -5, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) {
		context->LogInfo("Inventory Buttons: overlay callback refused - no frames around the buttons.");
		return Published;
	}
	if (!context->RegisterConsoleCommand("skslots", SkslotsCommand, "Skorbis: Inventory Buttons + Stash Buttons state (re-reads the toml)."))
		context->LogInfo("Inventory Buttons: console command skslots could not be registered.");
	context->LogInfo("Inventory Buttons on (console skslots).");
	return true;
}

void InventorySlotsUnload() noexcept {
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
