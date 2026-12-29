// Skorbis QoL Bundle - Several Curses ([several_curses], on at first): more than one curse on a monster, on you, your mercenaries and summons at the same time.
//
// The game keeps one curse on a unit, a new one takes the place of the old one; the ten shrines carry the same mark, so a curse ends a shrine too. The loader asks
// us before that. This is the ONE place that decides, for shrines (limit: shrines.cpp) as well, also when only one of the two modules is on:
//   the same state is there       -> new time, exactly one of it (a weaker curse of the same skill is refused, as in the game)
//   a shrine and a curse          -> never touch each other
//   there is room                 -> it comes beside the others
//   no room, or it must not be    -> it takes the place of one: first its partner of Commands, then a monster's own Blood Lust, then the oldest of its kind
// With Several Curses off the curses on you keep the game's rule among themselves, and nothing at all is done on monsters.
//
// Commands: curses that tell a monster what to do. It can follow one order only, and the end of any of them sends it back to normal. Two at once would mean
// one that shows but does nothing, so these still replace each other. A monster under Attract gets no other curse at all: the game refuses it before we are asked.
// Battle Cry and Taunt take no place in the limit. Everything else the game calls a curse (states.txt) does, Cloak of Shadows too. Auras (Conviction) are none.
//
// "Hit Blinds Target" and "Hit Causes Monster to Flee" (item effects 9 and 8) are no curses here: no place, nothing goes for them, and an order you cast comes first.
// Their notice looks like the one of the real skill (read in the game: blind = Dim Vision, skill 71, level 1 to 20; flee = Terror, skill 77, level 1, 20 frames, and Howl
// and Grim Ward are skill 77, level 1 too). What tells them apart is the item effect: the loader names it, and the state comes in the same step, with nothing between.
// To refuse a hit we skip the effect, not the state: the game sends the monster running after the state, whether it was refused or not.
//
// Your side: the loader names no owner for most summons (skeletons, golems, wolves, spirits ...), and we can not ask it in the middle of a state (timed_states, RootByLoader).
// The notice says enough: the game lets a monster curse only the other side (read: 0x492790, asked before every curse a monster casts; "Cursed" ones curse whom they hit),
// so what an enemy curses is on your side. The one state with the mark that monsters give each other is Blood Lust, and that we leave alone. A shrine on a monster is a gift.
//
// Not touched: curses of hostile players on players, mercenaries and the summons the loader knows (on the others they count like curses on a monster), and curses of a
// converted monster. Host only, no hook; a guest gets what the host has set.
#include "qol.h"
#include "settings_model.h"
#include "timed_states.h"

#include <algorithm>
#include <map>
#include <utility>

#include <D2RLPlugin/threads.h>

