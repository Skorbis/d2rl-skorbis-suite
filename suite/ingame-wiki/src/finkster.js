// ---------- finkster.js: Finkster's "Runewords Info UI Panel for D2RMM" 2.3 script, run for its affix formatter ----------
// (Nexus 417, "modification allowed without permission", credited in CREDITS). The script is embedded UNCHANGED by
// tools/make_modjs.py at the marker below and runs inside finkster_run() with a D2RMM stand-in that only reads:
// its writes (helppanelhd.json, properties.txt tooltips, runes.txt order, copyFile "hd") must NOT reach the real output.
// Plain run (the Runewords page patches are applied only in finkster_run_rw).
function finkster_d2rmm() {
  return {
    getVersion: () => D2RMM.getVersion(),
    copyFile: () => {},
    writeJson: () => {}, writeTsv: () => {}, writeTxt: () => {},
    readJson: f => JSON.parse(JSON.stringify(D2RMM.readJson(f))),
    readTsv: f => normTsv(D2RMM.readTsv(f)),
    readTxt: f => D2RMM.readTxt(f),
    error: e => D2RMM.error(e),
  };
}
function finkster_run(D2RMM, config) {
/*@@FINKSTER_MOD_JS@@*/
  return { skillFile: skillFile, propFile: propFile, formatAffixes: formatAffixes };
}

// ---- Runewords page: Finkster's PATCHED run ----
// make_modjs.py puts a second copy of the script at the marker below with the shim's three patches:
//   slot loops 1..7 -> 1..16 (room for expanded property groups), "dmg/lvl" after "dmg-max" and "extra-mag" after "extra-pois"
//   in the priority list (Finkster prints only listed codes). runes.txt is read with PickMode 0 groups expanded (expandAllGroups).
// The page is built from what the script writes into helppanelhd.json (captured here, never written to the output).
function expandAllGroups(t) {
  // a propertygroups.txt row with PickMode 0 gives ALL its properties (3.4 Eternity "eternity-update"): the group slot is
  // emptied and its properties go into slots T1Code8+
  const G = {}; for (const r of tsv('propertygroups')) if (r.code && r.PickMode === '0') G[r.code] = r;
  t.rows.forEach(r => {
    let next = 8;
    for (let i = 1; i <= 7; i++) {
      const g = G[r['T1Code' + i]]; if (!g) continue;
      r['T1Code' + i] = ''; r['T1Param' + i] = ''; r['T1Min' + i] = ''; r['T1Max' + i] = '';
      for (let j = 1; j <= 8; j++) {
        const c = g['Prop' + j]; if (!c) continue;
        r['T1Code' + next] = c; r['T1Param' + next] = g['ParMin' + j] || ''; r['T1Min' + next] = g['ModMin' + j] || ''; r['T1Max' + next] = g['ModMax' + j] || ''; next++;
      }
    }
    for (let k = next; k <= 16; k++) for (const p of ['T1Code', 'T1Param', 'T1Min', 'T1Max']) r[p + k] = r[p + k] || '';
  });
  return t;
}
function finkster_d2rmm_rw(captured) {
  const d = finkster_d2rmm();
  d.readTsv = f => { const t = normTsv(D2RMM.readTsv(f)); return /(^|[\\\/])runes\.txt$/i.test(f) ? expandAllGroups(t) : t; };
  d.writeJson = (f, data) => { captured[f] = JSON.parse(JSON.stringify(data)); };
  return d;
}
function finkster_run_rw(D2RMM, config) {
/*@@FINKSTER_MOD_JS_RW@@*/
}
// codes Finkster's priority list lacks are dropped from the runeword lines without a message: say so in the D2RMM log
function finkster_missing_codes() {
  const known = new Set(FINKSTER_RW_PRIORITY);
  const miss = {};
  for (const r of tsvFile('runes').rows) {
    if (r.complete !== '1') continue;
    const t = expandAllGroups({ rows: [r] }).rows[0];
    for (let i = 1; i <= 16; i++) { const c = t['T1Code' + i]; if (c && c !== 'ethereal' && !known.has(c)) (miss[c] = miss[c] || []).push(t['*Rune Name']); }
  }
  for (const c of Object.keys(miss)) console.warn('Skorbis Ingame Wiki: the Runewords page cannot show property code ' + c + ' (' + miss[c].join(', ') + ')');
}
