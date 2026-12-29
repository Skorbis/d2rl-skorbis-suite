// ---------- layout.js: widget helpers ----------
const NS = 'skorbis-ingame-wiki';   // layouts folder + panel name prefix; no plugin has this id (test W1, 2026-12-21: pages + art load without one)
const LAYOUT_DIR = 'global\\ui\\layouts\\' + NS + '\\';
const ART_DIR = 'hd\\global\\ui\\d2rloader\\' + NS + '\\wiki\\';

// ---- panel structure ----
// Skorbis 2026-12-04: Cube -> Recipes, Character -> Characters, new Mercenaries (panel names SkorbisWikiCu*/Ch* stay)
const TOP = [['Items', 'SkorbisWikiItWeaponBases'], ['Recipes', 'SkorbisWikiCuGems'], ['Characters', 'SkorbisWikiChCast'], ['Affixes', 'SkorbisWikiAfRules'], ['World', 'SkorbisWikiWoZoneAct1']];   // Mercenaries moved under Characters
const SUB = [['Weapon Bases', 'SkorbisWikiItWeaponBases'], ['Equipment Bases', 'SkorbisWikiItArmorBases'], ['Unique Weapons', 'SkorbisWikiItUWAxes'], ['Unique Equipment', 'SkorbisWikiItUAHelms'],
  ['Sets', 'SkorbisWikiItSetsCommon'], ['Runewords', 'SkorbisWikiItRunewords'], ['Miscellaneous', 'SkorbisWikiItMiscRunes']];

const CX = 1000, VIEW_X = -1000, VIEW_W = 2040, BAR_X = 1060;
const GOLD = '$FontColorGold', WHITE = '$FontColorWhite', GREY = '$FontColorGrey', BLUE = '$FontColorBlue';
const ORANGE = '$FontColorOrange', GREEN = '$FontColorGreen', YELLOW = '$FontColorYellow';
const XL = '$ExtraLargeFontSize', LG = '$LargeFontSize', MD = '$MediumFontSize';
const TXT = 30, LH = 46;
// the page text is large already; only the sub tabs grow with the game's Large Font Mode (26 -> 32) and "Unique Equipment" would leave its tab
const TAB_LARGE = 29, TAB_SIZE = SkorbisLargeFont.key('WikiTab', '$MediumFontSize', TAB_LARGE);
// With a controller the option has a profile of its own, and '$MediumFontSize' is 32 there as well: "Unique Equipment" broke into two lines.
// So that profile gets our size too (as text, like in SkorbisLargeFont.finish). Not readable or a name is missing = the tabs stay as they were.
function tabs_with_controller() {
  const file = 'global\\ui\\layouts\\controller\\_profilelv.json', name = TAB_SIZE.slice(1);
  if (TAB_SIZE === '$MediumFontSize') return;
  try {
    const text = D2RMM.readTxt(file), at = text.indexOf('{') + 1;
    if (at > 0 && text.indexOf('"' + name + '"') < 0) D2RMM.writeTxt(file, text.slice(0, at) + '\n    "' + name + '": ' + TAB_LARGE + ',' + text.slice(at));
  } catch (e) { console.log('Skorbis Ingame Wiki: ' + file + ' can not be read, the tabs keep the size of the game with a controller and Large Font Mode.'); }
}

function second_row(active, sub) {
  sub = sub || SUB;
  const kids = [], n = sub.length, step = 410, x0 = floorDiv(-(n * step - 10), 2);
  sub.forEach(([label, panel], i) => {
    const x = x0 + i * step;
    if (label === active) {
      kids.push({ type: 'ImageWidget', name: `Active${i}`, fields: { rect: { x: x, y: 136 }, filename: 'PANEL\\SkorbisWiki\\SubTab2Active' } });
      kids.push({ type: 'TextBoxWidget', name: `Label${i}`, fields: { rect: { x: x, y: 136, width: 400, height: 64 }, text: label,
        style: { fontColor: '$FontColorGold', pointSize: TAB_SIZE, alignment: { h: 'center', v: 'center' }, options: { lineWrap: false } } } });
    } else {
      kids.push({ type: 'ButtonWidget', name: `Tab${i}`, fields: { rect: { x: x, y: 136 }, filename: 'PANEL\\SkorbisWiki\\SubTab2',
        hoveredFrame: 3, textString: label, textColor: '$FontColorGrey',
        'text/style': { pointSize: TAB_SIZE, alignment: { h: 'center', v: 'center' }, options: { lineWrap: false } },
        onClickMessage: `SettingsPanelMessage:CheckChanges:${panel}`, sound: 'select' } });
    }
  });
  return { type: 'Widget', name: 'SecondRow', fields: { anchor: { x: 0.5 } }, children: kids };
}

