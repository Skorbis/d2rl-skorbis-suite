// ---------- pages_misc.js: Miscellaneous (Runes, Gems, Materials, Potions, Quests) ----------
// Misc pages (Socketables, Materials, Potions, Quests). Hand-written texts: data/misc_texts.json
// (written by hand). Uses the shared helpers of pages_uniques.js (init_items must have run).

function text_w(t) {
  // estimated width at 30 pt (measured in game): capitals 31, other letters 25.5, digits 26.5, space 24, ( ) 17, - 18, : 12
  let w = 0;
  for (const ch of t) {
    const alpha = ch.toLowerCase() !== ch.toUpperCase();
    w += (alpha && ch === ch.toUpperCase()) ? 31 : alpha ? 25.5 : /[0-9]/.test(ch) ? 26.5 : ch === ' ' ? 24 : '()[]'.includes(ch) ? 17 : ch === '-' ? 18 : ':.,'.includes(ch) ? 12 : 25;
  }
  return w;
}
function list_page(sections, title, second, tabs, third) {
  // generic one-column page: sections = [[title, [[picture, [w,h], lines]]]], lines = [text, colour] / [[label,value],'SPLIT'|'HANG']
  const items = []; let y = 40; const notch = [];
  // option B (Skorbis): all labels right-aligned in ONE column, just left of the widest blue line on this page
  let widest = 0;
  for (const [, es] of sections) for (const [, , ls] of es) for (const [t, c] of ls) {
    if (c === 'HANG') widest = Math.max(widest, text_w(t[1]));
    else if (c === BLUE || c === GREY) widest = Math.max(widest, text_w(t));
  }
  const label_right = pyRound(CX - widest / 2 - 30);
  _tb(items, 0, y, title, GOLD, XL); y += 100;
  for (const [sect, entries] of sections) {
    if (!entries.length) continue;
    notch.push([sect, y]); _tb(items, 0, y, sect, GOLD, XL); y += 100;
    for (const [pic, [iw, ih], lines] of entries) {
      const g = GRID[iw + ',' + ih] || [126, 123], gw = g[0], gh = g[1];
      _img(items, CX - floorDiv(gw, 2), y, `PANEL\\SkorbisWiki\\grid_${iw}x${ih}`);
      if (pic) _img(items, CX - floorDiv(gw, 2) + 16, y + 16, pic);
      const ly = y + gh + 40;
      lines.forEach(([t, c], j) => {
        const yy = ly + j * LH;
        if (c === 'SPLIT') split_widgets(items, 0, yy, t[0], t[1]);
        else if (c === 'HANG') {      // value centred (blue), label right-aligned in the page's label column (white)
          _tb(items, 0, yy, t[1], t[2] || BLUE, TXT);       // t[2] = GREY for an unknown property code
          items.push({ type: 'TextBoxWidget', name: `T${items.length}`, fields: { rect: { x: label_right - 700, y: yy, width: 700 }, text: t[0],
            style: { fontColor: WHITE, pointSize: TXT, alignment: { v: 'center', h: 'right' } } } });
        } else _tb(items, 0, yy, t, c, TXT);
      });
      y = ly + lines.length * LH + 80;
    }
    y += 60;
  }
  return [second_row(second), third_row(tabs, third)].concat(finish_page(items, notch, y - 60, title));
}

function gem_picture(name) {
  const n = replaceAll(replaceAll(replaceAll(name.toLowerCase(), ' rune', '_rune'), 'sapphire', 'saphire'), ' ', '_');
  return n.endsWith('_rune') ? `items/misc/rune/${n}` : `items/misc/gem/${n}`;
}
function mrowGet(c, k) { return has(MROWS, c) ? get(MROWS[c], k) : ''; }
function socket_lines(g) {
  const lr = num(mrowGet(g.code, 'levelreq'));
  const lines = [[nameOf(g.code, g.name), GOLD]].concat(lr ? [[`Required Level: ${lr}`, WHITE]] : []);   // Hel has 0 -> hidden like the game
  for (const [label, key] of [['Weapons:', 'weapon'], ['Helmets, Armors:', 'helm'], ['Shields:', 'shield']]) {
    g[key].forEach((a, k) => {
      const unk = a.startsWith(UNKNOWN_MARK), s = unk ? a.slice(UNKNOWN_MARK.length) : a;
      lines.push(k === 0 ? (unk ? [[label, s, GREY], 'HANG'] : [[label, s], 'HANG']) : [s, unk ? GREY : BLUE]);
    });
  }
  return lines;
}
const KTABS = [['Runes', 'SkorbisWikiItMiscRunes'], ['Gems', 'SkorbisWikiItMiscGems'], ['Materials', 'SkorbisWikiItMiscMaterials'],
  ['Potions', 'SkorbisWikiItMiscPotions'], ['Quests', 'SkorbisWikiItMiscQuests']];
