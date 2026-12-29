// Skorbis Merc Bundle - what the player sees of several mercenaries (part of several_mercs.cpp, only while that is on):
//
//   portraits   one per living mercenary side by side, summons after them. The game draws "the" mercenary into the next free place of
//               its portrait row; we let it do that once per mercenary, so picture, name, life bar and summons are the game's own.
//               The name of the one the window shows is gold. Right click = his window, a potion dropped on a portrait = he drinks,
//               mouse over it = name, type, level, life. A left click does nothing (in the game the character would walk there).
//   page bar    in the mercenary window: "Merc 2 / 5 - Name" (which one, the maximum) with two arrows, mouse wheel, the list opens over the name (a click keeps it)
//               of all, free places as "Not hired".
//               The widgets are made by the data mod (d2rmm/mod.js severalBar), hidden until this file shows them.
//   dead one    in the window: dark, "Mercenary - Dead", life 0, his gear can be read but not moved. Are all dead, the window's own key opens it all the same.
//   lists       resurrect, dismiss, "Dismiss Name?" (yes / no) in a panel of our own, "who leaves?" over the hire window.
//   Unsummon    the right skill is Unsummon and the mouse is on a mercenary: "Dismiss Name" above him, right click asks.
// With fewer than two mercenaries everything but the page bar is as in the normal game. Every text: several_texts.h.

#include "large_font.h"
#include "merc.h"
#include "several_texts.h"

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <tuple>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

namespace Mut = D2RL::Mutations;
namespace Wid = D2RL::Widgets;
namespace Tab = D2RL::DataTables;
namespace Ovl = D2RL::Overlay;
using D2RL::Input::InputEvent;
using D2RL::Input::InputEventKind;
using D2RL::Input::InputEventResult;
using D2RL::Input::MouseButton;

constexpr std::uint32_t NoUnit = 0xFFFFFFFFU;
constexpr int           Most   = 5;

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::MutationService*  Mutation = nullptr;
const D2RL::WidgetService*    Widgets = nullptr;
const D2RL::OverlayService*   Draw    = nullptr;
const D2RL::PanelService*     Panels  = nullptr;
const D2RL::StatService*      Stats   = nullptr;
const D2RL::SkillService*     Skills  = nullptr;
const D2RL::LocalizationService* Words = nullptr;

auto Ms() -> std::uint64_t { return GetTickCount64(); }
void Log(const std::string& text) { Ctx->LogInfo(("Mercenary portraits: " + text).c_str()); }

// ---- what we know about each one: read on the host, shown on the player's side ----------------------------------------------------------

struct Card { std::uint32_t unit = NoUnit, classId = 0; int level = 0, life = 0, maxLife = 0, items = 0; std::string name, type, icon; };
std::mutex                 CardLock;
std::vector<Card>          Cards;              // under CardLock
std::atomic<std::uint64_t> CardsAskedAt {0};

auto Number(const Tab::RowView& row, Tab::TableId table, const std::string& name, std::int64_t& out) -> bool {
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	if (Tables->getColumnInfo(Ctx, table, name.c_str(), &column) != Tab::Result::Success) return false;
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	if (Tables->readColumn(Ctx, &row, &column, &value) != Tab::Result::Success) return false;
	out = column.size == 1 ? static_cast<std::uint8_t>(value.integer) : column.size == 2 ? static_cast<std::uint16_t>(value.integer) : value.integer;
	return true;
}

auto Ascii(const Tab::RowView& row, Tab::TableId table, const std::string& name) -> std::string {
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	if (Tables->getColumnInfo(Ctx, table, name.c_str(), &column) != Tab::Result::Success || column.type != Tab::ColumnType::Ascii) return "";
	char text[128] {};
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	value.text       = text;
	value.textSize   = sizeof(text);
	return Tables->readColumn(Ctx, &row, &column, &value) == Tab::Result::Success ? text : "";
}

// his type ("Rogue") and his portrait, from monstats.txt and pettype.txt of the game he is in
void ReadTables(Tab::Bank bank, Card& card) {
	if (Tables == nullptr) return;
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	std::int64_t          value  = 0;
	constexpr std::size_t NameAt = 0x36;   // the string id of NameStr in a loaded monstats row; the loader can not read this column
	if (Words != nullptr && Tables->getRow(Ctx, bank, Tab::TableId::MonStats, card.classId, &row) == Tab::Result::Success && row.row != nullptr && row.rowSize >= NameAt + 2) {
		char          text[128] {};
		std::uint32_t need = 0;
		std::uint16_t name = 0;
		std::memcpy(&name, static_cast<const unsigned char*>(row.row) + NameAt, sizeof(name));
		if (Words->getStringById(Ctx, name, text, sizeof(text), &need) == D2RL::Localization::Result::Success) card.type = text;
	}
	row = {};
	row.structSize = Tab::RowViewSize;
	if (Tables->getRow(Ctx, bank, Tab::TableId::PetType, 7, &row) != Tab::Result::Success) return;
	card.icon = Ascii(row, Tab::TableId::PetType, "baseicon");
	for (int i = 1; i <= 4; ++i) {
		const std::string icon = Ascii(row, Tab::TableId::PetType, "micon" + std::to_string(i));
		if (!icon.empty() && Number(row, Tab::TableId::PetType, "mclass" + std::to_string(i), value) && value == card.classId) {
			card.icon = icon;
			break;
		}
	}
}

void __cdecl ReadCards(const D2RL::PluginContext*, void*) noexcept {
	try {
		D2RL::UnitHandle   self   = D2RL::InvalidUnitHandle;
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		if (Units->getLocalPlayer(Ctx, &self) != D2RL::Units::Result::Success || Units->toPlayerHandle(Ctx, self, &player) != D2RL::Units::Result::Success) return;
		std::vector<ListedMerc> listed;
		(void)Units->withNativePlayer(Ctx, player, [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept {
			try {
				*static_cast<std::vector<ListedMerc>*>(user) = SeveralList(unit);
			} catch (...) {
			}
		}, &listed);
		D2RL::Units::UnitInfo info {};
		info.structSize = D2RL::Units::UnitInfoSize;
		const bool        banked = Units->getUnitInfo(Ctx, self, &info) == D2RL::Units::Result::Success;
		std::vector<Card> cards;
		for (const Merc& merc : FindMercs(Ctx)) {
			const auto it = std::find_if(listed.begin(), listed.end(), [&](const ListedMerc& one) { return one.unit == merc.id; });
			if (it == listed.end()) continue;
			Card card;
			card.unit    = merc.id;
			card.classId = merc.classId;
			card.name    = it->name;
			std::int32_t level = 0;
			if (Stats->readStat(Ctx, merc.unit, 12, 0, D2RL::Stats::ValueKind::Effective, &level) == D2RL::Stats::Result::Success) card.level = level;
			D2RL::Stats::StatVitals vitals {};
			vitals.structSize = D2RL::Stats::StatVitalsSize;
			if (Stats->readVitals(Ctx, merc.unit, &vitals) == D2RL::Stats::Result::Success) {
				card.life    = vitals.life >> 8;   // 1/256 points
				card.maxLife = vitals.maxLife >> 8;
			}
			if (banked) ReadTables(info.bank, card);
			card.items = static_cast<int>(GearOf(Ctx, merc).size());
			cards.push_back(std::move(card));
		}
		std::lock_guard<std::mutex> guard(CardLock);
		Cards = std::move(cards);
	} catch (...) {
	}
}

void AskForCards(std::uint64_t maxAge) {
	const std::uint64_t now = Ms();
	if (now - CardsAskedAt.load() < maxAge) return;
	CardsAskedAt.store(now);
	(void)Threads->runOnGameThread(Ctx, ReadCards, nullptr);
}

auto CardOf(std::uint32_t unit) -> Card {
	std::lock_guard<std::mutex> guard(CardLock);
	for (const Card& card : Cards) if (card.unit == unit) return card;
	return {};
}

auto LevelType(const Card& card) -> std::string { return Txt::Fill(Txt::LevelType, {std::to_string(card.level), card.type}); }

auto Percent(const Card& card) -> int {
	return card.maxLife > 0 ? std::clamp(static_cast<int>(std::ceil(100.0 * card.life / card.maxLife)), 0, 100) : 100;
}

// ---- the portraits ----------------------------------------------------------------------------------------------------------------------
// Build 3.4.95032. The portrait panel: +0x168 places for other players (7), +0x16C all places (16), +0x1D0 the next free one, +0x1C8 the
// mercenary's widget, +0x1D4 since when the mouse is on it, +0x1A4 the gold text colour (16 bytes), +0x1B4 the colour of the names.

constexpr std::uint64_t PortraitRva = 0x1E78B0, DropRva = 0x1E71C0, HoverRva = 0x1E7160;
constexpr unsigned char PortraitBytes[16] = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x41, 0x54, 0x41, 0x56, 0x48, 0x81, 0xEC, 0xE0, 0x00, 0x00};
constexpr unsigned char DropBytes[16]     = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xD9};
constexpr unsigned char HoverBytes[16]    = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF9, 0xE8, 0xDE, 0xEF};

