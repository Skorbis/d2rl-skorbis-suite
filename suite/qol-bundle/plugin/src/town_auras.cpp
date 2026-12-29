// Skorbis QoL Bundle - Friendly Auras in Town ([town_auras], on at first): your auras, those of your party, mercenaries and summons reach the friends in town too.
//
// An aura looks for its targets with the column aurafilter of skills.txt. Two bits of it keep town out: 0x2000 skips every room of a town (the auras of the
// Paladin, also when a mercenary or an item has them), 0x100 every unit that stands in one (the three spirits of the Druid). So in town each aura reaches only
// the one who has it. While the tables load we take these two bits out of the auras that help. The game asks InTown before a skill takes effect: the spirits have
// it empty and get it. Everything else is the game's own, as outside town: range, who is a friend, the better of two, the time, the end.
// The game leaves out who has "npc" in monstats.txt, but some people of a town do not (the barbarians of Harrogath, a guard, animals): for them the state is refused.
// The guards of Kurast are even of the same kind as the mercenaries of Act 3, so of a mercenary the loader has to say whose he is. We may not ask while a state
// goes on him: the first one is refused, we ask right after it, and the next pulse of the aura, 2 seconds later, has the answer.
// Not in the list: auras against enemies, and Redemption, there is nothing to redeem in town.
// Fixed when the tables load: a change needs a restart. The loader compares changed tables, so in multiplayer every PC needs the same choice. No hook, no address.
#include "qol.h"
#include "settings_model.h"
#include "timed_states.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/threads.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <set>
#include <utility>
#include <vector>

