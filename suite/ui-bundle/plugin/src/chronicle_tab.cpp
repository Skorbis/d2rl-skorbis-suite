// Skorbis UI Bundle - module "Chronicle Tab" ([chronicle_tab], on by default).
//
// A stash tab with a fixed place for every unique, set item and runeword of the Chronicle, and the number you keep of each.
// Grouped like the Skorbis Ingame Wiki: Uniques (weapon, armor, jewelry types), Sets (a box for each set), Runewords.
//   Storage   The items lie on NORMAL shared stash pages, filled from the last page backwards ("lowest_page"). The tab is a view on them:
//             it counts every Chronicle item on ANY shared page. Nothing of ours goes into a save, so without the bundle every item is
//             still on its shared page. Copies are never merged: "x3" = three separate items with their own rolls and sockets.
//   Tab       The game has five tabs, our bigger stash used four (runes are on Socketables). The data mod (mod.js chronicleTab) brings the fifth
//             back and moves the slots: 3rd = ours, 4th Socketables, 5th Materials. The game switches them, we lay our plate over ours.
//             No engine hook.
//   Put in    Ctrl + Left Click an inventory item while the tab is open, or take it in the hand and click on the tab.
//   Take out  click a place, then a copy in the box below; Ctrl + Left Click a place with one copy takes it at once.
//   Search    by name over all groups (also places you have nothing in). Typing through sk_input.cpp like the stash search.
//   Moves     one ItemService transaction on the game thread (all or nothing; the loader puts the item back when it fails). The item
//             is looked up again there and must be the same in every point, else nothing is moved. Host / single player only.
//   Only      Stash Anywhere (QoL Bundle) can open the stash for this tab alone (service "chronicle-only", chronicle_only_api.h): the other tabs are
//             grey and closed for mouse, controller and jumps of the search, and items only go in. The host is locked by Stash Anywhere itself.
//   Pad       with a controller: the same tab with a box of its own at the bottom, D-pad and buttons (chronicle_pad.inc).
// Rules without game calls: chronicle_logic.h (offline tests). Sizes: chronicle_layout.h. Item list: tools/gen_chronicle_items.py.
// Console "skchron" = state.

