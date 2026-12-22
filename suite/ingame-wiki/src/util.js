// ---------- util.js: Python-compatible helpers (round, floor division, float printing) ----------

// Details for mod makers (page sizes, set lists, picture fall-backs): D2RMM's DEBUG log level (hidden unless DEBUG is
// ticked in its Logs tab), so a normal Install shows one summary line; plain console.log where there is no console.debug.
function wikiDebug(...a) { (typeof console.debug === 'function' ? console.debug : console.log)(...a); }

// Python round(): half to even (exact for doubles below 2^52)
function pyRound(x) {
  const f = Math.floor(x), d = x - f;
  if (d > 0.5) return f + 1;
  if (d < 0.5) return f;
  return (f % 2 === 0) ? f : f + 1;
}
// Python a // b for numbers
function floorDiv(a, b) { return Math.floor(a / b); }
// Python int(v) on a table cell as the Python item builder did it: whole number or 0
function num(v) {
  if (v === undefined || v === null) return 0;
  const s = String(v).trim();
  return /^[+-]?\d+$/.test(s) ? parseInt(s, 10) : 0;
}
// a float that Python would print as "1.0" (JS cannot tell 1 from 1.0)
function PyFloat(v) { this.v = v; }

// json.dump(obj, ensure_ascii=False, indent=N) as Python writes it (pages: indent=1, LF, no final newline)
function pyJson(obj, indent) {
  const pad = n => ' '.repeat(n * indent);
  function num2s(v) {
    if (Number.isInteger(v)) return String(v);
    return String(v);
  }
  function w(o, lvl) {
    if (o === null || o === undefined) return 'null';
    if (o instanceof PyFloat) return Number.isInteger(o.v) ? o.v + '.0' : String(o.v);
    if (typeof o === 'number') return num2s(o);
    if (typeof o === 'boolean') return o ? 'true' : 'false';
    if (typeof o === 'string') return JSON.stringify(o);
    if (Array.isArray(o)) {
      if (!o.length) return '[]';
      return '[\n' + o.map(x => pad(lvl + 1) + w(x, lvl + 1)).join(',\n') + '\n' + pad(lvl) + ']';
    }
    const ks = Object.keys(o);
    if (!ks.length) return '{}';
    return '{\n' + ks.map(k => pad(lvl + 1) + JSON.stringify(k) + ': ' + w(o[k], lvl + 1)).join(',\n') + '\n' + pad(lvl) + '}';
  }
  return w(obj, 0);
}

// ---------- tables (D2RMM.readTsv = the tables AFTER every mod above this one) ----------
// every row gets exactly the header keys, a missing cell = '' (D2RMM leaves short rows short)
function normTsv(t) {
  const headers = t.headers.slice();
  return { headers: headers, rows: t.rows.map(r => { const o = {}; for (const h of headers) { const v = r[h]; o[h] = v === undefined || v === null ? '' : String(v); } return o; }) };
}
const _TSV = {};
function tsvFile(name) {           // whole file {headers, rows}, read once, fresh copy per call (callers may change rows)
  if (!_TSV[name]) _TSV[name] = JSON.stringify(normTsv(D2RMM.readTsv('global\\excel\\' + name + '.txt')));
  return JSON.parse(_TSV[name]);
}
function tsv(name) {               // rows; a cell missing in a short row reads as '' (Python dict.get -> None -> num 0)
  return tsvFile(name).rows;
}
function get(r, k) { const v = r[k]; return v === undefined || v === null ? '' : v; }
function has(o, k) { return Object.prototype.hasOwnProperty.call(o, k); }
