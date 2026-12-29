// Skorbis QoL Bundle - module "Label Signs" ([label_signs]): a round sign before the name in the labels of items on the ground
// (hold Alt, or the one label under the mouse, whose box tip_box.cpp hands over).
// The label text gets some room in front (SDK ground label listener), the sign is drawn there from the sign picture of Map Signs
// (panel/skorbisqol/signs, order in sign_cells.inc) on the place the game's label list gives (ground_native.cpp, read only). A sign shows only
// what the label shows before the item is identified: kind and quality. "Sign only" takes the name away (never for uniques and sets).
// Console "sklabel".

#include "qol.h"
#include "overlay_draw.h"
#include "settings_model.h"

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/mutations.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/shared_events.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

namespace Ov = D2RL::Overlay;
const char* const Sect  = "label_signs";
const char* const Atlas = "data/hd/global/ui/panel/skorbisqol/signs.sprite";
const char* const Cells[] = {
#include "sign_cells.inc"
};
constexpr int CellCount = static_cast<int>(sizeof(Cells) / sizeof(Cells[0]));
constexpr int CellSize = 96, CellsARow = 12;

const D2RL::PluginContext*      Ctx     = nullptr;
const D2RL::OverlayService*     Overlay = nullptr;
const D2RL::ItemService*        ItemSvc = nullptr;
const D2RL::SharedEventService* Events  = nullptr;
D2RL::SharedEvents::ListenerHandle LabelCb = D2RL::SharedEvents::InvalidHandle;
Ov::ListenerHandle                 DrawCb  = Ov::InvalidListenerHandle;
std::string Status = "not started";

// ---- the kinds + settings ----------------------------------------------------------------------------------------------------------
enum Kind : int { Runes, Gems, Potions, Scrolls, Keys, Organs, Shards, Statues, Essences, Jewels, Ammo, Gold, Uniques, Sets, KindCount };
struct KindInfo { const char* key; const char* label; const char* onlyKey; bool only = false; };   // only = at first only the sign
const KindInfo Kinds[KindCount] {
	{"runes", "Runes", "runes_only"},
	{"gems", "Gems", "gems_only"},
	{"potions", "Potions", "potions_only", true},
	{"scrolls", "Scrolls, books and keys", "scrolls_only", true},
	{"pandemonium_keys", "Keys of Terror, Hate, Destruction", "pandemonium_keys_only"},
	{"organs", "Organs", "organs_only"},
	{"shards", "Worldstone Shards", "shards_only"},
	{"statues", "Statues", "statues_only"},
	{"essences", "Essences", "essences_only"},
	{"jewels", "Jewels", "jewels_only"},
	{"ammo", "Arrows and bolts", "ammo_only", true},
	{"gold", "Gold", "gold_only", true},   // not only the sign = the sign and the number
	{"uniques", "Uniques", nullptr},
	{"sets", "Sets", nullptr},
};
struct Settings { bool on = true; bool show[KindCount] {}, only[KindCount] {}; float size = 1.3f; char runes = 'r'; bool full = false, stones = false; char potions = 0; } Cfg;   // runes: r = the colour of the name, t = by kind, c = every rune its own; potions: 0 = bigger and fuller, b = dots, n = number
std::uint32_t CfgGen = 0xFFFFFFFF;
int  PadTest = 0;   // console "sklabel <n>": this many blanks (0 = by size)
void ReadSettings() {
	if (CfgGen == CfgGeneration()) return;
	CfgGen = CfgGeneration();
	Cfg.on = CfgBool(Sect, "enabled", true) && MarksOn();
	for (int i = 0; i < KindCount; ++i) {
		Cfg.show[i] = CfgBool(Sect, Kinds[i].key, true);
		Cfg.only[i] = Kinds[i].onlyKey != nullptr && CfgBool(Sect, Kinds[i].onlyKey, Kinds[i].only);
	}
	const std::string colours = CfgText(Sect, "rune_colours", "text");
	Cfg.stones = colours == "stones";
	Cfg.runes = colours == "kind" ? 't' : colours == "many" ? 'c' : 'r';
	Cfg.full = CfgText(Sect, "look", "one") == "full";
	const std::string potions = CfgText(Sect, "potion_look", "fuller");
	Cfg.potions = potions == "dots" ? 'b' : potions == "number" ? 'n' : '\0';
	Cfg.size = std::clamp(static_cast<float>(std::atoi(CfgText(Sect, "size", "130").c_str())), 100.0f, 160.0f) / 100.0f;
}