#include "bundle.h"
#include "chronicle_only_api.h"
#include "chronicle_layout.h"
#include "chronicle_logic.h"
#include "chronicle_pad.h"
#include "item_art.inc"
#include "large_font.h"
#include "settings_model.h"
#include "stash_pages.h"

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/plugin_communication.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {
using namespace ChLayout;
using WH = D2RL::Widgets::WidgetHandle;
using Clock = std::chrono::steady_clock;
using D2RL::Items::ItemContainer;
constexpr WH None = D2RL::Widgets::InvalidHandle;
constexpr const char* Sect = "chronicle_tab";
constexpr float PanelW = 1750.0f;
constexpr std::size_t PN = static_cast<std::size_t>(PlaceN), RN = static_cast<std::size_t>(RuneMax);
using Chronicle::FilterN;

const D2RL::PluginContext*          Ctx = nullptr;
const D2RL::InventoryService*       InvSvc = nullptr;
const D2RL::ItemService*            ItemSvc = nullptr;
const D2RL::ItemInteractionService* Clicks = nullptr;
const D2RL::LocalizationService*    Loc = nullptr;
const D2RL::OverlayService*         Overlay = nullptr;
D2RL::Overlay::CallbackHandle       FrameCb = D2RL::Overlay::InvalidCallbackHandle;
std::string InitState = "not started";
bool CanMove = false;   // the loader can move items to and from the shared stash
bool Works = false;     // everything the tab needs is there

// ---- only this tab (Stash Anywhere) -----------------------------------------------------------------------------------------
std::atomic<bool> Only {false};                 // set by Stash Anywhere for the stash it opened
std::atomic<bool> OnTab {false};                // our tab is the open one (Shown, for every thread)
int  Before = -1;                               // UI thread: the tab the stash was on before Only, for the next whole stash. -1 = nothing to put back
std::atomic<std::uint64_t> HandTicket {0};      // the move from the hand that is on its way: item number, cell. 0 = none
thread_local bool Moving = false;               // our item transaction runs on this thread right now
constexpr const char* AtTheChest = "Take it out at your stash chest.";
auto Ticket(std::uint32_t item, std::uint32_t cell) -> std::uint64_t { return static_cast<std::uint64_t>(item) << 32U | cell; }

void Log(const std::string& s) { if (Ctx != nullptr) Ctx->LogInfo(("Chronicle Tab: " + s).c_str()); }
auto ModuleOn() -> bool { return SkorbisBundleOn() && SkorbisCfgBool(Sect, "enabled", true); }
auto CfgInt(const char* key, int def, int lo, int hi) -> int {
	return std::clamp(std::atoi(SkorbisCfg(Sect, key, std::to_string(def).c_str()).c_str()), lo, hi);
}

auto Lowest() -> int { return CfgInt("lowest_page", Chronicle::LowestPage, 1, 1000); }   // the lowest shared page for new items

// ---- widgets (data mod: mod.js chronicleTab) -------------------------------------------------------------------------------
struct Button { WH edge = None, edgeOn = None, back = None, lit = None, text = None; };
struct {
	WH root = None, tabs = None, bg = None, box = None;   // box = the container of everything below
	WH plate = None, sum = None, page = None, prev = None, next = None, sel = None, hov = None;
	WH hovCell = None, searchBack = None, searchLit = None, searchHint = None, searchText = None, searchX = None;
	WH infoBack = None, nameU = None, nameS = None, info = None, hint = None, note = None, tipBack = None, foot = None;
	std::array<std::array<WH, static_cast<std::size_t>(TipTexts)>, static_cast<std::size_t>(TipColours)> tip {};
	std::array<Button, Chronicle::KindN> kind;
	std::array<Button, FilterN> filter;
	std::array<Button, Chronicle::CatMax> cat;
	std::array<Button, Chronicle::TypeMax> type;
	std::array<WH, PN> cell {}, pic {}, fade {}, veil {}, nU {}, nS {}, nM {}, nR {}, nRM {}, runes {}, runesM {}, cnt {};
	std::array<WH, PN> nUs {}, nSs {}, nMs {}, nRs {}, nRMs {}, runesS {}, runesMS {};   // the same in smaller letters
	std::array<WH, PN * RN> ring {}, rune {};
	struct Box { WH edge = None, edgeOn = None, back = None, name = None, nameM = None, count = None; };
	std::array<Box, static_cast<std::size_t>(BoxN)> set;
	std::array<WH, static_cast<std::size_t>(CopyRows)> row {};
	WH padGo = None, padOn = None, padKeys = None, padKeyOn = None, padBar = None, padHint = None, padLine = None, cube = None;   // only with a controller
	std::array<WH, static_cast<std::size_t>(TabCount)> shut {};   // the grey over the other tabs, None = an older data mod
	int found = 0, missing = 0;
	std::vector<WH> all;   // every part inside the box
	std::unordered_map<int, WH> coloured;   // place -> its own picture in the colour of the game (Coloured)
} W;
bool Pad = false;   // the stash with a controller (its layout has ChPadGo)
struct Known { int vis = -1; bool hasText = false; std::string text; D2RL::Widgets::Rect r {-99999, -99999, -1, -1}; };
std::unordered_map<WH, Known> Cache;   // only changes go to the game

void Vis(WH h, bool on) {
	if (h == None) return;
	auto& c = Cache[h];
	if (c.vis == (on ? 1 : 0)) return;
	c.vis = on ? 1 : 0;
	(void)widgets->setWidgetVisible(Ctx, h, on);
}
void Place(WH h, int x, int y, int w, int hh) {
	if (h == None) return;
	auto& c = Cache[h];
	if (c.r.x == x && c.r.y == y && c.r.width == w && c.r.height == hh) return;
	c.r = {x, y, w, hh};
	(void)widgets->setWidgetRect(Ctx, h, &c.r);
}
void Text(WH h, const std::string& t) {
	if (h == None) return;
	auto& c = Cache[h];
	if (c.hasText && c.text == t) return;
	c.hasText = true;
	c.text = t;
	(void)widgets->setText(Ctx, h, t.c_str());
}
void Picture(WH h, const std::string& file, int x, int y, int w, int hh) {   // fitted into the box
	if (h == None) return;
	auto& c = Cache[h];
	if (c.hasText && c.text == file && c.r.x == x && c.r.y == y && c.r.width == w && c.r.height == hh) return;
	c.hasText = true;
	c.text = file;
	c.r = {x, y, w, hh};
	if (const auto r = widgets->setImageSprite(Ctx, h, file.c_str(), &c.r); r != D2RL::Widgets::Result::Success) {
		(void)widgets->setImageSprite(Ctx, h, "", &c.r);   // never the picture of the place that was here before
		static int told = 0;
		if (told < 5) { ++told; Log("no picture " + file + " (result " + std::to_string(static_cast<unsigned>(r)) + ")."); }
	}
}
auto Find(const char* name) -> WH {
	WH h = None;
	if (widgets->findWidget(Ctx, W.root, name, &h) != D2RL::Widgets::Result::Success) { ++W.missing; return None; }
	++W.found;
	W.all.push_back(h);
	return h;
}
auto FindN(const char* name, int i) -> WH { return Find((std::string(name) + std::to_string(i)).c_str()); }
auto Lookup(WH root) -> bool {
	W = {};
	Cache.clear();
	W.root = root;
	W.box = Find("ChTab");
	if (W.box == None) return false;   // the data mod option is off
	W.tabs = Find("BankTabs"); W.bg = Find("background");
	W.all.clear();   // from here on: only what lies in the box
	W.plate = Find("ChPlate"); W.sum = Find("ChSum"); W.page = Find("ChPage"); W.prev = Find("ChPrev"); W.next = Find("ChNext");
	W.hovCell = Find("ChHovC"); W.searchBack = Find("ChSrB"); W.searchLit = Find("ChSrL"); W.searchHint = Find("ChSrH"); W.searchText = Find("ChSrT"); W.searchX = Find("ChSrX");
	W.sel = Find("ChSel"); W.hov = Find("ChHov"); W.infoBack = Find("ChBox"); W.nameU = Find("ChNameU"); W.nameS = Find("ChNameS");
	W.info = Find("ChInfo"); W.hint = Find("ChHint"); W.note = Find("ChNote"); W.tipBack = Find("ChTipB"); W.foot = Find("ChFoot");
	for (int k = 0; k < TipColours; ++k) for (int i = 0; i < TipTexts; ++i) W.tip[static_cast<std::size_t>(k)][static_cast<std::size_t>(i)] = FindN(("ChTp" + std::to_string(k) + "_").c_str(), i);
	auto button = [](const char* k, int i) {
		const std::string n = std::string("ChB") + k;
		return Button {FindN((n + "o").c_str(), i), FindN((n + "g").c_str(), i), FindN((n + "b").c_str(), i), FindN((n + "l").c_str(), i), FindN((n + "t").c_str(), i)};
	};
	for (int i = 0; i < Chronicle::KindN; ++i) W.kind[static_cast<std::size_t>(i)] = button("K", i);
	for (int i = 0; i < FilterN; ++i) W.filter[static_cast<std::size_t>(i)] = button("F", i);
	for (int i = 0; i < Chronicle::CatMax; ++i) W.cat[static_cast<std::size_t>(i)] = button("C", i);
	for (int i = 0; i < Chronicle::TypeMax; ++i) W.type[static_cast<std::size_t>(i)] = button("T", i);
	for (int i = 0; i < PlaceN; ++i) {
		const auto k = static_cast<std::size_t>(i);
		W.cell[k] = FindN("ChCell", i); W.pic[k] = FindN("ChPic", i); W.fade[k] = FindN("ChFade", i); W.veil[k] = FindN("ChVeil", i); W.cnt[k] = FindN("ChCnt", i);
		W.nU[k] = FindN("ChU", i); W.nS[k] = FindN("ChS", i); W.nM[k] = FindN("ChM", i); W.nR[k] = FindN("ChW", i); W.nRM[k] = FindN("ChV", i);
		W.nUs[k] = FindN("ChSmU", i); W.nSs[k] = FindN("ChSmS", i); W.nMs[k] = FindN("ChSmM", i); W.nRs[k] = FindN("ChSmW", i); W.nRMs[k] = FindN("ChSmV", i); W.runesS[k] = FindN("ChSmR", i); W.runesMS[k] = FindN("ChSmQ", i);
		W.runes[k] = FindN("ChR", i); W.runesM[k] = FindN("ChQ", i);
	}
	for (int i = 0; i < PlaceN * RuneMax; ++i) { W.ring[static_cast<std::size_t>(i)] = FindN("ChSo", i); W.rune[static_cast<std::size_t>(i)] = FindN("ChRu", i); }
	for (int i = 0; i < BoxN; ++i) W.set[static_cast<std::size_t>(i)] = {FindN("ChXo", i), FindN("ChXg", i), FindN("ChXb", i), FindN("ChXn", i), FindN("ChXm", i), FindN("ChXc", i)};
	for (int i = 0; i < CopyRows; ++i) W.row[static_cast<std::size_t>(i)] = FindN("ChRow", i);
	for (int i = 0; i < TabCount; ++i) {   // not counted: without the grey the tabs are closed all the same
		WH h = None;
		if (i == TabIndex || widgets->findWidget(Ctx, root, ("ChShut" + std::to_string(i)).c_str(), &h) != D2RL::Widgets::Result::Success) continue;
		W.shut[static_cast<std::size_t>(i)] = h;
		W.all.push_back(h);
	}
	WH go = None;
	Pad = widgets->findWidget(Ctx, root, "ChPadGo", &go) == D2RL::Widgets::Result::Success;
	if (Pad) {
		W.padGo = Find("ChPadGo"); W.padOn = Find("ChPadOn"); W.padKeys = Find("ChPadKeys"); W.padBar = Find("ChPadBar"); W.padHint = Find("ChPadHint"); W.padLine = Find("ChPadLine");
		(void)widgets->findWidget(Ctx, root, "ChPadKeyOn", &W.padKeyOn);   // inside the letters, shown with them
		(void)widgets->findWidget(Ctx, root, "advancedstash_horadriccube", &W.cube);
	}
	return W.missing == 0;
}

// ---- state (UI thread) -----------------------------------------------------------------------------------------------------
struct Kept { Chronicle::Copy copy; D2RL::ItemHandle handle = D2RL::InvalidItemHandle; Chronicle::Ident ident; int look = -1; };   // look = SkorbisItemGfx
std::vector<Kept> Items_;                       // every Chronicle item on the shared pages
std::vector<Chronicle::Copy> Copies;
Chronicle::Counts Count {};
struct PageBox { int page, x, y, w, h; };
std::vector<PageBox> Boxes;                     // every item on the shared pages (free room)
int  SharedPages = 0;
bool Open = false;                              // stash open and our widgets found
bool Shown = false;                             // our tab is the open one
int  Kind = Chronicle::KUnique, Page = 0, Chosen = -1, CopyScroll = 0;
std::array<int, Chronicle::KindN> Cat {};        // the open category of each kind, the open type of each unique category (kept while the game runs)
std::array<int, Chronicle::CatMax> Type {};
std::vector<Chronicle::View> Views {1};         // the pages on show (Draw builds them, clicks use them)
std::vector<std::uint32_t> RunewordIds;         // Chronicle::FindRuneword
std::unordered_map<std::uint32_t, int> RunewordByName;   // name number -> place, -1 = none
Chronicle::Filter Filter_ = Chronicle::Filter::All;
float MouseX = -1, MouseY = -1;
std::string Query;                              // the name search
std::atomic<bool> Covered {false};   // a window of the game lies over the stash (gold): mouse, wheel and keys are the game's
std::atomic<bool> Typing {false}, Holding {false};   // Holding = an item in the hand: it is drawn at the cursor, so the cursor stays where it is
Clock::time_point LastRead {}, NoteAt {};
std::string Note;
std::unordered_map<std::string, std::string> Names;   // string key -> text
D2RL::ItemHandle TipOf = D2RL::InvalidItemHandle;
SkTipBox Tip;

// shared with the game thread and the input callback
struct { std::mutex lock; std::string text; bool fresh = false; } Answer;
std::atomic<bool> Busy {false};                 // one move at a time
std::atomic<bool> ReadNow {false};
Clock::time_point SentAt {};                    // UI thread
struct Screen { bool on = false; float x = 0, y = 0, scale = 1; bool only = false; } Scr;   // window pixel -> panel unit; only = the other tabs are closed
std::mutex ScrLock;

void Say(const std::string& s) { Note = s; NoteAt = Clock::now(); }
auto GameName(const char* key, const char* english) -> const std::string& {
	auto [it, fresh] = Names.try_emplace(key);
	if (fresh) {
		it->second = english;
		char buf[256] {};
		std::uint32_t need = 0;
		if (Loc != nullptr && Loc->getStringByKey(Ctx, (std::string("d2r:") + key).c_str(), buf, sizeof(buf), &need) == D2RL::Localization::Result::Success) {
			if (auto n = Chronicle::PlainName(buf); !n.empty()) it->second = std::move(n);
		}
	}
	return it->second;
}
auto NameOf(int place) -> std::string {
	const auto& e = Chronicle::Entries[place];
	if (std::string(e.key) == "Rainbow Facet") return e.name;   // the eight share one name in the game, ours says which one it is
	return GameName(e.key, e.name);
}
auto SetNameOf(int place) -> std::string { const auto& e = Chronicle::Entries[place]; return e.setKey[0] == 0 ? std::string() : GameName(e.setKey, e.set); }
void LoadRunewordIds() {
	RunewordByName.clear();
	RunewordIds.assign(static_cast<std::size_t>(Chronicle::EntryN), 0);
	if (Loc == nullptr || !D2RL::HasLocalizationServiceField(Loc, static_cast<std::uint32_t>(offsetof(D2RL::LocalizationService, getStringId) + sizeof(D2RL::Localization::GetStringIdFn)))) return;
	int bad = 0;
	for (int i = 0; i < Chronicle::EntryN; ++i) {
		if (Chronicle::Entries[i].kind != Chronicle::KRuneword) continue;
		std::uint16_t id = 0;
		if (Loc->getStringId(Ctx, (std::string("d2r:") + Chronicle::Entries[i].key).c_str(), &id) == D2RL::Localization::Result::Success) RunewordIds[static_cast<std::size_t>(i)] = id;
		else ++bad;
	}
	if (bad > 0) Log(std::to_string(bad) + " runeword names not found - those runewords are not counted.");
}

auto OpenCat() -> int { return Cat[static_cast<std::size_t>(Kind)]; }
auto OpenType() -> int { return Kind == Chronicle::KUnique ? Type[static_cast<std::size_t>(OpenCat())] : -1; }
// what is on show: the open category, or while a name is searched the places of every kind (sets without boxes)
void BuildViews() {
	const auto words = Chronicle::Words(Query);
	if (!words.empty()) {
		std::vector<int> hits;
		for (int p = 0; p < Chronicle::EntryN; ++p) if (Chronicle::Passes(Count, p, Filter_) && Chronicle::NameHas(p, NameOf(p) + "\n" + SetNameOf(p), words)) hits.push_back(p);
		Views = Chronicle::PlainPages(hits, Grid2Y);
	} else if (Kind == Chronicle::KSet) Views = Chronicle::SetPages(Count, OpenCat(), Filter_);
	else Views = Chronicle::PlainPages(Chronicle::Shown(Count, Kind, OpenCat(), OpenType(), Filter_), Kind == Chronicle::KUnique ? Chronicle::UniqueTop(Chronicle::TypeCount(OpenCat())) : Grid2Y);
	Page = std::clamp(Page, 0, static_cast<int>(Views.size()) - 1);
}
void GoTo(int place) {   // open the page with this place
	const auto& e = Chronicle::Entries[place];
	Query.clear();
	Filter_ = Chronicle::Filter::All;
	Kind = e.kind;
	if (!Chronicle::InView(place, Kind, OpenCat(), -1)) { int c = 0; while ((e.cats >> c & 1) == 0) ++c; Cat[static_cast<std::size_t>(Kind)] = c; }
	if (Kind == Chronicle::KUnique) Type[static_cast<std::size_t>(OpenCat())] = e.type;
	Chosen = place;
	CopyScroll = 0;
	BuildViews();
	for (std::size_t v = 0; v < Views.size(); ++v) for (const auto& c : Views[v].cells) if (c.place == place) Page = static_cast<int>(v);
}

auto KindOf(D2RL::Items::Quality q) -> Chronicle::Kind {
	return q == D2RL::Items::Quality::Unique ? Chronicle::Kind::Unique : q == D2RL::Items::Quality::Set ? Chronicle::Kind::Set : Chronicle::Kind::Other;
}
auto IsRuneword(const D2RL::Items::ItemInfo& i) -> bool { return (i.nativeFlags & D2RL::Items::ItemFlagRuneword) != 0; }
auto FixedPlace(const D2RL::Items::ItemInfo& i) -> int { return IsRuneword(i) ? -1 : Chronicle::FindPlace(KindOf(i.quality), i.qualityRecordId, i.code); }   // any thread
// UI thread. A runeword: by the number of its name, else by the text behind that number.
auto RunewordPlace(std::uint32_t nameId) -> int {
	auto [it, fresh] = RunewordByName.try_emplace(nameId, -1);
	if (!fresh) return it->second;
	int place = Chronicle::FindRuneword(RunewordIds, nameId);
	char buf[256] {};
	std::uint32_t need = 0;
	if (place < 0 && nameId != 0 && nameId <= 0xFFFF && Loc != nullptr
		&& Loc->getStringById(Ctx, static_cast<std::uint16_t>(nameId), buf, sizeof(buf), &need) == D2RL::Localization::Result::Success) {
		const std::string name = Chronicle::PlainName(buf);
		for (int p = 0; p < Chronicle::EntryN && place < 0; ++p) if (Chronicle::Entries[p].kind == Chronicle::KRuneword && !name.empty() && NameOf(p) == name) place = p;
	}
	if (place < 0) Log("runeword with name number " + std::to_string(nameId) + " (\"" + buf + "\") has no place.");
	return it->second = place;
}
auto PlaceOfItem(const D2RL::Items::ItemInfo& i) -> int { return IsRuneword(i) ? RunewordPlace(i.prefixIds[0]) : FixedPlace(i); }
auto IdentOf(const D2RL::Items::ItemInfo& i) -> Chronicle::Ident {
	return {i.code, static_cast<std::uint32_t>(i.quality), i.qualityRecordId, i.stateFlags, Chronicle::Ident::Level(i.itemLevel), i.socketCount, i.socketedItemCount, IsRuneword(i) ? i.prefixIds[0] : 0};
}
auto Identified(const D2RL::Items::ItemInfo& i) -> bool { return (i.stateFlags & D2RL::Items::ItemStateIdentified) != 0; }

using ItemList = std::vector<D2RL::Items::ItemInfo>;
auto __cdecl Collect(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* it, void* user) noexcept -> D2RL::Inventory::IterationAction {
	try { if (it != nullptr) static_cast<ItemList*>(user)->push_back(*it); } catch (...) { return D2RL::Inventory::IterationAction::Stop; }
	return D2RL::Inventory::IterationAction::Continue;
}
auto ListItems(const D2RL::PluginContext* c, D2RL::PlayerHandle player, std::uint32_t mask, ItemList& out) -> bool {
	const D2RL::Inventory::ItemFilter f {D2RL::Inventory::ItemFilterSize, 0, mask, 0};
	return InvSvc->forEachInventoryItem(c, player, &f, Collect, &out) == D2RL::Inventory::Result::Success;
}
// how many pictures the game has for this item (rings, amulets, charms, jewels: every one is given one of them), 0 = just one
auto Looks(int place) -> int {
	static const std::vector<int> n = [] {
		std::vector<int> v(static_cast<std::size_t>(Chronicle::EntryN), 0);
		for (int p = 0; p < Chronicle::EntryN; ++p) for (const auto& b : SkArtBases) if (b.variants > 0 && std::string(b.sprite) == Chronicle::Entries[p].picture) v[static_cast<std::size_t>(p)] = b.variants;
		return v;
	}();
	return n[static_cast<std::size_t>(place)];
}
auto SharedPageSize(int page, int& w, int& h) -> bool {   // UI thread
	D2RL::Items::ItemPlace p {};
	p.structSize = D2RL::Items::ItemPlaceSize;
	p.container = ItemContainer::SharedStash;
	p.page = static_cast<std::uint32_t>(page);
	D2RL::Inventory::ContainerInfo info {};
	info.structSize = D2RL::Inventory::ContainerInfoSize;
	if (InvSvc->getContainerInfo(Ctx, &p, &info) != D2RL::Inventory::Result::Success) return false;
	w = static_cast<int>(info.width);
	h = static_cast<int>(info.height);
	return true;
}

// what ReadStash looks at, of every item: the same as before = nothing to do (a full stash has thousands of items)
auto SumOf(const ItemList& all) -> std::uint64_t {
	std::uint64_t h = all.size();
	const auto mix = [&](std::uint64_t v) { h = (h ^ v) * 0x9E3779B97F4A7C15ULL; h ^= h >> 29; };
	for (const auto& i : all) {
		mix(i.handle);
		mix(static_cast<std::uint64_t>(i.runtimeId) << 32 | i.sharedStashPage);
		mix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(i.x)) << 32 | static_cast<std::uint32_t>(i.y));
		mix(static_cast<std::uint64_t>(i.code) << 32 | static_cast<std::uint32_t>(i.qualityRecordId));
		mix(static_cast<std::uint64_t>(i.stateFlags) << 32 | i.nativeFlags);
		mix(static_cast<std::uint64_t>(i.socketCount) << 32 | i.socketedItemCount);
		mix(static_cast<std::uint64_t>(i.itemLevel) << 32 | i.prefixIds[0]);
	}
	return h;
}
void ReadStash() {
	LastRead = Clock::now();
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	static ItemList all;   // keeps its room
	all.clear();
	if (InvSvc->getLocalPlayer(Ctx, &player) != D2RL::Inventory::Result::Success
		|| !ListItems(Ctx, player, D2RL::Items::ContainerBit(ItemContainer::SharedStash), all)) return;   // keep the last good list
	static std::uint64_t last = 0;
	const std::uint64_t sum = SumOf(all);
	if (sum == last && SharedPages > 0 && std::none_of(Items_.begin(), Items_.end(), [](const Kept& k) { return k.look < 0 && Looks(k.copy.place) > 0; })) return;
	last = sum;
	std::unordered_map<std::uint32_t, Kept> before;
	for (const auto& k : Items_) if (k.look >= 0) before.emplace(k.copy.runtimeId, k);
	Items_.clear(); Copies.clear(); Boxes.clear();
	for (const auto& i : all) {
		if (i.container != ItemContainer::SharedStash || i.sharedStashPage == UINT32_MAX) continue;   // gems, runes, materials
		const int page = static_cast<int>(i.sharedStashPage);
		Boxes.push_back({page, i.x, i.y, static_cast<int>(i.width), static_cast<int>(i.height)});
		const int place = Identified(i) ? PlaceOfItem(i) : -1;
		if (place < 0) continue;
		Chronicle::Copy c;
		c.place = place; c.runtimeId = i.runtimeId; c.page = page; c.x = i.x; c.y = i.y;
		c.ethereal = (i.stateFlags & D2RL::Items::ItemStateEthereal) != 0;
		c.sockets = static_cast<int>(i.socketCount); c.filled = static_cast<int>(i.socketedItemCount); c.itemLevel = static_cast<int>(i.itemLevel); c.code = i.code;
		Copies.push_back(c);
		Kept k {c, i.handle, IdentOf(i)};
		if (Looks(place) > 0) {   // it never changes: asked once for each item
			const auto b = before.find(c.runtimeId);
			k.look = b != before.end() && b->second.ident == k.ident ? b->second.look : SkorbisItemGfx(c.runtimeId);
		}
		Items_.push_back(k);
	}
	Count = Chronicle::CountCopies(Copies);
	if (SharedPages == 0) { int w = 0, h = 0; SharedPages = StashPages::Count([&](int page) { return SharedPageSize(page, w, h); }); }
}

