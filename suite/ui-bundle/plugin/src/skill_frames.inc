// ---- frames for skills with their own animation + cast frames by weapon -------------------------
// Included by stat_tooltips.cpp.
// Sources: vanilla animdata.d2 (generated once into anim_frames.inc: frames per direction, animation speed, action frame),
// formulas from Maxroll "Attack Speed" and the D2R IAS calculator reference (d2r-tools.com/ias/calculations):
//   speed  = floor(animSpeed x (100 + EIAS) / 100), EIAS = item EIAS - WSM + skill IAS (+ skill penalty), clamped -85..75
//   normal = ceil(256 x (FPD - start) / speed) - 1
//   sequence / special (no -1): ceil(256 x FPD / speed); Jab, Impale, Fists of Fire, Claws of Thunder, Blades of Ice, Dragon Claw,
//            Frenzy, Double Throw: skill IAS -30; Double Swing +20; Dragon Tail -40
//   rollback (Zeal 100%, Dragon Talon 100%, Strafe 50%, Fend 60%; VERIFIED vs Amazon Basin tables: Zeal PA 1HS 7/7/14, Strafe AM bow
//            EIAS 0 6/3/10, Fend AM 2HT EIAS -21 12/9/17 and 1HT 9/8/15 - d2r-tools says Fend 30%, which does NOT match): hit n = ceil(256 x (actionFrame - rollback) / speed),
//            rollback(n+1) = trunc(trunc((256 x rollback(n) + speed x hit(n)) / 256) x (100 - factor) / 100);
//            last hit = ceil(256 x (FPD - rollback) / speed) - 1
//   Whirlwind (2.4.3+, all IAS): floor(256 x (actionFrame - start) / speed) between hits (Barbarian 2HS = 1HS)
//   cast   = ceil(256 x FPD / floor(animSpeed x (100 + EFCR) / 100)) - 1 with the class's SC animation for the weapon,
//            EFCR = 120 x FCR / (120 + FCR), max 75 (reproduces Maxroll's Amazon bow table 19..11 exactly)

static auto FramesLower(const std::string& text) -> std::string {
	std::string out = text;
	for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return out;
}

struct AnimFrames { const char* classCode; const char* mode; const char* wclass; int fpd, animSpeed, action; };
static constexpr AnimFrames AnimTable[] = {
#include "anim_frames.inc"
};

static auto FindAnimFrames(const char* classCode, const char* mode, const std::string& wclass) -> const AnimFrames* {
	for (const AnimFrames& a : AnimTable) {
		if (std::strcmp(a.classCode, classCode) == 0 && std::strcmp(a.mode, mode) == 0 && wclass == a.wclass) return &a;
	}
	return nullptr;
}

// Druid form from the active state: 0 none, 1 werewolf (139), 2 werebear (140).
static auto DruidForm(const ClassInfo* cls) -> int {
	if (cls == nullptr || std::string(cls->animCode) != "DZ") return 0;
	if (NativeStateActive(140)) return 2;
	if (NativeStateActive(139)) return 1;
	return 0;
}

// Animation speed in a form (D2Planner): druid A1 speed for the weapon x accel / 100 x form A1 frames / druid A1 frames.
static auto FormSpeed(const AttackSetup& setup, int form, int ias) -> int {
	const AnimFrames* human = FindAnimFrames("DZ", "A1", setup.wclass);
	if (human == nullptr) human = FindAnimFrames("DZ", "A1", "HTH");
	const AnimFrames* formA1 = FindAnimFrames(form == 2 ? "TG" : "40", "A1", "HTH");
	if (human == nullptr || formA1 == nullptr || human->fpd <= 0) return 256;
	int accel = 100 + skillIas - setup.wsm + EffectiveItemIas(ias);
	accel = accel < 15 ? 15 : (accel > 250 ? 250 : accel);
	const long long u = static_cast<long long>(human->animSpeed) * accel / 100;
	const int speed = static_cast<int>(u * formA1->fpd / human->fpd);
	return speed > 0 ? speed : 1;
}