namespace {

namespace Fight = D2RL::Combat;
namespace Life  = D2RL::Lifecycle;
namespace Unt   = D2RL::Units;

constexpr const char*   Sect       = "several_curses";
constexpr std::uint32_t DimVision  = 23, Taunt = 27, Terror = 56, BattleCry = 89, BloodLust = 141;   // rows of states.txt
constexpr std::uint32_t Commands[] = {DimVision, Taunt, Terror, 57, 59};   // Terror = Howl and Grim Ward too; Attract, Confuse
constexpr std::uint32_t Flee       = 8, Blind = 9;   // item effects
constexpr std::size_t   MostUnits  = 4096;

const D2RL::PluginContext* Ctx = nullptr;
std::string                Status = "off: not started";
bool                       Ready  = false;
bool                       TellsHits = false;
Fight::ListenerHandle      Listener = Fight::InvalidHandle;
Fight::ListenerHandle      HitListeners[2] {Fight::InvalidHandle, Fight::InvalidHandle};

auto On() noexcept -> bool { return Ready && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }
auto OnMonsters() -> std::size_t { return SkStates::MostOf(Sect, "on_monsters", "all"); }
auto OnYou() -> std::size_t { return SkStates::MostOf(Sect, "on_you", "3"); }
auto IsCommand(std::uint32_t state) noexcept -> bool { return std::find(std::begin(Commands), std::end(Commands), state) != std::end(Commands); }

// game thread: when each curse and shrine of a unit came or was renewed, and which ones a hit made. A state has one list on a unit here, so the state names it:
// the notice comes before the new list has an id. Entries without their list go with the next look, all of them with a new game.
struct Put { std::uint32_t state; std::uint64_t when; bool hit; bool told; std::uint32_t skill; int level; };   // skill 0 = not seen
using Puts = std::vector<Put>;
std::map<std::pair<std::uint32_t, std::uint32_t>, Puts> Order;   // by unit type and id
std::uint64_t                   Game = 0, Count = 0;
struct Many { Life::UnitIdentity who; bool friendly; };
std::vector<Many>               Over;   // these have more than the limit
struct Hit { std::uint32_t effect = 0, frame = 0; Life::UnitIdentity from {}, on {}; bool past = false; } Last;   // the item effect that runs now; past = a state came since

auto KeyOf(const Life::UnitIdentity& unit) { return std::pair {static_cast<std::uint32_t>(unit.type), unit.id}; }
auto Find(const Puts& order, std::uint32_t state) -> const Put* {
	const auto at = std::find_if(order.begin(), order.end(), [&](const Put& one) { return one.state == state; });
	return at != order.end() ? &*at : nullptr;
}
auto When(const Puts& order, std::uint32_t state) -> std::uint64_t {   // 0 = from before we looked: the oldest
	const Put* const put = Find(order, state);
	return put != nullptr ? put->when : 0;
}
auto FromHit(const Puts& order, std::uint32_t state) -> bool {
	const Put* const put = Find(order, state);
	return put != nullptr && put->hit;
}
auto TakesPlace(std::uint32_t state) noexcept -> bool { return !SkStates::IsShrine(state) && state != BloodLust && state != BattleCry && state != Taunt; }
auto Counts(const Puts& order, std::uint32_t state) -> bool { return TakesPlace(state) && !FromHit(order, state); }
void Mark(Puts& order, const Fight::TimedStateEvent& event, bool hit, const std::vector<SkStates::List>& marked) {
	std::erase_if(order, [&](const Put& one) { return one.state == event.stateId || std::none_of(marked.begin(), marked.end(), [&](const auto& it) { return it.state == one.state; }); });
	order.push_back({event.stateId, ++Count, hit, false, event.skillId, event.level});
}
// A weaker one of the same skill does not take the place of the stronger, the game's own rule. It reads skill and level in the list; the loader tells them only for lists with the
// usual end, not for Dim Vision, Terror and Taunt: then from the notice they came with
auto Weaker(const Puts& order, const SkStates::List& old, const Fight::TimedStateEvent& event) -> bool {
	auto skill = old.skill;
	auto level = old.level;
	if (const Put* const put = Find(order, old.state); skill == 0 && put != nullptr) {
		skill = put->skill;
		level = put->level;
	}
	if (skill == 0 && event.replaceList == old.id && event.hasExisting != 0) {   // from before we looked: the notice names the level of the first one
		skill = event.skillId;
		level = event.existingLevel;
	}
	return skill != 0 && skill == event.skillId && level > event.level;
}
auto MarkedOf(D2RL::UnitHandle unit) -> std::vector<SkStates::List> {   // curses and shrines
	auto lists = SkStates::ListsOf(unit);
	std::erase_if(lists, [](const SkStates::List& one) { return !SkStates::IsCurse(one.state); });
	return lists;
}

// one cast hits many monsters: one line in the log for all of them
std::map<std::pair<bool, std::string>, int> News;   // true = you, a mercenary or a summon
void __cdecl Tell(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::string line;
		for (const auto& [what, count] : News)
			line += (line.empty() ? "Shrines and curses: " : "; ") + what.second + " on " + std::to_string(count) + (what.first ? " of your side" : count == 1 ? " monster" : " monsters");
		if (!line.empty()) SkStates::Changed(line);
	} catch (...) {
	}
	News.clear();
}
void Report(bool friendly, const std::string& what) {
	if (News.empty() && Threads->runOnGameThread(Ctx, Tell, nullptr) != D2RL::Threads::Result::Success) return;
	++News[{friendly, what}];
}

