// Skorbis Ingame Wiki data mod - when is there a Wiki button with a controller? Takes padPlugin() out of the GENERATED d2rmm/mod.js and asks it with
// every kind of Skorbis UI Bundle in D2RMM's list.
//
//   set ELECTRON_RUN_AS_NODE=1
//   "<D2RMM>\D2RMM Custom.exe" tools\test_pad_button.js [yes=<mod.json of a UI Bundle> | no=<mod.json> ...]
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');
const code = fs.readFileSync(path.join(__dirname, '..', 'd2rmm', 'mod.js'), 'utf8').replace(/\r\n/g, '\n');
const found = code.match(/function padPlugin\(\) \{\n[\s\S]*?\n\}/g) || [];
if (found.length !== 1) { console.log('BAD  padPlugin found', found.length, 'times'); process.exit(1); }
const ask = (D2RMM) => vm.runInNewContext('(' + found[0] + ')()', { D2RMM });
let bad = 0;
const check = (what, got, want) => { if (got !== want) bad++; console.log(got === want ? 'ok  ' : 'BAD ', what + ':', want ? 'button' : 'no button', got === want ? '' : '- but it says ' + got); };

// as D2RMM Custom does it: the defaults of mod.json, and over them what the player had, also options this version does not know
const options = (mod) => Object.fromEntries((mod.config || []).filter((c) => c.id).map((c) => [c.id, c.defaultValue]));
const inList = (version, config) => ({ getModList: () => [{ id: 'a', name: 'Another mod', version: '1.0.0', installed: true, config: { chronicleTab: true } },
  { id: 'SkorbisUIBundle', name: 'Skorbis UI Bundle', version, installed: false, config }] });
const old = { stashGrid: true }, now = { stashGrid: true, chronicleTab: true };

check('no UI Bundle in the list', ask({ getModList: () => [{ id: 'a', name: 'Another mod', version: '1.0.0', installed: true, config: now }] }), false);
check('empty list', ask({ getModList: () => [] }), false);
check('a D2RMM without a list', ask({}), false);
for (const v of ['0.11.0', '0.15.1', '0.16.0', '0.16.3']) check('UI ' + v + ' of the old count', ask(inList(v, old)), false);
check('UI 0.15.1 after a way back from a newer one (its options are still there)', ask(inList('0.15.1', now)), false);
for (const v of ['0.17.0', '0.17.1', '0.17.2', '0.17.3']) check('UI ' + v + ' of the old count', ask(inList(v, old)), true);
check('UI 0.17.4-dev.33 of the old count', ask(inList('0.17.4-dev.33', now)), true);
for (const v of ['0.11.0-dev.1', '0.11.0', '0.11.7', '0.12.0', '0.15.0', '0.15.10', '0.15.11', '0.16.0', '1.0.0', '1.11.0']) check('UI ' + v + ' of the new count', ask(inList(v, now)), true);
check('UI 0.11.0 with the Chronicle tab switched off', ask(inList('0.11.0', { chronicleTab: false })), true);
check('UI without a version and options', ask(inList(undefined, undefined)), false);

const here = JSON.parse(fs.readFileSync(path.join(__dirname, '..', '..', 'ui-bundle', 'd2rmm', 'mod.json'), 'utf8'));
check('the UI Bundle of this repo (' + here.version + ')', ask(inList(here.version, options(here))), true);
for (const a of process.argv.slice(2)) {
  const [, want, file] = /^(yes|no)=(.*)$/.exec(a) || [];
  if (!want) { check('what is ' + a + '?', null, true); continue; }
  const mod = JSON.parse(fs.readFileSync(file, 'utf8').replace(/^\uFEFF/, ''));
  check(file + ' (' + mod.version + ')', ask(inList(mod.version, options(mod))), want === 'yes');
}
console.log(bad ? bad + ' BAD' : 'all fine');
process.exit(bad ? 1 : 0);
