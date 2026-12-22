// ---------- pages_sets.js: Sets (Common / Uncommon / Class Sets) ----------
// Sets pages (PD2 wiki "All Set Items" grouping, Arreat Summit class note).
// Uses the shared helpers of pages_uniques.js (init_items must have run).

function sets_page(sets, title, tabs, third) {
  const items = []; let y = 40; const notch = [];
  _tb(items, 0, y, title, GOLD, XL); y += 100;
  for (const [st, us] of sets) {          // one section per set: items in slot order, then the set bonuses
    const sect = nameOf(st.name, st.name); notch.push([sect, y]); _tb(items, 0, y, sect, GOLD, XL); y += 70;
    if (has(CLASSNAME, get(st, 'uiclass'))) { _tb(items, 0, y, `${CLASSNAME[st.uiclass]} Set`, GREY, TXT); y += 60; }
    y += 30;
    for (const u of us) {
      const b = baseRow(u.code);
      const gh = item_picture(items, u, b, y);
      const eth = ETHEREAL.has(u.name);
      const lines = [[nameOf(u.name, u.name), GREEN], [pyStrip(nameOf(u.code, b.name)), GREEN]].concat(base_lines(u, b, eth));
      for (const a of u.affix) affix_lines(lines, a, BLUE);
      lines.push(...group_lines(u));
      for (const pp of u.partial || []) for (const t of pp.text) affix_lines(lines, `${t} (${pp.n} Items)`, GREEN);
      if (eth) lines.push(['Ethereal (Cannot be Repaired)', BLUE]);
      const ly = y + gh + 40;
      draw_lines(items, ly, lines);
      y = ly + lines.length * LH + 80;
    }
    const bl = [['Set Bonuses', GOLD]];
    for (const pp of st.partial || []) for (const t of pp.text) affix_lines(bl, `${t} (${pp.n} Items)`, GOLD);
    if (st.full && st.full.length) {
      bl.push(['Full Set:', GOLD]);
      for (const t of st.full) affix_lines(bl, t, GOLD);
    }
    bl.forEach(([t, c], j) => _tb(items, 0, y + j * LH, t, c, j === 0 ? LG : TXT));
    y += bl.length * LH + 80;
    y += 100;
  }
  return [second_row('Sets'), third_row(tabs, third)].concat(finish_page(items, notch, y - 60, title));
}

const SLOT = [['helm', 'circ', 'phlm', 'pelt'], ['tors'], ['boot'], ['belt'], ['glov'], ['shie', 'head', 'ashd', 'grim'], null, ['amul'], ['ring']];
function slot(u) {
  const t = utype(u);
  for (let i = 0; i < SLOT.length; i++) if (SLOT[i] && SLOT[i].includes(t)) return i;
  return has(WROWS, u.code) ? 6 : 9;
}
function build_sets() {
  const SETINFO = {}; for (const x of AFXS.sets_info) SETINFO[x.name] = x;
  const SETS = new Map();
  for (const it of AFXS.sets) { if (!SETS.has(it.set)) SETS.set(it.set, []); SETS.get(it.set).push(it); }
  const SROW = {}; tsv('setitems').forEach((r, i) => { SROW[r.index] = i; });
  const set_class = its => its.some(u => { const it = itypes()[utype(u)]; return has(CLASSNAME, it ? get(it, 'Class') : ''); });
  const set_group = (sn, its) => {
    if (set_class(its)) return 'Class Sets';
    if ((has(SETINFO, sn) && SETINFO[sn].version === '0') || Math.max(...its.map(u => num(u.lvlreq))) <= 20) return 'Common Sets';
    return 'Uncommon Sets';
  };
  const STABS = ['Common Sets', 'Uncommon Sets', 'Class Sets'].map(t => [t, 'SkorbisWikiItSets' + t.split(' ')[0]]);
  for (const [label, panel] of STABS) {
    let ss = [];
    for (const [sn, its] of SETS) if (set_group(sn, its) === label)
      ss.push([has(SETINFO, sn) ? SETINFO[sn] : { name: sn }, pySorted(its, u => [slot(u), has(SROW, u.name) ? SROW[u.name] : 0])]);
    const sname = x => nameOf(x[0].name, x[0].name);
    if (label === 'Class Sets') ss = pySorted(ss, x => [sname(x)]);
    else ss = pySorted(ss, x => [Math.min(...x[1].map(u => num(u.lvlreq))), sname(x)]);
    wikiDebug('Skorbis Ingame Wiki:', label, ss.map(sname).join(', '));
    save(panel.toLowerCase() + 'hd.json', subpanel(panel, sets_page(ss, label, STABS, label)));
  }
}