function pot_lines(c) {
  const r = MROWS[c], a = num(r.calc1), b = num(r.calc2), sec = floorDiv(num(r.len), 25), t = get(r, 'type');
  if (t === 'hpot') return [`Heals ${a} Life Over ${sec} Seconds`];
  if (t === 'mpot') return [`Restores ${a} Mana Over ${sec} Seconds`];
  if (t === 'rpot') return [`Heals ${a}% Life and Mana`];
  if (t === 'apot') return [`+${a}% Poison Resist`, `+${b}% to Maximum Poison Resist`, `for ${sec} Seconds, cures poison`, `Each potion drunk adds ${sec} Seconds (the values do not stack)`];
  if (t === 'wpot') return [`+${a}% Cold Resist`, `+${b}% to Maximum Cold Resist`, `for ${sec} Seconds, cures freezing`, `Each potion drunk adds ${sec} Seconds (the values do not stack)`];
  if (t === 'spot') return [`Unlimited Stamina for ${sec} Seconds`];
  return [];
}
function build_misc() {
  const T = DATA_misc_texts, MP = T.materials_path;
  const save_list = (file, panel, sections, title, tab) => save(file, subpanel(panel, list_page(sections, title, 'Miscellaneous', KTABS, tab)));
  // Runes + Gems (gems.txt via the affix export)
  const GEMS = (AFXS.gems || []).filter(g => has(MROWS, g.code));
  const RUNES = GEMS.filter(g => g.code.startsWith('r') && /^\d+$/.test(g.code.slice(1)));
  const GEMSONLY = GEMS.filter(g => !RUNES.includes(g));
  const entry = g => [gem_picture(g.name), [1, 1], socket_lines(g)];
  const rsec = [['Low Runes', 1, 11], ['Mid Runes', 12, 22], ['High Runes', 23, 33]].map(([t, a, b]) =>
    [t, RUNES.filter(g => { const n = parseInt(g.code.slice(1), 10); return a <= n && n <= b; }).map(entry)]);
  const lastWord = s => { const w = s.split(/\s+/).filter(x => x); return w[w.length - 1]; };
  const gtypes = []; for (const g of GEMSONLY) { const t = lastWord(g.name); if (!gtypes.includes(t)) gtypes.push(t); }
  const plural = { Ruby: 'Rubies', Topaz: 'Topazes' };
  const gsec = gtypes.map(t => [has(plural, t) ? plural[t] : t + 's', GEMSONLY.filter(g => lastWord(g.name) === t).map(entry)]);
  save_list('skorbiswikiitmiscruneshd.json', 'SkorbisWikiItMiscRunes', rsec, 'Runes', 'Runes');
  save_list('skorbiswikiitmiscgemshd.json', 'SkorbisWikiItMiscGems', gsec, 'Gems', 'Gems');
  // Materials: keys, organs, essences, statues, shards (hand-written)
  const mname = c => nameOf(c, has(MROWS, c) ? MROWS[c].name : c);
  const ksec = T.materials.map(([t, es]) => [t, es.filter(([c]) => has(MROWS, c)).map(([c, p, ls]) =>
    [MP + p, [num(MROWS[c].invwidth) || 1, num(MROWS[c].invheight) || 1], [[mname(c), GOLD]].concat(ls.map(l => [l, WHITE]))])]);
  save_list('skorbiswikiitmiscmaterialshd.json', 'SkorbisWikiItMiscMaterials', ksec, 'Materials', 'Materials');
  // Potions: effects from misc.txt, like the game tooltip
  const psec = T.potion_sections.map(([t, cs]) => [t, cs.filter(c => has(MROWS, c)).map(c =>
    [MP + 'potion/' + T.potion_pictures[c], [1, 1], [[mname(c), GOLD]].concat(pot_lines(c).map(l => [l, BLUE]))])]);
  save_list('skorbiswikiitmiscpotionshd.json', 'SkorbisWikiItMiscPotions', psec, 'Potions', 'Potions');
  // Quests (hand-written, by act)
  const qrow = c => has(MROWS, c) ? MROWS[c] : has(WROWS, c) ? WROWS[c] : null;
  const qsec = T.quests.map(([t, es]) => [t, es.filter(([c]) => qrow(c)).map(([c, p, ls]) =>
    ['items/' + p, [num(qrow(c).invwidth) || 1, num(qrow(c).invheight) || 1], [[nameOf(c, qrow(c).name), GOLD]].concat(ls.map(l => [l, WHITE]))])]);
  save_list('skorbiswikiitmiscquestshd.json', 'SkorbisWikiItMiscQuests', qsec, 'Quest Items', 'Quests');
}
