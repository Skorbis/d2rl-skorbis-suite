// Skorbis QoL Bundle - what the Armory window shows (see armory_view.h). No SDK in here.

#include "armory_view.h"
#include "armory_charms.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <map>

namespace Armory {

auto SaveQuestion() -> std::vector<std::string> {
	return {"It keeps its name and its colour.", "Everything else is replaced: the gear,", "the charms, the points and the look", "at your mercenaries."};
}

auto MakeView(const State& now, const Build& build, const Plan& plan) -> View {
	View view;
	view.there    = true;
	view.level    = build.level;
	view.levelNow = now.level;
	view.classId  = now.classId;
	view.saved    = build.points;
	view.have     = now.points;
	view.freeStatsNow  = now.freeStats;
	view.freeSkillsNow = now.freeSkills;
	view.freeStats  = plan.points && plan.freeStatsAfter >= 0 ? plan.freeStatsAfter : now.freeStats;
	view.freeSkills = plan.points && plan.freeSkillsAfter >= 0 ? plan.freeSkillsAfter : now.freeSkills;
	view.levels   = LevelsWith(now, build, plan);
	view.left     = build.left;
	view.right    = build.right;
	view.leftNow  = now.left;
	view.rightNow = now.right;
	view.keysSaved    = build.keys;
	view.chargesSaved = build.charges;
	view.mouseCharges = build.mouseCharges;
	view.mouseChargesNow = now.mouseCharges;
	view.keys     = static_cast<int>(plan.keys.size());
	view.keysSure = plan.moves.empty() && !plan.points;
	const auto of = [&](int body) -> const SavedItem* {
		for (const auto& saved : build.gear) if (saved.body == body) return &saved;
		return nullptr;
	};
	// another class: there is no plan, but the pieces can be looked at
	if (plan.gear.empty()) for (const auto& saved : build.gear) view.gear[static_cast<std::size_t>(saved.body)] = {Piece::Stays, saved, "", 0};
	for (const auto& found : plan.gear) {
		Slot& slot = view.gear[static_cast<std::size_t>(found.body)];
		if (const SavedItem* saved = of(found.body); saved != nullptr) slot.item = *saved;
		if (found.index < 0) {
			slot.state = Piece::Missing;
			slot.where = "Not found";
			++view.missing;
			continue;
		}
		const Item& item = now.items[static_cast<std::size_t>(found.index)];
		slot.unit  = item.id;
		slot.state = found.stays ? Piece::Stays : Piece::Comes;
		slot.where = found.stays ? "Worn" : item.spot.where == Where::Body ? (item.spot.x >= 11) != (found.body >= 11) ? "Other set" : "Other hand" : PlaceName(item.spot);
		++(found.stays ? view.stays : view.comes);
	}
	view.charms = MakeCharmsView(now, &build, &plan);
	// where the old gear goes
	std::map<std::uint64_t, Spot> goal;
	for (const auto& move : plan.moves) goal[move.item] = move.to;
	int  vault = 0;
	bool to[3] {}, gearOff = false, gearThere = false;   // gear goes away, and not only into the vault
	for (const auto& item : now.items) {
		const auto it = goal.find(item.id);
		if (it == goal.end() || (item.charm ? it->second.where != Where::Personal && it->second.where != Where::Shared : item.spot.where != Where::Body || it->second.where == Where::Body)) continue;
		gearOff = gearOff || !item.charm;
		if (it->second.where == Where::Vault) { ++vault; continue; }
		gearThere = gearThere || !item.charm;
		to[it->second.where == Where::Inventory ? 0 : it->second.where == Where::Personal ? 1 : 2] = true;
	}
	view.old = OldGearText(to[0], to[1], to[2], vault, view.charms.out, gearThere);
	view.cost   = !plan.points ? Cost::Same : plan.token != Token::None ? Cost::Token : now.freePoints ? Cost::Free : plan.freeStatsAfter >= 0 && plan.freeSkillsAfter >= 0 && now.pointsKnown ? Cost::Spend : Cost::NotPossible;
	view.tokens = view.inTab = now.materials;
	for (const auto& item : now.items) if (item.token && item.spot.where >= Where::Inventory && item.spot.where <= Where::Shared) ++view.tokens;
	if (view.cost == Cost::Spend) {   // that is only true when nothing has to be taken back
		bool down = plan.after.strength < plan.before.strength || plan.after.energy < plan.before.energy || plan.after.dexterity < plan.before.dexterity || plan.after.vitality < plan.before.vitality;
		for (const auto& [skill, rank] : plan.before.skills) {
			const auto it = plan.after.skills.find(skill);
			down = down || it == plan.after.skills.end() || it->second < rank;
		}
		if (down) view.cost = Cost::NotPossible;
	}
	view.stops   = plan.problems;
	view.rest    = plan.Ok() && plan.Nothing() && (plan.missing > 0 || plan.charms.Warns());
	view.wears   = plan.Ok() && plan.Nothing() && plan.missing == 0 && !plan.charms.Warns();
	view.canWear = plan.Ok() && !plan.Nothing();
	if (view.canWear) {
		const CharmsView& c = view.charms;
		view.warning = WarningText(view.missing, c);
		if (view.warning.empty() && now.refused != 0)
			for (const auto& move : plan.moves) if (move.item == now.refused && move.to.where == Where::Body) view.warning = "The game refused " + Fit(PieceName(plan, move.item), AskWide - Wide("The game refused  before.", AskSize) - 10, AskSize) + " before.";
		const auto pieces  = std::to_string(view.comes) + (view.comes == 1 ? " piece" : " pieces");
		if (view.comes > 0 && c.comes > 0) view.question.push_back(pieces + " and " + Charms(c.comes) + " go on.");
		else if (view.comes > 0) view.question.push_back(pieces + (view.comes == 1 ? " goes on." : " go on."));
		else if (c.comes > 0) view.question.push_back(Charms(c.comes) + (c.comes == 1 ? " comes back" : " come back") + (c.shifts == 0 ? "." : ", " + std::to_string(c.shifts) + (c.shifts == 1 ? " changes its place." : " change places.")));
		else if (c.shifts > 0 && c.out == 0 && !gearOff) view.question.push_back(CharmsMove(c, true) + ".");
		else if (std::all_of(plan.moves.begin(), plan.moves.end(), [](const Move& move) { return move.wake; })) view.question.emplace_back("Your gear stays as it is.");
		if (!view.old.empty()) view.question.push_back(view.old);
		const char* const skills = !plan.hands ? (view.keys > 0 ? "skill keys" : "") : view.keys > 0 ? "mouse skills and skill keys" : "mouse skills";   // what changes there as well
		if (plan.points) view.question.push_back(*skills == 0 ? "Your points are set as saved." : plan.hands && view.keys > 0 ? "Points, mouse skills, skill keys: as saved." : "Points and " + std::string(skills) + " are set as saved.");
		else if (*skills != 0) view.question.push_back("Your " + std::string(skills) + " change.");
		if (plan.token != Token::None) view.question.push_back("Uses 1 Token of Absolution. You have " + std::to_string(view.tokens) + ".");
		else if (view.question.size() < (*skills != 0 && !plan.points && !plan.moves.empty() ? 4U : 3U)) view.question.emplace_back("No token is used.");
	}
	return view;
}

// ---- pictures and texts ------------------------------------------------------------------------------------------------------------------

namespace {
#include "item_art.inc"
#include "statbook_fontw.inc"

enum Quality : std::uint32_t { Inferior = 1, Magic = 4, Set = 5, Rare = 6, Unique = 7, Crafted = 8 };   // D2RL::Items::Quality; armory.cpp compares them
constexpr std::uint32_t Runeword = 0x04000000;                                                       // D2RL::Items::ItemFlagRuneword; the same
}  // namespace

auto OldGearText(bool inventory, bool own, bool shared, int vault, int charms, bool gear) -> std::string {   // one line of the question: AskWide, so several places are only named
	std::vector<std::pair<const char*, const char*>> to;
	if (inventory) to.emplace_back("inventory", "your inventory");
	if (own) to.emplace_back("stash", "your stash");
	if (shared) to.emplace_back("shared stash", "the shared stash");
	const auto list = [&] {
		std::string text;
		for (std::size_t i = 0; i < to.size(); ++i) text += std::string(i == 0 ? "" : i + 1 == to.size() ? " and " : ", ") + to[i].first;
		return text + ".";
	};
	if (vault > 0 && charms > 0)   // only gear goes into the vault, so it is said which is which. There is no room for more words
		return std::to_string(vault) + (vault == 1 ? " old piece: vault. " : " old pieces: vault. ") + (gear ? "Rest: " : "Charms: ")
			+ (inventory ? own && shared ? "inventory, stashes." : own ? "inventory, stash." : shared ? "inventory, shared." : "inventory." : own && shared ? "both stashes." : own ? "stash." : "shared stash.");
	if (vault > 0) to.emplace_back("vault", "the vault");
	if (to.empty()) return "";
	const std::string who = charms == 0 ? "Old gear" : gear ? "Old ones" : Charms(charms);
	if (to.size() == 1) return (charms == 0 ? "Your old gear goes into " : gear ? "The old ones go into " : who + (charms == 1 ? " goes into " : " go into ")) + std::string(to[0].second) + ".";
	if (to.size() == 4) return "Old gear: inventory, both stashes and vault.";
	return who + ": " + list();
}

auto SkillName(std::int32_t skill) -> std::string {
	struct Named { std::int32_t id; const char* name; };
	static constexpr Named names[] = {
		{0, "Attack"}, {1, "Kick"}, {2, "Throw"}, {3, "Unsummon"}, {4, "Left Hand Throw"}, {5, "Left Hand Swing"}, {217, "Scroll of Identify"}, {218, "Tome of Identify"}, {219, "Scroll of Town Portal"}, {220, "Tome of Town Portal"},
#include "skill_names.inc"
	};
	for (const auto& one : names) if (one.id == skill) return one.name;
	return "";
}

auto PictureFile(const SavedItem& item) -> std::string {
	const ItemKey& k = item.key;
	char code[5] {};
	std::memcpy(code, &k.code, 4);
	for (char& c : code) if (c == ' ') c = 0;
	if (k.record > 0) {
		const int  id   = static_cast<int>(k.record) - 1;
		const auto find = [&](const auto& table) -> const char* {
			for (const auto& one : table) if (one.id == id) return one.sprite;
			return nullptr;
		};
		if (const char* own = k.quality == Unique ? find(SkArtUniques) : k.quality == Set ? find(SkArtSets) : nullptr; own != nullptr) return own;
	}
	for (const auto& base : SkArtBases)
		if (std::strcmp(base.code, code) == 0) return base.variants > 0 ? std::string(base.sprite) + std::to_string(item.graphic % base.variants + 1) : std::string(base.sprite);
	return "";
}

auto ColourOf(const ItemKey& key) -> char {
	if ((key.flags & Runeword) != 0) return 'g';
	switch (key.quality) {
	case Inferior: return 'd';
	case Magic:    return 'b';
	case Set:      return 'n';
	case Rare:     return 'y';
	case Unique:   return 'g';
	case Crafted:  return 'o';
	default:       return 'w';
	}
}

namespace {
std::atomic<int> Percent {100};
}
void LargeText(int percent) { Percent.store(percent); }
auto Drawn(int size) -> int { return (std::min)((size * Percent.load() + 50) / 100, (std::max)(size, 32)); }   // 32 = ENOUGH in large_font.js
auto LargeRoom(int units) -> int { return (units * Percent.load() + 50) / 100; }

auto Wide(const std::string& text, int size) -> int { return WideAt(text, Drawn(size)); }
auto WideAt(const std::string& text, int size) -> int {   // the font table x 1.3 and a little room between the letters (2 units at size 26)
	long sum = 0;
	for (const unsigned char c : text) sum += ExocetW[c >= 32 && c < 127 ? c - 32 : 0];
	return static_cast<int>((sum * size * 13 / 10 + 999) / 1000) + static_cast<int>(text.size()) * size / 13;
}
auto RowsAt(const std::string& text, int room, int size) -> std::vector<std::string> {
	std::vector<std::string> rows;
	for (std::size_t at = 0; at < text.size();) {
		const auto        end  = (std::min)(text.find(' ', at), text.size());
		const std::string word = text.substr(at, end - at);
		if (!word.empty()) {
			if (rows.empty() || WideAt(rows.back() + " " + word, size) > room) rows.push_back(word);
			else rows.back() += " " + word;
		}
		at = end + 1;
	}
	return rows;
}
auto Long(const std::vector<std::string>& stops, bool pad) -> bool {
	return stops.size() > 1 || (stops.size() == 1 && (pad ? WideAt(stops.front(), NotePadSize) > NotePadRoom : RowsAt(stops.front(), NoteRoom, NoteSize).size() > 2));
}
auto Fit(std::string text, int room, int size) -> std::string { return FitAt(std::move(text), room, Drawn(size)); }
auto FitAt(std::string text, int room, int size) -> std::string {
	if (WideAt(text, size) <= room) return text;
	while (text.size() > 2 && WideAt(text + "..", size) > room) text.pop_back();
	while (!text.empty() && text.back() == ' ') text.pop_back();
	return text + "..";
}

}  // namespace Armory
