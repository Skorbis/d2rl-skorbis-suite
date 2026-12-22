// ---------- pages_characters.js: top tab "Characters" ----------
// Breakpoints (Cast Speed, Hit Recovery, Block Recovery, Attack Speed) + Class Stats. Breakpoint values = vanilla (hand-entered,
// same as the Skorbis breakpoint plugin + PD2 wiki); attack frames from data/attack_anim.json (the plugin's weapon_data.h);
// class stats from charstats.txt as the mods above left it.
const CHSUB = [['Breakpoints', 'SkorbisWikiChCast'], ['Class Stats', 'SkorbisWikiChStats'], ['Mercenaries', 'SkorbisWikiMeGeneral']];   // + Mercenaries
const CHTHIRD = [['Cast Speed', 'SkorbisWikiChCast'], ['Hit Recovery', 'SkorbisWikiChHit'], ['Block Recovery', 'SkorbisWikiChBlock'], ['Attack Speed', 'SkorbisWikiChAttack']];

function bp_rows(spec, hi, lo) {
  return spec.map(s => {
    if (s[0] === 'SUB' || (s.length > 1 && s[1] === 'NOTE')) return s;
    const [lab, first, vals] = s, cells = new Array(hi - lo + 1).fill('');
    vals.forEach((v, i) => { cells[hi - (first - i)] = String(v); });
    return [lab, cells];
  });
}
const NEC_FCR = [0, 9, 18, 30, 48, 75, 125];
const FCR = [['Amazon', 19, [0, 7, 14, 22, 32, 48, 68, 99, 152]], ['Assassin', 16, [0, 8, 16, 27, 42, 65, 102, 174]], ['Barbarian', 13, [0, 9, 20, 37, 63, 105, 200]],
  ['Druid', 18, [0, 4, 10, 19, 30, 46, 68, 99, 163]], ['Druid - Werebear', 16, [0, 7, 15, 26, 40, 63, 99, 163]], ['Druid - Werewolf', 16, [0, 6, 14, 26, 40, 60, 95, 157]],
  ['Necromancer', 15, NEC_FCR], ['Paladin', 15, NEC_FCR], ['Sorceress', 13, [0, 9, 20, 37, 63, 105, 200]],
  ['Sorceress - Lightning *', 19, [0, 7, 15, 23, 35, 52, 78, 117, 194]], ['Warlock', 15, NEC_FCR],
  ['SUB', 'Mercenaries'], ['Act 3 - Iron Wolf', 17, [0, 8, 15, 26, 39, 58, 86, 138]]];
const SOR_FHR = [0, 5, 9, 14, 20, 30, 42, 60, 86, 142, 280], NEC_FHR = [0, 5, 10, 16, 26, 39, 56, 86, 152, 377], AMA_FHR = [0, 6, 13, 20, 32, 52, 86, 174, 600];
const BAR_FHR = [0, 7, 15, 27, 48, 86, 200];
const FHR = [['Amazon', 11, AMA_FHR], ['Assassin', 9, BAR_FHR], ['Barbarian', 9, BAR_FHR],
  ['Druid - 1H Swinging *', 14, [0, 3, 7, 13, 19, 29, 42, 63, 99, 174, 456]], ['Druid - Other Weapons', 13, NEC_FHR],
  ['Druid - Werebear', 13, [0, 5, 10, 16, 24, 37, 54, 86, 152, 360]], ['Druid - Werewolf', 7, [0, 9, 20, 42, 86, 280]],
  ['Necromancer', 13, NEC_FHR], ['Paladin', 9, BAR_FHR], ['Paladin - Spear, Staff', 13, [0, 3, 7, 13, 20, 32, 48, 75, 120, 280]],
  ['Sorceress', 15, SOR_FHR], ['Warlock', 13, NEC_FHR],
  ['SUB', 'Mercenaries'], ['Act 1 - Rogue', 11, AMA_FHR], ['Act 2 - Desert Mercenary', 15, SOR_FHR],   // the game's merc window names
  ['Act 3 - Iron Wolf', 17, [0, 5, 8, 13, 18, 24, 32, 46, 63, 86, 133, 232, 600]],
  ['Act 5 - Barbarian', 'NOTE', 'No hit recovery animation - never interrupted when hit']];