using PortraitFn = std::uint64_t(__fastcall*)(unsigned char* panel);
using DropFn     = void(__fastcall*)(unsigned char* panel, void* message);
using HoverFn    = char(__fastcall*)(unsigned char* panel);

PortraitFn  NextPortrait = nullptr;
DropFn      NextDrop     = nullptr;
bool        PortraitsIn  = false;
std::string PortraitsWhy = "not started";

// UI thread only
std::uint32_t HoverUnit  = NoUnit;
int           HoverPlace = 0;      // 0 = the first portrait of the row
std::uint64_t DrawnAt    = 0;      // the row was drawn: the panel is there and nothing covers it

auto Hovered() -> std::uint32_t { return Ms() - DrawnAt < 150 ? HoverUnit : NoUnit; }

template <typename T>
auto At(unsigned char* panel, std::size_t offset) -> T& { return *reinterpret_cast<T*>(panel + offset); }

auto __fastcall PortraitWrap(unsigned char* panel) noexcept -> std::uint64_t {
	try {
		const SeenMercs seen = SeveralLive() ? SeveralSeen() : SeenMercs {};
		if (seen.all.size() < 2) {
			HoverUnit = NoUnit;
			return NextPortrait(panel);
		}
		std::uint64_t  any = 0;
		std::uint32_t  hoverUnit = NoUnit;
		unsigned char* hoverWidget = nullptr;
		const int      first = At<int>(panel, 0x1D0);
		unsigned char  names[16], gold[16];
		std::memcpy(names, panel + 0x1B4, sizeof(names));
		std::memcpy(gold, panel + 0x1A4, sizeof(gold));
		for (const SeenMerc& merc : seen.all) {
			const int place = At<int>(panel, 0x1D0);
			if (merc.dead || place >= At<int>(panel, 0x16C)) continue;
			if (merc.unit == seen.shown) std::memcpy(panel + 0x1B4, gold, sizeof(gold));
			SeveralAsClient(merc.unit, [&] { any |= NextPortrait(panel) & 0xFF; });
			std::memcpy(panel + 0x1B4, names, sizeof(names));
			if (At<int>(panel, 0x1D0) == place) continue;   // the player's side does not have him now
			unsigned char* const widget = At<unsigned char*>(panel, 0x1C8);
			if (widget == nullptr || reinterpret_cast<HoverFn>(Ctx->exeBase + HoverRva)(panel) == 0) continue;
			hoverUnit   = merc.unit;
			hoverWidget = widget;
			HoverPlace  = place - first;
			At<float>(widget, 0x94) = 1.0F;   // bright, as the game does it
		}
		if (hoverWidget != nullptr) At<unsigned char*>(panel, 0x1C8) = hoverWidget;   // a dropped potion asks this one
		At<int>(panel, 0x1D4) = 0;   // never the game's own tooltip: it covers the next portraits and names nobody
		HoverUnit = hoverUnit;
		DrawnAt   = Ms();
		return any;
	} catch (...) {
		return 0;
	}
}

// an item is dropped on the portrait (the widget at +0x1C8): the game asks its lookup who gets it
void __fastcall DropWrap(unsigned char* panel, void* message) noexcept {
	const std::uint32_t unit = Hovered();
	if (unit == NoUnit) {
		NextDrop(panel, message);
		return;
	}
	SeveralAsClient(unit, [&] { NextDrop(panel, message); });
}

auto InstallPortraits() -> std::string {
	if (!GameHas(Ctx, PortraitRva, PortraitBytes) || !GameHas(Ctx, DropRva, DropBytes) || !GameHas(Ctx, HoverRva, HoverBytes)) return "the game's portrait functions are not the ones of build 3.4.95032, or another plugin changed them";
	Mut::TransactionHandle transaction = Mut::InvalidTransactionHandle;
	if (Mutation->beginTransaction(Ctx, &transaction) != Mut::Result::Success) return "the loader takes no change now";
	struct Wrap { std::uint64_t rva; void* wrapper; void** next; Mut::OperationHandle operation; };
	std::array<Wrap, 2> wraps {{
		{PortraitRva, reinterpret_cast<void*>(&PortraitWrap), reinterpret_cast<void**>(&NextPortrait), Mut::InvalidOperationHandle},
		{DropRva, reinterpret_cast<void*>(&DropWrap), reinterpret_cast<void**>(&NextDrop), Mut::InvalidOperationHandle},
	}};
	auto r = Mut::Result::Success;
	for (auto& wrap : wraps) {
		Mut::FunctionWrapRequest request {};
		request.structSize  = Mut::FunctionWrapRequestSize;
		request.functionRva = wrap.rva;
		request.wrapper     = wrap.wrapper;
		if (r == Mut::Result::Success) r = Mutation->stageFunctionWrap(Ctx, transaction, &request, &wrap.operation);
	}
	Mut::CommitResult result {};
	result.structSize = Mut::CommitResultSize;
	if (r == Mut::Result::Success) r = Mutation->commit(Ctx, transaction, &result);
	if (r != Mut::Result::Success) {
		(void)Mutation->cancelTransaction(Ctx, transaction);
		return "the loader refused the wraps (result " + std::to_string(static_cast<unsigned>(r)) + ")";
	}
	for (auto& wrap : wraps) {
		if (Mutation->getFunctionWrapNext(Ctx, transaction, wrap.operation, wrap.next) != Mut::Result::Success || *wrap.next == nullptr) {
			(void)Mutation->revertTransaction(Ctx, transaction);
			return "the loader gave no way back into the game";
		}
	}
	return "";
}

// ---- the tooltip of a portrait, under the row ---------------------------------------------------------------------------------------------

Ovl::FontHandle Font = Ovl::InvalidFontHandle;
std::uint64_t   FontAskedAt = 0;

// the option Large Font Mode can change at any time while these texts are drawn
auto Room(int units) -> float {
	static std::uint64_t readAt = 0;
	if (Ms() - readAt > 1000) { readAt = Ms(); SkLargeFont::Refresh(Ctx, Draw); }
	return static_cast<float>(SkLargeFont::Room(units, SkLargeFont::FreePercent.load()));
}

auto FontReady() -> bool {
	if (Font == Ovl::InvalidFontHandle) {
		if (Ms() - FontAskedAt < 2000) return false;
		FontAskedAt = Ms();
		Ovl::FontDescription want {};
		want.structSize = Ovl::FontDescriptionSize;
		want.source     = Ovl::FontSource::GameFace;
		want.name       = "Exocet";
		if (Draw->createFont(Ctx, &want, &Font) != Ovl::Result::Success) {
			Font = Ovl::InvalidFontHandle;
			return false;
		}
	}
	return true;
}

auto Tooltip(const Ovl::Frame& frame, std::uint32_t unit) -> bool {
	if (!FontReady()) return false;
	AskForCards(250);
	const Card card = CardOf(unit);
	if (card.unit == NoUnit) return false;
	struct Line { std::string text; Ovl::Color color; };
	const Ovl::Color white {1, 1, 1, 1}, gold {0.78F, 0.70F, 0.47F, 1}, grey {0.55F, 0.55F, 0.55F, 1};
	const Line lines[] = {
		{card.name, white}, {LevelType(card), gold},
		{Txt::Fill(Txt::Life, {std::to_string(card.life), std::to_string(card.maxLife)}), white},
		{Txt::TipPotion, grey}, {Txt::TipRightClick, grey},
	};
	const float    s = frame.screenHeight / 2160.0F;   // the size of the HD layouts
	Ovl::TextStyle style {};
	style.structSize   = Ovl::TextStyleSize;
	style.size         = Room(30) * s;
	style.alignment    = Ovl::TextAlignment::Center;
	style.shadowColor  = {0, 0, 0, 0.9F};
	style.shadowOffset = {1.5F * s, 1.5F * s};
	float wide = 0;
	for (const Line& line : lines) {
		Ovl::Rect bounds {};
		if (Draw->measureStyledText(Ctx, Font, line.text.c_str(), static_cast<std::uint32_t>(line.text.size()), &style, &bounds) == Ovl::Result::Success) wide = (std::max)(wide, bounds.right - bounds.left);
	}
	const float step = Room(40) * s, left = (46 + 175 * HoverPlace) * s, top = 225 * s, right = left + wide + 44 * s, bottom = top + step * static_cast<float>(std::size(lines)) + 22 * s;
	const Ovl::FilledRectangleRequest box {Ovl::FilledRectangleRequestSize, 0, frame.canvas, {left, top, right, bottom}, {0, 0, 0, 0.85F}, 0.0F, 0};
	(void)Draw->drawFilledRectangle(Ctx, &box);
	float y = top + 12 * s;
	for (const Line& line : lines) {
		style.color = line.color;
		const Ovl::Point where {(left + right) / 2, y};
		(void)Draw->drawStyledText(Ctx, frame.canvas, Font, line.text.c_str(), static_cast<std::uint32_t>(line.text.size()), &where, &style);
		y += step;
	}
	return true;
}