function top_row(active) {
  const kids = [], n = TOP.length, x0 = floorDiv(-(n * 440 + (n - 1) * 20), 2);
  TOP.forEach(([label, panel], i) => {
    const x = x0 + i * 460;
    if (label === active) {
      kids.push({ type: 'ImageWidget', name: `TopActive${i}`, fields: { rect: { x: x, y: 30 }, filename: 'PANEL\\SkorbisWiki\\TopTab' } });
      kids.push({ type: 'TextBoxWidget', name: `TopLabel${i}`, fields: { rect: { x: x, y: 24, width: 440, height: 100 }, text: label,
        style: { fontColor: '$FontColorGold', pointSize: '$LargeFontSize', alignment: { h: 'center', v: 'center' }, options: { lineWrap: false } } } });
    } else {
      kids.push({ type: 'ButtonWidget', name: `TopTab${i}`, fields: { rect: { x: x, y: 30 }, filename: 'PANEL\\SkorbisWiki\\TopTabBtn',
        hoveredFrame: 3, textString: label, textColor: '$FontColorGrey', textOffset: { x: 0, y: -6 },
        'text/style': { pointSize: '$LargeFontSize', alignment: { h: 'center', v: 'center' }, options: { lineWrap: false } },
        onClickMessage: `SettingsPanelMessage:CheckChanges:${panel}`, sound: 'select' } });
    }
  });
  return { type: 'Widget', name: 'TopRow', fields: { anchor: { x: 0.5 } }, children: kids };
}

function subpanel(name, children) {
  const top = name.startsWith('SkorbisWikiCu') ? 'Recipes' : (name.startsWith('SkorbisWikiCh') || name.startsWith('SkorbisWikiMe')) ? 'Characters' : name.startsWith('SkorbisWikiAf') ? 'Affixes' : name.startsWith('SkorbisWikiWo') ? 'World' : 'Items';
  return { type: 'VideoOptionsPanel', name: name, fields: { priority: 9003, fitToParent: true, applySettingsImmediately: false },
    children: [top_row(top)].concat(children) };
}

// ---- section marks + handle of the scroll bar ----
// The bar stands for the whole page: a mark is where its section title is on the page, the handle is as high as the part
// of the page in view. So a mark under the handle = that section is on the screen. Handle pictures come in steps
// (tools/make_scrollhandle_sprites.py, the same three numbers there); very long pages keep the smallest one.
const BAR_Y = 360, BAR_H = 1233;
const HANDLE_MIN = 66, HANDLE_STEP = 16, HANDLE_MAX = 1218;
const NAME_GAP = 30;                                          // names never overlap: crowded names move, the marks do not
function handle_height(total, view) {
  if (total <= view) return HANDLE_MIN;                       // everything fits: the game shows no handle
  const h = BAR_H * view / total;
  return Math.min(HANDLE_MAX, HANDLE_MIN + HANDLE_STEP * Math.max(0, pyRound((h - HANDLE_MIN) / HANDLE_STEP)));
}
function mark_y(sy, total, view) { return pyRound(BAR_Y + BAR_H * sy / Math.max(total, view)); }
// smallest moves that keep the names NAME_GAP apart: neighbours that would touch share their middle
function place_names(ys) {
  const groups = [];
  ys.forEach((y, i) => {
    let g = { sum: y - i * NAME_GAP, n: 1 };
    while (groups.length && groups[groups.length - 1].sum / groups[groups.length - 1].n > g.sum / g.n) {
      const p = groups.pop(); g = { sum: p.sum + g.sum, n: p.n + g.n };
    }
    groups.push(g);
  });
  const out = [];
  for (const g of groups) for (let k = 0; k < g.n; k++) out.push(g.sum / g.n + out.length * NAME_GAP);
  return out.map((y, i) => pyRound(Math.min(y, BAR_Y + BAR_H - (out.length - 1 - i) * NAME_GAP)));   // the last name ends with the bar
}

