// ---- spell and aura tooltips ----------------------------------------------------------
// Included by stat_tooltips.cpp right after attack_tooltips.inc (uses its helpers).
//   Spell (cast animation + element):  Damage NUMBER = base at the skill level, synergies, skill damage %, rest;
//                                      Damage TITLE  = element, per kill, no crits, cast speed + next breakpoint.
//                                      The empty rating box gets no tooltip (Skorbis 2026-11-21).
//   Mixed attack (Charged Strike, Plague Javelin, Fists of Fire ...): the window shows two lines - physical (attack
//                                      maths) and the skill's own element (spell maths, added under the attack tooltip).
//   Aura: title tooltip with the level and its sources + what the aura does at that level.
// Level-based values: vanilla skills.txt (generated once into spell_data.inc). Skill levels: the game (native).

struct SpellData {
	int id, classId, tab;
	const char* title;   // "str alt" - what the Character window shows ("B. Hammer")
	const char* name;
	int element;         // 1 fire, 2 lightning, 3 cold, 4 poison, 5 magic, 0 none
	int hitShift;
	int eMin, eMinLev[5], eMax, eMaxLev[5];
	int eLen, eLenLev[3];
	int kind, aura, missile;  // kind: 1 cast, 2 cast sequence, 3 trap, 4 channel / other sequence, 0 attack; aura: 1 aura, 2 buff, 3 curse
	struct { int id, pct; } synergies[6];
	int pMin, pMinLev[5], pMax, pMaxLev[5];   // physical part of an elemental spell (Volcano), same HitShift
	struct { int id, pct; } pSynergies[2];
	int sElement, sHitShift, sMin, sMinLev[5], sMax, sMaxLev[5];   // the window's second line (sub missile, Flame Wave)
	struct { int id, pct; } sSynergies[3];
};
static constexpr SpellData Spells[] = {
#include "spell_data.inc"
};
struct AuraStat { int skillId, statId; const char* label; int values[60]; };
static constexpr AuraStat AuraStats[] = {
#include "aura_data.inc"
};
struct SkillName { int id; const char* name; };
static constexpr SkillName SkillNames[] = {
#include "skill_names.inc"
};

static auto FindSpell(const std::string& title) -> const SpellData* {
	const std::string want = LowerCase(title);
	for (const SpellData& s : Spells) {
		if (LowerCase(s.title) == want || LowerCase(s.name) == want) return &s;
	}
	return nullptr;
}

static auto SkillNameOf(int id) -> std::string {
	for (const SkillName& s : SkillNames) if (s.id == id) return s.name;
	return "Skill " + Num(id);
}

// Element by index: name, colour, item skill damage stat, enemy resistance stat (same stats as ElementLines).
static auto SpellElement(int element) -> const ElementInfo* {
	static const int Order[] = { -1, 0, 1, 2, 3, 4 };  // Elements[]: Fire, Lightning, Cold, Poison, Magic
	return element >= 1 && element <= 5 ? &Elements[Order[element]] : nullptr;
}

// " Fire" in the element colour; physical spells (element 6) " Physical".
static auto ElementSuffix(const SpellData& s, const ElementInfo* e) -> std::string {
	if (e != nullptr) return " " + *e->colour + e->name;
	return s.element == 6 ? " " + CWhite + "Physical" : std::string();
}

// EMin/EMax at a skill level: levels 2-8 add step 1, 9-16 step 2, 17-22 step 3, 23-28 step 4, 29+ step 5.
static auto LevelValue(int base, const int (&steps)[5], int level) -> long long {
	static const int Ends[] = { 8, 16, 22, 28, 1000 };
	long long value = base;
	int from = 2;
	for (int i = 0; i < 5 && level >= from; ++i) {
		const int to = level < Ends[i] ? level : Ends[i];
		value += static_cast<long long>(steps[i]) * (to - from + 1);
		from = Ends[i] + 1;
	}
	return value;
}

// Poison length in frames: ELen + steps at levels 2-8, 9-16, 17+.
static auto PoisonFrames(const SpellData& s, int level) -> int {
	static const int Ends[] = { 8, 16, 1000 };
	int frames = s.eLen, from = 2;
	for (int i = 0; i < 3 && level >= from; ++i) {
		const int to = level < Ends[i] ? level : Ends[i];
		frames += s.eLenLev[i] * (to - from + 1);
		from = Ends[i] + 1;
	}
	return frames;
}

static auto SpellPerSecond(const SpellData& s) -> bool { return s.element != 4 && s.element != 6 && s.hitShift <= 4 && !s.aura; }

// Damage of the skill at a level before any % bonus, as the game shows it (HitShift applied; poison = total over its length).
static auto SpellBase(const SpellData& s, int level, int& min, int& max, int& frames) -> void {
	const long long lo = LevelValue(s.eMin, s.eMinLev, level) << s.hitShift;
	const long long hi = LevelValue(s.eMax, s.eMaxLev, level) << s.hitShift;
	frames = 0;
	if (s.element == 4) {
		frames = PoisonFrames(s, level);
		min = static_cast<int>(lo * frames / 256);
		max = static_cast<int>(hi * frames / 256);
	} else if (SpellPerSecond(s)) {
		// burning damage (HitShift 4 or less: Fire Wall, Blaze, Inferno, Arctic Blast, Firestorm) - the window shows it per
		// second; burning ground counts x 75 per frame (see below).
		// Channelled ones (kind 4: Inferno, Arctic Blast) count 12 hits a second: SorcTest Inferno level 36 946 x 12 / 25 = 454
		// x 4.20 x 3.75 = 7158 (max 7577) - exact.
		// Burning ground (Fire Wall, Blaze, Firestorm) shows per-frame damage x 75 (SorcTest Fire Wall level 36 953 x 3 x 7.50 =
		// 21442 "21K", Blaze 389 x 3 x 8.25 "9628"; DuduTest Firestorm 189 x 3 x 10.2 = 5785).
		const int flames = s.kind == 4 ? 1 : 3;
		const int perSecond = s.kind == 4 ? 12 : 25;
		min = static_cast<int>(lo * perSecond * flames / 256);
		max = static_cast<int>(hi * perSecond * flames / 256);
	} else {
		min = static_cast<int>(lo / 256);
		max = static_cast<int>(hi / 256);
	}
}

