// ---- Attack Damage + Attack Rating tooltips (d2planner style) ------------------------------------------------------------
// Included by stat_tooltips.cpp after DescribeDefense (uses its helpers). Hover areas from the data mod:
// Skorbis<Left|Right><Damage|Rating>Tip (numbers) and ...TitleTip (titles).
//
// The totals come from the window (the game's own numbers); the tooltip explains them:
//   damage = (weapon damage + flat damage from other items) x (100 + off-weapon %) / 100
//   off-weapon % = Strength/Dexterity bonus + auras (damagepercent 25) + weapon mastery (343) + other items (25, 17),
//                  the rest is the selected skill's own bonus (not a stat).
//   attack rating = (class bonus - 35 + Dexterity x 5 + item AR) x (100 + AR %) / 100, rest = selected skill.
// Weapon damage = the weapon's own tooltip line (enhanced damage and its own +damage already in), minus the +damage
// lines of that tooltip (shown as the slot line, like d2planner).

struct WeaponAttack {
	const char* code;
	int min1, max1, min2, max2, minThrow, maxThrow;
	int strBonus, dexBonus, rangeAdder;
	int masteries[3];  // passive mastery states that fit this weapon type
};
static constexpr WeaponAttack WeaponAttacks[] = {
#include "weapon_attack.inc"
};
static constexpr int MonsterDefense[3][99] = {
#include "monster_ac.inc"
};

static auto FindWeaponAttack(const std::string& code) -> const WeaponAttack* {
	for (const WeaponAttack& w : WeaponAttacks) {
		if (code == w.code) return &w;
	}
	return nullptr;
}

// States of skills/auras that give attack stats (vanilla 3.4.95032 skills.txt aurastat/passivestat + states.txt).
struct AttackState { int state; const char* name; };
static constexpr AttackState AttackStates[] = {
	{ 33, "Might" }, { 42, "Concentration" }, { 49, "Fanaticism" }, { 40, "Blessed Aim" }, { 67, "Penetrate" },
	{ 16, "Enchant" }, { 222, "Lightning Enchant" }, { 223, "Cold Enchant" }, { 35, "Holy Fire" }, { 46, "Holy Shock" },
	{ 43, "Holy Freeze" }, { 47, "Sanctuary" }, { 140, "Werebear" }, { 139, "Werewolf" }, { 117, "Maul" },
	{ 120, "Feral Rage" }, { 141, "Overseer Whip" }, { 148, "Heart of Wolverine" }, { 138, "Fenris Rage" },
	{ 191, "Mark of the Wolf" }, { 198, "Hex: Bane" }, { 200, "Hex: Siphon" }, { 202, "Hex: Purge" },
	{ 193, "Sigil: Rancor" }, { 207, "Bind Demon" }, { 211, "Engorge" }, { 69, "Pierce" },
	{ 64, "Critical Strike" }, { 74, "Blade Mastery" }, { 75, "Axe Mastery" }, { 76, "Mace Mastery" }, { 77, "Pole Arm Mastery" },
	{ 78, "Throwing Mastery" }, { 79, "Spear Mastery" }, { 152, "Claw Mastery" }, { 197, "Levitate" }, { 129, "Combat Shrine" },
};
static const char* attackClassCode = "";  // animCode of the shown character (set by SetAttackTips)
// the block's skill throws its weapon (Throw, Double Throw, javelin skills): Throwing Mastery only, Throw Damage, stats
// 159/160; melee skills never get Throwing Mastery (a Winged Knife fits Blade AND Throwing Mastery). attackMissile: pierce counts.
static bool attackThrowing = false;
static bool attackMissile = false;

// Mastery stats: melee 342 AR / 343 damage / 344 crit; Throwing Mastery has its own 345 / 346 / 347 (skills.txt passivestat).
static auto MasteryStat(int meleeStat) -> int { return attackThrowing ? meleeStat + 3 : meleeStat; }

static auto IsMasteryState(int state) -> bool {
	return (state >= 74 && state <= 79) || state == 152 || state == 197;
}

// Active states that carry statId, with their own values. Masteries only count when they fit the weapon.
static auto AttackStateParts(int statId, const WeaponAttack* weapon) -> std::vector<Part> {
	std::vector<Part> parts;
	if (!skillsFromGame) return parts;
	for (const AttackState& s : AttackStates) {
		if (IsMasteryState(s.state)) {
			if (weapon == nullptr) continue;
			bool fits = false;
			for (int m : weapon->masteries) fits = fits || m == s.state;
			if (!fits) continue;
			if (attackThrowing != (s.state == 78)) continue;  // throws: Throwing Mastery only; melee: never Throwing Mastery
		}
		if (!NativeStateActive(s.state)) continue;
		std::int32_t raw = 0;
		if (!NativeStateStat(s.state, statId, raw) || raw == 0) continue;
		const int value = (raw > 0xFFFF || raw < -0xFFFF) ? (raw >> 16) : raw;
		AddPart(parts, s.state == 67 && std::strcmp(attackClassCode, "PA") == 0 ? "Blessed Aim" : s.name, value);
	}
	return parts;
}

static auto WeaponOfCode(const std::string& code) -> const WeaponData* {
	for (const WeaponData& weapon : Weapons) {
		if (code == weapon.code) return &weapon;
	}
	return nullptr;
}
static auto IsWeaponCode(const std::string& code) -> bool { return WeaponOfCode(code) != nullptr; }

// StrBonus/DexBonus (percent) as a factor: 100 -> "1", 75 -> "0.75", 50 -> "0.5".
static auto Factor(int percent) -> std::string {
	std::string text = std::to_string(percent / 100);
	const int rest = percent % 100;
	if (rest != 0) {
		text += "." + std::string(rest < 10 ? "0" : "") + std::to_string(rest);
		while (text.back() == '0') text.pop_back();
	}
	return text;
}

static auto IsWeaponSlot(const ItemReport& entry) -> bool {
	return entry.where == "equipped 4" || entry.where == "equipped 5";
}

// Per-item values of a stat, leaving out the weapon in the other hand (it only works for its own hand's attack).
// perLevelStat: "(based on character level)" variant, value x level >> shift.
static auto HandItemParts(int statId, const std::string& otherHand, int perLevelStat = 0, int shift = 3, int level = 0) -> std::vector<Part> {
	std::vector<Part> parts;
	for (const ItemReport& entry : lastReport) {
		if (std::strcmp(entry.status, "counted") != 0 || entry.runtimeId == 0) continue;
		if (!otherHand.empty() && entry.where == otherHand && IsWeaponCode(entry.code)) continue;
		std::int32_t value = 0;
		if (NativeItemStat(entry.runtimeId, statId, value) && value != 0) AddPart(parts, SlotLabel(entry.where), value);
		if (perLevelStat != 0 && level > 0 && NativeItemStat(entry.runtimeId, perLevelStat, value) && value != 0) {
			AddPart(parts, SlotLabel(entry.where), static_cast<int>((static_cast<long long>(value) * level) >> shift));
		}
	}
	return parts;
}

// "One-Hand Damage: 27 to 81" (or Two-Hand / Throw) from an item tooltip.
static auto TooltipDamage(const std::string& tooltip, const char* label, int& min, int& max) -> bool {
	const std::string text = StripColours(tooltip);
	const size_t at = text.find(label);
	if (at == std::string::npos) return false;
	const char* p = text.c_str() + at + std::strlen(label);
	char* end = nullptr;
	min = static_cast<int>(std::strtol(p, &end, 10));
	if (end == p) return false;
	const char* to = std::strstr(end, " to ");
	if (to == nullptr || to - end > 4) { max = min; return true; }
	max = static_cast<int>(std::strtol(to + 4, nullptr, 10));
	return true;
}

// The weapon's own physical +damage lines ("+400 Damage", "+N to Minimum/Maximum Damage", "Adds N-M Damage").
static auto TooltipFlatDamage(const std::string& tooltip, int& min, int& max) -> void {
	min = max = 0;
	const std::string text = StripColours(tooltip);
	size_t start = 0;
	while (start <= text.size()) {
		size_t end = text.find('\n', start);
		if (end == std::string::npos) end = text.size();
		const std::string line = text.substr(start, end - start);
		start = end + 1;
		int a = 0, b = 0;
		if (std::sscanf(line.c_str(), "+%d to Minimum Damage", &a) == 1 && line.find("Minimum Damage") != std::string::npos) { min += a; continue; }
		if (std::sscanf(line.c_str(), "+%d to Maximum Damage", &a) == 1 && line.find("Maximum Damage") != std::string::npos) { max += a; continue; }
		if (std::sscanf(line.c_str(), "Adds %d-%d Damage", &a, &b) == 2 && line == "Adds " + std::to_string(a) + "-" + std::to_string(b) + " Damage") {
			min += a; max += b; continue;
		}
		if (std::sscanf(line.c_str(), "+%d Damage", &a) == 1 && line == "+" + std::to_string(a) + " Damage") { min += a; max += a; continue; }
		if (end == text.size()) break;
	}
}