// ---- text widths from the game font (glyph table from tools/measure_glyphs.py) ----
const LBLUE = { r: 130, g: 197, b: 255, a: 255 };
const PLFIX = t => t.includes('per Character Level') && !t.includes('(+(');
const RANGE_RE = /\(\d+(?:\.\d+)?-\d+(?:\.\d+)?\)/g;
const FONT_EM = 38.68, FONT_TRACK = 0.74, FONT_SPACE = 6.07;
const JOIN_AFTER_BRACKET = 6;
const _GLYPH_MISSING = {};
function _adv(ch) {
  const a = DATA_glyphs.advance[ch];
  if (a !== undefined) return a / DATA_glyphs.size;
  if (!_GLYPH_MISSING[ch]) { _GLYPH_MISSING[ch] = 1; console.warn('Skorbis Ingame Wiki: no glyph width for U+' + ch.codePointAt(0).toString(16).toUpperCase() + ', using "n"'); }
  return DATA_glyphs.advance['n'] / DATA_glyphs.size;
}
function pen_w(t) {
  let s = 0;
  for (const c of t) s += _adv(c) * FONT_EM + FONT_TRACK + (c === ' ' ? FONT_SPACE : 0);
  return s;
}
function colour_pieces(t, base) {
  const parts = []; let k = 0, m;
  RANGE_RE.lastIndex = 0;
  while ((m = RANGE_RE.exec(t)) !== null) {
    if (m.index > k) parts.push([t.slice(k, m.index), base]);
    parts.push([m[0], LBLUE]); k = m.index + m[0].length;
  }
  if (k < t.length) parts.push([t.slice(k), base]);
  return parts;
}
function _lstripSp(s) { return s.replace(/^ +/, ''); }
function _stripSp(s) { return s.replace(/^ +/, '').replace(/ +$/, ''); }
function place_pieces(items, x0, y, parts, sz) {
  sz = sz || TXT; const k = sz / TXT;
  const pw = t => pen_w(t) * k;
  let x = x0, prev = '';
  for (const [txt, col] of parts) {
    const lead = txt.length - _lstripSp(txt).length, core = _stripSp(txt);
    x += pw(txt.slice(0, lead));
    if (prev.endsWith(')') && lead === 0 && core) x += JOIN_AFTER_BRACKET;
    if (prev.endsWith('+') && core.startsWith('(')) x -= 3;
    if (prev === ' to ' && core.startsWith('(')) x -= 6;
    prev = txt;
    if (core) {
      items.push({ type: 'TextBoxWidget', name: `T${items.length}`, fields: { rect: { x: pyRound(x), y: y }, text: core,
        style: { fontColor: col, pointSize: sz, alignment: { v: 'center', h: 'left' } } } });
    }
    x += pw(core) + pw(txt.slice(lead + core.length));
  }
  return x;
}
function stat_line(items, y, t, c) {
  RANGE_RE.lastIndex = 0;
  if (c !== BLUE || PLFIX(t) || !RANGE_RE.test(t)) {
    items.push({ type: 'TextBoxWidget', name: `T${items.length}`, fields: { rect: { x: CX, y: y }, text: t,
      style: { fontColor: c, pointSize: TXT, alignment: { v: 'center', h: 'center' } } } });
    return;
  }
  place_pieces(items, CX - pen_w(t) / 2, y, colour_pieces(t, BLUE));
}
function split_widgets(items, x, y, label, value) {
  const parts = [[label, WHITE], [' ', WHITE]].concat(colour_pieces(value, BLUE));
  let w = 0; for (const [t] of parts) w += pen_w(t);
  place_pieces(items, CX + x - w / 2, y, parts);
}

// ---- scroll bar of a page: sections = [[name, y on the page], ...], total = page height, view = height of its ScrollView ----
const HANDLES_USED = {};
let PAD_BAR = null;                                           // of the page that is made now, for its line in PAD_PAGES
function scroll_bar(sections, total, view) {
  const h = handle_height(total, view); HANDLES_USED[h] = 1;
  const marks = [], ys = sections.map(([, sy]) => mark_y(sy, total, view)), names = place_names(ys);
  sections.forEach(([label], i) => {
    const id = label.replace(/\W/g, '');
    marks.push({ type: 'ImageWidget', name: 'Notch' + id, fields: { rect: { x: BAR_X + 5, y: ys[i] - 6 }, filename: 'PANEL\\SkorbisWiki\\NotchGold' } });
    marks.push({ type: 'TextBoxWidget', name: 'NotchLabel' + id, fields: { rect: { x: BAR_X + 45, y: names[i] }, text: label,
      style: { fontColor: '$FontColorGold', pointSize: label.length <= 29 ? 28 : 24, alignment: { h: 'left', v: 'center' } } } });
  });
  PAD_BAR = { total: total, view: view, ys: sections.map(([, sy]) => pyRound(sy)) };
  // the marks come after the scroll controller, so they stay visible on the handle
  return { type: 'Widget', name: 'ScrollBarSection', fields: { anchor: { x: 0.5 } }, children: [
    { type: 'ImageWidget', name: 'ScrollBarBackground', fields: { rect: { x: BAR_X, y: 350 },
      filename: 'PANEL\\AdvancedCharacterSheet\\AdvancedCharacterSheet_ScrollBar' } },
    { type: 'ScrollControllerWidget', name: 'ScrollController', fields: { rect: { x: BAR_X, y: BAR_Y, width: 36, height: BAR_H },
      upArrowFilepath: '', downArrowFilepath: '', barFilepath: 'PANEL\\SkorbisWiki\\ScrollHandle' + h,
      viewName: 'ScrollView' } }].concat(marks) };
}

