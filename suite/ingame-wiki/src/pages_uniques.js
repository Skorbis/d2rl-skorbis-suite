// ---------- pages_uniques.js: Unique Weapons (13 pages) + Unique Equipment (9 pages) ----------
// Unique pages: skill names as the game shows them, unique pictures, the white block
// (base_lines), property groups, third tab row, uniques_page. Needs AFX (build_affixes) and the strings JSONs.

// ---- small Python helpers ----
function pyStrip(s) { return s.replace(/^\s+|\s+$/g, ''); }
function replaceAll(s, a, b) { return s.split(a).join(b); }
function isUpperCh(c) { return c.toUpperCase() === c && c.toLowerCase() !== c; }
function reEscape(s) { return s.replace(/[.*+?^${}()|[\]\\\/-]/g, '\\$&'); }
// Python sorted(key=...) with tuple keys: stable, numbers and strings (code point order) element by element
function cmpKey(a, b) {
  for (let i = 0; i < Math.min(a.length, b.length); i++) {
    if (a[i] < b[i]) return -1;
    if (a[i] > b[i]) return 1;
  }
  return a.length - b.length;
}
function pySorted(list, key) { return list.map((x, i) => [key(x), i, x]).sort((p, q) => cmpKey(p[0], q[0]) || p[1] - q[1]).map(p => p[2]); }
// integral floats in embedded data come as {"$f": n} (make_modjs.py) -> PyFloat, so the page prints "1.0" like Python
function pyFloats(o) {
  if (Array.isArray(o)) return o.map(pyFloats);
  if (o && typeof o === 'object') {
    const ks = Object.keys(o);
    if (ks.length === 1 && ks[0] === '$f') return new PyFloat(o.$f);
    const r = {}; for (const k of ks) r[k] = pyFloats(o[k]); return r;
  }
  return o;
}

// ---- strings (local\lng\strings\*.json, as the mods above left them): Key -> enUS ----
function stringsMap(name, optional) {
  let list;
  try { list = D2RMM.readJson('local\\lng\\strings\\' + name + '.json'); }
  catch (e) { if (optional) return {}; throw e; }
  const m = {}; for (const e of list || []) m[e.Key] = e.enUS;
  return m;
}

// ---- table rows by code ----
const CLASSNAME = { ama: 'Amazon', ass: 'Assassin', bar: 'Barbarian', dru: 'Druid', nec: 'Necromancer', pal: 'Paladin', sor: 'Sorceress', war: 'Warlock' };
let WROWS, AROWS, MROWS, NAMES, UIMG, _UIDX, ETHEREAL, UROW, PGROUPS, PTIPS, SKCLASS;
function baseRow(code) { return has(WROWS, code) ? WROWS[code] : has(AROWS, code) ? AROWS[code] : has(MROWS, code) ? MROWS[code] : null; }
function nameOf(k, dflt) { return has(NAMES, k) ? NAMES[k] : dflt; }

