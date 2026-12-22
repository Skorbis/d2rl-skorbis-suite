// ---------- pages_recipes.js: top tab "Recipes" ----------
// Recipes from cubemain.txt as the mods above left them: Gems & Runes, Crafting, Modify Items, Create Items, Portals (16 pages).
// Pictures: a picture is a path string, a recoloured picture object {filename, ...} or null; a CELL is [picture, [w, h]]
// (drawn centred in a bigger frame). Uses the shared helpers of pages_uniques.js / pages_misc.js.

// 6th tab "Other" = every enabled cubemain row no other Recipes page shows (other mods).
const CSUB = [['Gems & Runes', 'SkorbisWikiCuGems'], ['Crafting', 'SkorbisWikiCuCraftHitPower'], ['Modify Items', 'SkorbisWikiCuModUpgrading'],
  ['Create Items', 'SkorbisWikiCuNewRerolls'], ['Portals', 'SkorbisWikiCuPortals'], ['Other', 'SkorbisWikiCuOther']];
const CTHIRD = {
  'Gems & Runes': [['Gems', 'SkorbisWikiCuGems'], ['Runes', 'SkorbisWikiCuRunes']],
  'Crafting': [['Hit Power', 'SkorbisWikiCuCraftHitPower'], ['Blood', 'SkorbisWikiCuCraftBlood'], ['Caster', 'SkorbisWikiCuCraftCaster'], ['Safety', 'SkorbisWikiCuCraftSafety']],
  'Modify Items': [['Upgrading', 'SkorbisWikiCuModUpgrading'], ['Sockets', 'SkorbisWikiCuModSockets'], ['Repair', 'SkorbisWikiCuModRepair'], ['Charms', 'SkorbisWikiCuModCharms']],
  'Create Items': [['Rerolls', 'SkorbisWikiCuNewRerolls'], ['Jewelry', 'SkorbisWikiCuNewJewelry'], ['Magic Items', 'SkorbisWikiCuNewMagicItems'],
    ['Weapons & Ammo', 'SkorbisWikiCuNewWeaponsAmmo'], ['Consumables', 'SkorbisWikiCuNewConsumables'], ['Quest Items', 'SkorbisWikiCuNewQuestItems']],
  'Portals': [], 'Other': [] };
const CUBE_GAP = 80, CUBE_PLUS = 44, CUBE_ARROW = [110, 56], CUBE_ARROW_PAD = 40;
// Skorbis 2026-12-04: one line at the top of every Recipes page
const CUBE_INTRO = [['Recipes are made in the Horadric Cube: put the items in and press Transmute.', GREY]];
const gridOfSize = s => GRID[s[0] + ',' + s[1]] || [126, 123];

// recipe rows: input frames with a gold + between them, gold arrow, output frame; result name + ingredient line + info lines.
// sections = [[title, [[inputs [[pic, size]], output [pic, size], name (or [name, colour]), lines [[text, colour]]]]]]
function cube_page(sections, title, second, tabs, third, intro) {
  const items = [], notch = []; let y = 40;
  const tb = (y, t, c, sz) => items.push({ type: 'TextBoxWidget', name: `T${items.length}`, fields: { rect: { x: CX, y: y }, text: t,
    style: { fontColor: c, pointSize: sz, alignment: { v: 'center', h: 'center' } } } });
  const img = (x, y, f) => {
    if (f && typeof f === 'object') { items.push({ type: 'ImageWidget', name: `I${items.length}`, fields: Object.assign({ rect: { x: x, y: y } }, f) }); return; }
    items.push({ type: 'ImageWidget', name: `I${items.length}`, fields: { rect: { x: x, y: y }, filename: f === undefined ? null : f } });
  };
  const frame = (x, y, pic, size) => {
    const [gw, gh] = gridOfSize(size); img(x, y, `PANEL\\SkorbisWiki\\grid_${size[0]}x${size[1]}`);
    if (Array.isArray(pic)) { const [p, [pw, ph]] = pic; img(x + 16 + (size[0] - pw) * 49, y + 16 + (size[1] - ph) * 49, p); }
    else if (pic) img(x + 16, y + 16, pic);
    return [gw, gh];
  };
  tb(y, title, GOLD, XL); y += 100;
  intro = CUBE_INTRO.concat(intro || []);
  if (intro && intro.length) {
    for (const [t, c] of intro) { tb(y - 20, t, c, TXT); y += LH; }
    y += 30;
  }
  for (const [sect, recipes0] of sections) {
    const recipes = recipes0.filter(r => r);      // null = a vanilla recipe another mod removed or changed (left out, D2RMM log warning)
    if (!recipes.length) continue;
    notch.push([sect, y]); tb(y, sect, GOLD, XL); y += 100;
    for (const [ins, out, name0, lines] of recipes) {
      const dims = ins.map(([, s]) => gridOfSize(s)), od = gridOfSize(out[1]);
      const rh = Math.max.apply(null, dims.map(d => d[1]).concat([od[1]]));
      const width = dims.reduce((a, d) => a + d[0], 0) + CUBE_GAP * (ins.length - 1) + 2 * CUBE_ARROW_PAD + CUBE_ARROW[0] + od[0];
      let x = CX - floorDiv(width, 2);
      ins.forEach(([pic, size], k) => {
        const [gw, gh] = dims[k];
        frame(x, y + floorDiv(rh - gh, 2), pic, size); x += gw;
        if (k < ins.length - 1) { img(x + floorDiv(CUBE_GAP - CUBE_PLUS, 2), y + floorDiv(rh - CUBE_PLUS, 2), 'PANEL\\SkorbisWiki\\CubePlus'); x += CUBE_GAP; }
      });
      x += CUBE_ARROW_PAD; img(x, y + floorDiv(rh - CUBE_ARROW[1], 2), 'PANEL\\SkorbisWiki\\CubeArrow'); x += CUBE_ARROW[0] + CUBE_ARROW_PAD;
      frame(x, y + floorDiv(rh - od[1], 2), out[0], out[1]);
      let name = name0, ncol = GOLD;
      if (Array.isArray(name)) { ncol = name[1]; name = name[0]; }      // crafted results orange etc.
      const ly = y + rh + 40; tb(ly, name, ncol, TXT); let yy = ly + LH;
      for (const [t, c] of lines) {
        if (c === 'ANCIENT') {      // [ancient, colour, [jewel, picture], [jewel, picture]]: coloured name, two jewel frames, gold names left/right
          const [anc, col, [n1, p1], [n2, p2]] = t;
          tb(yy + 10, anc, col, TXT); const fy = yy + 40;
          for (const [fx, p] of [[CX - 136, p1], [CX + 10, p2]]) { img(fx, fy, 'PANEL\\SkorbisWiki\\grid_1x1'); img(fx + 16, fy + 16, p); }
          const cy = fy + 61;
          items.push({ type: 'TextBoxWidget', name: `T${items.length}`, fields: { rect: { x: CX - 156 - 700, y: cy, width: 700 }, text: n1,
            style: { fontColor: GOLD, pointSize: TXT, alignment: { v: 'center', h: 'right' } } } });
          items.push({ type: 'TextBoxWidget', name: `T${items.length}`, fields: { rect: { x: CX + 156, y: cy, width: 700 }, text: n2,
            style: { fontColor: GOLD, pointSize: TXT, alignment: { v: 'center', h: 'left' } } } });
          yy = fy + 123 + 40;
        } else if (c === BLUE && t.startsWith(UNKNOWN_MARK)) { for (const p of cube_wrap(t.slice(UNKNOWN_MARK.length))) { tb(yy, p, GREY, TXT); yy += LH; } }   // unknown property code
        else if (c === BLUE) { stat_line(items, yy, t, c); yy += LH; }
        else for (const p of cube_wrap(t)) { tb(yy, p, c, TXT); yy += LH; }
      }
      y = yy + 70;
    }
    y += 60;
  }
  const total = y - 60;
  items.push({ type: 'TextBoxWidget', name: 'Spacer', fields: { rect: { x: CX, y: total }, text: '' } });
  const bar = scroll_bar(notch, total, 1495);
  const center = { type: 'Widget', name: 'CenterSection', fields: { anchor: { x: 0.5, y: 0.5 }, rect: { x: 0, y: -785 } }, children: [
    { type: 'ScrollViewWidget', name: 'ScrollView', fields: { rect: { x: VIEW_X, y: 5, width: VIEW_W, height: 1495 },
      scrollControllerName: 'ScrollController' }, children: items }] };
  return [second_row(second, CSUB)].concat(tabs ? [third_row(tabs, third)] : [], [bar, center]);
}