// ---- the page bar and the list (widgets of the data mod) --------------------------------------------------------------------------------------

constexpr int RowHeight = 87, ListPad = 9, ListWidth = 697, ListBottom = 1566, BarX = 232, OutsideX = -6000;   // = d2rmm/mod.js severalBar

// picking somebody fills the window again: not in the middle of a frame or a click
void __cdecl Step(const D2RL::PluginContext*, void* user) noexcept { SeveralStep(static_cast<int>(reinterpret_cast<std::intptr_t>(user))); }

void Later(D2RL::Threads::Callback call, std::intptr_t value) { (void)Threads->runOnUiThread(Ctx, call, reinterpret_cast<void*>(value)); }

void __cdecl PickOne(const D2RL::PluginContext* context, void* user) noexcept;   // below

struct RowHandles { Wid::WidgetHandle row, hover, shown, picture, number, name, nameDead, type, typeDead, life, lifeMid, lifeLow, dead, free, freeNumber, freeText; };
struct {
	Wid::WidgetHandle window = 0, bar = 0, text = 0, textOpen = 0, left = 0, right = 0, list = 0, title = 0, life = 0, deadLook = 0, deadTitle = 0, deadLife = 0;
	std::vector<Wid::WidgetHandle>   slots;   // his gear
	std::array<Wid::WidgetHandle, 3> frames {};
	std::array<RowHandles, Most>     rows {};
} W;

bool          BarOn = false, ListOpen = false, DeadOn = false;   // what is on the screen
bool          ListPinned = false, ListHush = false, OverBar = false;   // the list was opened by a click and stays; it was just closed by one; the mouse is on the bar or the list
std::uint64_t NameSince = 0, OverLast = 0;                           // the mouse is on the name since (0 = it is not); was on the bar or the list the last time
bool          BarPlaced = false, ListPlaced = false;                 // where the widgets stand, also while the window is closed
int           TitleX = 0, LifeX = 0;                                  // the places of the game's own title and life
std::string   DeadPainted;
std::uint64_t LockedClickAt = 0;
int           ListRows = 0;                      // also the free places
int           MouseRow = -1;                     // 0 = the first mercenary
std::string   Painted;                           // what the widgets show now
std::uint64_t SteppedAt = 0;
std::uint32_t InWindow = NoUnit;                 // whose gear the open window read
std::uint64_t OpenAt = 0;                        // the window was open then; with a controller picking another one closes and opens it
std::vector<std::uint32_t> ListUnits;

auto Find(Wid::WidgetHandle parent, const std::string& name) -> Wid::WidgetHandle {
	Wid::WidgetHandle handle = Wid::InvalidHandle;
	return parent != Wid::InvalidHandle && Widgets->findWidget(Ctx, parent, name.c_str(), &handle) == Wid::Result::Success ? handle : Wid::InvalidHandle;
}

// false = the data mod has no page bar (older one)
auto FindWidgets() -> bool {
	// the game builds the window new for a controller: what we know is gone then
	if (Wid::Rect rect {}; W.bar != Wid::InvalidHandle && W.rows[Most - 1].dead != Wid::InvalidHandle && Widgets->getWidgetRect(Ctx, W.bar, &rect) == Wid::Result::Success) return true;
	if (Widgets->findPanel(Ctx, "HirelingInventoryPanel", &W.window) != Wid::Result::Success) return false;
	W.bar      = Find(W.window, "SkorbisMercBar");
	W.text     = Find(W.bar, "SkorbisMercBarText");
	W.textOpen = Find(W.bar, "SkorbisMercBarTextOpen");
	W.left     = Find(W.bar, "SkorbisMercBarLeft");
	W.right    = Find(W.bar, "SkorbisMercBarRight");
	W.list     = Find(W.window, "SkorbisMercList");
	W.title     = Find(W.window, "Title");
	W.life      = Find(W.window, "HPStat");
	W.deadLook  = Find(W.window, "SkorbisMercDead");
	W.deadTitle = Find(W.deadLook, "SkorbisMercDeadTitle");
	W.deadLife  = Find(W.deadLook, "SkorbisMercDeadLife");
	W.slots.clear();
	for (const char* place : {"head", "torso", "right_arm", "left_arm", "gloves", "belt", "feet", "neck", "right_hand", "left_hand"})
		if (const Wid::WidgetHandle slot = Find(W.window, std::string("slot_") + place); slot != Wid::InvalidHandle) W.slots.push_back(slot);
	for (std::size_t i = 0; i < W.frames.size(); ++i) W.frames[i] = Find(W.list, "SkorbisMercListFrame" + std::to_string(i));
	for (int i = 0; i < Most; ++i) {
		const std::string n = "SkorbisMercRow" + std::to_string(i);
		RowHandles&       r = W.rows[static_cast<std::size_t>(i)];
		r.row = Find(W.list, n);
		r.hover = Find(r.row, n + "Hover");
		r.shown = Find(r.row, n + "Shown");
		r.picture = Find(r.row, n + "Picture");
		r.number = Find(r.row, n + "Number");
		r.name = Find(r.row, n + "Name");
		r.nameDead = Find(r.row, n + "NameDead");
		r.type = Find(r.row, n + "Type");
		r.typeDead = Find(r.row, n + "TypeDead");
		r.life = Find(r.row, n + "Life");
		r.lifeMid = Find(r.row, n + "LifeMid");
		r.lifeLow = Find(r.row, n + "LifeLow");
		r.dead = Find(r.row, n + "Dead");
		r.free = Find(r.row, n + "Free");
		r.freeNumber = Find(r.free, n + "FreeNumber");
		r.freeText = Find(r.free, n + "FreeText");
	}
	return W.bar != Wid::InvalidHandle && W.rows[Most - 1].dead != Wid::InvalidHandle;
}

void Show(Wid::WidgetHandle handle, bool visible) { (void)Widgets->setWidgetVisible(Ctx, handle, visible); }
void Text(Wid::WidgetHandle handle, const std::string& text) { (void)Widgets->setText(Ctx, handle, text.c_str()); }

// the layout keeps the bar and the list far outside the screen (the game shows hidden widgets again when it opens the window)
void Place(Wid::WidgetHandle handle, bool in, int x = BarX) {
	Wid::Rect rect {};
	if (Widgets->getWidgetRect(Ctx, handle, &rect) != Wid::Result::Success) return;
	rect.x = in ? x : OutsideX;
	(void)Widgets->setWidgetRect(Ctx, handle, &rect);
}

auto IsIn(Wid::WidgetHandle handle) -> bool {
	Wid::Rect rect {};
	return Widgets->getWidgetRect(Ctx, handle, &rect) == Wid::Result::Success && rect.x == BarX;
}

// The skill icons (Skill0 .. Skill5, data mod: one row 88 apart, laid out for 3 in the middle) in a centred row, as many as the game
// shows. The Skorbis UI Bundle plugin does the same (merc_tips.cpp CentreSkills): this runs only while it is not loaded, so the two
// never move the icons at the same time.
void CentreSkillsAlone() {
	static constexpr int Centre = 582, Step = 88, Width = 78;   // 455 + (2 * 88 + 78) / 2; the icon is 0.6 x 130
	static const bool uiThere = GetModuleHandleW(L"d2rl-skorbis-ui-bundle.dll") != nullptr;
	static std::uint64_t doneAt = 0;
	if (uiThere || Ms() - doneAt < 100) return;
	doneAt = Ms();
	Wid::WidgetHandle window = Wid::InvalidHandle;
	// neither our window (Skill5) nor the one for mouse and keyboard (Title): the game's controller window, its icons have places of their own
	if (Widgets->findPanel(Ctx, "HirelingInventoryPanel", &window) != Wid::Result::Success || (Find(window, "Skill5") == Wid::InvalidHandle && Find(window, "Title") == Wid::InvalidHandle)) return;
	std::array<Wid::WidgetHandle, 6> shown {};
	int count = 0;
	for (int i = 0; i < 6; ++i) {
		const Wid::WidgetHandle icon = Find(window, "Skill" + std::to_string(i));
		Wid::State state {};
		if (icon != Wid::InvalidHandle && Widgets->getWidgetState(Ctx, icon, &state) == Wid::Result::Success && state.visible) shown[static_cast<std::size_t>(count++)] = icon;
	}
	int x = Centre - (count * Width + (count - 1) * (Step - Width)) / 2;
	for (int i = 0; i < count; ++i, x += Step) {
		Wid::Rect rect {};
		if (Widgets->getWidgetRect(Ctx, shown[static_cast<std::size_t>(i)], &rect) != Wid::Result::Success || rect.x == x) continue;
		rect.x = x;
		(void)Widgets->setWidgetRect(Ctx, shown[static_cast<std::size_t>(i)], &rect);
	}
}

