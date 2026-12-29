// Skorbis Merc Bundle - the Act 4 mercenary: Tyrael hires.
//
// 1. Who hires is a fixed table inside the game, one row per NPC. Tyrael is in it, he resurrects but does not hire. Two bytes of his
//    row change: "hires" 0 -> 1, and the quest that must be done first: Terror's End -> the Fallen Angel (as Kashya and Qual-Kehk ask
//    for a quest of their act).
// 2. His menu gets the game's own "hire" line (the loader's NPC menu service). It opens the game's hire window the way the other
//    sellers do: by the game function behind their line. The line shows only while 1 is in and the quest is done.
// The mercenary himself is data (d2rmm/mod.js). Those rows are always there, so a character who has him always loads (without
// them the game refuses the character: "bad hireables"); the switch
// only decides whether Tyrael hires.

#include "merc.h"

#include <cstring>
#include <mutex>

namespace {

namespace Mut = D2RL::Mutations;
namespace Tab = D2RL::DataTables;

constexpr std::int64_t  Tyrael = 367;         // his monstats row
constexpr std::uint64_t RowRva = 0x237EDA8;   // game build 3.4.95032
constexpr std::size_t   HiresAt = 7, QuestAt = 16;
constexpr unsigned char Stock[28] = {
	0x6F, 0x01, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x6D, 0x00, 0x00, 0x00,
	0x1B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF,
};
constexpr std::uint32_t FallenAngel = 25;     // quest record; bit 0 = done

// the game function behind "hire" in an NPC menu (char (char bank)): closes the menu, opens the hire window
constexpr std::uint64_t HireWindowRva = 0x112620;   // game build 3.4.95032
constexpr unsigned char HireWindowBytes[48] = {
	0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x55, 0x48, 0x8D, 0xAC, 0x24, 0xD0,
	0xFD, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x30, 0x03, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x87, 0x8C, 0x8B,
	0x02, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x85, 0x20, 0x02, 0x00, 0x00, 0x0F, 0xB6, 0xD9, 0x33, 0xF6,
};
using HireWindowFn = char(__fastcall*)(char bank);

std::mutex                   Lock;
const D2RL::PanelService*    Panels   = nullptr;
const D2RL::WorldService*    World    = nullptr;
D2RL::Panels::NpcMenuEntryHandle Entry = 0;                               // UI thread: Tyrael's "hire" line
const D2RL::MutationService* Mutation = nullptr;
Mut::TransactionHandle       Active   = Mut::InvalidTransactionHandle;   // set = Tyrael hires
bool                         TablesRead = false, HasRows = false;
std::string                  Problem;                                     // why it can not work, "" = fine

// does hireling.txt have a mercenary that Tyrael sells?
auto RowsThere(const D2RL::PluginContext* context) -> bool {
	if (Tables == nullptr) return false;
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	if (Tables->getColumnInfo(context, Tab::TableId::Hireling, "Seller", &column) != Tab::Result::Success) return false;
	for (std::uint32_t index = 0; index < 4096; ++index) {
		Tab::RowView row {};
		row.structSize = Tab::RowViewSize;
		if (Tables->getRow(context, Tab::Bank::Rotw, Tab::TableId::Hireling, index, &row) != Tab::Result::Success) return false;
		Tab::ColumnValue value {};
		value.structSize = Tab::ColumnValueSize;
		value.type       = column.type;
		if (Tables->readColumn(context, &row, &column, &value) == Tab::Result::Success && value.integer == Tyrael) return true;
	}
	return false;
}

// ---- Tyrael's menu line (UI thread) ---------------------------------------------------------------------------------------------

void __cdecl OnHireLine(const D2RL::PluginContext* context, const D2RL::Panels::NpcMenuEvent*, void*) noexcept {
	if (SkCall::May(context, HireWindowRva, HireWindowBytes)) (void)reinterpret_cast<HireWindowFn>(context->exeBase + HireWindowRva)(static_cast<char>(Tab::Bank::Rotw));
}

auto QuestDone(const D2RL::PluginContext* context) -> bool {
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	bool done = false;
	return Units != nullptr && Units->getLocalPlayer(context, &player) == D2RL::Units::Result::Success
		&& World->getQuestFlag(context, player, FallenAngel, 0, &done) == D2RL::World::Result::Success && done;
}

void __cdecl UpdateLine(const D2RL::PluginContext* context, void*) noexcept {
	bool want = false;
	{
		std::lock_guard<std::mutex> guard(Lock);
		want = Active != Mut::InvalidTransactionHandle;
	}
	want = want && QuestDone(context);
	if (want == (Entry != 0)) return;
	if (!want) {
		(void)Panels->unregisterNpcMenuEntry(context, Entry);
		Entry = 0;
		return;
	}
	D2RL::Panels::NpcMenuEntryRegistration line {};
	line.structSize = D2RL::Panels::NpcMenuEntryRegistrationSize;
	line.priority   = 100;
	line.npcClassId = static_cast<std::uint32_t>(Tyrael);
	line.labelKey   = "@d2r:NPCMenuHire";
	line.callback   = OnHireLine;
	if (Panels->registerNpcMenuEntry(context, &line, &Entry) != D2RL::Panels::Result::Success) {
		Entry = 0;
		context->LogInfo("Act 4 mercenary: the loader did not take Tyrael's menu line.");
	}
}

// game entered, act or area changed, quest done
void __cdecl OnGameplay(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept { UpdateLine(context, nullptr); }

// ---- the NPC table --------------------------------------------------------------------------------------------------------------

auto Open(const D2RL::PluginContext* context) -> std::string {
	if (!GameHas(context, RowRva, Stock)) return "the game's NPC table is not the one of build 3.4.95032, or another plugin changed it";
	if (!SkCall::May(context, HireWindowRva, HireWindowBytes)) return "the game's hire window function is not the one of build 3.4.95032, or another plugin changed it";
	unsigned char want[sizeof(Stock)];
	std::memcpy(want, Stock, sizeof(want));
	want[HiresAt] = 0x01;
	want[QuestAt] = 0x1A;
	Mut::TransactionHandle transaction = Mut::InvalidTransactionHandle;
	if (Mutation->beginTransaction(context, &transaction) != Mut::Result::Success) return "the loader takes no change now";
	Mut::BytePatchRequest patch {};
	patch.structSize   = Mut::BytePatchRequestSize;
	patch.rva          = RowRva;
	patch.expected     = Stock;
	patch.expectedSize = sizeof(Stock);
	patch.bytes        = want;
	patch.size         = sizeof(want);
	Mut::OperationHandle operation = Mut::InvalidOperationHandle;
	Mut::CommitResult    result {};
	result.structSize = Mut::CommitResultSize;
	auto r = Mutation->stageBytePatch(context, transaction, &patch, &operation);
	if (r == Mut::Result::Success) r = Mutation->commit(context, transaction, &result);
	if (r == Mut::Result::Success) {
		Active = transaction;
		return "";
	}
	(void)Mutation->cancelTransaction(context, transaction);
	std::string why = "the loader refused the change (result " + std::to_string(static_cast<unsigned>(r)) + ", reason " + std::to_string(static_cast<unsigned>(result.failureReason)) + ")";
	if (result.ownerPluginId[0] != 0) why += std::string(", the plugin ") + result.ownerPluginId + " changed it";
	return why;
}

auto Wanted() -> bool { return CfgBool("bundle", "enabled", true) && CfgBool("act_4_mercenary", "enabled", true); }

}  // namespace

void Act4Init(const D2RL::PluginContext* context) noexcept {
	using Query = D2RL::ServiceQueryResult;
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (Threads == nullptr || context->QueryService(&Mutation) != Query::Success || !D2RL::HasMutationServiceField(Mutation, D2RL::MutationServiceRevertTransactionFieldEnd)
		|| context->QueryService(&Panels) != Query::Success || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceUnregisterNpcMenuEntryFieldEnd)
		|| context->QueryService(&World) != Query::Success || !D2RL::HasWorldServiceField(World, D2RL::WorldServiceGetQuestFlagFieldEnd)
		|| context->QueryService(&lifecycle) != Query::Success) {
		Mutation = nullptr;
		return;
	}
	using Kind = D2RL::Lifecycle::GameplayEventKind;
	for (const Kind kind : {Kind::LocalPlayerReady, Kind::ActChanged, Kind::LevelChanged, Kind::QuestCompleted}) {
		D2RL::Lifecycle::GameplayEventListener listener {};
		listener.structSize = D2RL::Lifecycle::GameplayEventListenerSize;
		listener.kind       = kind;
		listener.callback   = OnGameplay;
		D2RL::Lifecycle::ListenerHandle handle = 0;
		if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) Mutation = nullptr;
	}
}