auto SameGame(Unt::SessionInfo& session) -> bool {   // false = no game hosted here
	if (!SkStates::Hosted(session)) return false;
	if (session.generation != Game) {   // what waited for the game thread went with the old game
		News.clear();
		Over.clear();
		Order.clear();
		Last = {};
		Game = session.generation;
	}
	if (Order.size() > MostUnits) {
		std::erase_if(Order, [](const auto& one) { return SkStates::HandleOf(Unt::Identity(static_cast<Life::UnitType>(one.first.first), one.first.second)) == D2RL::InvalidUnitHandle; });
		if (Order.size() > MostUnits / 2) Order.clear();
	}
	return true;
}
auto Friendly(const Life::UnitIdentity& who, D2RL::UnitHandle unit) -> bool {   // a player, his mercenaries and those summons whose owner is known
	return who.type == Life::UnitType::Player || SkStates::IsHelper(unit) || SkStates::PlayerBehind(unit) != D2RL::InvalidUnitHandle;
}
// the limit for one kind on this unit; 0 = the module is off
auto Most(bool shrine, bool friendly) -> std::size_t { return shrine ? SkStates::ShrinesAtOnce() : !On() ? 0 : friendly ? OnYou() : OnMonsters(); }

// ---- one goes with every new one; the rest here: Dim Vision came in the place of Taunt (which had none), or the limit is lower than before ------------------

void Shorten(const Life::UnitIdentity& who, bool friendly) {
	const auto unit = SkStates::HandleOf(who);
	if (unit == D2RL::InvalidUnitHandle) return;
	const auto& order  = Order[KeyOf(who)];
	const auto  marked = MarkedOf(unit);
	for (const bool shrine : {false, true}) {
		const auto                         most = Most(shrine, friendly);
		std::vector<const SkStates::List*> all;
		for (const auto& one : marked) if (shrine ? SkStates::IsShrine(one.state) : Counts(order, one.state)) all.push_back(&one);
		if (most == 0 || all.size() <= most) continue;
		std::sort(all.begin(), all.end(), [&](const auto* a, const auto* b) { return When(order, a->state) < When(order, b->state); });
		for (std::size_t i = 0; i < all.size() - most; ++i) {
			const auto done = SkStates::Combat->endTimedState(Ctx, unit, all[i]->id);
			Report(friendly, SkStates::StateName(all[i]->state) + " ended, one too many" + (done == Fight::Result::Success ? "" : " (FAILED, result " + std::to_string(static_cast<unsigned>(done)) + ")"));
		}
	}
}
void __cdecl ShortenAll(const D2RL::PluginContext*, void*) noexcept {
	try {
		Unt::SessionInfo session {};
		if (SameGame(session)) for (const auto& one : Over) Shorten(one.who, one.friendly);
	} catch (...) {
	}
	Over.clear();
}

// ---- a state comes ---------------------------------------------------------------------------------------------------------------------------------