// the skill's own element damage as the window counts it: base x (100 + synergies) x (100 + element skill damage %).
// Used when a mixed attack's window number holds physical + the skill's element in ONE number (DuduTest Fire Claws "12K-13K").
static auto SkillElementDamage(const SpellData& s, int& min, int& max) -> bool {
	min = max = 0;
	std::int32_t level = 0, hard = 0;
	if (!NativePlayerSkillLevel(s.id, level, hard) || level <= 0) return false;
	int baseMin = 0, baseMax = 0, frames = 0;
	SpellBase(s, level, baseMin, baseMax, frames);
	int syn = 0;
	for (const auto& sy : s.synergies) {
		std::int32_t t = 0, bl = 0;
		if (sy.id != 0 && NativePlayerSkillLevel(sy.id, t, bl) && bl > 0) syn += bl * sy.pct;
	}
	std::int32_t m = 0;
	const ElementInfo* el = SpellElement(s.element);
	if (el != nullptr) (void)ReadPlayerStat(el->masteryStat, m);
	min = static_cast<int>(static_cast<long long>(baseMin) * (100 + syn) / 100 * (100 + m) / 100);
	max = static_cast<int>(static_cast<long long>(baseMax) * (100 + syn) / 100 * (100 + m) / 100);
	return max > 0;
}

static int spellShownRounding = 0, spellRoundMin = 0, spellRoundMax = 0;  // the window shows "12K-13K": the number is our own, from base x multipliers

// "Base (level 30): 326-330", synergies, skill damage %, the rest - for the skill's own elemental line.
// damage auras - the window's maximum is the "range scaling" maximum (Param6 100% -> x2 next to you); maxScale undoes it.
// Holy Fire level 38 PalaTest: 99-120 x 7.20 (Resist Fire 20 x 21 + Salvation 20 x 10) = 716-864, window 716-1728.
static auto SpellDamageSection(const SpellData& s, int shownMin, int shownMax, bool spellHeader, int maxScale = 100) -> std::string {
	int headerMax = shownMax;
	if (maxScale != 100) shownMax = static_cast<int>(static_cast<long long>(shownMax) * 100 / maxScale);
	const ElementInfo* e = SpellElement(s.element);
	std::string text;
	std::int32_t level = 0, hard = 0;
	if (!NativePlayerSkillLevel(s.id, level, hard) || level <= 0) {
		return "\n" + CGrey + "Skill level not readable";
	}
	int baseMin = 0, baseMax = 0, frames = 0;
	SpellBase(s, level, baseMin, baseMax, frames);
	// physical part (Volcano rocks): base x (100 + physical synergies), no skill damage %. DuduTest Volcano level 42:
	// 278-280 x 4.20 (Molten Boulder 20 x 16%) = 1167-1176 + fire 292-322 x 5.80 = 2860-3043 = the window.
	int physMin = 0, physMax = 0, physSyn = 0;
	std::vector<std::string> physSynText;
	if (s.pMax > 0) {
		for (const auto& sy : s.pSynergies) {
			std::int32_t t = 0, bl = 0;
			if (sy.id == 0 || !NativePlayerSkillLevel(sy.id, t, bl) || bl <= 0) continue;
			physSyn += bl * sy.pct;
			physSynText.push_back(COrange + SkillNameOf(sy.id) + CGrey + " " + Num(bl) + " x " + Num(sy.pct) + "%");
		}
		const long long lo = LevelValue(s.pMin, s.pMinLev, level) << s.hitShift;
		const long long hi = LevelValue(s.pMax, s.pMaxLev, level) << s.hitShift;
		physMin = static_cast<int>(lo / 256 * (100 + physSyn) / 100);
		physMax = static_cast<int>(hi / 256 * (100 + physSyn) / 100);
	}
	// rounded window number (SorcTest Fire Ball "12K-13K"): show base x synergies x skill damage [x Concentration].
	bool rounded = false;
	if (spellShownRounding > 0 && spellHeader) {
		int syn = 0;
		for (const auto& sy : s.synergies) {
			std::int32_t t = 0, bl = 0;
			if (sy.id != 0 && NativePlayerSkillLevel(sy.id, t, bl) && bl > 0) syn += bl * sy.pct;
		}
		std::int32_t m = 0;
		const ElementInfo* el = SpellElement(s.element);
		if (el != nullptr) (void)ReadPlayerStat(el->masteryStat, m);
		int conc = 0;
		if (s.id == 112 && NativeStateActive(42)) {
			std::int32_t raw = 0;
			if (NativeStateStat(42, 25, raw)) conc = ((raw > 0xFFFF || raw < -0xFFFF) ? (raw >> 16) : raw) * 4 / 8;
		}
		const auto calc = [&](int base) {
			return static_cast<int>(static_cast<long long>(base) * (100 + syn) / 100 * (100 + m) / 100 * (100 + conc) / 100);
		};
		const int cMin = calc(baseMin) + physMin, cMax = calc(baseMax) + physMax;
		// Only the shortened numbers are replaced (SorcTest Lightning "6-34K": the 6 is exact, 34K = 876 x 5.80 x 6.62).
		const auto fits = [](int calcValue, int shown, int unit) { const int slack = unit / 2 + unit / 10; return unit == 0 || (calcValue - shown <= slack && shown - calcValue <= slack); };
		if (fits(cMin, shownMin, spellRoundMin) && fits(cMax, shownMax, spellRoundMax)) {
			if (spellRoundMin > 0) shownMin = cMin;
			if (spellRoundMax > 0) { shownMax = cMax; headerMax = static_cast<int>(static_cast<long long>(cMax) * maxScale / 100); }
			rounded = true;
		}
	}
	if (spellHeader) {
		text = CGold + s.name + ": " + CWhite + Range(shownMin, headerMax) + ElementSuffix(s, e);
	} else {
		text = "\n\n" + CGold + "Skill damage: " + CWhite + Range(shownMin, headerMax) + ElementSuffix(s, e);
	}
	if (frames > 0) text += CGrey + " over " + Tenths(frames * 10 / 25) + "s";
	else if (SpellPerSecond(s)) text += CGrey + " per second";
	if (physMax > 0) {
		text += "\n" + CGrey + "Physical " + CWhite + Range(physMin, physMax) + CGrey + " · " + (e != nullptr ? *e->colour + e->name : std::string("Element"))
			+ " " + CWhite + Range(shownMin - physMin, shownMax - physMax);
		std::int32_t lv = level;
		const long long lo = LevelValue(s.pMin, s.pMinLev, lv) << s.hitShift, hi = LevelValue(s.pMax, s.pMaxLev, lv) << s.hitShift;
		text += "\n" + CWhite + Bullet + "Physical base: " + Range(static_cast<int>(lo / 256), static_cast<int>(hi / 256)) + CGrey + " x " + SignedValue(physSyn, "%");
		if (!physSynText.empty()) text += InlineLines(physSynText, 2);
		shownMin = shownMin - physMin > 0 ? shownMin - physMin : 0;
		shownMax = shownMax - physMax > 0 ? shownMax - physMax : 0;
	}
	text += "\n" + CWhite + Bullet + "Base (level " + Num(level) + "): " + Range(baseMin, baseMax);
	// Synergies: hard points (blvl) x % per level.
	std::vector<std::string> syn;
	int synergy = 0;
	for (const auto& sy : s.synergies) {
		if (sy.id == 0) continue;
		std::int32_t total = 0, blvl = 0;
		if (!NativePlayerSkillLevel(sy.id, total, blvl) || blvl <= 0) continue;
		synergy += blvl * sy.pct;
		syn.push_back(COrange + SkillNameOf(sy.id) + CGrey + " " + Num(blvl) + " x " + Num(sy.pct) + "%");
	}
	// The game multiplies separately: base x (100 + synergies) x (100 + skill damage %) [x (100 + half of Concentration) for
	// Blessed Hammer, its Param1 = 4/8]. VERIFIED AmaTest: Charged Strike 814 x 9.40 x 1.15 = 8799, Lightning Fury 1510 x 1.80 x 1.15
	// = 3125 (tested: adding the skill damage to the synergies left a false "Other").
	const int pct = baseMax > 0 ? static_cast<int>(((static_cast<long long>(shownMax) + 1) * 100 - 1) / baseMax) - 100 : 0;
	text += "\n" + CWhite + Bullet + "Increased by: " + SignedValue(pct, "%");
	int mastery = 0;
	std::vector<Part> items;
	if (e != nullptr) {
		items = HandItemParts(e->masteryStat, std::string());
		std::int32_t total = 0;
		(void)ReadPlayerStat(e->masteryStat, total);
		mastery = total;
	}
	int concentration = 0;
	if (s.id == 112 && NativeStateActive(42)) {
		std::int32_t raw = 0;
		if (NativeStateStat(42, 25, raw)) concentration = ((raw > 0xFFFF || raw < -0xFFFF) ? (raw >> 16) : raw) * 4 / 8;
	}
	const double divisor = static_cast<double>(baseMax) * (100.0 + mastery) / 100.0 * (100.0 + concentration) / 100.0;
	const int additive = divisor > 0 ? static_cast<int>(static_cast<double>(shownMax) * 100.0 / divisor + 0.5) - 100 : 0;
	const int rest = additive - synergy;
	std::vector<std::string> inc;
	inc.push_back(CGrey + "Synergies " + CWhite + Num(synergy) + "%");
	if (!rounded && (rest > 2 || rest < -2)) inc.push_back(CGrey + "Other " + SignedValue(rest, "%"));
	text += InlineLines(inc, 3);
	if (!syn.empty()) text += InlineLines(syn, 2);
	if (mastery != 0 && e != nullptr) {
		text += "\n" + CWhite + Bullet + e->name + " skill damage: " + SignedValue(mastery, "%") + CGrey + " (multiplies separately)";
		std::vector<std::string> src;
		ItemEntries(items, "%", src);
		if (mastery - SumOf(items) != 0) src.push_back(CGrey + "Skills " + SignedValue(mastery - SumOf(items), "%"));
		text += InlineLines(src, 3);
	}
	if (concentration != 0) {
		text += "\n" + CWhite + Bullet + COrange + "Concentration" + CWhite + ": " + SignedValue(concentration, "%") + CGrey + " (half its damage, multiplies separately)";
	}
	const int known = synergy;
	// Enemy resistance from items.
	if (e != nullptr) {
		// the player's total (items + masteries like Cold Mastery), items named, the rest "Skills" (SorcTest Cold -190%).
		const std::vector<Part> pierce = HandItemParts(e->pierceStat, std::string());
		std::int32_t totalPierce = 0;
		(void)ReadPlayerStat(e->pierceStat, totalPierce);
		if (totalPierce == 0) totalPierce = SumOf(pierce);
		if (totalPierce != 0) {
			std::vector<std::string> src;
			for (const Part& p : pierce) src.push_back(CGold + p.label + " " + CBlue + "-" + Num(p.value) + "%");
			if (totalPierce - SumOf(pierce) != 0) src.push_back(CGrey + "Skills " + CBlue + "-" + Num(totalPierce - SumOf(pierce)) + "%");
			std::string joined;
			for (const std::string& part : src) joined += (joined.empty() ? std::string() : CGrey + " · ") + part;
			text += "\n" + CWhite + Bullet + "Enemy " + e->name + " resistance " + CBlue + "-" + Num(totalPierce) + "%" + CGrey + " (" + joined + CGrey + ")";
		}
	}
	if (maxScale != 100) {
		text += "\n" + CWhite + Bullet + "Range: " + Range(shownMin, shownMax) + CGrey + " at the edge, up to x" + Tenths(maxScale / 10) + " next to you";
		// Damage added to your attacks (passivecalc enms/exms x Param5 / 256): Holy Fire x6, Holy Freeze x5, Holy Shock max x6 (min 1).
		const int mult = s.id == 102 ? 6 : s.id == 114 ? 5 : s.id == 118 ? 6 : 0;
		if (mult > 0) {
			const int addMin = s.id == 118 ? 1 : shownMin * mult;
			text += "\n" + CWhite + Bullet + "Added to every attack: " + Range(addMin, shownMax * mult) + ElementSuffix(s, e)
				+ CGrey + " (" + (s.id == 118 ? std::string("max ") : std::string()) + "x" + Num(mult) + ")";
		}
	}
	lastAttackCheck = { shownMin, shownMax, baseMin, baseMax, pct, known, rest, 0, 0, 0, 0, s.name };
	return text;
}

