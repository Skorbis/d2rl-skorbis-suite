// ---------- pages_world.js: top tab "World" ----------
// Zones (Act I-V from levels.txt + monstats.txt, Terror Zones from hd\global\excel\desecratedzones.json), Difficulties
// (difficultylevels.txt), Monsters (monstats.txt, superuniques.txt), Mechanics - as the mods above left the tables.
const WSUB = [['Zones', 'SkorbisWikiWoZoneAct1'], ['Difficulties', 'SkorbisWikiWoDifficulties'], ['Monsters', 'SkorbisWikiWoMonsters'], ['Mechanics', 'SkorbisWikiWoMechanics']];
const ZTABS = ['I', 'II', 'III', 'IV', 'V'].map((n, i) => [`Act ${n}`, `SkorbisWikiWoZoneAct${i + 1}`]).concat([['Terror Zones', 'SkorbisWikiWoZoneTerror']]);
const EL = [['Fi', 'Fire', '$FontColorRed'], ['Co', 'Cold', '$FontColorBlue'], ['Li', 'Lightning', '$FontColorYellow'], ['Po', 'Poison', '$FontColorGreen'],
  ['Dm', 'Physical', '$FontColorGold'], ['Ma', 'Magic', '$FontColorOrange']];
// one column per difficulty ('area level / elite packs'), immunities in fixed slots
const ZC_NAME = [-1660, -1000], ZC_N = [-990, -730], ZC_NM = [-720, -460], ZC_H = [-450, -190], ZC_WP = [-180, 20], ZC_IMM = [30, 1000];
const IMMSZ = 26, ZGAP = 34;
const ZINTRO = ['Nightmare and Hell: monster level = area level (champions +2, uniques +3).',
  'Normal: monsters keep their own level. Item level of a drop = monster level.',
  null,                             // the "picks N monster types" line, built from levels.txt NumMon (zintro_pick)
  'Each difficulty: area level / elite packs (random champion and unique groups).',
  'Immunities in Hell: white = can appear, in colour = in every game.',
  'Not counted: super uniques, act bosses, map-placed monsters (seals, Baal waves).'];
const pyInt = v => num(v);          // Python int(num(v or 0))
const isDigits = s => /^\d+$/.test(s);

// monster modifier names (monumod.txt id -> the game's name); unknown id = "Modifier <id> (<code>)"
const MODN = { 5: 'Extra Strong', 6: 'Extra Fast', 7: 'Cursed', 8: 'Magic Resistant', 9: 'Fire Enchanted', 17: 'Lightning Enchanted', 18: 'Cold Enchanted',
  23: 'Poison Enchanted', 25: 'Mana Burn', 26: 'Teleportation', 27: 'Spectral Hit', 28: 'Stone Skin', 29: 'Multiple Shots', 30: 'Aura Enchanted' };
// "Each game picks N of a zone's monster types" from NumMon - the usual N, then the zones
// whose NumMon is lower than their number of monster types (vanilla: Bloody Foothills 2). Zones with fewer types than N are not
// listed (the game simply takes all of them).
function zintro_pick(picks) {
  const cnt = {}; for (const p of picks) cnt[p.n] = (cnt[p.n] || 0) + 1;
  let n = 0; for (const k of Object.keys(cnt)) if (!n || cnt[k] > cnt[n]) n = k;
  const ex = picks.filter(p => p.n !== num(n));
  const tail = !ex.length ? '' : ex.length <= 3 ? ` (${ex.map(p => `${p.name}: ${p.n}`).join(', ')})` : ` (${ex.length} zones differ)`;
  return `Each game picks ${n} of a zone's monster types${tail}.`;
}