// a line wider than the centre ScrollView (2040, cut off in game) goes on 2 lines,
// split at the " + " (else the space) nearest the middle; the first line keeps the "+". Vanilla lines all fit (widest 1956).
const CUBE_MAXW = 2040;
function cube_wrap(t) {
  if (pen_w(t) <= CUBE_MAXW) return [t];
  let best = -1, bd = 1e9;
  for (const sep of [' + ', ' ']) {
    for (let i = t.indexOf(sep); i > 0; i = t.indexOf(sep, i + 1)) { const d = Math.abs(i - t.length / 2); if (d < bd) { bd = d; best = i; } }
    if (best > 0) return sep === ' + ' ? [t.slice(0, best) + ' +', t.slice(best + 3)] : [t.slice(0, best), t.slice(best + 1)];
  }
  return [t];
}

const ladder_only = r => !!String(r.firstLadderSeason || '').trim() && !String(r.lastLadderSeason || '').trim();

function plural_name(n) {
  const w = n.split(/\s+/).filter(x => x), last = w[w.length - 1];
  w[w.length - 1] = { Ruby: 'Rubies', Topaz: 'Topazes' }[last] || last + 's';
  return w.join(' ');
}
const stripQ = v => String(v || '').replace(/^"+|"+$/g, '');
function cube_inputs(row) {          // cubemain inputs -> [[code, count]]
  const out = [];
  for (let k = 1; k <= 7; k++) {
    const v = stripQ(row[`input ${k}`]);
    if (!v) continue;
    const p = v.split(','); let n = 1;
    for (const q of p.slice(1)) if (q.startsWith('qty=')) n = parseInt(q.slice(4), 10);
    out.push([p[0], n]);
  }
  return out;
}

