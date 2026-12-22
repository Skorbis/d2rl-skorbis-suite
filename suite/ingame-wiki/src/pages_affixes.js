// ---------- pages_affixes.js: top tab "Affixes" ----------
// Magic prefixes / suffixes from magicprefix.txt + magicsuffix.txt as the mods above left them. Second row Rules · Prefixes ·
// Suffixes · Charms · Jewels; Prefixes / Suffixes have six category tabs, Charms / Jewels have Prefixes · Suffixes.
// One table per stat (section + notch). Rows = every spawnable row with frequency > 0, exact duplicates merged.
// Names from item-nameaffixes.json (the tables hold keys with typos: "of the Colosuss").

// Wiki wording for item types (Helmets, Armors; charm sizes as the game shows them)
const AF_TYPENAME = { mcha: 'Large Charm', lcha: 'Grand Charm', scha: 'Small Charm', phlm: 'Barbarian Helmet', pelt: 'Druid Helmet',
  helm: 'Helmet', armo: 'Any Armor', tors: 'Armor', shld: 'Any Shield', staf: 'Staves and Rods', circ: 'Circlet',
  head: 'Necromancer Shield', ashd: 'Paladin Shield', h2h: 'Assassin Claw', orb: 'Sorceress Orb', abow: 'Amazon Bow',
  aspe: 'Amazon Spear', ajav: 'Amazon Javelin', jewl: 'Jewel', miss: 'Missile Weapon', mele: 'Melee Weapon',
  weap: 'Weapon', blun: 'Blunt Weapon', comb: 'Combo Weapon', thro: 'Throwing Weapon', rod: 'Staves and Rods',
  h2h2: 'Assassin Claw', gloves: 'Gloves', glov: 'Gloves', boot: 'Boots', belt: 'Belt', ring: 'Ring', amul: 'Amulet' };

