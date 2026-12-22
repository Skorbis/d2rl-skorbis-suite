// ---------- pages_wide.js: the WIDE page ----------
// Used by the Affixes Rules page (and later Characters + World). Wide view: row labels left of the life orb, cells over screen x -960..1000.
const WVIEW_X = -1700, WVIEW_W = BAR_X - WVIEW_X - 20, WCX = -WVIEW_X;   // WCX = screen centre in scroll coordinates
const LAB_X = 40, LAB_W = 660;                                           // label column (scroll x), screen -1660..-1000
const CELL_L = -960, CELL_R = 1000;                                      // cell area (screen x)
const ROW_H = 56;
const STRIPE = () => [new PyFloat(1), new PyFloat(1), new PyFloat(1), 0.05];

// Python: words = t.split(' '), greedy fill by game-font width (k = point size / 30)
function wrap_px(t, w, k) {
  k = k === undefined ? 1.0 : k;
  const words = t.split(' '), lines = [''];
  for (const wd of words) {
    const cand = pyStrip(lines[lines.length - 1] + ' ' + wd);
    if (pen_w(cand) * k <= w || !lines[lines.length - 1]) lines[lines.length - 1] = cand;
    else lines.push(wd);
  }
  return lines;
}

// TextBoxWidget: x rounded, optional width
function tbox(items, x, y, t, c, sz, h, w) {
  const f = { rect: { x: pyRound(x), y: y }, text: String(t), style: { fontColor: c, pointSize: sz, alignment: { v: 'center', h: h || 'center' } } };
  if (w) f.rect.width = w;
  items.push({ type: 'TextBoxWidget', name: `T${items.length}`, fields: f });
}

// scroll bar with section notches + the wide ScrollView (shared end of wide_page and af_page)
function wide_finish(items, notch, total) {
  items.push({ type: 'TextBoxWidget', name: 'Spacer', fields: { rect: { x: WCX, y: total }, text: '' } });
  const bar = scroll_bar(notch, total, 1495);
  const center = { type: 'Widget', name: 'CenterSection', fields: { anchor: { x: 0.5, y: 0.5 }, rect: { x: 0, y: -785 } }, children: [
    { type: 'ScrollViewWidget', name: 'ScrollView', fields: { rect: { x: WVIEW_X, y: 5, width: WVIEW_W, height: 1495 },
      scrollControllerName: 'ScrollController' }, children: items }] };
  return [bar, center];
}