// ---- skill names as the game shows them: skills.txt name -> skilldesc "str name" -> skills.json / item-runes.json ----
let SKILL_SHOWN = null, _SK_RE = null;
function init_skill_names() {
  const SKS = stringsMap('skills'), SKR = stringsMap('item-runes', true);
  const SKD = {}; for (const r of tsv('skilldesc')) if (r.skilldesc) SKD[r.skilldesc] = r;
  SKILL_SHOWN = {};
  for (const r of tsv('skills')) {
    const d = has(SKD, r.skilldesc) ? SKD[r.skilldesc] : null;
    const n = d ? ((has(SKS, d['str name']) && SKS[d['str name']]) || (has(SKR, d['str name']) && SKR[d['str name']]) || null) : null;
    if (n && r.skill && n !== r.skill) SKILL_SHOWN[r.skill.toLowerCase()] = n;
    else if (n && r.skill && !has(SKILL_SHOWN, r.skill.toLowerCase())) SKILL_SHOWN[r.skill.toLowerCase()] = n;   // fixes the case
  }
  const keys = pySorted(Object.keys(SKILL_SHOWN).map(reEscape), k => [-k.length]);   // longest first (Python: reverse, stable)
  _SK_RE = new RegExp('\\b(' + keys.join('|') + ')\\b(?! Skills)', 'gi');
}
function shown_skills(t) {
  if (typeof t !== 'string') return t;
  t = t.replace(_SK_RE, (g, g1, off, str) => {
    const n = SKILL_SHOWN[g1.toLowerCase()];
    if (g1 === n) return n;
    const lvl = /level \d+ $/.test(str.slice(0, off));
    if (g1.toLowerCase() !== n.toLowerCase()) return (isUpperCh(g1[0]) || lvl) ? n : g1;
    return lvl ? n : g1;           // same name in another case: only a skill cast "level 21 enchant"
  });
  return replaceAll(t.replace(/ only\)/g, ' Only)'), 'Replenishes quantity', 'Replenishes Quantity');
}
const _SK_KEYS = ['affix', 'text', 'full', 'partial', 'weapon', 'helm', 'shield'];
function sk_walk(o) {
  if (Array.isArray(o)) return o.map(sk_walk);
  if (o && typeof o === 'object') { const r = {}; for (const k of Object.keys(o)) r[k] = _SK_KEYS.includes(k) ? sk_walk(o[k]) : o[k]; return r; }
  return shown_skills(o);
}

// ---- pictures ----
const _unorm = t => pyStrip(replaceAll(replaceAll(replaceAll(t.toLowerCase(), 'the ', ''), "'", ''), '-', ' '));
function unique_image(name, code) {
  const k = has(UIMG, name) ? name : (has(_UIDX, _unorm(name)) ? _UIDX[_unorm(name)] : null);
  if (k) return UIMG[k];
  const f = base_picture(code);          // a unique / set item the Item Dictionary list does not know = its base picture
  return f ? { filename: f } : null;
}
// log: items drawn with their base picture / without a picture (summed up in report_pictures())
const PIC_BASE = [], PIC_NONE = [];
function report_pictures() {
  const few = l => l.slice(0, 10).join(', ') + (l.length > 10 ? ` and ${l.length - 10} more` : '');
  if (PIC_BASE.length) wikiDebug(`Skorbis Ingame Wiki: ${PIC_BASE.length} uniques / set items have no own picture in the Item Dictionary list - shown with their base picture: ${few(PIC_BASE)}`);
  if (PIC_NONE.length) wikiDebug(`Skorbis Ingame Wiki: no picture for ${PIC_NONE.length} uniques / set items (no own picture in the Item Dictionary list and no known base picture): ${few(PIC_NONE)}`);
}
// ethereal look: our art has these 50 % pictures (PANEL\SkorbisWiki\eth_<base>); other bases keep the plain picture
const ETH_PICTURES = ['blade', 'broad_axe', 'glaive', 'shadowkiller'];
function eth_pic(pic) {
  const base = pic.filename.replace(/\\/g, '/').split('/').pop();
  return ETH_PICTURES.includes(base) ? { filename: 'PANEL\\SkorbisWiki\\eth_' + base } : pic;
}
function rainbow_pic(u, pic) {      // game jewel colours: 5 red, 2 blue, 3 amber (no yellow variant), 4 green
  if (u.name !== 'Rainbow Facet') return pic;
  const el = ['fire', 'cold', 'ltng', 'pois'].find(e => u.props.some(p => p.code === 'dmg-' + e));
  return el ? { filename: 'items/misc/gem/perfect_diamond' + { fire: 5, cold: 2, ltng: 3, pois: 4 }[el] } : pic;
}