// ---- which sign ---------------------------------------------------------------------------------------------------------------------
struct Sign { int cell = -1; Kind kind = Runes; };
constexpr int CellFilter = -2;   // no picture of the file: the pentagram of Loot Filter Marks, for a drop that meets a ticked rule and has no sign of its own
std::unordered_map<std::string, int> CellByName;
auto CellOf(const std::string& name) -> int {
	const auto at = CellByName.find(name);
	return at == CellByName.end() ? -1 : at->second;
}
auto SignOf(std::uint32_t code, D2RL::Items::Quality quality) -> Sign {
	std::string c;
	for (int i = 0; i < 4; ++i) { const char ch = static_cast<char>(code >> (8 * i)); if (ch != 0 && ch != ' ') c += ch; }
	using Q = D2RL::Items::Quality;
	if (c == "gld") return {CellOf("gld"), Gold};
	if (c == "jew") return {CellOf(quality == Q::Unique ? "jew_unique" : quality == Q::Rare ? "jew_rare" : "jew_magic"), Jewels};
	if (c == "cjw") return {CellOf("cjw"), Jewels};
	if (quality == Q::Unique) return {CellOf("unique"), Uniques};
	if (quality == Q::Set) return {CellOf("set"), Sets};
	const int cell = CellOf(c);
	if (cell < 0 || c.size() != 3) return {};
	const auto is = [&](const char* list) { return std::strstr(list, c.c_str()) != nullptr; };
	if (c[0] == 'r' && c[1] >= '0' && c[1] <= '3') {
		const int own = CellOf(Cfg.runes + c.substr(1));
		return {own >= 0 ? own : cell, Runes};
	}
	if (c[0] == 'g' || (c[0] == 's' && c[1] == 'k')) return {cell, Gems};
	if (Cfg.potions != 0 && !Cfg.full && is("hp1 hp2 hp3 hp4 hp5 mp1 mp2 mp3 mp4 mp5")) return {CellOf(std::string(1, Cfg.potions) + "_" + c), Potions};
	if (is("hp1 hp2 hp3 hp4 hp5 mp1 mp2 mp3 mp4 mp5 rvs rvl vps yps wms")) return {cell, Potions};
	if (is("tsc isc tbk ibk key")) return {cell, Scrolls};
	if (is("pk1 pk2 pk3")) return {cell, Keys};
	if (is("dhn mbr bey")) return {cell, Organs};
	if (c[0] == 'x' && c[1] == 'a') return {cell, Shards};
	if (c[0] == 'u' && c[1] == 'a') return {cell, Statues};
	if (is("tes ceh bet fed toa")) return {cell, Essences};
	if (is("aqv cqv")) return {cell, Ammo};
	return {};
}

// ---- the label text (UI thread) --------------------------------------------------------------------------------------------------------
constexpr float LeftHalf = 0.52f;   // of the circle: so far is its middle from the left end of the label
struct Seen { int cell; bool only; std::uint64_t at; float d = 0; int h = 0; float box[4] {}; int lines = 1; };   // lines = an identified item has two (its name and its kind); d = the circle the game made room for (0 = no wraps: by the label's height)
std::unordered_map<std::uint32_t, Seen> Labels;   // by runtime id: labels the game built just now
std::mutex Lock;
std::uint32_t LastUnit = 0;   // UI thread: the label the game asked for last
struct Hover { bool pending = false; Seen sign {}; GroundLabel box {}; std::uint64_t at = 0; } Mouse;   // the label under the mouse
std::uint32_t Calls = 0, Edits = 0, InfoResult = 0;
std::uint64_t AskedAt = 0;   // UI thread: the game built a label (with this module off too)