// ---- moving (game thread) ----------------------------------------------------------------------------------------------------
struct Move {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;   // as the window knows him
	bool in = true;                      // true = inventory -> shared page
	int place = -1;
	std::uint32_t runtimeId = 0;
	Chronicle::Ident ident;
	int page = 0, x = 0, y = 0;          // where the window saw it
	std::vector<Chronicle::FreePlace> spots;  // in: free places on the shared pages, best first
	std::string name;
};
void Reply(const std::string& s) {
	Log(s);
	std::lock_guard<std::mutex> g(Answer.lock);
	Answer.text = s;
	Answer.fresh = true;
}

auto MoveOnce(const D2RL::PluginContext* c, D2RL::PlayerHandle player, D2RL::ItemHandle item, const Move& m, const Chronicle::FreePlace& to) -> D2RL::Items::Result {
	D2RL::Items::ExistingItemOperation op {};
	op.structSize                       = D2RL::Items::ExistingItemOperationSize;
	op.kind                             = D2RL::Items::ExistingItemOperationKind::Move;
	op.item                             = item;
	op.move.destination.structSize      = D2RL::Items::ItemDestinationSize;
	op.move.destination.container       = m.in ? ItemContainer::SharedStash : ItemContainer::Inventory;
	op.move.destination.placement       = m.in ? D2RL::Items::Placement::Exact : D2RL::Items::Placement::Automatic;
	if (m.in) {
		op.move.destination.x               = static_cast<std::uint32_t>(to.x);
		op.move.destination.y               = static_cast<std::uint32_t>(to.y);
		op.move.destination.sharedStashPage = static_cast<std::uint32_t>(to.page);
	}
	const D2RL::Items::ExistingItemTransaction tx {D2RL::Items::ExistingItemTransactionSize, 0, player, 1, 0, &op};
	D2RL::Items::ExistingItemTransactionResult result {};
	result.structSize = D2RL::Items::ExistingItemTransactionResultSize;
	Moving = true;   // Stash Anywhere: the host may be asked about a place in the stash, far from the chest
	const auto r = ItemSvc->executeExistingItemTransaction(c, &tx, &result);
	Moving = false;
	return r;
}

void DoMove(const D2RL::PluginContext* c, const Move& m) {
	if (!m.in && Only.load()) { Reply(AtTheChest); return; }
	const std::string stays = m.name + " stays where it is: ";
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	ItemList all;
	bool listed = InvSvc->getLocalPlayer(c, &player) == D2RL::Inventory::Result::Success && ListItems(c, player, D2RL::Items::AllItemContainers, all) && !all.empty();
	if (!listed && m.player != D2RL::InvalidPlayerHandle) {   // the game side does not always name a local player
		player = m.player;
		all.clear();
		listed = ListItems(c, player, D2RL::Items::AllItemContainers, all);
	}
	if (!listed) {
		Reply(stays + "the game did not list the items.");
		return;
	}
	// the same item again: same container, same data, and its number or its cell
	const D2RL::Items::ItemInfo* item = nullptr;
	int cells = 0;
	const D2RL::Items::ItemInfo* byCell = nullptr;
	std::vector<int> carried;
	for (const auto& i : all) {
		if (i.container != ItemContainer::SharedStash) { if (const int p = FixedPlace(i); p >= 0) carried.push_back(p); }
		if (i.container != (m.in ? ItemContainer::Inventory : ItemContainer::SharedStash) || !(IdentOf(i) == m.ident)) continue;
		if (!m.in && i.sharedStashPage != static_cast<std::uint32_t>(m.page)) continue;
		if (i.runtimeId == m.runtimeId) item = &i;
		if (i.x == m.x && i.y == m.y) { byCell = &i; ++cells; }
	}
	if (item == nullptr && cells == 1) item = byCell;
	if (item == nullptr) {   // what the game side has instead
		const auto line = [](const char* who, std::uint32_t id, int x, int y, const Chronicle::Ident& a) {
			char t[320];
			std::snprintf(t, sizeof(t), "  %s: id %u at %d,%d code %s quality %u record %d state %u level %u sockets %u filled %u runeword %u", who, id, x, y, Chronicle::CodeText(a.code).c_str(), a.quality,
				a.record, a.state, a.level, a.sockets, a.filled, a.runeword);
			Log(t);
		};
		line("the window", m.runtimeId, m.x, m.y, m.ident);
		for (const auto& i : all) if (i.runtimeId == m.runtimeId || i.code == m.ident.code) line(i.container == ItemContainer::Inventory ? "the game, inventory" : "the game, elsewhere", i.runtimeId, i.x, i.y, IdentOf(i));
		Log("  the game listed " + std::to_string(all.size()) + " items.");
		Reply(stays + "it was not found again.");
		return;
	}
	if (!Identified(*item) || (m.ident.runeword == 0 && FixedPlace(*item) != m.place)) { Reply(stays + "it is not the item that was clicked."); return; }
	if (m.in && CharmStays(*item)) { Reply(stays + "your charms are locked."); return; }   // the Lock of the QoL Bundle: X with a controller is no click and no command
	if (!m.in && Chronicle::CarryConflict(m.place, carried)) { Reply(stays + "you carry one already, the game allows only one."); return; }

	const D2RL::ItemHandle handle = item->handle;
	auto r = D2RL::Items::Result::Conflict;
	int page = 0;
	if (!m.in) r = MoveOnce(c, player, handle, m, {});
	else for (const auto& p : m.spots) {
		page = p.page;
		r = MoveOnce(c, player, handle, m, p);
		if (r != D2RL::Items::Result::Conflict && r != D2RL::Items::Result::NoSpace) break;   // only "no room" tries the next page
	}
	if (r == D2RL::Items::Result::Success) {
		Reply(m.in ? m.name + ": put in, shared page " + std::to_string(page + 1) + "." : m.name + ": now in your inventory.");
		return;
	}
	if (r == D2RL::Items::Result::Conflict || r == D2RL::Items::Result::NoSpace) Reply(stays + (m.in ? "no room on the shared pages." : "no room in the inventory."));
	else if (r == D2RL::Items::Result::NotAuthoritative) Reply(stays + "only in single player or as the host.");
	else Reply(stays + "the loader refused the move (result " + std::to_string(static_cast<unsigned>(r)) + ").");
}
void __cdecl RunMove(const D2RL::PluginContext* c, void* user) noexcept {
	const std::unique_ptr<Move> m(static_cast<Move*>(user));
	try { if (m != nullptr) DoMove(c, *m); } catch (...) {}
	Busy.store(false);
	ReadNow.store(true);
}
void Send(Move&& move) {   // UI thread
	if (!CanMove) { Say("This D2RLoader cannot move items to the shared stash."); return; }
	// a move that never ran (the game was left in between) must not block the tab for ever; run late, it checks everything itself
	if (Busy.exchange(true) && Clock::now() - SentAt < std::chrono::seconds(10)) { Say("One moment, the last move is not done yet."); return; }
	SentAt = Clock::now();
	if (InvSvc->getLocalPlayer(Ctx, &move.player) != D2RL::Inventory::Result::Success) move.player = D2RL::InvalidPlayerHandle;
	auto* m = new (std::nothrow) Move(std::move(move));
	if (m == nullptr || threads->runOnGameThread(Ctx, RunMove, m) != D2RL::Threads::Result::Success) {
		delete m;
		Busy.store(false);
		Say("Nothing moved: only in single player or as the host.");
	}
}