void Choose(Fight::TimedStateEvent& event, bool hit) {
	if (!On() && SkStates::ShrinesAtOnce() == 0) {
		Order.clear();   // what comes now we do not see
		return;
	}
	Unt::SessionInfo session {};
	const auto       target = SkStates::HandleOf(event.target);
	if (!SameGame(session) || target == D2RL::InvalidUnitHandle) return;
	const auto state    = event.stateId;
	const bool shrine   = SkStates::IsShrine(state), byPlayer = event.sourceRootOwner.type == Life::UnitType::Player;
	const bool byEnemy  = event.sourceRootOwner.type == Life::UnitType::Monster && KeyOf(event.source) != KeyOf(event.target) && !SkStates::IsConverted(SkStates::HandleOf(event.sourceRootOwner));
	const bool friendly = shrine || byEnemy || Friendly(event.target, target);
	const auto most     = Most(shrine, friendly);
	if (!friendly && most == 0) Order.erase(KeyOf(event.target));
	if (!shrine && (friendly ? byPlayer : !byPlayer || most == 0)) return;

	const auto marked = MarkedOf(target);
	auto&      order  = Order[KeyOf(event.target)];
	const auto same   = std::find_if(marked.begin(), marked.end(), [&](const SkStates::List& one) { return one.state == state; });
	const auto take   = [&](const SkStates::List& old) {
		event.action           = Fight::StateAction::ReplaceExisting;
		event.replaceCurseList = old.id;
	};
	const SkStates::List* out = nullptr;
	if (same != marked.end()) {
		const bool old = FromHit(order, state);
		if (hit && !old && !friendly) {   // OnHit skips it before it comes that far
			event.action = Fight::StateAction::Reject;
			return;
		}
		// the game looks at the first of all of them, which may be another one: then its rule is done here. An order takes the place of what a hit did, whatever its
		// level. A shrine from us (the same one from a friend) has other numbers: all of it anew
		if (shrine ? event.replaceList != same->id || event.origin == Fight::Origin::Plugin || same->source.type == Life::UnitType::Player : old && !hit) take(*same);
		else if (!shrine) {
			const bool weaker = Weaker(order, *same, event);
			if (event.replaceList != same->id) {
				if (weaker) event.action = Fight::StateAction::Reject;
				else take(*same);
			}
			if (weaker) return;   // the old one stays as it is
		}
		out = &*same;   // Grim Ward does this all the time: no line in the log
	} else if (!marked.empty()) {
		const auto oldest = [&](const auto& is) {
			const SkStates::List* found = nullptr;
			for (const auto& one : marked) if (is(one) && (found == nullptr || When(order, one.state) < When(order, found->state))) found = &one;
			return found;
		};
		const auto kind = [&](const SkStates::List& one) { return shrine ? SkStates::IsShrine(one.state) : Counts(order, one.state); };
		if (!shrine && most == 0) out = oldest([](const SkStates::List& one) { return !SkStates::IsShrine(one.state); });   // the game's own rule, only without the shrines
		else {
			if (IsCommand(state) && event.target.type == Life::UnitType::Monster) out = oldest([](const SkStates::List& one) { return IsCommand(one.state); });
			if (hit && out != nullptr && !friendly && !FromHit(order, out->state)) {
				event.action = Fight::StateAction::Reject;
				return;
			}
			if (out == nullptr && !shrine && !hit) out = oldest([](const SkStates::List& one) { return one.state == BloodLust; });
			if (out == nullptr && (shrine || (TakesPlace(state) && !hit)) && static_cast<std::size_t>(std::count_if(marked.begin(), marked.end(), kind)) >= most) out = oldest(kind);
		}
		std::string beside;
		for (const auto& one : marked) if (&one != out) beside += (beside.empty() ? " beside " : ", ") + SkStates::StateName(one.state);
		const auto name = SkStates::StateName(state) + (hit ? " from a hit" : "");
		if (out != nullptr) {
			take(*out);
			Report(friendly, name + " in place of " + SkStates::StateName(out->state) + beside);
		} else {
			event.action = Fight::StateAction::AddSeparate;
			Report(friendly, name + beside);
		}
	}
	std::size_t now = shrine || (TakesPlace(state) && !hit) ? 1 : 0;
	for (const auto& one : marked) if (&one != out && (shrine ? SkStates::IsShrine(one.state) : Counts(order, one.state))) ++now;
	Mark(order, event, hit, marked);
	if (most > 0 && now > most) {
		if (Over.empty() && Threads->runOnGameThread(Ctx, ShortenAll, nullptr) != D2RL::Threads::Result::Success) return;
		Over.push_back({event.target, friendly});
	}
}