void __cdecl OnLabel(const D2RL::PluginContext* context, D2RL::SharedEvents::GroundItemLabelEvent* e, void*) noexcept {
	++Calls;
	AskedAt = NowMs();
	ReadSettings();
	if (!Cfg.on || e == nullptr || e->item == D2RL::InvalidItemHandle || !GroundLabelsReady()) return;
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	InfoResult = static_cast<std::uint32_t>(ItemSvc->getItemInfo(context, e->item, &info));
	if (InfoResult != 0) return;
	const Sign s = SignOf(info.code, info.quality);
	const bool own = s.cell >= 0 && Cfg.show[s.kind];
	if (!own && !(LootMarksLabel() && LootMarked(info) && LootShown(info.runtimeId))) return;
	const bool only = own && Cfg.only[s.kind];
	// a blank is a third of the label's height wide, the label adds 8 pixels on both sides. The box of the name starts under the middle of the sign, so
	// nothing of it shows to the left of the circle: blanks for the right half only, the left half gets its room in MeasureHook
	const int  pad  = PadTest > 0 ? PadTest : only ? (Cfg.size < 1.5f ? 1 : 2) : static_cast<int>(std::ceil(1.5f * Cfg.size - 0.25f));
	std::string shown(e->text, only ? 0 : e->length);
	if (own && s.kind == Gold) {   // "250 Gold": the sign says gold already, the number stays
		std::string number;
		for (const char ch : shown) if (ch >= '0' && ch <= '9') number += ch;
		if (!number.empty()) shown = number;
	}
	const std::uint32_t name = static_cast<std::uint32_t>(shown.size());
	const int  lines = 1 + static_cast<int>(std::count(shown.begin(), shown.end(), '\n'));
	const std::uint32_t need = static_cast<std::uint32_t>(pad * lines) + name;
	if (e->replacement == nullptr || need + 1 > e->replacementCapacity) return;
	char* to = std::fill_n(e->replacement, pad, ' ');
	for (std::uint32_t i = 0; i < name; ++i) {   // every line gets the room: they are centred, and the longest one decides where the label starts
		*to++ = shown[i];
		if (shown[i] == '\n') to = std::fill_n(to, pad, ' ');
	}
	*to = 0;
	e->replacementLength = need;
	++Edits;
	const std::lock_guard<std::mutex> hold(Lock);
	Seen seen {own ? s.cell : CellFilter, only, NowMs()};
	seen.lines = lines;
	if (TipBoxDrawing()) { Mouse.pending = true; Mouse.sign = seen; Mouse.box.unit = info.runtimeId; }
	else {
		if (const auto old = Labels.find(info.runtimeId); old != Labels.end()) std::memcpy(seen.box, old->second.box, sizeof(seen.box));
		Labels[info.runtimeId] = seen;
		LastUnit = info.runtimeId;
	}
}

// ---- room for the circle (UI thread, two function wraps, D2R 3.4.95032) ----------------------------------------------------------------
// The game measures a label (0x1FA9F0), spreads all labels so that none covers another, draws them (0x1FA8E0) and takes clicks, all with the
// same place. So the circle is measured in: the game keeps the circles apart and a click on a circle picks the item up. Wraps refused or other
// game code = signs as high as before, only the label's own box takes clicks.
constexpr std::uint64_t MeasureRva = 0x1FA9F0;   // (item unit, out text, out int {x, y, w, h}, left, right, above) -> 1 = on the screen
constexpr std::uint64_t BoxRva     = 0x1FA8E0;   // (record: int {x, y, w, h}, unit id, ...; text = record + 0x24; box colour, 4 floats)
constexpr std::uint8_t MeasureBytes[20] {0x40, 0x55, 0x53, 0x56, 0x41, 0x54, 0x41, 0x57, 0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x50, 0x45, 0x8B, 0xE1, 0xC6, 0x02};
constexpr std::uint8_t BoxBytes[20]     {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x49, 0x8B, 0xD8, 0x48, 0x8B};
using MeasureFn = std::uint64_t(__fastcall*)(void* unit, char* text, std::int32_t* rect, std::int32_t left, std::int32_t right, char above);
using BoxFn     = void(__fastcall*)(const std::int32_t* record, const char* text, const float* colour);
MeasureFn NextMeasure = nullptr;
BoxFn     NextBox     = nullptr;
const D2RL::MutationService* Mut = nullptr;
D2RL::Mutations::TransactionHandle Transaction = D2RL::Mutations::InvalidTransactionHandle;
std::string RoomStatus = "not started";
std::uint32_t Rooms = 0, Boxes = 0;