// Cast speed of a spell: the class's cast animation for the held weapon (animdata, skill_frames.inc); Lightning / Chain Lightning
// and the Druid forms keep their tables; traps use attack speed; channel spells are not known yet.
static auto SpellCastLines(const SpellData& s, const ClassInfo* cls, const Totals& totals) -> std::string {
	const AttackSetup setup = BuildAttackSetup(totals, cls);
	if (s.kind == 3) return TrapLines(setup, totals, s.id);
	if (s.kind == 4) {
		// channelled sequences (skills.txt anim SQ; D2Planner's sequence table: Inferno seqnum 6 and Arctic Blast 18 =
		// 15 frames, action at frame 10, type none = no cast-speed effect).
		std::int32_t fcr = 0;
		(void)ReadPlayerStat(105, fcr);
		if (s.id == 41 || s.id == 230) {
			return "\n" + CWhite + Bullet + "Channel: " + CBlue + "15" + CWhite + " frames" + CGrey + " (first hit at frame 10)"
				+ "\n" + CGrey + "Cast speed (" + Num(fcr) + "%) does not change it";
		}
		return "\n" + CGrey + "Frames for " + s.name + " are not known yet";
	}
	std::int32_t fcr = 0;
	(void)ReadPlayerStat(105, fcr);
	std::string text = "\n" + CWhite + Bullet + "Cast speed: " + CBlue + Num(fcr) + "%";
	const Table* table = nullptr;
	if (s.id == 49 || s.id == 53) table = &SorLtnFcr;           // Lightning, Chain Lightning
	if (NativeStateActive(140)) table = &WbrFcr;                 // Werebear
	else if (NativeStateActive(139)) table = &WwfFcr;            // Werewolf
	if (table == nullptr) {
		int nextFrames = -1, nextFcr = -1, action = 0;
		const int frames = CastFramesByWeapon(cls, setup.valid ? setup.wclass : std::string("HTH"), fcr, nextFrames, nextFcr, &action);
		if (frames >= 0) {
			text += CWhite + ", " + Num(frames) + " frames";
			text += "\n" + CGrey + (nextFrames >= 0 ? Num(nextFrames) + " frames at " + Num(nextFcr - fcr) + "% more cast speed" : std::string("Fastest cast reached"));
			return text + CooldownLines(s.id, action, frames);
		}
		table = cls != nullptr ? cls->fcr : nullptr;
	}
	if (table == nullptr) return text;
	const int step = StepOf(fcr, table);
	text += CWhite + ", " + Num(table->firstFrames - step) + " frames";
	if (step + 1 < table->count) {
		const int next = table->required[step + 1];
		text += "\n" + CGrey + Num(table->firstFrames - step - 1) + " frames at " + Num(next - fcr) + "% more cast speed";
	} else {
		text += "\n" + CGrey + "Fastest cast reached";
	}
	return text + CooldownLines(s.id, -1, table->firstFrames - step);
}