const NEC_FBR = [0, 6, 13, 20, 32, 52, 86, 174, 600], PAL_FBR = [0, 13, 32, 86, 600];
const FBR = [['Amazon - 1H Swinging *', 17, [0, 4, 6, 11, 15, 23, 29, 40, 56, 80, 120, 200, 480]], ['Amazon - Other Weapons', 5, PAL_FBR],
  ['Assassin', 5, PAL_FBR], ['Barbarian', 7, [0, 9, 20, 42, 86, 280]],
  ['Druid', 11, NEC_FBR], ['Druid - Werebear', 12, [0, 5, 10, 16, 27, 40, 65, 109, 223]], ['Druid - Werewolf', 9, [0, 7, 15, 27, 48, 86, 200]],
  ['Necromancer', 11, NEC_FBR], ['Paladin', 5, PAL_FBR], ['Paladin - Holy Shield', 2, [0, 86]],
  ['Sorceress', 9, [0, 7, 15, 27, 48, 86, 200]], ['Warlock', 11, NEC_FBR],
  ['SUB', 'Mercenaries'], ['Act 1 - Rogue', 'NOTE', 'Cannot block - no shield'],      // the other mercs too
  ['Act 2 - Desert Mercenary', 'NOTE', 'Cannot block - no shield (spears and polearms)'],
  ['Act 3 - Iron Wolf', 'NOTE', 'Cannot block - no block animation, even with a shield'],
  ['Act 5 - Barbarian', 'NOTE', 'Cannot block - no shield']];
const SWING = '* 1H Swinging: one-handed axes, maces, swords, scepters, wands, orbs, throwing axes';
const SWING2 = 'and two-handed swords in one hand (not daggers, javelins or claws)';
const frames_hdr = (hi, lo) => { const o = []; for (let f = hi; f >= lo; f--) o.push(String(f)); return o; };
const CH_INTRO = ['The game runs at 25 frames per second: a bonus only helps at the next breakpoint.',
  'Each value = the bonus in % for that many frames.'];
const CH_FOOT = 'Skills, Auras and Curses not counted. Yours: hover the Character window.';

// ---- attack speed: frames of the standard attack (A1, A2 when different) ----
const CLS = [['Amazon', 'AM', true], ['Assassin', 'AI', false], ['Barbarian', 'BA', false], ['Druid', 'DZ', false], ['Necromancer', 'NE', false],
  ['Paladin', 'PA', false], ['Sorceress', 'SO', true], ['Warlock', 'WK', false]];
const WCOLS = ['HTH', '1HS', '1HT', '2HS', '2HT', 'STF', 'BOW', 'XBW', 'HT1'];
const WHEAD = ['Unarmed', ['One-Handed', ['Swing', 'Thrust']], ['Two-Handed', ['Sword', 'Thrust', 'Other']], ['Ranged', ['Bow', 'Crossbow']], 'Claw'];
const start_frame = (late, w) => !late ? 0 : w === 'HTH' ? 1 : ['1HS', '1HT', '2HS', '2HT', 'STF'].includes(w) ? 2 : 0;
function eias_frames(code, late, w, eias) {
  const out = [];
  for (const m of ['A1', 'A2']) {
    const a = DATA_attack_anim[`${code},${m},${w}`];
    if (!a) continue;
    const [f, s] = a, sp = floorDiv(s * (100 + eias), 100);
    out.push(Math.ceil(256 * (f - start_frame(late, w)) / sp) - 1);
  }
  if (!out.length) return '';
  return new Set(out).size === 1 ? String(out[0]) : `${out[0]} or ${out[1]}`;
}
const atk_rows = eias => CLS.map(([n, c, l]) => [n, WCOLS.map(w => eias_frames(c, l, w, eias))]);
// mercenaries: a monster's animation, the weapon only counts with its speed. Frames per direction (animdata.d2), minus 1 or not (Jab is a sequence)
function merc_eias(label, fpd, minus) {
  const at = e => Math.ceil(256 * fpd / floorDiv(256 * (100 + e), 100)) - minus, vals = [0];
  for (let e = 1; e <= 75; e++) if (at(e) < at(e - 1)) vals.push(e);
  return [label, at(0), vals];
}
const MERC_ATTACK = [merc_eias('Act 1 - Rogue', 15, 1), merc_eias('Act 2 - Jab (two hits)', 14, 0), merc_eias('Act 5 - Frenzy, Taunt', 17, 1), merc_eias('Act 5 - Bash, Stun, Battle Cry', 16, 1)];
const EFF = [10, 20, 30, 40, 50, 60, 80, 100, 120, 150, 200];

