// ---- tooltips on the skill icons of the Mercenary window -------------------------------------------
// Included by stat_tooltips.cpp after spell_tooltips.inc (uses its helpers and tables). Set by merc_tips.cpp.
//   level       his own (hireling.txt, counts as hard points) + gear by slot, with the item's name (D2RLoader 1.4.2 or newer)
//   values      element damage = base at the level x synergies (only his own levels count) x the gear's skill damage; weapon skills:
//               damage % and attack rating; auras, curses, buffs: what AuraBody (spell_tooltips.inc) knows
//   speed       frames now + the next step, all steps stand in the Wiki. A mercenary has a monster's animation (animdata.d2), the formulas are the players'.
// Which skills: the hireling row of his class with the highest level (then the most skills) whose skills he all has. The window shows up to six.

// His animation for a skill, by the Mode of the hireling row (4 and 5 attack, also for war cries and Inner Sight: attack speed counts;
// 7 cast, 14 sequence): frames per direction, minus one or not, hits. Length and speed
// read in the game for all but Taunt. The count is the players' (D2Planner); from one attack to the next a mercenary
// needs 2 frames more (measured: 14.0 for 12, 19.0 for 17, 11.9 for 10; a player 9.0 for 9). Skorbis: show the planner's count.
struct MercAnim { int cls, mode, fpd, minus, hits; };
static constexpr MercAnim MercAnims[] = {
	{ 271, 4, 15, 1, 1 },    // Rogue, RG A1, Inner Sight too
	{ 338, 14, 14, 0, 2 },   // Desert Mercenary, Jab: checked against the D2Planner, all steps
	{ 338, 4, 20, 1, 1 },    // his Fend (Merc Bundle): length from 21 frames from start to start, measured without a weapon only
	{ 359, 7, 18, 1, 1 },    // Iron Wolf, IW SC: the same steps as Maxroll's table
	{ 560, 4, 17, 1, 1 },    // Barbarian with Frenzy, 0A A1 1HS
	{ 560, 5, 17, 1, 1 },    // his Taunt, 0A A2 1HS
	{ 561, 4, 16, 1, 1 },    // Barbarian with Bash, 0A A1 2HS, Battle Cry too
	{ 752, 4, 17, 1, 1 },    // the Barbarian who throws (Merc Bundle), made from the one with Frenzy: 17.2 frames from start to start with fast axes
	{ 752, 5, 17, 1, 1 },    // his Taunt, without the option "Reworked mercenaries"
};
static constexpr int JabSkill = 10, BashSkill = 126, StunSkill = 139, IronSkinSkill = 145, FrenzySkill = 147, StaticFieldSkill = 42, PrayerSkill = 99, LifeTapSkill = 82;
// The Merc Bundle's option "Reworked mercenaries"
static constexpr int FendSkill = 30, PierceSkill = 33, FireMasterySkill = 61, LightningMasterySkill = 63, ColdMasterySkill = 65, DimVisionSkill = 71;
static constexpr int MagicArrowSkill = 6, StrafeSkill = 26, ThrowMasterySkill = 135, DoubleThrowSkill = 140, SpeedSkill = 148, WhirlwindSkill = 151, BerserkSkill = 152, WarCrySkill = 154;
static constexpr int FendTargets = 4;   // merc_skills.cpp of the Merc Bundle

static auto MercPassive(int id) -> bool { return id == IronSkinSkill || id == PierceSkill || id == ThrowMasterySkill || id == SpeedSkill || id == FireMasterySkill || id == LightningMasterySkill || id == ColdMasterySkill; }

// Attack rating % of the weapon skills (skills.txt ToHit, LevToHit).
struct MercToHit { int skillId, base, perLevel; };
static constexpr MercToHit MercToHits[] = {
	{ 7, 10, 9 }, { 11, 10, 9 }, { 16, 20, 9 }, { 31, 40, 9 }, { JabSkill, 10, 9 }, { FrenzySkill, 100, 7 }, { BashSkill, 20, 5 }, { StunSkill, 15, 5 },
	{ FendSkill, 40, 10 }, { MagicArrowSkill, 10, 9 }, { StrafeSkill, 30, 9 }, { DoubleThrowSkill, 20, 10 }, { WhirlwindSkill, 50, 5 }, { BerserkSkill, 100, 15 },
};