static auto ReportAt(const char* where) -> const ItemReport* {
	for (const ItemReport& entry : lastReport) {
		if (entry.where == where && std::strcmp(entry.status, "counted") == 0) return &entry;
	}
	return nullptr;
}

// Text of a widget under a parent (colour codes removed).
static auto ChildText(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle parent, const char* name) -> std::string {
	D2RL::Widgets::WidgetHandle w = D2RL::Widgets::InvalidHandle;
	if (widgets->findWidget(context, parent, name, &w) != D2RL::Widgets::Result::Success) return std::string();
	char text[256] {};
	uint32_t required = 0;
	if (widgets->getText(context, w, text, sizeof(text), &required) != D2RL::Widgets::Result::Success) return std::string();
	return StripColours(text);
}

// First two numbers of a text ("4658-5755", "4658 – 5755", "4871").
// the game shortens big numbers ("12K-13K"); numbersRounding is 1000 / 1000000 then (0 = exact).
static int numbersRounding = 0, numbersRoundingA = 0, numbersRoundingB = 0;  // any / first / second number
static auto TwoNumbers(const std::string& text, int& a, int& b) -> int {
	int found = 0;
	a = b = 0;
	numbersRounding = numbersRoundingA = numbersRoundingB = 0;
	for (size_t i = 0; i < text.size() && found < 2;) {
		if (text[i] >= '0' && text[i] <= '9') {
			long long v = 0;
			while (i < text.size() && text[i] >= '0' && text[i] <= '9') v = v * 10 + (text[i++] - '0');
			long long frac = 0, fracDiv = 1;
			if (i + 1 < text.size() && text[i] == '.' && text[i + 1] >= '0' && text[i + 1] <= '9') {
				++i;
				while (i < text.size() && text[i] >= '0' && text[i] <= '9') { frac = frac * 10 + (text[i++] - '0'); fracDiv *= 10; }
			}
			if (i < text.size() && (text[i] == 'K' || text[i] == 'k' || text[i] == 'M' || text[i] == 'm')) {
				const long long unit = (text[i] == 'K' || text[i] == 'k') ? 1000 : 1000000;
				v = v * unit + frac * unit / fracDiv;
				numbersRounding = static_cast<int>(unit / fracDiv);
				(found == 0 ? numbersRoundingA : numbersRoundingB) = numbersRounding;
				++i;
			}
			(found == 0 ? a : b) = static_cast<int>(v);
			++found;
		} else {
			++i;
		}
	}
	if (found == 1) { b = a; numbersRoundingB = numbersRoundingA; }
	return found;
}

static auto Range(int a, int b) -> std::string {
	return a == b ? Num(a) : Num(a) + "-" + Num(b);
}

static auto LowerCase(std::string text) -> std::string {
	for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return text;
}

// Skill name from the block title ("Frenzy\nDamage", "B. HAMMER Damage") - "Attack" for a normal attack.
static auto SkillOfTitle(const std::string& title) -> std::string {
	std::string name;
	for (char c : title) name.push_back(c == '\n' ? ' ' : c);
	const std::string lower = LowerCase(name);
	for (const char* tail : { " damage", " rating", " attack rating" }) {
		const size_t at = lower.rfind(tail);
		if (at != std::string::npos && at + std::strlen(tail) == lower.size()) { name = name.substr(0, at); break; }
	}
	while (!name.empty() && name.back() == ' ') name.pop_back();
	while (!name.empty() && name.front() == ' ') name.erase(0, 1);
	// "B. HAMMER" -> "B. Hammer": first letter of each word upper, rest lower (the window font shows small caps).
	bool start = true;
	for (char& c : name) {
		c = start ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		start = c == ' ' || c == '.' || c == '-';
	}
	return name.empty() ? std::string("Attack") : name;
}

// Skills with their own attack animation: the standard attack frames do not fit them.
static auto HasOwnAnimation(const std::string& skill) -> bool {
	const std::string s = LowerCase(skill);
	// "charge" and "fury" only as whole names - Charged Strike and Lightning Fury use the normal attack / throw.
	if (s == "charge" || s == "fury" || s == "lightning fury" || s == "plague javelin" || s == "poison javelin" || s == "lightning bolt"
		|| s == "cleave" || s == "mirrored blades" || s == "blade fury") return true;  // D2Planner formulas
	for (const char* name : { "zeal", "frenzy", "whirlwind", "smite", "jab", "fend", "strafe", "double swing", "double throw",
		"dragon", "leap attack", "kick", "tiger strike", "cobra strike", "phoenix strike", "fists of fire", "claws of thunder",
		"blades of ice", "thunder claws", "impale", "multiple shot", "rabies", "hunger" }) {
		if (s.find(name) != std::string::npos) return true;
	}
	return false;
}

static auto IsThrowSkill(const std::string& skill) -> bool {
	const std::string s = LowerCase(skill);
	return s.find("throw") != std::string::npos || s.find("javelin") != std::string::npos || s.find("lightning fury") != std::string::npos;
}

struct Hand {
	bool valid = false;
	std::string slot;           // "Main-Hand" / "Off-Hand" / "" (the Character window's slot names)
	std::string weaponName;     // base name ("Berserker Axe")
	const WeaponAttack* data = nullptr;
	int weaponMin = 1, weaponMax = 2;   // weapon damage without its own +damage lines (unarmed 1-2)
	int ownFlatMin = 0, ownFlatMax = 0; // the weapon's own +damage lines
};

// Damage of the weapon in one hand. twoHanded: the attack uses the two-hand damage (two-handed weapon class).
static auto BuildHand(const char* where, bool twoHanded) -> Hand {
	Hand hand;
	const ItemReport* entry = ReportAt(where);
	if (entry == nullptr) return hand;
	hand.data = FindWeaponAttack(entry->code);
	const WeaponData* wd = WeaponOfCode(entry->code);
	if (hand.data == nullptr || wd == nullptr) return hand;
	hand.slot = SlotLabel(entry->where);
	hand.weaponName = wd->name;
	int min = 0, max = 0;
	const bool found = (attackThrowing && TooltipDamage(entry->tooltip, "Throw Damage: ", min, max)) || (twoHanded
		? (TooltipDamage(entry->tooltip, "Two-Hand Damage: ", min, max) || TooltipDamage(entry->tooltip, "One-Hand Damage: ", min, max))
		: (TooltipDamage(entry->tooltip, "One-Hand Damage: ", min, max) || TooltipDamage(entry->tooltip, "Two-Hand Damage: ", min, max)));
	if (!found && !TooltipDamage(entry->tooltip, "Throw Damage: ", min, max)) {
		// No tooltip line: the base damage from weapons.txt.
		min = twoHanded && hand.data->max2 > 0 ? hand.data->min2 : hand.data->min1;
		max = twoHanded && hand.data->max2 > 0 ? hand.data->max2 : hand.data->max1;
	}
	TooltipFlatDamage(entry->tooltip, hand.ownFlatMin, hand.ownFlatMax);
	hand.weaponMin = min - hand.ownFlatMin;
	hand.weaponMax = max - hand.ownFlatMax;
	if (hand.weaponMin < 1) hand.weaponMin = 1;
	if (hand.weaponMax < hand.weaponMin) hand.weaponMax = hand.weaponMin;
	hand.valid = true;
	return hand;
}

// Flat physical damage from everything except the weapons (charms, jewels, rings ...): stats 21/22 (one-hand) or
// 23/24 (two-hand), + maximum damage per level (218, x level >> 3).
static auto OtherFlatParts(bool twoHanded, int level, std::vector<Part>& minParts, std::vector<Part>& maxParts) -> void {
	for (const ItemReport& entry : lastReport) {
		if (std::strcmp(entry.status, "counted") != 0 || entry.runtimeId == 0) continue;
		if (IsWeaponSlot(entry) && IsWeaponCode(entry.code)) continue;
		std::int32_t v = 0;
		const int minStat = attackThrowing ? 159 : twoHanded ? 23 : 21;  // item_throw_mindamage / secondary / one-hand
		if (NativeItemStat(entry.runtimeId, minStat, v) && v != 0) AddPart(minParts, SlotLabel(entry.where), v);
		if (NativeItemStat(entry.runtimeId, minStat + 1, v) && v != 0) AddPart(maxParts, SlotLabel(entry.where), v);
		if (NativeItemStat(entry.runtimeId, 218, v) && v != 0) AddPart(maxParts, SlotLabel(entry.where), static_cast<int>((static_cast<long long>(v) * level) >> 3));
	}
}

