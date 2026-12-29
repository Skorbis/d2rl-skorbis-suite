// Status HUD - hover text of a slot ([status_hud] tooltips, on at first; can be switched off: a hover area over the world can catch clicks).
// From Buff HUD 1.1.0 (MindH1ve, MIT, licenses/LICENSE-BuffHUD.txt); Skorbis look = the Character window's tooltips.
//
// Buffs: "Buff: <name> level N" + where the level comes from (BuffSkillSummary, spell_tooltips.inc), time left, stacks /
// charges, the effect lines of the game's own skill description at the cast level (buff_desc.inc, tools/gen_buff_desc.py)
// - range lines of a stacking buff show what the stacks give now - else the state's own stat list. Shrines and potions have no
// skill: name from the game's strings + the state's stat list.
// Auras / debuffs: "Aura: X level N" / "Debuff: X level N" + "Source: ..." (item slot, mercenary, summon, monster, player),
// time left (curses), what it does at that level (aura_data.inc) or the state's stat list, a sentence for curses without stats.
// Equal fire / cold / lightning (/ poison) lines become one "All Resistances" line.
// No game hook: state lists, units and names come from native_stats.cpp (byte-checked calls).

#include "tooltips.hpp"
#include "services.hpp"
#include "skill_icons.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace BuffPanel::Systems::BuffHud {
namespace {

constexpr std::uint32_t FramesPerSecond = 25;
constexpr std::uint32_t RedBelowSeconds = 10;

// colour codes of the game's tooltips: U+E07E + one character; a colour carries over to the next text
const std::string CWhite   = "\xEE\x81\xBE" "0";
const std::string CRed     = "\xEE\x81\xBE" "1";
const std::string CBlue    = "\xEE\x81\xBE" "3";
const std::string CGold    = "\xEE\x81\xBE" "4";
const std::string CGrey    = "\xEE\x81\xBE" "5";
const std::string COrange  = "\xEE\x81\xBE" "8";   // rune-name orange (stacks)
const std::string Bullet   = "\xE2\x80\xA2 ";

std::uint32_t RemainingSeconds(std::uint32_t expire, std::uint32_t now) noexcept {
	const auto delta = static_cast<std::uint32_t>(expire - now);
	if (static_cast<std::int32_t>(delta) <= 0) return 0;
	return (delta + FramesPerSecond - 1) / FramesPerSecond;
}

std::string FormatSeconds(std::uint32_t seconds) {
	char out[24] {};
	if (seconds >= 3600) std::snprintf(out, sizeof(out), "%u:%02u:%02u", seconds / 3600, (seconds % 3600) / 60, seconds % 60);
	else if (seconds >= 60) std::snprintf(out, sizeof(out), "%u:%02u", seconds / 60, seconds % 60);
	else std::snprintf(out, sizeof(out), "%u", seconds);
	return out;
}

// labels for the stats buffs / auras / curses put in their state's stat list; unknown stats are left out
struct StatLabel { std::int32_t id; const char* label; bool percent; };
constexpr StatLabel StatLabels[] = {
	{ 0, "Strength", false }, { 2, "Dexterity", false }, { 3, "Vitality", false }, { 1, "Energy", false },
	{ 76, "Max Life", true }, { 77, "Max Mana", true }, { 162, "Max Stamina", true },   // the words of the game's skill texts
	{ 171, "Defense", true }, { 16, "Defense", true }, { 31, "Defense", false },
	{ 119, "Attack Rating", true }, { 19, "Attack Rating", false },
	{ 25, "Damage", true }, { 17, "Maximum damage", true }, { 18, "Minimum damage", true },
	{ 36, "Physical Resistance", true },
	{ 39, "Fire Resistance", true }, { 41, "Lightning Resistance", true }, { 43, "Cold Resistance", true },
	{ 45, "Poison Resistance", true }, { 37, "Magic Resistance", true },
	{ 40, "Maximum Fire Resistance", true }, { 42, "Maximum Lightning Resistance", true },
	{ 44, "Maximum Cold Resistance", true }, { 46, "Maximum Poison Resistance", true },
	{ 67, "Run/Walk Speed", true }, { 68, "Attack Speed", true },
	{ 105, "Cast rate", true }, { 99, "Hit recovery", true }, { 102, "Block rate", true }, { 20, "Chance to block", true },
	{ 27, "Mana regeneration", true }, { 28, "Stamina regeneration", true }, { 74, "Life replenish", false },
	{ 60, "Life stolen per hit", true }, { 62, "Mana stolen per hit", true },
	{ 127, "All skills", false }, { 85, "Experience gained", true },
	{ 141, "Deadly strike", true }, { 136, "Crushing blow", true },
	{ 78, "Attacker Takes Damage", false }, { 131, "Thorns damage returned", true }, { 86, "Life after each kill", false },
	{ 89, "Light radius", false },
};

const StatLabel* LabelOf(std::int32_t id) noexcept {
	for (const auto& l : StatLabels) if (l.id == id) return &l;
	return nullptr;
}

// effect lines of the game's skill description at skill levels 1..60 + the bonus per hard point of up to 3 synergies
struct BuffDescLine {
	std::int32_t skill;
	int kind;                       // 1 one value, 2 range
	const char* format;             // printf format from the game strings (%d / %+d / %% only)
	std::int32_t synergy[3];
	std::int32_t perPoint[3][60];   // first value's bonus per hard point of synergy[i], by skill level
	std::int32_t a[60];
	std::int32_t b[60];
	std::int32_t levelRef[3];       // skill id, base, per level: + that skill's linear value; the running state's own Max Life wins
};
constexpr BuffDescLine BuffDescLines[] = {
#include "buff_desc.inc"
};

// "• " + text in white, numbers (with + - %) in blue - the Character window's look
std::string ColourLine(const std::string& text) {
	std::string out = CWhite + Bullet;
	bool blue = false;
	for (size_t i = 0; i < text.size(); ++i) {
		const char c = text[i];
		const bool digit = c >= '0' && c <= '9';
		const bool sign = (c == '+' || c == '-') && i + 1 < text.size() && text[i + 1] >= '0' && text[i + 1] <= '9';
		const bool partOfNumber = digit || sign || (blue && c == '%');
		if (partOfNumber && !blue) { out += CBlue; blue = true; }
		else if (!partOfNumber && blue) { out += CWhite; blue = false; }
		out += c;
	}
	return out;
}

// the state's own stat list as tooltip lines (debuff values red)
void StateStatLines(std::uint32_t state, bool debuff, std::vector<std::string>& lines) {
	std::array<std::int32_t, 32> ids {};
	std::array<std::int32_t, 32> values {};
	const int count = NativeStateStatList(static_cast<std::int32_t>(state), ids.data(), values.data(), static_cast<int>(ids.size()));
	std::string seen;
	for (int i = 0; i < count; ++i) {
		const auto* l = LabelOf(ids[i]);
		if (l == nullptr || values[i] == 0) continue;
		const std::string tag = std::string("|") + l->label + "|";
		if (seen.find(tag) != std::string::npos) continue;   // one line per label (Defense 16 + 171 ...)
		seen += tag;
		char value[32] {};
		std::snprintf(value, sizeof(value), "%+d%s", values[i], l->percent ? "%" : "");
		if (debuff) lines.push_back(CWhite + Bullet + l->label + ": " + CRed + value);
		else lines.push_back(ColourLine(std::string(l->label) + ": " + value));
	}
}

// Range lines of a stacking buff ("Attack Speed: +7-45%") show what the stacks give now, from the state's stat list:
// "Attack Speed: +33% (7-45%)". Description label -> stat id.
struct NowStat { const char* label; std::int32_t stat; };
constexpr NowStat NowStats[] = {
	{ "Attack Speed", 68 }, { "Run/Walk Speed", 67 }, { "Damage", 25 }, { "Life Steal", 60 }, { "Attack Rating", 119 },
};

constexpr std::int32_t MaxLifePercentStat = 76;

// Lines of one skill at the level the buff was cast at (item procs = the item's level).
// False when the skill has no description lines or no level is known.
// pool = an absorb pool: "Absorbs N more (of M)" stands there already with the game's own numbers.
bool SkillDescLines(std::int32_t skill, std::int32_t state, std::int32_t castLevel, std::vector<std::string>& out,
	const std::vector<std::pair<std::int32_t, std::int32_t>>* now, bool pool) {
	bool any = false;
	std::int32_t level = 0;
	const std::size_t first = out.size();
	for (const auto& d : BuffDescLines) {
		if (d.skill != skill) continue;
		if (level == 0) {
			level = castLevel;
			if (level <= 0) return false;
		}
		if (pool && std::strncmp(d.format, "Absorbs", 7) == 0) {
			any = true;
			continue;
		}
		const int at = (level > 60 ? 60 : level) - 1;
		std::int32_t va = d.a[at];
		for (int i = 0; i < 3; ++i) {
			if (d.synergy[i] == 0) continue;
			std::int32_t total = 0, base = 0;
			if (NativePlayerSkillLevel(d.synergy[i], total, base) && base > 0) va += base * d.perPoint[i][at];
		}
		if (d.levelRef[0] != 0) {   // Werewolf / Werebear life: what the form gives, fixed at the cast
			std::int32_t total = 0, base = 0, life = 0;
			if (NativeStateStat(state, MaxLifePercentStat, life) && life > 0) va = life;
			else if (NativePlayerSkillLevel(d.levelRef[0], total, base) && total > 0) va += d.levelRef[1] + (total - 1) * d.levelRef[2];
		}
		char line[160] {};
		if (d.kind == 2) std::snprintf(line, sizeof(line), d.format, va, d.b[at]);
		else std::snprintf(line, sizeof(line), d.format, va);
		bool done = false;
		if (d.kind == 2 && now != nullptr) {
			const std::string text = line;
			const size_t colon = text.find(':');
			const std::string label = colon == std::string::npos ? text : text.substr(0, colon);
			std::int32_t statId = -1;
			for (const auto& n : NowStats) if (label == n.label) statId = n.stat;
			for (const auto& [id, value] : *now) {
				if (id != statId) continue;
				char cur[64] {};
				std::snprintf(cur, sizeof(cur), "%s: %+d%%", label.c_str(), value);
				char range[48] {};
				std::snprintf(range, sizeof(range), " (%d-%d%%)", va, d.b[at]);
				out.push_back(ColourLine(cur) + CGrey + range);
				done = true;
				break;
			}
		}
		if (!done) out.push_back(ColourLine(line));
		any = true;
	}
	// skilldesc lists the lines bottom-up (the game draws them so): back to top-down ("Charge 1, 2, 3")
	std::reverse(out.begin() + static_cast<std::ptrdiff_t>(first), out.end());
	return any;
}

// ---- who made the state ------------------------------------------------------------------------------------------------
// Monster names: the class id is the monstats.txt row -> its NameStr key. Monster data: flags +0x1A (0x08 random unique,
// 0x10 minion, 0x02 superunique), name string ids +0x32/+0x34/+0x36 (prefix, suffix, appellation; 0xFFFF none; the merc's
// name id sits at +0x32 too), superuniques.txt row +0x2A.
struct MonsterNameKey { std::uint32_t id; const char* key; };
#include "../monster_names.inc"
constexpr int MonsterFlagsOffset = 0x1A;
constexpr int SuperUniqueOffset  = 0x2A;
constexpr int UniqueNameOffset   = 0x32;
constexpr int MercNameOffset     = 0x32;

std::string LocalizedId(std::uint16_t id) {
	const auto* lang = Core::LocalizationService();
	if (lang == nullptr || lang->getStringById == nullptr) return {};
	char text[96] {};
	std::uint32_t need = 0;
	if (lang->getStringById(Core::Services().context, id, text, sizeof(text), &need) == D2RL::Localization::Result::Success && text[0] != 0)
		return text;
	return {};
}

std::string LocalizedKey(const char* key) {
	const auto* lang = Core::LocalizationService();
	if (lang == nullptr || lang->getStringByKey == nullptr || key == nullptr) return {};
	const std::string full = std::string("d2r:") + key;
	char text[96] {};
	std::uint32_t need = 0;
	if (lang->getStringByKey(Core::Services().context, full.c_str(), text, sizeof(text), &need) == D2RL::Localization::Result::Success
		&& text[0] != 0)
		return text;
	return {};
}

// shrines and potions: string key (the game's language) and the English name for when the key is missing
struct StateNameKey { std::uint32_t state; const char* key; const char* english; };
constexpr StateNameKey StateNames[] = {
	{ 128, "ShrId6", "Armor Shrine" }, { 129, "ShrId7", "Combat Shrine" }, { 130, "ShrId10", "Resist Lightning Shrine" },
	{ 131, "ShrId8", "Resist Fire Shrine" }, { 132, "ShrId9", "Resist Cold Shrine" }, { 133, "ShrId11", "Resist Poison Shrine" },
	{ 134, "ShrId12", "Skill Shrine" }, { 135, "ShrId13", "Mana Recharge Shrine" }, { 136, "ShrId14", "Stamina Shrine" },
	{ 137, "ShrId15", "Experience Shrine" }, { 178, "yps", "Antidote Potion" }, { 179, "wms", "Thawing Potion" },
	{ 180, "vps", "Stamina Potion" },
};

std::string StateName(std::uint32_t state) {
	for (const auto& n : StateNames) {
		if (n.state != state) continue;
		const std::string name = LocalizedKey(n.key);
		return name.empty() ? std::string(n.english) : name;
	}
	return {};
}

template <std::size_t N>
const char* FindNameKey(const MonsterNameKey (&table)[N], std::uint32_t id) {
	for (const MonsterNameKey& k : table) if (k.id == id) return k.key;
	return nullptr;
}

std::string MonsterOwnerName(std::uint32_t ownerId) {
	std::uint32_t classId = 0;
	std::uint8_t data[0x40] {};
	if (!NativeMonsterUnit(ownerId, classId, data, sizeof(data))) return {};
	if ((data[MonsterFlagsOffset] & 0x0A) != 0) {   // random unique / superunique: "%0 %1" format + parts ("Shadow Thirst")
		std::string part[3];
		for (int i = 0; i < 3; ++i) {
			std::uint16_t id = 0;
			std::memcpy(&id, data + UniqueNameOffset + i * 2, sizeof(id));
			if (id != 0 && id != 0xFFFF) part[i] = LocalizedId(id);
		}
		std::string name;
		if (part[0].find("%0") != std::string::npos || part[0].find("%1") != std::string::npos) {
			name = part[0];
			for (int i = 0; i < 2; ++i) {
				const std::string tag = "%" + std::to_string(i);
				const size_t at = name.find(tag);
				if (at != std::string::npos) name.replace(at, tag.size(), part[i + 1]);
			}
			while (!name.empty() && name.front() == ' ') name.erase(name.begin());
			while (!name.empty() && name.back() == ' ') name.pop_back();
		} else {
			for (const std::string& p : part) {
				if (p.empty()) continue;
				if (!name.empty()) name += ' ';
				name += p;
			}
		}
		if (!name.empty()) return name;
	}
	if ((data[MonsterFlagsOffset] & 0x02) != 0) {
		std::uint16_t row = 0;
		std::memcpy(&row, data + SuperUniqueOffset, sizeof(row));
		const std::string name = LocalizedKey(FindNameKey(SuperUniqueNameKeys, row));
		if (!name.empty()) return name;
	}
	return LocalizedKey(FindNameKey(MonsterNameKeys, classId));
}

std::string OwnerName(const Core::BuffDisplayEntry& entry) {
	if (entry.ownerMerc != 0) {
		std::uint32_t classId = 0;
		std::uint8_t data[0x40] {};
		if (!NativeMonsterUnit(entry.ownerId, classId, data, sizeof(data))) return {};
		std::uint16_t id = 0;
		std::memcpy(&id, data + MercNameOffset, sizeof(id));
		return id != 0 ? LocalizedId(id) : std::string {};
	}
	if (entry.sourceKind == 0 || entry.sourceKind == 3) {
		char name[32] {};
		if (NativePlayerName(entry.ownerId, name, sizeof(name))) return name;
	}
	if (entry.sourceKind == 2) return MonsterOwnerName(entry.ownerId);
	return {};
}

// equal fire / cold / lightning (/ poison) lines -> one "All Resistances: -41%" line ("Fire, Cold and Lightning
// Resistances" when poison is missing). "Maximum ... Resistance" lines stay; a different poison value keeps all four.
void MergeResistances(std::vector<std::string>& lines) {
	static const char* const Names[4] = { "Fire Resistance: ", "Cold Resistance: ", "Lightning Resistance: ", "Poison Resistance: " };
	int at[4] = { -1, -1, -1, -1 };
	std::string prefix[4], value[4];
	for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
		for (int k = 0; k < 4; ++k) {
			const size_t pos = lines[i].find(Names[k]);
			if (pos == std::string::npos || at[k] >= 0) continue;
			if (pos >= 8 && lines[i].compare(pos - 8, 8, "Maximum ") == 0) continue;
			at[k] = i;
			prefix[k] = lines[i].substr(0, pos);
			value[k] = lines[i].substr(pos + std::strlen(Names[k]));
		}
	}
	if (at[0] < 0 || at[1] < 0 || at[2] < 0 || value[0] != value[1] || value[0] != value[2]) return;
	const bool all = at[3] >= 0 && value[3] == value[0];
	if (at[3] >= 0 && !all) return;
	const int first = std::min(std::min(at[0], at[1]), std::min(at[2], all ? at[3] : at[2]));
	const std::string merged = prefix[0] + (all ? "All Resistances: " : "Fire, Cold and Lightning Resistances: ") + value[0];
	std::vector<std::string> out;
	for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
		const bool part = i == at[0] || i == at[1] || i == at[2] || (all && i == at[3]);
		if (i == first) out.push_back(merged);
		else if (!part) out.push_back(lines[i]);
	}
	lines.swap(out);
}