function build_character_pages() {
  const cast = [['grey', CH_INTRO[0]], ['grey', CH_INTRO[1] + ' Fewer frames = faster casting.'], ['title', 'Faster Cast Rate'],
    ['table', [['Frames per Cast', frames_hdr(19, 7)]], bp_rows(FCR, 19, 7), 'Class'],
    ['grey', '* Lightning and Chain Lightning. All other Sorceress spells use the Sorceress row.'], ['grey', 'Iron Wolf: after each spell he waits 2 frames more, at every speed.'], ['grey', CH_FOOT]];
  const hit = [['grey', CH_INTRO[0]], ['grey', CH_INTRO[1] + ' Fewer frames = faster recovery.'], ['title', 'Faster Hit Recovery'],
    ['table', [['Frames per Hit Recovery', frames_hdr(17, 2)]], bp_rows(FHR, 17, 2), 'Class'],
    ['grey', SWING], ['grey', SWING2], ['grey', 'Hit recovery happens when a single hit takes more than 1/12 of your maximum Life.'], ['grey', CH_FOOT]];
  const block = [['grey', CH_INTRO[0]], ['grey', CH_INTRO[1] + ' Fewer frames = faster block.'], ['title', 'Faster Block Rate'],
    ['table', [['Frames per Block', frames_hdr(17, 1)]], bp_rows(FBR, 17, 1), 'Class'],
    ['grey', SWING], ['grey', SWING2], ['grey', 'Holy Shield: while the Paladin skill Holy Shield is active.'], ['grey', CH_FOOT]];
  const attack = [['grey', 'Attack speed depends on your weapon, so there is no single table for it.'],
    ['grey', 'Effective attack speed (EIAS) = Skill IAS - Weapon Speed + Effective Item IAS (max 75)'],
    ['grey', 'Frames = ceil(256 x Animation Frames / (Animation Speed x (100 + EIAS) / 100)) - 1'],
    ['title', 'Item IAS has diminishing returns'],
    ['grey', 'Effective Item IAS = 120 x IAS / (120 + IAS), rounded down.'], ['grey', 'IAS on the off-hand weapon only speeds up that hand.'],
    ['table', [['Item IAS', EFF.map(v => `${v}%`)]], [['Effective', EFF.map(v => `${floorDiv(120 * v, 120 + v)}%`)]], ''],
    ['title', 'Standard attack without IAS'],
    ['grey', 'Frames per attack with a Base Attack Speed [0] weapon and no IAS.'],
    ['table', WHEAD, atk_rows(0), 'Class'],
    ['title', 'Standard attack at maximum speed'],
    ['grey', 'Frames per attack at the cap of 75 EIAS - the fastest a standard attack can be.'],
    ['table', WHEAD, atk_rows(75), 'Class'],
    ['grey', 'One-Handed Swing: axes, maces, swords, wands, scepters. Thrust: daggers, javelins.'],
    ['grey', 'Two-Handed Thrust: spears, polearms. Other: staves, two-handed axes and maces.'], ['grey', 'Claw: Assassin with one claw.'],
    ['grey', '"x or y": the class has two attack animations and the game picks one at random.'],
    ['title', 'Mercenaries'],
    ['grey', 'Each value = the effective attack speed (EIAS) for that many frames. Every weapon has the same animation.'],
    ['grey', 'After each attack a mercenary waits 2 frames more, at every speed.'],
    ['table', [['Frames per Attack', frames_hdr(16, 7)]], bp_rows(MERC_ATTACK, 16, 7), 'Mercenary']];
  // breakpoint pages first - they do not read any table, so a changed charstats.txt can never cost them
  [['Cast Speed', cast], ['Hit Recovery', hit], ['Block Recovery', block], ['Attack Speed', attack]].forEach(([label, blocks], i) => {
    const panel = CHTHIRD[i][1];
    save(panel.toLowerCase() + 'hd.json', subpanel(panel, wide_page(blocks, label, 'Breakpoints', CHTHIRD, label, CHSUB)));
  });
  // ---- class stats (charstats.txt) ----
  // every class row of the table (vanilla order first, then other mods' classes in table order); no
  // hard-coded Amazon (another mod may rename it); stat / skill points per level checked for every class.
  const CS = {}, TORDER = []; for (const r of tsv('charstats')) if (r.class && r.str && r.class !== 'Expansion' && !has(CS, r.class)) { CS[r.class] = r; TORDER.push(r.class); }
  const q = v => { const x = (parseInt(v, 10) || 0) / 4; return String(x); };     // Python: str(int(x)) or f'{x:g}' - same for quarters
  const n0 = v => String(parseInt(v, 10) || 0);
  const VORDER = ['Amazon', 'Assassin', 'Barbarian', 'Druid', 'Necromancer', 'Paladin', 'Sorceress', 'Warlock'];
  const ORDER = VORDER.filter(c => has(CS, c)).concat(TORDER.filter(c => !VORDER.includes(c)));
  if (!ORDER.length) { console.warn('Skorbis Ingame Wiki: charstats.txt has no class rows - Class Stats page not written'); return; }
  const start_rows = ORDER.map(c => [c, [CS[c].str, CS[c].dex, CS[c].vit, CS[c].int, String((parseInt(CS[c].vit, 10) || 0) + (parseInt(CS[c].hpadd, 10) || 0)), CS[c].int, CS[c].stamina]]);
  const grow_rows = ORDER.map(c => [c, [q(CS[c].LifePerLevel), q(CS[c].ManaPerLevel), q(CS[c].StaminaPerLevel),
    q(CS[c].LifePerVitality), q(CS[c].StaminaPerVitality), q(CS[c].ManaPerMagic)]]);
  const pts = ORDER.map(c => [n0(CS[c].StatPerLevel), n0(CS[c].SkillsPerLevel)]), same = pts.every(p => p[0] === pts[0][0] && p[1] === pts[0][1]);
  const plural = (n, w) => `${n} ${w}${n === '1' ? '' : 's'}`;
  const growHdr = [['Per Level', ['Life', 'Mana', 'Stamina']], ['Per Vitality Point', ['Life', 'Stamina']], ['Per Energy', ['Mana']]]
    .concat(same ? [] : [['Points per Level', ['Stat', 'Skill']]]);
  const stats = [['title', 'Starting Stats'],
    ['table', ['Strength', 'Dexterity', 'Vitality', 'Energy', 'Life', 'Mana', 'Stamina'], start_rows, 'Class'],
    ['title', 'Growth'],
    ['table', growHdr, same ? grow_rows : grow_rows.map(([c, v], i) => [c, v.concat(pts[i])]), 'Class'],
    ['grey', same ? `Every level gives ${plural(pts[0][0], 'stat point')} and ${plural(pts[0][1], 'skill point')} (all classes).`
      : 'Stat and skill points per level differ between the classes (last two columns).'],
    // 2 lines - one line was cut off at the page's right end in game
    ['grey', 'Quests add more, in each difficulty:'], ['grey', 'Den of Evil, Radament 1 skill point, Izual 2, Lam Esen 5 stat points.']];
  save('skorbiswikichstatshd.json', subpanel('SkorbisWikiChStats', wide_page(stats, 'Class Stats', 'Class Stats', null, null, CHSUB)));
}