static auto PartValue(const std::vector<Part>& parts, const std::string& label) -> int {
	for (const Part& p : parts) if (p.label == label) return p.value;
	return 0;
}

// ---- compact layout, four tooltips per skill block (Skorbis: "too much info at once") ----------
// Number = how the value is built; title = what happens on a hit. Entries share a line, joined by " · ", 3 per line.


// Joins entries with a grey " · ", at most perLine entries on a line; every line starts with a colour code.
static auto InlineLines(const std::vector<std::string>& entries, size_t perLine = 3) -> std::string {
	std::string out;
	for (size_t i = 0; i < entries.size(); ++i) {
		out += (i % perLine == 0) ? "\n" + CWhite : CGrey + " · ";
		out += entries[i];
	}
	return out;
}

static auto SignedValue(int value, const char* unit) -> std::string {
	return ValueColour(value) + (value >= 0 ? "+" : "") + Num(value) + unit;
}

// "Helmet +50%" (items gold) / "Blade Mastery +63%" (skills orange) / "Attributes 202%" (grey label).
static auto ItemEntries(const std::vector<Part>& parts, const char* unit, std::vector<std::string>& out) -> void {
	for (const Part& p : parts) out.push_back(CGold + p.label + " " + SignedValue(p.value, unit));
}
static auto SkillEntries(const std::vector<Part>& parts, const char* unit, std::vector<std::string>& out) -> void {
	for (const Part& p : parts) out.push_back(COrange + p.label + " " + SignedValue(p.value, unit));
}

static auto SumOf(const std::vector<Part>& a) -> int { return SumParts(a); }

// "Amulet" / "Amulet, Boots" - the slots of a part list, gold, comma-separated.
static auto SlotNamesOf(const std::vector<Part>& parts) -> std::string {
	std::string out;
	for (const Part& p : parts) out += (out.empty() ? CGold : CGrey + ", " + CGold) + p.label;
	return out;
}

struct ElementInfo { const char* name; int minStat, maxStat, lengthStat, perLevelMax, masteryStat, pierceStat; const std::string* colour; };
static const ElementInfo Elements[] = {
	{ "Fire", 48, 49, 0, 227, 329, 333, &CRed }, { "Lightning", 50, 51, 0, 228, 330, 334, &CYellow },
	{ "Cold", 54, 55, 56, 226, 331, 335, &CBlue }, { "Poison", 57, 58, 59, 229, 332, 336, &CGreen },
	{ "Magic", 52, 53, 0, 365, 357, 358, &COrange },
};

// poison length in frames. Venom sets skill_poison_override_length (stat 101, 10 frames) and that length wins over
// the items' poisonlength (59) - AssaLab Venom level 10: the window adds 205-225, before we showed "Poison 20-22/0.0s" and the
// missing 185-203 as "Other +86% / +104%".
static auto PoisonLength() -> int {
	std::int32_t length = 0;
	if (ReadPlayerStat(101, length) && length > 0) return length;
	length = 0;
	if (NativeStateActive(31) && NativeStateStat(31, 101, length) && length > 0) return length;  // Venom state "venomclaws"
	length = 0;
	(void)ReadPlayerStat(59, length);
	return length > 0 ? length : 1;
}

// "• Elemental: Lightning 1-30 · Cold 15-45" + a grey line for skill damage / enemy resistance when present.
static auto ElementLines() -> std::string {
	std::vector<std::string> damage;
	std::vector<std::string> extras;
	for (const ElementInfo& e : Elements) {
		std::int32_t min = 0, max = 0, length = 0, mastery = 0, pierce = 0;
		(void)ReadPlayerStat(e.minStat, min);
		(void)ReadPlayerStat(e.maxStat, max);
		if (e.lengthStat != 0) (void)ReadPlayerStat(e.lengthStat, length);
		(void)ReadPlayerStat(e.masteryStat, mastery);
		(void)ReadPlayerStat(e.pierceStat, pierce);
		if (min != 0 || max != 0) {
			const auto boost = [&](long long v) { return static_cast<int>(v * (100 + mastery) / 100); };
			std::string line;
			if (e.lengthStat == 59) {
				const int len = PoisonLength();  // poison: per frame x256 -> total over the length
				const long long lo = static_cast<long long>(min) * len / 256, hi = static_cast<long long>(max) * len / 256;
				line = *e.colour + "Poison " + Range(boost(lo), boost(hi)) + CGrey + "/" + Tenths(len * 10 / 25) + "s";
				if (mastery != 0) line += CGrey + " (" + Range(static_cast<int>(lo), static_cast<int>(hi)) + " " + SignedValue(mastery, "%") + CGrey + ")";
			} else {
				line = *e.colour + e.name + " " + Range(boost(min), boost(max));
				if (mastery != 0) line += CGrey + " (" + Range(min, max) + " " + SignedValue(mastery, "%") + CGrey + ")";
				// the part a damage aura adds to attacks (Holy Fire state 35, Holy Freeze 43, Holy Shock 46).
				const int auraState = e.minStat == 48 ? 35 : e.minStat == 54 ? 43 : e.minStat == 50 ? 46 : 0;
				const char* auraName = e.minStat == 48 ? "Holy Fire" : e.minStat == 54 ? "Holy Freeze" : "Holy Shock";
				std::int32_t aMin = 0, aMax = 0;
				if (auraState != 0 && NativeStateActive(auraState) && NativeStateStat(auraState, e.maxStat, aMax) && aMax > 0) {
					(void)NativeStateStat(auraState, e.minStat, aMin);
					line += CGrey + " (" + COrange + auraName + CGrey + " " + Range(aMin, aMax) + ")";
				}
			}
			damage.push_back(line);
		} else if (mastery != 0) {
			extras.push_back(CGrey + e.name + " skill damage " + SignedValue(mastery, "%"));
		}
		if (pierce != 0) extras.push_back(CGrey + "enemy " + e.name + " res " + CBlue + "-" + Num(pierce) + "%");
	}
	std::string out;
	if (!damage.empty()) {
		out += "\n" + CWhite + Bullet + "Elemental:";
		bool long_ = false;
		for (const std::string& d : damage) if (d.find(" (") != std::string::npos) long_ = true;
		out += InlineLines(damage, long_ ? 2 : 3);
	}
	if (!extras.empty()) out += InlineLines(extras, 2);
	return out;
}

struct AttackCheck { int shownMin, shownMax, baseMin, baseMax, pct, known, rest, ar, arFlat, arPct, arRest; std::string skill; };
static AttackCheck lastAttackCheck {};

static auto IsTwoHandedClass(const std::string& wclass) -> bool {
	return wclass == "2HS" || wclass == "2HT" || wclass == "STF" || wclass == "BOW" || wclass == "XBW";
}

// Everything both tooltips of a damage block need.
struct DamageBlock {
	bool valid = false;
	bool dual = false;
	std::string skill;
	int shownMin = 0, shownMax = 0, offMin = 0, offMax = 0;
	int level = 0;
	Hand hand, off;
	std::string otherHand;   // report "where" of the other weapon
	std::vector<Part> flatMin, flatMax;
	int baseMin = 0, baseMax = 0;
	bool smite = false;      // Smite uses the shield's "Smite Damage" (kicks too: boots' "Kick Damage"), no elemental in the window number
	// a mixed attack whose window shows ONE number (Fire Claws "12K-13K") has the skill's own element inside it -
	// skillMin/Max = that part (base x synergies x skill damage); roundedNumber = the window shortened the number (K / M),
	// then the physical part is predicted from the known bonuses instead of read from the number.
	int skillMin = 0, skillMax = 0;
	bool roundedNumber = false;
};