// Damage TITLE of a spell.
// the window's second damage line of a spell = its sub missile (spell_data.inc). Tested: Flame Wave
// level 30: lingering fire 232-310 x (100 + Ring of Fire 20 x 10% + Apocalypse 20 x 10%) = 1160-1550. HitShift <= 4 = per second.
static auto SecondLineSection(const SpellData& s, int shownMin, int shownMax) -> std::string {
	std::int32_t level = 0, hard = 0;
	if (s.sMax <= 0 || !NativePlayerSkillLevel(s.id, level, hard) || level <= 0) return std::string();
	const ElementInfo* e = SpellElement(s.sElement);
	const bool perSecond = s.sHitShift <= 4;
	const long long lo = LevelValue(s.sMin, s.sMinLev, level) << s.sHitShift;
	const long long hi = LevelValue(s.sMax, s.sMaxLev, level) << s.sHitShift;
	const int baseMin = static_cast<int>(lo * (perSecond ? 25 : 1) / 256), baseMax = static_cast<int>(hi * (perSecond ? 25 : 1) / 256);
	std::string text = "\n\n" + CGold + "Second line: " + CWhite + Range(shownMin, shownMax) + (e != nullptr ? " " + *e->colour + e->name : std::string())
		+ (perSecond ? CGrey + " per second" : std::string());
	text += "\n" + CWhite + Bullet + "Base (level " + Num(level) + "): " + Range(baseMin, baseMax);
	int synergy = 0;
	std::vector<std::string> syn;
	for (const auto& sy : s.sSynergies) {
		std::int32_t t = 0, bl = 0;
		if (sy.id == 0 || !NativePlayerSkillLevel(sy.id, t, bl) || bl <= 0) continue;
		synergy += bl * sy.pct;
		syn.push_back(COrange + SkillNameOf(sy.id) + CGrey + " " + Num(bl) + " x " + Num(sy.pct) + "%");
	}
	std::int32_t mastery = 0;
	if (e != nullptr) (void)ReadPlayerStat(e->masteryStat, mastery);
	const double divisor = static_cast<double>(baseMax) * (100.0 + mastery) / 100.0;
	const int additive = divisor > 0 ? static_cast<int>(static_cast<double>(shownMax) * 100.0 / divisor + 0.5) - 100 : 0;
	const int rest = additive - synergy;
	std::vector<std::string> inc;
	inc.push_back(CGrey + "Synergies " + CWhite + Num(synergy) + "%");
	if (rest > 2 || rest < -2) inc.push_back(CGrey + "Other " + SignedValue(rest, "%"));
	text += InlineLines(inc, 3);
	if (!syn.empty()) text += InlineLines(syn, 2);
	if (mastery != 0 && e != nullptr) text += "\n" + CWhite + Bullet + e->name + " skill damage: " + SignedValue(mastery, "%") + CGrey + " (multiplies separately)";
	return text;
}

static auto DescribeSpellHit(const SpellData& s, const ClassInfo* cls, const Totals& totals) -> std::string {
	std::string text = CGold + "Spell: " + COrange + s.name;
	const ElementInfo* e = SpellElement(s.element);
	if (e != nullptr) text += "\n" + CWhite + Bullet + *e->colour + e->name + CWhite + " damage";
	else if (s.element == 6) text += "\n" + CWhite + Bullet + "Physical damage";
	text += KillAndPierceLines(nullptr);
	text += "\n" + CGrey + "No critical hits or Crushing Blow for spells";
	text += SpellCastLines(s, cls, totals);
	return text;
}

// "+N to <skill>" sources of a skill's level: all skills (127), class skills (83), tab (188), this skill (107, 97).
static auto SkillLevelSources(const SpellData& s, int total, int hard) -> std::string {
	std::vector<Part> parts;
	for (const ItemReport& entry : lastReport) {
		if (std::strcmp(entry.status, "counted") != 0 || entry.runtimeId == 0) continue;
		int sum = 0;
		std::int32_t v = 0;
		if (NativeItemStat(entry.runtimeId, 127, v)) sum += v;
		if (s.classId >= 0 && NativeItemStatLayer(entry.runtimeId, 83, s.classId, v)) sum += v;
		if (s.classId >= 0 && s.tab >= 0 && NativeItemStatLayer(entry.runtimeId, 188, s.classId * 8 + s.tab, v)) sum += v;
		if (NativeItemStatLayer(entry.runtimeId, 107, s.id, v)) sum += v;
		if (NativeItemStatLayer(entry.runtimeId, 97, s.id, v)) sum += v;
		if (sum != 0) AddPart(parts, SlotLabel(entry.where), sum);
	}
	std::vector<std::string> out { CGrey + "Base " + CWhite + Num(hard) };
	for (const Part& p : parts) out.push_back(CGold + p.label + CGrey + " " + Num(p.value));
	const int rest = total - hard - SumOf(parts);
	if (rest != 0) out.push_back(CGrey + "Other " + Num(rest));
	return InlineLines(out, 4);
}

// the caster's own value of an aura stat (row statId 1000 + stat; Fanaticism damage), else the party value.
static auto AuraOwnValue(int skillId, int statId, int at, int partyValue) -> int {
	for (const AuraStat& d : AuraStats) {
		if (d.skillId == skillId && d.statId == 1000 + statId) return d.values[at];
	}
	return partyValue;
}