// widest wide-page line seen whole in game = 2097 (Affix Rules), a 2366 line was cut -> wrap above 2200, at the
// ". " / ", " / ": " / " " nearest the middle (the first line keeps the punctuation).
const WIDE_MAXW = 2200;
function wide_wrap(t) {
  if (typeof t !== 'string' || pen_w(t) <= WIDE_MAXW) return [t];
  for (const sep of ['. ', ', ', ': ', ' - ', ' ']) {
    let best = -1, bd = 1e9;
    for (let i = t.indexOf(sep); i > 0; i = t.indexOf(sep, i + 1)) { const d = Math.abs(i - t.length / 2); if (d < bd) { bd = d; best = i; } }
    if (best > 0 && bd < t.length / 4) return [t.slice(0, best + sep.trimEnd().length), t.slice(best + sep.length)];
  }
  return [t];
}
// blocks: ['title', t] | ['grey', t] | ['white', t] | ['gap', px] | ['table', cols, rows, labhead?]
// cols = labels or [group, [labels]]; rows = [label, [cells]] | [label, 'NOTE', t] | [label, 'TEXT', t] | ['SUB', t]; a cell can be [text, colour]
function wide_page(blocks, title, second, tabs, third, sub) {
  const items = [], notch = []; let y = 40;
  const tb = (x, y, t, c, sz, h, w) => tbox(items, x, y, t, c, sz, h, w);
  tb(WCX, y, title, GOLD, XL); y += 100;
  for (const b of blocks) {
    const kind = b[0];
    if (kind === 'title') { y += 30; notch.push([b[1], y]); tb(WCX, y, b[1], GOLD, XL); y += 90; }
    else if (kind === 'grey' || kind === 'white' || kind === 'line') {     // 'line' = a line in any colour
      // a line wider than WIDE_MAXW is cut off at the right in game (2366 cut, 2097 fine) -> 2 lines (wide_wrap)
      const col = kind === 'grey' ? GREY : kind === 'white' ? WHITE : b[2];
      for (const t of wide_wrap(b[1])) { tb(WCX - 1340, y, t, col, TXT, 'center', 2680); y += LH; }
    }
    else if (kind === 'gap') y += b[1];
    else if (kind === 'bands') {
      // ['bands', heads, bands, labhead]; bands = [{ label, link, open, cells, sub: [[level, cells, upFlags]] }].
      // A band row = a button (opens the copy of this page with that band open, or back) + the values at the band's first level;
      // the open band lists every level below it.
      // skill names on 2 lines (split in the middle word gap), so 9 columns fit (Iron Wolves);
      // open band: blue = went up at that level, grey = same as the level before (blue 30 = band row size, grey 26: changes stand out).
      const heads = b[1], bands = b[2], labhead = b[3] || '';
      const n = heads.length, cw = (CELL_R - CELL_L) / n, cx = i => WCX + CELL_L + cw * (i + 0.5);
      const halves = h => { const w = h.split(' '); if (w.length < 2) return [h]; const k = w.length > 2 ? floorDiv(w.length, 2) : 1; return [w.slice(0, k).join(' '), w.slice(k).join(' ')]; };
      y += 16 + 19;
      tb(LAB_X, y, labhead, GOLD, TXT, 'left', LAB_W);
      heads.forEach((h, i) => { const ls = halves(h), sz = ls.every(l => pen_w(l) <= cw - 8) ? TXT : 26;   // 8 px gap: "Lightning" fits a 218 px column
        if (ls.length === 1) tb(cx(i), y, h, GOLD, sz); else ls.forEach((l, j) => tb(cx(i), y - 19 + 38 * j, l, GOLD, sz)); });
      y += 19 + ROW_H + 6;
      for (const bd of bands) {
        items.push({ type: 'RectangleWidget', name: `R${items.length}`, fields: { rect: { x: LAB_X - 20, y: y - 32,
          width: pyRound(WCX + CELL_R - LAB_X + 20), height: 64 }, color: [new PyFloat(1), 0.85, 0.5, 0.08] } });
        // the button is the WHOLE bar (BandBar = 2680 x 64, transparent, gold frame on hover; plugin .mpq,
        // tools/make_bandbar_sprite.py); the label is its own text box (centred 190 px right of the bar's left end).
        items.push({ type: 'ButtonWidget', name: `Band${items.length}`, fields: { rect: { x: LAB_X - 20, y: y - 32 },
          filename: 'PANEL\\SkorbisWiki\\BandBar', hoveredFrame: 3,
          onClickMessage: `SettingsPanelMessage:CheckChanges:${bd.link}`, sound: 'select' } });
        tb(LAB_X + 190, y, `${bd.open ? '-' : '+'}   ${bd.label}`, GOLD, MD);
        bd.cells.forEach((v, i) => tb(cx(i), y, Array.isArray(v) ? v[0] : v, Array.isArray(v) ? v[1] : BLUE, TXT));
        y += 64 + 10;
        if (bd.open) {
          let k = 0;
          for (const [lvl, cells, up] of bd.sub) {
            if (k++ % 2 === 0) items.push({ type: 'RectangleWidget', name: `R${items.length}`, fields: { rect: { x: LAB_X - 20, y: y - 22,
              width: pyRound(WCX + CELL_R - LAB_X + 20), height: 44 }, color: STRIPE() } });
            tb(LAB_X + 60, y, lvl, WHITE, TXT, 'left', 200);
            cells.forEach((v, i) => tb(cx(i), y, Array.isArray(v) ? v[0] : v, Array.isArray(v) ? v[1] : up[i] ? BLUE : GREY, up[i] ? TXT : 26));   // grey smaller (Skorbis)
            y += 44;
          }
          y += 14;
        }
      }
      y += 20;
    }
    else if (kind === 'table') {
      const cols = b[1], rows = b[2], labhead = b.length > 3 ? b[3] : '';
      y += 16;
      const flat = [], groups = [];
      for (const c of cols) {
        if (Array.isArray(c)) { groups.push([flat.length, c[1].length, c[0]]); for (const x of c[1]) flat.push(x); }
        else flat.push(c);
      }
      const n = flat.length, cw = (CELL_R - CELL_L) / n, cx = i => WCX + CELL_L + cw * (i + 0.5);
      if (groups.length) {
        for (const [s, k, g] of groups) tb(WCX + CELL_L + cw * (s + k / 2), y, g, GOLD, TXT);
        y += ROW_H;
      }
      tb(LAB_X, y, labhead, GOLD, TXT, 'left', LAB_W);
      flat.forEach((c, i) => tb(cx(i), y, c, GOLD, TXT));
      y += ROW_H + 6; let k = 0;
      for (const r of rows) {
        if (r[0] === 'SUB') { y += 14; tb(LAB_X, y, r[1], GOLD, TXT, 'left', LAB_W); y += ROW_H; k = 0; continue; }
        if (k % 2 === 0) {
          items.push({ type: 'RectangleWidget', name: `R${items.length}`, fields: { rect: { x: LAB_X - 20, y: y - floorDiv(ROW_H, 2),
            width: pyRound(WCX + CELL_R - LAB_X + 20), height: ROW_H }, color: STRIPE() } });
        }
        k += 1;
        const lab = r[0], sz = pen_w(lab) <= LAB_W - 20 ? TXT : 26;
        tb(LAB_X, y, lab, WHITE, sz, 'left', LAB_W);
        if (r.length > 2 && r[1] === 'NOTE') tb(WCX + (CELL_L + CELL_R) / 2, y, r[2], GREY, TXT);
        else if (r.length > 2 && r[1] === 'TEXT') {       // white text over all cells, wrapped (Terror Zones groups)
          const ls = wrap_px(r[2], CELL_R - CELL_L, 26 / TXT);
          ls.forEach((l, j) => tb(WCX + CELL_L, y + j * 38, l, WHITE, 26, 'left', CELL_R - CELL_L));
          if (ls.length > 1 && k % 2 === 1) items[items.length - ls.length - 2].fields.rect.height = ROW_H + (ls.length - 1) * 38;
          y += (ls.length - 1) * 38;
        } else {
          r[1].forEach((v, i) => {                        // a cell can be [text, colour]
            if (Array.isArray(v)) tb(cx(i), y, v[0], v[1], TXT);
            else if (v !== '') tb(cx(i), y, v, BLUE, TXT);
          });
        }
        y += ROW_H;
      }
      y += 30;
    }
  }
  const total = y + 40;
  return [second_row(second, sub)].concat(tabs ? [third_row(tabs, third)] : [], wide_finish(items, notch, total));
}
