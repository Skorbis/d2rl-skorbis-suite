// Skorbis Merc Bundle - the NPC's menu of several mercenaries (part of several_mercs.cpp, only while that is on). UI thread.
//
// With two or more mercenaries:
//   menu        talk / "Resurrect mercenaries (3): price" (one dead: "Resurrect Name: price") / "mercenary options" in place of "hire" / cancel
//   options     a second menu: resurrect mercenary and dismiss mercenary open a list (several_ui.cpp), hire mercenary the game's window
// To resurrect we tell the game name and price and then run the game's own click on its line "Resurrect", so the game takes the gold and
// checks everything, one mercenary at a time.
// With a controller the menu stays the game's own: our lists take the mouse only.
// The SDK's menu lines come after all lines of the game and have a fixed text, so the lines go in where the game adds its own.

#include "merc.h"
#include "several_texts.h"

#include <array>
#include <atomic>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

namespace Mut = D2RL::Mutations;

const D2RL::PluginContext*       Ctx   = nullptr;
const D2RL::LocalizationService* Words = nullptr;

// ---- the game's code, build 3.4.95032 -------------------------------------------------------------------------------------------------

constexpr std::uint64_t AddLineRva = 0x1E9030, RezClickRva = 0x113130, HireClickRva = 0x112620, CancelRva = 0x112C30, CloseRva = 0x1E9390, NewDialogRva = 0x1E90E0;
constexpr unsigned char AddLineBytes[16] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83};
constexpr unsigned char CancelBytes[16]  = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x0D, 0x75, 0x5B, 0x93, 0x02, 0x48, 0x85, 0xC9, 0x74, 0x10};
constexpr unsigned char NewDialogBytes[16] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x49, 0x8B, 0xF9, 0x49};
constexpr unsigned char CloseBytes[16]   = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x39, 0x0D, 0x15, 0xD6, 0x8A, 0x02, 0x74, 0x14, 0x48, 0x8D, 0x4C};   // +7 points to the open dialog
constexpr unsigned char RezClickBytes[60] = {   // the click on "Resurrect": holds the addresses of name, price and NPC
	0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x0D, 0x73, 0x56, 0x93, 0x02, 0x33, 0xDB, 0x48, 0x85, 0xC9, 0x74, 0x0C,
	0xE8, 0x47, 0x62, 0x0D, 0x00, 0x48, 0x89, 0x1D, 0x60, 0x56, 0x93, 0x02, 0x44, 0x0F, 0xB7, 0x05, 0x98, 0x2A, 0x19, 0x02,
	0xB1, 0x52, 0x44, 0x8B, 0x0D, 0x2F, 0x55, 0x93, 0x02, 0x8B, 0x15, 0xF5, 0x55, 0x93, 0x02, 0xE8, 0x14, 0x96, 0xFD, 0xFF,
};
constexpr std::uint64_t RezNameRva = RezClickRva + 0x28 + 0x02192A98, RezPriceRva = RezClickRva + 0x31 + 0x0293552F, NpcUnitRva = RezClickRva + 0x37 + 0x029355F5;
constexpr std::uint64_t MenuRva = RezClickRva + 0x0D + 0x02935673, NpcBusyRva = NpcUnitRva + 4;   // the menu's dialog; the player is with an NPC
constexpr std::uint64_t NpcClassRva = NpcUnitRva + 8, OpenDialogRva = CloseRva + 0x0B + 0x028AD615;

using Dialog    = unsigned char;   // +0xC number of the dialog, +0x10 x, +0x14 y, +0x1C lines in it (10 at most)
using LineFn    = std::uint64_t(__fastcall*)();
using AddLineFn = void(__fastcall*)(Dialog* dialog, const char* text, int color, int kind, void* click, int selectable);
using NewDialogFn = Dialog*(__fastcall*)(int x, int y, void* closed, void* escape, int flag, int flag2);
using CloseFn   = void(__fastcall*)(Dialog* dialog);

constexpr std::uint32_t Tyrael = 367, NoUnit = 0xFFFFFFFFU;