// ---- text helpers ----
function wrap(t, n) {
  n = n || 76;
  if (t.length <= n) return [t];
  const pl = t.lastIndexOf(' (+');      // per-level line: the whole "(+1.5 per Character Level)" on its own line
  if (pl > 0 && t.endsWith(' per Character Level)') && t.length - pl - 1 <= n) return wrap(t.slice(0, pl), n).concat([t.slice(pl + 1)]);
  let cut = t.lastIndexOf(' ', n - 1); cut = cut > 0 ? cut : n;
  return [t.slice(0, cut)].concat(wrap('  ' + t.slice(cut + 1), n));
}
function pv(u, code) {                 // [min, max] summed over all properties with this code, or null
  let lo = 0, hi = 0, hit = false;
  for (const p of u.props || []) if (p.code === code) { lo += num(p.min); hi += num(p.max); hit = true; }
  return hit ? [lo, hi] : null;
}
function dmgtxt(lo_min, hi_min, lo_max, hi_max) {
  const f = (a, b) => a === b ? String(a) : `(${a}-${b})`;
  return `${f(lo_min, hi_min)} to ${f(lo_max, hi_max)}`;
}
function base_lines(u, b, eth) {
  // the white block of the game tooltip: damage/defense, durability, class, requirements, speed
  const out = []; const edm = pv(u, 'dmg%') || [0, 0]; const m = eth ? 1.5 : 1.0;
  const fmin = pv(u, 'dmg-min') || [0, 0], fmax = pv(u, 'dmg-max') || [0, 0], nrm = pv(u, 'dmg-norm') || [0, 0];
  const dmg = (label, bmin, bmax) => {
    bmin = Math.trunc(bmin * m); bmax = Math.trunc(bmax * m);
    const v = dmgtxt(floorDiv(bmin * (100 + edm[0]), 100) + fmin[0] + nrm[0], floorDiv(bmin * (100 + edm[1]), 100) + fmin[1] + nrm[0],
      floorDiv(bmax * (100 + edm[0]), 100) + fmax[0] + nrm[1], floorDiv(bmax * (100 + edm[1]), 100) + fmax[1] + nrm[1]);
    const mod = eth || edm.concat(fmin, fmax, nrm).some(x => x);       // changed by the unique -> value blue, as in the game tooltip
    out.push(mod ? [[label + ':', v], 'SPLIT'] : [`${label}: ${v}`, WHITE]);
  };
  if (has(WROWS, b.code)) {
    if (num(b['2handed']) && !num(b['1or2handed'])) dmg('Two-Hand Damage', num(b['2handmindam']), num(b['2handmaxdam']));
    else {
      if (num(b.maxdam)) dmg('One-Hand Damage', num(b.mindam), num(b.maxdam));
      if (num(b['1or2handed'])) dmg('Two-Hand Damage', num(b['2handmindam']), num(b['2handmaxdam']));
    }
    if (num(b.maxmisdam)) dmg('Throw Damage', num(b.minmisdam), num(b.maxmisdam));
  } else if (has(AROWS, b.code)) {
    const ed = pv(u, 'ac%'), fl = pv(u, 'ac') || [0, 0]; let lo, hi;
    if (ed) {   // items with Enhanced Defense use the base's maximum defense + 1
      const bd = Math.trunc((num(b.maxac) + 1) * m); lo = floorDiv(bd * (100 + ed[0]), 100) + fl[0]; hi = floorDiv(bd * (100 + ed[1]), 100) + fl[1];
    } else {
      lo = Math.trunc(num(b.minac) * m) + fl[0]; hi = Math.trunc(num(b.maxac) * m) + fl[1];
    }
    const v = lo === hi ? `${lo}` : `(${lo}-${hi})`;
    out.push((ed || fl.some(x => x) || eth) ? [['Defense:', v], 'SPLIT'] : [`Defense: ${v}`, WHITE]);
  }
  if (num(b.stackable) && num(b.maxstack) && has(WROWS, b.code)) {
    const st = pv(u, 'stack');           // "Increased Stack Size" adds to the quantity, value blue like the game
    if (st) {
      const lo = num(b.maxstack) + st[0], hi = num(b.maxstack) + st[1];
      out.push([['Quantity:', lo === hi ? `${lo}` : `(${lo}-${hi})`], 'SPLIT']);
    } else out.push([`Quantity: ${num(b.maxstack)}`, WHITE]);
  }
  if (has(WROWS, b.code) || has(AROWS, b.code)) {
    if (!pv(u, 'indestruct') && !num(b.nodurability) && !num(b.stackable) && num(b.durability)) {
      const d = pv(u, 'dur') || [0, 0], a = num(b.durability) + d[0], c = num(b.durability) + d[1];
      out.push([a === c ? `Durability: ${a}` : `Durability: ${a}-${c}`, WHITE]);
    }
  }
  const it = itypes()[get(b, 'type')], cls = it ? get(it, 'Class') : '';
  if (has(CLASSNAME, cls)) out.push([`(${CLASSNAME[cls]} Only)`, WHITE]);
  const ease = (pv(u, 'ease') || [0, 0])[0];
  for (const [k, lab] of [['reqdex', 'Required Dexterity'], ['reqstr', 'Required Strength']]) {
    let r = num(b[k]);
    if (r) {
      r = r + Math.trunc(r * ease / 100);          // the game truncates the reduction
      if (eth) r = Math.max(0, r - 10);
      if (r > 0) out.push([`${lab}: ${r}`, WHITE]);   // the game hides a requirement of 0
    }
  }
  if (num(u.lvlreq)) out.push([`Required Level: ${num(u.lvlreq)}`, WHITE]);
  if (has(WROWS, b.code)) out.push([`Base Attack Speed: [${num(b.speed)}]`, WHITE]);
  return out;
}
// RotW property groups (propertygroups.txt): gold 'One of the following:' + each option (PickMode 0 = all of them, no header)
function group_lines(u) {
  const out = [];
  for (const p of u.props || []) {
    const g = has(PGROUPS, p.code) ? PGROUPS[p.code] : null;
    if (!g) continue;
    const opts = [];
    for (let i = 1; i <= 16; i++) {
      const c = get(g, `Prop${i}`);
      if (!c) continue;
      const lo = num(g[`ModMin${i}`]), hi = num(g[`ModMax${i}`]);
      let t = replaceAll(has(PTIPS, c) ? PTIPS[c] : '', '#', lo === hi ? String(lo) : `(${lo}-${hi})`);
      if (t.includes('[Skill]')) {
        const sk = get(g, `ParMin${i}`);
        t = replaceAll(replaceAll(t, '[Skill]', sk), '[Class] only', `${has(SKCLASS, sk) && has(CLASSNAME, SKCLASS[sk]) ? CLASSNAME[SKCLASS[sk]] : ''} Only`);
      }
      if (t) opts.push(shown_skills(t));
    }
    if (opts.length) out.push(...(get(g, 'PickMode') === '0' ? [] : [['One of the following:', GOLD]]), ...opts.map(t => [t, BLUE]));
  }
  return out;
}

