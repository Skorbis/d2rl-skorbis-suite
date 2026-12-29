// Skorbis Ingame Wiki data mod - offline D2RMM stand-in: runs the GENERATED d2rmm/mod.js against a
// tables folder and writes what the mod writes into an output folder. Optional byte compare against reference pages.
//
//   set ELECTRON_RUN_AS_NODE=1
//   "<D2RMM>\D2RMM Custom.exe" tools\run_offline.js <tables> <out> [--ref <layouts folder>] [--affixes-ref <items_affixes.json>]
//
// <tables> = a folder that holds data\global\excel\... (e.g. a CASC extract of the game tables) or the files flat.
// Semantics copied from D2RMM Custom 3.4: readTsv = parseTsv (CRLF -> LF, split on \n and \t, empty lines skipped, short rows
// stay short), writeTxt = the string as UTF-8 bytes. Reads see earlier writes of the same file (like D2RMM).
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');

const args = process.argv.slice(2);
const opt = k => { const i = args.indexOf(k); if (i < 0) return null; const v = args[i + 1]; args.splice(i, 2); return v; };
const REF = opt('--ref'), AFX_REF = opt('--affixes-ref'), AFX_OUT = opt('--affixes-out');
const PRE = [];                  // --pre <other mod.js> (repeatable): runs first, like a mod ABOVE the Wiki in the D2RMM list
for (let p; (p = opt('--pre'));) PRE.push(p);
const [TABLES, OUT] = args;
if (!TABLES || !OUT) { console.error('usage: run_offline.js <tables> <out> [--ref dir] [--affixes-ref json] [--affixes-out json]'); process.exit(2); }
const MODDIR = path.join(__dirname, '..', 'd2rmm');
const DATA = fs.existsSync(path.join(TABLES, 'data')) ? path.join(TABLES, 'data') : TABLES;

const norm = f => f.replace(/\\/g, '/').replace(/^\/+/, '');
function locate(f) {
  const p = path.join(DATA, norm(f));
  if (fs.existsSync(p)) return p;
  const flat = path.join(TABLES, path.basename(norm(f)));       // flat tables folder (tables\weapons.txt)
  if (fs.existsSync(flat)) return flat;
  return null;
}
const written = new Map();       // norm path -> string
function readText(f) {
  const k = norm(f).toLowerCase();
  if (written.has(k)) return written.get(k);
  const p = locate(f); if (!p) throw new Error('Failed to read file "' + f + '"');
  return fs.readFileSync(p, 'utf8');
}
function parseTsv(e) {               // D2RMM Custom 3.4 parseTsv (after CRLF -> LF)
  const [t, ...a] = e.split('\n'), r = t.split('\t');
  return { headers: r, rows: a.map(l => l === '' ? null : l.split('\t').reduce((o, v, i) => (o[r[i]] = v, o), {})).filter(x => x) };
}
function encodeTsv(d) { return [d.headers.join('\t'), ...d.rows.map(r => d.headers.map(h => r[h] ?? '').join('\t')), ''].join('\n'); }
function lenient(t) {
  t = t.replace(/^\uFEFF/, ''); let o = '', i = 0, s = false;
  while (i < t.length) { const c = t[i];
    if (s) { o += c; if (c === '\\') { o += t[i + 1]; i += 2; continue; } if (c === '"') s = false; i++; continue; }
    if (c === '"') { s = true; o += c; i++; continue; }
    if (c === '/' && t[i + 1] === '/') { while (i < t.length && t[i] !== '\n') i++; continue; }
    if (c === '/' && t[i + 1] === '*') { i = t.indexOf('*/', i) + 2; continue; }
    o += c; i++; }
  return JSON.parse(o.replace(/,(\s*[}\]])/g, '$1'));
}
const log = { warn: 0, error: 0 };
function uiBundle() {
  const mod = JSON.parse(fs.readFileSync(path.join(MODDIR, '..', '..', 'ui-bundle', 'd2rmm', 'mod.json'), 'utf8'));
  return { id: 'SkorbisUIBundle', name: mod.name, version: mod.version, installed: false, config: Object.fromEntries((mod.config || []).filter(c => c.id).map(c => [c.id, c.defaultValue])) };
}
const D2RMM = {
  getVersion: () => 1.8,
  getFullVersion: () => [1, 8, 0],
  getModList: () => (process.env.WIKI_NO_UI ? [] : [uiBundle()]),   // the UI Bundle of this repo; WIKI_NO_UI=1 = without it
  readTsv: f => parseTsv(readText(f).replace(/^\uFEFF/, '').replace(/\r\n/g, '\n')),
  writeTsv: (f, d) => { written.set(norm(f).toLowerCase(), encodeTsv(d)); },
  readJson: f => lenient(readText(f)),
  writeJson: (f, d) => { written.set(norm(f).toLowerCase(), JSON.stringify(d, null, 2)); jsonFiles.set(norm(f), JSON.stringify(d, null, 2)); },
  readTxt: f => readText(f),
  writeTxt: (f, d) => { written.set(norm(f).toLowerCase(), String(d)); outFiles.set(norm(f), String(d)); },
  copyFile: (f) => { if (!fs.existsSync(path.join(MODDIR, f.replace(/\\/g, '/')))) con.warn('copyFile: missing in the mod folder: ' + f); },
  error: e => { log.error++; throw (e instanceof Error ? e : new Error(e)); },
};
const outFiles = new Map();      // writeTxt files go to <out> (the pages, compared with --ref); writeTsv stays in memory
const jsonFiles = new Map();     // writeJson files (pause menus) go to <out>/json/ to look at, not compared
const modjson = JSON.parse(fs.readFileSync(path.join(MODDIR, 'mod.json'), 'utf8'));
const config = {}; for (const c of modjson.config || []) if (c.id) config[c.id] = c.defaultValue;
const con = { log: (...a) => console.log(...a), warn: (...a) => { log.warn++; console.log('WARN', ...a); }, error: (...a) => { log.error++; console.log('ERROR', ...a); }, debug: () => {} };
const WIKI_DEBUG = {};
for (const p of PRE) {
  vm.runInNewContext(fs.readFileSync(p, 'utf8'), { D2RMM, config: {}, console: con }, { filename: p });
  console.log('pre mod ran:', p);
}
const code = fs.readFileSync(path.join(MODDIR, 'mod.js'), 'utf8');
const t0 = Date.now();
vm.runInNewContext(code, { D2RMM, config, console: con, WIKI_DEBUG }, { filename: 'mod.js' });
console.log('mod.js ran in', Date.now() - t0, 'ms; warnings', log.warn, 'errors', log.error);