// Normal attack frames in a form + the item IAS for the next breakpoint (-1 = fastest). Used by the Attack Speed box too.
static auto FormAttackFrames(const AttackSetup& setup, int form, int ias, int& nextIas, int& nextFrames) -> int {
	const AnimFrames* formA1 = FindAnimFrames(form == 2 ? "TG" : "40", "A1", "HTH");
	nextIas = -1;
	nextFrames = 0;
	if (formA1 == nullptr) return 0;
	auto at = [&](int test) { const long long sp = FormSpeed(setup, form, test); return static_cast<int>((256LL * formA1->fpd + sp - 1) / sp) - 1; };
	const int now = at(ias);
	for (int test = ias + 1; test <= ias + 400; ++test) {
		const int v = at(test);
		if (v < now) { nextIas = test; nextFrames = v; break; }
	}
	return now;
}

static auto ClampEias(int eias, int low = -85, int high = 75) -> int {
	return eias < low ? low : (eias > high ? high : eias);
}

// Speed increase for item IAS `ias` (weapon IAS included), plus a skill's own IAS change.
static auto SkillSpeed(int animSpeed, int wsm, int ias, int skillChange) -> int {
	return animSpeed * (100 + ClampEias(EffectiveItemIas(ias) - wsm + skillIas + skillChange)) / 100;
}

static auto CeilDiv(long long a, long long b) -> int {
	return b <= 0 ? 99 : static_cast<int>((a + b - 1) / b);
}

struct RollbackHits { int first = 0, middleA = 0, middleB = 0, last = 0; };

// First hit, the two alternating middle hits (equal for Zeal / Dragon Talon) and the last hit.
static auto Rollback(int action, int fpd, int start, int speed, int factor) -> RollbackHits {
	RollbackHits h;
	if (speed <= 0) return h;
	int rollback = start;
	int hits[6] {};
	for (int i = 0; i < 6; ++i) {
		hits[i] = CeilDiv(256LL * (action - rollback), speed);
		rollback = static_cast<int>((static_cast<long long>(256 * rollback) + static_cast<long long>(speed) * hits[i]) / 256 * (100 - factor) / 100);
	}
	h.first = hits[0];
	h.middleA = hits[2];
	h.middleB = hits[3];
	h.last = CeilDiv(256LL * (fpd - rollback), speed) - 1;
	return h;
}

static auto RollbackText(const RollbackHits& h) -> std::string {
	const std::string middle = h.middleA == h.middleB ? Num(h.middleA) : Num(h.middleA) + "/" + Num(h.middleB);
	return CWhite + "First " + CBlue + Num(h.first) + CGrey + " · " + CWhite + "middle " + CBlue + middle + CGrey + " · " + CWhite
		+ "last " + CBlue + Num(h.last) + CWhite + " frames";
}

// "N frames at X% more item IAS" for any frames(ias) function; empty when none within reach.
template <typename F>
static auto NextIasLine(int ias, int now, F frames, const std::string& what) -> std::string {
	for (int test = ias + 1; test <= ias + 400; ++test) {
		const int value = frames(test);
		if (value < now) return "\n" + CGrey + what + Num(value) + " frames at " + Num(test - ias) + "% more item IAS";
	}
	return "\n" + CGrey + "Fastest reached";
}