auto UiFlags(bool& windowOpen) -> std::uint32_t {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	windowOpen = false;
	if (Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success) return D2RL::Panels::UiPauseMenuOpen;
	windowOpen = (state.openStockPanels >> static_cast<unsigned>(D2RL::Panels::StockPanel::HirelingInventory) & 1) != 0;
	return state.flags;
}

void PaintRow(int place, int count, const SeenMerc& merc, bool shown) {
	const RowHandles& r    = W.rows[static_cast<std::size_t>(count - 1 - place)];   // row 0 is the lowest one
	const Card        card = CardOf(merc.unit);
	const int         life = Percent(card);
	const std::string type = LevelType(card), percent = std::to_string(life) + "%";
	Show(r.free, false);
	Show(r.number, true);
	Show(r.picture, true);
	Show(r.hover, MouseRow == place && !shown);
	Show(r.shown, shown);
	Text(r.number, std::to_string(place + 1));
	const auto one = [&](Wid::WidgetHandle handle, const std::string& text, bool visible) {
		if (visible) Text(handle, text);
		Show(handle, visible);
	};
	one(r.name, card.name, !merc.dead);
	one(r.nameDead, card.name, merc.dead);
	one(r.type, type, !merc.dead);
	one(r.typeDead, type, merc.dead);
	one(r.life, percent, !merc.dead && life >= 67);
	one(r.lifeMid, percent, !merc.dead && life >= 34 && life < 67);
	one(r.lifeLow, percent, !merc.dead && life < 34);
	one(r.dead, Txt::Dead, merc.dead);
	if (!card.icon.empty()) {
		const Wid::Rect box {60, 7, 72, 72};
		(void)Widgets->setImageSprite(Ctx, r.picture, ("HIREABLES/" + card.icon).c_str(), &box);
		Wid::ImageColor color {};
		color.structSize = Wid::ImageColorSize;
		color.red = color.green = color.blue = 1.0F;
		color.saturation = merc.dead ? -1.0F : 0.0F;
		color.value      = merc.dead ? -0.35F : 0.0F;
		(void)Widgets->setImageColor(Ctx, r.picture, &color);
	}
	Show(r.row, true);
}

// a free place
void PaintFree(int place, int count) {
	const RowHandles& r = W.rows[static_cast<std::size_t>(count - 1 - place)];
	for (const Wid::WidgetHandle handle : {r.hover, r.shown, r.picture, r.number, r.name, r.nameDead, r.type, r.typeDead, r.life, r.lifeMid, r.lifeLow, r.dead}) Show(handle, false);
	Text(r.freeNumber, std::to_string(place + 1));
	Text(r.freeText, Txt::NotHired);
	Show(r.free, true);
	Show(r.row, true);
}

// out of the screen or back
void Move(Wid::WidgetHandle handle, bool in, int& home) {
	Wid::Rect rect {};
	if (Widgets->getWidgetRect(Ctx, handle, &rect) != Wid::Result::Success) return;
	if (rect.x != OutsideX) home = rect.x;
	rect.x = in ? home : OutsideX;
	(void)Widgets->setWidgetRect(Ctx, handle, &rect);
}

// A dead one in the window: a dark layer over everything, our own title and life in place of the game's. The game writes its life every
// frame and shows hidden widgets again when it opens the window, so those two are moved out of the screen.
void DeadLook(bool dead, std::uint32_t unit) {
	if ((!dead && !DeadOn) || !FindWidgets() || W.deadLook == Wid::InvalidHandle) return;
	if (!dead) {
		Place(W.deadLook, false);
		Move(W.title, true, TitleX);
		Move(W.life, true, LifeX);
		DeadPainted.clear();
		DeadOn        = false;
		LockedClickAt = 0;
		return;
	}
	AskForCards(1000);
	const std::string life  = Txt::Fill(Txt::DeadLife, {std::to_string(CardOf(unit).maxLife)});
	const char* const title = LockedClickAt != 0 && Ms() - LockedClickAt < 3000 ? Txt::DeadLocked : Txt::DeadTitle;   // a chat line would be behind the window
	Wid::Rect rect {};
	const bool in = Widgets->getWidgetRect(Ctx, W.deadLook, &rect) == Wid::Result::Success && rect.x == 0;   // not in a window the game has built new
	if (DeadOn && in && life + title == DeadPainted) return;
	Text(W.deadTitle, title);
	Text(W.deadLife, life);
	Place(W.deadLook, true, 0);
	Move(W.title, false, TitleX);
	Move(W.life, false, LifeX);
	DeadPainted = life + title;
	DeadOn      = true;
}

// every frame, cheap while nothing changes: the widgets are touched only when the text below changed or the window was opened again
void UpdateWindow() {
	bool open = false;
	(void)UiFlags(open);
	if (open) {
		OpenAt = Ms();
		CentreSkillsAlone();
	} else {
		InWindow = NoUnit;
		if (Ms() - OpenAt > 400) {
			ListOpen = OverBar = ListHush = false;
			NameSince = 0;
		}
	}
	// closed, but the widgets stand as they were: somebody may leave, die or come back meanwhile
	const bool         stale = !open && (BarPlaced || DeadOn);
	const SeenMercs    seen  = (open || stale) && SeveralLive() ? SeveralSeen() : SeenMercs {};
	const int          count = (std::min)(static_cast<int>(seen.all.size()), Most);
	const auto shown = std::find_if(seen.all.begin(), seen.all.end(), [&](const SeenMerc& merc) { return merc.unit == seen.shown; });
	const bool lost  = shown != seen.all.end() && !shown->here;   // the window shows somebody else, or nobody
	DeadLook(shown != seen.all.end() && shown->dead && shown->here, seen.shown);
	if (open && lost && std::any_of(seen.all.begin(), seen.all.end(), [](const SeenMerc& merc) { return merc.here; }) && Ms() - SteppedAt > 500) {
		SteppedAt = Ms();
		Later(Step, -1);
	}
	const int          most  = SeveralMaximum();   // the bar is there with one too while more are possible or allowed: the player sees that
	const int          rows  = (std::clamp)(most, count, Most);
	if (count < (most > 0 ? 1 : 2) || seen.shown == NoUnit || lost || !FindWidgets()) {
		if ((BarPlaced || ListPlaced) && FindWidgets()) {
			Place(W.bar, false);
			Place(W.list, false);
			BarPlaced = ListPlaced = false;
		}
		BarOn = false;
		if (open) {
			ListOpen = false;
			InWindow = count == 1 ? seen.shown : 0;   // 0 = not known
		}
		Painted.clear();
		return;
	}
	if (!open) {
		if (ListPlaced && !ListOpen) {
			Place(W.list, false);
			ListPlaced = false;
		}
		BarOn = false;
		Painted.clear();
		return;
	}
	// The window reads the gear once, when it opens. Somebody else now (the shown one died, or they were just brought back): fill it again.
	if (InWindow != NoUnit && InWindow != seen.shown && Ms() - SteppedAt > 500) {
		SteppedAt = Ms();
		Later(PickOne, static_cast<std::intptr_t>(seen.shown));
	}
	InWindow = seen.shown;
	// the mouse rests on the name: the list opens, and goes with the mouse, like the potions over the belt
	if (OverBar) OverLast = Ms();
	if (!ListOpen && NameSince != 0 && !ListHush && Ms() - NameSince >= 120) {
		ListOpen   = true;
		ListPinned = false;
	} else if (ListOpen && !ListPinned && !OverBar && Ms() - OverLast > 250) ListOpen = false;
	AskForCards(ListOpen ? 250 : 1000);
	ListUnits.clear();
	std::string paint = (ListOpen ? "list " + std::to_string(MouseRow) : "bar") + " of " + std::to_string(most);
	for (int i = 0; i < count; ++i) {
		const SeenMerc& merc = seen.all[static_cast<std::size_t>(i)];
		const Card      card = CardOf(merc.unit);
		ListUnits.push_back(merc.unit);
		paint += "|" + std::to_string(merc.unit) + card.name + (merc.unit == seen.shown ? "*" : "") + (merc.dead ? "dead" : "") + (ListOpen ? std::to_string(Percent(card)) + "," + std::to_string(card.level) : "");
	}
	if (IsIn(W.bar) && paint == Painted) return;
	const std::string name = CardOf(seen.shown).name;
	const int         place = (std::min)(static_cast<int>(shown - seen.all.begin()) + 1, count);   // the number in the list, dead ones count
	const std::string text = Txt::Fill(name.empty() ? Txt::BarNumber : Txt::BarNumberName, {std::to_string(place), std::to_string(most > 0 ? most : count), name});
	Text(W.text, text);
	Text(W.textOpen, text);
	Show(W.text, !ListOpen);
	Show(W.textOpen, ListOpen);
	if (ListOpen) {
		const int height = rows * RowHeight + 2 * ListPad;
		for (int i = 0; i < static_cast<int>(W.frames.size()); ++i) {   // gold line, dark line, black
			const int       in = i * 3;
			const Wid::Rect rect {in, ListBottom - height + in, ListWidth - 2 * in, height - 2 * in};
			(void)Widgets->setWidgetRect(Ctx, W.frames[static_cast<std::size_t>(i)], &rect);
		}
		for (int i = 0; i < count; ++i) PaintRow(i, rows, seen.all[static_cast<std::size_t>(i)], seen.all[static_cast<std::size_t>(i)].unit == seen.shown);
		for (int i = count; i < rows; ++i) PaintFree(i, rows);
		for (int i = rows; i < Most; ++i) Show(W.rows[static_cast<std::size_t>(i)].row, false);
		ListRows = rows;
	}
	Place(W.list, ListOpen);
	Place(W.bar, true);
	BarPlaced  = true;
	ListPlaced = ListOpen;
	BarOn   = true;
	Painted = paint;
}