fs.mkdirSync(OUT, { recursive: true });
let same = 0, diff = 0;
for (const [f, d] of outFiles) {
  const p = path.join(OUT, f); fs.mkdirSync(path.dirname(p), { recursive: true });
  fs.writeFileSync(p, Buffer.from(d, 'utf-8'));
  if (REF && !/[\\/]controller[\\/]/i.test(f)) {
    const r = path.join(REF, path.basename(f));
    if (!fs.existsSync(r)) { console.log('NO REF  ', path.basename(f)); diff++; continue; }
    const a = fs.readFileSync(r), b = Buffer.from(d, 'utf-8');
    if (a.equals(b)) { same++; console.log('SAME    ', path.basename(f)); }
    else {
      diff++; let i = 0; while (i < a.length && i < b.length && a[i] === b[i]) i++;
      const line = a.slice(0, i).toString('utf8').split('\n').length;
      console.log('DIFF    ', path.basename(f), 'first difference at byte', i, 'line', line, 'ref', a.length, 'bytes, ours', b.length);
    }
  }
}
for (const [f, d] of jsonFiles) { const p = path.join(OUT, 'json', f); fs.mkdirSync(path.dirname(p), { recursive: true }); fs.writeFileSync(p, d); }
if (REF) console.log('compare:', same, 'byte-identical,', diff, 'different');
if (AFX_OUT && WIKI_DEBUG.affixes) fs.writeFileSync(AFX_OUT, JSON.stringify(WIKI_DEBUG.affixes));
if (AFX_REF) {
  const ref = JSON.parse(fs.readFileSync(AFX_REF, 'utf8')), ours = JSON.parse(JSON.stringify(WIKI_DEBUG.affixes || null));
  const ks = Object.keys(ref); let bad = 0;
  for (const k of ks) {
    const a = JSON.stringify(ref[k]), b = JSON.stringify(ours && ours[k]);
    if (a === b) console.log('affixes', k.padEnd(10), 'SAME (' + ref[k].length + ')');
    else { bad++; let i = 0; while (i < a.length && a[i] === b[i]) i++; console.log('affixes', k.padEnd(10), 'DIFF at char', i, ':', a.slice(Math.max(0, i - 80), i + 80), '\n   ours:', (b || '').slice(Math.max(0, i - 80), i + 80)); }
  }
  console.log('affixes compare:', ks.length - bad, 'of', ks.length, 'equal');
}
process.exitCode = diff ? 1 : 0;