function build_recipe_pages() {
  const IMG = DATA_item_images, imgOf = c => has(IMG, c) ? IMG[c] : null;
  const T = DATA_misc_texts, MP = T.materials_path, POTPIC = T.potion_pictures;
  const CUBEROWS = tsv('cubemain').filter(r => r.enabled === '1');
  const cname = c => nameOf(c, has(MROWS, c) ? MROWS[c].name : c), mname = cname;
  const GEMS = (AFXS.gems || []).filter(g => has(MROWS, g.code));
  const RUNES = GEMS.filter(g => g.code.startsWith('r') && /^\d+$/.test(g.code.slice(1)));
  const GEMSONLY = GEMS.filter(g => !RUNES.includes(g));
  const lastWord = s => { const w = s.split(/\s+/).filter(x => x); return w[w.length - 1]; };
  const gtypes = []; for (const g of GEMSONLY) { const t = lastWord(g.name); if (!gtypes.includes(t)) gtypes.push(t); }
  const GEMCODES = new Set(GEMSONLY.map(g => g.code)), RUNECODES = new Set(RUNES.map(g => g.code));
  const save_cube = (panel, secs, title, second, third, intro) =>
    save(panel.toLowerCase() + 'hd.json', subpanel(panel, cube_page(secs, title, second, CTHIRD[second] && CTHIRD[second].length ? CTHIRD[second] : null, third, intro)));
  const USED = new Set();      // cubemain rows a Recipes page shows; the rest goes to "Other"

  // ---- Gems & Runes ----
  const socket_recipe = r => {
    USED.add(r);
    const ins = cube_inputs(r), out = stripQ(r.output);
    const many = ins.reduce((a, [, n]) => a + n, 0) > 6;      // other mods (40 Ral -> Ber) = one frame per ingredient, the name says how many
    const pics = []; for (const [c, n] of ins) for (let i = 0; i < (many ? 1 : n); i++) pics.push([gem_picture(cname(c)), [1, 1]]);
    const ingr = ins.map(([c, n]) => n > 1 ? `${n} ${plural_name(cname(c))}` : cname(c)).join(' + ');
    return [pics, [gem_picture(cname(out)), [1, 1]], cname(out), [[ingr, WHITE]]];
  };
  const hasIn = r => cube_inputs(r).length > 0;      // a recipe without inputs (another mod) would stop the page
  const GEMREC = CUBEROWS.filter(r => GEMCODES.has(stripQ(r.output)) && hasIn(r)), RUNEREC = CUBEROWS.filter(r => RUNECODES.has(stripQ(r.output)) && hasIn(r));
  const rune_in = r => parseInt(cube_inputs(r)[0][0].slice(1), 10);
  const cgsec = gtypes.map(t => { const l = [];
    for (const g of GEMSONLY) if (lastWord(g.name) === t) for (const r of GEMREC) if (cube_inputs(r)[0][0] === g.code) l.push(socket_recipe(r));
    return [plural_name(t), l]; });
  const runesSorted = pySorted(RUNEREC, r => [rune_in(r)]);
  const crsec = [['Low Runes', 1, 11], ['Mid Runes', 12, 22], ['High Runes', 23, 33]].map(([t, a, b]) =>
    [t, runesSorted.filter(r => a <= rune_in(r) && rune_in(r) <= b).map(socket_recipe)]);
  save_cube('SkorbisWikiCuGems', cgsec, 'Gems', 'Gems & Runes', 'Gems');
  save_cube('SkorbisWikiCuRunes', crsec, 'Runes', 'Gems & Runes', 'Runes');

  // ---- Crafting: cubemain rows with output "usetype,crf"; one frame size per slot ----
  const CRAFT_SLOT = [['Helmets', 'Helmet', [2, 2]], ['Armors', 'Armor', [2, 3]], ['Shields', 'Shield', [2, 4]], ['Gloves', 'Gloves', [2, 2]], ['Boots', 'Boots', [2, 2]],
    ['Belts', 'Belt', [2, 1]], ['Amulets', 'Amulet', [1, 1]], ['Rings', 'Ring', [1, 1]], ['Weapons', 'Weapon', [2, 4]]];
  const CRAFT_WORD = { Helm: 'Helmet', Body: 'Armor', Shield: 'Shield', Gloves: 'Gloves', Boots: 'Boots', Belt: 'Belt', Amulet: 'Amulet', Ring: 'Ring', Weapon: 'Weapon' };
  const CRAFT_TYPE = { blun: ['Any Magic Blunt Weapon', 'mac', 'Clubs, Maces, Hammers, Scepters, Staves, Wands'],
    axe: ['Any Magic Axe', 'axe', 'Any Axe, Throwing Axes included'],
    rod: ['Any Magic Scepter, Staff or Wand', 'sst', 'Scepters, Staves, Wands'],
    spea: ['Any Magic Spear', 'spr', 'Spears, Javelins, Amazon Spears and Javelins'],
    amul: ['Magic Amulet', 'amu', null], ring: ['Magic Ring', 'rin', null] };
  const MISCPIC = { amu: ['items/misc/amulet/amulet1', [1, 1]], rin: ['items/misc/ring/ring1', [1, 1]], jew: ['items/misc/gem/perfect_diamond1', [1, 1]] };
  const inv_size = code => {
    const r = has(AROWS, code) ? AROWS[code] : has(WROWS, code) ? WROWS[code] : has(MROWS, code) ? MROWS[code] : {};
    return [num(r.invwidth) || 1, num(r.invheight) || 1];
  };
  const base_pic = code => has(MISCPIC, code) ? MISCPIC[code] : [imgOf(code), inv_size(code)];
  const JEWEL_BY_GEM = { gpb: 2, gpr: 5, gpv: 1, gpg: 4 };
  const CRAFT_INTRO = [['Result: a Crafted item (orange name) with these bonuses + 1-4 random magic affixes', GREY],
    ['Item level = half your character level + half the item level of the base', GREY]];
  const craft_recipe = c => {
    const kind = c.description.split('-> ')[1].split(/\s+/).filter(x => x).slice(0, -1), dw = c.description.split(/\s+/).filter(x => x), word = dw[dw.length - 1];
    const first = c.inputs[0].split(','), code = first[0], upg = first.slice(1).includes('upg');
    const slot = CRAFT_SLOT.filter(t => t[1] === CRAFT_WORD[word])[0];
    if (!slot) throw new Error(`unknown item slot "${word}"`);
    const [label, ex, greyl] = has(CRAFT_TYPE, code) ? CRAFT_TYPE[code] : ['Magic ' + pyStrip(nameOf(code, code)), code, null];
    const [pic, ps] = base_pic(ex), fs = [Math.max(slot[2][0], ps[0]), Math.max(slot[2][1], ps[1])];
    const ins = [[[pic, ps], fs]], names = [label];
    for (const v of c.inputs.slice(1)) {
      const k = v.split(',')[0];
      if (k === 'jew') {
        const gx = c.inputs.map(x => x.split(',')[0]).find(x => has(JEWEL_BY_GEM, x));
        ins.push([`items/misc/gem/perfect_diamond${gx !== undefined ? JEWEL_BY_GEM[gx] : 1}`, [1, 1]]); names.push('Jewel');
      } else { const n = cname(k); ins.push([gem_picture(n), [1, 1]]); names.push(n); }
    }
    const lines = [[names.join(' + '), WHITE]];
    if (upg) lines.push(['Also works with its Exceptional and Elite version', GREY]);
    if (greyl) lines.push([greyl, GREY]);
    for (const t of c.mods) lines.push([t, BLUE]);
    return [slot[0], [ins, [[pic, ps], fs], [kind.join(' ') + ' ' + slot[1], ORANGE], lines]];
  };
  // a crafted recipe of another mod that does not fit the 4 pages (other description, unknown slot word) is left out
  // with a D2RMM log warning instead of stopping the Wiki.
  const craftKind = c => String(c.description || '').split('-> ')[1] || '';
  const craftSafe = c => { try { const x = craft_recipe(c);
      for (const r of CUBEROWS) if (/crf/.test(r.output) && r.description === c.description) USED.add(r);
      return x; } catch (e) { console.warn(`Skorbis Ingame Wiki: crafting recipe "${c.description}" not shown (${e.message})`); return null; } };
  for (const c of (AFXS.crafting || [])) if (!CTHIRD['Crafting'].some(([label]) => craftKind(c).startsWith(label + ' '))) {
    console.warn(`Skorbis Ingame Wiki: crafting recipe "${c.description}" not shown (not Hit Power, Blood, Caster or Safety)`);
  }
  for (const [label, panel] of CTHIRD['Crafting']) {
    const recs = (AFXS.crafting || []).filter(c => craftKind(c).startsWith(label + ' ')).map(craftSafe).filter(r => r);
    const sec = CRAFT_SLOT.map(([t]) => [t, recs.filter(([s]) => s === t).map(([, r]) => r)]);
    save_cube(panel, sec, label + ' Crafting', 'Crafting', label, CRAFT_INTRO);
  }

  // ---- Modify Items: result names in the game's quality colours ----
  const QCOL = { uni: GOLD, set: GREEN, rar: YELLOW, mag: BLUE, sock: GREY, nor: WHITE, quest: GOLD };
  const crow = (first, more, n) => {   // the enabled cubemain row whose input 1 is `first`, other inputs contain `more`, n input lines
    more = more || [];
    const rs = CUBEROWS.filter(r => stripQ(r['input 1']) === first &&
      more.every(m => { for (let k = 2; k <= 7; k++) if (stripQ(r[`input ${k}`]).split(',')[0] === m) return true; return false; }) &&
      (n === undefined || [1, 2, 3, 4, 5, 6, 7].filter(k => stripQ(r[`input ${k}`])).length === n));
    // Never a throw (it would stop the whole Wiki): another mod may remove or change a vanilla recipe.
    // Not found = left out (null, cube_page skips it); found twice = the first one is shown. Both: D2RMM log warning.
    if (rs.length === 0) { console.warn(`Skorbis Ingame Wiki: cube recipe "${first}${more.length ? ' + ' + more.join(' + ') : ''}" not found (another mod removed or changed it) - left out of the Recipes tab`); return null; }
    if (rs.length > 1) console.warn(`Skorbis Ingame Wiki: cube recipe "${first}${more.length ? ' + ' + more.join(' + ') : ''}" found ${rs.length} times - the Recipes tab shows the first`);
    USED.add(rs[0]);
    return rs[0];
  };
  const GEMANY = { gem0: ['any Chipped Gem', 'Chipped Diamond'], gem1: ['any Flawed Gem', 'Flawed Diamond'], gem2: ['any Gem', 'Diamond'],
    gem3: ['any Flawless Gem', 'Flawless Diamond'], gem4: ['any Perfect Gem', 'Perfect Diamond'] };
  const ANYING = { hpot: ['any Healing Potion', 'items/misc/potion/healing_potion', [1, 1]], mpot: ['any Mana Potion', 'items/misc/potion/mana_potion', [1, 1]],
    gemz: ['any Skull', 'items/misc/gem/skull', [1, 1]], gemr: ['any Ruby', 'items/misc/gem/ruby', [1, 1]], gemd: ['any Diamond', 'items/misc/gem/diamond', [1, 1]],
    knif: ['any Dagger', 'items/weapon/knife/dagger', [1, 2]], staf: ['any Staff', 'items/weapon/staff/short_staff', [1, 3]], belt: ['any Belt', 'items/armor/belt/sash_l', [2, 1]] };
  const MISCX = { msf: 'items/weapon/staff/staff_of_the_kings', vip: 'items/misc/amulet/viper_amulet', qf1: 'items/weapon/mace/khalim_flail',
    qf2: 'items/weapon/mace/super_khalim_flail', hst: 'items/weapon/staff/horadric_staff', qey: 'items/misc/body_part/eye',
    qhr: 'items/misc/body_part/heart', qbr: 'items/misc/body_part/brain', tes: 'items/misc/quest/twisted_essence_of_suffering',
    ceh: 'items/misc/quest/charged_essense_of_hatred', bet: 'items/misc/quest/burning_essence_of_terror',
    fed: 'items/misc/quest/festering_essence_of_destruction', toa: 'items/misc/quest/token_of_absolution',
    aqv: 'items/misc/quiver/arrows', cqv: 'items/misc/quiver/bolts', opm: 'items/weapon/potion/exploding_potion', gpl: 'items/weapon/potion/strangling_gas_potion' };
  const TPSCROLL = 'items/misc/scroll/town_portal_scroll';
  const SHARDS = { xa1: 'mote_of_anguish', xa2: 'mote_of_pain', xa3: 'mote_of_hatred', xa4: 'mote_of_terror', xa5: 'mote_of_destruction' };
  const ing = code => {               // ingredient code -> [name, picture, size]
    if (has(GEMANY, code)) return [GEMANY[code][0], gem_picture(GEMANY[code][1]), [1, 1]];
    if (code === 'The Stone of Jordan') return ['The Stone of Jordan', unique_image('The Stone of Jordan', 'rin'), [1, 1]];
    if (code === 'tsc') return ['Scroll of Town Portal', TPSCROLL, [1, 1]];
    if (code.startsWith('xa')) return [mname(code), `items/misc/shard/${SHARDS[code]}`, [1, 1]];
    if (has(ANYING, code)) return ANYING[code];
    if (has(POTPIC, code)) return [mname(code), MP + 'potion/' + POTPIC[code], [1, 1]];
    if (has(MISCX, code)) return [mname(code), MISCX[code], inv_size(code)];
    if (has(IMG, code)) return [pyStrip(cname(code)), IMG[code], inv_size(code)];
    const n = cname(code); return [n, gem_picture(n), [1, 1]];
  };
  const ilvl_line = r => {
    const lv = num(r.lvl), il = num(r.ilvl), pl = num(r.plvl);
    if (!(lv || il || pl)) return null;
    const parts = (lv ? [String(lv)] : []).concat(il ? [il === 100 ? 'the item level' : `${il}% of the item level`] : [], pl ? [`${pl}% of your character level`] : []);
    if (il === 100 && !lv && !pl) return 'Item level: the same as the item';
    return 'Item level: ' + parts.join(' + ');
  };
  const mod_lines = r => { const out = []; for (let k = 1; k <= 5; k++) if (r[`mod ${k}`] === 'levelreq') out.push([`Required Level +${r[`mod ${k} min`]}`, BLUE]); return out; };
  const MIXGEMS = ['Ruby', 'Sapphire', 'Emerald', 'Topaz', 'Amethyst', 'Diamond'];
  const cell = (pic, fs) => Array.isArray(pic) ? pic : [pic, fs];
  // o = {grey, example, ingr, gem}
  const mod_recipe = (row, base, bsize, label, out, osize, name, qual, o) => {
    if (!row) return null;      // recipe not found (crow) = left out
    o = o || {}; let grey = o.grey || [];
    const ci = cube_inputs(row), n0 = ci[0][1];
    const ins = []; for (let i = 0; i < n0; i++) ins.push([cell(base, bsize), bsize]);
    const names = [n0 > 1 ? `${n0} ${label}` : label], shards = [];
    for (const [code, n] of ci.slice(1)) {
      let [nm, pic, sz] = ing(code);
      if (has(GEMANY, code) && (n > 1 || o.gem)) {
        for (const g of (o.gem ? [o.gem] : MIXGEMS.slice(0, n))) { const q = gem_picture(replaceAll(GEMANY[code][1], 'Diamond', g)); ins.push([[q, sz], sz]); }
      } else for (let i = 0; i < n; i++) ins.push(typeof pic === 'string' ? [[pic, sz], sz] : [pic, sz]);
      if (code.startsWith('xa')) { shards.push(nm); continue; }
      if (nm.startsWith('any ') && n > 1) nm = has(GEMANY, code) ? `${n} any ${nm.slice(4)}s` : `${n} ${nm.slice(4)}s`;
      else if (n > 1) nm = `${n} ${plural_name(nm)}`;
      names.push(nm);
    }
    const fw = s => s.split(/\s+/).filter(x => x)[0];
    if (shards.length === 1) names.push(shards[0]);
    else if (shards.length) { names.push(`${shards.length} Worldstone Shards`); grey = grey.concat([`Shards: ${shards.slice(0, -1).map(fw).join(', ')} and ${fw(shards[shards.length - 1])}`]); }
    const lines = [[o.ingr || names.join(' + '), WHITE]].concat(grey.map(g => [g, GREY]));
    if (o.example) lines.push([o.example, GREY]);
    const il = ilvl_line(row);
    if (il) lines.push([il, GREY]);
    // ladder-only = firstLadderSeason WITHOUT lastLadderSeason; with an end season it works everywhere now
    // (checked in game 2026-12-05: the 4 Set upgrades, seasons 1-2, work offline - Berserker's Hatchet -> Twin Axe)
    if (ladder_only(row)) lines.push(['Ladder only - not available in offline play', GREY]);
    return [ins, [cell(out, osize), osize], [name, QCOL[qual]], lines.concat(mod_lines(row))];
  };
  const bp = code => [imgOf(code), inv_size(code)];
  // real unique / set pictures; others = base picture recoloured by "invtransform" (parameters from Item Dictionary uniques)
  const _UROWS = new Map(), _SROWS = new Map();
  for (const r of tsv('uniqueitems')) if (r.index) _UROWS.set(r.index, r);
  for (const r of tsv('setitems')) if (r.index) _SROWS.set(r.index, r);
  const TRANS = new Map();
  for (const [k, r] of _UROWS) {
    const nk = nameOf(k, k), u = has(UIMG, nk) ? UIMG[nk] : {};
    if (r.invtransform && !r.invfile && u.useAdvancedColoring && !TRANS.has(r.invtransform)) {
      const t = {}; for (const kk of Object.keys(u)) if (kk !== 'filename') t[kk] = u[kk];
      TRANS.set(r.invtransform, t);
    }
  }
  const item_pic = (index, code) => {
    const r = _UROWS.get(index) || _SROWS.get(index) || {};
    if (_UROWS.has(index)) {
      const u = unique_image(nameOf(index, index), r.code);
      if (u && r.invfile) return [u, inv_size(code)];
    }
    const t = TRANS.get(r.invtransform || '');
    return [t ? Object.assign({ filename: imgOf(code) }, t) : imgOf(code), inv_size(code)];
  };
  const fullname = code => pyStrip(nameOf(code, code));
  const W4 = [2, 4], A3 = [2, 3], H2 = [2, 2];
  const upg = [['Low Quality Items', [
    mod_recipe(crow('weap,low'), bp('axe'), W4, 'Low Quality Weapon', bp('axe'), W4, 'Normal Weapon', 'nor', { grey: ['Crude, Cracked or Damaged -> the normal item'], example: 'Example: Crude Axe -> Axe' }),
    mod_recipe(crow('armo,low'), bp('qui'), A3, 'Low Quality Armor', bp('qui'), A3, 'Normal Armor', 'nor', { example: 'Example: Cracked Quilted Armor -> Quilted Armor' })]]];
  for (const [sect, q, ex] of [['Uniques', 'uni', [['hax', '9ha', '7ha', 'The Gnasher', 'The Gnasher'], ['lea', 'xea', 'uea', "Blinkbat's Form", 'Blinkbats Form']]],
    ['Rares', 'rar', [['ssd', '9ss', '7ss', null, null], ['chn', 'xhn', 'uhn', null, null]]],
    ['Sets', 'set', [['2ax', '92a', '72a', "Berserker's Hatchet", "Berserker's Hatchet"], ['gth', 'xth', 'uth', "Sigon's Shelter", "Sigon's Shelter"]]]]) {
    const word = { uni: 'Unique', rar: 'Rare', set: 'Set' }[q], recs = [];
    for (const [tier, a, b, lab] of [['bas', 0, 1, 'Normal'], ['exc', 1, 2, 'Exceptional']]) {
      for (const [kind, [n0, n1, n2, who, key], sz] of [['weap', ex[0], W4], ['armo', ex[1], A3]]) {
        const codes = [n0, n1, n2], kw = kind === 'weap' ? 'Weapon' : 'Armor', res = { bas: 'Exceptional', exc: 'Elite' }[tier];
        const e = 'Example: ' + (who ? who + ' (' + fullname(codes[a]) + ' -> ' + fullname(codes[b]) + ')' : fullname(codes[a]) + ' -> ' + fullname(codes[b]));
        const pa = key ? item_pic(key, codes[a]) : bp(codes[a]), pb = key ? item_pic(key, codes[b]) : bp(codes[b]);
        recs.push(mod_recipe(crow(`${kind},${tier},${q}`), pa, sz, `${lab} ${word} ${kw}`, pb, sz, `${res} ${word} ${kw}`, q, { example: e }));
      }
    }
    upg.push([sect, recs]);
  }
  const sockets = [['Normal Items', [['tors', 'brs', A3, 'Armor'], ['weap', 'crs', W4, 'Weapon'], ['helm', 'fhl', H2, 'Helmet'], ['shld', 'kit', W4, 'Shield']].map(([k, c, sz, w]) =>
      mod_recipe(crow(`${k},nor,nos`), bp(c), sz, `Normal ${w}`, bp(c), sz, `Socketed ${w}`, 'sock', { grey: ['Random 1 up to the maximum sockets of the base'], example: `Example: ${fullname(c)}` }))],
    ['Magic Weapons', [mod_recipe(crow('weap,mag', ['gem0']), bp('lsd'), W4, 'Magic Weapon', bp('lsd'), W4, 'Socketed Magic Weapon', 'mag', { grey: ['A NEW magic weapon of the same type with 1-2 sockets'], example: 'Example: Long Sword' }),
      mod_recipe(crow('weap,mag', ['gem3']), bp('lsd'), W4, 'Magic Weapon', bp('lsd'), W4, 'Socketed Magic Weapon', 'mag', { grey: ['A NEW magic weapon of the same type with 1-2 sockets'] }),
      mod_recipe(crow('weap,sock'), bp('lsd'), W4, 'Socketed Weapon', bp('lsd'), W4, 'Socketed Magic Weapon', 'mag', { grey: ['For a weapon that ALREADY HAS sockets (any quality)', 'Warning: the old weapon is lost, even a unique, set or runeword', 'A NEW magic weapon of the same type with 1-2 sockets'] })]],
    ['Rare Items', [mod_recipe(crow('any,rar,nos'), bp('ci0'), H2, 'Rare Item without sockets', bp('ci0'), H2, 'Rare Item with 1 Socket', 'rar', { example: 'Example: Circlet' })]],
    ['Clear Sockets', [mod_recipe(crow('any,sock'), bp('uit'), W4, 'Socketed Item', bp('uit'), W4, 'Empty Sockets', 'sock', { grey: ['Destroys everything in the sockets'], example: 'Example: Monarch' })]]];
  const repair = [['Repair', [mod_recipe(crow('weap,noe', ['r09'], 2), bp('lsd'), W4, 'Weapon', bp('lsd'), W4, 'Fully Repaired Weapon', 'nor', { grey: ['Keeps its quality'], example: 'Example: Long Sword' }),
      mod_recipe(crow('armo,noe', ['r08'], 2), bp('chn'), A3, 'Armor', bp('chn'), A3, 'Fully Repaired Armor', 'nor', { grey: ['Keeps its quality'], example: 'Example: Chain Mail' })]],
    ['Repair and Recharge', [mod_recipe(crow('weap,noe', ['gem0']), bp('wnd'), W4, 'Weapon', bp('wnd'), W4, 'Repaired and Recharged Weapon', 'nor', { grey: ['Charges refilled'], example: 'Example: Wand' }),
      mod_recipe(crow('armo,noe', ['gem1']), bp('chn'), A3, 'Armor', bp('chn'), A3, 'Repaired and Recharged Armor', 'nor', { grey: ['Charges refilled'], example: 'Example: Chain Mail' })]]];
  const charms = [];
  for (const r of CUBEROWS) {
    const f = stripQ(r['input 1']);
    if (f.startsWith('PreCrafted ')) {
      const lat = nameOf(f, f), ren = nameOf(f.replace('PreCrafted', 'Crafted'), lat);
      USED.add(r);
      charms.push(mod_recipe(r, unique_image_kit(lat), [1, 3], lat, unique_image_kit(ren), [1, 3], ren, 'uni', {}));
    }
  }
  const MODPAGES = [['Upgrading', upg, ['The item keeps its quality, stats, sockets and ethereal state', 'Normal -> Exceptional -> Elite base of the same item type']],
    ['Sockets', sockets, ['Normal and magic items get 1 or more sockets, rares get 1']],
    ['Repair', repair, ['Not for ethereal items']],
    ['Charms', [['Renewed Sunder Charms', charms]], ['Turns a Latent Sunder Charm into its Renewed version', 'Their stats: Items > Unique Equipment > Charms & Jewels']]];
  MODPAGES.forEach(([label, secs, intro], i) => save_cube(CTHIRD['Modify Items'][i][1], secs, label, 'Modify Items', label, intro.map(t => [t, GREY])));

  // ---- Create Items ----
  const _MPRE = tsv('magicprefix'), _MSUF = tsv('magicsuffix');
  const AFFIXFMT = { 'res-all': 'All Resistances +({a}-{b})', 'res-fire': 'Fire Resist +({a}-{b})%', 'res-cold': 'Cold Resist +({a}-{b})%',
    'res-ltng': 'Lightning Resist +({a}-{b})%', 'res-pois': 'Poison Resist +({a}-{b})%', 'thorns': 'Attacker Takes Damage of ({a}-{b})',
    'lifesteal': '({a}-{b})% Life stolen per hit', 'dmg%': '+({a}-{b})% Enhanced Damage' };
  const affix_lines = row => {        // the guaranteed prefix / suffix of the output ("pre=331" -> Prismatic: All Resistances +(16-20))
    let out = [];
    for (const q of stripQ(row.output).split(',')) {
      if (q.startsWith('pre=') || q.startsWith('suf=')) {
        const r = (q.startsWith('pre') ? _MPRE : _MSUF)[parseInt(q.slice(4), 10)];
        if (!r) { console.warn(`Skorbis Ingame Wiki: cube recipe output "${stripQ(row.output)}": no magic affix row ${q} - affix line left out`); continue; }
        for (let k = 1; k <= 3; k++) {
          const c = r[`mod${k}code`];
          if (has(AFFIXFMT, c)) {
            const a = r[`mod${k}min`], b = r[`mod${k}max`];
            let t = replaceAll(replaceAll(AFFIXFMT[c], '{a}', a), '{b}', b);
            if (a === b) t = replaceAll(t, `(${a}-${b})`, a);
            out.push([t, BLUE]);
          }
        }
        out = [[`Always "${r.Name}" (${q.startsWith('pre') ? 'prefix' : 'suffix'})`, GREY]].concat(out);
      }
    }
    return out;
  };
  const new_recipe = (row, base, bsize, label, out, osize, name, qual, o) => {
    const m = mod_recipe(row, base, bsize, label, out, osize, name, qual, o);
    if (!m) return null;
    const [ins, ou, nm, lines] = m;
    return [ins, ou, nm, lines.concat(affix_lines(row))];
  };
  const mp = (path, code, size) => [path, size || inv_size(code)];
  const CH = 'items/misc/charm/charm_large1';
  const newpages = [
    ['Rerolls', [['Magic Items', [new_recipe(crow('any,mag', ['gem4']), mp(CH, 'cm3'), [1, 3], 'Magic Item', mp(CH, 'cm3'), [1, 3], 'Re-rolled Magic Item', 'mag', { grey: ['A new magic item of the same base with new affixes'], example: 'Example: Grand Charm' })]],
      ['Rare Items', [new_recipe(crow('any,rar', ['skz'], 2), bp('ci0'), H2, 'Rare Item', bp('ci0'), H2, 'Re-rolled Rare Item', 'rar', { grey: ['A new rare item of the same base with new affixes'], example: 'Example: Circlet' }),
        new_recipe(crow('any,rar', ['skz'], 3), bp('ci0'), H2, 'Rare Item', bp('ci0'), H2, 'Re-rolled Rare Item', 'rar', { grey: ['A new rare item of the same base with new affixes'], example: 'Example: Circlet' })]]],
      ['The old affixes are lost']],
    ['Jewelry', [['Rings & Amulets', [new_recipe(crow('rin,mag,qty=3'), mp('items/misc/ring/ring1', 'rin'), [1, 1], 'Magic Rings', mp('items/misc/amulet/amulet1', 'amu'), [1, 1], 'Magic Amulet', 'mag'),
        new_recipe(crow('amu,mag,qty=3'), mp('items/misc/amulet/amulet1', 'amu'), [1, 1], 'Magic Amulets', mp('items/misc/ring/ring1', 'rin'), [1, 1], 'Magic Ring', 'mag')]],
      ['Resistance Jewelry', [new_recipe(crow('amu,mag', ['gpv']), mp('items/misc/amulet/amulet1', 'amu'), [1, 1], 'Magic Amulet', mp('items/misc/amulet/amulet1', 'amu'), [1, 1], 'Prismatic Amulet', 'mag', { ingr: 'Magic Amulet + 6 Perfect Gems (one of each)' })].concat(
        [['gpr', 'Garnet Ring'], ['gpb', 'Cobalt Ring'], ['gpy', 'Coral Ring'], ['gpg', 'Jade Ring']].map(([g, n]) =>
          new_recipe(crow('rin,mag', [g]), mp('items/misc/ring/ring1', 'rin'), [1, 1], 'Magic Ring', mp('items/misc/ring/ring1', 'rin'), [1, 1], n, 'mag')))]], []],
    ['Magic Items', [['Magic Items', [new_recipe(crow('shld,mag'), bp('buc'), W4, 'Magic Shield', bp('buc'), W4, 'Magic Shield of Spikes', 'mag', { example: 'Example: Buckler' }),
        new_recipe(crow('swor,mag'), bp('lsd'), W4, 'Magic Sword', bp('lsd'), W4, 'Magic Sword of the Leech', 'mag', { example: 'Example: Long Sword' }),
        new_recipe(crow('kri'), bp('kri'), W4, 'Kris', bp('bar'), W4, 'Savage Polearm', 'mag', { grey: ['A random magic polearm'], example: 'Example: Bardiche' })]]],
      ['The new item keeps the base of the first item']],
    ['Weapons & Ammo', [['Weapons', [new_recipe(crow('axe', ['knif']), bp('hax'), W4, 'any Axe', bp('tax'), W4, 'Throwing Axe', 'nor', { example: 'Example: Hand Axe + Dagger' }),
        new_recipe(crow('spea', ['aqv']), bp('spr'), W4, 'any Spear', bp('jav'), W4, 'Javelins', 'nor', { example: 'Example: Spear' })]],
      ['Ammo', [new_recipe(crow('aqv,qty=2'), mp(MISCX.aqv, 'aqv'), inv_size('aqv'), 'Arrows', mp(MISCX.cqv, 'cqv'), inv_size('cqv'), 'Bolts', 'nor'),
        new_recipe(crow('cqv,qty=2'), mp(MISCX.cqv, 'cqv'), inv_size('cqv'), 'Bolts', mp(MISCX.aqv, 'aqv'), inv_size('aqv'), 'Arrows', 'nor')]]], []],
    ['Consumables', [['Potions', [new_recipe(crow('hpot,qty=3', ['gem0']), mp(ANYING.hpot[1], null, [1, 1]), [1, 1], 'Healing Potions', mp(MP + 'potion/rejuv_potion', null, [1, 1]), [1, 1], 'Rejuvenation Potion', 'nor', { grey: ['Healing and Mana Potions of any size'], gem: 'Amethyst' }),
        new_recipe(crow('hpot,qty=3', ['gem2']), mp(ANYING.hpot[1], null, [1, 1]), [1, 1], 'Healing Potions', mp(MP + 'potion/full_rejuv_potion', null, [1, 1]), [1, 1], 'Full Rejuvenation Potion', 'nor', { grey: ['Healing and Mana Potions of any size'], gem: 'Amethyst' }),
        new_recipe(crow('rvs,qty=3'), mp(MP + 'potion/rejuv_potion', null, [1, 1]), [1, 1], 'Rejuvenation Potions', mp(MP + 'potion/full_rejuv_potion', null, [1, 1]), [1, 1], 'Full Rejuvenation Potion', 'nor'),
        new_recipe(crow('gpl'), mp(MISCX.gpl, null, [1, 1]), [1, 1], 'Strangling Gas Potion', mp(MP + 'potion/antidote_potion', null, [1, 1]), [1, 1], 'Antidote Potion', 'nor')]],
      ['Token of Absolution', [new_recipe(crow('tes'), mp(MISCX.tes, 'tes'), inv_size('tes'), mname('tes'), mp(MISCX.toa, 'toa'), inv_size('toa'), mname('toa'), 'nor',
        { grey: ['Right-click it to reset your skill and stat points'], ingr: 'The 4 Essences: Suffering, Hatred, Terror, Destruction' })]]], []],
    ['Quest Items', [['Act II', [new_recipe(crow('msf'), mp(MISCX.msf, 'msf'), inv_size('msf'), mname('msf'), mp(MISCX.hst, 'hst'), inv_size('hst'), mname('hst'), 'quest',
        { grey: ["Opens the way to Tal Rasha's Tomb"] })]],
      ['Act III', [new_recipe(crow('qf1'), mp(MISCX.qf1, 'qf1'), inv_size('qf1'), mname('qf1'), mp(MISCX.qf2, 'qf2'), inv_size('qf2'), mname('qf2'), 'quest',
        { grey: ['Smash the Compelling Orb in Travincal with it'] })]]], []]];
  newpages.forEach(([label, secs, intro], i) => save_cube(CTHIRD['Create Items'][i][1], secs, label, 'Create Items', label, intro.map(t => [t, GREY])));

  // ---- Portals: 4 hand-written portal recipes; red portal sprite = our art CubePortal ----
  const PORTAL = ['PANEL\\SkorbisWiki\\CubePortal', [1, 2]];
  const ip = (path, size) => ['items/' + path, size];
  const FRAG = 'items/misc/body_part/fragment_';
  const key = ip('misc/key/mephisto_key', [1, 2]);
  const psec = [['Secret Cow Level', [[[ip('weapon/club/wirts_leg', [1, 3]), ip('misc/book/town_portal_book', [1, 2])], PORTAL, 'Portal to the Secret Cow Level',
      [["Wirt's Leg + Tome of Town Portal", WHITE], ['Cube in the Rogue Encampment after killing Baal in that difficulty', GREY],
        ['One Cow Level portal per game', GREY], ['Not if you killed the Cow King in that difficulty', GREY]]]]],
    ['Pandemonium Event', [[[key, key, key], PORTAL, "Portal to Matron's Den, Forgotten Sands or Furnace of Pain",
      [['Key of Terror + Key of Hate + Key of Destruction', WHITE], ['Cube in Harrogath (Act V), Hell', GREY],
        ['Each portal opens once per game, in random order', GREY]]],
      [[ip('misc/body_part/horn', [1, 1]), ip('misc/body_part/eye', [1, 1]), ip('misc/body_part/brain', [1, 1])], PORTAL, 'Portal to Uber Tristram',
        [["Diablo's Horn + Baal's Eye + Mephisto's Brain", WHITE], ['Cube in Harrogath (Act V), Hell', GREY],
          ['Uber Mephisto, Uber Baal and Pandemonium Diablo drop the Hellfire Torch', GREY]]]]],
    ['Colossal Ancients', [[['talics_anguish', 'korlics_pain', 'madawcs_ire', 'bulkathos_nightmare', 'worusks_end'].map(p => ip('misc/shard/' + p, [1, 2])), PORTAL,
      'Portal to the Colossal Summit',
      [["Talic's Anguish + Korlic's Pain + Madawc's Ire +", WHITE], ["Bul-Kathos' Nightmare + Worusk's End", WHITE],
        ['Cube in Act V, Hell. The 5 statues are used up', GREY],
        ['The last Ancient you kill decides which Colossal Jewel drops', GREY],
        [['Talic the Defender', '$FontColorRed', ["Defender's Fire", FRAG + 'fire'], ["Defender's Bile", FRAG + 'poison']], 'ANCIENT'],
        [['Korlic the Protector', '$FontColorBlue', ["Protector's Frost", FRAG + 'cold'], ["Protector's Stone", FRAG + 'physical']], 'ANCIENT'],
        [['Madawc the Guardian', '$FontColorYellow', ["Guardian's Thunder", FRAG + 'lightning'], ["Guardian's Light", FRAG + 'magic']], 'ANCIENT'],
        ['Only 1 Colossal Jewel can be equipped per character', GREY]]]]]];
  save_cube('SkorbisWikiCuPortals', psec, 'Portals', 'Portals', null, null);
  for (const r of CUBEROWS) { const o = stripQ(r.output).split(',')[0];
    if (['Cow Portal', 'Pandemonium Portal', 'Pandemonium Finale Portal', 'Red Portal'].includes(o)) USED.add(r); }

  // ---- Other: every enabled recipe no page above shows = other mods' recipes ----
  build_other_recipes(CUBEROWS.filter(r => !USED.has(r)), { ing, inv_size, bp, imgOf, ilvl_line, mod_lines, QCOL, save_cube, cname });
}