// stat key (mod codes joined) -> [category, section title]. Section order inside a category = order here.
const AFSEC = [
  ['Damage', [['dmg%', 'Enhanced Damage'], ['att+dmg%', 'Enhanced Damage + Attack Rating'], ['dmg-min', 'Minimum Damage'], ['dmg-max', 'Maximum Damage'],
    ['att+dmg-max', 'Maximum Damage + Attack Rating'], ['dmg/lvl', 'Maximum Damage per Level'], ['dmg/lvl+att/lvl', 'Damage + Attack Rating per Level'],
    ['att', 'Attack Rating'], ['att/lvl', 'Attack Rating per Level'], ['att%/lvl', 'Attack Rating Bonus per Level'],
    ['fire-min+fire-max', 'Fire Damage'], ['dmg-fire', 'Fire Damage (fixed)'], ['ltng-min+ltng-max', 'Lightning Damage'], ['dmg-ltng', 'Lightning Damage (fixed)'],
    ['cold-len+cold-min+cold-max', 'Cold Damage'], ['cold-min+cold-max+cold-len', 'Cold Damage'], ['dmg-cold', 'Cold Damage (fixed)'],
    ['dmg-pois', 'Poison Damage'], ['pois-min+pois-max+pois-len', 'Poison Damage'],
    ['att-demon+dmg-demon', 'Damage to Demons'], ['att-undead+dmg-undead', 'Damage to Undead'],
    ['swing1', 'Attack Speed'], ['swing2', 'Attack Speed'], ['swing3', 'Attack Speed'], ['lifesteal', 'Life Stolen per Hit'], ['manasteal', 'Mana Stolen per Hit'],
    ['ignore-ac', "Ignore Target's Defense"], ['dmg-ac', 'Monster Defense per Hit'], ['howl', 'Monster Flee'], ['knock', 'Knockback'], ['noheal', 'Prevent Monster Heal']]],
  ['Defense', [['ac', 'Defense'], ['ac/lvl', 'Defense per Level'], ['ac%', 'Enhanced Defense'], ['red-dmg', 'Physical Damage Reduced'], ['red-mag', 'Magic Damage Reduced'],
    ['thorns', 'Attacker Takes Damage'], ['block', 'Chance of Blocking'], ['block+block2', 'Block Chance + Block Rate'],
    ['balance1', 'Hit Recovery'], ['balance2', 'Hit Recovery'], ['balance3', 'Hit Recovery'], ['dmg-to-mana', 'Damage Taken Goes to Mana'], ['half-freeze', 'Half Freeze Duration']]],
  ['Resistances', [['res-all', 'All Resistances'], ['res-fire', 'Fire Resistance'], ['res-cold', 'Cold Resistance'], ['res-ltng', 'Lightning Resistance'],
    ['res-pois', 'Poison Resistance'], ['res-pois-len', 'Poison Length Reduced']]],
  ['Skills', [['ama', 'Amazon Skills'], ['ass', 'Assassin Skills'], ['bar', 'Barbarian Skills'], ['dru', 'Druid Skills'], ['nec', 'Necromancer Skills'],
    ['pal', 'Paladin Skills'], ['sor', 'Sorceress Skills'], ['war', 'Warlock Skills'], ['skilltab', 'Skill Tabs'],
    ['cast1', 'Faster Cast Rate'], ['cast3', 'Faster Cast Rate'], ['att-skill', 'Chance to Cast on Attack'], ['hit-skill', 'Chance to Cast on Striking'],
    ['gethit-skill', 'Chance to Cast when Struck'], ['charged', 'Skill Charges']]],
  ['Attributes', [['str', 'Strength'], ['dex', 'Dexterity'], ['vit', 'Vitality'], ['enr', 'Energy'], ['hp', 'Life'], ['hp/lvl', 'Life per Level'],
    ['hp/lvl+mana/lvl', 'Life + Mana per Level'], ['mana', 'Mana'], ['mana/lvl', 'Mana per Level'], ['stam', 'Stamina'], ['regen', 'Replenish Life'],
    ['regen-stam', 'Stamina Regeneration'], ['mana-kill', 'Mana after each Kill']]],
  ['Other', [['mag%', 'Magic Find'], ['gold%', 'Gold Find'], ['light', 'Light Radius'], ['light+att', 'Light Radius + Attack Rating'],
    ['light+att%', 'Light Radius + Attack Rating Bonus'], ['move1', 'Faster Run/Walk'], ['move2', 'Faster Run/Walk'], ['move3', 'Faster Run/Walk'],
    ['move3+stamdrain', 'Faster Run/Walk + Stamina Drain'], ['ease', 'Requirements'], ['sock', 'Sockets'], ['stack', 'Stack Size'],
    ['rep-dur', 'Self-Repair'], ['rep-quant', 'Replenish Quantity'], ['indestruct', 'Indestructible']]]];
const AFCATS = AFSEC.map(([c]) => c);
const AF_SECOF = {}, AF_SECORDER = {};
{ let i = 0; for (const [c, ks] of AFSEC) for (const [k, t] of ks) { AF_SECOF[k] = [c, t]; AF_SECORDER[k] = i++; } }

const AF_CLASS = { ama: 'Amazon', ass: 'Assassin', bar: 'Barbarian', dru: 'Druid', nec: 'Necromancer', pal: 'Paladin', sor: 'Sorceress', war: 'Warlock' };
const AF_CH = /^Level (-?\d+) (.+?) \((-?\d+)\/(-?\d+) Charges\)$/;
function af_text(t) {
  const m = AF_CH.exec(t);
  if (m) {
    const lv = parseInt(m[1], 10), sk = m[2], c = parseInt(m[3], 10);
    return lv < 0 || c < 0 ? `${sk} Charges` : `Level ${lv} ${sk} (${c} Charges)`;
  }
  t = t.replace(/^--(\d+) to -(\d+) to Monster Defense/, (g, a, b) => `-(${b}-${a}) to Monster Defense`);
  return shown_skills(t);
}