void Act4ReadTables(const D2RL::PluginContext* context) noexcept {
	{
		std::lock_guard<std::mutex> guard(Lock);
		HasRows    = RowsThere(context);
		TablesRead = true;
	}
	Act4Refresh(context);
}

void Act4Refresh(const D2RL::PluginContext* context) noexcept {
	try {
		std::lock_guard<std::mutex> guard(Lock);
		const bool want = Wanted() && TablesRead && HasRows && Mutation != nullptr;
		if (want == (Active != Mut::InvalidTransactionHandle)) return;
		if (want) {
			Problem = Open(context);
		} else {
			const auto r = Mutation->revertTransaction(context, Active);
			if (r == Mut::Result::Success) Active = Mut::InvalidTransactionHandle;
			Problem = r == Mut::Result::Success ? "" : "the loader could not take the change back (result " + std::to_string(static_cast<unsigned>(r)) + "), restart the game";
		}
		(void)Threads->runOnUiThread(context, UpdateLine, nullptr);
	} catch (...) {
	}
}

auto Act4Status() -> std::string {
	std::lock_guard<std::mutex> guard(Lock);
	const std::string head = "Act 4 mercenary: ";
	if (Active != Mut::InvalidTransactionHandle) return Wanted() ? head + "on - Tyrael hires, after the quest the Fallen Angel" : head + "still on - " + Problem;
	if (!CfgBool("bundle", "enabled", true)) return head + "off - the bundle is switched off in the settings";
	if (!Wanted()) return head + "off - switched off in the settings";
	if (Mutation == nullptr) return head + "off - this D2RLoader lacks a service it needs (1.4.2 or newer)";
	if (!TablesRead) return head + "waits for the game's tables";
	if (!HasRows) return head + "off - the data mod \"Skorbis Merc Bundle\" is not installed, or an older one";
	return head + "off - " + Problem;
}
