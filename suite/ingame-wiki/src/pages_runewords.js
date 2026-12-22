// ---------- pages_runewords.js: Runewords (Finkster's panel, re-anchored) ----------
// Runewords page (Finkster's output, re-anchored): Finkster's PATCHED run (finkster.js
// finkster_run_rw) writes its help panel; we take its list, move it into the Wiki page and fix the texts.

// per-level lines like the unique pages: "+0.375 to Strength (Based on Character Level)" -> "+(0-37) to Strength (+0.375 per Character Level)"
const _PL = /^(\+?)(\d+(?:\.\d+)?)(?:-(\d+(?:\.\d+)?))?(%?) (.*) \(Based on Character Level\)$/;
function _perlvl(line) {
  const m = _PL.exec(line);
  if (!m) return line;
  const sg = m[1], a = m[2], pc = m[4], rest = m[5], b = m[3] || a;
  const fa = parseFloat(a), fb = parseFloat(b);
  const rng = `(${Math.floor(fa)}-${Math.floor(fb * 99)})`, inc = a === b ? `+${a}${pc}` : `+(${a}-${b})${pc}`;
  return `${sg}${rng}${pc} ${rest} (${inc} per Character Level)`;
}
const _kids = w => (w.children || []);
function _fixtexts(w) {
  const t = (w.fields || {}).text;
  if (typeof t === 'string' && t.includes('Based on Character Level')) w.fields.text = t.split('\n').map(_perlvl).join('\n');
  _kids(w).forEach(_fixtexts);
}
function _bigger(w) {
  const st = (w.fields || {}).style;
  if (st && typeof st === 'object' && !Array.isArray(st) && st.pointSize === MD) st.pointSize = TXT;
  _kids(w).forEach(_bigger);
}
function _armors(w) {        // grey item-type lines too: "Weapons, Body Armor" -> "Weapons, Armors"
  const f = w.fields || {}, t = f.text;
  if (typeof t === 'string' && w.name !== 'Category' && /^[A-Za-z ,\-]*Body Armor[A-Za-z ,\-]*$/.test(t)) f.text = replaceAll(t, 'Body Armor', 'Armors');
  _kids(w).forEach(_armors);
}
// rolled ranges in brackets like the game's Ctrl view + light blue: the first "a-b" of a line (not "Adds x-y", not per-level lines)
const _RW = /(?<![\d.(])(\d+(?:\.\d+)?)-(\d+(?:\.\d+)?)(?![\d.)])/;
function _rw_range(t) {
  if (t.startsWith('Adds ') || t.includes('per Character Level')) return t;
  return t.replace(_RW, (m, a, b) => `(${a}-${b})`);
}
function _rw_lines(w) {
  for (const ch of _kids(w).slice()) {
    if (ch.name === 'RunewordAffix') {
      let t = shown_skills(_rw_range(ch.fields.text));
      if (t.startsWith('socketed (')) t = 'S' + t.slice(1);          // game: "Socketed (5)"
      ch.fields.text = t;
      RANGE_RE.lastIndex = 0;
      if (RANGE_RE.test(t) && !PLFIX(t)) {     // coloured pieces, left-aligned around the line's centre
        const r = ch.fields.rect, pcs = [];
        place_pieces(pcs, r.x - pen_w(t) / 2, r.y, colour_pieces(t, BLUE));
        for (const q of pcs) q.name = 'RunewordAffix';
        const i = w.children.indexOf(ch); w.children.splice(i, 1, ...pcs);
      }
    } else _rw_lines(ch);
  }
}
function build_runewords() {
  const captured = {};
  finkster_missing_codes();
  finkster_run_rw(finkster_d2rmm_rw(captured), { simple: false, level: 'dis' });
  const fk = captured['global\\ui\\layouts\\helppanelhd.json'];
  if (!fk) { console.warn('Skorbis Ingame Wiki: Finkster wrote no runeword list - Runewords page not written'); return; }
  const kids = {}; for (const c of fk.children) kids[c.name] = c;
  const center = kids.CenterSection; center.fields.rect.x = 0; center.children = center.children.filter(c => c.name !== 'Title');
  const sv0 = center.children[0].fields.rect; sv0.y = -55; sv0.height = 1555;
  const items = center.children[0].children; const total = Math.max(...items.map(c => c.fields.rect.y));
  items.forEach(_fixtexts);
  items.forEach(_bigger);
  for (const c of items) if (c.name === 'Category' && c.fields.text === 'Body Armor') c.fields.text = 'Armors';
  items.forEach(_armors);
  items.forEach(_rw_lines);
  const notch = items.filter(c => c.name === 'Category').map(c => [c.fields.text, c.fields.rect.y]);
  const bar = scroll_bar(notch, total, sv0.height);
  save('skorbiswikiitrunewordshd.json', subpanel('SkorbisWikiItRunewords', [second_row('Runewords'), bar, center]));
}