// "136s", "4.5s"
static auto Seconds(int frames) -> std::string {
	const int tenths = frames * 10 / 25;
	return (tenths % 10 == 0 ? Num(tenths / 10) : Tenths(tenths)) + "s";
}

// the player's level of a skill, or the mercenary's while his window is described
static auto AuraSkillLevel(int skillId, std::int32_t& total, std::int32_t& hard) -> bool {
	return describingMerc ? NativeMercSkillLevel(skillId, total, hard) : NativePlayerSkillLevel(skillId, total, hard);
}

// Slow Missiles: the table has what is left of the speed and the damage of missiles (39 %), people read the change (-61 %)
static auto AuraShown(int skillId, int statId, int value) -> int { return skillId == 17 && (statId == 161 || statId == 360) ? value - 100 : value; }

// What an aura, buff or curse does at a level.
static auto AuraBody(const SpellData& s, int level) -> std::string {
	std::string text;
	const int at = (level > 60 ? 60 : level) - 1;
	for (const AuraStat& a : AuraStats) {
		if (a.skillId != s.id) continue;
		std::string label = a.label;
		const bool percent = label.size() > 2 && label.compare(label.size() - 2, 2, " %") == 0;
		if (percent) label.erase(label.size() - 2);
		int v = a.values[at];
		if (a.statId <= -1000) continue;  // duration synergy rows (added below) and stat synergy rows (added here)
		if (a.statId >= 1000) continue;   // the caster's own value rows (used just below)
		v = AuraShown(s.id, a.statId, AuraOwnValue(s.id, a.statId, at, v));
		// stat synergies (Bone Armor: Bone Wall + Bone Prison, Psychic Ward: Levitate + Cleave, Resist auras' max res):
		// rows statId -100000 - stat x 1000 - skill id, value = per hard point of that skill.
		std::vector<std::string> statSyn;
		if (a.statId >= 0) {
			for (const AuraStat& d : AuraStats) {
				if (d.skillId != s.id || d.statId > -100000) continue;
				const int code = -d.statId - 100000;
				if (code / 1000 != a.statId) continue;
				std::int32_t t = 0, bl = 0;
				if (!AuraSkillLevel(code % 1000, t, bl) || bl <= 0) continue;
				v += bl * d.values[0];
				statSyn.push_back(COrange + SkillNameOf(code % 1000) + CGrey + " " + Num(bl) + " x " + Num(d.values[0]));
			}
			if (v == 0 && statSyn.empty()) {
				bool hasSyn = false;
				for (const AuraStat& d : AuraStats) hasSyn = hasSyn || (d.skillId == s.id && d.statId <= -100000 && (-d.statId - 100000) / 1000 == a.statId);
				if (hasSyn) continue;  // e.g. Resist Fire's max fire resistance without hard points: nothing to show
			}
		}
		if (a.statId == -1) {  // duration in frames + frames per hard point of the synergy skills (Battle Orders: Shout, Battle Command)
			int frames = v;
			std::vector<std::string> syn;
			for (const AuraStat& d : AuraStats) {
				if (d.skillId != s.id || d.statId > -1000 || d.statId <= -100000) continue;
				std::int32_t t = 0, bl = 0;
				if (!AuraSkillLevel(-1000 - d.statId, t, bl) || bl <= 0) continue;
				frames += bl * d.values[0];
				syn.push_back(COrange + SkillNameOf(-1000 - d.statId) + CGrey + " " + Num(bl) + " x " + Tenths(d.values[0] * 10 / 25) + "s");
			}
			text += "\n" + CWhite + Bullet + "Duration: " + CBlue + Seconds(frames);
			if (!syn.empty()) text += InlineLines(syn, 2);
			continue;
		}
		// Curses: the minus is on the enemy - good for you, so blue.
		text += "\n" + CWhite + Bullet + label + ": " + (s.aura == 3 ? CBlue : ValueColour(v)) + (v > 0 ? "+" : "") + Num(v) + (percent ? "%" : "");
		if (!statSyn.empty()) text += InlineLines(statSyn, 2);
	}
	// Damage auras (Holy Fire / Freeze / Shock): their element damage at this level.
	if (s.element != 0) {
		int min = 0, max = 0, frames = 0;
		SpellBase(s, level, min, max, frames);
		const ElementInfo* e = SpellElement(s.element);
		// "(before synergies)" only when the skill has synergies (Venom has none: its damage is final).
		const bool hasSynergies = s.synergies[0].id != 0 && !describingMerc;
		text += "\n" + CWhite + Bullet + "Base damage: " + Range(min, max) + ElementSuffix(s, e)
			+ (s.element == 4 && frames > 0 ? CWhite + " over " + Tenths(frames * 10 / 25) + "s" : std::string())
			+ (hasSynergies ? CGrey + " (before synergies)" : std::string());
	}
	return text;
}

// Aura TITLE: level with sources + what it does at that level.
static auto DescribeAura(const SpellData& s) -> std::string {
	std::int32_t level = 0, hard = 0;
	if (!NativePlayerSkillLevel(s.id, level, hard) || level <= 0) {
		return CGold + (s.aura == 2 ? "Buff: " : s.aura == 3 ? "Curse: " : "Aura: ") + COrange + s.name + "\n" + CGrey + "Skill level not readable";
	}
	// buffs (aura 2) and curses (aura 3) use the same tooltip.
	const char* kindWord = s.aura == 2 ? "Buff: " : s.aura == 3 ? "Curse: " : "Aura: ";
	std::string text = CGold + kindWord + COrange + s.name + CWhite + " level " + CBlue + Num(level);
	return text + SkillLevelSources(s, level, hard) + AuraBody(s, level);
}

// ---- summon tooltips (Damage TITLE of a summon skill) --------------------------------------------------------------
// Fixed parts from skills.txt (summon_data.inc: pet type, count formula); live values read from the summons that are out
// (GetMercenaryId(player, pet type, index) + the unit's stat totals), so every synergy, aura and item bonus the game gives
// them is already in the numbers.
struct SummonData { int skillId, petType, countKind, a, b, monster, classId, tab; const char* title; const char* name; };
static constexpr SummonData Summons[] = {
#include "summon_data.inc"
};

static auto FindSummon(const std::string& skill) -> const SummonData* {
	const std::string want = LowerCase(skill);
	for (const SummonData& s : Summons) {
		if (LowerCase(s.title) == want || LowerCase(s.name) == want) return &s;
	}
	return nullptr;
}

// Maximum out at the skill level; -1 when unknown.
static auto SummonMax(const SummonData& s, int level) -> int {
	switch (s.countKind) {
	case 0: return s.a;
	case 1: return level < 4 ? level : 2 + level / 3;
	case 2: return level < s.a ? level : s.a;
	case 3: {
		std::int32_t total = 0, hard = 0;
		(void)NativePlayerSkillLevel(374, total, hard);  // Demonic Mastery hard points
		return hard >= 10 ? 3 : hard >= 5 ? 2 : 1;
	}
	case 4: return level;
	default: return -1;
	}
}