function third_row(tabs, active) {
  const kids = [], n = tabs.length, wide = n <= 10;   // few tabs: wider slots (second-row sprites) so "Charms & Jewels" fits
  const step = wide ? 330 : 258, tw = wide ? 320 : 250, spr = wide ? 'SubTab' : 'ThirdTab', x0 = floorDiv(-(n * step - (step - tw)), 2);
  tabs.forEach(([label, panel], i) => {
    const x = x0 + i * step;
    if (label === active) {
      kids.push({ type: 'ImageWidget', name: `Active3${i}`, fields: { rect: { x: x, y: 206 }, filename: `PANEL\\SkorbisWiki\\${spr}Active` } });
      kids.push({ type: 'TextBoxWidget', name: `Label3${i}`, fields: { rect: { x: x, y: 206, width: tw, height: !wide ? 54 : 64 }, text: label,
        style: { fontColor: '$FontColorGold', pointSize: 23, alignment: { h: 'center', v: 'center' }, options: { lineWrap: false } } } });
    } else {
      kids.push({ type: 'ButtonWidget', name: `Tab3${i}`, fields: { rect: { x: x, y: 206 }, filename: `PANEL\\SkorbisWiki\\${spr}`,
        hoveredFrame: 3, textString: label, textColor: '$FontColorGrey',
        'text/style': { pointSize: 23, alignment: { h: 'center', v: 'center' }, options: { lineWrap: false } },
        onClickMessage: `SettingsPanelMessage:CheckChanges:${panel}`, sound: 'select' } });
    }
  });
  return { type: 'Widget', name: 'ThirdRow', fields: { anchor: { x: 0.5 } }, children: kids };
}