namespace {

namespace Fight = D2RL::Combat;
namespace Life  = D2RL::Lifecycle;
namespace Tab   = D2RL::DataTables;
namespace Unt   = D2RL::Units;

constexpr const char*   Sect        = "town_auras";
constexpr std::uint32_t Auras[]     = {   // rows of skills.txt
	98, 99, 100, 103, 104, 105, 108,      // Might, Prayer, Resist Fire, Thorns, Defiance, Resist Cold, Blessed Aim
	109, 110, 113, 115, 120, 122, 125,    // Cleansing, Resist Lightning, Concentration, Vigor, Meditation, Fanaticism, Salvation
	296, 297, 298,                        // Spirit of Barbs, Heart of Wolverine, Oak Sage: the aura each spirit has
	420,                                  // Tainted Resist Fire, of the Warlock's Tainted
};
constexpr std::uint32_t TownPeople[] = {   // rows of monstats.txt: friends for the game, in towns, without "npc", and nobody's summon
	151, 157, 158, 159, 268, 269,          // rat, birds, bat, bug, scorpion
	318, 319, 320, 429, 738,               // snake, parrot, fish, eagle, seagull
	358, 522, 523, 534, 535, 536,          // a guard of Lut Gholein, the barbarians and the prisoner of Harrogath
};
constexpr std::uint32_t AskState    = 39;       // row of states.txt that no skill and no item uses, see RootByLoader
constexpr std::size_t   MostAsked   = 256;
constexpr std::int64_t  NoTownRooms = 0x2000, NoUnitsInTown = 0x100, FriendsOnly = 0x10000;   // bits of aurafilter

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::DataTableService* Tables  = nullptr;
Tab::TableEditListenerHandle  TableCb = 0;
Fight::ListenerHandle         StateCb = Fight::InvalidHandle;
bool                          Ready   = false;

auto On() noexcept -> bool { return CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }

// ---- the tables, on the thread that loads them ------------------------------------------------------------------------------------------------------

std::atomic_int  Loads {0}, Opened {0}, Failed {0};
std::atomic_bool Applied {false};   // the switch was on when the tables were loaded

auto Column(const D2RL::PluginContext* context, const char* name, Tab::ColumnInfo& column) -> bool {
	column            = {};
	column.structSize = Tab::ColumnInfoSize;
	return Tables->getColumnInfo(context, Tab::TableId::Skills, name, &column) == Tab::Result::Success;
}
auto Read(const D2RL::PluginContext* context, const Tab::RowView& row, const Tab::ColumnInfo& column, std::int64_t& number) -> bool {
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	if (Tables->readColumn(context, &row, &column, &value) != Tab::Result::Success) return false;
	number = value.integer;
	return true;
}
auto Write(const D2RL::PluginContext* context, const Tab::RowView& row, const Tab::ColumnInfo& column, std::int64_t number) -> bool {
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	value.integer    = number;
	return Tables->writeColumn(context, &row, &column, &value) == Tab::Result::Success;
}

void Open(const D2RL::PluginContext* context, const Tab::RowView& row, const Tab::ColumnInfo& filter, const Tab::ColumnInfo& inTown) {
	std::int64_t bits = 0, town = 0;
	if (!Read(context, row, filter, bits) || !Read(context, row, inTown, town)) {
		++Failed;
		return;
	}
	if ((bits & FriendsOnly) == 0) return;   // a mod made something else of it
	const auto open = bits & ~(NoTownRooms | NoUnitsInTown);
	if (open == bits && town != 0) return;   // open already
	if ((town == 0 && !Write(context, row, inTown, 1)) || (open != bits && !Write(context, row, filter, open))) ++Failed;
	else ++Opened;
}

void __cdecl OnTables(const D2RL::PluginContext* context, const Tab::TableEditEvent*, void*) noexcept {
	++Loads;
	Opened.store(0);
	Failed.store(0);
	Applied.store(false);
	try {
		if (!On()) return;
		Applied.store(true);
		Tab::ColumnInfo filter {}, inTown {};
		if (!Column(context, "aurafilter", filter) || !Column(context, "InTown", inTown)) {
			++Failed;
			context->LogInfo("Friendly Auras in Town: the columns aurafilter and InTown of skills.txt were not found, nothing is changed.");
			return;
		}
		for (const auto bank : {Tab::Bank::Classic, Tab::Bank::Lod, Tab::Bank::Rotw}) {
			for (const auto skill : Auras) {
				Tab::RowView row {};
				row.structSize = Tab::RowViewSize;
				if (Tables->findRowById(context, bank, Tab::TableId::Skills, skill, &row) == Tab::Result::Success) Open(context, row, filter, inTown);   // not every game version has all
			}
		}
		context->LogInfo(("Friendly Auras in Town: " + std::to_string(Opened.load()) + " rows of skills.txt changed (all game versions together), " + std::to_string(Failed.load()) + " failed.").c_str());
	} catch (...) {
		++Failed;
	}
}

// ---- the people of a town, on the host's game thread ------------------------------------------------------------------------------------------------

std::uint64_t                    Game = 0;
std::set<std::uint32_t>          Hired;     // unit ids of the players' mercenaries. A "no" is not kept: a guard is asked at each pulse, that costs nothing
std::vector<Life::UnitIdentity>  Waiting;   // for Ask

// UnitInfo has no owner for a mercenary, but the notice before a state goes on somebody names who stands behind the one who gives it. So he "gives" himself a
// state, we read the notice and refuse the state: nothing happens to him.
struct Question { bool open = false, answered = false; Life::UnitIdentity root {}; } Now;
bool CanAsk = true;
auto RootByLoader(D2RL::UnitHandle unit) -> bool {   // true = Now has the answer
	Fight::TimedStateRequest request {};
	request.structSize = Fight::TimedStateRequestSize;
	request.unit = request.source = unit;
	request.stateId  = AskState;
	request.duration = 1;
	Fight::TimedStateResult result {};
	result.structSize = Fight::TimedStateResultSize;
	Now      = {};
	Now.open = true;
	const auto done = SkStates::Combat->applyTimedState(Ctx, &request, &result);
	Now.open = false;
	if (done == Fight::Result::Success && result.action != Fight::StateAction::Reject) {   // must not happen: take it off again and ask no more
		(void)SkStates::Combat->endTimedState(Ctx, unit, result.listId);
		CanAsk = false;
		Ctx->LogInfo("Friendly Auras in Town: the loader did not ask us about a state, mercenaries are not looked up any more.");
	}
	return Now.answered;
}
void __cdecl Ask(const D2RL::PluginContext*, void*) noexcept {
	try {
		const auto who = std::move(Waiting);
		Waiting.clear();
		for (const auto& one : who) {
			const auto unit = SkStates::HandleOf(one);
			if (CanAsk && unit != D2RL::InvalidUnitHandle && RootByLoader(unit) && Now.root.type == Life::UnitType::Player) Hired.insert(one.id);
		}
	} catch (...) {
	}
}

auto Refused(const Life::UnitIdentity& who) -> bool {
	const auto    unit = SkStates::HandleOf(who);
	Unt::UnitInfo info {};
	if (!SkStates::Info(unit, info) || (info.flags & Unt::UnitInTown) == 0) return false;
	if (std::find(std::begin(TownPeople), std::end(TownPeople), info.identity.classId) != std::end(TownPeople)) return true;
	Unt::MonsterInfo monster {};
	monster.structSize = Unt::MonsterInfoSize;
	if (!CanAsk || SkStates::Units->getMonsterInfo(Ctx, unit, &monster) != Unt::Result::Success || monster.hirelingAct == 0) return false;   // a summon
	Unt::SessionInfo session {};
	if (!SkStates::Hosted(session)) return false;
	if (session.generation != Game) {
		Hired.clear();
		Waiting.clear();
		Game = session.generation;
	}
	if (Hired.contains(who.id)) return false;
	if (Waiting.size() >= MostAsked || std::any_of(Waiting.begin(), Waiting.end(), [&](const auto& one) { return one.id == who.id; })) return true;
	if (Waiting.empty() && Threads->runOnGameThread(Ctx, Ask, nullptr) != D2RL::Threads::Result::Success) return true;
	Waiting.push_back(who);
	return true;
}

void __cdecl OnState(const D2RL::PluginContext*, Fight::TimedStateEvent* event, void*) noexcept {
	if (event == nullptr || event->target.type != Life::UnitType::Monster) return;
	if (Now.open && event->origin == Fight::Origin::Plugin && event->stateId == AskState) {
		if (Fight::HasTimedStateEventField(event, Fight::TimedStateEventRootOwnerFieldEnd)) {
			Now.root     = event->sourceRootOwner;
			Now.answered = true;
		}
		Now.open      = false;
		event->action = Fight::StateAction::Reject;
		return;
	}
	if (event->source.type == event->target.type && event->source.id == event->target.id) return;   // his own aura on himself, as without us
	if (!Applied.load(std::memory_order_relaxed) || std::find(std::begin(Auras), std::end(Auras), event->skillId) == std::end(Auras)) return;
	try {
		if (Refused(event->target)) event->action = Fight::StateAction::Reject;
	} catch (...) {
	}
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("In town an aura helps only the one who has it. With this it"),
		X("reaches you, your party, mercenaries and summons there too,"),
		X("as outside town: the Meditation of a mercenary's Insight,"),
		X("Vigor, Prayer, Might, the Oak Sage and so on."),
		X("No auras against enemies, nothing on the people in town."),
		X("In multiplayer all players need the same choice here."),
	};
}
auto Note() -> const char* { return Ready ? nullptr : "Does not work with this D2RLoader version"; }

}  // namespace

void TownAurasSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Friendly Auras in Town",
		.desc = "Auras reach your friends in town too",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.restart = true,
		.items = Items,
		.note = Note,
	});
}

auto TownAurasStatus() -> std::string {
	const std::string name = "Friendly Auras in Town: ";
	if (!Ready) return name + "off: needs D2RLoader 1.4.2 or newer";
	const bool wanted = On(), active = Applied.load();
	if (Loads.load() == 0) return name + (wanted ? "on, starts with the game's tables" : "off");
	return name + (active ? "on, " + std::to_string(Opened.load()) + " rows changed" : "off") + (Failed.load() > 0 ? ", " + std::to_string(Failed.load()) + " failed" : "")
		+ (active != wanted ? " (the settings say something else: restart Diablo II)" : "");
}

auto TownAurasInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (!SkStates::Init(context) || context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceWriteColumnFieldEnd)) return false;
	Fight::TimedStateListener state {};
	state.structSize = Fight::TimedStateListenerSize;
	state.stateId    = Fight::AnyState;
	state.callback   = OnState;
	if (SkStates::Combat->registerTimedStateListener(context, &state, &StateCb) != Fight::Result::Success) return false;   // without it the people of a town would get the auras
	const Tab::TableEditListener edit {Tab::TableEditListenerSize, 0, 0, 0, OnTables, nullptr};
	Ready = Tables->registerTableEditListener(context, &edit, &TableCb) == Tab::Result::Success;
	if (!Ready) TownAurasUnload();
	return Ready;
}

void TownAurasRefresh() noexcept {}   // a change waits for the next start

void TownAurasUnload() noexcept {
	if (TableCb != 0) (void)Tables->unregisterTableEditListener(Ctx, TableCb);
	if (StateCb != Fight::InvalidHandle) (void)SkStates::Combat->unregisterListener(Ctx, StateCb);
	TableCb = 0;
	StateCb = Fight::InvalidHandle;
	Ready   = false;
}