auto Half(const Seen& s) -> std::int32_t { return static_cast<std::int32_t>(std::lround(s.d * LeftHalf)); }
std::uint64_t __fastcall MeasureHook(void* unit, char* text, std::int32_t* rect, std::int32_t left, std::int32_t right, char above) noexcept {
	LastUnit = 0;
	const std::uint64_t shown = NextMeasure(unit, text, rect, left, right, above);
	if ((shown & 0xFF) == 0 || LastUnit == 0 || rect == nullptr || rect[2] <= 0 || rect[3] <= 0) return shown;
	const std::lock_guard<std::mutex> hold(Lock);
	const auto at = Labels.find(LastUnit);
	if (at == Labels.end()) return shown;
	Seen& s = at->second;
	s.h = rect[3];
	s.d = static_cast<float>(rect[3]) / static_cast<float>(s.lines) * Cfg.size;
	const std::int32_t room = static_cast<std::int32_t>(std::ceil(s.d)) + 2, high = std::max(room, rect[3]);
	rect[1] -= (high - rect[3]) / 2;
	rect[3] = high;
	if (s.only) { rect[0] += (rect[2] - room) / 2; rect[2] = room; }
	else {   // the left half of the circle stands beside the box of the name; a label that was inside the bounds stays there
		const std::int32_t half = Half(s), x = rect[0], end = rect[0] + rect[2];
		rect[2] += half;
		rect[0] -= half / 2;
		if (end <= right) rect[0] = std::min(rect[0], right - rect[2]);
		if (x >= left) rect[0] = std::max(rect[0], left);
	}
	++Rooms;
	return shown;
}
void __fastcall BoxHook(const std::int32_t* record, const char* text, const float* colour) noexcept {
	if (record == nullptr || colour == nullptr || text != reinterpret_cast<const char*>(record) + 0x24) { NextBox(record, text, colour); return; }
	std::int32_t rect[4] {record[0], record[1], record[2], record[3]};
	bool only = false;
	{
		const std::lock_guard<std::mutex> hold(Lock);
		const auto at = Labels.find(static_cast<std::uint32_t>(record[4]));
		if (at != Labels.end() && at->second.d > 0) {
			Seen& s = at->second;
			std::memcpy(s.box, colour, sizeof(s.box));
			only = s.only;
			rect[1] += (rect[3] - s.h) / 2;   // the box and the name keep their own height, in the middle of the room
			rect[3] = s.h;
			if (!only) { rect[0] += Half(s); rect[2] -= Half(s); }
			++Boxes;
		}
	}
	if (!only) NextBox(rect, text, colour);   // sign only: the circle is the box
}
void InstallRoom() {
	using namespace D2RL::Mutations;
	if (Ctx->QueryService(&Mut) != D2RL::ServiceQueryResult::Success || !D2RL::HasMutationServiceField(Mut, D2RL::MutationServiceRevertTransactionFieldEnd)) { RoomStatus = "off: needs D2RLoader 1.4.2 or newer"; return; }
	if (!Ctx->CheckExpectedBytes(MeasureRva, MeasureBytes, sizeof(MeasureBytes)) || !Ctx->CheckExpectedBytes(BoxRva, BoxBytes, sizeof(BoxBytes))) { RoomStatus = "off: the game code is different"; return; }
	if (Mut->beginTransaction(Ctx, &Transaction) != Result::Success) { RoomStatus = "off: no transaction"; return; }
	const auto request = [](std::uint64_t rva, void* wrapper) {
		return FunctionWrapRequest {.structSize = FunctionWrapRequestSize, .flags = 0, .priority = 0, .reserved = 0, .functionRva = rva, .expectedRevision = 0, .reserved2 = 0, .wrapper = wrapper};
	};
	const FunctionWrapRequest measure = request(MeasureRva, reinterpret_cast<void*>(MeasureHook)), box = request(BoxRva, reinterpret_cast<void*>(BoxHook));
	OperationHandle one = 0, two = 0;
	CommitResult done {};
	done.structSize = CommitResultSize;
	Result r = Mut->stageFunctionWrap(Ctx, Transaction, &measure, &one);
	if (r == Result::Success) r = Mut->stageFunctionWrap(Ctx, Transaction, &box, &two);
	if (r == Result::Success) r = Mut->commit(Ctx, Transaction, &done);
	if (r != Result::Success) {
		char line[160];
		std::snprintf(line, sizeof(line), "off: wrap refused (result %u, reason %u, plugin '%.40s')", static_cast<unsigned>(r), static_cast<unsigned>(done.failureReason), done.ownerPluginId);
		RoomStatus = line;
		(void)Mut->cancelTransaction(Ctx, Transaction);
		Transaction = InvalidTransactionHandle;
		return;
	}
	if (Mut->getFunctionWrapNext(Ctx, Transaction, one, reinterpret_cast<void**>(&NextMeasure)) != Result::Success || NextMeasure == nullptr
		|| Mut->getFunctionWrapNext(Ctx, Transaction, two, reinterpret_cast<void**>(&NextBox)) != Result::Success || NextBox == nullptr) {
		(void)Mut->revertTransaction(Ctx, Transaction);
		Transaction = InvalidTransactionHandle;
		RoomStatus = "off: the loader gave no way back to the game's functions";
		return;
	}
	RoomStatus = "installed (2 function wraps)";
}