// Item types as ingredients: label + a typical base picture (base code for bp()). Others: itemtypes.txt name + empty frame.
const OTHER_TYPES = { weap: ['any Weapon', 'lsd'], mele: ['any Melee Weapon', 'lsd'], miss: ['any Missile Weapon', 'sbw'], armo: ['any Armor', 'qui'],
  tors: ['Body Armor', 'qui'], helm: ['Helmet', 'cap'], shld: ['Shield', 'buc'], glov: ['Gloves', 'lgl'], boot: ['Boots', 'lbt'], belt: ['Belt', 'lbl'],
  ring: ['Ring', 'rin'], rin: ['Ring', 'rin'], amul: ['Amulet', 'amu'], amu: ['Amulet', 'amu'], jewl: ['Jewel', 'jew'], jew: ['Jewel', 'jew'],
  char: ['Charm', 'cm1'], scha: ['Small Charm', 'cm1'], mcha: ['Large Charm', 'cm2'], lcha: ['Grand Charm', 'cm3'], any: ['any Item', 'ci0'],
  swor: ['any Sword', 'lsd'], axe: ['any Axe', 'axe'], spea: ['any Spear', 'spr'], pole: ['any Polearm', 'bar'], blun: ['any Blunt Weapon', 'mac'],
  staf: ['any Staff', 'sst'], wand: ['any Wand', 'wnd'], scep: ['any Scepter', 'scp'], bow: ['any Bow', 'sbw'], xbow: ['any Crossbow', 'lxb'],
  knif: ['any Dagger', 'dgr'], circ: ['Circlet', 'ci0'], gem: ['any Gem', null], rune: ['any Rune', null] };