// free places for an item on the shared pages, best first; none = the reason is on the tab
auto FreeSpots(const D2RL::Items::ItemInfo& info, const std::string& name) -> std::vector<Chronicle::FreePlace> {
	std::vector<Chronicle::FreePlace> spots;
	if (!Identified(info)) { Say("Identify it first."); return spots; }
	ReadStash();
	const int lowest = Lowest();
	if (SharedPages < lowest) { Say("You have " + std::to_string(SharedPages) + (SharedPages == 1 ? " shared page" : " shared pages") + ", new items go to page " + std::to_string(lowest) + " and up. Add pages, or change it in Options > Extensions."); return spots; }
	int iw = static_cast<int>(info.width), ih = static_cast<int>(info.height);
	if (iw <= 0 || ih <= 0) SkorbisItemSize(info.code, iw, ih);
	for (int p = SharedPages - 1; p >= lowest - 1 && spots.size() < 5; --p) {   // from the end; a few more, should the game say no to the first
		int w = 0, h = 0, x = 0, y = 0;
		if (!SharedPageSize(p, w, h)) continue;
		Chronicle::Room room(w, h);
		for (const auto& b : Boxes) if (b.page == p) room.Take(b.x, b.y, b.w, b.h);
		if (room.Last(iw, ih, x, y)) spots.push_back({p, x, y});
	}
	if (spots.empty()) Say(name + ": no room on shared page" + (lowest < SharedPages ? "s " + std::to_string(lowest) + " to " : " ") + std::to_string(SharedPages) + ".");
	return spots;
}
void PutIn(const D2RL::Items::ItemInfo& info, int place) {
	const std::string name = NameOf(place);
	Move m;
	m.spots = FreeSpots(info, name);
	if (m.spots.empty()) return;
	m.in = true; m.place = place; m.runtimeId = info.runtimeId; m.ident = IdentOf(info); m.x = info.x; m.y = info.y; m.name = name;
	GoTo(place);   // show where it goes
	Send(std::move(m));
}
void TakeOut(const Kept& k) {
	if (Only.load()) { Say(AtTheChest); return; }
	Move m;
	m.in = false; m.place = k.copy.place; m.runtimeId = k.copy.runtimeId; m.ident = k.ident;
	m.page = k.copy.page; m.x = k.copy.x; m.y = k.copy.y; m.name = NameOf(k.copy.place);
	Send(std::move(m));
}
// ---- the item in the hand: the loader's own move, one command from the hand to a free place. Refused = it stays in the hand ----------
struct { std::string name; int page = 0; } Hand;   // the move on its way (Busy)
auto HandItem(D2RL::Items::ItemInfo& info) -> bool {   // UI thread
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle item = D2RL::InvalidItemHandle;
	info = {};
	info.structSize = D2RL::Items::ItemInfoSize;
	return InvSvc->getLocalPlayer(Ctx, &player) == D2RL::Inventory::Result::Success && InvSvc->getCursorItem(Ctx, player, &item) == D2RL::Inventory::Result::Success
		&& ItemSvc->getItemInfo(Ctx, item, &info) == D2RL::Items::Result::Success;
}
void __cdecl HandDone(const D2RL::PluginContext*, const D2RL::Inventory::ItemMoveResult* r, void*) noexcept {   // UI thread
	HandTicket.store(0);
	Busy.store(false);
	ReadNow.store(true);
	try {
		const auto how = r == nullptr ? D2RL::Inventory::ItemMoveOutcome::Refused : r->outcome;
		if (how == D2RL::Inventory::ItemMoveOutcome::Applied) Reply(Hand.name + ": put in, shared page " + std::to_string(Hand.page) + ".");
		else if (how != D2RL::Inventory::ItemMoveOutcome::Cancelled) Reply(Hand.name + " stays in your hand: the game " + (how == D2RL::Inventory::ItemMoveOutcome::Refused ? "refused the move." : "did not answer."));
	} catch (...) {}
}
auto PutHand() -> int {   // the place it goes to, -1 = nothing moves and the reason is on the tab
	D2RL::Items::ItemInfo info {};
	if (!HandItem(info)) return -1;
	const int place = PlaceOfItem(info);
	if (place < 0) { Say("This item has no place in the Chronicle."); return -1; }
	if (!CanMove || !D2RL::HasInventoryServiceField(InvSvc, D2RL::InventoryServiceItemMoveFieldEnd)) { Say("Put the item into your inventory first."); return -1; }
	if (Busy.load() && Clock::now() - SentAt < std::chrono::seconds(10)) { Say("One moment, the last move is not done yet."); return -1; }
	const std::string name = NameOf(place);
	auto result = D2RL::Inventory::Result::NoSpace;
	for (const auto& spot : FreeSpots(info, name)) {
		D2RL::Inventory::ItemMoveRequest rq {};
		rq.structSize        = D2RL::Inventory::ItemMoveRequestSize;
		rq.item              = info.handle;
		rq.target.structSize = D2RL::Items::ItemPlaceSize;
		rq.target.container  = ItemContainer::SharedStash;
		rq.target.placement  = D2RL::Items::Placement::Exact;
		rq.target.x          = static_cast<std::uint32_t>(spot.x);
		rq.target.y          = static_cast<std::uint32_t>(spot.y);
		rq.target.page       = static_cast<std::uint32_t>(spot.page);
		rq.callback          = HandDone;
		std::uint64_t id = 0;
		Hand = {name, spot.page + 1};
		HandTicket.store(Ticket(info.runtimeId, static_cast<std::uint32_t>(spot.x) | static_cast<std::uint32_t>(spot.y) << 16U));
		result = InvSvc->requestItemMove(Ctx, &rq, &id);
		if (result != D2RL::Inventory::Result::Success) HandTicket.store(0);
		if (result == D2RL::Inventory::Result::Success) { Busy.store(true); SentAt = Clock::now(); GoTo(place); return place; }
		if (result != D2RL::Inventory::Result::NoSpace) { Say(name + " stays in your hand: the loader refused the move (result " + std::to_string(static_cast<unsigned>(result)) + ")."); return -1; }
	}
	return -1;
}
auto KeptOf(const Chronicle::Copy& c) -> const Kept* {
	for (const auto& k : Items_) if (k.copy.runtimeId == c.runtimeId && k.copy.page == c.page && k.copy.x == c.x && k.copy.y == c.y) return &k;
	return nullptr;
}

// Ctrl + Left Click on an inventory item while the tab is open (UI thread)
auto __cdecl OnItemClick(const D2RL::PluginContext* c, const D2RL::ItemInteractions::ItemInteractionEvent* e, void*) noexcept -> D2RL::ItemInteractions::Decision {
	using namespace D2RL::ItemInteractions;
	const bool only = Only.load();   // nothing else goes into this stash
	if ((!Shown && !only) || e == nullptr || e->structSize < ItemInteractionEventRequiredSize) return Decision::Continue;
	const std::uint32_t ctrlAlt = ModifierBit(Modifier::Control) | ModifierBit(Modifier::Alt);
	if (e->action != Action::Activate || (e->modifiers & ctrlAlt) != ModifierBit(Modifier::Control) || e->container != ItemContainer::Inventory) return Decision::Continue;
	if ((e->modifiers & ModifierBit(Modifier::Shift)) != 0) {   // the game moves it into the cube, which lies unseen under our plate
		try { Say("The Horadric Cube is on the tabs Socketables and Materials."); } catch (...) {}
		return Decision::Consume;
	}
	if (!ModuleOn() || !Shown) return only ? Decision::Consume : Decision::Continue;
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	if (ItemSvc->getItemInfo(c, e->item, &info) != D2RL::Items::Result::Success) return only ? Decision::Consume : Decision::Continue;
	const int place = PlaceOfItem(info);
	if (place < 0) {   // not in the Chronicle: the game decides
		if (!only) return Decision::Continue;
		try { Say("Only Chronicle items go in here. The rest: at your stash chest."); } catch (...) {}
		return Decision::Consume;
	}
	try { PutIn(info, place); } catch (...) {}
	return Decision::Consume;
}