// the state that this item effect gives comes in the same step, from the same unit on the same monster. "" = it is that one, else why not
auto WhyNot(const Hit& last, const Fight::TimedStateEvent& event) -> const char* {
	constexpr std::uint32_t Lately = 25;   // frames
	Unt::SessionInfo session {};
	if (last.effect == 0 || !SkStates::Hosted(session) || session.frame - last.frame > Lately) return "no such item effect ran just before";
	if (event.stateId != (last.effect == Blind ? DimVision : Terror)) return "an item effect ran, but the one for the other state";
	if (event.origin != Fight::Origin::Native) return "an item effect ran, but this state came another way";
	if (KeyOf(last.on) != KeyOf(event.target)) return "an item effect ran, but on another monster";
	if (KeyOf(last.from) != KeyOf(event.source)) return "an item effect ran, but of another unit";
	return session.frame != last.frame ? "an item effect ran, but in another frame" : last.past ? "an item effect ran, but another state came between" : "";
}
void __cdecl OnState(const D2RL::PluginContext*, Fight::TimedStateEvent* event, void*) noexcept {
	const Hit last = Last;
	Last.past = true;
	if (event == nullptr || !Fight::HasTimedStateEventField(event, Fight::TimedStateEventReplaceCurseListFieldEnd) || event->isCurse == 0) return;
	try {
		const char* const why = WhyNot(last, *event);
		const bool        hit = *why == 0;
		if (SkStates::Watching() && (event->stateId == DimVision || event->stateId == Terror)) {
			SkStates::WatchNote(!TellsHits ? "counts as from a hit: no, this loader does not name item effects"
				: hit ? "counts as from a hit: yes, because item effect " + std::to_string(last.effect) + " ran in this very step"
				: std::string("counts as from a hit: no, because ") + why + (last.effect == 0 || std::string(why).starts_with("no") ? "" : " (effect " + std::to_string(last.effect) + ", " + SkStates::UnitName(last.from) + " on "
					+ SkStates::UnitName(last.on) + ")"));
		}
		if (event->action != Fight::StateAction::Native || event->stateId == BloodLust || (event->target.type != Life::UnitType::Player && event->target.type != Life::UnitType::Monster)) return;
		Choose(*event, hit);
		if (event->action == Fight::StateAction::Reject) SkStates::WatchState(*event);
	} catch (...) {
	}
}

// ---- a hit is about to blind or frighten, before the game rolls for it -------------------------------------------------------------------------------------