static auto DescribeSummon(const SummonData& s, const ClassInfo* cls, const Totals& totals, bool withCast) -> std::string {
	std::int32_t level = 0, hard = 0;
	std::string text = CGold + "Summon: " + COrange + s.name;
	if (!NativePlayerSkillLevel(s.skillId, level, hard) || level <= 0) {
		return text + "\n" + CGrey + "Skill level not readable";
	}
	text += CWhite + " level " + Num(level);
	SpellData spell {};
	spell.id = s.skillId;
	spell.classId = s.classId;
	spell.tab = s.tab;
	spell.kind = 1;
	text += SkillLevelSources(spell, level, hard);
	// test: GetMercenaryId ignores the index (64 x the same golem), so only the first pet of the type is read, and a
	// client-side monster carries its life as 0..128 and no defense - only the resistances are real values.
	std::int32_t monster = -1;
	const bool out = NativePetCount(s.petType) > 0 && (s.monster < 0 || (NativePetClass(s.petType, 0, monster) && monster == s.monster));
	const int max = SummonMax(s, level);
	if (max >= 0) {
		text += "\n" + CWhite + Bullet + "Maximum: " + CBlue + Num(max);
		if (s.countKind == 3) text += CGrey + " (from Demonic Mastery)";
	}
	if (out) {
		std::int32_t fire = 0, cold = 0, light = 0, poison = 0, phys = 0, magic = 0;
		(void)NativePetStat(s.petType, 0, 36, phys);   // damageresist (Clay Golem 25%, Skorbis 2026-11-22)
		(void)NativePetStat(s.petType, 0, 37, magic);  // magicresist
		(void)NativePetStat(s.petType, 0, 39, fire);
		(void)NativePetStat(s.petType, 0, 43, cold);
		(void)NativePetStat(s.petType, 0, 41, light);
		(void)NativePetStat(s.petType, 0, 45, poison);
		text += "\n" + CWhite + Bullet + "Resistances: " + CRed + Num(fire) + "%" + CGrey + " / " + CBlue + Num(cold) + "%" + CGrey + " / " + CYellow + Num(light) + "%" + CGrey + " / " + CGreen + Num(poison) + "%"
			+ CGrey + " / " + CGold + Num(phys) + "%" + CGrey + " / " + COrange + Num(magic) + "%";  // fire / cold / ltng / poison / physical / magic
	} else {
		text += "\n" + CGrey + "Summon one to see its resistances";
	}
	if (withCast) {
		SpellData cast {};
		cast.id = s.skillId;
		cast.kind = 1;
		text += SpellCastLines(cast, cls, totals);
	}
	return text;
}

// Fills the hover areas of both skill blocks (number + title of Damage and Rating).
//   attack:  four tooltips (group 3); a mixed attack adds its own element line under the Damage NUMBER tooltip.
//   spell:   Damage NUMBER + Damage TITLE; the rating box stays empty.  aura: Damage TITLE only.
static auto SetAttackTips(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel, const ClassInfo* cls, const Totals& totals) -> void {
	attackClassCode = cls != nullptr ? cls->animCode : "";
	for (const char* sideName : { "LeftSkillStats", "RightSkillStats" }) {
		const std::string prefix = std::string("Skorbis") + (sideName[0] == 'L' ? "Left" : "Right");
		D2RL::Widgets::WidgetHandle side = D2RL::Widgets::InvalidHandle;
		if (widgets->findWidget(context, panel, sideName, &side) != D2RL::Widgets::Result::Success) continue;
		const std::string skill = SkillOfTitle(ChildText(context, side, "AttackDamageTitle"));
		const SpellData* spell = FindSpell(skill);
		std::string damageTip, damageTitleTip, ratingTip, ratingTitleTip;
		if (spell != nullptr && spell->aura) {
			damageTitleTip = DescribeAura(*spell);
			if (spell->aura != 1) damageTitleTip += SpellCastLines(*spell, cls, totals);  // buffs and curses are cast
			if (spell->element != 0 && spell->element != 6) {  // damage auras (and Enchant / Venom) get a Damage NUMBER tooltip
				int min = 0, max = 0;
				if (TwoNumbers(ChildText(context, side, "AttackDamageStat"), min, max) == 0) {
					(void)TwoNumbers(ChildText(context, side, "AttackDamageStatTop"), min, max);
				}
				spellShownRounding = numbersRounding;
				spellRoundMin = numbersRoundingA;
				spellRoundMax = numbersRoundingB;
				if (max > 0) damageTip = SpellDamageSection(*spell, min, max, true, spell->aura == 1 ? 200 : 100);
			}
		} else if (spell != nullptr && spell->kind != 0 && spell->element != 0) {
			attackThrowing = false;
			attackMissile = false;
			int min = 0, max = 0, min2 = 0, max2 = 0;
			bool two = false;
			if (TwoNumbers(ChildText(context, side, "AttackDamageStat"), min, max) == 0) {
				(void)TwoNumbers(ChildText(context, side, "AttackDamageStatTop"), min, max);
				const int rA = numbersRounding, rMin = numbersRoundingA, rMax = numbersRoundingB;
				two = TwoNumbers(ChildText(context, side, "AttackDamageStatBottom"), min2, max2) > 0;
				numbersRounding = rA; numbersRoundingA = rMin; numbersRoundingB = rMax;
			}
			spellShownRounding = numbersRounding;
			spellRoundMin = numbersRoundingA;
			spellRoundMax = numbersRoundingB;
			if (max > 0) damageTip = SpellDamageSection(*spell, min, max, true);
			if (two && max2 > 0) damageTip += SecondLineSection(*spell, min2, max2);
			damageTitleTip = DescribeSpellHit(*spell, cls, totals);
		} else {
			attackThrowing = IsThrowSkill(skill);
			{
				const AttackSetup setup = BuildAttackSetup(totals, cls);
				attackMissile = attackThrowing || setup.wclass == "BOW" || setup.wclass == "XBW";
			}
			const bool mixed = spell != nullptr && spell->element != 0;  // physical line + the skill's own element line
			const RatingBlock r = ReadRatingBlock(context, side, totals);
			DamageBlock b;
			// attacks without an attack rating (Smite always hits) still get their damage tooltips.
			if (r.valid || mixed || spell == nullptr) b = ReadDamageBlock(context, side, cls, totals);
			const bool roundedRead = numbersRounding > 0;  // the single number was shortened (K / M)
			int skillMin = 0, skillMax = 0;
			if (mixed && b.valid && b.dual) {  // the second line is the skill's element, not an off-hand
				skillMin = b.offMin;
				skillMax = b.offMax;
				b.dual = false;
				b.offMin = b.offMax = 0;
			} else if (mixed && b.valid && !b.dual && spell->element != 4 && spell->element != 6) {
				// ONE number that holds the skill's element too (DuduTest Fire Claws 12K-13K read as "Fire Claws +1199343%").
				int cMin = 0, cMax = 0;
				if (SkillElementDamage(*spell, cMin, cMax) && (roundedRead ? b.shownMax * 110LL >= cMax * 100LL : b.shownMax >= cMax)) {
					b.skillMin = skillMin = cMin;
					b.skillMax = skillMax = cMax;
					b.roundedNumber = roundedRead;
				}
			}
			if (b.valid) {
				damageTip = DescribeAttackDamage(b);
				if (mixed && skillMax > 0) damageTip += SpellDamageSection(*spell, skillMin, skillMax, false);
				damageTitleTip = DescribeAttackHit(b, totals, cls);
			}
			if (r.valid) {
				ratingTip = DescribeAttackRating(r, cls);
				ratingTitleTip = DescribeOnHit(r);
			}
		}
		// summon skills (Hydra and Fire Golem keep their spell tooltip; the summon part goes under it).
		if (const SummonData* summon = FindSummon(skill)) {
			const std::string summonTip = DescribeSummon(*summon, cls, totals, damageTitleTip.empty());
			damageTitleTip = damageTitleTip.empty() ? summonTip : damageTitleTip + "\n\n" + summonTip;
		}
		SetTip(context, panel, (prefix + "DamageTip").c_str(), damageTip);
		SetTip(context, panel, (prefix + "DamageTitleTip").c_str(), damageTitleTip);
		SetTip(context, panel, (prefix + "RatingTip").c_str(), ratingTip);
		SetTip(context, panel, (prefix + "RatingTitleTip").c_str(), ratingTitleTip);
	}
}