// ---- drawing -----------------------------------------------------------------------------------------------------------------
auto In(float x, float y, int l, int t, int w, int h) -> bool { return x >= l && x < l + w && y >= t && y < t + h; }
auto CellAt(float x, float y) -> int {   // index into the open page's cells
	if (Page < 0 || Page >= static_cast<int>(Views.size())) return -1;
	const auto& cells = Views[static_cast<std::size_t>(Page)].cells;
	for (std::size_t i = 0; i < cells.size(); ++i)
		if (In(x, y, cells[i].x, cells[i].y, TileW, TileH)) return static_cast<int>(i);
	return -1;
}
auto RowAt(float x, float y) -> int {
	if (Chosen < 0) return -1;   // no box
	for (int i = 0; i < CopyRows; ++i) if (In(x, y, CopyX, CopyY + CopyH * i, CopyW, CopyH)) return i;
	return -1;
}
// the button rows: drawn and clicked from one list
using Chronicle::Act;
struct Spot { Act act; int arg, x, y, w, h; bool on; std::string text; };
auto Buttons() -> std::vector<Spot> {
	std::vector<Spot> v;
	const bool search = !Chronicle::Words(Query).empty();
	auto total = [&](int kind, int cat) { const auto t = Chronicle::CountTotal(Count, kind, cat); return " " + std::to_string(t.have) + " / " + std::to_string(t.all); };
	static const char* const FilterName[FilterN] = {"All", "Have", "Missing"};
	for (const auto& b : Chronicle::ButtonPlaces(Kind, OpenCat(), search)) {
		bool on = false;
		std::string text;
		switch (b.act) {
		case Act::Kind:   on = !search && b.arg == Kind; text = Chronicle::KindName[b.arg] + total(b.arg, -1); break;
		case Act::Filter: on = b.arg == static_cast<int>(Filter_); text = FilterName[b.arg]; break;
		case Act::Cat:    on = !search && b.arg == OpenCat(); text = Chronicle::CatName[Kind][b.arg] + total(Kind, b.arg); break;
		case Act::Type:   on = b.arg == OpenType(); text = Chronicle::TypeName[OpenCat()][b.arg]; break;
		}
		v.push_back({b.act, b.arg, b.x, b.y, b.w, b.h, on, text});
	}
	return v;
}
// a button of the rows was pressed
void PushButton(Act act, int arg) {
	Page = 0;
	if (act == Act::Filter) { Filter_ = static_cast<Chronicle::Filter>(arg); return; }
	Query.clear();
	Chosen = -1;
	if (act == Act::Kind) Kind = arg;
	else if (act == Act::Cat) Cat[static_cast<std::size_t>(Kind)] = arg;
	else Type[static_cast<std::size_t>(OpenCat())] = arg;
}
void DrawButtons() {
	const auto spots = Buttons();
	auto row = [&](auto& pool, Act act) {
		for (std::size_t i = 0; i < pool.size(); ++i) {
			const Button& b = pool[i];
			const auto s = std::find_if(spots.begin(), spots.end(), [&](const Spot& p) { return p.act == act && p.arg == static_cast<int>(i); });
			const bool there = s != spots.end(), on = there && s->on;
			if (there) {
				for (const WH h : {b.edge, b.edgeOn}) Place(h, s->x, s->y, s->w, s->h);
				for (const WH h : {b.back, b.lit}) Place(h, s->x + EdgeW, s->y + EdgeW, s->w - 2 * EdgeW, s->h - 2 * EdgeW);
				Place(b.text, s->x, s->y, s->w, s->h);
				Text(b.text, s->text);
			}
			Vis(b.edge, there && !on); Vis(b.edgeOn, on); Vis(b.back, there && !on); Vis(b.lit, on); Vis(b.text, there);
		}
	};
	row(W.kind, Act::Kind); row(W.filter, Act::Filter); row(W.cat, Act::Cat); row(W.type, Act::Type);
}
// the picture of an item you keep; rings, amulets, charms and jewels: as the first copy looks
auto PictureOf(int place) -> std::string {
	const std::string p = Chronicle::Entries[place].picture;
	if (const int n = Looks(place); n > 0) {
		const auto copies = Chronicle::CopiesOf(Copies, place);
		if (const Kept* k = copies.empty() ? nullptr : KeptOf(copies[0]); k != nullptr && k->look >= 0) return p + std::to_string(k->look % n + 1);
	}
	return p;
}
// Items the game colours have a picture widget of their own, with the game's numbers for the colour in the layout (data mod, chronicleColours). Looked for when
// the item is shown for the first time: there are 300 of them. None = the item has no colour, or the data mod is older.
auto Coloured(int place) -> WH {
	if (const auto at = W.coloured.find(place); at != W.coloured.end()) return at->second;
	const auto& e = Chronicle::Entries[place];
	WH h = None;
	if (widgets->findWidget(Ctx, W.root, ((e.kind == Chronicle::KSet ? "ChCoS" : "ChCoU") + std::to_string(e.id)).c_str(), &h) != D2RL::Widgets::Result::Success) h = None;
	if (h != None) W.all.push_back(h);
	return W.coloured[place] = h;
}
// Kept = the item's picture, not kept = its shape in stone. Runewords never show an item: the empty slot of their category with the runes on it.
void DrawPicture(std::size_t k, const Chronicle::Cell& c, bool have) {
	const auto& e = Chronicle::Entries[c.place];
	const bool runeword = e.kind == Chronicle::KRuneword;
	const std::string skorbis = "PANEL\\Skorbis\\";
	std::size_t runes = 0;
	WH own = None;
	if (runeword) {
		const int slot = Chronicle::SlotOf(c.place, Kind == Chronicle::KRuneword && Chronicle::Words(Query).empty() ? OpenCat() : -1);
		Picture(W.cell[k], skorbis + (have ? "Ch_Slot" : "Ch_SlotDark") + std::to_string(slot), c.x, c.y, TileW, TileH);
		const auto pictures = Chronicle::RunePictures(c.place);
		const auto spots = Chronicle::RuneSpots(static_cast<int>(pictures.size()), slot == 1);
		for (; runes < pictures.size() && runes < spots.size(); ++runes) {
			const auto& s = spots[runes];
			Picture(W.ring[k * RN + runes], skorbis + "Ch_Socket", c.x + s.x, c.y + s.y, s.w, s.h);
			Picture(W.rune[k * RN + runes], pictures[runes], c.x + s.x + (SocketS - RuneS) / 2, c.y + s.y + (SocketS - RuneS) / 2, RuneS, RuneS);
		}
	} else {
		Picture(W.cell[k], skorbis + (have ? "Ch_Cell" : "Ch_CellStone"), c.x, c.y, TileW, TileH);
		const auto s = Chronicle::PicSpot(c.place, have ? 0 : ReliefRim);
		if (have) own = Coloured(c.place);
		Picture(own != None ? own : W.pic[k], have ? PictureOf(c.place) : Chronicle::ReliefOf(c.place), c.x + s.x, c.y + s.y, s.w, s.h);
	}
	Vis(own, true);
	Vis(W.pic[k], !runeword && own == None);
	for (std::size_t i = 0; i < RN; ++i) { Vis(W.ring[k * RN + i], i < runes); Vis(W.rune[k * RN + i], i < runes); }
}
void DrawTip(const Kept* k) {   // the item text of a copy, as the stash search previews it
	std::array<int, static_cast<std::size_t>(TipColours)> used {};
	const bool on = k != nullptr;
	if (!on) TipOf = D2RL::InvalidItemHandle;
	else if (TipOf != k->handle) {
		TipOf = k->handle;
		D2RL::Items::ItemInfo info {};
		info.structSize = D2RL::Items::ItemInfoSize;
		Tip = ItemSvc->getItemInfo(Ctx, k->handle, &info) == D2RL::Items::Result::Success ? SkorbisTipBox(info) : SkTipBox {};
	}
	const bool show = on && !Tip.lines.empty();
	if (show) {
		const int line = SkLargeFont::Room(TipLineH), w = Tip.w + 2 * TipPad, h = static_cast<int>(Tip.lines.size()) * line + 2 * TipPad;
		const int x = std::clamp(BoxX + (BoxW - w) / 2, PlateX, (std::max)(PlateX, PlateX + PlateW - w)), y = (std::max)(PlateY, (Pad ? PadBoxY : BoxY) - 6 - h);
		Place(W.tipBack, x, y, w, h);
		for (std::size_t i = 0; i < Tip.lines.size(); ++i) for (const auto& p : Tip.lines[i]) {
			const auto col = static_cast<std::size_t>(p.colour);
			if (used[col] >= TipTexts) continue;
			const WH t = W.tip[col][static_cast<std::size_t>(used[col]++)];
			Place(t, x + TipPad + p.x, y + TipPad + static_cast<int>(i) * line - (TipTextH - line) / 2, p.w + 40, TipTextH);
			Text(t, p.text);
			Vis(t, true);
		}
	}
	Vis(W.tipBack, show);
	for (std::size_t c = 0; c < used.size(); ++c) for (int i = used[c]; i < TipTexts; ++i) Vis(W.tip[c][static_cast<std::size_t>(i)], false);
}

void DrawPlaces() {
	const auto& view = Views[static_cast<std::size_t>(Page)];
	const int hovered = CellAt(MouseX, MouseY);
	bool marked = false;
	for (std::size_t b = 0; b < W.set.size(); ++b) {
		const auto& w = W.set[b];
		const bool on = b < view.boxes.size();
		const auto s = on ? view.boxes[b] : Chronicle::SetBox {};
		const bool full = on && s.have == s.all;
		if (on) {
			for (const WH h : {w.edge, w.edgeOn}) Place(h, s.x, s.y, s.w, SetH);
			Place(w.back, s.x + EdgeW, s.y + EdgeW, s.w - 2 * EdgeW, SetH - 2 * EdgeW);
			for (const WH h : {w.name, w.nameM}) { Place(h, s.x + 10, s.y + 1, s.w - 110, SetHeadH - 2); Text(h, SetNameOf(s.first)); }
			Place(w.count, s.x + s.w - 100, s.y + 1, 90, SetHeadH - 2);
			Text(w.count, std::to_string(s.have) + " / " + std::to_string(s.all));
		}
		Vis(w.edge, on && !full); Vis(w.edgeOn, full); Vis(w.back, on); Vis(w.name, on && s.have > 0); Vis(w.nameM, on && s.have == 0); Vis(w.count, on);
	}
	// the names inside the set boxes, without the set's name
	std::unordered_map<int, std::string> inBox;
	for (std::size_t b = 0, c = 0; b < view.boxes.size(); ++b) {
		std::vector<std::string> names;
		for (int k = 0; k < view.boxes[b].all; ++k) names.push_back(NameOf(view.cells[c + static_cast<std::size_t>(k)].place));
		names = Chronicle::ShortNames(names);
		for (const auto& n : names) inBox[view.cells[c++].place] = n;
	}
	for (const auto& [place, h] : W.coloured)   // the pictures of another page, or of an item that is gone
		if (h != None && (Count[static_cast<std::size_t>(place)] <= 0 || std::none_of(view.cells.begin(), view.cells.end(), [&](const auto& c) { return c.place == place; }))) Vis(h, false);
	for (std::size_t k = 0; k < PN; ++k) {
		const bool on = k < view.cells.size();
		const auto c = on ? view.cells[k] : Chronicle::Cell {};
		const int n = on ? Count[static_cast<std::size_t>(c.place)] : 0, kind = on ? Chronicle::Entries[c.place].kind : 0;
		const bool have = n > 0, runeword = on && kind == Chronicle::KRuneword;
		// in the set boxes of the filter "Missing" the missing pieces stand out: their names are bright, the pieces you have go dark
		const bool turned = c.inSet && Filter_ == Chronicle::Filter::Missing, bright = have != turned;
		if (on) DrawPicture(k, c, have);
		else {
			Vis(W.pic[k], false);
			for (std::size_t i = 0; i < RN; ++i) { Vis(W.ring[k * RN + i], false); Vis(W.rune[k * RN + i], false); }
		}
		Vis(W.cell[k], on);
		if (on) { Place(W.fade[k], c.x + AreaX, c.y + RwPicY, AreaW, RwPicH); Place(W.veil[k], c.x + AreaX, c.y + PicY, AreaW, PicH); }
		Vis(W.fade[k], runeword && !have);
		Vis(W.veil[k], on && turned && have);
		const std::string text = !on ? std::string() : c.inSet ? inBox[c.place] : NameOf(c.place);
		const bool small = on && Chronicle::LinesOf(text, TileW - 2 * NameX, [](const std::string& t) { return SkorbisTextW(t, NamePt); }) > 2;
		const WH name = runeword ? (bright ? (small ? W.nRs[k] : W.nR[k]) : small ? W.nRMs[k] : W.nRM[k]) : !bright ? (small ? W.nMs[k] : W.nM[k])
			: kind == Chronicle::KSet ? (small ? W.nSs[k] : W.nS[k]) : small ? W.nUs[k] : W.nU[k];
		for (const WH x : {W.nU[k], W.nS[k], W.nM[k], W.nR[k], W.nRM[k], W.nUs[k], W.nSs[k], W.nMs[k], W.nRs[k], W.nRMs[k]}) {
			if (on && x == name) {
				Place(x, c.x + NameX, c.y + NameY, TileW - 2 * NameX, NameH);
				Text(x, text);
			}
			Vis(x, on && x == name);
		}
		const std::string runes = runeword ? Chronicle::Entries[c.place].runes : "";
		const bool narrow = SkorbisTextW(runes, RunesPt) > TileW - 2 * NameX;
		const WH line = have ? (narrow ? W.runesS[k] : W.runes[k]) : narrow ? W.runesMS[k] : W.runesM[k];
		for (const WH x : {W.runes[k], W.runesM[k], W.runesS[k], W.runesMS[k]}) {
			const bool show = runeword && x == line;
			if (show) { Place(x, c.x + 2, c.y + RunesY, TileW - 4, RunesH); Text(x, runes); }
			Vis(x, show);
		}
		if (have) { Place(W.cnt[k], c.x + TileW - CountEdge - CountW, c.y + TileH - CountEdge + 2 - CountH, CountW, CountH); Text(W.cnt[k], std::to_string(n)); }
		Vis(W.cnt[k], have);
		if (on && c.place == Chosen && !marked) { Picture(W.sel, "PANEL\\Skorbis\\Ch_Sel", c.x, c.y, TileW, TileH); marked = true; }
		if (static_cast<int>(k) == hovered) Place(W.hovCell, c.x + 4, c.y + 4, TileW - 8, TileH - 8);
	}
	Vis(W.sel, marked);
	Vis(W.hovCell, hovered >= 0);
}