// ---- drawing ---------------------------------------------------------------------------------------------------------------------------
Ov::ImageHandle Image = Ov::InvalidImageHandle;
std::uint64_t ImageTry = 0;
std::uint32_t ImageResult = 0, Drawn = 0, InList = 0;

struct Spot { int cell; float x, y, d; const float* box; };   // middle and diameter of the circle, colour of the label's box
auto SpotOf(const GroundLabel& l, const Seen& s) -> Spot {
	const float d = s.d > 0 ? s.d : l.h / static_cast<float>(s.lines) * Cfg.size;
	// d = 0: the game made no room (the label under the mouse, or no wraps), the box begins at l.x
	return {s.cell, s.only ? l.x + l.w / 2 : s.d > 0 ? l.x + static_cast<float>(Half(s)) : l.x, l.y + l.h / 2, d, s.box};
}
auto DrawSign(const D2RL::PluginContext* context, const Ov::Frame* frame, const Spot& s) -> bool {
	const float half = s.d / 2 * CellSize / 76;   // the circle is 76 of the cell's 96 pixels wide
	const Ov::Point middle {s.x, s.y};
	const bool under = s.box != nullptr && std::max({s.box[0], s.box[1], s.box[2]}) > 0.06f;   // the label under the mouse has a coloured box
	const Ov::Color dark = under ? Ov::Color {s.box[0], s.box[1], s.box[2], 1} : SkDraw::Rgba(18, 16, 14, 1);
	(void)Overlay->drawFilledCircle(context, frame->canvas, &middle, 2 * half * 36 / CellSize, &dark);   // up to the middle of the ring's line
	if (s.cell == CellFilter) return SignMarked(context, Overlay, frame->canvas, Image, 0, SignMark::Filter, 0, LootMarksColour(), s.x, s.y, 2 * half, 1);
	if (SignFull(context, Overlay, frame->canvas, Image, s.cell, Cfg.full, Cfg.stones, s.x, s.y, 2 * half, 1)) return true;
	const Ov::Rect to {s.x - half, s.y - half, s.x + half, s.y + half};
	const Ov::ImageRect from {static_cast<std::uint32_t>(s.cell % CellsARow * CellSize), static_cast<std::uint32_t>(s.cell / CellsARow * CellSize), CellSize, CellSize};
	return Overlay->drawImage(context, frame->canvas, Image, &to, &from, nullptr) == Ov::Result::Success;
}

void DrawWithRing(const D2RL::PluginContext* context, const Ov::Frame* frame, const GroundLabel& label, const Seen& seen, bool mouse) {
	const Spot s = SpotOf(label, seen);
	const auto ring = [&](bool over) { if (!seen.only) LabelBorderRing(context, frame->canvas, label.unit, mouse, s.x, s.y, s.d, over); };   // only the sign = no name, so no border
	ring(false);
	if (DrawSign(context, frame, s)) ++Drawn;
	ring(true);
}

