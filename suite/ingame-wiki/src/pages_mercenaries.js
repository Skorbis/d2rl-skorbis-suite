// ---------- pages_mercenaries.js: top tab "Mercenaries" (design approved by Skorbis 2026-12-04) ----------
// General page + one page per hire act. Numbers from hireling.txt as the mods above left it (only the current game's rows,
// Version 100), skill types from skills.txt, boss damage from difficultylevels.txt, gear from monstats, itemtypes and inventory.txt.
// Hand-written: who hires them.
// hireling.txt units (checked against the next level column): Life, Defense, Attack Rating per level as written;
// Strength, Dexterity, Damage per level in 1/8; resistances per level in 1/4.
// Mercenaries = a sub-tab of Characters (CHSUB); these pages = its third row (short labels: slots of 320 px).
const MESUB = [['General', 'SkorbisWikiMeGeneral'], ['Rogues', 'SkorbisWikiMeRogue'], ['Desert Mercs', 'SkorbisWikiMeDesert'],
  ['Iron Wolves', 'SkorbisWikiMeIronWolf'], ['Barbarians', 'SkorbisWikiMeBarbarian']];
const ME_TAB = p => MESUB.find(([, q]) => q === p)[0];
const ME_MAXLV = 98;             // a mercenary never gets above level 98 (last band ends there)
const ME_MAXCOLS = 9;            // more skills than this -> one Skills table per type (2-line names: Iron Wolves' 9 fit in one)
// hireling.txt "Hireling" -> page, act, who hires, one-line description
const MERCS = [
  ['Rogue Scout', 'SkorbisWikiMeRogue', 'Rogues', 'Act I', 'Kashya in the Rogue Encampment', 'Archers with Inner Sight and fire or cold arrows.'],
  ['Desert Mercenary', 'SkorbisWikiMeDesert', 'Desert Mercenaries', 'Act II', 'Greiz in Lut Gholein', 'Spear and polearm fighters, each with one aura.'],
  ['Eastern Sorceror', 'SkorbisWikiMeIronWolf', 'Iron Wolves', 'Act III', 'Asheara in the Kurast Docks', 'Casters with a shield: fire, cold or lightning spells.'],
  ['Barbarian', 'SkorbisWikiMeBarbarian', 'Barbarians', 'Act V', 'Qual-Kehk in Harrogath', 'Close combat fighters: Bash and Stun, or Frenzy.']];
// only when a mod adds him to hireling.txt 
const ME_ACT4 = ['Necromancer', 'SkorbisWikiMeNecromancer', 'Necromancers', 'Act IV', 'Tyrael in the Pandemonium Fortress', 'Casters with bone spells and one curse. Your mod has to allow the hire.'];
const ME_DIFFS = [['1', 'Normal'], ['2', 'Nightmare'], ['3', 'Hell']];
const fmtNum = v => String(Math.round(v * 1000) / 1000);
// No hire price / resurrect cost tables: gold stops mattering early.
// Hire rule checked at Kashya in Normal / Nightmare / Hell (3.4): merc = your level - 1, price = Gold of the difficulty's first
// level row x (100 + 15 x levels above it) / 100. Resurrect = min(15 * floor(L*L / 2), 50000) (hireling.txt resurrectcost*).

// hireling.txt "equivalentcharclass" (last column) read from the raw text: in a real D2RMM Install readTsv gave '' for it
// (the offline harness had 'ama'/'bar'), so this column does not depend on D2RMM's TSV parser.
function equivalent_class(hid) {
  const lines = D2RMM.readTxt('global\\excel\\hireling.txt').replace(/^﻿/, '').split(/\r?\n/);
  const h = lines[0].split('\t').map(x => x.trim()), ci = h.indexOf('equivalentcharclass'), ni = h.indexOf('Hireling'), vi = h.indexOf('Version');
  if (ci < 0) return '';
  for (const l of lines.slice(1)) {
    const c = l.split('\t');
    if (c[ni] === hid && c[vi] === '100' && c[ci] && c[ci].trim()) return c[ci].trim();
  }
  return '';
}
// ---- what a mercenary can wear, from the tables the mods above left: monstats (one item type per hand, two-handed or not),
// itemtypes (what counts as what, class items), hireling (the class he counts as), inventory.txt (which slots he has) ----
const ME_TYPENAME = { bow: 'bows', abow: 'Amazon bows', xbow: 'crossbows', spea: 'spears', aspe: 'Amazon spears', pole: 'polearms', jave: 'javelins', ajav: 'Amazon javelins',
  swor: 'swords', axe: 'axes', taxe: 'throwing axes', mace: 'tipped maces', hamm: 'hammers', club: 'clubs', scep: 'scepters', wand: 'wands', staf: 'staves', orb: 'Sorceress orbs',
  knif: 'daggers', tkni: 'throwing knives', h2h: 'claws', h2h2: 'Assassin claws', shie: 'shields', ashd: 'Paladin shields', head: 'Necromancer heads', grim: 'Warlock grimoires' };