static auto ReadDamageBlock(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle side, const ClassInfo* cls, const Totals& totals) -> DamageBlock {
	DamageBlock b;
	const std::string single = ChildText(context, side, "AttackDamageStat");
	const std::string top    = ChildText(context, side, "AttackDamageStatTop");
	const std::string bottom = ChildText(context, side, "AttackDamageStatBottom");
	b.skill = SkillOfTitle(ChildText(context, side, "AttackDamageTitle"));
	b.dual = TwoNumbers(single, b.shownMin, b.shownMax) == 0 && TwoNumbers(top, b.shownMin, b.shownMax) > 0;
	if (b.dual) (void)TwoNumbers(bottom, b.offMin, b.offMax);
	if (b.shownMax <= 0) return b;
	std::int32_t level = 0;
	(void)ReadPlayerStat(12, level);
	b.level = level;
	const AttackSetup setup = BuildAttackSetup(totals, cls);
	const bool twoHanded = IsTwoHandedClass(setup.wclass);
	const bool rightWeapon = totals.rightCode != 0 && FindWeapon(totals.rightCode) != nullptr;
	b.hand = BuildHand(rightWeapon ? "equipped 4" : "equipped 5", twoHanded);
	b.otherHand = rightWeapon ? "equipped 5" : "equipped 4";
	if (b.dual) b.off = BuildHand(b.otherHand.c_str(), false);
	OtherFlatParts(twoHanded, b.level, b.flatMin, b.flatMax);
	b.baseMin = (b.hand.valid ? b.hand.weaponMin + b.hand.ownFlatMin : 1) + SumOf(b.flatMin);
	b.baseMax = (b.hand.valid ? b.hand.weaponMax + b.hand.ownFlatMax : 2) + SumOf(b.flatMax);
	b.valid = true;
	// Smite hits with the shield - its tooltip line "Smite Damage: 22 to 70" is the base (PalaTest Spirit 22-70 x 866% = 190-606,
	// the window number has no elemental part).
	// kicks (Dragon Talon, Dragon Tail, Dragon Flight) the same way with the boots' "Kick Damage" (Maxroll damage calculation:
	// "Base Weapon Damage for Assassin Kicks and smite are determined by the Boot and Shield").
	const std::string lowSkill = LowerCase(b.skill);
	const bool kick = lowSkill == "dragon talon" || lowSkill == "dragon tail" || lowSkill == "dragon flight";
	if (lowSkill == "smite" || kick) {
		for (const ItemReport& entry : lastReport) {
			int mn = 0, mx = 0;
			if (entry.where.find("equipped") == std::string::npos || !TooltipDamage(entry.tooltip, kick ? "Kick Damage: " : "Smite Damage: ", mn, mx)) continue;
			b.smite = true;
			b.hand.slot = SlotLabel(entry.where);
			b.hand.weaponMin = mn;
			b.hand.weaponMax = mx;
			b.hand.ownFlatMin = b.hand.ownFlatMax = 0;
			b.flatMin.clear();
			b.flatMax.clear();
			b.baseMin = mn;
			b.baseMax = mx;
			break;
		}
	}
	return b;
}

// the window's Attack Damage number INCLUDES the elemental damage (fire + lightning + cold + magic + poison total over
// its length). Verified BarbTest: 1361-2427 = physical 894-1901 + elemental 467-526 (Lightning 1-30, Cold 15-45, Poison 451).
static auto ElementalTotals(int& min, int& max) -> void {
	min = max = 0;
	for (const ElementInfo& e : Elements) {
		std::int32_t lo = 0, hi = 0;
		(void)ReadPlayerStat(e.minStat, lo);
		(void)ReadPlayerStat(e.maxStat, hi);
		if (e.lengthStat == 59) {
			const int len = PoisonLength();
			lo = lo * len / 256;
			hi = hi * len / 256;
		}
		// the window's number has the element's skill damage on the added damage (SorcTest: Lightning 4-148 x 6.62 =
		// 26-979, Fire 1-6 x 3.75; without it Obsession 142-170 looked like "Other +498%" max).
		std::int32_t mastery = 0;
		(void)ReadPlayerStat(e.masteryStat, mastery);
		if (mastery != 0) {
			lo = static_cast<std::int32_t>(static_cast<long long>(lo) * (100 + mastery) / 100);
			hi = static_cast<std::int32_t>(static_cast<long long>(hi) * (100 + mastery) / 100);
		}
		min += lo;
		max += hi;
	}
}

// Damage NUMBER: base damage, off-weapon increase, vs demons/undead, elemental, off-hand.
// Assassin kicks (PureDiablo kick formula, fits AssaTest exactly):
//   min = (Str + Dex - 20) / 4 x (100 + skill) / 100 + boot min x (100 + Str x 120 / 100 + skill + off-weapon % ) / 100, max with / 3.
//   AssaTest Str 177 Dex 118, Myrmidon Greaves 83-149: 68 x 3.35 + 83 x 5.47 = 682, 91 x 3.35 + 149 x 5.47 = 1121 (skill +235%).
static auto DescribeKickDamage(const DamageBlock& b) -> std::string {
	std::int32_t str = 0, dex = 0;
	(void)ReadPlayerStat(0, str);
	(void)ReadPlayerStat(2, dex);
	const int sd = str + dex - 20 > 0 ? str + dex - 20 : 0;
	const int pMin = sd / 4, pMax = sd / 3;
	const int attributes = str * 120 / 100;
	// The skill % (Dragon Talon kick damage, charge-ups, auras on both parts) from the window's maximum:
	// shown = pMax x (100 + X) / 100 + bootMax x (100 + attr + X) / 100  ->  X = (100 shown - 100 pMax - bootMax (100 + attr)) / (pMax + bootMax)
	const long long den = static_cast<long long>(pMax) + b.hand.weaponMax;
	const int skill = den > 0 ? static_cast<int>((100LL * b.shownMax - 100LL * pMax - static_cast<long long>(b.hand.weaponMax) * (100 + attributes)) / den) : 0;
	std::string text = CGold + "Attack Damage: " + CWhite + Range(b.shownMin, b.shownMax);
	text += "\n" + CWhite + Bullet + "Strength + Dexterity: " + Range(pMin, pMax) + CGrey + " ((" + Num(str) + " + " + Num(dex) + " - 20) / 4 and / 3)";
	text += "\n" + CWhite + Bullet + "Boots kick damage: " + Range(b.hand.weaponMin, b.hand.weaponMax) + CGrey + " x (100% + Strength x 1.2 "
		+ CWhite + Num(attributes) + "%" + CGrey + ")";
	text += "\n" + CWhite + Bullet + "Kick bonus on both: " + COrange + b.skill + " " + SignedValue(skill, "%") + CGrey + " (skill, charges, auras)";
	text += "\n" + CGrey + "No weapon damage, Enhanced Damage on the weapon or vs Demons / Undead";
	lastAttackCheck = { b.shownMin, b.shownMax, b.baseMin, b.baseMax, skill, attributes, 0, lastAttackCheck.ar, lastAttackCheck.arFlat,
		lastAttackCheck.arPct, lastAttackCheck.arRest, b.skill };
	return text;
}