// ---- the lists (widgets of the data mod, mercList): "who leaves?" over the hire window at the maximum, resurrect and dismiss in a panel of
//      our own in the middle of the screen --------------------------------------------------

constexpr int  ReplaceTop = 78, ReplaceFoot = 168, TextHeight = 84, CancelRow = 100, YesRow = 101, NoRow = 102;   // = d2rmm/mod.js mercList
constexpr char OwnPanel[] = "skorbis-merc-bundle/MercList";

MercList                         ListKind = MercList::Replace;
std::uint32_t                    ConfirmUnit = NoUnit;
std::uint64_t                    ListSince = 0;   // a double click must not go through to the next question
D2RL::Panels::RegistrationHandle ListPanel = D2RL::Panels::InvalidHandle;

struct ReplaceRow { Wid::WidgetHandle row, hover, picture, number, name, nameDead, type, typeDead, right, rightDead; };
struct {
	Wid::WidgetHandle window = 0, root = 0, title = 0, foot = 0, cancel = 0, cancelOver = 0, yes = 0, yesOver = 0, no = 0, noOver = 0;
	std::array<Wid::WidgetHandle, 3> frames {};
	std::array<Wid::WidgetHandle, 2> lines {};
	std::array<ReplaceRow, Most>     rows {};
} R;

bool                       ReplaceOpen = false, ReplacePlaced = false;
int                        ReplaceMouse = -1;   // a row, CancelRow, -1 = nothing
std::string                ReplacePainted;
std::vector<std::uint32_t> ReplaceUnits;

auto FindReplace() -> bool {
	if (Widgets->findPanel(Ctx, ListKind == MercList::Replace ? "HireMenuPanel" : OwnPanel, &R.window) != Wid::Result::Success) return false;
	const std::string p = "SkorbisReplace";
	R.root       = Find(R.window, p);
	R.title      = Find(R.root, p + "Title");
	R.foot       = Find(R.root, p + "Foot");
	R.cancel     = Find(R.foot, p + "Cancel");
	R.cancelOver = Find(R.foot, p + "CancelOver");
	R.yes        = Find(R.foot, p + "Yes");
	R.yesOver    = Find(R.foot, p + "YesOver");
	R.no         = Find(R.foot, p + "No");
	R.noOver     = Find(R.foot, p + "NoOver");
	for (std::size_t i = 0; i < R.lines.size(); ++i) R.lines[i] = Find(R.foot, p + "Line" + std::to_string(i));
	for (std::size_t i = 0; i < R.frames.size(); ++i) R.frames[i] = Find(R.root, p + "Frame" + std::to_string(i));
	for (std::size_t i = 0; i < R.rows.size(); ++i) {
		const std::string n = p + "Row" + std::to_string(i);
		const auto row = Find(R.root, n);
		R.rows[i] = {row, Find(row, n + "Hover"), Find(row, n + "Picture"), Find(row, n + "Number"), Find(row, n + "Name"), Find(row, n + "NameDead"),
			Find(row, n + "Type"), Find(row, n + "TypeDead"), Find(row, n + "Right"), Find(row, n + "RightDead")};
	}
	return R.noOver != Wid::InvalidHandle && R.rows.back().rightDead != Wid::InvalidHandle;
}

// who stands in the list
auto Listed() -> std::vector<SeenMerc> {
	std::vector<SeenMerc> out;
	for (const SeenMerc& merc : SeveralSeen().all) if (out.size() < Most && (merc.dead || ListKind != MercList::Resurrect) && (merc.unit == ConfirmUnit || ListKind != MercList::Confirm)) out.push_back(merc);
	return out;
}

auto PriceOf(std::uint32_t unit) -> int {
	for (const DeadMerc& merc : SeveralDead()) if (merc.unit == unit) return merc.price;
	return 0;
}

void PaintReplace(const std::vector<SeenMerc>& all) {
	const bool rez = ListKind == MercList::Resurrect, confirm = ListKind == MercList::Confirm;
	const int  count  = static_cast<int>(ReplaceUnits.size());
	const bool words  = ListKind != MercList::Resurrect || count > 1;   // text under the rows
	const int  height = ReplaceTop + count * RowHeight + ReplaceFoot - (words ? 0 : TextHeight);
	for (int i = 0; i < static_cast<int>(R.frames.size()); ++i) {
		const int       in = i * 3;
		const Wid::Rect rect {in, in, ListWidth - 2 * in, height - 2 * in};
		(void)Widgets->setWidgetRect(Ctx, R.frames[static_cast<std::size_t>(i)], &rect);
	}
	const Wid::Rect foot {0, height - ReplaceFoot, ListWidth, ReplaceFoot};
	(void)Widgets->setWidgetRect(Ctx, R.foot, &foot);
	const std::string name = SeveralNewName();
	const Card leaves = CardOf(ConfirmUnit);
	Text(R.title, confirm ? Txt::Fill(Txt::DismissName, {leaves.name}) : rez ? std::string(Txt::ResurrectTitle) : ListKind == MercList::Dismiss ? std::string(Txt::DismissTitle) : name.empty() ? std::string(Txt::WhoLeaves) : Txt::Fill(Txt::WhoLeavesFor, {name}));
	auto text = ListKind == MercList::Dismiss || confirm ? std::vector<std::string> {Txt::GearToInventory, Txt::GearRestFalls} : KeeperReplaceText();
	if (confirm && leaves.unit != NoUnit && leaves.items == 0) text = {Txt::WearsNothing};
	if (rez) {
		std::int64_t sum = 0;
		for (const DeadMerc& merc : SeveralDead()) sum += merc.price;
		text = count > 1 ? std::vector<std::string> {Txt::AllTogether, Txt::Fill(Txt::Gold, {std::to_string(sum)})} : std::vector<std::string> {};
	}
	for (std::size_t i = 0; i < R.lines.size(); ++i) Text(R.lines[i], i < text.size() ? text[i] : "");
	for (const auto& [plain, over, word] : {std::tuple {R.cancel, R.cancelOver, Txt::Cancel}, std::tuple {R.yes, R.yesOver, Txt::Yes}, std::tuple {R.no, R.noOver, Txt::No}}) {
		Text(plain, word);
		Text(over, word);
	}
	Show(R.cancel, !confirm && ReplaceMouse != CancelRow);
	Show(R.cancelOver, !confirm && ReplaceMouse == CancelRow);
	Show(R.yes, confirm && ReplaceMouse != YesRow);
	Show(R.yesOver, confirm && ReplaceMouse == YesRow);
	Show(R.no, confirm && ReplaceMouse != NoRow);
	Show(R.noOver, confirm && ReplaceMouse == NoRow);
	for (int i = 0; i < Most; ++i) {
		const ReplaceRow& r = R.rows[static_cast<std::size_t>(i)];
		Show(r.row, i < count);
		if (i >= count) continue;
		const SeenMerc&   merc  = all[static_cast<std::size_t>(i)];
		const bool        grey  = merc.dead && !rez;
		const Card        card  = CardOf(merc.unit);
		const std::string type  = LevelType(card);
		const std::string items = card.items == 0 ? std::string(Txt::NoItems) : card.items == 1 ? std::string(Txt::OneItem) : Txt::Fill(Txt::Items, {std::to_string(card.items)});
		Show(r.hover, ReplaceMouse == i && !confirm);
		Show(r.number, !confirm);
		Text(r.number, std::to_string(i + 1));
		const auto one = [&](Wid::WidgetHandle handle, const std::string& words, bool visible) {
			if (visible) Text(handle, words);
			Show(handle, visible);
		};
		one(r.name, card.name, !grey);
		one(r.nameDead, card.name, grey);
		one(r.type, type, !grey);
		one(r.typeDead, type, grey);
		one(r.right, rez ? Txt::Fill(Txt::Gold, {std::to_string(PriceOf(merc.unit))}) : items, !grey);
		one(r.rightDead, Txt::Fill(Txt::DeadItems, {items}), grey);
		if (card.icon.empty()) continue;
		const Wid::Rect box {60, 7, 72, 72};
		(void)Widgets->setImageSprite(Ctx, r.picture, ("HIREABLES/" + card.icon).c_str(), &box);
		Wid::ImageColor color {};
		color.structSize = Wid::ImageColorSize;
		color.red = color.green = color.blue = 1.0F;
		color.saturation = merc.dead ? -1.0F : 0.0F;
		color.value      = merc.dead ? -0.35F : 0.0F;
		(void)Widgets->setImageColor(Ctx, r.picture, &color);
	}
}