// Attack speed lines for skills with their own animation; empty string = not known (caller shows "Frames for <skill> are not known yet").
static auto SpecialAttackLines(const std::string& skillName, const AttackSetup& setup, const Totals& totals, const ClassInfo* cls) -> std::string {
	if (cls == nullptr || !setup.valid) return std::string();
	std::string s = FramesLower(skillName);
	if (s == "thunder claws") s = "claws of thunder";  // window title ("str alt")
	const char* code = cls->animCode;
	const int ias = setup.dual ? totals.attackSpeed - totals.offhandIas : totals.attackSpeed;  // off-hand IAS never counts here
	const int wsm = setup.wsm;
	const AnimFrames* a1 = FindAnimFrames(code, "A1", setup.wclass);

	// Rollback skills.
	struct Roll { const char* name; int factor; };
	for (const Roll& r : { Roll { "zeal", 100 }, Roll { "strafe", 50 }, Roll { "fend", 30 }, Roll { "dragon talon", 100 } }) {  // Fend 30 = skills.txt Param2 (D2Planner)
		if (s != r.name) continue;
		const bool kick = s == "dragon talon";
		const AnimFrames* anim = kick ? FindAnimFrames(code, "KK", setup.wclass) : a1;
		if (anim == nullptr || anim->action <= 0) return std::string();
		const int start = kick ? 0 : setup.start;
		auto at = [&](int test) { return Rollback(anim->action, anim->fpd, start, SkillSpeed(anim->animSpeed, wsm, test, 0), r.factor); };
		const RollbackHits now = at(ias);
		std::string text = "\n" + RollbackText(now);
		for (int test = ias + 1; test <= ias + 400; ++test) {
			const RollbackHits h = at(test);
			if (h.middleA + h.middleB < now.middleA + now.middleB) {
				return text + "\n" + CGrey + "Middle hits " + (h.middleA == h.middleB ? Num(h.middleA) : Num(h.middleA) + "/" + Num(h.middleB))
					+ " frames at " + Num(test - ias) + "% more item IAS";
			}
		}
		return text + "\n" + CGrey + "Fastest middle hits reached";
	}

	// Sequence skills (no -1, own frame count, skill IAS change).
	struct Seq { const char* name; int change; };
	const bool thrust = setup.wclass == "1HT" || setup.wclass == "2HT";
	const bool clawOrFist = setup.wclass == "HT1" || setup.wclass == "HTH";
	for (const Seq& q : { Seq { "jab", -30 }, Seq { "impale", -30 }, Seq { "fists of fire", -30 }, Seq { "claws of thunder", -30 },
		Seq { "blades of ice", -30 }, Seq { "dragon claw", -30 }, Seq { "double swing", 20 }, Seq { "double throw", -30 }, Seq { "frenzy", -30 } }) {
		if (s != q.name) continue;
		int fpd = 17;
		if (s == "jab" || s == "impale") fpd = thrust ? 18 : 21;
		else if (s == "double throw") fpd = 12;
		else if (s != "double swing" && s != "frenzy") fpd = clawOrFist && !setup.dual ? 12 : 16;
		const bool twoHits = s == "double swing" || s == "double throw" || s == "frenzy";
		// Double Swing / Double Throw / Frenzy (Maxroll "VInc"): speed = 256 x (100 + change + attack speed) / 100 with the WHOLE
		// attack speed (all item IAS incl. the off-hand weapon, the window's Attack Speed box), NOT capped at 75 - VInc 15..175.
		// VERIFIED vs D2Planner (Skorbis 2026-11-21): Double Throw EIAS 13 -> 15, 30 -> 12, 64 -> 9, 80 -> 8, 102 -> 7 frames.
		auto at = [&](int test) {
			if (!twoHits) return CeilDiv(256LL * fpd, SkillSpeed(256, wsm, test, q.change));
			int vinc = 100 + q.change + EffectiveItemIas(test) - wsm + skillIas;
			vinc = vinc < 15 ? 15 : (vinc > 175 ? 175 : vinc);
			return CeilDiv(256LL * fpd, 256 * vinc / 100);
		};
		const int baseIas = twoHits ? totals.attackSpeed : ias;
		auto atTotal = [&](int test) { return at(test); };
		const int now = at(baseIas);
		std::string text = "\n" + CWhite + Num(now) + " frames" + (twoHits ? CGrey + " for both hits (" + FormatHalf(now) + " per hit)" : std::string());
		return text + NextIasLine(baseIas, now, atTotal, "");
	}

	// Smite (shield bash S1), Dragon Tail (kick, -40).
	if (s == "smite" || s == "dragon tail") {
		const AnimFrames* anim = FindAnimFrames(code, s == "smite" ? "S1" : "KK", setup.wclass);
		if (anim == nullptr) return std::string();
		const int change = s == "dragon tail" ? -40 : 0;
		// -1 like every non-sequence animation (D2Planner generic formula; was "no -1").
		auto at = [&](int test) { return CeilDiv(256LL * anim->fpd, SkillSpeed(anim->animSpeed, wsm, test, change)) - 1; };
		const int now = at(ias);
		return "\n" + CWhite + Num(now) + " frames" + NextIasLine(ias, now, at, "");
	}

	// Whirlwind (D2Planner): fixed hit cycle per weapon class - 7 frames at speed 256, two-handed thrust / staff class 9,
	// claws 6 at 208: hits every ceil(256 x n / floor(speed x accel / 100)) - 1 frames.
	if (s == "whirlwind") {
		int n = 7, base = 256;
		if (setup.wclass == "2HT" || setup.wclass == "STF") n = 9;
		else if (setup.wclass == "HT1" || setup.wclass == "HT2") { n = 6; base = 208; }
		auto at = [&](int test) { return CeilDiv(256LL * n, SkillSpeed(base, wsm, test, 0)) - 1; };
		const int now = at(ias);
		return "\n" + CWhite + "Hits every " + CBlue + Num(now) + CWhite + " frames" + NextIasLine(ias, now, at, "Every ");
	}

	// D2Planner (maxroll.gg/d2/d2planner) - sequence table (d2common, per weapon class hth 1ht 2ht 1hs 2hs bow xbw stf
	// 1js 1jt 1ss 1st ht1 ht2: length, action frames), throws, wereform skills.
	static const char* SeqClasses[] = { "HTH", "1HT", "2HT", "1HS", "2HS", "BOW", "XBW", "STF", "1JS", "1JT", "1SS", "1ST", "HT1", "HT2" };
	int classIndex = 0;
	{
		std::string w = setup.wclass;
		if (setup.dual) w = (w == "HT1" || w == "HT2") ? std::string("HT2") : std::string("1SS");
		for (int i = 0; i < 14; ++i) if (w == SeqClasses[i]) classIndex = i;
	}
	struct SeqRow { int len, hit; };
	auto seqFrames = [&](const SeqRow (&rows)[14], int change, bool usesIas, const char* label) -> std::string {
		const SeqRow r = rows[classIndex];
		auto at = [&](int test) { return CeilDiv(256LL * r.len, usesIas ? SkillSpeed(256, wsm, test, change) : 256); };
		auto hitAt = [&](int test) { return CeilDiv(256LL * r.hit, usesIas ? SkillSpeed(256, wsm, test, change) : 256); };
		const int now = at(ias);
		std::string text = "\n" + CWhite + Num(now) + " frames" + CGrey + " (" + label + " at frame " + Num(hitAt(ias)) + ")";
		if (!usesIas) return text + "\n" + CGrey + "Attack speed does not change it";
		return text + NextIasLine(ias, now, at, "");
	};
	// Fixed sequences (type null in D2Planner): attack speed does not change them.
	if (s == "leap attack") {
		static const SeqRow rows[14] = { { 22, 16 }, { 25, 16 }, { 28, 18 }, { 25, 16 }, { 27, 17 }, { 22, 16 }, { 22, 16 }, { 28, 18 },
			{ 22, 16 }, { 22, 16 }, { 22, 16 }, { 22, 16 }, { 22, 16 }, { 22, 16 } };
		return seqFrames(rows, 0, false, "landing hit");
	}
	if (s == "charge") {
		static const SeqRow rows[14] = { { 15, 11 }, { 15, 11 }, { 15, 11 }, { 15, 11 }, { 15, 11 }, { 15, 11 }, { 15, 11 }, { 15, 11 },
			{ 15, 11 }, { 15, 11 }, { 15, 11 }, { 15, 11 }, { 15, 11 }, { 15, 11 } };
		return seqFrames(rows, 0, false, "hit") + "\n" + CGrey + "Plus the run to the target";
	}
	if (s == "dragon flight") {
		static const SeqRow rows[14] = { { 23, 14 }, { 23, 14 }, { 23, 14 }, { 23, 14 }, { 23, 14 }, { 23, 14 }, { 23, 14 }, { 23, 14 },
			{ 23, 14 }, { 23, 14 }, { 23, 14 }, { 23, 14 }, { 23, 14 }, { 23, 14 } };
		return seqFrames(rows, 0, false, "kick");
	}
	if (s == "blade fury") return "\n" + CWhite + "A blade every " + CBlue + "6" + CWhite + " frames" + "\n" + CGrey + "Attack speed does not change it";
	// Sequences with attack speed (-30 like all sequences, no -1).
	if (s == "cleave") {
		static const SeqRow rows[14] = { { 19, 12 }, { 16, 9 }, { 20, 10 }, { 16, 9 }, { 18, 10 }, { 19, 12 }, { 19, 12 }, { 22, 10 },
			{ 19, 12 }, { 19, 12 }, { 19, 12 }, { 19, 12 }, { 19, 12 }, { 19, 12 } };
		return seqFrames(rows, -30, true, "hit");
	}
	if (s == "mirrored blades") {
		static const SeqRow rows[14] = { { 17, 12 }, { 16, 10 }, { 21, 11 }, { 16, 10 }, { 19, 12 }, { 18, 11 }, { 18, 11 }, { 17, 8 },
			{ 16, 10 }, { 16, 10 }, { 16, 10 }, { 16, 10 }, { 17, 12 }, { 17, 12 } };
		return seqFrames(rows, -30, true, "blades");
	}
	// Throw skills use the throw animation (TH), not the normal attack.
	if (s == "lightning fury" || s == "plague javelin" || s == "poison javelin" || s == "lightning bolt") {
		const AnimFrames* th = FindAnimFrames(code, "TH", setup.wclass);
		if (th == nullptr) th = FindAnimFrames(code, "TH", "HTH");
		if (th == nullptr) return std::string();
		auto at = [&](int test) { return CeilDiv(256LL * th->fpd, SkillSpeed(th->animSpeed, wsm, test, 0)) - 1; };
		const int now = at(ias);
		return "\n" + CWhite + Num(now) + " frames" + CGrey + " (throw)" + NextIasLine(ias, now, at, "");
	}
	// Druid forms (2.4+, D2Planner patch formula): the druid's own A1 animation speed for the weapon, scaled by form A1 frames /
	// druid A1 frames; accel up to 250 (EIAS 150). Fury = werewolf rollback 70% (5 hits); Rabies / Hunger = bite (form S3).
	// werebear too (state 140, TG: A1 12 frames, S3 10), and every other attack in a form (Maul, Feral Rage, Fire Claws,
	// plain attack) uses the form's A1 - before, Hunger in werebear form used the werewolf bite and normal attacks the human table.
	const int form = DruidForm(cls);
	if (s == "fury" || s == "rabies" || s == "hunger" || form != 0) {
		const int useForm = form != 0 ? form : 1;   // skill picked in human form: werewolf numbers (the skills need a form)
		const char* formCode = useForm == 2 ? "TG" : "40";
		const char* formName = useForm == 2 ? "werebear" : "werewolf";
		const AnimFrames* formA1 = FindAnimFrames(formCode, "A1", "HTH");
		const AnimFrames* bite = FindAnimFrames(formCode, "S3", "HTH");
		if (formA1 == nullptr) return std::string();
		auto speedAt = [&](int test) { return FormSpeed(setup, useForm, test); };
		if (s == "rabies" || s == "hunger") {
			if (bite == nullptr) return std::string();
			auto at = [&](int test) { return CeilDiv(256LL * bite->fpd, speedAt(test)) - 1; };
			const int now = at(ias);
			return "\n" + CWhite + Num(now) + " frames" + CGrey + " (" + formName + " bite)" + NextIasLine(ias, now, at, "");
		}
		if (s == "fury") {
			auto at = [&](int test) { return Rollback(formA1->action, formA1->fpd, 0, speedAt(test), 70); };
			const RollbackHits now = at(ias);
			std::string text = "\n" + RollbackText(now);
			for (int test = ias + 1; test <= ias + 400; ++test) {
				const RollbackHits h = at(test);
				if (h.middleA + h.middleB < now.middleA + now.middleB) {
					return text + "\n" + CGrey + "Middle hits " + (h.middleA == h.middleB ? Num(h.middleA) : Num(h.middleA) + "/" + Num(h.middleB))
						+ " frames at " + Num(test - ias) + "% more item IAS";
				}
			}
			return text + "\n" + CGrey + "Fastest middle hits reached";
		}
		// Any other attack in a form: the form's A1.
		auto at = [&](int test) { return CeilDiv(256LL * formA1->fpd, speedAt(test)) - 1; };
		const int now = at(ias);
		return "\n" + CWhite + Num(now) + " frames" + CGrey + " (" + formName + " attack)" + NextIasLine(ias, now, at, "");
	}

	// Charge-ups (Tiger Strike, Cobra Strike, Phoenix Strike) and Multiple Shot use the normal attack.
	for (const char* normal : { "tiger strike", "cobra strike", "phoenix strike", "multiple shot" }) {
		if (s == normal) return "normal";
	}
	return std::string();
}