function zone_page(rows, title, third, pickline) {
  const items = [], notch = []; let y = 40;
  const tb = (x, y, t, c, sz, h, w) => tbox(items, x, y, t, c, sz === undefined ? TXT : sz, h, w === undefined ? undefined : pyRound(w));
  const X = sx => sx + WCX, mid = c => (c[0] + c[1]) / 2;
  const _zw = EL.map(([, n]) => pen_w(n) * IMMSZ / TXT + ZGAP); _zw[_zw.length - 1] -= ZGAP;
  const ZX0 = ZC_IMM[0] + (ZC_IMM[1] - ZC_IMM[0] - _zw.reduce((a, b) => a + b, 0)) / 2;
  const ZSLOTX = EL.map((e, i) => ZX0 + _zw.slice(0, i).reduce((a, b) => a + b, 0));
  tb(X(-1340), y, title, GOLD, XL, 'center', 2680); y += 90;
  for (const t of ZINTRO) { tb(X(-1340), y, t === null ? pickline : t, GREY, TXT, 'center', 2680); y += LH; }
  const secs = [];
  // the plain zones first, then the special blocks (Act V: Colossal Summit was after the Uber block)
  for (const r of rows.filter(r => !r.sect).concat(rows.filter(r => r.sect))) {
    const s = r.sect || 'Zones';
    if (!secs.length || secs[secs.length - 1][0] !== s) secs.push([s, []]);
    secs[secs.length - 1][1].push(r);
  }
  for (const [sect, rs] of secs) {
    y += 40; notch.push([sect, y]); tb(X(-1340), y, sect, GOLD, XL, 'center', 2680); y += 80;
    tb(X(mid([ZC_N[0], ZC_H[1]])), y, 'Area Level / Elite Packs', GOLD); y += LH - 4;
    tb(X(ZC_NAME[0]), y, 'Zone', GOLD, TXT, 'left', ZC_NAME[1] - ZC_NAME[0]);
    for (const [c, h] of [[ZC_N, 'Normal'], [ZC_NM, 'Nightmare'], [ZC_H, 'Hell']]) tb(X(mid(c)), y, h, GOLD);
    tb(X(mid(ZC_WP)), y, 'Waypoint', GOLD, 26);
    tb(X(ZX0), y, 'Immunities (Hell)', GOLD, TXT, 'left', ZC_IMM[1] - ZX0);
    y += ROW_H + 2;
    rs.forEach((r, k) => {
      if (k % 2 === 0) items.push({ type: 'RectangleWidget', name: `R${items.length}`, fields: { rect: { x: X(ZC_NAME[0] - 20), y: y - floorDiv(ROW_H, 2),
        width: ZC_IMM[1] - ZC_NAME[0] + 40, height: ROW_H }, color: STRIPE() } });
      tb(X(ZC_NAME[0]), y, r.name, WHITE, pen_w(r.name) <= ZC_NAME[1] - ZC_NAME[0] ? TXT : 26, 'left', ZC_NAME[1] - ZC_NAME[0]);
      [ZC_N, ZC_NM, ZC_H].forEach((c, i) => {        // "/" at a fixed spot so the columns line up
        const m = mid(c) - 10;
        tb(X(m - 22 - 150), y, r.lv[i], BLUE, TXT, 'right', 150); tb(X(m), y, '/', GREY); tb(X(m + 22), y, r.packs[i], WHITE, TXT, 'left', 150);
      });
      if (r.wp) tb(X(mid(ZC_WP)), y, 'yes', WHITE);
      const have = {}; for (const [n, c] of r.imm) have[n] = c;
      EL.forEach(([, n], i) => { if (has(have, n)) tb(X(ZSLOTX[i]), y, n, have[n], IMMSZ, 'left', _zw[i] + ZGAP); });
      y += ROW_H;
    });
    y += 20;
  }
  const total = y + 60;
  return [second_row('Zones', WSUB), third_row(ZTABS, third)].concat(wide_finish(items, notch, total));
}

