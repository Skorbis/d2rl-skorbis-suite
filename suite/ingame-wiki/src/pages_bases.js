// ---------- pages_bases.js: Weapon Bases + Equipment Bases (Normal | Exceptional | Elite side by side) ----------
// Bases pages. Pictures: Item Dictionary code -> HD inventory picture (jeffjks).

const GRID = { '1,1': [126, 123], '1,2': [126, 222], '1,3': [128, 323], '1,4': [127, 415], '2,1': [224, 123], '2,2': [223, 222], '2,3': [227, 323], '2,4': [222, 415] };
function gridOf(f) { return GRID[num(f.invwidth) + ',' + num(f.invheight)] || [126, 123]; }

const W_SECT = [['Axes', ['axe']], ['Maces', ['club', 'mace', 'hamm']], ['Swords', ['swor']], ['Daggers', ['knif']], ['Throwing', ['tkni', 'taxe', 'jave']],
  ['Spears', ['spea']], ['Polearms', ['pole']], ['Bows', ['bow']], ['Crossbows', ['xbow']], ['Staves', ['staf']], ['Wands', ['wand']],
  ['Scepters', ['scep']], ['Amazon Weapons', ['abow', 'aspe', 'ajav']], ['Assassin Claws', ['h2h', 'h2h2']], ['Sorceress Orbs', ['orb']]];
const A_SECT = [['Helmets', ['helm', 'circ']], ['Armors', ['tors']], ['Shields', ['shie']], ['Gloves', ['glov']], ['Boots', ['boot']], ['Belts', ['belt']],
  ['Barbarian Helmets', ['phlm']], ['Druid Pelts', ['pelt']], ['Paladin Shields', ['ashd']], ['Necromancer Heads', ['head']],
  ['Warlock Grimoires', ['grim']], ['Assassin Cloaks', ['cloa']]];

let _ITYPES = null;
function itypes() {
  if (!_ITYPES) { _ITYPES = {}; for (const r of tsv('itemtypes')) if (get(r, 'Code')) _ITYPES[r.Code] = r; }
  return _ITYPES;
}
function maxsock(row) {
  const g = num(row.gemsockets), it = itypes()[get(row, 'type')], cap = num(it ? it.MaxSockets3 : '');
  return cap ? Math.min(g, cap) : g;
}
function valid_base(r) { return get(r, 'code') && num(r.spawnable) === 1 && !num(r.quest); }

function base_stat_lines(r, kind) {
  const s = [];
  if (kind === 'w') {
    if (num(r['2handed']) && !num(r['1or2handed'])) {
      s.push([`Two-Hand Damage: ${r['2handmindam']}-${r['2handmaxdam']}`, WHITE]);
    } else {
      if (num(r.maxdam)) s.push([`One-Hand Damage: ${r.mindam}-${r.maxdam}`, WHITE]);
      if (num(r['1or2handed'])) s.push([`Two-Hand Damage: ${r['2handmindam']}-${r['2handmaxdam']}`, WHITE]);
    }
    if (num(r.maxmisdam)) s.push([`Throw Damage: ${r.minmisdam}-${r.maxmisdam}`, WHITE]);
    if (num(r.stackable) && num(r.maxstack)) s.push([`Quantity: ${num(r.maxstack)}`, WHITE]);
    s.push([`Base Speed: [${num(r.speed)}]`, WHITE]);
  } else {
    if (num(r.minac) < num(r.maxac)) s.push([['Defense:', `(${r.minac}-${r.maxac})`], 'SPLIT']);   // rolled range light blue in brackets
    else s.push([`Defense: ${r.minac}`, WHITE]);                                                        // fixed (belts 3-3): plain white
    if (num(r.block)) s.push([`Block: ${r.block}%`, WHITE]);
  }
  if (maxsock(r)) s.push([`Max Sockets: ${maxsock(r)}`, WHITE]);
  if (num(r.durability) && !num(r.nodurability) && !num(r.stackable)) s.push([`Durability: ${num(r.durability)}`, WHITE]);
  for (const [k, lab] of [['reqstr', 'Required Strength'], ['reqdex', 'Required Dexterity'], ['levelreq', 'Required Level']]) {
    if (num(r[k])) s.push([`${lab}: ${num(r[k])}`, WHITE]);
  }
  s.push([`Quality Level: ${num(r.level)}`, GREY]);
  if (num(r['magic lvl'])) s.push([`Magic Level: ${num(r['magic lvl'])}`, GREY]);
  return s;
}