static auto DescribeAttackDamage(const DamageBlock& b) -> std::string {
	if (b.smite && LowerCase(b.skill) != "smite") return DescribeKickDamage(b);
	std::string text = "\x01";  // header placeholder - filled at the end (the physical part can be predicted further down)
	int elemMin = 0, elemMax = 0;
	if (!b.smite) ElementalTotals(elemMin, elemMax);
	const int ownMin = b.shownMin - b.skillMin > 0 ? b.shownMin - b.skillMin : 0;
	const int ownMax = b.shownMax - b.skillMax > 0 ? b.shownMax - b.skillMax : 0;
	int physMin = ownMin - elemMin > 0 ? ownMin - elemMin : 0;
	int physMax = ownMax - elemMax > 0 ? ownMax - elemMax : 0;
	// "+N Damage" (stat 111 item_normaldamage, Grief +340-400) is added AFTER all % increases - the game's window
	// shows it that way (PalaLab Grief 400: Phase Blade 35-40 x 542% = 190-217, +400 = 589-616 physical). Taken out before
	// the % is read back, so it does not show up as "Other +1000%" / "Zeal +1042%".
	std::vector<Part> afterFlat;
	if (!b.smite) {
		for (const ItemReport& entry : lastReport) {
			if (std::strcmp(entry.status, "counted") != 0 || entry.runtimeId == 0) continue;
			std::int32_t v = 0;
			if (NativeItemStat(entry.runtimeId, 111, v) && v != 0) AddPart(afterFlat, SlotLabel(entry.where), v);
		}
	}
	const int afterSum = SumOf(afterFlat);
	if (afterSum != 0) {
		physMin = physMin - afterSum > 0 ? physMin - afterSum : 0;
		physMax = physMax - afterSum > 0 ? physMax - afterSum : 0;
	}
	// Base damage.
	text += "\n" + CWhite + Bullet + "Base damage: " + Range(b.baseMin, b.baseMax);
	std::vector<std::string> base;
	if (b.smite) base.push_back(CGold + b.hand.slot + CGrey + (LowerCase(b.skill) == "smite" ? " Smite damage " : " Kick damage ") + CWhite + Range(b.hand.weaponMin, b.hand.weaponMax));
	else base.push_back(CGrey + "Weapon " + CWhite + (b.hand.valid ? Range(b.hand.weaponMin, b.hand.weaponMax) : std::string("1-2")));
	if (b.hand.valid && (b.hand.ownFlatMin != 0 || b.hand.ownFlatMax != 0)) {
		base.push_back(CGold + b.hand.slot + " " + CBlue + "+" + Range(b.hand.ownFlatMin, b.hand.ownFlatMax));
	}
	{
		std::vector<std::string> labels;
		for (const Part& p : b.flatMin) if (std::find(labels.begin(), labels.end(), p.label) == labels.end()) labels.push_back(p.label);
		for (const Part& p : b.flatMax) if (std::find(labels.begin(), labels.end(), p.label) == labels.end()) labels.push_back(p.label);
		for (const std::string& label : labels) base.push_back(CGold + label + " " + CBlue + "+" + Range(PartValue(b.flatMin, label), PartValue(b.flatMax, label)));
	}
	text += InlineLines(base, 3);
	// Off-weapon increase (from the game's number; max is the more exact one). Min and max are read apart -
	// "+% Enhanced Maximum Damage" off the weapon (stat 17 without 18, and 219 per level) only raises the maximum
	// (SorcTest: min +146%, max +628%).
	int pct = b.baseMax > 0 ? static_cast<int>(((static_cast<long long>(physMax) + 1) * 100 - 1) / b.baseMax) - 100 : 0;  // game floors: highest % that still gives physMax
	int pctMin = b.baseMin > 0 ? static_cast<int>(((static_cast<long long>(physMin) + 1) * 100 - 1) / b.baseMin) - 100 : pct;
	// skills whose own "Damage %" multiplies the physical damage separately (skills.txt calc1, srvdofunc 122):
	// Hunger Param5 -75. DuduTest werewolf: 1-27 x 256% = 2-69, x 0.25 -> window physical 1-18 (was "Other -186%").
	// Multiple Shot (skills.txt SrcDam 96 = 75% of the weapon damage) the same way: x 0.75 -> -25 (AmaLab showed
	// "Other -150%"). VERIFIED AmaLab (Mist 49-342): the window floors base x 0.75 first (49 -> 36; 36 x 5.70 = 205) and does
	// NOT add the Guided Arrow synergy, although the game's skill tooltip says "87% Weapon Damage" (75 + 12).
	const std::string skillLower = LowerCase(b.skill);
	const int separate = skillLower == "hunger" ? -75 : skillLower == "multiple shot" ? -25 : 0;
	if (skillLower == "multiple shot" && !b.roundedNumber) {
		const long long srcMax = static_cast<long long>(b.baseMax) * 75 / 100, srcMin = static_cast<long long>(b.baseMin) * 75 / 100;
		if (srcMax > 0) pct = static_cast<int>(((static_cast<long long>(physMax) + 1) * 100 - 1) / srcMax) - 100;
		pctMin = srcMin > 0 ? static_cast<int>(((static_cast<long long>(physMin) + 1) * 100 - 1) / srcMin) - 100 : pct;
	} else if (separate != 0 && !(b.roundedNumber && b.skillMax > 0)) {
		const long long den = 100 + separate;
		if (b.baseMax > 0) pct = static_cast<int>(static_cast<long long>(physMax) * 10000 / den / b.baseMax) - 100;
		pctMin = b.baseMin > 0 ? static_cast<int>(static_cast<long long>(physMin) * 10000 / den / b.baseMin) - 100 : pct;
	}
	// Blade Fury (SrcDam 96, a missile). VERIFIED on AssaLab in town and outside town (Fanaticism): window =
	//   0.75 x weapon x (100 + off-weapon %) / 100 + the skill's own damage (42-45 at level 10 with synergies, NOT increased)
	//   + 0.75 x the elemental damage. Town 132.75 x 5.41 + 42 + 173.25 = 933, 177 x 5.41 + 45 + 387 = 1389; with Fanaticism
	//   x 6.85 = 1124-1644. Claw Mastery counts (it is in the 441%).
	int bladeMin = 0, bladeMax = 0;
	const bool bladeFury = skillLower == "blade fury" && !b.roundedNumber && b.baseMax > 0;
	if (bladeFury) {
		std::int32_t lvl = 0, hard = 0, t = 0, bs = 0, bsh = 0;
		(void)NativePlayerSkillLevel(266, lvl, hard);
		(void)NativePlayerSkillLevel(257, t, bs);   // Blade Sentinel
		(void)NativePlayerSkillLevel(277, t, bsh);  // Blade Shield
		static const int Ends[] = { 8, 16, 22, 28, 1000 };
		static const int Steps[] = { 3, 5, 8, 8, 8 };
		long long lo = 8, hi = 10;
		int from = 2;
		for (int i = 0; i < 5 && lvl >= from; ++i) {
			const int to = lvl < Ends[i] ? lvl : Ends[i];
			lo += static_cast<long long>(Steps[i]) * (to - from + 1);
			hi += static_cast<long long>(Steps[i]) * (to - from + 1);
			from = Ends[i] + 1;
		}
		const int syn = (bs + bsh) * 10;
		bladeMin = static_cast<int>(lo * (100 + syn) / 100);
		bladeMax = static_cast<int>(hi * (100 + syn) / 100);
		const long long qMax = 4LL * (b.shownMax + 1) - 4LL * bladeMax - 3LL * elemMax;  // quarters
		const long long qMin = 4LL * (b.shownMin + 1) - 4LL * bladeMin - 3LL * elemMin;
		pct = static_cast<int>((qMax * 100 - 1) / (3LL * b.baseMax)) - 100;
		pctMin = b.baseMin > 0 ? static_cast<int>((qMin * 100 - 1) / (3LL * b.baseMin)) - 100 : pct;
		const int sMin = elemMin * 3 / 4, sMax = elemMax * 3 / 4;
		physMin = b.shownMin - sMin;
		physMax = b.shownMax - sMax;
		elemMin = sMin;
		elemMax = sMax;
	}
	// One shown point is worth more % when the number was multiplied down (Hunger: 1 point = 4 x as much).
	const int tolerance = separate != 0 && b.baseMax > 0 ? 10000 / ((100 + separate) * b.baseMax) + 2 : 2;
	std::int32_t str = 0, dex = 0;
	(void)ReadPlayerStat(0, str);
	(void)ReadPlayerStat(2, dex);
	const int attributes = b.smite ? static_cast<int>(str) : b.hand.data != nullptr ? str * b.hand.data->strBonus / 100 + dex * b.hand.data->dexBonus / 100 : 0;
	std::vector<Part> items, maxOnly, minOnly;
	for (const ItemReport& entry : lastReport) {
		if (std::strcmp(entry.status, "counted") != 0 || entry.runtimeId == 0) continue;
		const std::string label = SlotLabel(entry.where);
		std::int32_t v = 0;
		if (NativeItemStat(entry.runtimeId, 25, v) && v != 0) AddPart(items, label, v);
		if (!(IsWeaponSlot(entry) && IsWeaponCode(entry.code))) {
			std::int32_t mx = 0, mn = 0, lv = 0;
			(void)NativeItemStat(entry.runtimeId, 17, mx);
			(void)NativeItemStat(entry.runtimeId, 18, mn);
			const int both = mx < mn ? mx : mn;
			if (both != 0) AddPart(items, label, both);
			if (mx - both != 0) AddPart(maxOnly, label, mx - both);
			if (mn - both != 0) AddPart(minOnly, label, mn - both);
			if (NativeItemStat(entry.runtimeId, 219, lv) && lv != 0) AddPart(maxOnly, label, static_cast<int>((static_cast<long long>(lv) * b.level) >> 3));
		}
	}
	std::vector<Part> skills = AttackStateParts(25, nullptr);
	// weapon masteries (Claw Mastery ...) belong to the weapon - not for Smite (shield) and kicks (boots).
	if (!b.smite) for (const Part& p : AttackStateParts(MasteryStat(343), b.hand.data)) skills.push_back(p);
	const int known = attributes + SumOf(items) + SumOf(skills);
	// shortened window number with the skill's element inside (Fire Claws "12K-13K"): the physical part cannot be read
	// back, so it is predicted from the known bonuses (no rest).
	if (b.roundedNumber && b.skillMax > 0) {
		pct = known + SumOf(maxOnly);
		pctMin = known + SumOf(minOnly);
		physMax = static_cast<int>(static_cast<long long>(b.baseMax) * (100 + pct) / 100);
		physMin = static_cast<int>(static_cast<long long>(b.baseMin) * (100 + pctMin) / 100);
	}
	const int rest = pct - known - SumOf(maxOnly);
	const int restMin = pctMin - known - SumOf(minOnly);
	// A small base minimum reads coarse (PalaTest Grief 3-92: one point = 33%) - split only past that step.
	const int minStep = b.baseMin > 0 ? (separate != 0 ? 10000 / ((100 + separate) * b.baseMin) : 100 / b.baseMin) + 2 : 0;
	const bool split = b.baseMin > 0 && (pctMin - pct > minStep || pct - pctMin > minStep);
	text += "\n" + CWhite + Bullet + "Off-weapon increase: " + CBlue + Num(split ? pctMin : pct) + "%";
	if (split) text += CWhite + " - " + CBlue + Num(pct) + "%" + CGrey + " (min - max)";
	std::vector<std::string> inc;
	if (attributes != 0) inc.push_back(CGrey + "Attributes " + CWhite + Num(attributes) + "%");
	ItemEntries(items, "%", inc);
	SkillEntries(skills, "%", inc);
	for (const Part& p : maxOnly) inc.push_back(CGold + p.label + " " + SignedValue(p.value, "%") + CGrey + " max");
	for (const Part& p : minOnly) inc.push_back(CGold + p.label + " " + SignedValue(p.value, "%") + CGrey + " min");
	const auto restLabel = [&](int value) { return b.skill != "Attack" && value > 0 ? COrange + b.skill : CGrey + std::string("Other"); };
	if (split && (restMin > tolerance || restMin < -tolerance) && restMin != rest) {
		if (rest > tolerance || rest < -tolerance) inc.push_back(restLabel(rest) + " " + SignedValue(rest, "%") + CGrey + " max");
		inc.push_back(restLabel(restMin) + " " + SignedValue(restMin, "%") + CGrey + " min");
	} else if (rest > tolerance || rest < -tolerance) {
		inc.push_back(restLabel(rest) + " " + SignedValue(rest, "%"));
	}
	text += InlineLines(inc, 3);
	if (afterSum != 0) {
		std::vector<std::string> after;
		for (const Part& p : afterFlat) after.push_back(CGold + p.label + " " + CBlue + SignedValue(p.value, ""));
		text += "\n" + CWhite + Bullet + "Added after the increase: " + CBlue + SignedValue(afterSum, "") + CGrey + " damage" + InlineLines(after, 3);
	}
	if (separate != 0 && skillLower == "multiple shot") {
		text += "\n" + CWhite + Bullet + COrange + b.skill + CWhite + ": " + CBlue + "75%" + CWhite + " of the weapon damage" + CGrey + " (each arrow)";
		text += "\n" + CGrey + "Guided Arrow's +12% per point is not in this number";
	} else if (separate != 0) {
		text += "\n" + CWhite + Bullet + COrange + b.skill + CWhite + ": " + SignedValue(separate, "%") + CGrey + " (multiplies the physical damage separately)";
	}
	if (bladeFury) {
		text += "\n" + CWhite + Bullet + COrange + b.skill + CWhite + ": " + CBlue + "75%" + CWhite + " of the weapon damage";
		text += "\n" + CGrey + "Added after the increase: its own " + CWhite + Range(bladeMin, bladeMax) + CGrey + " + elemental x 75%";
	}
	// Vengeance adds Fire, Cold and Lightning damage, each = base damage x its % (skill tooltip +550% each at level 41,
	// PalaTest 3-92: 3 x 506 = 1518 on the max side). The window counts them in, so they show up as "Vengeance +1650%".
	if (LowerCase(b.skill) == "vengeance" && rest > 0) {
		const int each = (rest + 1) / 3;
		const int vMin = static_cast<int>(static_cast<long long>(b.baseMin) * each / 100);
		const int vMax = static_cast<int>(static_cast<long long>(b.baseMax) * each / 100);
		const int physMax2 = static_cast<int>(static_cast<long long>(b.baseMax) * (100 + known) / 100);
		const int physMin2 = static_cast<int>(static_cast<long long>(b.baseMin) * (100 + known) / 100);
		text += "\n" + CWhite + Bullet + COrange + "Vengeance" + CWhite + ": " + CRed + "Fire" + CWhite + ", " + CBlue + "Cold" + CWhite + ", " + CYellow
			+ "Lightning" + CWhite + " each " + Range(vMin, vMax) + CGrey + " (base x " + Num(each) + "%)";
		text += "\n" + CGrey + "Physical alone " + CWhite + Range(physMin2, physMax2);
	}
	lastAttackCheck = { b.shownMin, b.shownMax, b.baseMin, b.baseMax, pct, known, rest, lastAttackCheck.ar, lastAttackCheck.arFlat,
		lastAttackCheck.arPct, lastAttackCheck.arRest, b.skill };
	// vs Demons / Undead - not for Smite and kicks (Maxroll damage calculation: "This does NOT apply to Kicks and smite").
	for (const auto& [stat, perLevel, label] : { std::tuple<int, int, const char*> { 121, 243, "vs Demons" }, { 122, 244, "vs Undead" } }) {
		if (b.smite) break;
		const std::vector<Part> parts = HandItemParts(stat, std::string(), perLevel, 3, b.level);
		if (!parts.empty()) text += "\n" + CWhite + Bullet + label + ": " + CBlue + Pct(SumOf(parts)) + CGrey + " (" + SlotNamesOf(parts) + CGrey + ")";
	}
	if (!b.smite) text += ElementLines();
	if (b.dual && b.offMax > 0) {
		text += "\n\n" + CGold + "Off-hand: " + CWhite + Range(b.offMin, b.offMax);
		if (b.off.valid) {
			text += CGrey + " (base " + Range(b.off.weaponMin + b.off.ownFlatMin + SumOf(b.flatMin), b.off.weaponMax + b.off.ownFlatMax + SumOf(b.flatMax)) + ")";
		}
	}
	physMin += afterSum;  // the header shows the whole physical part again
	physMax += afterSum;
	// when the window shortens the number (Fire Claws "12K-13K"), the header shows our own exact sum instead of
	// "12000-13000" (physical + elemental + the skill's part), with the window's short form in grey.
	std::string header = CGold + "Attack Damage: " + CWhite + Range(b.shownMin, b.shownMax);
	if (b.roundedNumber && b.skillMax > 0) {
		const int sumMin = physMin + elemMin + b.skillMin, sumMax = physMax + elemMax + b.skillMax;
		header = CGold + "Attack Damage: " + CWhite + Range(sumMin, sumMax) + CGrey + " (the window rounds it)";
	}
	if (b.skillMax > 0) {
		header += "\n" + CGrey + "Physical " + CWhite + Range(physMin, physMax);
		if (elemMax > 0) header += CGrey + " · Elemental " + CWhite + Range(elemMin, elemMax);
		header += CGrey + " · " + COrange + b.skill + " " + CWhite + Range(b.skillMin, b.skillMax);
		if (b.roundedNumber) header += "\n" + CGrey + "Physical part from the known bonuses";
	} else if (elemMax > 0) {
		header += "\n" + CGrey + "Physical " + CWhite + Range(physMin, physMax) + CGrey + " · Elemental " + CWhite + Range(elemMin, elemMax);
	}
	text.replace(0, 1, header);
	return text;
}