// Cast frames for a spell: the class's cast animation for the held weapon (Lightning / Chain Lightning and the Druid forms keep
// their tables). Returns frames now, and the next breakpoint (frames + FCR needed) or -1.
static auto CastFramesByWeapon(const ClassInfo* cls, const std::string& wclass, int fcr, int& nextFrames, int& nextFcr, int* actionOut = nullptr) -> int {
	nextFrames = nextFcr = -1;
	if (cls == nullptr) return -1;
	const AnimFrames* sc = FindAnimFrames(cls->animCode, "SC", wclass);
	if (sc == nullptr) sc = FindAnimFrames(cls->animCode, "SC", "HTH");
	if (sc == nullptr) return -1;
	auto at = [&](int test) {
		int e = test <= -100 ? -100 : 120 * test / (120 + test);
		if (e > 75) e = 75;
		return CeilDiv(256LL * sc->fpd, sc->animSpeed * (100 + e) / 100) - 1;
	};
	const int now = at(fcr);
	if (actionOut != nullptr) {  // action frame of the cast (for cooldowns)
		int e = fcr <= -100 ? -100 : 120 * fcr / (120 + fcr);
		if (e > 75) e = 75;
		*actionOut = CeilDiv(256LL * sc->action, sc->animSpeed * (100 + e) / 100);
	}
	for (int test = fcr + 1; test <= fcr + 1000; ++test) {
		const int value = at(test);
		if (value < now) { nextFrames = value; nextFcr = test; break; }
		if (120 * test / (120 + test) >= 75) break;
	}
	return now;
}