// ---- Status HUD tooltips (statushud/tooltips.cpp) - same look as the Character window's buff tooltips --------------------
// "Buff: <name> level N" + where the level comes from (base, items, other), and for buffs with element damage (Venom ...)
// the base damage at that level. castLevel > 0 = the level stored on the state (item procs such as Treachery's level 15
// Venom / Fade): then "Source: Item (proc)" replaces the sources. Lines top-down (the caller reverses them).
// sourceKind 2 (a mercenary or summon) and 3 (another player): their name is the source, your own levels do not matter.
auto BuffSkillSummary(std::int32_t skillId, std::int32_t castLevel, bool itemProc, int sourceKind, bool merc, const std::string& ownerName,
	std::vector<std::string>& lines) -> bool {
	const SpellData* spell = nullptr;
	for (const SpellData& s : Spells) if (s.id == skillId) { spell = &s; break; }
	std::int32_t own = 0, hard = 0;
	const bool known = NativePlayerSkillLevel(skillId, own, hard) && own > 0;
	const int level = castLevel;   // the level at the cast: it does not follow your skill level afterwards
	const std::string name = spell != nullptr ? std::string(spell->name) : SkillNameOf(skillId);
	const bool foreign = sourceKind == 2 || sourceKind == 3;
	const std::string caster = CGrey + "Source: " + CGold + (sourceKind == 3 ? "Player" : merc ? "Mercenary" : "Summon")
		+ (ownerName.empty() ? std::string() : CWhite + " (" + CBlue + ownerName + CWhite + ")");
	if (level <= 0) {
		lines.push_back(CGold + "Buff: " + COrange + name);
		if (foreign) lines.push_back(caster);
		return true;
	}
	lines.push_back(CGold + "Buff: " + COrange + name + CWhite + " level " + CBlue + Num(level));
	auto addSplit = [&](const std::string& text) {
		size_t start = 0;
		while (start <= text.size()) {
			const size_t end = text.find('\n', start);
			const std::string part = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
			if (!part.empty()) lines.push_back(part);
			if (end == std::string::npos) break;
			start = end + 1;
		}
	};
	// "Source: Player (<name>)" for your own cast, "Source: Item (proc)" for a chance-to-cast proc.
	if (foreign) {
		lines.push_back(caster);
	} else if (itemProc || !known) {
		lines.push_back(CGrey + "Source: " + CGold + "Item" + CWhite + " (" + CBlue + "proc" + CWhite + ")"
			+ (known ? CGrey + " your skill level: " + Num(own) : std::string()));
	} else if (known) {   // also for skills without a spell-table row (Tiger Strike, Maul ...)
		char player[32] {};
		lines.push_back(CGrey + "Source: " + CGold + "Player" + (NativeLocalPlayerName(player, sizeof(player))
			? CWhite + " (" + CBlue + player + CWhite + ")" : std::string()));
		if (level != own) lines.push_back(CGrey + "Your skill level now: " + Num(own));   // the level sources below are those of now
		else if (spell != nullptr) addSplit(SkillLevelSources(*spell, own, hard));
	}
	if (spell != nullptr && spell->element != 0) {
		int min = 0, max = 0, frames = 0;
		SpellBase(*spell, level, min, max, frames);
		if (min <= 0 && max <= 0) return true;   // no damage at this level (Frenzy: Berserk's magic synergy, 0 points)
		const ElementInfo* e = SpellElement(spell->element);
		const bool hasSynergies = spell->synergies[0].id != 0;
		lines.push_back(CWhite + Bullet + "Base damage: " + Range(min, max) + ElementSuffix(*spell, e)
			+ (spell->element == 4 && frames > 0 ? CWhite + " over " + Tenths(frames * 10 / 25) + "s" : std::string())
			+ (hasSynergies ? CGrey + " (before synergies)" : std::string()));
	}
	return true;
}