// Skills that never crit (Maxroll attack modifiers): Deadly Strike and mastery crit do nothing for them.
static auto SkillCannotCrit(const std::string& skill) -> bool {
	std::string s;
	for (char c : skill) if (c != ' ' && c != '.') s += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	for (const char* name : { "impale", "dragontalon", "dragontail", "dragonflight", "sacrifice", "smite" }) if (s == name) return true;
	return false;
}

// Difficulty from the resistance penalty: 0 Normal, 1 Nightmare, 2 Hell, -1 unknown.
static auto AttackDifficulty() -> int {
	return knownPenalty == 0 ? 0 : knownPenalty == -40 ? 1 : knownPenalty == -100 ? 2 : -1;
}

// Critical chance of one hand: 1 - (1 - Deadly Strike) x (1 - mastery crit).
static auto CriticalOf(const std::string& otherHand, const WeaponAttack* weapon, int level, std::vector<Part>& ds, std::vector<Part>& mastery) -> int {
	ds = HandItemParts(141, otherHand, 250, 3, level);
	mastery = AttackStateParts(MasteryStat(344), weapon);
	// Amazon Critical Strike (state 64, stat 337 passive_critical_strike): same roll as the mastery crit, any weapon.
	for (const Part& p : AttackStateParts(337, weapon)) mastery.push_back(p);
	int d = SumOf(ds);
	if (d > 100) d = 100;
	int m = SumOf(mastery);
	if (m > 100) m = 100;
	// round down like Maxroll (BarbLab DS 15 + Blade Mastery 31 = 41.35% -> 41, was 42).
	return (10000 - (100 - d) * (100 - m)) / 100;
}

static auto ChanceOf(int statId, int perLevel, const std::string& otherHand, int level, std::vector<Part>& parts) -> int {
	parts = HandItemParts(statId, otherHand, perLevel, 3, level);
	const int sum = SumOf(parts);
	return sum > 100 ? 100 : sum;
}