const COLS = [-620, 0, 620];
function bases_page(groups, kind, title) {
  const items = []; let y = 50; const notch = [];
  const tb = (x, y, t, c, sz) => items.push({ type: 'TextBoxWidget', name: `T${items.length}`, fields: { rect: { x: CX + x, y: y }, text: t,
    style: { fontColor: c, pointSize: sz, alignment: { v: 'center', h: 'center' } } } });
  const img = (x, y, f) => items.push({ type: 'ImageWidget', name: `I${items.length}`, fields: { rect: { x: x, y: y }, filename: f } });
  tb(0, y, title, GOLD, XL); y += 100;
  for (const [sect, rows] of groups) {
    if (!rows.length) continue;
    notch.push([sect, y]);
    tb(0, y, sect, GOLD, XL); y += 80;
    ['Normal', 'Exceptional', 'Elite'].forEach((t, i) => tb(COLS[i], y, t, GOLD, LG));
    y += 70;
    const bycode = new Map(); for (const r of rows) bycode.set(r.code, r);
    const done = new Set(), fams = [];
    const sorted = rows.slice().sort((a, b) => num(a.level) - num(b.level));     // stable, like Python sorted()
    for (const r of sorted) {
      if (done.has(r.code)) continue;
      let fam = [bycode.get(get(r, 'normcode')), bycode.get(get(r, 'ubercode')), bycode.get(get(r, 'ultracode'))];
      if (!fam.some(Boolean)) fam = [r, undefined, undefined];
      for (const f of fam) if (f) done.add(f.code);
      fams.push(fam);
    }
    for (const fam of fams) {
      const fh = Math.max(...fam.filter(Boolean).map(f => gridOf(f)[1]));
      let maxl = 0;
      fam.forEach((f, i) => {
        if (!f) return;
        const x = COLS[i];
        const [gw, gh] = gridOf(f);
        const gx = CX + x - floorDiv(gw, 2), gy = y + floorDiv(fh - gh, 2);
        img(gx, gy, `PANEL\\SkorbisWiki\\grid_${num(f.invwidth)}x${num(f.invheight)}`);
        const bp = base_picture(f.code);
        if (bp) img(gx + 16, gy + 16, bp); else PIC_NONE_BASES.push(f.name.trim());
        const ly = y + fh + 40; tb(x, ly, f.name.trim(), WHITE, TXT);
        const sl = base_stat_lines(f, kind);
        sl.forEach(([t, c], j) => {
          if (c === 'SPLIT') split_widgets(items, x, ly + LH + 4 + j * LH, t[0], t[1]);
          else tb(x, ly + LH + 4 + j * LH, t, c, TXT);
        });
        maxl = Math.max(maxl, sl.length);
      });
      y += fh + 40 + LH + 4 + maxl * LH + 70;
    }
    y += 60;
  }
  const total = y - 60;
  items.push({ type: 'TextBoxWidget', name: 'Spacer', fields: { rect: { x: CX, y: total }, text: '' } });
  const bar = scroll_bar(notch, total, 1555);
  const center = { type: 'Widget', name: 'CenterSection', fields: { anchor: { x: 0.5, y: 0.5 }, rect: { x: 0, y: -785 } }, children: [
    { type: 'ScrollViewWidget', name: 'ScrollView', fields: { rect: { x: VIEW_X, y: -55, width: VIEW_W, height: 1555 },
      scrollControllerName: 'ScrollController' }, children: items }] };
  wikiDebug('Skorbis Ingame Wiki:', title, 'widgets', items.length, 'height', total);
  return [bar, center];
}

// ---- picture of a base code (Item Dictionary list; a base from another mod: a known code with the same
// hd\items\items.json asset, e.g. a new axe that reuses the Hand Axe model). No guessed sprite paths: the grimoires' sprite
// ("tome") is not their items.json asset ("tome_book"), so an unknown asset = no picture + a log line.
let _ASSET = null;
const PIC_NONE_BASES = [];
function base_picture(code) {
  if (has(DATA_item_images, code)) return DATA_item_images[code];
  if (_ASSET === null) {
    _ASSET = { code: {}, pic: {} };
    let list = [];
    try { list = D2RMM.readJson('hd\\items\\items.json') || []; } catch (e) { list = []; }
    for (const e of Array.isArray(list) ? list : []) for (const c of Object.keys(e || {})) if (e[c] && e[c].asset) _ASSET.code[c] = e[c].asset;
    for (const c of Object.keys(DATA_item_images)) { const a = _ASSET.code[c]; if (a && !has(_ASSET.pic, a)) _ASSET.pic[a] = DATA_item_images[c]; }
  }
  const a = has(_ASSET.code, code) ? _ASSET.code[code] : null;
  return a && has(_ASSET.pic, a) ? _ASSET.pic[a] : null;
}
function build_bases() {
  const weapons = tsv('weapons').filter(valid_base), armor = tsv('armor').filter(valid_base);
  save('skorbiswikiitweaponbaseshd.json', subpanel('SkorbisWikiItWeaponBases', [second_row('Weapon Bases')].concat(
    bases_page(W_SECT.map(([t, c]) => [t, weapons.filter(r => c.includes(r.type))]), 'w', 'Weapon Bases'))));
  save('skorbiswikiitarmorbaseshd.json', subpanel('SkorbisWikiItArmorBases', [second_row('Equipment Bases')].concat(
    bases_page(A_SECT.map(([t, c]) => [t, armor.filter(r => c.includes(r.type))]), 'a', 'Equipment Bases'))));
  if (PIC_NONE_BASES.length) console.warn(`Skorbis Ingame Wiki: no picture for ${PIC_NONE_BASES.length} base items (unknown to the Item Dictionary list and to hd\\items\\items.json): ${PIC_NONE_BASES.join(', ')}`);
}