auto InfoOf(int place, int kept) -> std::string {
	const auto& e = Chronicle::Entries[place];
	return (e.kind == Chronicle::KSet ? SetNameOf(place) + ", level " : e.runes[0] != 0 ? "Runes: level " : "Level ") + std::to_string(e.level) + (kept == 0 ? ", none kept" : ", " + std::to_string(kept) + " kept");
}
auto RowText(const Chronicle::Copy& c) -> std::string {
	const std::string code = Chronicle::CodeText(c.code);
	return Chronicle::CopyText(c, Chronicle::Entries[c.place].kind == Chronicle::KRuneword ? GameName(code.c_str(), code.c_str()) : std::string());
}

#include "chronicle_pad.inc"

void Draw() {
	Vis(W.box, Shown);
	if (!Shown) return;
	const bool only = Only.load();
	for (int i = 0; i < TabCount; ++i) { const WH h = W.shut[static_cast<std::size_t>(i)]; Place(h, TabsX + TabW * i, TabsY, TabW, TabH); Vis(h, only); }
	Place(W.plate, PlateX, PlateY, PlateW, Pad ? PadPlateH : PlateH); Vis(W.plate, true);
	if (!ModuleOn()) {   // the plate still covers the game's cube, with one line on it
		const WH line = Pad ? W.page : W.nameU;   // the name stands left with a controller
		if (!Pad) Place(W.foot, FootX, FootY, FootW, FootH);
		Place(line, Left, PlateY + 200, Right - Left, TitleH);
		Text(line, "Chronicle Tab is off. Turn it on in Options > Extensions.");
		for (const WH h : W.all) Vis(h, h == W.plate || (h == W.foot && !Pad) || h == line || (only && std::find(W.shut.begin(), W.shut.end(), h) != W.shut.end()));
		return;
	}
	BuildViews();
	if (Pad) PadSync();
	DrawButtons();
	DrawPlaces();
	const int pages = static_cast<int>(Views.size());

	const auto total = Chronicle::CountTotal(Count, -1);
	const bool typing = Typing.load() || (Pad && PadOurs.load() && PadArea == Chronicle::Area::Letters);
	for (const WH h : {W.searchBack, W.searchLit}) Place(h, SearchX, LineY, SearchW, LineH);
	for (const WH h : {W.searchHint, W.searchText}) Place(h, SearchX + 14, LineY, SearchW - 70, LineH);
	Place(W.searchX, SearchX + SearchW - 50, LineY, 40, LineH);
	Vis(W.searchBack, true); Vis(W.searchLit, typing);
	Text(W.searchHint, "Search all names..."); Vis(W.searchHint, Query.empty() && !typing);
	Text(W.searchText, Query + (typing ? "|" : "")); Vis(W.searchText, !Query.empty() || typing);
	Text(W.searchX, "x"); Vis(W.searchX, !Query.empty());
	Place(W.sum, SumX, LineY, SumW, LineH); Text(W.sum, std::to_string(total.have) + " of " + std::to_string(total.all) + " kept"); Vis(W.sum, true);
	Place(W.page, PageX, LineY, PageW, LineH); Text(W.page, "Page " + std::to_string(Page + 1) + " / " + std::to_string(pages)); Vis(W.page, true);
	const int apart = Pad ? PadArrowGap : 0;   // the signs of LB and RB are wider than the arrows
	Place(W.prev, PageX - ArrowW - apart, LineY, ArrowW, LineH); Text(W.prev, Pad ? Chronicle::SignLB : "<"); Vis(W.prev, Pad || Page > 0);
	Place(W.next, PageX + PageW + apart, LineY, ArrowW, LineH); Text(W.next, Pad ? Chronicle::SignRB : ">"); Vis(W.next, Pad || Page + 1 < pages);
	if (Pad) { PadDraw(); return; }

	// the chosen item; nothing chosen: the stash's own art with the hint in its frame
	const bool open = Chosen >= 0;
	Place(W.foot, FootX, FootY, FootW, FootH); Vis(W.foot, true);
	Place(W.infoBack, BoxX, BoxY, BoxW, BoxH); Vis(W.infoBack, open);
	const auto copies = Chronicle::CopiesOf(Copies, Chosen);
	const bool set = open && Chronicle::Entries[Chosen].kind == Chronicle::KSet;
	for (const WH h : {W.nameU, W.nameS}) { Place(h, BoxX + BoxPad, TitleY, BoxW - 2 * BoxPad, TitleH); Vis(h, open && (h == W.nameS) == set); }
	Place(W.info, BoxX + BoxPad, InfoY, BoxW - 2 * BoxPad, InfoH);
	if (open) {
		Text(set ? W.nameS : W.nameU, NameOf(Chosen));
		Text(W.info, InfoOf(Chosen, static_cast<int>(copies.size())));
	}
	Vis(W.info, open);
	const bool note = !Note.empty() && Clock::now() - NoteAt < std::chrono::seconds(8);
	for (const WH h : {W.hint, W.note}) {
		const int up = h == W.note && Chronicle::LinesOf(Note, BoxW - 2 * BoxPad, [](const std::string& t) { return SkorbisTextW(t, 18); }) > 1 ? HintH : 0;   // a message may need two lines
		if (open) Place(h, BoxX + BoxPad, HintY - up, BoxW - 2 * BoxPad, HintH + up); else Place(h, FrameX, FrameY, FrameW, FrameH);
	}
	if (note) Text(W.note, Note);
	Text(W.hint, Holding.load() ? "Left Click here to put it in." : copies.empty() ? "Ctrl + Left Click an item to put it in."
		: only ? std::string(AtTheChest) + (static_cast<int>(copies.size()) > CopyRows ? " Mouse wheel: more." : "")
		: static_cast<int>(copies.size()) > CopyRows ? "Ctrl + Left Click a copy to take it out. Mouse wheel: more." : "Ctrl + Left Click a copy to take it out.");
	Vis(W.note, note);
	Vis(W.hint, !note);
	CopyScroll = std::clamp(CopyScroll, 0, (std::max)(0, static_cast<int>(copies.size()) - CopyRows));
	const int hovered = RowAt(MouseX, MouseY);
	const Kept* under = nullptr;
	for (int i = 0; i < CopyRows; ++i) {
		const WH h = W.row[static_cast<std::size_t>(i)];
		const std::size_t at = static_cast<std::size_t>(CopyScroll + i);
		const bool on = at < copies.size();
		Place(h, CopyX + BoxPad, CopyY + CopyH * i, CopyW - 2 * BoxPad, CopyH);
		if (on) Text(h, RowText(copies[at]));
		Vis(h, on);
		if (on && i == hovered) under = KeptOf(copies[at]);
	}
	if (under != nullptr) Place(W.hov, CopyX, CopyY + CopyH * hovered, CopyW, CopyH);
	Vis(W.hov, under != nullptr);
	DrawTip(under);
}

// ---- mouse -------------------------------------------------------------------------------------------------------------------
struct Ev { int kind; float x, y; int arg; };   // 0 press (arg 1 = Ctrl), 1 move, 2 wheel, 3 character, 4 key, 5 stop typing, 10 a button of the controller (x = 1: the stick)
std::mutex EvLock;
std::vector<Ev> Events;
std::atomic<bool> EvQueued {false};