static auto OffHandNote(bool dual, int main, int off) -> std::string {
	if (!dual) return std::string();
	return off == main ? std::string() : CGrey + " (off-hand " + CBlue + Num(off) + "%" + CGrey + ")";
}

// After each kill (all kills, spells too) and Pierce (missile attacks) - shown in the Damage TITLE tooltip, the block spells keep (group 4).
static auto KillAndPierceLines(const WeaponAttack* weapon) -> std::string {
	std::string text;
	{
		std::vector<std::string> kill;
		for (const auto& [stat, label] : { std::pair<int, const char*> { 86, "Life" }, { 138, "Mana" } }) {
			const int sum = SumOf(HandItemParts(stat, std::string()));
			if (sum != 0) kill.push_back(CWhite + label + " " + CBlue + Plus(sum));
		}
		if (!kill.empty()) text += "\n" + CWhite + Bullet + "After each kill: " + kill[0] + (kill.size() > 1 ? CGrey + " · " + kill[1] : std::string());
	}
	{
		// Items (156) + Pierce / Throwing Mastery (166, from the passive's own list - not always in the unit total).
		const std::vector<Part> items = HandItemParts(156, std::string());
		const std::vector<Part> skills = AttackStateParts(166, weapon);
		std::int32_t total = 0;
		(void)ReadPlayerStat(166, total);
		const int fromSkills = SumOf(skills) > total ? SumOf(skills) : total;
		const int pierce = SumOf(items) + fromSkills;
		if (attackMissile && pierce > 0) {
			text += "\n" + CWhite + Bullet + "Pierce: " + CBlue + Num(pierce > 100 ? 100 : pierce) + "%";
			std::vector<std::string> sources;
			for (const Part& p : items) sources.push_back(CGold + p.label + CGrey + " " + Num(p.value));
			for (const Part& p : skills) sources.push_back(COrange + p.label + CGrey + " " + Num(p.value));
			text += InlineLines(sources, 4);
		}
	}
	return text;
}

// Damage TITLE: what happens on a hit - critical chance, Crushing Blow, Open Wounds, attack speed of the skill.
static auto DescribeAttackHit(const DamageBlock& b, const Totals& totals, const ClassInfo* cls) -> std::string {
	std::string text = CGold + "Attack: " + COrange + b.skill;
	const std::string offOther = b.otherHand == "equipped 5" ? "equipped 4" : "equipped 5";
	// Critical chance.
	std::vector<Part> ds, mastery, offDs, offMastery;
	const int crit = CriticalOf(b.otherHand, b.hand.data, b.level, ds, mastery);
	const int offCrit = b.dual && b.off.valid ? CriticalOf(offOther, b.off.data, b.level, offDs, offMastery) : crit;
	if ((crit > 0 || offCrit > 0) && SkillCannotCrit(b.skill)) {
		text += "\n" + CWhite + Bullet + "Critical chance: " + CBlue + "0%" + CGrey + " (" + COrange + b.skill + CGrey + " cannot deal critical hits)";
	} else if (crit > 0 || offCrit > 0) {
		text += "\n" + CWhite + Bullet + "Critical chance: " + CBlue + Num(crit) + "%" + OffHandNote(b.dual, crit, offCrit);
		std::vector<std::string> sources;
		for (const Part& p : ds) sources.push_back(CGold + p.label + CGrey + " " + Num(p.value));
		for (const Part& p : mastery) sources.push_back(COrange + p.label + CGrey + " " + Num(p.value));
		text += InlineLines(sources, 4);
	}
	// Crushing Blow / Open Wounds.
	for (const auto& [stat, perLevel, label] : { std::tuple<int, int, const char*> { 136, 247, "Crushing Blow" }, { 135, 248, "Open Wounds" } }) {
		std::vector<Part> parts, offParts;
		const int main = ChanceOf(stat, perLevel, b.otherHand, b.level, parts);
		const int off = b.dual && b.off.valid ? ChanceOf(stat, perLevel, offOther, b.level, offParts) : main;
		if (main == 0 && off == 0) continue;
		text += "\n" + CWhite + Bullet + label + ": " + CBlue + Num(main) + "%" + OffHandNote(b.dual, main, off);
		if (stat == 136) {
			// Share of the remaining life: monsters · bosses and Super Uniques · players and mercs (ranged half).
			text += "\n" + CGrey + "Life taken " + CWhite + (attackMissile ? "1/8" : "1/4") + CGrey + " · bosses " + CWhite + (attackMissile ? "1/16" : "1/8")
				+ CGrey + " · players " + CWhite + (attackMissile ? "1/20" : "1/10");
		}
	}
	text += KillAndPierceLines(b.hand.data);
	// Attack speed of the selected skill.
	const int total = TotalAttackSpeed(totals, cls);
	const AttackSetup setup = BuildAttackSetup(totals, cls);
	std::string speed = "\n" + CWhite + Bullet + "Attack speed: " + CBlue + Num(total) + "%";
	// skills with their own animation (skill_frames.inc); "normal" = they use the standard attack.
	const std::string special = HasOwnAnimation(b.skill) || DruidForm(cls) != 0 ? SpecialAttackLines(b.skill, setup, totals, cls) : std::string("normal");
	if (special.empty()) {
		text += speed + "\n" + CGrey + "Frames for " + b.skill + " are not known yet";
	} else if (special != "normal") {
		text += speed + special;
	} else if (setup.valid && setup.dual) {
		const int other = totals.attackSpeed - totals.rightWeaponIas;
		const int sum = DualFrames(setup, totals, other, nullptr, nullptr);
		text += speed + CWhite + ", " + FormatHalf(sum) + " frames";
		for (int test = other + 1; test <= other + 400; ++test) {
			const int value = DualFrames(setup, totals, test, nullptr, nullptr);
			if (value < sum) { text += "\n" + CGrey + FormatHalf(value) + " frames at " + Num(test - other) + "% more item IAS"; break; }
		}
	} else if (setup.valid) {
		const int ias = totals.attackSpeed;
		text += speed + CWhite + ", " + Num(Frames(setup.fpd, setup.start, setup.animSpeed, setup.wsm, ias)) + " frames";
		const int next = NextSingle(setup.fpd, setup.start, setup.animSpeed, setup.wsm, ias);
		text += "\n" + CGrey + (next >= 0
			? Num(Frames(setup.fpd, setup.start, setup.animSpeed, setup.wsm, next)) + " frames at " + Num(next - ias) + "% more item IAS"
			: std::string("Fastest standard attack reached"));
	} else {
		text += speed;
	}
	return text;
}

// Everything both tooltips of a rating block need.
struct RatingBlock {
	bool valid = false;
	int ar = 0, level = 0;
	std::string skill, otherHand;
	Hand hand;
};

static auto ReadRatingBlock(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle side, const Totals& totals) -> RatingBlock {
	RatingBlock r;
	int unused = 0;
	if (TwoNumbers(ChildText(context, side, "AttackRatingStat"), r.ar, unused) == 0
		&& TwoNumbers(ChildText(context, side, "AttackRatingStatTop"), r.ar, unused) == 0) return r;
	if (r.ar <= 0) return r;
	r.skill = SkillOfTitle(ChildText(context, side, "AttackDamageTitle"));
	std::int32_t level = 0;
	(void)ReadPlayerStat(12, level);
	r.level = level;
	const bool rightWeapon = totals.rightCode != 0 && FindWeapon(totals.rightCode) != nullptr;
	r.otherHand = rightWeapon ? "equipped 5" : "equipped 4";
	r.hand = BuildHand(rightWeapon ? "equipped 4" : "equipped 5", false);
	r.valid = true;
	return r;
}