// the game draws a widget tooltip bottom-up: lines are collected top-down and joined in reverse
std::string JoinTip(std::vector<std::string>& lines) {
	MergeResistances(lines);
	std::string tip;
	for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
		if (!tip.empty()) tip += "\n";
		tip += *it;
	}
	return tip;
}

std::string TimeLine(const Core::BuffDisplayEntry& entry, std::uint32_t now, std::uint32_t total, bool debuff) {
	const auto left = RemainingSeconds(entry.expireGameFrame, now);
	const std::string& colour = debuff || left < RedBelowSeconds ? CRed : CBlue;
	std::string line = CWhite + Bullet + "Time left: " + colour + FormatSeconds(left);
	if (total >= FramesPerSecond) line += CWhite + " of " + (debuff ? CRed : CBlue) + FormatSeconds((total + FramesPerSecond - 1) / FramesPerSecond);
	return line;
}

// Auras whose effect is no stat in aura_data.inc: Prayer, Sanctuary, Redemption (numbers of skills.txt 3.4.95032).
bool AuraFormulaLines(std::int32_t skill, std::int32_t level, std::vector<std::string>& lines) {
	if (level <= 0) return false;
	const int up = level - 1;
	char line[96] {};
	switch (skill) {
	case 99: {   // EMin 2, + 1 / 1 / 2 / 2 / 3 per level up to 8 / 16 / 22 / 28 / above
		const auto steps = [&](int from, int to) { return std::clamp(level, from, to) - from; };
		const int heal = 2 + steps(1, 8) + steps(8, 16) + 2 * steps(16, 22) + 2 * steps(22, 28) + 3 * steps(28, 99);
		std::snprintf(line, sizeof(line), "Heals: %d life every 2 seconds", heal);
		lines.push_back(ColourLine(line));
		return true;
	}
	case 119:
		std::snprintf(line, sizeof(line), "Damage to Undead: +%d%%", 150 + 30 * up);
		lines.push_back(ColourLine(line));
		std::snprintf(line, sizeof(line), "Attack Rating against Undead: +%d%%", 100 + 50 * up);
		lines.push_back(ColourLine(line));
		return true;
	case 124:
		std::snprintf(line, sizeof(line), "Chance to redeem a corpse: %d%%", 10 + 90 * (110 * level / (level + 6)) / 100);
		lines.push_back(ColourLine(line));
		std::snprintf(line, sizeof(line), "Life and mana for each: +%d", 25 + 5 * up);
		lines.push_back(ColourLine(line));
		return true;
	default:
		return false;
	}
}