AddLineFn   NextAddLine = nullptr;
std::string Why = "not started";

template <typename T>
auto Game(std::uint64_t rva) -> T& { return *reinterpret_cast<T*>(Ctx->exeBase + rva); }
auto Code(std::uint64_t rva) -> void* { return reinterpret_cast<void*>(Ctx->exeBase + rva); }
void Log(const std::string& text) { Ctx->LogInfo(("Mercenary menu: " + text).c_str()); }

// ---- the lines --------------------------------------------------------------------------------------------------------------------------

int                   MenuNumber = -1;       // the dialog the lines go into
bool                  RezThere   = false, OptionsThere = false, HireThere = false;   // in this menu
int                   MenuX = 0, MenuY = 0;
std::uint64_t         OptionsAt  = 0;        // open the options at this time, 0 = no
bool                  FromMenu   = false;    // the list was opened from the options
bool                  AllOfThem  = false;    // "Resurrect all" runs: one after the other, each time the menu comes back
std::uint32_t         LastOfAll  = NoUnit;
std::uint64_t         AllSince   = 0;

auto Text(const char* key, std::uint32_t id, const char* fallback) -> std::string {
	char          text[200] {};
	std::uint32_t need = 0;
	if (Words == nullptr) return fallback;
	const auto r = key != nullptr ? Words->getStringByKey(Ctx, key, text, sizeof(text), &need) : Words->getStringById(Ctx, id, text, sizeof(text), &need);
	return r == D2RL::Localization::Result::Success && text[0] != 0 ? text : fallback;
}

void Put(std::string& text, const char* mark, const std::string& value) {
	const std::size_t at = text.find(mark);
	if (at != std::string::npos) text.replace(at, 2, value);
}

void Click(const DeadMerc& merc) {
	Game<std::uint16_t>(RezNameRva) = static_cast<std::uint16_t>(merc.nameId);
	Game<std::int32_t>(RezPriceRva) = merc.price;
	SeveralResurrectThis(merc.unit);   // two may have the same name, and the command only has the name
	Log("resurrect " + merc.name + " (unit " + std::to_string(static_cast<std::int32_t>(merc.unit)) + ") for " + std::to_string(merc.price));
	(void)reinterpret_cast<LineFn>(Code(RezClickRva))();   // closes the menu; the game opens it again when he is back
}

auto __fastcall ClickResurrect() noexcept -> std::uint64_t {   // all of them, or the only one
	try {
		const auto dead = SeveralDead();
		if (dead.empty()) return 1;
		AllOfThem = dead.size() > 1;
		AllSince  = GetTickCount64();
		LastOfAll = dead.front().unit;
		Click(dead.front());
	} catch (...) {
	}
	return 1;
}

// the menu is back after one of "all"
void __cdecl NextOfAll(const D2RL::PluginContext*, void*) noexcept {
	try {
		if (!AllOfThem) return;
		const auto dead = SeveralDead();
		// he is still dead: not enough gold, the game has said so
		if (dead.empty() || dead.front().unit == LastOfAll || GetTickCount64() - AllSince > 15000 || Game<Dialog*>(OpenDialogRva) == nullptr) {
			AllOfThem = false;
			return;
		}
		LastOfAll = dead.front().unit;
		Click(dead.front());
	} catch (...) {
		AllOfThem = false;
	}
}

auto Count(const Dialog* dialog) -> int { return *reinterpret_cast<const int*>(dialog + 0x1C); }

// ---- the second menu ---------------------------------------------------------------------------------------------------------------------

void CloseMenu() {
	auto& menu = Game<Dialog*>(MenuRva);
	if (menu != nullptr && Game<Dialog*>(OpenDialogRva) == menu) reinterpret_cast<CloseFn>(Code(CloseRva))(menu);
	menu = nullptr;
}

void BackToOptions() {
	if (FromMenu) OptionsAt = GetTickCount64() + 250;   // whoever was sent away is gone then
	FromMenu = false;
}

template <MercList Which>
auto __fastcall ClickList() noexcept -> std::uint64_t {
	try {
		CloseMenu();
		FromMenu = true;
		if (!SeveralListOpen(Which)) BackToOptions();
	} catch (...) {
	}
	return 1;
}