// ---- shared by uniques_page and sets_page ----
function _tb(items, x, y, t, c, sz) {
  items.push({ type: 'TextBoxWidget', name: `T${items.length}`, fields: { rect: { x: CX + x, y: y }, text: t,
    style: { fontColor: c, pointSize: sz, alignment: { v: 'center', h: 'center' } } } });
}
function _img(items, x, y, f, extra) {
  const fl = { rect: { x: x, y: y }, filename: f };
  if (extra) for (const k of Object.keys(extra)) if (k !== 'filename') fl[k] = extra[k];
  items.push({ type: 'ImageWidget', name: `I${items.length}`, fields: fl });
}
// picture (grid + unique picture) of one item at y; returns the grid height
function item_picture(items, u, b, y) {
  const iw = num(b.invwidth), ih = num(b.invheight), g = GRID[iw + ',' + ih] || [126, 123], gw = g[0], gh = g[1];
  _img(items, CX - floorDiv(gw, 2), y, `PANEL\\SkorbisWiki\\grid_${iw}x${ih}`);
  const nm = nameOf(u.name, u.name);
  let pic = rainbow_pic(u, unique_image(nm, u.code));
  if (!pic) PIC_NONE.push(nm);
  else if (!has(UIMG, nm) && !has(_UIDX, _unorm(nm)) && u.name !== 'Rainbow Facet') PIC_BASE.push(nm);
  if (pic) {
    if (ETHEREAL.has(u.name)) pic = eth_pic(pic);
    _img(items, CX - floorDiv(gw, 2) + 16, y + 16, pic.filename, pic);
  }
  return gh;
}
// one property line (wrapped); a line of an unknown property code (UNKNOWN_MARK, affixes.js) is grey
function affix_lines(lines, t, colour) {
  const unk = t.startsWith(UNKNOWN_MARK);
  for (const part of wrap(unk ? t.slice(UNKNOWN_MARK.length) : t)) lines.push([part, unk ? GREY : colour]);
}
function draw_lines(items, ly, lines) {
  lines.forEach(([t, c], j) => {
    if (c === 'SPLIT') split_widgets(items, 0, ly + j * LH, t[0], t[1]);
    else stat_line(items, ly + j * LH, t, c);
  });
}
function finish_page(items, notch, total, title) {
  items.push({ type: 'TextBoxWidget', name: 'Spacer', fields: { rect: { x: CX, y: total }, text: '' } });
  const bar = scroll_bar(notch, total, 1495);
  const center = { type: 'Widget', name: 'CenterSection', fields: { anchor: { x: 0.5, y: 0.5 }, rect: { x: 0, y: -785 } }, children: [
    { type: 'ScrollViewWidget', name: 'ScrollView', fields: { rect: { x: VIEW_X, y: 5, width: VIEW_W, height: 1495 },
      scrollControllerName: 'ScrollController' }, children: items }] };
  wikiDebug('Skorbis Ingame Wiki:', title, 'widgets', items.length, 'height', total);
  return [bar, center];
}