void __cdecl ReplaceLater(const D2RL::PluginContext*, void* user) noexcept;   // below

void UpdateReplace() {
	if (!ReplaceOpen && !ReplacePlaced) return;
	Wid::WidgetHandle window = Wid::InvalidHandle;
	Wid::State        state {};
	const bool own   = ListKind != MercList::Replace;
	const bool there = Widgets->findPanel(Ctx, own ? OwnPanel : "HireMenuPanel", &window) == Wid::Result::Success && Widgets->getWidgetState(Ctx, window, &state) == Wid::Result::Success && state.visible;
	if (own && !there && ReplaceOpen && ReplacePlaced) {   // closed with Escape
		ReplaceOpen = ReplacePlaced = false;
		SeveralListDone(ListKind, NoUnit);
		return;
	}
	if (!there || !ReplaceOpen) {
		ReplaceOpen = false;
		if (ReplacePlaced && !own) Place(R.root, false);
		ReplacePlaced = false;
		ReplacePainted.clear();
		return;
	}
	if (SeveralController()) {   // nobody may be stuck in a list that only takes the mouse
		ReplaceOpen = false;
		Later(ReplaceLater, static_cast<std::intptr_t>(NoUnit));
		return;
	}
	const auto all = Listed();
	AskForCards(250);
	ReplaceUnits.clear();
	std::string paint = std::to_string(ReplaceMouse);
	for (const SeenMerc& merc : all) {
		const Card card = CardOf(merc.unit);
		ReplaceUnits.push_back(merc.unit);
		paint += "|" + std::to_string(merc.unit) + card.name + (merc.dead ? "dead" : "") + std::to_string(card.level) + "," + std::to_string(card.items) + (merc.dead ? "," + std::to_string(PriceOf(merc.unit)) : "");
	}
	if (own && all.empty()) {
		ReplaceOpen = false;
		Later(ReplaceLater, static_cast<std::intptr_t>(NoUnit));
		return;
	}
	paint += "|" + std::to_string(static_cast<int>(ListKind));
	if (ReplacePlaced && paint == ReplacePainted) return;
	PaintReplace(all);
	ReplacePainted = paint;
	if (!ReplacePlaced && !own) Place(R.root, true);
	ReplacePlaced = true;
}

void __cdecl ReplaceLater(const D2RL::PluginContext*, void* user) noexcept {
	try {
		const auto unit = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(user));
		if (ListKind == MercList::Replace) {
			if (unit != NoUnit) SeveralReplaceNow(unit);
			return;
		}
		if (ListKind == MercList::Dismiss && unit != NoUnit && CfgBool("several_mercenaries", "ask_before_dismiss", true)) {   // the same panel asks
			ListKind     = MercList::Confirm;
			ConfirmUnit  = unit;
			ListSince    = Ms();
			ReplaceMouse = -1;
			ReplaceOpen  = true;
			return;
		}
		(void)Panels->closePanel(Ctx, ListPanel);
		ReplacePlaced = false;
		SeveralListDone(ListKind, unit);
	} catch (...) {
	}
}

// ---- the skill Unsummon on a mercenary: the game does not take him as a target, so we look who stands under the mouse ----------------------------

float         MouseX = -1, MouseY = -1;       // client pixels, as the overlay
std::uint32_t Unsummoning = NoUnit;           // the right button went down on him; the popup comes when it goes up
std::uint32_t Unsummoned = NoUnit;            // he is under the mouse and Unsummon is the right skill
Ovl::Point    UnsummonedAt {};                // above his head

void FindUnsummoned() {
	constexpr std::uint32_t Unsummon = 3;   // skills.txt
	Unsummoned = NoUnit;
	D2RL::UnitHandle           self = D2RL::InvalidUnitHandle;
	D2RL::Skills::ActiveSkills active {};
	active.structSize = D2RL::Skills::ActiveSkillsSize;
	if (!SeveralLive() || Skills == nullptr || MouseX < 0 || ReplaceOpen || Units->getLocalPlayer(Ctx, &self) != D2RL::Units::Result::Success
		|| Skills->getActiveSkills(Ctx, self, &active) != D2RL::Units::Result::Success || active.right.skillId != Unsummon) return;
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	const std::uint64_t map = 1ULL << static_cast<unsigned>(D2RL::Panels::StockPanel::Automap);
	if (Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success || (state.openStockPanels & ~map) != 0 || (state.flags & (D2RL::Panels::UiPauseMenuOpen | D2RL::Panels::UiControllerInput)) != 0) return;
	const SeenMercs seen = SeveralSeen();
	if (seen.all.size() < 2) return;
	float nearest = 1.0F;
	for (const SeenMerc& merc : seen.all) {
		D2RL::Lifecycle::UnitIdentity who {};
		D2RL::UnitHandle              unit = D2RL::InvalidUnitHandle;
		Ovl::Point                    feet {}, head {};
		bool                          visible = false;
		who.type    = D2RL::Lifecycle::UnitType::Monster;
		who.id      = merc.unit;
		who.classId = merc.classId;
		if (merc.dead || Units->handleFromIdentity(Ctx, &who, &unit) != D2RL::Units::Result::Success || Draw->unitToScreen(Ctx, unit, Ovl::UnitAnchor::Origin, &feet, &visible) != Ovl::Result::Success
			|| Draw->unitToScreen(Ctx, unit, Ovl::UnitAnchor::Top, &head, &visible) != Ovl::Result::Success) continue;
		const float height = feet.y - head.y;
		if (height <= 0) continue;
		const float down = (MouseY - head.y) / height, side = std::fabs(MouseX - (feet.x + head.x) / 2) / (height * 0.32F);
		if (down < -0.05F || down > 1.1F || side >= nearest) continue;
		nearest      = side;
		Unsummoned   = merc.unit;
		UnsummonedAt = head;
	}
}

auto DrawUnsummoned(const Ovl::Frame& frame) -> bool {
	if (!FontReady()) return false;
	AskForCards(1000);
	const std::string name = CardOf(Unsummoned).name;
	if (name.empty()) return false;
	const std::string text = Txt::Fill(Txt::UnsummonName, {name});
	const float       s    = frame.screenHeight / 2160.0F;
	Ovl::TextStyle    style {};
	style.structSize   = Ovl::TextStyleSize;
	style.size         = Room(32) * s;
	style.alignment    = Ovl::TextAlignment::Center;
	style.color        = {1, 0.85F, 0.55F, 1};
	style.shadowColor  = {0, 0, 0, 0.9F};
	style.shadowOffset = {1.5F * s, 1.5F * s};
	const Ovl::Point where {UnsummonedAt.x, UnsummonedAt.y - 100 * s};   // above the game's own name plate
	(void)Draw->drawStyledText(Ctx, frame.canvas, Font, text.c_str(), static_cast<std::uint32_t>(text.size()), &where, &style);
	return true;
}

void __cdecl AskLater(const D2RL::PluginContext*, void* user) noexcept {
	try {
		const auto unit = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(user));
		if (!CfgBool("several_mercenaries", "ask_before_dismiss", true)) SeveralDismiss(unit);
		else (void)SeveralListOpen(MercList::Confirm, unit);
	} catch (...) {
	}
}

auto __cdecl OnFrame(const D2RL::PluginContext*, const Ovl::Frame* frame, void*) noexcept -> Ovl::FrameResult {
	try {
		UpdateWindow();
		UpdateReplace();
		SeveralMenuFrame();
		SeveralPadFrame();
		const std::uint32_t unit = Hovered();
		if (unit != NoUnit && Tooltip(*frame, unit)) return Ovl::FrameResult::Drawn;
		FindUnsummoned();
		if (unit == NoUnit && Unsummoned != NoUnit && DrawUnsummoned(*frame)) return Ovl::FrameResult::Drawn;
	} catch (...) {
	}
	return Ovl::FrameResult::Nothing;
}

// ---- the mouse (UI thread) ----------------------------------------------------------------------------------------------------------------