// It takes the place of the NPC's menu, so the game's own clicks (hire, cancel, Escape) close it and end the talk as always.
void OpenOptions() {
	if (Game<std::int32_t>(NpcBusyRva) == 0 || Game<Dialog*>(OpenDialogRva) != nullptr) return;   // the player walked away
	if (SeveralController()) {   // taken up while a list was open: end the talk as the game's "cancel" does
		(void)reinterpret_cast<LineFn>(Code(CancelRva))();
		return;
	}
	const std::size_t count = SeveralSeen().all.size();
	const bool        dead  = !SeveralDead().empty();
	Dialog* const     menu  = reinterpret_cast<NewDialogFn>(Code(NewDialogRva))(MenuX, MenuY, Code(CancelRva), Code(CancelRva), 0, 1);
	if (menu == nullptr) return;
	Game<Dialog*>(MenuRva) = menu;
	NextAddLine(menu, Txt::OptionsTitle, 4, 1, nullptr, 0);
	if (dead) NextAddLine(menu, Txt::OptionResurrect, 0, 1, reinterpret_cast<void*>(&ClickList<MercList::Resurrect>), 1);
	if (HireThere) NextAddLine(menu, Txt::OptionHire, 0, 1, Code(HireClickRva), 1);
	if (count > 1) NextAddLine(menu, Txt::OptionDismiss, 0, 1, reinterpret_cast<void*>(&ClickList<MercList::Dismiss>), 1);
	NextAddLine(menu, Text(nullptr, 0x102E, "cancel").c_str(), 0, 1, Code(CancelRva), 1);
}

auto __fastcall ClickOptions() noexcept -> std::uint64_t {
	try {
		if (const Dialog* menu = Game<Dialog*>(MenuRva); menu != nullptr) {
			MenuX = *reinterpret_cast<const int*>(menu + 0x10);
			MenuY = *reinterpret_cast<const int*>(menu + 0x14);
		}
		CloseMenu();
		OpenOptions();
	} catch (...) {
	}
	return 1;
}

// ---- the NPC's menu: called by the game (and the loader) for every line of every dialog ----------------------------------------------------------

void AddResurrect(Dialog* dialog, const std::vector<DeadMerc>& dead, int kind) {
	std::int64_t sum = 0;
	for (const DeadMerc& merc : dead) sum += merc.price;
	std::string text = Txt::Fill(Txt::MenuResurrectAll, {std::to_string(dead.size()), std::to_string(sum)});
	if (dead.size() == 1) {   // the game's own line
		text = Text(nullptr, 22696, "Resurrect %s: %d");
		Put(text, "%s", dead.front().name);
		Put(text, "%d", std::to_string(sum));
	}
	NextAddLine(dialog, text.c_str(), 0, kind, reinterpret_cast<void*>(&ClickResurrect), 1);
	RezThere = true;
}

void __fastcall AddLineWrap(Dialog* dialog, const char* text, int color, int kind, void* click, int selectable) noexcept {
	try {
		if (dialog != nullptr && SeveralLive() && !SeveralController()) {
			const int number = *reinterpret_cast<const int*>(dialog + 0xC);
			if (number != MenuNumber || Count(dialog) == 0) {
				MenuNumber = number;
				RezThere = OptionsThere = HireThere = false;
			}
			const bool tyrael = Game<std::uint32_t>(NpcClassRva) == Tyrael, cancel = click == Code(CancelRva) && selectable != 0;
			const bool rez = click == Code(RezClickRva);
			// Tyrael's line comes from act4_merc.cpp through the loader
			const bool hire = click == Code(HireClickRva) || (tyrael && selectable != 0 && !cancel && text != nullptr && Text("d2r:NPCMenuHire", 0, "hire") == text);
			if (cancel && AllOfThem) (void)Threads->runOnUiThread(Ctx, NextOfAll, nullptr);
			if (rez || hire || (cancel && tyrael)) {
				const auto        dead  = SeveralDead();
				const std::size_t count = SeveralSeen().all.size();
				// right after somebody came back the game leaves its own line out, although others are still dead
				if (!RezThere && !dead.empty() && (dead.size() > 1 || !rez)) AddResurrect(dialog, dead, kind);
				else if (rez && !RezThere) RezThere = true, NextAddLine(dialog, text, color, kind, click, selectable);
				if (rez) return;
				HireThere |= hire;
				if (count > 1 && !OptionsThere) {
					NextAddLine(dialog, Txt::MenuOptions, color, kind, reinterpret_cast<void*>(&ClickOptions), 1);
					OptionsThere = true;
				}
				if (hire && OptionsThere) return;
			}
		}
	} catch (...) {
	}
	NextAddLine(dialog, text, color, kind, click, selectable);
}