// ---- write one page (plugin namespace, art path, indent 1) ----
const ART_OLD = /^PANEL\\SkorbisWiki\\/i;
const ART_NEW = 'd2rloader\\' + NS + '\\wiki\\';
const MSG_RE = /((?:CheckChanges|OpenPanel|ClosePanel):)(SkorbisWiki\w*)/g;
function _convert(v) {
  if (Array.isArray(v)) return v.map(_convert);
  if (v && typeof v === 'object' && !(v instanceof PyFloat)) { const o = {}; for (const k of Object.keys(v)) o[k] = _convert(v[k]); return o; }
  if (typeof v === 'string') {
    v = v.replace(ART_OLD, () => ART_NEW);
    v = v.replace(MSG_RE, (m, a, b) => a + NS + '/' + b);
  }
  return v;
}
const WRITTEN = [];
// ---- the list of pages for a controller ----
// With a controller the Skorbis UI Bundle's plugin turns the pages and scrolls (its wiki_pad.cpp). It cannot ask a page for its tabs, so each page
// gets a line: name | height in view | height | main tab before | after | half width of the row | the same three for the sub tabs | the same for
// the third row | next mercenary level | y of the sections. Names without "SkorbisWiki".
const PAD_DIR = 'global\\ui\\layouts\\controller\\' + NS + '\\';
const PAD_PAGES = [];
const _padShort = (panel) => panel.replace(/^.*SkorbisWiki/, '');
const _padTarget = (w) => { const m = /CheckChanges:(.*)$/.exec((w.fields && w.fields.onClickMessage) || ''); return m ? _padShort(m[1]) : null; };
function _padRow(obj, name, widths) {
  const row = obj.children.find((c) => c.name === name);
  if (!row) return ['', '', 0];
  const tabs = row.children.filter((c) => c.type !== 'TextBoxWidget').map((c) => _padTarget(c));   // null = the page's own tab
  const n = tabs.length, at = tabs.indexOf(null);
  if (n < 2 || at < 0) return ['', '', 0];
  return [tabs[(at + n - 1) % n], tabs[(at + 1) % n], widths(n)];
}
// the bars of the mercenary pages: closed > first level > second > ... > closed
function _padLevel(obj) {
  const links = [], walk = (w) => { if (/^Band/.test(w.name || '')) links.push(_padTarget(w)); (w.children || []).forEach(walk); };
  walk(obj.children.find((c) => c.name === 'CenterSection') || {});
  if (!links.length) return '';
  const base = _padShort(obj.name).replace(/L\d+$/, ''), bars = links.slice(0, links.indexOf(links[0], 1) < 0 ? links.length : links.indexOf(links[0], 1));
  const open = bars.indexOf(base);
  return open + 1 < bars.length ? bars[open + 1] : base;
}
function pad_page(obj) {
  if (!PAD_BAR) return;
  const line = [_padShort(obj.name), PAD_BAR.view, pyRound(PAD_BAR.total)]
    .concat(_padRow(obj, 'TopRow', (n) => (n * 460 - 20) / 2), _padRow(obj, 'SecondRow', (n) => (n * 410 - 10) / 2),
      _padRow(obj, 'ThirdRow', (n) => (n <= 10 ? n * 330 - 10 : n * 258 - 8) / 2), _padLevel(obj), PAD_BAR.ys.join(','));
  PAD_PAGES.push(line.join('|'));
  PAD_BAR = null;
}
function save(name, obj) {
  pad_page(obj);
  const L = _convert(obj);
  if (!L.name.startsWith(NS + '/')) L.name = NS + '/' + L.name;
  // read first (D2RMM warns about a write over an existing file without a read); a new page has nothing to read
  try { D2RMM.readTxt(LAYOUT_DIR + name); } catch (e) { /* new page: nothing to read */ }
  D2RMM.writeTxt(LAYOUT_DIR + name, pyJson(L, 1));
  WRITTEN.push(name);
}
