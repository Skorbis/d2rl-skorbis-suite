// Skorbis Merc Bundle - a mercenary's aura is on at once. The game leaves it to his AI, which turns it on by chance and only in a fight:
// after a hire, a resurrect or in a new game he can go without it for minutes. Here every mercenary of the player gets his own aura as soon
// as he is there, at the level the game gives him, through the loader's "start an aura". No hook. Needs D2RLoader 1.4.2 or newer.
// The game's own copy may start later: its pulses are left out then (OnPulse), two copies would heal or hit twice.
// The idea: Kain's Merc Auras and RuffnecKk's Instant Mercenary Auras (see CREDITS.md). Our own code.

#include "merc.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/skills.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <string>
#include <vector>

namespace {

namespace Fight = D2RL::Combat;
namespace Tab   = D2RL::DataTables;
namespace Unt   = D2RL::Units;

constexpr std::uint32_t LookEvery = 5;     // host frames, the game runs 25 a second
constexpr std::uint32_t PulseGap  = 150;   // an aura pulses every 50 frames: nothing for this long = it does not run
constexpr std::uint32_t RetryGap  = 50;
constexpr std::int32_t  MostLevel = 99;

const D2RL::CombatService* Combat = nullptr;
const D2RL::SkillService*  Skills = nullptr;
bool                       Works  = false;
std::atomic_int            Running {0};

// Everything below belongs to the game thread.
struct Mine {
	std::uint32_t     skill = 0;
	std::int32_t      level = 0;
	Fight::AuraHandle aura  = Fight::InvalidAura;
	std::uint32_t     pulse = 0;       // frame of our last pulse
	std::uint32_t     item  = 0;       // frame of the last pulse of the same aura from his gear, 0 = none
	std::uint32_t     next  = 0;       // not before this frame
	bool              told  = false;   // a failed start is in the log
};
std::map<D2RL::UnitHandle, Mine> Mercs;
std::map<std::uint32_t, bool>    Auras;   // skill -> is it an aura
std::uint64_t                    Game = 0;
std::uint32_t                    Now  = 0;

// -1 = the loader can not tell
auto Cell(const D2RL::PluginContext* context, const Tab::RowView& row, const char* name) -> std::int64_t {
	Tab::ColumnInfo column {};
	column.structSize = Tab::ColumnInfoSize;
	if (Tables->getColumnInfo(context, Tab::TableId::Skills, name, &column) != Tab::Result::Success) return -1;
	Tab::ColumnValue value {};
	value.structSize = Tab::ColumnValueSize;
	value.type       = column.type;
	return Tables->readColumn(context, &row, &column, &value) == Tab::Result::Success ? value.integer : -1;
}

// skills.txt: the aura mark alone is on the Barbarian's masteries too, they have no aura state
auto IsAura(const D2RL::PluginContext* context, std::uint32_t skill) -> bool {
	if (const auto known = Auras.find(skill); known != Auras.end()) return known->second;
	Unt::SessionInfo session {};
	session.structSize = Unt::SessionInfoSize;
	Tab::RowView row {};
	row.structSize = Tab::RowViewSize;
	if (Units->getSessionInfo(context, &session) != Unt::Result::Success || Tables->getRow(context, session.bank, Tab::TableId::Skills, skill, &row) != Tab::Result::Success) return false;
	const auto mark = Cell(context, row, "aura"), state = Cell(context, row, "aurastate");
	if (mark < 0 || state < 0) context->LogInfo(("Mercenary aura: skill " + std::to_string(skill) + " can not be read (" + std::to_string(mark) + ", " + std::to_string(state) + ").").c_str());
	return Auras[skill] = mark > 0 && state > 0 && state < 0xFFFF;
}

// his own aura, not one from his gear: those run by themselves
struct Found { const D2RL::PluginContext* context = nullptr; std::uint32_t skill = 0; std::int32_t level = 0; };
auto AuraOf(const D2RL::PluginContext* context, D2RL::UnitHandle merc) -> Found {
	Found found {context};
	const auto visit = [](const D2RL::PluginContext*, const D2RL::Skills::SkillEntry* entry, void* to) noexcept -> Unt::Visit {
		try {
			auto& out = *static_cast<Found*>(to);
			if (entry->ownerItem != D2RL::InvalidUnitHandle || entry->baseLevel <= 0 || entry->effectiveLevel <= 0 || !IsAura(out.context, entry->skillId)) return Unt::Visit::Continue;
			out.skill = entry->skillId;
			out.level = std::min(entry->effectiveLevel, MostLevel);
			return Unt::Visit::Stop;
		} catch (...) {
			return Unt::Visit::Stop;
		}
	};
	(void)Skills->forEachSkill(context, merc, visit, &found, nullptr);
	return found;
}

// false = the loader is busy with it: it still runs, the handle stays for the next look
auto Stop(const D2RL::PluginContext* context, Mine& mine) -> bool {
	if (mine.aura != Fight::InvalidAura && Combat->stopAura(context, mine.aura) == Fight::Result::Busy) return false;
	mine.aura = Fight::InvalidAura;
	return true;
}

void Start(const D2RL::PluginContext* context, const Merc& merc, Mine& mine) {
	Fight::AuraStartRequest request {};
	request.structSize = Fight::AuraStartRequestSize;
	request.unit       = merc.unit;
	request.skillId    = mine.skill;
	request.level      = mine.level;
	mine.pulse = Now;   // the first pulse comes inside the call
	mine.next  = Now + RetryGap;
	const auto result = Combat->startAura(context, &request, &mine.aura);
	if (result == Fight::Result::Success) {
		mine.told = false;
		return;
	}
	mine.aura = Fight::InvalidAura;
	if (mine.told) return;
	mine.told = true;
	context->LogInfo(("Mercenary aura: skill " + std::to_string(mine.skill) + " level " + std::to_string(mine.level) + " did not start (" + std::to_string(static_cast<std::uint32_t>(result)) + "), next try in 2 seconds.").c_str());
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Threads::HostFrameEvent* event, void*) noexcept {
	if (event == nullptr) return;
	try {
		if (event->generation != Game) {   // a new game: the old handles are gone with the old one
			Game = event->generation;
			Mercs.clear();
			Auras.clear();
		}
		Now = std::max(event->frame, 1U);
		const bool on    = CfgBool("bundle", "enabled", true) && CfgBool("merc_auras", "enabled", true);
		const auto mercs = on ? FindMercs(context) : std::vector<Merc> {};
		for (auto it = Mercs.begin(); it != Mercs.end();) {
			const bool here = std::any_of(mercs.begin(), mercs.end(), [&](const Merc& m) { return m.unit == it->first && !m.dead; });
			it = here || !Stop(context, it->second) ? std::next(it) : Mercs.erase(it);
		}
		int running = 0;
		for (const auto& merc : mercs) {
			if (merc.dead) continue;
			const auto found = AuraOf(context, merc.unit);
			auto&      mine  = Mercs[merc.unit];
			const bool gear  = mine.item != 0 && Now - mine.item < PulseGap;   // the loader would add both levels: then the game decides alone
			if (mine.aura != Fight::InvalidAura && (found.skill != mine.skill || found.level != mine.level || gear || Now - mine.pulse > PulseGap) && !Stop(context, mine)) {
				++running;
				continue;
			}
			if (found.skill != mine.skill) mine = {};
			mine.skill = found.skill;
			mine.level = found.level;
			if (mine.aura == Fight::InvalidAura && found.skill != 0 && !gear && Now >= mine.next) Start(context, merc, mine);
			running += mine.aura != Fight::InvalidAura ? 1 : 0;
		}
		Running = running;
	} catch (...) {
	}
}

void __cdecl OnPulse(const D2RL::PluginContext*, Fight::AuraTickEvent* event, void*) noexcept {
	if (event == nullptr) return;
	const auto it = Mercs.find(event->unit);
	if (it == Mercs.end() || it->second.skill != event->skillId) return;
	auto& mine = it->second;
	if (event->source == Fight::AuraSource::Item) mine.item = Now;
	if (event->source == Fight::AuraSource::Plugin) mine.pulse = Now;
	if (event->source == Fight::AuraSource::Skill && mine.aura != Fight::InvalidAura) event->action = Fight::AuraTickAction::Skip;
}

}  // namespace