struct MercRowSkill { int id, mode; };
struct MercSkillRow { int level; std::vector<MercRowSkill> skills; };

static auto MercSkillRows(int cls) -> const std::vector<MercSkillRow>& {   // the highest level first, then the most skills
	namespace Tab = D2RL::DataTables;
	static const char* const Columns[] = { "Version", "Class", "Level", "Skill1", "Skill2", "Skill3", "Skill4", "Skill5", "Skill6",
		"Mode1", "Mode2", "Mode3", "Mode4", "Mode5", "Mode6" };
	static int askedFor = -1;
	static std::vector<MercSkillRow> rows;
	if (askedFor == cls) return rows;
	askedFor = cls;
	rows.clear();
	const D2RL::DataTableService* tables = nullptr;
	if (scanContext == nullptr || scanContext->QueryService(&tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(tables, D2RL::DataTableServiceReadColumnFieldEnd)) return rows;
	Tab::ColumnInfo columns[std::size(Columns)] {};
	for (std::size_t i = 0; i < std::size(columns); ++i) {
		columns[i].structSize = Tab::ColumnInfoSize;
		if (tables->getColumnInfo(scanContext, Tab::TableId::Hireling, Columns[i], &columns[i]) != Tab::Result::Success) return rows;
	}
	for (std::uint32_t index = 0; index < 4096; ++index) {
		Tab::RowView view {};
		view.structSize = Tab::RowViewSize;
		if (tables->getRow(scanContext, Tab::Bank::Rotw, Tab::TableId::Hireling, index, &view) != Tab::Result::Success) break;
		int cells[std::size(columns)] {};
		bool ok = true;
		for (std::size_t i = 0; i < std::size(columns) && ok; ++i) {
			Tab::ColumnValue value {};
			value.structSize = Tab::ColumnValueSize;
			value.type       = columns[i].type;
			ok = tables->readColumn(scanContext, &view, &columns[i], &value) == Tab::Result::Success;
			cells[i] = static_cast<int>(value.integer);
		}
		if (!ok || cells[0] != 100 || cells[1] != cls) continue;
		MercSkillRow row { cells[2], {} };
		for (std::size_t i = 3; i < 9; ++i) if (cells[i] > 0 && cells[i] < 0xFFFF) row.skills.push_back({ cells[i], cells[i + 6] });
		rows.insert(std::find_if(rows.begin(), rows.end(), [&](const MercSkillRow& other) {
			return other.level < row.level || (other.level == row.level && other.skills.size() < row.skills.size()); }), row);
	}
	return rows;
}

// The skill behind an icon (0 = the first); id 0 = none or not known.
static auto MercSkillAt(int icon) -> MercRowSkill {
	std::int32_t cls = 0, level = 0;
	bool hasMerc = false;
	if (icon < 0 || !NativeMercClass(cls) || !ReadMercStat(12, level, hasMerc) || !hasMerc) return {};
	for (const MercSkillRow& row : MercSkillRows(cls)) {
		if (row.level > level || row.skills.empty()) continue;
		const bool his = std::all_of(row.skills.begin(), row.skills.end(), [](const MercRowSkill& one) { std::int32_t total = 0, own = 0; return NativeMercSkillLevel(one.id, total, own) && own > 0; });
		if (his) return static_cast<std::size_t>(icon) < row.skills.size() ? row.skills[static_cast<std::size_t>(icon)] : MercRowSkill {};
	}
	return {};
}

static auto MercItemName(void* item) -> std::string {
	static const D2RL::UnitService* units = nullptr;
	static bool asked = false;
	if (!asked) {
		asked = true;
		if (scanContext->QueryService(&units) != D2RL::ServiceQueryResult::Success || !D2RL::HasUnitServiceField(units, D2RL::UnitServiceHandleFromNativeFieldEnd)) units = nullptr;
	}
	D2RL::UnitHandle handle = D2RL::InvalidUnitHandle;
	char name[256] {};
	std::uint32_t needed = 0;
	if (units == nullptr || !D2RL::HasItemServiceField(ItemSvc, FIELD_END(D2RL::ItemService, getItemName))
		|| units->handleFromNative(scanContext, static_cast<const D2RL::Native::Unit*>(item), &handle) != D2RL::Units::Result::Success
		|| ItemSvc->getItemName(scanContext, handle, name, sizeof(name), &needed) != D2RL::Items::Result::Success) return std::string();
	return ItemName(name);
}

// "Own level" and one line per item that adds to it.
static auto MercLevelLines(const SpellData& s, int total, int own) -> std::string {
	static const char* const ClassNames[] = { "Amazon", "Sorceress", "Necromancer", "Paladin", "Barbarian", "Druid", "Assassin", "Warlock" };
	static const char* const Tabs[][3] = { { "Bow and Crossbow", "Passive and Magic", "Javelin and Spear" }, { "Fire", "Lightning", "Cold" }, { "Curses", "Poison and Bone", "Summoning" },
		{ "Combat", "Offensive Aura", "Defensive Aura" }, { "Combat", "Combat Mastery", "Warcry" } };
	std::string text = "\n" + CWhite + Bullet + "Made of:\n" + CGrey + "Own level: " + CWhite + Num(own);
	void* items[16] {};
	std::uint32_t codes[16] {};
	const int count = NativeMercItems(items, codes, 16);
	const auto value = [](void* item, int stat, int layer) { std::int32_t v = 0; return NativeUnitStatLayer(item, stat, layer, v) ? static_cast<int>(v) : 0; };
	struct Source { int item, value; std::string what; bool classOnly; };
	std::vector<Source> sources;
	int sum = 0, classSum = 0;
	for (int i = 0; i < count; ++i) {
		const auto add = [&](int v, const std::string& what, bool classOnly) {
			if (v == 0) return;
			sources.push_back({ i, v, what, classOnly });
			sum += v;
			if (classOnly) classSum += v;
		};
		add(value(items[i], 127, 0), "All Skills", false);
		if (s.classId >= 0 && s.classId < static_cast<int>(std::size(ClassNames))) add(value(items[i], 83, s.classId), std::string(ClassNames[s.classId]) + " Skills", true);
		if (s.classId >= 0 && s.classId < static_cast<int>(std::size(Tabs)) && s.tab >= 0 && s.tab < 3) add(value(items[i], 188, s.classId * 8 + s.tab), std::string(Tabs[s.classId][s.tab]) + " Skills", true);
		add(value(items[i], 107, s.id) + value(items[i], 97, s.id), s.name, false);
	}
	// a mercenary counts as one class: bonuses for another one do nothing for this skill
	if (sum != total - own && sum - classSum == total - own) {
		std::erase_if(sources, [](const Source& one) { return one.classOnly; });
		sum -= classSum;
	}
	for (int i = 0; i < count; ++i) {
		std::string parts;
		for (const Source& one : sources) if (one.item == i) parts += (parts.empty() ? "" : CGrey + ", ") + CBlue + Plus(one.value) + CGrey + " " + one.what;
		if (parts.empty()) continue;
		const std::string name = MercItemName(items[i]);
		text += "\n" + CGold + SlotOfCode(codes[i]) + ": " + parts + (name.empty() ? std::string() : CGrey + " (" + name + ")");
	}
	if (sum != total - own) text += "\n" + CGrey + "Other: " + ValueColour(total - own - sum) + Plus(total - own - sum);
	return text;
}

static auto MercSynergyLine(int skillId, int own, int percent) -> std::string {
	return "\n" + COrange + SkillNameOf(skillId) + ": " + CBlue + "+" + Num(own * percent) + "%" + CGrey + " (own level " + Num(own) + " x " + Num(percent) + "%)";
}

static auto MercOwnLevel(int skillId) -> int {
	std::int32_t total = 0, own = 0;
	return NativeMercSkillLevel(skillId, total, own) ? own : 0;
}

static auto MercMasteryPercent(int skillId, int level) -> int { return skillId == FireMasterySkill ? 30 + 7 * (level - 1) : 50 + 12 * (level - 1); }

static auto MercElementLines(const SpellData& s, const ElementInfo& e, int level) -> std::string {
	int synergy = 0, baseMin = 0, baseMax = 0, frames = 0;
	std::string lines;
	for (const auto& sy : s.synergies) {
		const int own = sy.id != 0 ? MercOwnLevel(sy.id) : 0;
		if (own <= 0) continue;
		synergy += own * sy.pct;
		lines += MercSynergyLine(sy.id, own, sy.pct);
	}
	const int all = MercStat(e.masteryStat);
	// his own mastery is in that stat too, with the levels his gear adds
	const int masterySkill = e.masteryStat == 329 ? FireMasterySkill : e.masteryStat == 330 ? LightningMasterySkill : 0;
	std::int32_t masteryLevel = 0, masteryOwn = 0;
	const int mastery = masterySkill != 0 && NativeMercSkillLevel(masterySkill, masteryLevel, masteryOwn) && masteryLevel > 0 ? MercMasteryPercent(masterySkill, masteryLevel) : 0;
	const int gear = all - mastery;
	SpellBase(s, level, baseMin, baseMax, frames);
	const auto full = [&](long long raw) { return static_cast<int>(((raw * (100 + synergy) / 100 * (100 + all) / 100) << s.hitShift) / 256); };
	const bool one = s.eMin == 1 && s.eMinLev[0] == 0;   // Lightning: the game leaves a lowest damage of 1 alone
	std::string text = "\n" + CWhite + Bullet + e.name + " Damage: " + Range(one ? 1 : full(LevelValue(s.eMin, s.eMinLev, level)), full(LevelValue(s.eMax, s.eMaxLev, level)));
	if (!lines.empty() || all != 0) text += "\n" + CGrey + "Base (level " + Num(level) + "): " + CWhite + Range(baseMin, baseMax) + lines;
	if (mastery != 0) text += "\n" + COrange + SkillNameOf(masterySkill) + ": " + CBlue + Plus(mastery) + "%" + CGrey + " (level " + Num(masteryLevel) + ")";
	if (gear != 0) text += "\n" + CGold + e.name + " Skill Damage: " + ValueColour(gear) + Plus(gear) + "%" + SlotNames(MercItemParts(e.masteryStat));
	return text;
}

// Skills whose values are not in the generated tables (numbers: skills.txt).
static auto MercPlainLines(int id, int level) -> std::string {
	const auto damage = [&](int base, std::initializer_list<std::pair<int, int>> synergies) {
		int sum = base;
		std::string lines;
		for (const auto& [skill, percent] : synergies) if (const int own = MercOwnLevel(skill); own > 0) { sum += own * percent; lines += MercSynergyLine(skill, own, percent); }
		std::string text = "\n" + CWhite + Bullet + "Damage: " + SignedValue(sum, "%");
		if (!lines.empty()) text += "\n" + CGrey + "Base (level " + Num(level) + "): " + CWhite + Plus(base) + "%" + lines;
		return text;
	};
	const std::string yards = "\n" + CWhite + Bullet + "Radius: " + CBlue;
	switch (id) {
	case JabSkill:         return damage(-15 + 3 * (level - 1), {});
	case BashSkill:        return damage(50 + 5 * (level - 1), { { StunSkill, 5 } });
	case StunSkill:        return damage(0, { { BashSkill, 8 } });
	case FrenzySkill:      return damage(90 + 5 * (level - 1), { { 133, 8 }, { 137, 8 } });
	case IronSkinSkill:    return "\n" + CWhite + Bullet + "Defense: " + SignedValue(30 + 10 * (level - 1), "%");
	case FendSkill:        return damage(70 + 10 * (level - 1), {}) + "\n" + CWhite + Bullet + "Hits up to " + CBlue + Num(FendTargets) + CWhite + " enemies in his reach";
	case PierceSkill:      return "\n" + CWhite + Bullet + "Arrows pierce: " + CBlue + Num(10 + 90 * (110 * level / (level + 6)) / 100) + "%" + CWhite + " chance";
	case MagicArrowSkill:  return "\n" + CWhite + Bullet + "Damage: " + CBlue + Plus(level);
	case StrafeSkill:      return damage(5 + 5 * (level - 1), {}) + "\n" + CWhite + Bullet + "Arrows: up to " + CBlue + Num((std::min)(level + 3, 10));
	case DoubleThrowSkill: return damage(16 + 8 * (level - 1), {}) + "\n" + CWhite + Bullet + "Throws with both hands, with his own damage too";
	case WhirlwindSkill:   return damage(30 + 5 * (level - 1), {});
	case BerserkSkill:     return damage(150 + 15 * (level - 1), {}) + "\n" + CWhite + Bullet + "Magic damage, no defense for " + CBlue + Seconds(75 - (std::min)(110 * level / (level + 6) * 50 / 100, 50));
	case ThrowMasterySkill:
		return "\n" + CWhite + Bullet + "Damage: " + SignedValue(28 + 5 * (level - 1), "%") + "\n" + CWhite + Bullet + "Attack Rating: " + SignedValue(44 + 8 * (level - 1), "%")
			+ "\n" + CWhite + Bullet + "Critical Hit: " + CBlue + Num(35 * (110 * level / (level + 6)) / 100) + "%" + CWhite + " chance"
			+ "\n" + CWhite + Bullet + "Throws pierce: " + CBlue + Num(55 * (110 * level / (level + 6)) / 100) + "%" + CWhite + " chance";   // the Merc Bundle's plugin gives him that part
	case SpeedSkill:       return "\n" + CWhite + Bullet + "Faster Run/Walk: " + SignedValue(7 + 43 * (110 * level / (level + 6)) / 100, "%");
	case WarCrySkill: {
		static constexpr int Steps[5] = { 8, 9, 10, 12, 14 };
		const int own = MercOwnLevel(146), low = static_cast<int>(LevelValue(30, Steps, level)), high = static_cast<int>(LevelValue(40, Steps, level));
		std::string text = "\n" + CWhite + Bullet + "Damage: " + Range(low * (100 + 6 * own) / 100, high * (100 + 6 * own) / 100);
		if (own > 0) text += "\n" + CGrey + "Base (level " + Num(level) + "): " + CWhite + Range(low, high) + MercSynergyLine(146, own, 6);
		return text + "\n" + CWhite + Bullet + "Stuns for " + CBlue + Seconds(25 + 5 * (level - 1));
	}
	case FireMasterySkill:
	case LightningMasterySkill:
		return "\n" + CWhite + Bullet + (id == FireMasterySkill ? "Fire" : "Lightning") + " Skill Damage: " + SignedValue(MercMasteryPercent(id, level), "%");
	case ColdMasterySkill: return "\n" + CWhite + Bullet + "Enemy Cold Resistance: " + CBlue + "-" + Num(20 + 5 * (level - 1)) + "%";
	case DimVisionSkill:   return "\n" + CWhite + Bullet + "Enemies see only what stands next to them\n" + CWhite + Bullet + "Duration: " + CBlue + Seconds(175 + 50 * (level - 1)) + yards + Tenths((level + 3) * 20 / 3) + " yards";
	case StaticFieldSkill: return "\n" + CWhite + Bullet + "Weakens enemies by " + CBlue + "25%" + yards + Tenths((level + 4) * 20 / 3) + " yards";
	case LifeTapSkill:     return "\n" + CWhite + Bullet + "Duration: " + CBlue + Seconds(400 + 60 * (level - 1)) + yards + Tenths((level + 3) * 20 / 3) + " yards";
	default:               return std::string();
	}
}

static auto MercSpeedLines(int cls, int mode) -> std::string {
	const bool cast = mode == 7;
	const MercAnim* anim = nullptr;
	if (cast && cls > 561) cls = 359;   // the Merc Bundle's Act 4 mercenary is made from the Iron Wolf's row, animation too
	for (const MercAnim& a : MercAnims) if (a.cls == cls && a.mode == mode) anim = &a;
	if (anim == nullptr) return std::string();
	int wsm = 0;
	if (!cast) {
		void* items[16] {};
		std::uint32_t codes[16] {};
		const int count = NativeMercItems(items, codes, 16);
		for (int i = 0; i < count; ++i) if (const WeaponData* w = FindWeapon(codes[i]); w != nullptr) { wsm = w->wsm; break; }
	}
	const int stat = cast ? 105 : 93, gear = MercStat(stat), attackRate = cast ? 0 : MercStat(68);
	const int aura = attackRate > 0 ? attackRate - 100 + wsm : 0;   // the stat holds 100 - weapon speed + skills, as the player's
	const auto rate = [&](int percent) { return std::clamp((percent > -120 ? percent * 120 / (120 + percent) : -85) - wsm + aura, -85, 75); };
	const auto frames = [&](int percent) {
		const int speed = 256 * (100 + rate(percent)) / 100;
		return (256 * anim->fpd + speed - 1) / speed - anim->minus;
	};
	const int now = frames(gear);
	std::string text = "\n" + CWhite + Bullet + (cast ? "Cast Speed: " : "Attack Speed: ") + Num(now) + " frames" + (anim->hits > 1 ? " for " + Num(anim->hits) + " hits" : std::string());
	if (aura != 0) {
		// auras with attack speed by name (stat 68 itself does not say whose it is)
		static constexpr struct { int state; const char* name; } Sources[] = { { 49, "Fanaticism" }, { 94, "Frenzy" }, { 60, "Decrepify" }, { 129, "Combat Shrine" } };
		std::vector<Part> parts;
		int known = 0;
		for (const auto& one : Sources) {
			std::int32_t raw = 0;
			if (!NativeStateActive(one.state, true) || !NativeStateStat(one.state, 68, raw, true) || raw == 0) continue;
			if (raw > 0xFFFF || raw < -0xFFFF) raw >>= 16;
			parts.push_back({ one.name, raw, std::string() });
			known += raw;
		}
		if (known != aura) parts = parts.empty() ? std::vector<Part> { { "Skills and auras", aura, "grey" } } : [&] { parts.push_back({ "Other", aura - known, "grey" }); return parts; }();
		text += StateLines(parts, "%");
	}
	text += "\n" + CGold + "Items: " + ValueColour(gear) + Plus(gear) + "%" + SlotNames(MercItemParts(stat));
	for (int percent = gear + 1; percent <= 1000 && rate(percent - 1) < 75; ++percent) {
		if (frames(percent) < now) return text + "\n" + CGrey + Num(frames(percent)) + " frames at " + Num(percent - gear) + "% more " + (cast ? "cast speed" : "item IAS");
	}
	return text + "\n" + CGrey + (cast ? "Fastest cast reached" : "Fastest attack reached");
}

auto MercSkillTooltip(int icon) -> std::string {
	const auto [id, mode] = MercSkillAt(icon);
	std::int32_t level = 0, own = 0, cls = 0;
	if (id == 0 || !NativeMercSkillLevel(id, level, own) || level <= 0 || !NativeMercClass(cls)) return std::string();
	SpellData plain {};
	const SpellData* s = nullptr;
	for (const SpellData& one : Spells) if (one.id == id) s = &one;
	if (s == nullptr) {   // a weapon skill or a passive
		static constexpr struct { int id, classId, tab; } Places[] = { { JabSkill, 0, 2 }, { BashSkill, 4, 0 }, { StunSkill, 4, 0 }, { IronSkinSkill, 4, 1 }, { PrayerSkill, 3, 2 }, { LifeTapSkill, 2, 0 },
			{ FendSkill, 0, 2 }, { PierceSkill, 0, 1 }, { FireMasterySkill, 1, 0 }, { LightningMasterySkill, 1, 1 }, { ColdMasterySkill, 1, 2 }, { DimVisionSkill, 2, 0 },
			{ MagicArrowSkill, 0, 0 }, { StrafeSkill, 0, 0 }, { ThrowMasterySkill, 4, 1 }, { DoubleThrowSkill, 4, 0 }, { SpeedSkill, 4, 1 }, { WhirlwindSkill, 4, 0 }, { BerserkSkill, 4, 0 } };
		plain.id = id;
		plain.classId = plain.tab = -1;
		for (const auto& p : Places) if (p.id == id) { plain.classId = p.classId; plain.tab = p.tab; }
		s = &plain;
	}
	static std::string name;
	name = s == &plain || s->name == nullptr ? SkillNameOf(id) : s->name;
	plain.name = name.c_str();
	struct Merc { Merc() { describingMerc = true; } ~Merc() { describingMerc = false; } } const merc;
	std::string text = CWhite + name + ": Level " + Num(level) + MercLevelLines(*s, level, own);
	const ElementInfo* element = SpellElement(s->element);
	const std::string values = MercPlainLines(id, level);
	if (!values.empty()) text += values;
	else if (s->aura != 0) text += AuraBody(*s, level);
	else if (element != nullptr && s->eMax > 0) text += MercElementLines(*s, *element, level);
	for (const MercToHit& hit : MercToHits) if (hit.skillId == id) text += "\n" + CWhite + Bullet + "Attack Rating: " + SignedValue(hit.base + hit.perLevel * (level - 1), "%");
	if (!MercPassive(id)) text += MercSpeedLines(cls, mode);
	return text;
}