function af_rows(AFX, kind, AFNAME, tname) {
  const rows = tsv('magic' + kind), out = [];
  for (const e of AFX.magic[kind]) {
    const r = rows[e.i];
    if (r.spawnable !== '1' || !e.codes.length || !num(r.frequency)) continue;   // frequency 0 never rolls
    const key = e.codes.join('+');
    let mods = e.mods.map(af_text); if (!mods.length) mods = key === 'indestruct' ? ['Indestructible'] : [];
    const it = [], ex = [];
    for (let i = 1; i <= 7; i++) if (r[`itype${i}`]) it.push(r[`itype${i}`]);
    for (let i = 1; i <= 5; i++) if (r[`etype${i}`]) ex.push(r[`etype${i}`]);
    const page = it.every(x => ['scha', 'mcha', 'lcha', 'char'].includes(x)) ? 'Charms' : (it.length === 1 && it[0] === 'jewl') ? 'Jewels' : kind;
    const spawn = it.map(tname).join(', ') + (ex.length ? ' (not ' + ex.map(tname).join(', ') + ')' : '');
    const lvl = num(r.level), mx = num(r.maxlevel);
    // class-specific affixes (skill charges) need a lower level for their own class (classlevelreq)
    const creq = r.class && r.classlevelreq !== '' && r.classlevelreq !== undefined ? `${has(AF_CLASS, r.class) ? AF_CLASS[r.class] : r.class} ${num(r.classlevelreq)}` : '';
    out.push({ name: has(AFNAME, r.Name) ? AFNAME[r.Name] : r.Name, mods: mods, key: key, lvl: lvl,
      lvltxt: mx ? `${lvl}-${mx}` : String(lvl), req: String(num(r.levelreq)), creq: creq, rare: r.rare === '1', spawn: spawn, page: page,
      group: String(num(r.group)), freq: String(num(r.frequency)) });
  }
  const seen = new Set(), res = [];
  for (const a of out) {
    const k = JSON.stringify([a.name, a.mods, a.lvltxt, a.req, a.creq, a.rare, a.spawn, a.page, a.group, a.freq]);
    if (!seen.has(k)) { seen.add(k); res.push(a); }
  }
  return res;
}