function uniques_page(groups, title, second, tabs, third) {
  // one column: picture, name, base, white block, stat lines; groups = [[section title, uniques, keepOrder?]]
  const items = []; let y = 40; const notch = [];
  _tb(items, 0, y, title, GOLD, XL); y += 100;
  for (const [sect, us, keep] of groups) {
    if (!us.length) continue;
    notch.push([sect, y]); _tb(items, 0, y, sect, GOLD, XL); y += 100;
    const list = keep ? us : pySorted(us, u => [num(u.lvlreq), has(UROW, u.name) ? UROW[u.name] : 0]);
    for (const u of list) {
      const b = baseRow(u.code);
      const gh = item_picture(items, u, b, y);
      const eth = ETHEREAL.has(u.name);
      const lines = [[nameOf(u.name, u.name), GOLD], [pyStrip(nameOf(u.code, b.name)), GOLD]].concat(base_lines(u, b, eth));
      for (const a of u.affix) affix_lines(lines, a, BLUE);
      lines.push(...group_lines(u));
      if (eth) lines.push(['Ethereal (Cannot be Repaired)', BLUE]);
      const ly = y + gh + 40;
      draw_lines(items, ly, lines);
      y = ly + lines.length * LH + 80;
    }
    y += 60;
  }
  return [second_row(second), third_row(tabs, third)].concat(finish_page(items, notch, y - 60, title));
}

// ---- data shared by Uniques + Sets ----
let AFXS = null, UQ = null;
function utype(u) { return baseRow(u.code).type; }
function init_items(AFX) {
  WROWS = {}; for (const r of tsv('weapons')) if (r.code) WROWS[r.code] = r;
  AROWS = {}; for (const r of tsv('armor')) if (r.code) AROWS[r.code] = r;
  MROWS = {}; for (const r of tsv('misc')) if (r.code) MROWS[r.code] = r;
  NAMES = stringsMap('item-names');
  init_skill_names();
  AFXS = {}; for (const k of Object.keys(AFX)) AFXS[k] = sk_walk(AFX[k]);
  UIMG = pyFloats(DATA_unique_images); _UIDX = {}; for (const k of Object.keys(UIMG)) _UIDX[_unorm(k)] = k;
  ETHEREAL = new Set();
  const urows = tsv('uniqueitems');
  for (const r of urows) for (let i = 1; i <= 12; i++) if (r[`prop${i}`] === 'ethereal') { ETHEREAL.add(r.index); break; }
  UROW = {}; urows.forEach((r, i) => { UROW[r.index] = i; });
  PGROUPS = {}; for (const r of tsv('propertygroups')) PGROUPS[r.code] = r;
  PTIPS = {}; for (const r of tsv('properties')) PTIPS[r.code] = get(r, '*Tooltip');
  PTIPS['pierce-mag'] = '-#% to Enemy Magic Resistance';      // properties.txt tooltip says Fire (copy-paste error)
  SKCLASS = {}; for (const r of tsv('skills')) SKCLASS[r.skill] = get(r, 'charclass');
  UQ = AFXS.uniques.filter(u => { const b = baseRow(u.code); return b !== null && !num(b.quest) && u.code !== 'vip'; });
}

const J_SECT = [['Amulets', ['amul']], ['Rings', ['ring']], ['Jewels', ['jewl', 'cjwl']], ['Charms', ['scha', 'mcha', 'lcha', 'csch']]];
const TIERS = ['Normal', 'Exceptional', 'Elite'];
function tier(b) { const c = b.code; return c === get(b, 'ubercode') ? 'Exceptional' : c === get(b, 'ultracode') ? 'Elite' : 'Normal'; }
function hand(b) { return num(b['2handed']) ? 'Two-Handed' : 'One-Handed'; }
function by_tier(us, name, split_hands) {
  const base = u => has(WROWS, u.code) ? WROWS[u.code] : AROWS[u.code];
  let hands = split_hands ? ['One-Handed', 'Two-Handed'].filter(h => us.some(u => hand(base(u)) === h)) : [''];
  if (hands.length < 2) hands = [''];
  const out = [];
  for (const t of TIERS) for (const h of hands) {
    const sel = us.filter(u => tier(base(u)) === t && (!h || hand(base(u)) === h));
    out.push([[t, h, name].filter(x => x).join(' '), sel]);
  }
  return out;
}
const uw = types => UQ.filter(u => has(WROWS, u.code) && types.includes(utype(u)));
const ua = types => UQ.filter(u => has(AROWS, u.code) && types.includes(utype(u)));
const um = types => UQ.filter(u => has(MROWS, u.code) && types.includes(utype(u)));
const UW = ['Axes', 'Maces', 'Swords', 'Daggers', 'Throwing', 'Spears', 'Polearms', 'Bows', 'Crossbows', 'Scepters', 'Staves', 'Wands', 'Class Weapons']
  .map(t => [t, 'SkorbisWikiItUW' + t.replace(/\W/g, '')]);
