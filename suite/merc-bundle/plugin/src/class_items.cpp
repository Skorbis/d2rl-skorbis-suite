// Skorbis Merc Bundle - Paladin shields for the Act 3 mercenary, nothing to throw for two of the Act 5 ones.
//
// Items of one class: the game lets a mercenary use those of ONE class (hireling.txt, equivalentcharclass). The Act 3 one counts as a
// Sorceress, for the orbs (d2rmm/mod.js). Three game functions ask "may he use this item?" and all get his class from a fourth one. While
// one of the three is about him and a Paladin item, the fourth one answers Paladin. Everything else stays the game's own answer.
// Which shields go into which hand is data.
//
// Throwing axes are axes, so by the data the Act 5 ones with Frenzy and with the war cries could hold them. They are for the one who throws, and
// he takes nothing else. Without the option "Reworked mercenaries" he has no Double Throw and is one more with Frenzy. The player's side of the
// question says no here. Only that side: whatever he holds stays with him when a character loads, also when the option has changed.

#include "merc.h"

#include <D2RLPlugin/data_tables.h>

#include <array>
#include <iterator>
#include <map>

namespace {

namespace Mut = D2RL::Mutations;

struct Unit { std::uint32_t type, classId; };   // the start of the game's unit

constexpr std::uint32_t Monster = 1, IronWolf = 359;   // unit type, monstats row
constexpr int           DoubleThrow = 140;   // skills.txt row
constexpr int           Paladin = 3;

// game build 3.4.95032
constexpr std::uint64_t MeetsRva = 0x36BC50, ClientMayRva = 0x159E60, HostMayRva = 0x472B10, MercClassRva = 0x3473D0, ItemClassRva = 0x374130;
constexpr unsigned char MeetsBytes[16] = {0x4C, 0x89, 0x4C, 0x24, 0x20, 0x44, 0x89, 0x44, 0x24, 0x18, 0x55, 0x56, 0x57, 0x48, 0x83, 0xEC};
constexpr unsigned char ClientMayBytes[16] = {0x40, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xF1, 0xE8, 0x3E, 0x35};
constexpr unsigned char HostMayBytes[16] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xFA, 0x4C};
constexpr unsigned char MercClassBytes[16] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0xC1, 0x48, 0x85, 0xC9, 0x75, 0x1D, 0x88, 0x4C, 0x24, 0x30};
constexpr unsigned char ItemClassBytes[16] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xC9};

using MeetsFn     = std::uint64_t(__fastcall*)(Unit* item, Unit* user, int worn, int* strength, std::uint32_t* dexterity, std::uint32_t* level, int anySlot);
using ClientMayFn = char(__fastcall*)(Unit* merc, Unit* item);
using HostMayFn   = bool(__fastcall*)(Unit** merc, Unit* item);
using MercClassFn = std::uint64_t(__fastcall*)(Unit* merc);
using ItemClassFn = std::uint64_t(__fastcall*)(Unit* item);

MeetsFn     NextMeets     = nullptr;
ClientMayFn NextClientMay = nullptr;
HostMayFn   NextHostMay   = nullptr;
MercClassFn NextMercClass = nullptr;
ItemClassFn ItemClass     = nullptr;
std::string Problem = "not started";

const D2RL::PluginContext* Ctx     = nullptr;
const D2RL::ItemService*   ItemSvc = nullptr;

// thro = everything to throw, with the potions; comb = axes, knives and javelins
auto IsType(const Unit* item, const char (&type)[5]) noexcept -> bool {
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	bool             is   = false;
	return ItemSvc != nullptr && Units->handleFromNative(Ctx, reinterpret_cast<const D2RL::Native::Unit*>(item), &unit) == D2RL::Units::Result::Success
		&& ItemSvc->isItemOfType(Ctx, unit, D2RL::Inventory::MakeItemTypeFourCC(type), &is) == D2RL::Items::Result::Success && is;
}

// a mercenary's class by hireling.txt: does Act 5 hire him out, and has he Double Throw?
struct Kind { bool act5 = false, throws = false; };
std::map<std::uint32_t, Kind> Kinds;   // UI thread
auto KindOf(std::uint32_t classId) -> Kind {
	namespace Tab = D2RL::DataTables;
	if (const auto is = Kinds.find(classId); is != Kinds.end()) return is->second;
	const char* const names[] = {"Version", "Class", "Act", "Skill1", "Skill2", "Skill3", "Skill4", "Skill5", "Skill6"};
	Tab::ColumnInfo   columns[std::size(names)] {};
	for (std::size_t i = 0; i < std::size(names); ++i) {
		columns[i].structSize = Tab::ColumnInfoSize;
		if (Tables == nullptr || Tables->getColumnInfo(Ctx, Tab::TableId::Hireling, names[i], &columns[i]) != Tab::Result::Success) return {};
	}
	Kind kind {};
	for (std::uint32_t index = 0; index < 4096; ++index) {
		Tab::RowView row {};
		row.structSize = Tab::RowViewSize;
		if (Tables->getRow(Ctx, Tab::Bank::Rotw, Tab::TableId::Hireling, index, &row) != Tab::Result::Success) break;
		int cells[std::size(names)] {};
		for (std::size_t i = 0; i < std::size(names); ++i) {
			Tab::ColumnValue value {};
			value.structSize = Tab::ColumnValueSize;
			value.type       = columns[i].type;
			if (Tables->readColumn(Ctx, &row, &columns[i], &value) == Tab::Result::Success) cells[i] = static_cast<int>(value.integer);
		}
		if (cells[0] != 100 || cells[1] != static_cast<int>(classId)) continue;
		kind.act5 = kind.act5 || cells[2] == 5;
		for (std::size_t i = 3; i < std::size(names); ++i) kind.throws = kind.throws || cells[i] == DoubleThrow;
	}
	return Kinds[classId] = kind;
}

