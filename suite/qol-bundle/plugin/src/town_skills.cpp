// Skorbis QoL Bundle - Skills in Town ([town_skills], on at first): buffs and Teleport in town.
//
// skills.txt has the column InTown, and the game asks it when a skill is picked, when it starts and when it takes effect. While the tables load we set
// it for the seven buffs that have it empty. Shout, Battle Orders and Battle Command reach your party and your mercenaries by a missile, and a missile
// dies in town unless missiles.txt, column Town, lets it live: so the missiles of these three get that too. Everything else is the game's own: mana,
// time, who gets the buff, where Teleport may land (levels.txt allows it in every town).
// Left out: attacks and curses, and what is no buff. Auras need nothing, the game runs them in town by itself.
// Fixed when the tables load: a change needs a restart. The loader compares changed tables, so in multiplayer every PC needs the same choice. No hook, no address.
#include "qol.h"
#include "settings_model.h"

#include <D2RLPlugin/data_tables.h>

#include <atomic>

namespace {

namespace Tab = D2RL::DataTables;

constexpr const char* Sect = "town_skills";

struct Buff { std::uint32_t skill; bool missile; };   // rows of skills.txt; missile = it reaches the others by one
constexpr Buff Buffs[] = {
	{54, false},    // Teleport
	{57, false},    // Thunder Storm
	{138, true},    // Shout
	{149, true},    // Battle Orders
	{155, true},    // Battle Command
	{249, false},   // Armageddon
	{250, false},   // Hurricane
};

const D2RL::PluginContext*    Ctx    = nullptr;
const D2RL::DataTableService* Tables = nullptr;
Tab::TableEditListenerHandle  TableCb = 0;
bool                          CanEdit = false;

auto On() noexcept -> bool { return CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }

// ---- the tables, on the thread that loads them ------------------------------------------------------------------------------------------------------

std::atomic_int  Loads {0}, Opened {0}, Failed {0};
std::atomic_bool Applied {false};   // the switch was on when the tables were loaded; 0 rows changed = another mod had opened them already

auto Column(const D2RL::PluginContext* context, Tab::TableId table, const char* name, Tab::ColumnInfo& column) -> bool {
	column            = {};
	column.structSize = Tab::ColumnInfoSize;
	return Tables->getColumnInfo(context, table, name, &column) == Tab::Result::Success;
}
auto Read(const D2RL::PluginContext* context, const Tab::RowView& row, const Tab::ColumnInfo& column) -> std::int64_t {   // -1 = can not be read
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	return Tables->readColumn(context, &row, &column, &value) == Tab::Result::Success ? value.integer : -1;
}
void Open(const D2RL::PluginContext* context, const Tab::RowView& row, const Tab::ColumnInfo& column) {
	const auto now = Read(context, row, column);
	if (now > 0) return;   // it is open already
	Tab::ColumnValue on {};
	on.structSize = Tab::ColumnValueSize;
	on.type       = column.type;
	on.integer    = 1;
	if (now == 0 && Tables->writeColumn(context, &row, &column, &on) == Tab::Result::Success) ++Opened;
	else ++Failed;
}

void __cdecl OnTables(const D2RL::PluginContext* context, const Tab::TableEditEvent*, void*) noexcept {
	++Loads;
	Opened.store(0);
	Failed.store(0);
	Applied.store(false);
	try {
		if (!On()) return;
		Applied.store(true);
		Tab::ColumnInfo inTown {}, hostMissile {}, clientMissile {}, town {};
		if (!Column(context, Tab::TableId::Skills, "InTown", inTown)) {
			++Failed;
			context->LogInfo("Skills in Town: the column InTown of skills.txt was not found, nothing is changed.");
			return;
		}
		const bool missiles = Column(context, Tab::TableId::Skills, "srvmissilea", hostMissile) && Column(context, Tab::TableId::Skills, "cltmissilea", clientMissile)
			&& Column(context, Tab::TableId::Missiles, "Town", town);
		if (!missiles) {
			++Failed;
			context->LogInfo("Skills in Town: the missiles of the shouts can not be changed, in town a shout may reach only the one who shouts.");
		}
		for (const auto bank : {Tab::Bank::Classic, Tab::Bank::Lod, Tab::Bank::Rotw}) {
			for (const auto& buff : Buffs) {
				Tab::RowView row {};
				row.structSize = Tab::RowViewSize;
				if (Tables->findRowById(context, bank, Tab::TableId::Skills, buff.skill, &row) != Tab::Result::Success) continue;   // this game version has no such skill
				Open(context, row, inTown);
				if (!buff.missile || !missiles) continue;
				const auto host = Read(context, row, hostMissile), client = Read(context, row, clientMissile);
				for (const auto index : {host, client == host ? -1 : client}) {
					Tab::RowView missile {};
					missile.structSize = Tab::RowViewSize;
					if (index <= 0 || index >= 0xFFFF) continue;   // none
					if (Tables->getRow(context, bank, Tab::TableId::Missiles, static_cast<std::uint32_t>(index), &missile) == Tab::Result::Success) Open(context, missile, town);
					else ++Failed;
				}
			}
		}
		context->LogInfo(("Skills in Town: " + std::to_string(Opened.load()) + " rows of skills.txt and missiles.txt changed (all game versions together), " + std::to_string(Failed.load()) + " failed.").c_str());
	} catch (...) {
		++Failed;
	}
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		X("Shout, Battle Orders, Battle Command, Teleport, Thunder"),
		X("Storm, Hurricane and Armageddon can be cast in town. The"),
		X("other buffs can already. Yes, Teleport works in town too."),
		X("A buff runs on when you leave. No attacks, no curses."),
		X("In multiplayer all players need the same choice here."),
	};
}
auto Note() -> const char* { return CanEdit ? nullptr : "Does not work with this D2RLoader version"; }

}  // namespace

void TownSkillsSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Skills in Town",
		.desc = "Buffs and Teleport in town",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.restart = true,
		.items = Items,
		.note = Note,
	});
}

auto TownSkillsStatus() -> std::string {
	if (!CanEdit) return "Skills in Town: off: needs D2RLoader 1.4.2 or newer";
	const bool wanted = On(), active = Applied.load();
	if (Loads.load() == 0) return std::string("Skills in Town: ") + (wanted ? "on, starts with the game's tables" : "off");
	return std::string("Skills in Town: ") + (active ? "on, " + std::to_string(Opened.load()) + " rows changed" : "off") + (Failed.load() > 0 ? ", " + std::to_string(Failed.load()) + " failed" : "")
		+ (active != wanted ? " (the settings say something else: restart Diablo II)" : "");
}

auto TownSkillsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceWriteColumnFieldEnd)) return false;
	const Tab::TableEditListener edit {Tab::TableEditListenerSize, 0, 0, 0, OnTables, nullptr};
	CanEdit = Tables->registerTableEditListener(context, &edit, &TableCb) == Tab::Result::Success;
	return CanEdit;
}

void TownSkillsRefresh() noexcept {}   // a change waits for the next start

void TownSkillsUnload() noexcept {
	if (TableCb != 0) (void)Tables->unregisterTableEditListener(Ctx, TableCb);
	TableCb = 0;
	CanEdit = false;
}