// ---------- page: wide view, custom columns (screen x) ----------
const AC_NAME = [-1660, -1160], AC_VAL = [-1140, -500], AC_ILV = [-490, -320], AC_REQ = [-310, -110], AC_RARE = [-100, 160], AC_FREQ = [180, 420], AC_SPAWN = [440, 1000];
const AF_SM = 26, AF_SK = AF_SM / TXT, AF_LHS = 38;          // Value + Spawns on at 26 pt, line step 38
const AFSUB = [['Rules', 'SkorbisWikiAfRules'], ['Prefixes', 'SkorbisWikiAfPreDamage'], ['Suffixes', 'SkorbisWikiAfSufDamage'], ['Charms', 'SkorbisWikiAfCharmPre'], ['Jewels', 'SkorbisWikiAfJewelPre']];
function af_page(sections, title, second, tabs, third, intro) {
  const items = [], notch = []; let y = 40;
  const tb = (x, y, t, c, sz, h, w) => tbox(items, x, y, t, c, sz === undefined ? TXT : sz, h, w === undefined ? undefined : pyRound(w));
  const X = sx => sx + WCX, mid = c => (c[0] + c[1]) / 2;
  tb(X(-1340), y, title, GOLD, XL, 'center', 2680); y += 90;
  for (const t of intro) { tb(X(-1340), y, t, GREY, TXT, 'center', 2680); y += LH; }
  for (const [sect, rows] of sections) {
    y += 40; notch.push([sect, y]); tb(X(-1340), y, sect, GOLD, XL, 'center', 2680); y += 80;
    tb(X(AC_NAME[0]), y, 'Affix (Group)', GOLD, TXT, 'left', AC_NAME[1] - AC_NAME[0]);
    for (const [c, h] of [[AC_VAL, 'Value'], [AC_ILV, 'Affix'], [AC_REQ, 'Required'], [AC_RARE, 'Rare'], [AC_FREQ, 'Frequency']]) tb(X(mid(c)), y, h, GOLD, TXT);
    tb(X(AC_SPAWN[0]), y, 'Spawns on', GOLD, TXT, 'left', AC_SPAWN[1] - AC_SPAWN[0]);
    y += LH - 4;
    for (const c of [AC_ILV, AC_REQ]) tb(X(mid(c)), y, 'Level', GOLD, TXT);
    y += ROW_H + 2;
    rows.forEach((a, k) => {
      // a line of an unknown property code (UNKNOWN_MARK, other mods) is grey "code: value"
      const vl = []; for (const m of a.mods) { const unk = m.startsWith(UNKNOWN_MARK);
        for (const l of wrap_px(unk ? m.slice(UNKNOWN_MARK.length) : m, AC_VAL[1] - AC_VAL[0], AF_SK)) vl.push([l, unk]); }
      const sl = wrap_px(a.spawn, AC_SPAWN[1] - AC_SPAWN[0], AF_SK);
      let nl = wrap_px(a.name + ` (${a.group})`, AC_NAME[1] - AC_NAME[0]);
      const h = ROW_H + Math.max((vl.length - 1) * AF_LHS, (sl.length - 1) * AF_LHS, (nl.length - 1) * LH, a.creq ? AF_LHS : 0, 0);
      if (k % 2 === 0) {
        items.push({ type: 'RectangleWidget', name: `R${items.length}`, fields: { rect: { x: X(AC_NAME[0] - 20), y: y - floorDiv(ROW_H, 2),
          width: AC_SPAWN[1] - AC_NAME[0] + 40, height: h }, color: STRIPE() } });
      }
      nl.forEach((l, j) => {
        if (j === nl.length - 1 && l.endsWith(`(${a.group})`))
          place_pieces(items, X(AC_NAME[0]), y + j * LH, [[l.slice(0, l.length - a.group.length - 2), BLUE], [`(${a.group})`, GREY]]);
        else tb(X(AC_NAME[0]), y + j * LH, l, BLUE, TXT, 'left', AC_NAME[1] - AC_NAME[0]);
      });
      vl.forEach(([l, unk], j) => {
        RANGE_RE.lastIndex = 0;
        if (unk) tb(X(mid(AC_VAL)), y + j * AF_LHS, l, GREY, AF_SM);
        else if (RANGE_RE.test(l)) place_pieces(items, X(mid(AC_VAL)) - pen_w(l) * AF_SK / 2, y + j * AF_LHS, colour_pieces(l, BLUE), AF_SM);
        else tb(X(mid(AC_VAL)), y + j * AF_LHS, l, BLUE, AF_SM);
      });
      tb(X(mid(AC_ILV)), y, a.lvltxt, WHITE); tb(X(mid(AC_REQ)), y, a.req, WHITE);
      if (a.creq) tb(X(mid(AC_REQ)), y + AF_LHS, a.creq, GREY, AF_SM);      // e.g. "Amazon 1" under "11"
      tb(X(mid(AC_RARE)), y, a.rare ? 'yes' : 'magic only', a.rare ? WHITE : GREY);
      tb(X(mid(AC_FREQ)), y, a.freq, WHITE);
      sl.forEach((l, j) => tb(X(AC_SPAWN[0]), y + j * AF_LHS, l, WHITE, AF_SM, 'left', AC_SPAWN[1] - AC_SPAWN[0]));
      y += h;
    });
    y += 20;
  }
  const total = y + 60;
  return [second_row(second, AFSUB), third_row(tabs, third)].concat(wide_finish(items, notch, total));
}

function af_sections(rows, cat) {
  const by = {}, order_t = [];
  for (const a of rows) {
    // a stat this list does not know (other mods): section = its first line; unknown property code -> "Other Stats"
    const [c, t] = has(AF_SECOF, a.key) ? AF_SECOF[a.key] : ['Other', !a.mods.length || a.mods[0].startsWith(UNKNOWN_MARK) ? 'Other Stats' : a.mods[0]];
    if (cat && c !== cat) continue;
    if (!has(by, t)) { by[t] = []; order_t.push(t); }
    by[t].push(a);
  }
  const order = t => Math.min.apply(null, by[t].map(a => has(AF_SECORDER, a.key) ? AF_SECORDER[a.key] : 999));
  const size = a => { const i = ['Small Charm', 'Large Charm', 'Grand Charm'].findIndex(n => a.spawn.startsWith(n)); return i < 0 ? 0 : i; };
  return pySorted(order_t, t => [order(t)]).map(t => [t, pySorted(by[t], a => [size(a), a.lvl, a.name])]);
}
const AF_INTRO = ['Affix Level = the affix levels it can roll on (see Rules). Frequency = spawn weight.',
  'An item never has two affixes of the same group (number in brackets).'];