void __cdecl OnHit(const D2RL::PluginContext*, Fight::ItemEffectEvent* event, void*) noexcept {
	Last = {};
	if (event == nullptr || event->structSize < Fight::ItemEffectEventSize || event->action != Fight::ItemEffectAction::Native || event->target.type != Life::UnitType::Monster) return;
	const bool on = On();
	if (!on && !SkStates::Watching()) return;
	try {
		Unt::SessionInfo session {};
		const auto       target = SkStates::HandleOf(event->target);
		if (!SameGame(session) || target == D2RL::InvalidUnitHandle) return;
		std::string stands;
		if (on && !Friendly(event->target, target)) {   // these effects hit enemies
			for (const auto& one : MarkedOf(target)) {
				auto& order = Order[KeyOf(event->target)];
				if (!IsCommand(one.state) || FromHit(order, one.state)) continue;
				event->action = Fight::ItemEffectAction::Skip;
				stands        = SkStates::StateName(one.state);
				if (Find(order, one.state) == nullptr) order.push_back({one.state, 0, false, false, 0, 0});   // from before the module was on: taken for an order
				auto& put = *std::find_if(order.begin(), order.end(), [&](const Put& it) { return it.state == one.state; });
				if (!std::exchange(put.told, true)) Report(false, stands + " stays, a hit can not " + (event->handler == Blind ? "blind" : "frighten"));
				break;
			}
		}
		if (stands.empty()) Last = {event->handler, session.frame, event->owner, event->target, false};
		if (SkStates::Watching())
			SkStates::WatchLine("skstates watch: item effect " + std::to_string(event->handler) + (event->handler == Blind ? " (Hit Blinds Target)" : " (Hit Causes Monster to Flee)") + " of "
				+ SkStates::UnitName(event->owner) + " on " + SkStates::UnitName(event->target) + ", before the game rolls for it: " + (stands.empty() ? "goes on" : "skipped, " + stands + " is an order"));
	} catch (...) {
	}
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	const std::vector<Opt> numbers {{"1", "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"}, {"all", "All"}};
	return {
		X("More than one curse at the same time. One too many: the"),
		X("oldest goes. 1 = as in the normal game."),
		E("Curses on one monster", Sect, "on_monsters", "all", numbers),
		X("Yours and those of your mercenaries. More than one makes"),
		X("the game a good deal easier."),
		E("Curses on your side", Sect, "on_you", "3", numbers),
		X("From monsters, on you, mercenaries and summons. More than"),
		X("one makes the game harder: Amplify Damage, Decrepify and"),
		X("Lower Resist can be on you together."),
		X("A curse never ends a shrine. New numbers count for new"),
		X("curses."),
		X("Dim Vision, Terror, Howl, Grim Ward, Confuse, Attract and"),
		X("Taunt replace each other: a monster follows one order only."),
		X("While Attract is on a monster, it gets no other curse."),
		X("Battle Cry and Taunt take no place. Blind and flee from a"),
		X("hit take none either and give way to your own orders."),
		X("Cloak of Shadows is a curse for the game too."),
		X("The host needs this."),
	};
}
auto Note() -> const char* { return Ready ? nullptr : "Does not work with this D2RLoader version"; }
auto NumberText(std::size_t most) -> std::string { return most >= SkStates::All ? "all" : "at most " + std::to_string(most); }

}  // namespace

auto SkStates::DecidesBeside() noexcept -> bool { return Ready; }

void SeveralCursesSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Several Curses",
		.desc = "Several curses on monsters and on you",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto SeveralCursesStatus() -> std::string {
	if (!Ready) return "Several Curses: " + Status;
	if (!On()) return "Several Curses: off";
	return "Several Curses: on, " + NumberText(OnMonsters()) + " on one monster, " + NumberText(OnYou()) + " on you, a mercenary or a summon"
		+ (TellsHits ? "" : "; blind and flee from a hit count as curses, the loader does not name them");
}

auto SeveralCursesInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (!SkStates::Init(context)) {
		Status = "off: needs D2RLoader 1.4.2 or newer";
		return false;
	}
	Fight::TimedStateListener state {};
	state.structSize = Fight::TimedStateListenerSize;
	state.flags      = Fight::ListenerSelectCurse;
	state.priority   = SkStates::LastButOne;   // after all who may refuse a state or choose themselves, before skstates watch
	state.stateId    = Fight::AnyState;
	state.callback   = OnState;
	if (SkStates::Combat->registerTimedStateListener(context, &state, &Listener) != Fight::Result::Success) {
		Status = "off: the loader refused the listener";
		return false;
	}
	TellsHits = true;
	for (const auto effect : {Flee, Blind}) {
		Fight::ItemEffectListener hit {};
		hit.structSize = Fight::ItemEffectListenerSize;
		hit.handler    = effect;
		hit.callback   = OnHit;
		TellsHits = SkStates::Combat->registerItemEffectListener(context, &hit, &HitListeners[effect == Blind ? 1 : 0]) == Fight::Result::Success && TellsHits;
	}
	SkStates::AddStatus(SeveralCursesStatus);
	Ready = true;
	return true;
}

void SeveralCursesUnload() noexcept {
	Ready = false;
	for (auto* const one : {&Listener, &HitListeners[0], &HitListeners[1]}) {
		if (*one != Fight::InvalidHandle) (void)SkStates::Combat->unregisterListener(Ctx, *one);
		*one = Fight::InvalidHandle;
	}
}