// Rating NUMBER: chance to hit, base accuracy, AR %, vs demons/undead, target defense.
static auto DescribeAttackRating(const RatingBlock& r, const ClassInfo* cls) -> std::string {
	std::int32_t dex = 0;
	(void)ReadPlayerStat(2, dex);
	const char* const anim = cls != nullptr ? cls->animCode : "";
	struct ToHit { const char* code; int factor; };
	static constexpr ToHit Factors[] = { { "AM", 5 }, { "SO", -15 }, { "NE", -10 }, { "PA", 20 }, { "BA", 20 }, { "DZ", 5 }, { "AI", 15 }, { "WK", 5 } };
	int factor = 0;
	for (const ToHit& t : Factors) if (std::strcmp(t.code, anim) == 0) factor = t.factor;
	const int startDex = cls != nullptr ? StartValue(cls, 2) : 0;
	const int baseValue = startDex * 5 - 35 + factor;
	const int fromAttr = (dex - startDex) * 5;
	const std::vector<Part> itemFlat = HandItemParts(19, r.otherHand, 224, 1, r.level);
	const int flat = baseValue + fromAttr + SumOf(itemFlat);
	const int pct = flat > 0 ? static_cast<int>(((static_cast<long long>(r.ar) + 1) * 100 - 1) / flat) - 100 : 0;  // game floors
	const std::vector<Part> itemPct = HandItemParts(119, r.otherHand, 225, 1, r.level);
	std::vector<Part> skills = AttackStateParts(119, nullptr);
	for (const Part& p : AttackStateParts(MasteryStat(342), r.hand.data)) skills.push_back(p);
	const int rest = pct - SumOf(itemPct) - SumOf(skills);

	std::string text = CGold + "Attack Rating: " + CWhite + Num(r.ar);
	const int difficulty = knownPenalty == 0 ? 0 : knownPenalty == -40 ? 1 : knownPenalty == -100 ? 2 : -1;
	if (difficulty >= 0 && r.level >= 1 && r.level <= 99) {
		static const char* const Names[] = { "Normal", "Nightmare", "Hell" };
		int defense = MonsterDefense[difficulty][r.level - 1];
		const int reduce = SumOf(HandItemParts(116, r.otherHand));
		if (reduce != 0) defense = defense * (100 - (reduce < 0 ? -reduce : reduce)) / 100;
		int chance = 100 * r.ar / (r.ar + (defense > 0 ? defense : 0));
		if (chance < 5) chance = 5;
		if (chance > 95) chance = 95;
		text += "\n" + CWhite + Bullet + "Chance to hit a level " + Num(r.level) + " monster (" + Names[difficulty] + "): " + CBlue + Num(chance) + "%"
			+ (penaltyConfirmed ? std::string() : CGrey + " (last game)");
	}
	text += "\n" + CWhite + Bullet + "Base accuracy: " + Num(flat);
	std::vector<std::string> base { CGrey + "Base value " + CWhite + Num(baseValue), CGrey + "Attributes " + CWhite + Num(fromAttr) };
	text += InlineLines(base, 3);
	std::vector<std::string> flatItems;
	ItemEntries(itemFlat, "", flatItems);
	text += InlineLines(flatItems, 3);
	text += "\n" + CWhite + Bullet + "Increased by: " + SignedValue(pct, "%");
	std::vector<std::string> inc;
	ItemEntries(itemPct, "%", inc);
	SkillEntries(skills, "%", inc);
	if (rest > 2 || rest < -2) inc.push_back((r.skill != "Attack" && rest > 0 ? COrange + r.skill : CGrey + std::string("Other")) + " " + SignedValue(rest, "%"));
	text += InlineLines(inc, 3);
	lastAttackCheck.ar = r.ar; lastAttackCheck.arFlat = flat; lastAttackCheck.arPct = pct; lastAttackCheck.arRest = rest;
	for (const auto& [stat, perLevel, label] : { std::tuple<int, int, const char*> { 123, 245, "vs Demons" }, { 124, 246, "vs Undead" } }) {
		const std::vector<Part> parts = HandItemParts(stat, std::string(), perLevel, 1, r.level);
		if (!parts.empty()) text += "\n" + CWhite + Bullet + label + ": " + CBlue + Plus(SumOf(parts)) + CGrey + " (" + SlotNamesOf(parts) + CGrey + ")";
	}
	const std::vector<Part> ignore = HandItemParts(115, r.otherHand);
	if (!ignore.empty()) text += "\n" + CWhite + Bullet + "Ignores Target Defense" + CGrey + " (normal monsters, " + SlotNamesOf(ignore) + CGrey + ")";
	const std::vector<Part> reduce = HandItemParts(116, r.otherHand);
	if (!reduce.empty()) {
		const int v = SumOf(reduce);
		text += "\n" + CWhite + Bullet + "Target Defense " + CBlue + "-" + Num(v < 0 ? -v : v) + "%" + CGrey + " (" + SlotNamesOf(reduce) + CGrey + ")"
			+ "\n" + CGrey + "Half as strong vs bosses, Super Uniques, players and mercs";
	}
	return text;
}

// Rating TITLE: on hit - steal, after kill, range, pierce, effects, chance to cast.
static auto DescribeOnHit(const RatingBlock& r) -> std::string {
	std::string text = CGold + "On hit";
	size_t empty = text.size();
	{
		std::vector<std::string> steal;
		std::vector<int> stealValues;
		for (const auto& [stat, label] : { std::pair<int, const char*> { 60, "Life Steal" }, { 62, "Mana Steal" } }) {
			std::int32_t total = 0;
			(void)ReadPlayerStat(stat, total);
			if (total != 0) steal.push_back(CWhite + label + " " + CBlue + Num(total) + "%");
			if (total != 0) stealValues.push_back(total);
		}
		if (!steal.empty()) text += "\n" + CWhite + Bullet + steal[0] + (steal.size() > 1 ? CGrey + " · " + steal[1] : std::string());
		const int difficulty = AttackDifficulty();
		if (!steal.empty() && difficulty > 0) {
			// Nightmare returns 1/2, Hell 1/3 of the stolen amount; under 1% does nothing.
			std::string line = "\n" + CGrey + (difficulty == 1 ? "In Nightmare: " : "In Hell: ");
			for (size_t i = 0; i < stealValues.size(); ++i) {
				const int tenths = stealValues[i] * 10 / (difficulty + 1);
				const std::string value = tenths < 10 ? std::string("0") : Num(tenths / 10) + (tenths % 10 != 0 ? "." + Num(tenths % 10) : std::string());
				line += (i > 0 ? CGrey + " · " : std::string()) + CBlue + value + "%";
			}
			text += line + (penaltyConfirmed ? std::string() : CGrey + " (last game)");
		}
	}
	if (r.hand.data != nullptr && r.hand.data->rangeAdder > 0) text += "\n" + CWhite + Bullet + "Range: " + CBlue + "+" + Num(r.hand.data->rangeAdder);
	{
		std::vector<std::string> effects;
		struct Effect { int stat; const char* label; bool pct; };
		static constexpr Effect Effects[] = {
			{ 117, "Prevent Monster Heal", false }, { 81, "Knockback", false }, { 150, "Slows Target", true },
			{ 134, "Freezes Target", false }, { 113, "Blinds Target", false }, { 112, "Monster Flees", true },
		};
		for (const Effect& e : Effects) {
			const std::vector<Part> parts = HandItemParts(e.stat, r.otherHand);
			if (parts.empty()) continue;
			std::string chance;
			if (e.stat == 134 || e.stat == 113) {
				// Melee 30 + 5 x (4 x sum + level difference); ranged a third. Shown vs a monster of your level.
				int c = 30 + 20 * SumOf(parts);
				if (attackMissile) c /= 3;
				chance = " " + CBlue + Num(c > 100 ? 100 : c) + "%";
			}
			effects.push_back(CWhite + e.label + (e.pct ? " " + CBlue + Num(SumOf(parts)) + "%" : chance));
		}
		if (!effects.empty()) {
			text += "\n" + CWhite + Bullet + "Effects:";
			text += InlineLines(effects, 3);
			if (!HandItemParts(134, r.otherHand).empty() || !HandItemParts(113, r.otherHand).empty())
				text += "\n" + CGrey + "Freeze/Blind chance vs a monster of your level";
		}
	}
	{
		std::vector<std::string> casts;
		ChanceToCastEntries(casts, false);
		if (!casts.empty()) {
			text += "\n" + CWhite + Bullet + "Chance to cast:";
			text += InlineLines(casts, 1);
			bool onAttack = false, onStriking = false;
			for (const std::string& c : casts) { onAttack |= c.find("on Attack") != std::string::npos; onStriking |= c.find("on Striking") != std::string::npos; }
			if (onAttack) text += "\n" + CGrey + "on Attack: every melee swing, even a miss";
			if (onStriking) text += "\n" + CGrey + "on Striking: only hits that land";
		}
	}
	if (text.size() == empty) text += "\n" + CGrey + "Nothing extra on hit";
	return text;
}

// "skbp" line: the numbers behind the last Attack Damage / Attack Rating tooltip.
static auto AttackCheckLine() -> std::string {
	const AttackCheck& c = lastAttackCheck;
	char line[300] {};
	std::snprintf(line, sizeof(line), "skbp attack (%s): shown %d-%d | base %d-%d | off-weapon %d%% (known %d, rest %d) | AR %d = flat %d x (100 + %d%%), rest %d",
		c.skill.c_str(), c.shownMin, c.shownMax, c.baseMin, c.baseMax, c.pct, c.known, c.rest, c.ar, c.arFlat, c.arPct, c.arRest);
	return line;
}