auto On(Wid::WidgetHandle handle, float x, float y) -> bool {
	Wid::ScreenRect r {};
	return handle != Wid::InvalidHandle && Widgets->getWidgetScreenRect(Ctx, handle, &r) == Wid::Result::Success && x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

auto RowAt(float x, float y) -> int {
	for (int i = 0; i < static_cast<int>(ListUnits.size()) && i < ListRows; ++i) if (On(W.rows[static_cast<std::size_t>(ListRows - 1 - i)].row, x, y)) return i;
	return -1;
}

auto HoldsItem() -> bool {
	D2RL::UnitHandle   self   = D2RL::InvalidUnitHandle;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle   item   = D2RL::InvalidItemHandle;
	return Inventory != nullptr && Units->getLocalPlayer(Ctx, &self) == D2RL::Units::Result::Success && Units->toPlayerHandle(Ctx, self, &player) == D2RL::Units::Result::Success
		&& Inventory->getCursorItem(Ctx, player, &item) == D2RL::Inventory::Result::Success;
}

void __cdecl OpenFor(const D2RL::PluginContext* context, void* user) noexcept {
	SeveralPick(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(user)));
	bool open = false;
	(void)UiFlags(open);
	if (!open) (void)Panels->openStockPanel(context, D2RL::Panels::StockPanel::HirelingInventory);
}
// picked in the list. A dead one the player's side has lost (after a reload): the window can not show him, so it closes; he stays the
// picked one for "dismiss" and "replace"
void __cdecl PickOne(const D2RL::PluginContext* context, void* user) noexcept {
	const auto unit = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(user));
	try {
		for (const SeenMerc& merc : SeveralSeen().all) {
			if (merc.unit != unit || merc.here) continue;
			(void)Panels->closeStockPanel(context, D2RL::Panels::StockPanel::HirelingInventory);
			(void)Threads->runOnGameThread(context, [](const D2RL::PluginContext*, void* who) noexcept {
				try {
					KeeperTell("Mercenary: " + CardOf(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(who))).name + " is dead and can not be shown now. Resurrect or dismiss is possible at everybody who hires.");
				} catch (...) {
				}
			}, user);
		}
	} catch (...) {
	}
	SeveralPick(unit);
}
auto Handle(const InputEvent& event) -> InputEventResult {
	MouseX = static_cast<float>(event.pointerX);
	MouseY = static_cast<float>(event.pointerY);
	bool open = false;
	if ((UiFlags(open) & (D2RL::Panels::UiPauseMenuOpen | D2RL::Panels::UiControllerInput)) != 0) return InputEventResult::Native;
	const bool  left  = event.kind == InputEventKind::Down && event.code == static_cast<std::uint32_t>(MouseButton::Left);
	const bool  right = event.kind == InputEventKind::Down && event.code == static_cast<std::uint32_t>(MouseButton::Right);
	const float x = event.uiX, y = event.uiY;
	if (ReplaceOpen && ReplacePlaced) {   // nothing under the list reacts; a click outside = cancel
		ReplaceMouse = -1;
		for (int i = 0; i < static_cast<int>(ReplaceUnits.size()); ++i) if (On(R.rows[static_cast<std::size_t>(i)].row, x, y)) ReplaceMouse = i;
		const bool confirm = ListKind == MercList::Confirm;
		if (confirm) ReplaceMouse = On(R.yes, x, y) ? YesRow : On(R.no, x, y) ? NoRow : -1;
		else if (On(R.cancel, x, y)) ReplaceMouse = CancelRow;
		if (left && Ms() - ListSince < 350) return InputEventResult::Consume;
		if (left) {
			const bool inside = On(R.frames[0], x, y);
			const bool row    = ReplaceMouse >= 0 && ReplaceMouse < static_cast<int>(ReplaceUnits.size());
			if (row || ReplaceMouse >= CancelRow || !inside) {
				ReplaceOpen = false;
				Later(ReplaceLater, static_cast<std::intptr_t>(row ? ReplaceUnits[static_cast<std::size_t>(ReplaceMouse)] : ReplaceMouse == YesRow ? ConfirmUnit : NoUnit));
			}
		}
		return left || right || event.kind == InputEventKind::Wheel ? InputEventResult::Consume : InputEventResult::Native;
	}
	if (open && BarOn) {
		const bool onList = ListOpen && On(W.frames[0], x, y), onBar = On(W.bar, x, y);
		MouseRow = onList ? RowAt(x, y) : -1;
		OverBar  = onList || onBar;
		if (!onBar || On(W.left, x, y) || On(W.right, x, y)) {
			NameSince = 0;
			ListHush  = false;
		} else if (NameSince == 0) NameSince = Ms();
		if (event.kind == InputEventKind::Wheel && (onList || onBar)) {
			Later(Step, event.wheelSteps > 0 ? -1 : 1);
			return InputEventResult::Consume;
		}
		if (left && onBar) {
			if (On(W.left, x, y)) Later(Step, -1);
			else if (On(W.right, x, y)) Later(Step, 1);
			else {   // it stays; one more click closes it
				ListHush = ListOpen && ListPinned;
				ListOpen = ListPinned = !ListHush;
			}
			return InputEventResult::Consume;
		}
		if (left && onList) {
			if (MouseRow >= 0 && MouseRow < static_cast<int>(ListUnits.size())) {
				Later(PickOne, static_cast<std::intptr_t>(ListUnits[static_cast<std::size_t>(MouseRow)]));
				ListOpen = false;
			}
			return InputEventResult::Consume;
		}
		if (right && (onList || onBar)) return InputEventResult::Consume;
		if (left || right) ListOpen = false;
	}
	// the gear of a dead one is locked. The item on the cursor stays there
	if (open && DeadOn && (left || right) && std::any_of(W.slots.begin(), W.slots.end(), [&](Wid::WidgetHandle slot) { return On(slot, x, y); })) {
		LockedClickAt = Ms();
		return InputEventResult::Consume;
	}
	if (event.kind == InputEventKind::Up && event.code == static_cast<std::uint32_t>(MouseButton::Right) && Unsummoning != NoUnit) {
		Later(AskLater, static_cast<std::intptr_t>(Unsummoning));
		Unsummoning = NoUnit;
		return InputEventResult::Consume;
	}
	if (!left && !right) return InputEventResult::Native;
	const std::uint32_t unit = Hovered();
	if (unit == NoUnit && right && Unsummoned != NoUnit) {
		Unsummoning = Unsummoned;
		return InputEventResult::Consume;
	}
	if (unit == NoUnit) return InputEventResult::Native;
	if (right) {
		Later(OpenFor, static_cast<std::intptr_t>(unit));
		return InputEventResult::Consume;
	}
	return HoldsItem() ? InputEventResult::Native : InputEventResult::Consume;   // an item: the game gives it to him (DropWrap)
}

// ---- the key of the mercenary window while all are dead: the game opens nothing then, so we do. It still gets the key itself -------------------

// the player's own key: "<character>.key" in the saves folder (read only), records of 10 bytes from byte 2 on: action, key, 1 = the first key, 0. Else O, as in a new game
auto IsWindowKey(std::uint32_t key) -> bool {
	constexpr std::uint32_t MercenaryScreen = 54, None = 0xFFFF;
	D2RL::UnitHandle        me = D2RL::InvalidUnitHandle;
	D2RL::Units::PlayerInfo info {};
	info.structSize = D2RL::Units::PlayerInfoSize;
	const auto* const api  = Ctx->GetApi();
	std::uint32_t     size = 0;
	if (Units->getLocalPlayer(Ctx, &me) != D2RL::Units::Result::Success || Units->getPlayerInfo(Ctx, me, &info) != D2RL::Units::Result::Success || info.name[0] == 0) return false;
	std::string bytes;
	if (D2RL::HasPluginApiField(api, D2RL::PluginApiGetStoragePathFieldEnd) && api->getStoragePath(Ctx, D2RL::Storage::Kind::SaveFolder, nullptr, 0, &size) == D2RL::Storage::Result::BufferTooSmall && size > 1 && size < 32'768) {
		std::wstring folder(size, L'\0');
		if (api->getStoragePath(Ctx, D2RL::Storage::Kind::SaveFolder, folder.data(), size, &size) == D2RL::Storage::Result::Success) {
			const std::string name = info.name;
			std::ifstream     file(std::filesystem::path(folder.c_str()) / std::filesystem::path(std::u8string(name.begin(), name.end()) + u8".key"), std::ios::binary);
			bytes.assign(std::istreambuf_iterator<char>(file), {});
		}
	}
	const auto word  = [&](std::size_t at) { return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at])) | static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 1])) << 8; };
	bool       known = false;
	for (std::size_t at = 2; at + 10 <= bytes.size(); at += 10) {
		const std::uint32_t action = word(at) | word(at + 2) << 16;
		if (action > 1000 || word(at + 6) > 1) break;   // the end of this list
		if (action != MercenaryScreen) continue;
		known = true;
		if (word(at + 4) == key && key != None) return true;
	}
	return !known && key == 'O';
}