function build_world_pages() {
  // each World page in its own try - a table another mod changed in a way the Wiki does not
  // expect stops only that page (D2RMM log error, that page is missing), never the whole World tab.
  const _part = (what, f) => { try { f(); } catch (e) { console.error(`Skorbis Ingame Wiki: World > ${what} stopped - that page is missing (${e && e.message ? e.message : e})`); } };
  const LVNAME = stringsMap('levels'), MONNAME = stringsMap('monsters');
  const MST = {}; for (const r of tsv('monstats')) if (r.Id) MST[r.Id] = r;
  const MUCODE = {}; for (const r of tsv('monumod')) if (r.id) MUCODE[num(r.id)] = r.uniquemod;
  const modname = v => has(MODN, v) ? MODN[v] : `Modifier ${v}${MUCODE[v] ? ` (${MUCODE[v]})` : ''}`;
  const mon_imm = (mid, depth) => {
    depth = depth || 0; const m = has(MST, mid) ? MST[mid] : null; let out = new Set();
    if (!m || depth > 2) return out;
    for (const [k, n] of EL) { const v = get(m, `Res${k}(H)`); if (isDigits(v.replace(/^-+/, '')) && parseInt(v, 10) >= 100) out.add(n); }
    for (const k of ['minion1', 'minion2']) if (m[k] && m[k] !== mid) for (const x of mon_imm(m[k], depth + 1)) out.add(x);
    return out;
  };
  const _pk = (a, b) => { a = pyInt(a); b = pyInt(b); return a === b ? String(a) : `${a}-${b}`; };
  const lvname = k => has(LVNAME, k) ? LVNAME[k] : k;
  const ZONES = [[], [], [], [], []], picks = [], oddact = [];
  const levels = tsv('levels');
  for (const r of levels) {
    if (!r.Id || !r.MonLvlEx) continue;          // towns and empty rows have no area level
    const act = parseInt(r.Act, 10);
    if (!(act >= 0 && act <= 4)) { oddact.push(`${lvname(r.LevelName)} (Act ${r.Act})`); continue; }
    const mons = []; for (let i = 1; i <= 25; i++) if (r[`nmon${i}`]) mons.push(r[`nmon${i}`]);
    if (pyInt(r.NumMon) && pyInt(r.NumMon) <= mons.length) picks.push({ name: lvname(r.LevelName), n: pyInt(r.NumMon) });
    const per = mons.map(m => mon_imm(m));
    const im = new Set(); for (const p of per) for (const x of p) im.add(x);
    // a game picks NumMon different types -> an immunity is guaranteed when fewer than NumMon types lack it
    const pick = Math.min(pyInt(r.NumMon) || mons.length, mons.length);
    const sure = new Set([...im].filter(n => per.filter(p => !p.has(n)).length < pick));
    const uber = [133, 134, 135, 136].includes(parseInt(r.Id, 10));
    const zname = uber && lvname(r.LevelName) === 'Tristram' ? 'Uber Tristram' : lvname(r.LevelName);    // not the Act I Tristram
    ZONES[act].push({ id: parseInt(r.Id, 10), name: zname, lv: [r.MonLvlEx, r['MonLvlEx(N)'], r['MonLvlEx(H)']],
      wp: r.Waypoint !== '255', packs: ['', '(N)', '(H)'].map(d => _pk(r[`MonUMin${d}`], r[`MonUMax${d}`])),
      imm: EL.filter(([, n]) => im.has(n)).map(([, n, c]) => [n, sure.has(n) ? c : WHITE]), sect: uber ? 'Pandemonium Event (Uber Levels)' : null });
  }
  if (oddact.length) console.warn(`Skorbis Ingame Wiki: ${oddact.length} zone(s) with an act outside I-V left out of World > Zones: ${oddact.join(', ')}`);
  const pickline = zintro_pick(picks);
  ZTABS.slice(0, 5).forEach(([label, panel], a) => _part(`Zones ${label}`, () => save(panel.toLowerCase() + 'hd.json', subpanel(panel, zone_page(ZONES[a], label, label, pickline)))));

  // ---- Terror Zones ----
  _part('Terror Zones', () => {
  const _DZ = D2RMM.readJson('hd\\global\\excel\\desecratedzones.json').desecrated_zones[0];
  // a terror-zone mod made before Reign of the Warlock has no "rotw" block -> the Lord of Destruction values
  const _rotw = !!_DZ.game_difficulties.rotw;
  if (!_rotw) console.log('Skorbis Ingame Wiki: desecratedzones.json has no Reign of the Warlock values (older terror-zone mod) - World > Terror Zones shows the Lord of Destruction values');
  const _GD = _rotw ? _DZ.game_difficulties.rotw : _DZ.game_difficulties.expansion, _DF = ['normal', 'nightmare', 'hell'].map(d => _GD[d].defaults);
  const LVROW = {}; for (const r of levels) if (r.Id) LVROW[r.Id] = r;
  const badlv = [];
  const lvn = i => { if (has(LVROW, String(i))) return lvname(LVROW[String(i)].LevelName); if (!badlv.includes(i)) badlv.push(i); return `Level ${i}`; };
  const tz_rows = act => {
    const out = [];
    for (const z of _DZ.zones || []) {
      if (!z.levels || !z.levels.length || !replaceAll(String(z.id), '_', '-').startsWith(`Act${act}-`)) continue;
      const names = z.levels.map(l => lvn(l.level_id));
      const seen = []; for (const n of names) if (!seen.includes(n)) seen.push(n);
      const cnt = n => names.filter(x => x === n).length;
      const txt = seen.map(n => cnt(n) > 1 ? `${n} (x${cnt(n)})` : n).join(', ');
      const wps = []; for (const l of z.levels) if (l.waypoint_level_id) { const w = lvn(l.waypoint_level_id); if (!wps.includes(w)) wps.push(w); }
      out.push([seen[0], 'TEXT', txt + '  -  Waypoint: ' + wps.join(', ')]);
    }
    return out;
  };
  const HNAME = ['Herald of Fright', 'Herald of Dread', 'Herald of Fear', 'Herald of Horror', 'Herald of Terror'];
  const HEXTRA = ['-', '-', '+1', '+1', '+2'];
  const herald_start = t => {       // logistic zone-chance curve: first % of zone completion where the chance is above 0
    const f = c => t.zone_chance_asymptote / (1 + Math.exp(-t.zone_chance_slope * (c - t.zone_chance_midpoint))) + t.zone_chance_vertical_shift;
    for (let c = 0; c <= 100; c++) if (f(c) > 0) return c;
    return 100;
  };
  const hell = _GD.hell, pool = hell.always_unique_mod_pool || [], tot = pool.reduce((a, m) => a + m.chance, 0) || 1;
  const herald = _DF[2].herald_tiers || [];
  const d = Math.trunc;
  const auraBoost = (_DF[2].unique_mod_chance_boosts || []).find(b => b.unique_mod === 30);
  const rng2 = (a, b) => a === b ? String(a) : `${a}-${b}`;
  const hname = i => i < HNAME.length ? HNAME[i] : 'Herald';           // a mod with more than 5 tiers
  let tz = [['grey', typeof _DZ.zone_duration_minutes === 'number' ? `One zone group is terrorized at a time and changes every ${d(_DZ.zone_duration_minutes) === 1 ? 'minute' : `${d(_DZ.zone_duration_minutes)} minutes`}.`
      : 'One zone group is terrorized at a time.'],
    ['grey', _rotw ? 'Values from desecratedzones.json (Reign of the Warlock games).' : 'Values from desecratedzones.json (Lord of Destruction games - the file has no Reign of the Warlock values).'],
    ['title', 'Monster Level'],
    ['table', ['Normal', 'Nightmare', 'Hell'], [
      ['Monster level', _DF.map(x => `${x.bound_incl_min}-${x.bound_incl_max}`)],
      ['Above your level', _DF.map(x => `+${x.boost_level}`)],
      ['Experience', _DF.map(x => `+${x.boost_experience_percent}%`)]], ''],
    ['grey', `Monsters are your character level + ${d(_DF[2].boost_level)}, kept inside the range of the difficulty.`],
    ['grey', 'Champions +2 and uniques +3 on top. Drops use the higher monster level.']];
  if (pool.length) tz = tz.concat([['title', 'Unique Monsters (Hell)'],
    ['white', 'Every unique monster in a Hell terror zone gets one extra modifier from this list:'],
    ['table', ['Chance'], pool.map(m => [modname(m.unique_mod), [`${pyRound(100 * m.chance / tot)}%`]]), 'Modifier']]);
  if (auraBoost) tz.push(['grey', `Aura Enchanted is ${d(auraBoost.boost)}x more likely than usual in Hell terror zones.`]);
  if (herald.length) tz = tz.concat([['title', 'Heralds (Hell)'],
    ['white', 'Heralds only appear in Hell terror zones: purple glow, own minions.'],
    ['white', 'Heralds always have two auras, which also help nearby monsters.'],
    ['white', 'Besides the normal elite auras they can also get Concentration, Vigor and Thorns.'],
    ['white', 'The more of the zone you clear, the higher the chance that a Herald spawns.'],
    ['white', 'Chat: "A Herald is hunting you in <zone>!" - it waits until you come close.'],
    ['white', 'Each Herald you kill makes the next one a tier higher, up to Tier 5.'],
    ['white', 'The tier is kept per game - leaving the game starts again at Tier 1.'],
    ['white', 'Worldstone Shards terrorize a whole act, to keep raising the tier.'],
    ['white', 'Heralds have a higher chance to drop Latent Sunder Charms (higher tier = better).'],
    ['table', [['Herald', ['Life', 'Damage', 'Drop Level']], ['Minions', ['Count', 'Life', 'Damage']], 'Modifiers'],
      herald.map((h, i) => [`${i + 1} - ${hname(i)}`, [`+${h.herald_health_boost_percent}%`, `+${h.herald_damage_boost_percent}%`,
        `+${h.herald_treasure_class_level_boost !== undefined ? h.herald_treasure_class_level_boost : 0}`, rng2(h.min_minions, h.max_minions),
        `+${h.minion_health_boost_percent}%`, `+${h.minion_damage_boost_percent}%`, rng2(h.min_unique_mods, h.max_unique_mods)]]), 'Tier'],
    ['grey', "Drop Level = higher treasure class level for the Herald's drops."],
    ['table', ['Starts at', 'Extra Items'], herald.map((h, i) => [`${i + 1} - ${hname(i)}`, [`${herald_start(h)}% cleared`, i < HEXTRA.length ? HEXTRA[i] : '']]), 'Tier'],
    ['grey', 'Starts at = how much of the zone must be cleared before that tier can spawn.'],
    ['grey', 'Bigger levels count more (Catacombs, Kurast). Extra Items: d2emu, Diablo Wiki.'],
    ['grey', 'Since patch 3.2 spawns depend on clearing the zone (before: a chance per elite kill).']]);
  ['I', 'II', 'III', 'IV', 'V'].forEach((an, i) => { tz = tz.concat([['title', `Act ${an} Terror Zones`], ['table', ['Zones in the group'], tz_rows(i + 1), 'Group']]); });
  if (badlv.length) console.warn(`Skorbis Ingame Wiki: desecratedzones.json names level id(s) ${badlv.join(', ')} that levels.txt does not have - shown as "Level <id>" on World > Terror Zones`);
  save('skorbiswikiwozoneterrorhd.json', subpanel('SkorbisWikiWoZoneTerror', wide_page(tz, 'Terror Zones', 'Zones', ZTABS, 'Terror Zones', WSUB)));
  });

  // ---- Difficulties ----
  const DL = {}; for (const r of tsv('difficultylevels')) DL[r.Name] = r;
  const D3 = ['Normal', 'Nightmare', 'Hell'].map(n => has(DL, n) ? DL[n] : null);
  const pct = k => D3.map(x => x ? `${num(x[k])}%` : '-');
  const div = k => D3.map(x => !x ? '-' : num(x[k]) <= 1 ? 'full' : `1/${num(x[k])}`);
  if (D3.includes(null)) console.warn('Skorbis Ingame Wiki: difficultylevels.txt has no row "' + ['Normal', 'Nightmare', 'Hell'].filter((n, i) => !D3[i]).join('", "') + '" - shown as "-" on World > Difficulties / Mechanics');
  _part('Difficulties', () => {
  const diff = [['grey', 'What changes when you move up a difficulty (values from difficultylevels.txt).'],
    ['title', 'What Changes'],
    ['table', ['Normal', 'Nightmare', 'Hell'], [
      ['Resistances', pct('ResistPenalty')],
      ['Experience lost on death', pct('DeathExpPenalty')],
      ['Life and mana leech', div('LifeStealDivisor')],
      ['Freeze and chill on monsters', div('MonsterFreezeDivisor')],
      ['Monster skill levels', D3.map(x => !x ? '-' : `+${num(x.MonsterSkillBonus)}`)],
      ['Static Field stops at', D3.map(x => !x || !num(x.StaticFieldMin) ? '-' : `${num(x.StaticFieldMin)}% life`)],
      ['Mercenary damage vs bosses', pct('MercenaryDamagePercentVSBoss')]], ''],
    ['grey', 'The resistance penalty is already included in the Character window.'],
    ['grey', 'Leech 1/3 = a third of the stolen life and mana. Freeze 1/4 = a quarter as long.'],
    ['title', 'Quest Rewards (every difficulty)'],
    ['table', ['Reward'], [
      ['Den of Evil (Act I)', 'TEXT', '+1 skill point'],
      ["Radament's Lair (Act II)", 'TEXT', '+1 skill point'],
      ['The Golden Bird (Act III)', 'TEXT', '+20 Life (Potion of Life)'],
      ["Lam Esen's Tome (Act III)", 'TEXT', '+5 stat points'],
      ['The Fallen Angel (Act IV)', 'TEXT', '+2 skill points (Izual)'],
      ['Prison of Ice (Act V)', 'TEXT', '+10 to all Resistances (Scroll of Resistance)'],
      ['Tools of the Trade (Act I)', 'TEXT', 'Charsi imbues one item (normal item -> rare)'],
      ['Siege on Harrogath (Act V)', 'TEXT', 'Larzuk adds sockets to one item'],
      ['Betrayal of Harrogath (Act V)', 'TEXT', 'Anya personalizes one item']], 'Quest'],
    ['grey', 'All three difficulties: 12 skill points, 15 stat points, +60 Life, +30 Resistances.'],
    ['title', 'Unlocking'],
    ['white', 'Nightmare opens after Baal is killed in Normal, Hell after Baal in Nightmare.'],
    ['white', 'The Secret Cow Level portal opens in each difficulty after killing Baal there.']];
  save('skorbiswikiwodifficultieshd.json', subpanel('SkorbisWikiWoDifficulties', wide_page(diff, 'Difficulties', 'Difficulties', null, null, WSUB)));
  });

  // ---- Monsters ----
  _part('Monsters', () => {
  // place list keyed by the superuniques.txt "Superunique" column (an ID that a rename in the strings does not
  // change); the shown name comes from the strings. Rows in superunique_unused = Blizzard leftovers that never spawn (hidden).
  // Any other row (another mod's new super unique) goes to "Super Uniques - Other" with "Place not known".
  const SULOC = DATA_world_texts.superunique_locations, SUOFF = DATA_world_texts.superunique_unused;
  const SU = { 1: [], 2: [], 3: [], 4: [], 5: [], other: [] };
  const monname = k => has(MONNAME, k) ? MONNAME[k] : k;
  for (const r of tsv('superuniques')) {
    if (!r.Superunique || !r.Class) continue;
    if (!has(SULOC, r.Superunique) && SUOFF.includes(r.Superunique)) continue;
    const nm = monname(r.Name);
    const [a, loc] = has(SULOC, r.Superunique) ? SULOC[r.Superunique] : ['other', 'Place not known'], m = has(MST, r.Class) ? MST[r.Class] : {};
    const ns = m.NameStr !== undefined ? m.NameStr : r.Class, base = has(MONNAME, get(m, 'NameStr')) ? MONNAME[m.NameStr] : ns;
    const mods = [1, 2, 3].map(i => num(r[`Mod${i}`])).filter(v => has(MODN, v)).map(v => MODN[v]);
    const mn = num(r.MinGrp), mx = num(r.MaxGrp);
    const grp = !mx ? '' : ` - ${mn === mx ? mn : `${mn}-${mx}`} ${mx === 1 ? 'minion' : 'minions'}`;
    SU[a].push([nm, 'TEXT', `${loc} - ${base} - ${mods.length ? mods.join(', ') : 'no fixed modifiers'}${grp}`]);
  }
  if (SU.other.length) console.log(`Skorbis Ingame Wiki: ${SU.other.length} super unique(s) of other mods on World > Monsters ("Place not known"): ${SU.other.map(x => x[0]).join(', ')}`);
  const RESC = { Dm: '$FontColorGold', Ma: '$FontColorOrange', Fi: '$FontColorRed', Li: '$FontColorYellow', Co: { r: 130, g: 197, b: 255, a: 255 }, Po: '$FontColorGreen' };
  const noboss = [];
  const boss_row = (label, mid, hell_only) => {
    if (!has(MST, mid)) { noboss.push(`${label} (${mid})`); return null; }       // another mod renamed / removed the row
    const m = MST[mid], lv = hell_only ? ['-', '-', m['Level(H)']] : [m.Level, m['Level(N)'], m['Level(H)']];
    const res = ['Dm', 'Ma', 'Fi', 'Li', 'Co', 'Po'].map(k => { const v = num(m[`Res${k}(H)`]); return v >= 100 ? [String(v), RESC[k]] : String(v); });
    return [label, lv.concat(res)];
  };
  const bosses = rows => rows.filter(x => x !== null);
  const BHEAD = [['Level', ['Normal', 'NM', 'Hell']], ['Resistances in Hell (%)', ['Physical', 'Magic', 'Fire', 'Lightning', 'Cold', 'Poison']]];
  let mons = [['grey', 'Monster modifiers, act bosses, ubers and super uniques. 100% or more = immune (in colour).'],
    ['title', 'Monster Modifiers'],
    ['white', 'Unique monsters get random modifiers. Champions come as packs without them.'],
    ['table', ['What it does'], DATA_world_texts.monster_modifiers.map(([n, t]) => [n, 'TEXT', t]), 'Modifier'],
    ['title', 'Act Bosses'],
    ['table', BHEAD, bosses([boss_row('Andariel', 'andariel'), boss_row('Duriel', 'duriel'), boss_row('Mephisto', 'mephisto'), boss_row('Izual', 'izual'),
      boss_row('Diablo', 'diablo'), boss_row('Baal', 'baalcrab'), boss_row('Talic (Ancient)', 'ancientbarb1'), boss_row('Madawc (Ancient)', 'ancientbarb2'),
      boss_row('Korlic (Ancient)', 'ancientbarb3')]), 'Boss'],
    ['title', 'Ubers (Pandemonium Event, Hell)'],
    ['table', BHEAD, bosses([boss_row('Lilith', 'uberandariel', true), boss_row('Uber Duriel', 'uberduriel', true), boss_row('Uber Izual', 'uberizual', true),
      boss_row('Uber Mephisto', 'ubermephisto', true), boss_row('Uber Diablo', 'uberdiablo', true), boss_row('Uber Baal', 'uberbaal', true)]), 'Boss'],
    ['grey', 'How to open the portals: Recipes > Portals.'],
    ['title', 'Colossal Ancients (Hell)'],
    ['table', BHEAD, bosses([boss_row('Colossal Talic', 'colossal1', true), boss_row('Colossal Madawc', 'colossal2', true), boss_row('Colossal Korlic', 'colossal3', true)]), 'Ancient'],
    ['grey', 'Opened with the five Colossal Ancient Statues (Recipes > Portals).']];
  if (noboss.length) console.warn(`Skorbis Ingame Wiki: monstats.txt has no row for ${noboss.join(', ')} - left out of World > Monsters`);
  ['I', 'II', 'III', 'IV', 'V'].forEach((an, i) => { mons = mons.concat([['title', `Super Uniques Act ${an}`], ['table', ['Where - Monster - Fixed Modifiers'], SU[i + 1], 'Name']]); });
  if (SU.other.length) mons = mons.concat([['title', 'Super Uniques - Other'], ['table', ['Where - Monster - Fixed Modifiers'], SU.other, 'Name'],
    ['grey', 'Added by other mods - the Wiki does not know where they spawn.']]);
  mons.push(['grey', 'Super uniques spawn in the same place every game, with their fixed modifiers.']);
  save('skorbiswikiwomonstershd.json', subpanel('SkorbisWikiWoMonsters', wide_page(mons, 'Monsters', 'Monsters', null, null, WSUB)));
  });

  // ---- Mechanics: formulas and rules (vanilla), numbers from the tables where they exist ----
  _part('Mechanics', () => {
  const MFV = [100, 200, 300, 500, 800, 1000], eff = (m, c) => floorDiv(m * c, m + c);
  const rf = D3[0] && has(D3[0], 'ResistFloor') && D3[0].ResistFloor ? num(D3[0].ResistFloor) : -100;
  const mech = [['grey', 'How the game calculates some of the most important things (vanilla rules).'],
    ['title', 'Chance to Hit'],
    ['white', 'Chance = 2 x AR / (AR + Defense) x your level / (your level + monster level).'],
    ['white', "AR = your Attack Rating, Defense = the monster's defense."],
    ['white', 'Always between 5% and 95%. Most spells always hit.'],
    ['title', 'Chance to Block'],
    ['white', 'Block = shield block % x (Dexterity - 15) / (2 x your level), at most 75%.'],
    ['white', 'While running you block much less. Faster Block Rate shortens the block.'],
    ['title', 'Magic Find'],
    ['white', 'Magic Find has diminishing returns for unique, set and rare items.'],
    ['table', MFV.map(m => `${m}% MF`), [['Unique', MFV.map(m => `${eff(m, 250)}%`)], ['Set', MFV.map(m => `${eff(m, 500)}%`)],
      ['Rare', MFV.map(m => `${eff(m, 600)}%`)], ['Magic', MFV.map(m => `${m}%`)]], 'Item quality'],
    ['grey', 'Effective MF = MF x f / (MF + f) - f = 250 unique, 500 set, 600 rare.'],
    ['title', 'Life and Mana Leech'],
    ['white', 'Leech gives a part of the physical damage you deal back as life or mana.'],
    ['table', ['Normal', 'Nightmare', 'Hell'], [['Leech', div('LifeStealDivisor')]], ''],
    ['white', 'Some monsters (many bosses, undead) also resist leech on their own.'],
    ['title', 'Crushing Blow'],
    ['white', 'Removes a quarter of the current life of a monster.'],
    ['white', 'Champions, uniques and bosses: an eighth.'],
    ['white', 'Half as much with ranged attacks. Physical resistance lowers it too.'],
    ['title', 'Deadly Strike and Critical Strike'],
    ['white', 'Doubles the physical damage of a hit.'],
    ['white', 'Both together: chance = 1 - (1 - Deadly) x (1 - Critical).'],
    ['title', 'Open Wounds'],
    ['white', 'The monster bleeds for a few seconds. Damage grows with your level.'],
    ['white', 'Open Wounds does not stack.'],
    ['title', 'Resistances and Immunities'],
    ['white', 'A monster with 100% or more in an element is immune to it.'],
    ['white', '-% Enemy Resistance items (and masteries) do not work on immune monsters.'],
    ['white', 'Lower Resist and Conviction work at 1/5 strength on immune monsters.'],
    ['white', 'That is enough to break immunities that are only a little above 100%.'],
    ['white', 'Each Sunder charm breaks the immunity to its own element.'],
    ['white', `Monster resistances can not go below ${rf}%.`],
    ['title', 'Faster Run/Walk'],
    ['white', 'Diminishing returns: effective FRW = 150 x FRW / (150 + FRW).'],
    ['white', 'Heavy armor and shields slow you down.'],
    ['title', 'Players Setting'],
    ['white', 'Each extra player (or /players in single player): +50% monster life and experience.'],
    ['white', 'More players also means fewer empty drops (better chance for items).']];
  save('skorbiswikiwomechanicshd.json', subpanel('SkorbisWikiWoMechanics', wide_page(mech, 'Mechanics', 'Mechanics', null, null, WSUB)));
  });
}