// the Act 5 ones: who throws takes only things to throw, the others take none
auto WrongHand(const Unit* merc, const Unit* item) noexcept -> bool {
	try {
		if (merc == nullptr || item == nullptr || merc->type != Monster) return false;
		const Kind kind = KindOf(merc->classId);
		return kind.act5 && (kind.throws ? IsType(item, "weap") && !IsType(item, "comb") : IsType(item, "thro"));
	} catch (...) {
		return false;
	}
}

thread_local const Unit* AsPaladin = nullptr;   // this one counts as a Paladin now

// for the time of one question
class Question {
public:
	Question(const Unit* merc, Unit* item) noexcept : before(AsPaladin) {
		const bool his = merc != nullptr && item != nullptr && merc->type == Monster && merc->classId == IronWolf;
		AsPaladin = his && static_cast<int>(ItemClass(item)) == Paladin ? merc : nullptr;
	}
	~Question() { AsPaladin = before; }
	Question(const Question&)                    = delete;
	auto operator=(const Question&) -> Question& = delete;

private:
	const Unit* before;
};

auto __fastcall MeetsWrap(Unit* item, Unit* user, int worn, int* strength, std::uint32_t* dexterity, std::uint32_t* level, int anySlot) noexcept -> std::uint64_t {
	const Question question(user, item);
	return NextMeets(item, user, worn, strength, dexterity, level, anySlot);
}

auto __fastcall ClientMayWrap(Unit* merc, Unit* item) noexcept -> char {
	const Question question(merc, item);
	if (WrongHand(merc, item)) return 0;
	return NextClientMay(merc, item);
}

auto __fastcall HostMayWrap(Unit** merc, Unit* item) noexcept -> bool {
	const Question question(merc != nullptr ? *merc : nullptr, item);
	return NextHostMay(merc, item);
}

auto __fastcall MercClassWrap(Unit* merc) noexcept -> std::uint64_t { return merc != nullptr && merc == AsPaladin ? Paladin : NextMercClass(merc); }

auto Install(const D2RL::PluginContext* context) -> std::string {
	const D2RL::MutationService* mutation = nullptr;
	if (context->QueryService(&mutation) != D2RL::ServiceQueryResult::Success || !D2RL::HasMutationServiceField(mutation, D2RL::MutationServiceRevertTransactionFieldEnd)) return "it needs D2RLoader 1.4.2 or newer";
	if (!GameHas(context, MeetsRva, MeetsBytes) || !GameHas(context, ClientMayRva, ClientMayBytes) || !GameHas(context, HostMayRva, HostMayBytes)
		|| !GameHas(context, MercClassRva, MercClassBytes) || !GameHas(context, ItemClassRva, ItemClassBytes)) return "the game's functions are not the ones of build 3.4.95032, or another plugin changed them";
	ItemClass = reinterpret_cast<ItemClassFn>(context->exeBase + ItemClassRva);

	Mut::TransactionHandle transaction = Mut::InvalidTransactionHandle;
	if (mutation->beginTransaction(context, &transaction) != Mut::Result::Success) return "the loader takes no change now";
	struct Wrap { std::uint64_t rva; void* wrapper; void** next; Mut::OperationHandle operation; };
	std::array<Wrap, 4> wraps {{
		{MeetsRva, reinterpret_cast<void*>(&MeetsWrap), reinterpret_cast<void**>(&NextMeets), Mut::InvalidOperationHandle},
		{ClientMayRva, reinterpret_cast<void*>(&ClientMayWrap), reinterpret_cast<void**>(&NextClientMay), Mut::InvalidOperationHandle},
		{HostMayRva, reinterpret_cast<void*>(&HostMayWrap), reinterpret_cast<void**>(&NextHostMay), Mut::InvalidOperationHandle},
		{MercClassRva, reinterpret_cast<void*>(&MercClassWrap), reinterpret_cast<void**>(&NextMercClass), Mut::InvalidOperationHandle},
	}};
	auto r = Mut::Result::Success;
	for (auto& wrap : wraps) {
		Mut::FunctionWrapRequest request {};
		request.structSize  = Mut::FunctionWrapRequestSize;
		request.functionRva = wrap.rva;
		request.wrapper     = wrap.wrapper;
		if (r == Mut::Result::Success) r = mutation->stageFunctionWrap(context, transaction, &request, &wrap.operation);
	}
	Mut::CommitResult result {};
	result.structSize = Mut::CommitResultSize;
	if (r == Mut::Result::Success) r = mutation->commit(context, transaction, &result);
	if (r != Mut::Result::Success) {
		(void)mutation->cancelTransaction(context, transaction);
		return "the loader refused the wraps (result " + std::to_string(static_cast<unsigned>(r)) + ", reason " + std::to_string(static_cast<unsigned>(result.failureReason)) + ")";
	}
	for (auto& wrap : wraps) {
		if (mutation->getFunctionWrapNext(context, transaction, wrap.operation, wrap.next) != Mut::Result::Success || *wrap.next == nullptr) {
			(void)mutation->revertTransaction(context, transaction);
			return "the loader gave no way back into the game";
		}
	}
	return "";
}

}  // namespace

void ClassItemsInit(const D2RL::PluginContext* context) noexcept {
	try {
		Ctx = context;
		if (Units == nullptr || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceHandleFromNativeFieldEnd) || context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success
			|| !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)) ItemSvc = nullptr;
		Problem = Install(context);
	} catch (...) {
		Problem = "it failed";
	}
}

auto ClassItemsStatus() -> std::string { return "Paladin shields for the Act 3 mercenary: " + (Problem.empty() ? std::string("on") : "off - " + Problem); }