auto Install() -> std::string {
	const std::string other = "the game's menu functions are not the ones of build 3.4.95032, or another plugin changed them";
	if (!GameHas(Ctx, AddLineRva, AddLineBytes) || !GameHas(Ctx, RezClickRva, RezClickBytes) || !GameHas(Ctx, CancelRva, CancelBytes)
		|| !GameHas(Ctx, CloseRva, CloseBytes) || !GameHas(Ctx, NewDialogRva, NewDialogBytes)) return other;
	const D2RL::MutationService* mutation = nullptr;
	if (Ctx->QueryService(&mutation) != D2RL::ServiceQueryResult::Success || !D2RL::HasMutationServiceField(mutation, D2RL::MutationServiceRevertTransactionFieldEnd)) return "this D2RLoader lacks a service it needs";
	Mut::TransactionHandle transaction = Mut::InvalidTransactionHandle;
	Mut::OperationHandle   operation   = Mut::InvalidOperationHandle;
	if (mutation->beginTransaction(Ctx, &transaction) != Mut::Result::Success) return "the loader takes no change now";
	Mut::FunctionWrapRequest request {};
	request.structSize  = Mut::FunctionWrapRequestSize;
	request.functionRva = AddLineRva;
	request.wrapper     = reinterpret_cast<void*>(&AddLineWrap);
	Mut::CommitResult result {};
	result.structSize = Mut::CommitResultSize;
	auto r = mutation->stageFunctionWrap(Ctx, transaction, &request, &operation);
	if (r == Mut::Result::Success) r = mutation->commit(Ctx, transaction, &result);
	if (r != Mut::Result::Success) {
		(void)mutation->cancelTransaction(Ctx, transaction);
		return "the loader refused the wrap (result " + std::to_string(static_cast<unsigned>(r)) + ")";
	}
	if (mutation->getFunctionWrapNext(Ctx, transaction, operation, reinterpret_cast<void**>(&NextAddLine)) != Mut::Result::Success || NextAddLine == nullptr) {
		(void)mutation->revertTransaction(Ctx, transaction);
		return "the loader gave no way back into the game";
	}
	return "";
}

}  // namespace

void SeveralMenuStart(const D2RL::PluginContext* context) {
	Ctx = context;
	if (context->QueryService(&Words) != D2RL::ServiceQueryResult::Success || !D2RL::HasLocalizationServiceField(Words, D2RL::LocalizationServiceRequiredSize)) Words = nullptr;
	Why = Install();
	Log(SeveralMenuStatus() + ".");
}

auto SeveralMenuStatus() -> std::string { return Why.empty() ? "mercenary options" : "as in the game - " + Why; }

void SeveralMenuFrame() {
	if (OptionsAt == 0 || GetTickCount64() < OptionsAt) return;
	OptionsAt = 0;
	if (Why.empty()) OpenOptions();
}

void SeveralListDone(MercList which, std::uint32_t unit) {
	if (which == MercList::Resurrect && unit != NoUnit) {
		for (const DeadMerc& merc : SeveralDead()) if (merc.unit == unit) {
			FromMenu  = false;
			AllOfThem = false;
			Click(merc);
			return;
		}
	}
	if (which != MercList::Resurrect && unit != NoUnit) SeveralDismiss(unit);
	BackToOptions();
}