const UA = ['Helmets', 'Armors', 'Shields', 'Gloves', 'Boots', 'Belts', 'Amulets', 'Rings', 'Charms & Jewels']
  .map(t => [t, 'SkorbisWikiItUA' + (t === 'Helmets' ? 'Helms' : t).replace(/\W/g, '')]);
function sectTypes(label) { for (const [t, c] of W_SECT.concat(A_SECT, J_SECT)) if (t === label) return c; return []; }
function wgroups(label) {
  if (label === 'Throwing') return by_tier(uw(['tkni', 'taxe']), 'Throwing Axes/Knives', false).concat(by_tier(uw(['jave']), 'Javelins', false));
  if (label === 'Class Weapons') return [['Amazon Bows', uw(['abow'])], ['Amazon Spears', uw(['aspe'])], ['Amazon Javelins', uw(['ajav'])],
    ['Assassin Claws', uw(['h2h', 'h2h2'])], ['Sorceress Orbs', uw(['orb'])]];
  return by_tier(uw(sectTypes(label)), label, true);
}
function agroups(label) {
  if (label === 'Helmets') return by_tier(ua(['helm']), 'Helmets', false).concat([['Circlets', ua(['circ'])], ['Barbarian Helmets', ua(['phlm'])], ['Druid Helmets', ua(['pelt'])]]);
  if (label === 'Shields') return by_tier(ua(['shie']), 'Shields', false).concat([['Necromancer Shields', ua(['head'])], ['Paladin Shields', ua(['ashd'])],
    ['Warlock Grimoires', ua(['grim'])], ['Assassin Cloaks', ua(['cloa'])]]);
  if (label === 'Amulets') return [['Amulets', um(['amul'])]];
  if (label === 'Rings') return [['Rings', um(['ring'])]];
  if (label === 'Charms & Jewels') {      // sections like Maxroll's planner, sorted by name; facets by element, death before level-up
    const byname = us => pySorted(us, u => [nameOf(u.name, u.name)]);
    const facet_key = u => {
      const codes = u.props.map(p => p.code);
      const el = ['fire', 'cold', 'ltng', 'pois'].findIndex(e => codes.includes('dmg-' + e));
      return [el < 0 ? 9 : el, codes.includes('death-skill') ? 0 : 1];
    };
    return [['Small Charms', byname(um(['scha'])), true], ['Large Charms', byname(um(['mcha'])), true], ['Grand Charms', byname(um(['lcha'])), true],
      ['Crafted Sunder Charms', byname(um(['csch'])), true], ['Jewels', pySorted(um(['jewl']), facet_key), true],
      ['Colossal Jewels', byname(um(['cjwl'])), true]];
  }
  return by_tier(ua(sectTypes(label)), label, false);
}
function build_uniques() {
  let shown = 0;
  for (const [label, panel] of UW) {
    const groups = wgroups(label); for (const g of groups) shown += g[1].length;
    save(panel.toLowerCase() + 'hd.json', subpanel(panel, uniques_page(groups, label === 'Throwing' ? 'Unique Throwing Weapons' : `Unique ${label}`, 'Unique Weapons', UW, label)));
  }
  for (const [label, panel] of UA) {
    const groups = agroups(label); for (const g of groups) shown += g[1].length;
    save(panel.toLowerCase() + 'hd.json', subpanel(panel, uniques_page(groups, `Unique ${label}`, 'Unique Equipment', UA, label)));
  }
  wikiDebug('Skorbis Ingame Wiki: uniques shown', shown, 'of', UQ.length);
}