std::string AuraTooltip(const Core::BuffDisplayEntry& entry, std::uint32_t now, bool hasClock, std::uint32_t total) {
	std::vector<std::string> lines;
	const int category = entry.category;
	const bool debuff = category == Core::BuffCategoryDebuff;
	BuffAuraHeader(entry.sourceSkillId, entry.skillLevel, category, entry.sourceKind, entry.ownerMerc != 0, OwnerName(entry), lines);
	if (hasClock && entry.expireGameFrame != 0) lines.push_back(TimeLine(entry, now, total, true));
	std::int32_t level = entry.skillLevel;
	if (level <= 0 && !debuff && entry.sourceKind == 0) {
		std::int32_t own = 0, hard = 0;
		if (NativePlayerSkillLevel(entry.sourceSkillId, own, hard)) level = own;
	}
	const bool own = !debuff && entry.sourceKind == 0;
	const bool table = BuffAuraStatLines(entry.sourceSkillId, level, category, own, lines);
	if (!AuraFormulaLines(entry.sourceSkillId, level, lines) && !table) StateStatLines(entry.stateId, debuff, lines);
	if (debuff && lines.size() <= 3) {   // curses without stats of their own: what they do to you
		const char* what = nullptr;
		switch (entry.sourceSkillId) {
		case 82: what = "Enemies heal from the damage they deal you"; break;     // Life Tap
		case 76: what = "Your physical melee damage is returned to you"; break;  // Iron Maiden
		case 77: what = "You flee in terror"; break;                             // Terror
		case 81: what = "You attack random targets"; break;                      // Confuse
		case 71: what = "Your sight radius is reduced"; break;                   // Dim Vision
		case 86: what = "Monsters are drawn to you"; break;                      // Attract
		case 310: what = "Your mana is drained"; break;                          // Blood Mana
		default: break;
		}
		if (what != nullptr) lines.push_back(CWhite + Bullet + what);
	}
	return JoinTip(lines);
}

}  // namespace