auto __cdecl OnDraw(const D2RL::PluginContext* context, const Ov::Frame* frame, void*) noexcept -> Ov::FrameResult {
	const std::lock_guard<std::mutex> hold(Lock);
	const std::uint64_t now = NowMs();
	Drawn = 0;
	std::erase_if(Labels, [&](const auto& l) { return now - l.second.at > 80; });
	const bool mouse = Mouse.at != 0 && now - Mouse.at <= 80;
	if (Labels.empty() && !mouse) return Ov::FrameResult::Nothing;
	if (Image == Ov::InvalidImageHandle) {
		if (ImageTry != 0 && now - ImageTry < 5000) return Ov::FrameResult::Nothing;
		ImageTry = now;
		ImageResult = static_cast<std::uint32_t>(Overlay->loadImage(context, Atlas, 0, &Image, nullptr));
		if (Image == Ov::InvalidImageHandle) return Ov::FrameResult::Nothing;
	}
	if (!Labels.empty()) {
		GroundLabel list[64];
		const int n = GroundLabels(list, 64);
		InList = static_cast<std::uint32_t>(n);
		for (int i = 0; i < n; ++i)
			if (const auto at = Labels.find(list[i].unit); at != Labels.end()) DrawWithRing(context, frame, list[i], at->second, false);
	}
	if (mouse) DrawWithRing(context, frame, Mouse.box, Mouse.sign, true);
	return Drawn != 0 ? Ov::FrameResult::Drawn : Ov::FrameResult::Nothing;
}

// ---- console, Options > Extensions ---------------------------------------------------------------------------------------------------------
void Say(const D2RL::PluginContext* context, const char* line) { context->LogInfo(line); context->WriteConsoleMessage(line); }
auto Command(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	if (command->argsLength != 0) PadTest = std::clamp(std::atoi(std::string(command->args, command->argsLength).c_str()), 0, 30);
	char line[300];
	std::snprintf(line, sizeof(line), "sklabel: %s; %s; labels asked %u, changed %u (item result %u), blanks %d; %u in the game's list, %u signs drawn; picture %s (result %u)", Status.c_str(),
		Cfg.on ? "on" : "off", Calls, Edits, InfoResult, PadTest, InList, Drawn, Image != Ov::InvalidImageHandle ? "loaded" : "NOT loaded", ImageResult);
	Say(command->plugin, line);
	GroundLabel list[64];
	const int n = GroundLabels(list, 64);
	std::snprintf(line, sizeof(line), "sklabel: room for the circles %s; %u measured, %u boxes", RoomStatus.c_str(), Rooms, Boxes);
	Say(command->plugin, line);
	std::snprintf(line, sizeof(line), "sklabel: under the mouse: item %u, box %.0f,%.0f size %.0f x %.0f, %llu ms ago", Mouse.box.unit, Mouse.box.x, Mouse.box.y, Mouse.box.w, Mouse.box.h,
		static_cast<unsigned long long>(Mouse.at == 0 ? 0 : NowMs() - Mouse.at));
	Say(command->plugin, line);
	for (int i = 0; i < n && i < 20; ++i) {
		std::snprintf(line, sizeof(line), "sklabel: item %u at %.0f,%.0f size %.0f x %.0f, Loot Filter %s", list[i].unit, list[i].x, list[i].y, list[i].w, list[i].h, LootShown(list[i].unit) ? "shows it" : "hides it");
		Say(command->plugin, line);
	}
	return D2RL::ConsoleCommandResult::Handled;
}
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Item> v {E("Sign size", Sect, "size", "130", {{"100", "100%"}, {"130", "130%"}, {"160", "160%"}}),
		E("Sign look", Sect, "look", "one", {{"one", "One colour"}, {"full", "Full colour"}}),
		E("Healing and mana", Sect, "potion_look", "fuller", {{"fuller", "Bigger and fuller"}, {"dots", "Dots"}, {"number", "Number"}}),
		E("Rune signs", Sect, "rune_colours", "text", {{"text", "Default"}, {"kind", "Low, middle, high"}, {"many", "Many colours"}, {"stones", "Rune stones"}}),
		X("Look and rune signs also count for the exact signs on the map."),
		X("Full colour: the game's item pictures, also for all potions."), X("Rune stones: the game's own rune pictures."), H("Show")};
	for (const auto& k : Kinds) v.push_back(B(k.label, Sect, k.key, "true"));
	v.push_back(H("Only the sign, no name"));
	for (const auto& k : Kinds) if (k.onlyKey != nullptr) v.push_back(B(std::strcmp(k.key, "gold") == 0 ? "Gold (off: with the number)" : k.label, Sect, k.onlyKey, k.only ? "true" : "false"));
	return v;
}

}  // namespace