const ME_CLASSHELM = { phlm: 'Barbarian helmets', pelt: 'Druid helmets' };
const ME_SLOTS = [['gloves', 'Gloves'], ['belt', 'Belt'], ['feet', 'Boots'], ['neck', 'Amulet'], ['rHand', 'Ring (right)'], ['lHand', 'Ring (left)']];
let _ME_GEAR = null;
function merc_gear_tables() {
  if (_ME_GEAR) return _ME_GEAR;
  const types = {}; for (const r of tsv('itemtypes')) if (r.Code) types[r.Code] = r;
  const parents = {};
  const is = (code, want) => {
    if (!has(parents, code)) {
      const all = new Set(), todo = [code];
      while (todo.length) { const c = todo.pop(); if (!c || all.has(c) || !has(types, c)) continue; all.add(c); todo.push(types[c].Equiv1, types[c].Equiv2); }
      parents[code] = all;
    }
    return parents[code].has(want);
  };
  const bases = tsv('weapons').concat(tsv('armor')).filter(r => r.code && has(types, r.type));
  const monsters = tsv('monstats').filter(r => r.Id !== 'Expansion');   // a hireling's Class = his place in this list
  const slots = tsv('inventory').find(r => r.class === 'Hireling') || {};
  _ME_GEAR = { types, is, bases, monsters, slots };
  return _ME_GEAR;
}
const me_list = a => a.length < 2 ? a.join('') : `${a.slice(0, -1).join(', ')} and ${a[a.length - 1]}`;
const me_cap = t => t.charAt(0).toUpperCase() + t.slice(1);
// the item types one hand takes, as words
function merc_hand(monster, arm, ecc) {
  const { types, is, bases, monsters } = merc_gear_tables();
  // the Merc Bundle keeps throwing weapons for its own mercenary who throws, and he takes nothing else: its plugin says no for the rest.
  // Without its reworked mercenaries nobody has Double Throw, then he is one more with Frenzy
  const own = monsters.findIndex(m => m.Id === 'skorbis_act5throw');
  const thrower = monster.Id === 'skorbis_act5throw' && tsv('hireling').some(r => num(r.Class) === own && r.Skill1 === 'Double Throw');
  const noThrow = own >= 0 && !thrower && /^(act5hire|skorbis_act5throw)/.test(monster.Id);
  if (!arm || arm === 'none' || !has(types, arm)) return [];
  const found = [];
  for (const b of bases) {
    let f = found.find(x => x.type === b.type);
    if (!f) {
      if (!is(b.type, arm) || (noThrow && is(b.type, 'thro')) || (thrower && !is(b.type, 'comb'))) continue;
      // class items: only of the class he counts as. 'a3sh' = our own mark for shields his plugin lets him use as well
      const cls = (types[b.type].Class || '').trim();
      if (cls && cls !== ecc && !(arm === 'a3sh' && cls === 'pal')) continue;
      found.push(f = { type: b.type, one: 0, two: 0 });
    }
    if (b['2handed'] === '1') f.two += 1; else f.one += 1;
  }
  const no2 = monster.canNotUseTwoHandedItems === '1';
  const order = Object.keys(ME_TYPENAME), at = t => (order.includes(t) ? order.indexOf(t) : order.length);
  found.sort((a, b) => at(a.type) - at(b.type));
  return found.filter(f => f.one || !no2).map(f => {
    const t = has(ME_TYPENAME, f.type) ? ME_TYPENAME[f.type] : (types[f.type].ItemType || f.type);
    return no2 && f.two ? `one-handed ${t}` : t;
  });
}
// the lines of one kind of mercenary (one monstats row)
function merc_gear_lines(cls, ecc) {
  const { types, is, monsters, slots } = merc_gear_tables();
  const m = monsters[num(cls)];
  if (!m) return [];
  const right = merc_hand(m, (m.rightArmItemType || '').trim(), ecc), left = merc_hand(m, (m.leftArmItemType || '').trim(), ecc);
  const weapons = left.length > 0 && is((m.leftArmItemType || '').trim(), 'weap') || left.some(t => right.includes(t));
  const out = [];
  if (weapons && left.join() === right.join()) out.push(`Weapons, one in each hand: ${me_list(right)}`);
  else {
    if (right.length) out.push(`Weapon: ${me_list(right)}`);
    if (left.length) out.push(`Left hand: ${me_list(left)}`);
  }
  const own = Object.keys(ME_CLASSHELM).filter(t => has(types, t) && ecc && (types[t].Class || '').trim() === ecc).map(t => ME_CLASSHELM[t]);
  const extra = ME_SLOTS.filter(([c]) => num(slots[`${c}Width`]) > 0 && num(slots[`${c}Left`]) >= 0).map(([, n]) => n);
  out.push(`${me_cap(me_list(['Helmet' + (own.length ? ` (${own.join(', ')} too)` : ''), 'Armor'].concat(extra)))}`);
  return out;
}