void MercAurasInit(const D2RL::PluginContext* context) noexcept {
	if (Units == nullptr || Tables == nullptr || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceForEachUnitFieldEnd) || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd)
		|| context->QueryService(&Skills) != D2RL::ServiceQueryResult::Success || !D2RL::HasSkillServiceField(Skills, D2RL::SkillServiceForEachSkillFieldEnd)
		|| context->QueryService(&Combat) != D2RL::ServiceQueryResult::Success || !D2RL::HasCombatServiceField(Combat, D2RL::CombatServiceStopAuraFieldEnd)) return;
	Fight::AuraTickListener pulse {};
	pulse.structSize = Fight::AuraTickListenerSize;
	pulse.callback   = OnPulse;
	Fight::ListenerHandle handle = 0;
	if (Combat->registerAuraTickListener(context, &pulse, &handle) != Fight::Result::Success) return;
	D2RL::Threads::HostFrameCallbackRegistration frame {};
	D2RL::Threads::CallbackHandle                frameHandle = 0;
	frame.structSize  = D2RL::Threads::HostFrameCallbackRegistrationSize;
	frame.everyFrames = LookEvery;
	frame.callback    = OnFrame;
	Works = Threads->registerHostFrameCallback(context, &frame, &frameHandle) == D2RL::Threads::Result::Success;
}

auto MercAurasStatus() -> std::string {
	if (!Works) return "Mercenary auras: the game decides when they start (this D2RLoader can not do more, 1.4.2 or newer can)";
	if (!CfgBool("bundle", "enabled", true) || !CfgBool("merc_auras", "enabled", true)) return "Mercenary auras: switched off, the game decides when they start";
	return "Mercenary auras: on at once, " + std::to_string(Running.load()) + " running";
}