auto HoldsItem() -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle item = D2RL::InvalidItemHandle;
	return InvSvc->getLocalPlayer(Ctx, &player) == D2RL::Inventory::Result::Success && InvSvc->getCursorItem(Ctx, player, &item) == D2RL::Inventory::Result::Success;
}
void Press(float x, float y, bool ctrl) {
	if (In(x, y, SearchX, LineY, SearchW, LineH)) {
		if (!Query.empty() && x >= SearchX + SearchW - 56) { Query.clear(); Page = 0; }
		Typing.store(true);
		return;
	}
	Typing.store(false);
	for (const auto& s : Buttons()) {
		if (!In(x, y, s.x, s.y, s.w, s.h)) continue;
		PushButton(s.act, s.arg);
		return;
	}
	if (In(x, y, PageX - ArrowW, LineY, ArrowW, LineH)) { --Page; return; }   // Draw keeps it in range
	if (In(x, y, PageX + PageW, LineY, ArrowW, LineH)) { ++Page; return; }
	if (HoldsItem()) {   // let go over the tab: it goes in, wherever the click is
		if (Clock::now() - SentAt >= std::chrono::milliseconds(700)) (void)PutHand();
		return;
	}
	if (const int row = RowAt(x, y); row >= 0) {
		if (!ctrl) return;   // a plain click never moves an item (Skorbis)
		if (Clock::now() - SentAt < std::chrono::milliseconds(700)) return;   // a double click: the list moved up, it would take the next copy too
		const auto copies = Chronicle::CopiesOf(Copies, Chosen);
		const std::size_t at = static_cast<std::size_t>(CopyScroll + row);
		if (at < copies.size()) if (const Kept* k = KeptOf(copies[at]); k != nullptr) TakeOut(*k);
		return;
	}
	const int cell = CellAt(x, y);
	if (cell < 0) return;
	const int place = Views[static_cast<std::size_t>(Page)].cells[static_cast<std::size_t>(cell)].place;
	const bool again = !ctrl && place == Chosen;
	Chosen = again ? -1 : place;   // a second click lets it go
	CopyScroll = 0;
	Note.clear();
	if (!ctrl) return;
	const auto copies = Chronicle::CopiesOf(Copies, Chosen);
	if (Only.load()) { if (!copies.empty()) Say(AtTheChest); return; }
	if (copies.size() == 1) { if (const Kept* k = KeptOf(copies[0]); k != nullptr) TakeOut(*k); }
	else if (copies.size() > 1) Say("Several copies: Ctrl + Left Click the one you want.");
}
void Key(int vk) {
	if (vk == VK_BACK) { Chronicle::DropLast(Query); Page = 0; }
	else if (vk == VK_ESCAPE) { Query.clear(); Page = 0; Typing.store(false); }
	else if (vk == VK_RETURN) {
		Typing.store(false);
		BuildViews();
		if (!Query.empty() && Views.size() == 1 && Views[0].cells.size() == 1) { Chosen = Views[0].cells[0].place; CopyScroll = 0; }
	}
}
void __cdecl HandleEvents(const D2RL::PluginContext*, void*) noexcept {
	EvQueued.store(false);
	try {
		std::vector<Ev> evs;
		{ std::lock_guard<std::mutex> g(EvLock); evs.swap(Events); }
		if (!Shown || !ModuleOn()) return;
		const int cell = CellAt(MouseX, MouseY), row = RowAt(MouseX, MouseY);
		bool changed = false;
		for (const auto& e : evs) {
			changed = changed || e.kind != 1;
			if (e.kind == 3) { if (Query.size() < 40) { Query += Chronicle::Utf8(static_cast<unsigned>(e.arg)); Page = 0; } continue; }
			if (e.kind == 4) { Key(e.arg); continue; }
			if (e.kind == 5) { Typing.store(false); continue; }
			if (e.kind == 10) { if (Pad) { PadPress(e.arg, e.x > 0); BuildViews(); PadSync(); } continue; }   // the next press of this round must see the new page
			MouseX = e.x; MouseY = e.y;
			if (e.kind == 0) Press(e.x, e.y, e.arg != 0);
			else if (e.kind == 2) { if (Chosen >= 0 && In(e.x, e.y, BoxX, BoxY, BoxW, BoxH)) CopyScroll += e.arg; else Page += e.arg > 0 ? 1 : -1; }
			if (e.kind == 2) { Page = (std::max)(0, Page); CopyScroll = (std::max)(0, CopyScroll); }
			if (e.kind != 1) BuildViews();   // the next click of this round must see the new page
		}
		Page = (std::max)(0, Page);
		if (changed || CellAt(MouseX, MouseY) != cell || RowAt(MouseX, MouseY) != row) Draw();   // a mouse move inside one place draws nothing
		SkTextSync();
	} catch (...) {}
}
void Queue(int kind, float x, float y, int arg) {
	{
		std::lock_guard<std::mutex> g(EvLock);
		if (kind == 1 && !Events.empty() && Events.back().kind == 1) Events.back() = {kind, x, y, arg};
		else Events.push_back({kind, x, y, arg});
	}
	if (!EvQueued.exchange(true) && threads->runOnUiThread(Ctx, HandleEvents, nullptr) != D2RL::Threads::Result::Success) EvQueued.store(false);
}
auto ToPanel(long cx, long cy, float& x, float& y) -> bool {   // true = on our plate or on the piece below it; the button slots beside that are not ours
	Screen s;
	{ std::lock_guard<std::mutex> g(ScrLock); s = Scr; }
	if (!s.on) return false;
	x = (static_cast<float>(cx) - s.x) * s.scale;
	y = (static_cast<float>(cy) - s.y) * s.scale;
	return In(x, y, PlateX, PlateY, PlateW, PlateH) || In(x, y, FootX, FootY, FootW, FootH);
}
// Only this tab: the tab bar takes no click. In the moment before our tab is the open one the whole window takes none (bar = not asked for that).
auto Closed(long cx, long cy, bool bar = false) -> bool {
	Screen s;
	{ std::lock_guard<std::mutex> g(ScrLock); s = Scr; }
	if (!s.only || !Only.load()) return false;
	const float x = (static_cast<float>(cx) - s.x) * s.scale, y = (static_cast<float>(cy) - s.y) * s.scale;
	return In(x, y, TabsX, TabsY, TabW * TabCount, TabH) || (!bar && !s.on && In(x, y, 0, 0, static_cast<int>(PanelW), PanelH));
}
auto TextWanted() noexcept -> bool { return Typing.load() && Shown; }
auto OnInput(const SkInput& in) noexcept -> bool {
	static bool upL = false, upR = false;   // the release belongs to the press we took
	float x = 0, y = 0;
	if (in.kind == SkIn::LUp) { const bool t = upL; upL = false; return t; }
	if (in.kind == SkIn::RUp) { const bool t = upR; upR = false; return t; }
	if (Covered.load()) {
		if (in.kind == SkIn::Move && MouseX >= 0) try { Queue(1, -1, -1, 0); } catch (...) {}
		// only this tab: the tab bar stays shut. The game's windows stand in the middle of the screen, far below it
		if ((in.kind == SkIn::LDown || in.kind == SkIn::RDown || in.kind == SkIn::Wheel) && Closed(in.x, in.y, true)) {
			(in.kind == SkIn::RDown ? upR : upL) = in.kind != SkIn::Wheel;
			return true;
		}
		return false;
	}
	if (TextWanted() && !StashSearchTyping(false)) {
		try {
			if (in.kind == SkIn::Char) { if (in.arg >= 32 && in.arg != 127) Queue(3, 0, 0, in.arg); return true; }
			if (in.kind == SkIn::KeyDown) { Queue(4, 0, 0, in.arg); return true; }
			if (in.kind == SkIn::KeyUp) return true;
			if (in.kind == SkIn::TextLost) { Queue(5, 0, 0, 0); return true; }
		} catch (...) {}
	}
	if ((in.kind == SkIn::LDown || in.kind == SkIn::RDown || in.kind == SkIn::Wheel) && Closed(in.x, in.y)) {
		if (in.kind == SkIn::LDown) { upL = true; if (Typing.load()) try { Queue(5, 0, 0, 0); } catch (...) {} }
		if (in.kind == SkIn::RDown) upR = true;
		return true;
	}
	if (in.kind > SkIn::Wheel || in.own) return false;
	const bool on = ToPanel(in.x, in.y, x, y);
	try {
		if (in.kind == SkIn::Move) { if (on || MouseX >= 0) Queue(1, on ? x : -1, on ? y : -1, 0); return false; }
		if (in.kind == SkIn::LDown && Typing.load() && !on) Queue(5, 0, 0, 0);   // a click beside the plate ends typing
		if (!on || StashSearchCovers(in.x, in.y)) return false;   // the page note editor can lie over our plate
		if (in.kind == SkIn::Wheel) { Queue(2, x, y, -in.arg); return true; }
		if (in.kind == SkIn::RDown) { upR = true; return true; }
		// everything on the plate is ours: a click must not reach the game's cube under it (an item in the hand stays there)
		if (in.kind == SkIn::LDown) { (void)StashSearchTyping(true); if (In(x, y, SearchX, LineY, SearchW, LineH)) Typing.store(true); Queue(0, x, y, in.ctrl ? 1 : 0); upL = true; return true; }
	} catch (...) {}
	return false;
}

// ---- poll --------------------------------------------------------------------------------------------------------------------
auto Visible(WH h) -> bool {
	D2RL::Widgets::State st {};
	return h != None && widgets->getWidgetState(Ctx, h, &st) == D2RL::Widgets::Result::Success && st.visible;
}
void Close() {
	Open = Shown = false;
	OnTab.store(false);
	PadLive.store(false); PadOurs.store(false); PadWay.store(0);
	CubeHidden = false;
	Typing.store(false);
	Covered.store(false);
	MouseX = MouseY = -1;
	std::lock_guard<std::mutex> g(ScrLock);
	Scr = {};
}
// The tab while our widgets are not in use: the stash is closed or parts are missing.
// The game shows all our parts when it builds the stash, "visible: false" in the layout or not, so they are put away here, best while the stash is
// still closed. Asked again on every poll: the handles stay good when the game builds a new stash. Looked for again every second (mouse <-> controller).
struct { WH panel = None, box = None, text = None, tabs = None; Clock::time_point at {}; } Off;
void DrawOff(WH panel, bool open) {
	if (panel == None) { Off = {}; return; }
	if (Off.panel != panel || Clock::now() - Off.at > std::chrono::seconds(1)) {
		Off = {};
		Off.panel = panel;
		Off.at = Clock::now();
		const auto find = [&](const char* name) { WH h = None; return widgets->findWidget(Ctx, panel, name, &h) == D2RL::Widgets::Result::Success ? h : None; };
		Off.box = find("ChTab"); Off.text = find("ChOff"); Off.tabs = find("BankTabs");
	}
	if (!Open && Visible(Off.box)) (void)widgets->setWidgetVisible(Ctx, Off.box, false);
	std::uint32_t tab = 0;
	const bool on = open && !Open && Off.text != None && widgets->getTabSelection(Ctx, Off.tabs, &tab) == D2RL::Widgets::Result::Success && tab == static_cast<std::uint32_t>(TabIndex);
	if (Off.text != None && Visible(Off.text) != on) (void)widgets->setWidgetVisible(Ctx, Off.text, on);
}
void Poll() {
	static bool tried = false;   // looked for our widgets since the stash opened
	WH panel = None;
	const bool vis = widgets->findPanel(Ctx, "BankExpansionLayout", &panel) == D2RL::Widgets::Result::Success && Visible(panel);
	if (!vis) {
		Close();
		tried = false;
		DrawOff(panel, false);
		return;
	}
	if (!Open) {
		if (tried) { DrawOff(panel, true); return; }
		tried = true;
		if (!Lookup(panel)) { if (W.box != None) Log(std::to_string(W.missing) + " widgets missing - install the data mod again."); return; }
		Open = true;
		DrawOff(panel, true);
		Page = CopyScroll = 0; Chosen = -1; Views.assign(1, {});
		LoadRunewordIds(); Filter_ = Chronicle::Filter::All;
		SkLargeFont::Refresh(Ctx, Overlay);
		SharedPages = 0; Note.clear(); Query.clear(); TipOf = D2RL::InvalidItemHandle; LastRead = {};
		if (!SkInputAdd(OnInput, TextWanted)) Log("could not watch the mouse - clicks will not react.");
		(void)SkCursorHook(StashSearchCursor);   // no hover on the game's cube under our plate (asks ChronicleCursor too)
	}
	std::uint32_t tab = 0;
	auto got = widgets->getTabSelection(Ctx, W.tabs, &tab);
	int want = -1;
	if (got == D2RL::Widgets::Result::Success) {
		const int now = static_cast<int>(tab);
		if (Only.load()) {   // it opened on the tab of the last time, or somebody found a way
			if (Before < 0) Before = now;
			if (now != TabIndex) want = TabIndex;
		} else if (Before >= 0) {   // the game kept our tab: the whole stash goes back to its own
			if (now == TabIndex && Before != TabIndex) want = Before;
			Before = -1;
		}
	}
	if (want >= 0) {
		const auto set = widgets->setTabSelection(Ctx, W.tabs, static_cast<std::uint32_t>(want));
		static int told = 0;
		if (set != D2RL::Widgets::Result::Success && told < 5) { ++told; Log("the stash tab could not be changed (result " + std::to_string(static_cast<unsigned>(set)) + ")."); }
		got = widgets->getTabSelection(Ctx, W.tabs, &tab);
	}
	if (got == D2RL::Widgets::Result::StaleHandle) { Close(); tried = false; return; }   // the game built the window again: look for the widgets again
	Shown = got == D2RL::Widgets::Result::Success && tab == static_cast<std::uint32_t>(TabIndex);
	OnTab.store(Shown);
	const bool on = ModuleOn();   // off: the tab is there all the same (data mod), Draw says so
	bool covered = false;
	for (const char* name : {"DropGoldModal", "ConfirmationModal", "TextInputModal"}) {
		WH h = None;
		covered = covered || (widgets->findPanel(Ctx, name, &h) == D2RL::Widgets::Result::Success && Visible(h));
	}
	Covered.store(covered);
	if (!Shown || !on || covered || StashSearchTyping(false)) Typing.store(false);
	{
		D2RL::Widgets::ScreenRect r {};
		const bool ok = widgets->getWidgetScreenRect(Ctx, W.bg, &r) == D2RL::Widgets::Result::Success && r.width > 1;
		std::lock_guard<std::mutex> g(ScrLock);
		Scr = {Shown && ok && !Pad, r.x, r.y, ok ? PanelW / r.width : 1, ok && !Pad && Only.load()};   // a click with the mouse brings the other stash anyway
	}
	Holding.store(Shown && HoldsItem());
	if (D2RL::Items::ItemInfo hand {}; Pad) HandKnown = Holding.load() && HandItem(hand) && PlaceOfItem(hand) >= 0;
	if (Shown && on) {
		{
			std::lock_guard<std::mutex> g(Answer.lock);
			if (Answer.fresh) { Say(Answer.text); Answer.fresh = false; }
		}
		if (ReadNow.exchange(false) || Clock::now() - LastRead > std::chrono::seconds(1)) ReadStash();
	}
	PadPoll(on);
	Draw();
}
std::atomic<bool> PollQueued {false};
void __cdecl PollUi(const D2RL::PluginContext*, void*) noexcept {
	PollQueued.store(false);
	try { Poll(); SkTextSync(); } catch (...) {}
}
void __cdecl OnFrame(const D2RL::PluginContext* c, const D2RL::Overlay::Frame*, void*) noexcept {
	static auto last = Clock::now();
	const auto now = Clock::now();
	const bool hurry = Only.load() && !OnTab.load();   // the other tab is on the screen for as short as possible
	if ((!hurry && now - last < std::chrono::milliseconds(100)) || PollQueued.exchange(true)) return;   // also with the module off: the tab says so
	last = now;
	if (threads->runOnUiThread(c, PollUi, nullptr) != D2RL::Threads::Result::Success) PollQueued.store(false);
}