auto LabelsShown() noexcept -> bool { return AskedAt != 0 && NowMs() - AskedAt < 120; }
auto LabelSignsHoverPending() noexcept -> bool {
	const std::lock_guard<std::mutex> hold(Lock);
	return std::exchange(Mouse.pending, false);
}
void LabelSignsHoverBox(int x, int y, int w, int h) noexcept {
	const std::lock_guard<std::mutex> hold(Lock);
	if (w <= 0 || h <= 0) return;
	Mouse.box.x = static_cast<float>(x); Mouse.box.y = static_cast<float>(y);
	Mouse.box.w = static_cast<float>(w); Mouse.box.h = static_cast<float>(h);
	Mouse.at = NowMs();
}

auto LabelSignName(const GroundLabel& label, bool mouse, GroundLabel& name) noexcept -> bool {
	const std::lock_guard<std::mutex> hold(Lock);
	name = label;
	const Seen* s = nullptr;
	if (mouse) { if (Mouse.box.unit == label.unit && NowMs() - Mouse.at <= 80) s = &Mouse.sign; }
	else if (const auto at = Labels.find(label.unit); at != Labels.end()) s = &at->second;
	if (s == nullptr) return true;   // no sign: the label is the name
	if (s->only) return false;
	const float under = SpotOf(label, *s).x - label.x;   // the line starts under the middle of the sign
	name.x += under;
	name.w -= under;
	if (s->d > 0 && s->h > 0) { name.y += (label.h - static_cast<float>(s->h)) / 2; name.h = static_cast<float>(s->h); }   // the game made room for the sign, the box kept its height
	return true;
}

void LabelSignsSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Label Signs",
		.desc = "Signs in the labels of drops",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.note = MarksNote,
	});
}

auto LabelSignsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	for (int i = 0; i < CellCount; ++i) CellByName[Cells[i]] = i;
	ReadSettings();
	if (!context->RegisterConsoleCommand("sklabel", Command, "Skorbis: Label Signs state (labels on the screen, signs)."))
		context->LogInfo("Label Signs: console command sklabel could not be registered.");
	const auto off = [&](const char* why) { Status = why; context->LogInfo(("Label Signs: " + Status).c_str()); return false; };
	if (!GroundLabelsReady()) return off("off: other game build");
	if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceDrawTrianglesFieldEnd)
		|| context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)
		|| context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceGroundItemLabelFieldEnd))
		return off("off: needs D2RLoader 1.4.2 or newer");
	const Ov::FrameListenerRegistration draw {.structSize = Ov::FrameListenerRegistrationSize, .flags = 0, .priority = 0, .reserved = 0,
		.phase = Ov::Phase::AfterGameUi, .minIntervalMs = 0, .callback = OnDraw, .userData = nullptr};
	if (Overlay->registerFrameListener(context, &draw, &DrawCb) != Ov::Result::Success) return off("off: overlay callback refused");
	// last (low priority): our blanks go in front of whatever other plugins made of the name
	const D2RL::SharedEvents::GroundItemLabelListener label {D2RL::SharedEvents::GroundItemLabelListenerSize, 0, -100, 0, OnLabel, nullptr};
	if (Events->registerGroundItemLabelListener(context, &label, &LabelCb) != D2RL::SharedEvents::Result::Success) return off("off: label listener refused");
	InstallRoom();
	Status = "ready";
	context->LogInfo(("Label Signs ready (console sklabel), room for the circles " + RoomStatus + ".").c_str());
	return true;
}

void LabelSignsUnload() noexcept {
	if (Ctx == nullptr) return;
	if (Mut != nullptr && Transaction != D2RL::Mutations::InvalidTransactionHandle) {
		(void)Mut->revertTransaction(Ctx, Transaction);
		Transaction = D2RL::Mutations::InvalidTransactionHandle;
	}
	if (Events != nullptr && LabelCb != D2RL::SharedEvents::InvalidHandle) (void)Events->unregisterGroundItemLabelListener(Ctx, LabelCb);
	if (Overlay != nullptr && DrawCb != Ov::InvalidListenerHandle) (void)Overlay->unregisterListener(Ctx, DrawCb);
	if (Overlay != nullptr) SignFullUnload(Ctx, Overlay);
	if (Overlay != nullptr && Image != Ov::InvalidImageHandle) (void)Overlay->releaseImage(Ctx, Image);
	LabelCb = D2RL::SharedEvents::InvalidHandle;
	DrawCb  = Ov::InvalidListenerHandle;
	Image   = Ov::InvalidImageHandle;
}