std::string BuildTooltip(const Core::BuffDisplayEntry& entry, std::uint32_t now, bool hasClock, std::uint32_t total) {
	if (entry.category != Core::BuffCategoryBuff) return AuraTooltip(entry, now, hasClock, total);
	std::vector<std::string> lines;
	const bool foreign = entry.sourceKind == 2 || entry.sourceKind == 3;   // cast by a mercenary, a summon or another player
	const std::string effect = entry.iconAtlas == Core::BuffIconAtlas::State ? StateName(entry.stateId) : std::string {};
	if (!effect.empty()) {   // a shrine or a potion
		lines.push_back(CGold + "Buff: " + COrange + effect);
	} else if (entry.sourceSkillId == Core::NoSourceSkillId || !BuffSkillSummary(entry.sourceSkillId, entry.skillLevel, entry.itemProc != 0,
		entry.sourceKind, entry.ownerMerc != 0, foreign ? OwnerName(entry) : std::string {}, lines)) {
		char name[128] {};
		if (entry.sourceSkillId == Core::NoSourceSkillId || !Internal::TryResolveSkillName(entry.sourceSkillId, name, sizeof(name)))
			std::snprintf(name, sizeof(name), "Buff");
		lines.push_back(CGold + name);
	}
	std::vector<std::string> extra;   // the summary's damage line goes after the effect lines
	if (lines.size() > 1 && lines.back().find("Base damage") != std::string::npos) {
		extra.push_back(lines.back());
		lines.pop_back();
	}
	if (entry.displayMode == Core::BuffDisplayMode::Resource) {
		char line[96] {};
		std::snprintf(line, sizeof(line), "Absorbs %d more (of %d)", entry.currentValue, entry.maximumValue);
		lines.push_back(ColourLine(line));
	} else if (hasClock && entry.expireGameFrame != 0) {
		lines.push_back(TimeLine(entry, now, total, false));
	}
	std::vector<std::pair<std::int32_t, std::int32_t>> current;   // stacking buff: what the stacks give now
	if (entry.showStacks != 0) {
		const bool charges = entry.stateId >= 122 && entry.stateId <= 127;   // Assassin charge states
		lines.push_back(CWhite + Bullet + (charges ? "Charges: " : "Stacks: ") + COrange + std::to_string(entry.stacks));
		std::array<std::int32_t, 32> ids {};
		std::array<std::int32_t, 32> values {};
		const int n = NativeStateStatList(static_cast<std::int32_t>(entry.stateId), ids.data(), values.data(), static_cast<int>(ids.size()));
		for (int k = 0; k < n; ++k) current.emplace_back(ids[k], values[k]);
	}
	const std::size_t effects = lines.size();
	if (foreign) StateStatLines(entry.stateId, false, lines);   // what it gives you: the skill's own lines count your synergies
	if (lines.size() == effects && (entry.sourceSkillId == Core::NoSourceSkillId
		|| !SkillDescLines(entry.sourceSkillId, static_cast<std::int32_t>(entry.stateId), entry.skillLevel, lines, entry.showStacks != 0 ? &current : nullptr,
			entry.displayMode == Core::BuffDisplayMode::Resource))) {
		const std::size_t before = lines.size();
		StateStatLines(entry.stateId, false, lines);   // Battle Command, shrines, potions ...
		if (entry.stateId == 134 && lines.size() == before) lines.push_back(ColourLine("All skills: +2"));   // the Skill Shrine's list has no stat
	}
	lines.insert(lines.end(), extra.begin(), extra.end());
	return JoinTip(lines);
}

}  // namespace BuffPanel::Systems::BuffHud