// ---- console + options ---------------------------------------------------------------------------------------------------------
void __cdecl Report(const D2RL::PluginContext* c, void*) noexcept {
	const auto t = Chronicle::CountTotal(Count, -1);
	char line[400];
	std::snprintf(line, sizeof(line), "skchron: %s, module %s, stash %s%s, tab %s%s, %d widgets (%d missing), %d shared pages, new items go to %d down to %d, %zu items kept, %d of %d places filled",
		InitState.c_str(), ModuleOn() ? "on" : "off", Open ? "open" : "closed", Pad ? " (controller)" : "", Shown ? "shown" : "not shown", Only.load() ? " (the only one: Stash Anywhere)" : "", W.found, W.missing, SharedPages,
		SharedPages, Lowest(), Copies.size(), t.have, t.all);
	c->WriteConsoleMessage(line);
	c->LogInfo(line);
}
auto SkchronCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* cmd, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (cmd == nullptr || cmd->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	return threads->runOnUiThread(cmd->plugin, Report, nullptr) == D2RL::Threads::Result::Success ? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}
auto OptionItems() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		N("Lowest shared page", Sect, "lowest_page", "6", 1, 1000, 1, U::Int),
		X("New items fill the shared pages from the last one backwards,"),
		X("down to this page."),
		X("The tab counts the Chronicle items on all shared pages."),
		X("With more pages the new ones are filled first, items stay."),
		X("Copies are never merged: every item keeps its rolls and sockets."),
	};
}

// ---- service "chronicle-only" (chronicle_only_api.h), for Stash Anywhere of the QoL Bundle -----------------------------------------
auto __cdecl OnlyState() noexcept -> std::int32_t {
	if (!Works || !CanMove || !D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceSetTabSelectionFieldEnd)) return SkChronicleOnly::NoLoader;
	if (!ModuleOn()) return SkChronicleOnly::ModuleOff;
	WH panel = None, h = None;
	if (widgets->findPanel(Ctx, "BankExpansionLayout", &panel) != D2RL::Widgets::Result::Success) return SkChronicleOnly::NotSeen;
	if (widgets->findWidget(Ctx, panel, "ChTab", &h) != D2RL::Widgets::Result::Success) return SkChronicleOnly::NoTab;
	if (Open) return SkChronicleOnly::Usable;
	// every part there? Looked for as at the opening (Poll does it again then); what was found once stays
	static WH looked = None;
	static bool good = false;
	static Clock::time_point at {};
	if (looked != panel || (!good && Clock::now() - at > std::chrono::seconds(1))) {
		try { good = Lookup(panel); } catch (...) { good = false; }
		looked = panel;
		at = Clock::now();
	}
	return good ? SkChronicleOnly::Usable : SkChronicleOnly::OldMod;
}
auto __cdecl OnlyOpened() noexcept -> std::int32_t {
	const auto state = OnlyState();
	if (state == SkChronicleOnly::Usable) try { Poll(); } catch (...) {}
	return state;
}
void __cdecl OnlySet(bool on) noexcept { Only.store(on); }
auto __cdecl OnlyShown() noexcept -> bool { return Open && Shown && ModuleOn(); }
auto __cdecl OnlyHand(std::uint32_t item, std::uint32_t cell) noexcept -> bool { return item != 0 && HandTicket.load() == Ticket(item, cell); }
auto __cdecl OnlyMoving() noexcept -> bool { return Moving; }
const SkChronicleOnly::Table OnlyApi {sizeof(SkChronicleOnly::Table), OnlyState, OnlySet, OnlyOpened, OnlyShown, OnlyHand, OnlyMoving};
void PublishOnly(const D2RL::PluginContext* context) {
	const D2RL::PluginCommunicationService* comm = nullptr;
	D2RL::PluginCommunication::PublishServiceRequest rq {};
	rq.structSize     = D2RL::PluginCommunication::PublishServiceRequestSize;
	rq.name           = SkChronicleOnly::ServiceName;
	rq.serviceVersion = SkChronicleOnly::Version;
	rq.tableSize      = sizeof(SkChronicleOnly::Table);
	rq.table          = &OnlyApi;
	if (context->QueryService(&comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)
		|| comm->publishService(context, &rq) != D2RL::PluginCommunication::Result::Success) Log("service chronicle-only NOT published - Stash Anywhere can not open this tab alone.");
}

}  // namespace

auto ChronicleOnly() noexcept -> bool { return Only.load(); }

// Asked of the layout, not of the module: the data mod can bring the fifth tab while the module is off.
auto ChronicleTabWidth(int normal) noexcept -> int {
	WH panel = None, h = None;
	return Ctx != nullptr && widgets->findPanel(Ctx, "BankExpansionLayout", &panel) == D2RL::Widgets::Result::Success
		&& widgets->findWidget(Ctx, panel, "ChTab", &h) == D2RL::Widgets::Result::Success ? TabW : normal;
}
// The stash search counts 0 Personal, 1 Shared, 2 Socketables, 3 Materials, 4 Chronicle; on the bar ours is the third.
auto ChronicleTabNow(int fourTabs) noexcept -> int {
	WH panel = None, h = None;
	std::uint32_t tab = 0;
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetTabSelectionFieldEnd) || ChronicleTabWidth(0) != TabW
		|| widgets->findPanel(Ctx, "BankExpansionLayout", &panel) != D2RL::Widgets::Result::Success
		|| widgets->findWidget(Ctx, panel, "BankTabs", &h) != D2RL::Widgets::Result::Success
		|| widgets->getTabSelection(Ctx, h, &tab) != D2RL::Widgets::Result::Success) return fourTabs;
	return tab == static_cast<std::uint32_t>(TabIndex) ? 4 : tab > static_cast<std::uint32_t>(TabIndex) ? static_cast<int>(tab) - 1 : static_cast<int>(tab);
}
auto ChronicleTabOnBar(int tab) noexcept -> int { return ChronicleTabWidth(0) == TabW ? Chronicle::TabOnBar(tab) : tab; }
auto ChronicleCursor(long& cx, long& cy) noexcept -> bool {
	float x = 0, y = 0;
	if (Holding.load() || Covered.load() || !ToPanel(cx, cy, x, y)) return false;
	Screen s;
	{ std::lock_guard<std::mutex> g(ScrLock); s = Scr; }
	cx = static_cast<long>(s.x + PanelW * 0.5f / s.scale);   // the panel's title strip: nothing to hover there
	cy = static_cast<long>(s.y + 40.0f / s.scale);
	return true;
}

auto ChronicleTabInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Chronicle Tab",
		.desc = "A place for every unique, set, runeword",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = OptionItems,
		.dataPanel = "BankExpansionLayout",
		.dataWidget = "ChTab",
	});
	if (!context->RegisterConsoleCommand("skchron", SkchronCommand, "Skorbis: Chronicle Tab state.")) Log("console command skchron could not be registered.");
	PublishOnly(context);   // also when the tab can not work here: the service says why
	auto off = [](const char* why) { InitState = std::string("off, ") + why; Log(InitState + "."); return false; };
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetTabSelectionFieldEnd)) return off("needs D2RLoader 1.4.2 or newer");
	if (context->QueryService(&InvSvc) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasInventoryServiceField(InvSvc, static_cast<std::uint32_t>(offsetof(D2RL::InventoryService, getContainerInfo) + sizeof(D2RL::Inventory::GetContainerInfoFn))))
		return off("no inventory service");
	if (context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceTooltipFieldEnd)) return off("no item service");
	CanMove = D2RL::HasItemServiceCapability(ItemSvc, D2RL::Items::ItemServiceCapability::SharedStashWrite);
	if (context->QueryService(&Loc) != D2RL::ServiceQueryResult::Success || !D2RL::HasLocalizationServiceField(Loc, D2RL::LocalizationServiceRequiredSize)) Loc = nullptr;
	if (context->QueryService(&Clicks) == D2RL::ServiceQueryResult::Success && D2RL::HasItemInteractionServiceField(Clicks, D2RL::ItemInteractionServiceRequiredSize)) {
		const D2RL::ItemInteractions::ItemInteractionListener l {D2RL::ItemInteractions::ItemInteractionListenerSize, 0, 0, 0, OnItemClick, nullptr,
			D2RL::Items::ContainerBit(ItemContainer::Inventory), 0};
		D2RL::ItemInteractions::ListenerHandle h = D2RL::ItemInteractions::InvalidHandle;
		if (Clicks->registerListener(context, &l, &h) != D2RL::ItemInteractions::Result::Success) Log("the click listener was refused - items can only be taken out.");
	} else Log("no click service - items can only be taken out.");
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)) return off("no overlay service");
	const D2RL::Overlay::CallbackRegistration cb {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, -24, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &cb, &FrameCb) != D2RL::Overlay::Result::Success) return off("no overlay clock");
	PadStart();
	Works = true;
	InitState = CanMove ? "ready" : "ready, view only (this loader cannot move items to the shared stash)";
	Log(InitState + " (console skchron).");
	return true;
}

void ChronicleTabUnload() noexcept {
	Works = false;
	Only.store(false);
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle) (void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
	FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	PadStop();
	Close();
}