// a reworked mercenary fights in other ways than the page says at first: the line for who has this skill
const ME_REWORK = [['Rogue Scout', 'Strafe', 'Archers: fire, cold or physical arrows.'],
  ['Barbarian', 'Double Throw', 'A fighter with Frenzy, a support fighter with war cries and Whirlwind, or a thrower.']];
function build_mercenary_pages() {
  const rows = tsv('hireling').filter(r => r.Hireling && r.Version === '100' && r.Id !== '');
  const SKT = {}; for (const r of tsv('skills')) if (r.skill && !has(SKT, r.skill)) SKT[r.skill] = r;
  const used = s => has(SKT, s) && SKT[s].aura === '1' ? ['aura (always on)', GREY] : has(SKT, s) && SKT[s].passive === '1' ? ['passive', GREY] : ['skill', GREY];
  const skillsOf = r => { const o = []; for (let i = 1; i <= 6; i++) if (r[`Skill${i}`]) o.push(r[`Skill${i}`]); return o; };
  const CLASSWORD = { ama: 'Amazon', ass: 'Assassin', bar: 'Barbarian', dru: 'Druid', nec: 'Necromancer', pal: 'Paladin', sor: 'Sorceress', war: 'Warlock' };
  const dash = ['-', GREY];

  if (rows.some(r => r.Hireling === ME_ACT4[0] && r.Act === '4') && !MERCS.includes(ME_ACT4)) {
    MERCS.splice(3, 0, ME_ACT4);
    MESUB.splice(4, 0, ['Necromancers', ME_ACT4[1]]);
  }
  const below = rows.length ? Math.max.apply(null, rows.map(r => num(r.HiringMaxLevelDifference))) : 1;
  const belowTxt = below === 0 ? 'at your level' : below === 1 ? 'one level below you' : `${below} levels below you`;
  for (const [hid, panel, label, act, who, stockDesc] of MERCS) {
    const hr = rows.filter(r => r.Hireling === hid);
    const rework = ME_REWORK.find(([h, skill]) => h === hid && hr.some(r => skillsOf(r).includes(skill)));
    const desc = rework ? rework[2] : stockDesc;
    if (!hr.length) { console.warn(`Skorbis Ingame Wiki: no "${hid}" rows in hireling.txt - Mercenaries page ${label} is empty`); }
    // types = skill sets; the label = the skills that not every type has. One hireling Id = one mercenary at several levels: a skill he
    // only learns later (a mod's) makes no second type
    const full = {};
    for (const r of hr) if (!has(full, r.Id) || skillsOf(r).length > full[r.Id].length) full[r.Id] = skillsOf(r);
    const types = [];
    for (const r of hr) {
      const key = full[r.Id].slice().sort().join('|');
      let t = types.find(x => x.key === key);
      if (!t) { t = { key: key, skills: full[r.Id], diffs: new Set(), rows: [] }; types.push(t); }
      t.diffs.add(r.Difficulty); t.rows.push(r);
    }
    const common = types.length ? types[0].skills.filter(s => types.every(t => t.skills.includes(s))) : [];
    const tlabel = t => { const own = t.skills.filter(s => !common.includes(s)); return shown_skills((own.length ? own : t.skills).join(', ')); };
    const typeRows = types.map(t => [tlabel(t), ME_DIFFS.map(([d]) => t.diffs.has(d) ? 'yes' : dash)]);
    // stats at the level anchors of the first type in Normal
    const anch = []; if (types.length) for (const r of types[0].rows) if (r.Difficulty === '1' && !anch.some(a => a.Level === r.Level)) anch.push(r);   // Barbarians: ids 24 + 25 are the same type
    const lv = anch.map(r => r.Level);
    const same = types.every(t => anch.every(a => { const b = t.rows.find(r => r.Level === a.Level); return !b || ['HP', 'Defense', 'Str', 'Dex', 'AR', 'Dmg-Min', 'Dmg-Max', 'ResistFire'].every(k => b[k] === a[k]); }));
    const statHdr = []; lv.forEach((l, i) => { statHdr.push(`Level ${l}`); if (i < lv.length - 1) statHdr.push('per Level'); });   // no empty last column
    const SPEC = [['Life', r => r.HP, r => num(r['HP/Lvl'])], ['Defense', r => r.Defense, r => num(r['Def/Lvl'])], ['Strength', r => r.Str, r => num(r['Str/Lvl']) / 8],
      ['Dexterity', r => r.Dex, r => num(r['Dex/Lvl']) / 8], ['Attack Rating', r => r.AR, r => num(r['AR/Lvl'])],
      ['Damage', r => `${r['Dmg-Min']}-${r['Dmg-Max']}`, r => num(r['Dmg/Lvl']) / 8], ['All Resistances', r => r.ResistFire, r => num(r['ResistFire/Lvl']) / 4]];
    const statRows = SPEC.map(([lab, v, pl]) => { const c = []; anch.forEach((r, i) => { c.push(v(r)); if (i < anch.length - 1) c.push([`+${fmtNum(pl(r))}`, LBLUE]); }); return [lab, c]; });
    // skills at the anchors (first row with that level that has the skill)
    const sk = []; const skLv = {};
    for (const r of hr) for (let i = 1; i <= 6; i++) {
      const s = r[`Skill${i}`]; if (!s) continue;
      if (!has(skLv, s)) { skLv[s] = {}; sk.push(s); }
      if (!has(skLv[s], r.Level)) skLv[s][r.Level] = r[`Level${i}`];
    }
    // skill level at every merc level. The row with the highest Level <= the merc level that has the
    // skill, + LvlPerLvl/32 per level above it (floor). No such row = '-'. Several rows (types, difficulties) with other values = '3-5'.
    const skillAt = (s, L) => {
      let at = -1, vals = [];
      for (const r of hr) for (let i = 1; i <= 6; i++) {
        if (r[`Skill${i}`] !== s || num(r.Level) > L || num(r.Level) < at) continue;
        if (num(r.Level) > at) { at = num(r.Level); vals = []; }
        vals.push(num(r[`Level${i}`]) + floorDiv((L - at) * num(r[`LvlPerLvl${i}`]), 32));
      }
      const lo = Math.min(...vals), hi = Math.max(...vals);
      return !vals.length ? null : lo === hi ? String(lo) : `${lo}-${hi}`;
    };
    const ranges = sk.some(s => Array.from({ length: ME_MAXLV }, (x, i) => skillAt(s, i + 1)).some(v => v !== null && v.includes('-')));
    const bandLv = Array.from(new Set(hr.map(r => num(r.Level)))).sort((a, b) => a - b);
    const groups = sk.length > ME_MAXCOLS ? types.map(t => t.skills) : [sk];
    const used2 = k => sk.filter(s => used(s)[0] === k).map(s => shown_skills(s));
    const auraNote = [['aura (always on)', 'Auras (always on)'], ['passive', 'Passive']].filter(([k]) => used2(k).length).map(([k, t]) => `${t}: ${used2(k).join(', ')}.`).join(' ');
    const skillBlocks = open => [].concat(...groups.map(g => [['bands', g.map(s => shown_skills(s)), bandLv.map((b, bi) => {
      const end = bi + 1 < bandLv.length ? bandLv[bi + 1] - 1 : ME_MAXLV, isOpen = open === b;
      const cell = (s, L) => { const v = skillAt(s, L); return v === null ? dash : v; };
      const sub = [];
      if (isOpen) for (let L = b + 1; L <= end; L++) sub.push([String(L), g.map(s => cell(s, L)), g.map(s => skillAt(s, L) !== skillAt(s, L - 1))]);
      return { label: `Level ${b}-${end}`, link: isOpen ? panel : `${panel}L${b}`, open: isOpen, cells: g.map(s => cell(s, b)), sub: sub };
    }), 'Merc level']]))
      .concat([['grey', 'Press + to see every level of that range.'], ['grey', 'Blue = the skill went up at that level, grey = same as the level before.']])   // one line was cut off in game
      .concat(ranges ? [['grey', 'Two numbers (3-5) = it depends on the type and the difficulty you hired him in.']] : [])
      .concat(auraNote ? [['grey', auraNote]] : []);
    const ecc = equivalent_class(hid);
    // one list when all types have the same gear, else one per monstats row (Barbarians: Bash and Frenzy)
    const kinds = [];
    for (const t of types) for (const r of t.rows) {
      if (kinds.some(k => k.cls === r.Class)) continue;
      const kind = { cls: r.Class, name: tlabel(t), lines: merc_gear_lines(r.Class, ecc) };
      if (!kinds.some(k => k.name === kind.name && k.lines.join('|') === kind.lines.join('|'))) kinds.push(kind);
    }
    const oneKind = kinds.every(k => k.lines.join('|') === kinds[0].lines.join('|'));
    const gear = !kinds.length ? [] : oneKind ? kinds[0].lines.map(l => ['white', l]) : [].concat(...kinds.map(k => [['line', k.name, GOLD]].concat(k.lines.slice(0, -1).map(l => ['white', l]))))
      .concat([['line', 'Everybody', GOLD], ['white', kinds[0].lines[kinds[0].lines.length - 1]]]);
    // wrap the intro - the wide ScrollView ends at BAR_X - 20 = 1040 right of the centre, so a centred line wider
    // than ~2080 is cut off (the Iron Wolves line was, in game). Too wide -> two lines, broken after the first sentence.
    const intro = `Hired from ${who} (${act}). ${desc}`;
    // Skills right under the intro: a band button opens a copy of the page (panel + 'L' + band level), which starts at the top.
    const blocks = open => (pen_w(intro) <= 2040 ? [intro] : [`Hired from ${who} (${act}).`, desc]).map(t => ['grey', t]).concat([
      ['grey', `Hired ${belowTxt}. Numbers from hireling.txt.`],
      ['title', 'Skills']]).concat(skillBlocks(open)).concat([
      ['title', 'Types'],
      ['table', ME_DIFFS.map(([, n]) => n), typeRows, 'Type'],
      ['grey', common.length ? `Every type also has ${shown_skills(common.join(', '))}. The town list shows the types of your difficulty.` : 'The town list shows the types of your difficulty.'],
      ['title', 'Stats'],
      ['table', statHdr, statRows, 'Stat'],
      ['grey', '"per Level" = the gain with each level up to the next column.']])
      .concat(same ? [['grey', 'All types have the same stats.']] : [])
      .concat([['title', 'Gear']])
      .concat(gear)
      .concat(has(CLASSWORD, ecc) ? [['grey', `Counts as ${/^[AEIOU]/.test(CLASSWORD[ecc]) ? 'an' : 'a'} ${CLASSWORD[ecc]}: "+ to ${CLASSWORD[ecc]} skills" on the gear counts.`]] : []);
    for (const open of [null].concat(bandLv)) {
      const pn = open === null ? panel : `${panel}L${open}`;
      save(pn.toLowerCase() + 'hd.json', subpanel(pn, wide_page(blocks(open), label, 'Mercenaries', MESUB, ME_TAB(panel), CHSUB)));
    }
  }

  // ---- General ----
  const DL = {}; for (const r of tsv('difficultylevels')) DL[r.Name] = r;
  const D3 = ['Normal', 'Nightmare', 'Hell'].map(n => DL[n] || {});
  const gen = [['grey', 'Mercenaries fight for you, level up with you and keep their gear when they die.'],
    ['title', 'Where to Hire'],
    ['table', ['Hired from'], MERCS.map(([, , label, act, who]) => [`${act} - ${label}`, 'TEXT', who]).concat(MERCS.includes(ME_ACT4) ? [] : [['Act IV', 'TEXT', 'No mercenaries for hire']]), 'Act'],
    ['grey', "Kashya gives you one Rogue for free after the quest Sisters' Burial Grounds."],
    ['grey', "Qual-Kehk's Barbarians can be hired after the quest Rescue on Mount Arreat."],
    ['title', 'Levels'],
    ['white', `A new mercenary is ${belowTxt}. Mercenaries gain experience and level up with you,`],
    ['white', 'but never above your own level.'],
    ['white', 'Their skills get stronger as they level up (see the Skills table of each mercenary).'],
    ['title', 'Death and Resurrect'],
    ['white', 'A dead mercenary is resurrected for gold by any mercenary trader - all items are kept.'],
    ['title', 'Auras'],
    ['white', 'A mercenary aura also helps you and your party nearby.'],
    ['title', 'Damage vs Bosses'],
    ['table', ['Normal', 'Nightmare', 'Hell'], [['Mercenary damage vs bosses', D3.map(x => `${num(x.MercenaryDamagePercentVSBoss)}%`)]], ''],
    ['grey', 'From difficultylevels.txt: mercenaries hit act bosses with this part of their damage.']];
  save('skorbiswikimegeneralhd.json', subpanel('SkorbisWikiMeGeneral', wide_page(gen, 'Mercenaries', 'Mercenaries', MESUB, 'General', CHSUB)));
}