const OTHER_QUAL = { low: 'Low Quality', nor: 'Normal', hiq: 'Superior', mag: 'Magic', set: 'Set', rar: 'Rare', uni: 'Unique', crf: 'Crafted', tmp: 'Tempered',
  bas: 'Normal', exc: 'Exceptional', eli: 'Elite', eth: 'Ethereal', noe: 'non-Ethereal', sock: 'Socketed', nos: 'unsocketed' };
const OTHER_COL = { mag: BLUE, rar: YELLOW, uni: GOLD, set: GREEN, crf: ORANGE };
function build_other_recipes(rows, h) {
  const ITYPES = {}; for (const r of tsv('itemtypes')) if (r.Code) ITYPES[r.Code] = r;
  const raw = r => { const o = []; for (let k = 1; k <= 7; k++) { const v = stripQ(r[`input ${k}`]); if (v) o.push(v); } return o; };
  // one input "code,qual,qty=n" -> [name, cell picture, size, count]
  const input = v => {
    const p = v.split(','), code = p[0]; let n = 1; const qs = [];
    for (const q of p.slice(1)) { if (q.startsWith('qty=')) n = parseInt(q.slice(4), 10) || 1; else if (has(OTHER_QUAL, q)) qs.push(OTHER_QUAL[q]); }
    let name, pic = null, size = [1, 1];
    if (has(OTHER_TYPES, code)) { const [lab, b] = OTHER_TYPES[code]; name = lab; if (b) { const x = h.bp(b); pic = x[0]; size = x[1]; } }
    else if (has(ITYPES, code) && !has(MROWS, code) && !has(AROWS, code) && !has(WROWS, code)) name = 'any ' + ITYPES[code].ItemType;
    else { const [nm, pc, sz] = h.ing(code); name = nm; pic = pc; size = sz; }
    if (qs.length) name = qs.join(' ') + ' ' + name.replace(/^any /, '');
    return [name, pic, size, n];
  };
  const recs = [];
  for (const r of rows) {
    const ins = raw(r).map(input); if (!ins.length) continue;
    const frames = ins.reduce((a, x) => a + x[3], 0) <= 6;      // more than 6 = one frame per ingredient (the name says how many)
    const cells = []; for (const [, pic, size, n] of ins) for (let i = 0; i < (frames ? n : 1); i++) cells.push([[pic, size], size]);
    const oparts = stripQ(r.output).split(','), oc = oparts[0];
    let out;
    if (oc === 'useitem' || oc === 'usetype') out = cells[0][0];
    else { const x = input(oc); out = [x[1], x[2]]; }
    const oq = oparts.find(q => has(OTHER_COL, q));
    const desc = String(r.description || ''), arrow = desc.lastIndexOf('->');
    const name = (arrow >= 0 ? desc.slice(arrow + 2) : desc).trim() || input(oc)[0];
    const col = oq ? OTHER_COL[oq] : (has(_UIDX, _unorm(oc)) ? GOLD : WHITE);
    const lines = [[ins.map(([nm, , , n]) => n > 1 ? `${n} ${/s$/.test(nm) ? nm : plural_name(nm)}` : nm).join(' + '), WHITE]];
    const il = h.ilvl_line(r); if (il) lines.push([il, GREY]);
    if (ladder_only(r)) lines.push(['Ladder only - not available in offline play', GREY]);
    recs.push([name, [cells, [out, out[1] || [1, 1]], [name, col], lines.concat(h.mod_lines(r))]]);
  }
  const sorted = pySorted(recs, x => [x[0]]).map(x => x[1]);
  if (rows.length) console.log(`Skorbis Ingame Wiki: Recipes > Other shows ${sorted.length} recipe(s) from other mods`);
  const intro = sorted.length ? [['Recipes from your other mods that the other Recipes pages do not show (cubemain.txt).', GREY],
    ['Name = the text the mod gave the recipe. Pictures and item names come from the game tables.', GREY]]
    : [['No other recipes: every recipe of your game is on the other Recipes pages.', WHITE]];      // the vanilla case
  h.save_cube('SkorbisWikiCuOther', [['Recipes', sorted]], 'Other Recipes', 'Other', null, intro);
}
// unique_image() without the base-picture fallback (null when the Item Dictionary list has no picture)
function unique_image_kit(name) {
  const k = has(UIMG, name) ? name : (has(_UIDX, _unorm(name)) ? _UIDX[_unorm(name)] : null);
  return k ? UIMG[k] : null;
}