// ---- Status HUD auras and debuffs ----------------------------------------------------------------------------------------
// Header + source of an aura (category 1) or debuff (category 2) shown in the Status HUD. level = the level on the state
// (the aura's / curse's own level, e.g. a mercenary's Might), 0 = unknown. sourceKind: 0 the player, 2 a monster
// (mercenary / minion / spirit for auras, an enemy for debuffs), 3 another player, 4 unknown. Lines top-down.
// The equipped item that gives the player an aura (stat 151 item_aura, layer = skill): "Main-Hand (<item name>)",
// from the Character window's last item scan. Empty when no item carries it.
static auto ItemAuraSource(int skillId, int level) -> std::string {
	// The Character window's scan may not have run yet this game: scan the equipped items here (at most every 3 s).
	static std::vector<ItemReport> ownScan;
	static std::chrono::steady_clock::time_point ownScanAt {};
	const std::vector<ItemReport>* items = &lastReport;
	if (lastReport.empty() && scanContext != nullptr) {
		const auto now = std::chrono::steady_clock::now();
		if (ownScan.empty() || now - ownScanAt > std::chrono::seconds(3)) {
			Totals totals {};
			std::vector<ItemReport> report;
			if (ReadTotals(scanContext, totals, &report)) ownScan = report;
			ownScanAt = now;
		}
		items = &ownScan;
	}
	std::string best;
	for (const ItemReport& entry : *items) {
		if (entry.runtimeId == 0 || entry.where.rfind("equipped ", 0) != 0) continue;
		std::int32_t v = 0;
		if (!NativeItemStatLayer(entry.runtimeId, 151, skillId, v) || v <= 0) continue;
		// the item's name line (last line) keeps its quality colour code
		std::string colour = CGold;
		const size_t nl = entry.tooltip.find_last_of('\n');
		const std::string last = nl == std::string::npos ? entry.tooltip : entry.tooltip.substr(nl + 1);
		const size_t code = last.find("\xEE\x81\xBE");
		if (code != std::string::npos && code + 4 <= last.size()) colour = last.substr(code, 4);
		(void)colour;   // the name in brackets is blue
		const std::string text = CGold + SlotLabel(entry.where) + CWhite + " (" + CBlue + ItemName(entry.tooltip) + CWhite + ")";
		if (v == level || best.empty()) best = text;
		if (v == level) break;
	}
	return best;
}

auto BuffAuraHeader(std::int32_t skillId, std::int32_t level, int category, int sourceKind, bool merc, const std::string& ownerName,
	std::vector<std::string>& lines) -> void {
	const SpellData* spell = nullptr;
	for (const SpellData& s : Spells) if (s.id == skillId) { spell = &s; break; }
	const std::string name = spell != nullptr ? std::string(spell->name) : SkillNameOf(skillId);
	std::int32_t own = 0, hard = 0;
	const bool known = NativePlayerSkillLevel(skillId, own, hard) && own > 0;
	const int shown = level > 0 ? level : (category == 1 && sourceKind == 0 && known ? own : 0);
	const std::string kind = category == 2 ? CRed + "Debuff: " : CGold + "Aura: ";
	lines.push_back(kind + (category == 2 ? CRed : COrange) + name
		+ (shown > 0 ? CWhite + " level " + CBlue + Num(shown) : std::string()));
	auto addSplit = [&](const std::string& text) {
		size_t start = 0;
		while (start <= text.size()) {
			const size_t end = text.find('\n', start);
			const std::string part = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
			if (!part.empty()) lines.push_back(part);
			if (end == std::string::npos) break;
			start = end + 1;
		}
	};
	const bool spirit = skillId == 226 || skillId == 236 || skillId == 246;
	if (category == 2) {
		// "Source: Monster (Lord De Seis)" - the caster's name red.
		const std::string caster = ownerName.empty() ? std::string() : CWhite + " (" + CRed + ownerName + CWhite + ")";
		if (sourceKind == 2) lines.push_back(CGrey + "Source: " + CGold + "Monster" + caster);
		else if (sourceKind == 3) lines.push_back(CGrey + "Source: " + CGold + "Player" + caster);
		return;
	}
	// "Source: Main-Hand (Beast)" / "Source: Mercenary (Aliza)" / "Source: Player (DuduLab)" - grey label,
	// gold source, the name in brackets blue.
	const auto named = [&](const char* what) {
		return CGrey + "Source: " + CGold + what + (ownerName.empty() ? std::string() : CWhite + " (" + CBlue + ownerName + CWhite + ")");
	};
	if (sourceKind == 0) {
		// The player's own aura: from an item (named) or from the skill slot (+ level sources like the Character window).
		const std::string item = ItemAuraSource(skillId, level);
		if (!item.empty() && (!known || level != own)) lines.push_back(CGrey + "Source: " + item);
		else if (!known) lines.push_back(CGrey + "Source: " + CGold + "Item");
		else if (level > 0 && level != own) lines.push_back(CGrey + "Source: an item or another source (your skill level: " + Num(own) + ")");
		else {
			lines.push_back(named("Player"));
			if (spell != nullptr) addSplit(SkillLevelSources(*spell, own, hard));
		}
	} else if (sourceKind == 2) {
		if (merc) lines.push_back(named("Mercenary"));
		else if (!ownerName.empty()) lines.push_back(named("Summon"));   // "Source: Summon (Oak Sage)"
		else lines.push_back(CGrey + "Source: " + CGold + (spirit ? "Druid spirit" : "Summon"));
	} else if (sourceKind == 3) {
		lines.push_back(named("Player"));
	}
}

// What the aura / debuff does at that level (aura_data.inc, the Character window's aura table). Synergies (the
// player's hard points) count only for the player's own aura. Debuff values are red. False when the table has no
// rows for the skill (the caller then lists the state's own stat list).
auto BuffAuraStatLines(std::int32_t skillId, std::int32_t level, int category, bool own, std::vector<std::string>& lines) -> bool {
	if (level <= 0) return false;
	const SpellData* spell = nullptr;
	for (const SpellData& s : Spells) if (s.id == skillId) { spell = &s; break; }
	const int at = (level > 60 ? 60 : level) - 1;
	bool any = false;
	for (const AuraStat& a : AuraStats) {
		if (a.skillId != skillId || a.statId < 0 || a.statId >= 1000) continue;   // durations, synergy and own rows not shown
		std::string label = a.label;
		const bool percent = label.size() > 2 && label.compare(label.size() - 2, 2, " %") == 0;
		if (percent) label.erase(label.size() - 2);
		int v = AuraShown(skillId, a.statId, a.values[at]);
		if (own) {
			v = AuraOwnValue(skillId, a.statId, at, v);   // Fanaticism: +186% damage for you, +93% for the party
			for (const AuraStat& d : AuraStats) {
				if (d.skillId != skillId || d.statId > -100000) continue;
				const int code = -d.statId - 100000;
				if (code / 1000 != a.statId) continue;
				std::int32_t t = 0, bl = 0;
				if (NativePlayerSkillLevel(code % 1000, t, bl) && bl > 0) v += bl * d.values[0];
			}
		}
		if (v == 0) continue;
		const std::string& colour = category == 2 ? CRed : ValueColour(v);
		lines.push_back(CWhite + Bullet + label + ": " + colour + (v > 0 ? "+" : "") + Num(v) + (percent ? "%" : ""));
		any = true;
	}
	if (spell != nullptr && spell->element != 0) {
		int min = 0, max = 0, frames = 0;
		SpellBase(*spell, level, min, max, frames);
		const ElementInfo* e = SpellElement(spell->element);
		lines.push_back(CWhite + Bullet + (category == 2 ? "Damage to you: " : "Base damage: ") + Range(min, max) + ElementSuffix(*spell, e)
			+ (spell->synergies[0].id != 0 && category == 1 ? CGrey + " (before synergies)" : std::string()));
		any = true;
	}
	return any;
}