function build_affix_pages(AFX) {
  const AFNAME = stringsMap('item-nameaffixes');
  const ITYPES = {}; for (const r of tsv('itemtypes')) if (r.Code) ITYPES[r.Code] = r;
  const tname = c => (has(AF_TYPENAME, c) && AF_TYPENAME[c]) ||
    replaceAll((has(ITYPES, c) && ITYPES[c].ItemType) || c, 'Staves And Rods', 'Staves and Rods');
  const AFFIXES = { prefix: af_rows(AFX, 'prefix', AFNAME, tname), suffix: af_rows(AFX, 'suffix', AFNAME, tname) };
  for (const [kind, label, short] of [['prefix', 'Prefixes', 'Pre'], ['suffix', 'Suffixes', 'Suf']]) {
    const tabs = AFCATS.map(c => [c, `SkorbisWikiAf${short}${c}`]);
    const rows = AFFIXES[kind].filter(a => a.page === kind);
    for (const [c, panel] of tabs)
      save(panel.toLowerCase() + 'hd.json', subpanel(panel, af_page(af_sections(rows, c), `${label} - ${c}`, label, tabs, c, AF_INTRO)));
  }
  for (const [label, short] of [['Charms', 'Charm'], ['Jewels', 'Jewel']]) {
    const tabs = [['Prefixes', `SkorbisWikiAf${short}Pre`], ['Suffixes', `SkorbisWikiAf${short}Suf`]];
    ['prefix', 'suffix'].forEach((kind, i) => {
      const [tl, panel] = tabs[i];
      const rows = AFFIXES[kind].filter(a => a.page === label);
      save(panel.toLowerCase() + 'hd.json', subpanel(panel, af_page(af_sections(rows), `${label} - ${tl}`, label, tabs, tl, AF_INTRO)));
    });
  }
  // ---------- Rules page ----------
  const QL = {}; for (const c of ['cm1', 'cm2', 'cm3', 'jew', 'rin', 'amu']) if (has(MROWS, c)) QL[c] = num(MROWS[c].level);
  const rules = [['grey', 'How the game picks the affixes of a magic, rare or crafted item.'],
    ['title', 'Number of Affixes'],
    ['white', 'Magic items: 1 prefix, 1 suffix or one of each.'],
    ['white', 'Rare items: 3 to 6 affixes - at most 3 prefixes and 3 suffixes. Rare jewels: at most 4.'],
    ['white', 'Crafted items: their fixed bonuses + 1 to 4 random affixes (see Recipes > Crafting).'],
    ['white', 'An item never gets two affixes of the same group (the number after the name).'],
    ['white', 'Rare: "magic only" affixes never appear on rare or crafted items.'],
    ['title', 'Affix Level'],
    ['white', 'Affixes do not use the item level directly. The game turns it into an affix level (alvl):'],
    ['white', "1. Item level above 99 counts as 99. If the base's quality level is higher than the item level,"],
    ['white', 'the quality level is used.'],
    ['white', '2. Bases with a Magic Level (wands, staves, orbs, circlets): alvl = item level + magic level.'],
    ['white', '3. Other bases: item level < 99 - quality level / 2: alvl = item level - quality level / 2'],
    ['white', 'otherwise: alvl = 2 x item level - 99.    The result is at most 99.'],
    ['white', 'An affix can roll when the alvl is in its Affix Level range ("1-11" = up to alvl 11).'],
    ['grey', 'Example: Monarch (quality level 72) from an item level 85 monster: 85 is not below 63,'],
    ['grey', 'so alvl = 2 x 85 - 99 = 71. From an item level 60 monster: alvl = 60 - 36 = 24.'],
    ['title', 'Quality Levels'],
    ['grey', 'Quality and magic levels of every base: Items > Weapon Bases / Equipment Bases.'],
    ['table', ['Grand Charm', 'Large Charm', 'Small Charm', 'Jewel', 'Ring', 'Amulet'],
      [['Quality Level', ['cm3', 'cm2', 'cm1', 'jew', 'rin', 'amu'].map(c => has(QL, c) ? String(QL[c]) : '')]], ''],
    ['title', 'Other Columns'],
    ['white', 'Required Level: the item needs the highest required level of its base and all its affixes.'],
    ['white', 'Frequency: how often the affix is picked compared with the others that could roll.']];
  save('skorbiswikiafruleshd.json', subpanel('SkorbisWikiAfRules', wide_page(rules, 'Affix Rules', 'Rules', null, null, AFSUB)));
}