// Trap laying: 8 frames at half animation speed (128), attack speed, -1 (assassin S2 animation, D2Planner).
// skill cooldowns (skills.txt localdelay, frames; generated from the table). The next cast can start once the cooldown has run
// from the action frame - D2Planner: Shock Web 5 + 15 = 20, Blade Sentinel 5 + 25 = 30, Flame Wave 6 + 15 = 21 frames.
struct SkillDelay { int id, frames; };
static constexpr SkillDelay SkillDelays[] = {
#include "skill_delay.inc"
};
static auto SkillCooldown(int skillId) -> int {
	for (const SkillDelay& d : SkillDelays) if (d.id == skillId) return d.frames;
	return 0;
}
// "Cooldown 0.6s (15 frames)" + "One cast every N frames" when the cooldown is longer than the animation; empty without one.
static auto CooldownLines(int skillId, int actionFrame, int animFrames) -> std::string {
	const int delay = SkillCooldown(skillId);
	if (delay <= 0) return std::string();
	std::string text = "\n" + CWhite + Bullet + "Cooldown: " + CBlue + Tenths(delay * 10 / 25) + "s" + CGrey + " (" + Num(delay) + " frames)";
	if (actionFrame >= 0 && actionFrame + delay > animFrames) {  // -1 = action frame not known (FCR tables)
		text += "\n" + CWhite + Bullet + "One cast every " + CBlue + Num(actionFrame + delay) + CWhite + " frames" + CGrey + " (action at frame "
			+ Num(actionFrame) + " + cooldown)";
	}
	return text;
}

static auto TrapLines(const AttackSetup& setup, const Totals& totals, int skillId = 0) -> std::string {
	const int ias = totals.attackSpeed;
	auto at = [&](int test) { return CeilDiv(256LL * 8, SkillSpeed(128, setup.wsm, test, 0)) - 1; };  // -1 (D2Planner S2)
	const int now = at(ias);
	const int action = CeilDiv(256LL * 4, SkillSpeed(128, setup.wsm, ias, 0));  // S2 action frame 4
	return "\n" + CWhite + Bullet + "Laying speed: " + CBlue + Num(now) + CWhite + " frames" + CGrey + " (attack speed)" + NextIasLine(ias, now, at, "")
		+ CooldownLines(skillId, action, now);
}