void __cdecl CloseWindow(const D2RL::PluginContext* context, void*) noexcept {   // the game had its turn: is it still open?
	bool open = false;
	(void)UiFlags(open);
	if (open) (void)Panels->closeStockPanel(context, D2RL::Panels::StockPanel::HirelingInventory);
}
void __cdecl OpenForDead(const D2RL::PluginContext* context, void* user) noexcept {
	bool open = false;
	(void)UiFlags(open);
	if (!open) PickOne(context, user);   // says so when he can not be shown
	for (const SeenMerc& merc : SeveralSeen().all) if (!open && merc.here && merc.unit == static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(user))) OpenFor(context, user);
}

void OnKey(const InputEvent& event) {
	if (event.kind != InputEventKind::Down || event.modifiers != 0) return;
	const SeenMercs seen = SeveralSeen();
	if (seen.all.empty() || std::any_of(seen.all.begin(), seen.all.end(), [](const SeenMerc& merc) { return !merc.dead; })) return;   // one lives: the game does it
	bool open = false;
	if ((UiFlags(open) & (D2RL::Panels::UiPauseMenuOpen | D2RL::Panels::UiControllerInput | D2RL::Panels::UiChatOpen | D2RL::Panels::UiTextEntryActive | D2RL::Panels::UiNpcDialogOpen)) != 0 || !IsWindowKey(event.code)) return;
	if (open) {
		Later(CloseWindow, 0);
		return;
	}
	std::uint32_t unit = seen.all.back().unit;   // the one that was seen last, else the newest that can be shown
	for (const SeenMerc& merc : seen.all) if (merc.here) unit = merc.unit;
	for (const SeenMerc& merc : seen.all) if (merc.here && merc.unit == seen.shown) unit = merc.unit;
	Later(OpenForDead, static_cast<std::intptr_t>(unit));
}

auto __cdecl OnMouse(const D2RL::PluginContext*, InputEvent* event, void*) noexcept -> InputEventResult {
	try {
		if (event != nullptr && event->device == D2RL::Input::InputDevice::Keyboard) {
			if (SeveralLive()) OnKey(*event);
			return InputEventResult::Native;
		}
		return event != nullptr && SeveralLive() ? Handle(*event) : InputEventResult::Native;
	} catch (...) {
		return InputEventResult::Native;
	}
}

}  // namespace

// UI thread, once, after the wraps of several_mercs.cpp are in. A part that fails stays off, the mercenaries themselves work without it.
void SeveralUiStart(const D2RL::PluginContext* context) {
	Ctx = context;
	using Query = D2RL::ServiceQueryResult;
	const D2RL::InputService* input = nullptr;
	if (context->QueryService(&Mutation) != Query::Success || !D2RL::HasMutationServiceField(Mutation, D2RL::MutationServiceRevertTransactionFieldEnd)
		|| context->QueryService(&Widgets) != Query::Success || !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceResetImageColorFieldEnd)
		|| context->QueryService(&Draw) != Query::Success || !D2RL::HasOverlayServiceField(Draw, D2RL::OverlayServiceUnitToScreenFieldEnd)
		|| context->QueryService(&Panels) != Query::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceUnregisterNpcMenuEntryFieldEnd)
		|| context->QueryService(&Stats) != Query::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceReadVitalsFieldEnd)
		|| context->QueryService(&input) != Query::Success || !D2RL::HasInputServiceField(input, D2RL::InputServiceRegisterInputListenerFieldEnd)) {
		PortraitsWhy = "this D2RLoader lacks a service they need (1.4.2 or newer)";
		return;
	}
	if (context->QueryService(&Skills) != Query::Success || Skills == nullptr || Skills->serviceSize < D2RL::SkillServiceGetActiveSkillsFieldEnd) Skills = nullptr;
	if (context->QueryService(&Words) != Query::Success || !D2RL::HasLocalizationServiceField(Words, D2RL::LocalizationServiceRequiredSize)) Words = nullptr;
	PortraitsWhy = InstallPortraits();
	PortraitsIn  = PortraitsWhy.empty();
	Ovl::FrameListenerRegistration frames {};
	frames.structSize = Ovl::FrameListenerRegistrationSize;
	frames.phase      = Ovl::Phase::AfterGameUi;
	frames.callback   = OnFrame;
	Ovl::ListenerHandle drawing = Ovl::InvalidListenerHandle;
	if (Draw->registerFrameListener(context, &frames, &drawing) != Ovl::Result::Success) Log("the loader took no frame listener: no page bar, no tooltip.");
	D2RL::Input::InputListenerRegistration mouse {};
	mouse.structSize = D2RL::Input::InputListenerRegistrationSize;
	mouse.priority   = 50;
	mouse.stage      = D2RL::Input::InputStage::First;
	mouse.devices    = static_cast<std::uint32_t>(D2RL::Input::InputDeviceMask::Mouse) | static_cast<std::uint32_t>(D2RL::Input::InputDeviceMask::Keyboard);
	mouse.events     = static_cast<std::uint32_t>(D2RL::Input::InputEventMask::Key) | static_cast<std::uint32_t>(D2RL::Input::InputEventMask::MouseButton) | static_cast<std::uint32_t>(D2RL::Input::InputEventMask::MouseMove) | static_cast<std::uint32_t>(D2RL::Input::InputEventMask::Wheel);
	mouse.callback   = OnMouse;
	D2RL::Input::ListenerHandle listening = D2RL::Input::InvalidListenerHandle;
	if (input->registerInputListener(context, &mouse, &listening) != D2RL::Input::Result::Success) Log("the loader took no mouse listener: clicks on the portraits and the page bar do nothing.");
	SeveralPadStart(context);
	Log(SeveralUiStatus() + ".");
}

void SeveralUiNow() noexcept {
	try {
		if (Widgets != nullptr && Draw != nullptr) UpdateWindow();
	} catch (...) {
	}
}

auto SeveralController() noexcept -> bool {
	bool open = false;
	return Panels != nullptr && (UiFlags(open) & D2RL::Panels::UiControllerInput) != 0;
}

auto SeveralCardName(std::uint32_t unit) -> std::string { return CardOf(unit).name; }

void SeveralCardsAsk(std::uint64_t maxAge) {
	if (Units != nullptr && Stats != nullptr) AskForCards(maxAge);
}

auto SeveralCardLine(std::uint32_t unit, bool dead) -> std::string {
	const Card card = CardOf(unit);
	return card.name.empty() ? "" : Txt::Fill(dead ? Txt::PadRowDead : Txt::PadRow, {card.name, std::to_string(card.level), card.type});
}

auto SeveralCardItems(std::uint32_t unit) -> int {
	const Card card = CardOf(unit);
	return card.unit == NoUnit ? -1 : card.items;
}

void SeveralUiRegister(const D2RL::PluginContext* context) {
	const D2RL::PanelService* panels = nullptr;
	if (context->QueryService(&panels) != D2RL::ServiceQueryResult::Success || !D2RL::HasPanelServiceField(panels, D2RL::PanelServiceClosePanelFieldEnd)) return;
	D2RL::Panels::PanelRegistration own {};
	own.structSize = D2RL::Panels::PanelRegistrationSize;
	own.flags      = D2RL::Panels::PanelFlags::CloseOnEscape;
	own.localId    = "MercList";
	if (panels->registerPanel(context, &own, &ListPanel) != D2RL::Panels::Result::Success) {
		ListPanel = D2RL::Panels::InvalidHandle;
		context->LogInfo("Mercenary lists: the loader did not take the panel.");
	}
}

auto SeveralListOpen(MercList which, std::uint32_t unit) -> bool {
	ListKind    = which;
	ConfirmUnit = unit;
	ListSince   = Ms();
	if (Widgets == nullptr || ListPanel == D2RL::Panels::InvalidHandle) return false;
	const auto r = Panels->openPanel(Ctx, ListPanel);
	if (r != D2RL::Panels::Result::Success || !FindReplace()) {
		Log("the list does not open (result " + std::to_string(static_cast<unsigned>(r)) + "). Is the data mod the same version?");
		(void)Panels->closePanel(Ctx, ListPanel);
		return false;
	}
	AskForCards(0);
	ReplaceMouse = -1;
	ReplacePlaced = false;
	ReplacePainted.clear();
	ReplaceOpen = true;
	UpdateReplace();
	return true;
}

auto SeveralReplaceOpen() noexcept -> bool {
	try {
		ListKind = MercList::Replace;
		if (Widgets == nullptr || Draw == nullptr || SeveralController() || !FindReplace()) return false;
		AskForCards(0);
		ReplaceMouse = -1;
		ReplacePainted.clear();
		ReplaceOpen = true;
		return true;
	} catch (...) {
		return false;
	}
}

auto SeveralUiStatus() -> std::string { return PortraitsIn ? "one portrait per mercenary" : "only one portrait - " + PortraitsWhy; }
