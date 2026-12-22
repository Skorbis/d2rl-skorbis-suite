"""Generates buff_desc.inc for the Status HUD tooltips: what a buff gives, as the game's own skill description says it.
Usage: python gen_buff_desc.py <vanilla data/global/excel folder> <vanilla data/local/lng/strings folder> <statushud/buff_rows.inc> <out .inc>
Source: vanilla 3.4.95032 skills.txt, skilldesc.txt, states.txt, strings skills.json + item-modifiers.json.

For every player skill whose aurastate / passivestate is a Status HUD state (buff_rows.inc + the tracker's stack / form states), the effect lines of its skilldesc
(desc + dsc2 lines of type 74 "text %d" and 75 "text %d-%d") are evaluated for skill levels 1..60. Lines that need
runtime data (toht, usmc, enma, pnma, clc, ast, pst, miss, edln ...) are left out. Synergies skill('X'.blvl) are linear:
the value at level 1 with one hard point of X minus the value without gives the bonus per hard point (rows with
synergy skill ids; the plugin multiplies them by the player's hard points).
Rows: { skill id, line type (1 = one value, 2 = range), format, synergy skill ids[3], per hard point of each synergy
        (first value) per level [3][60], values a[60], values b[60] }.
"""
import csv, json, os, re, sys

excel, strings, rows_inc, out = sys.argv[1:5]

def rows(name):
    return list(csv.DictReader(open(os.path.join(excel, name), encoding='latin-1'), delimiter='\t'))

def n(v):
    try: return int(v)
    except (TypeError, ValueError): return 0

text = {}
for f in ('skills.json', 'item-modifiers.json'):
    for e in json.load(open(os.path.join(strings, f), encoding='utf-8-sig')):
        text.setdefault(e['Key'], e['enUS'])

skills = [r for r in rows('skills.txt') if r['skill']]
by_name = {r['skill'].lower(): r for r in skills}
desc = {r['skilldesc']: r for r in rows('skilldesc.txt') if r['skilldesc']}
state_id = {r['state']: i for i, r in enumerate(rows('states.txt')) if r['state']}
whitelist = {int(l.split('{')[1].split(',')[1]) for l in open(rows_inc) if l.strip().startswith('{')}
# read by tracker.cpp itself, not in buff_rows.inc: stacking buffs (StackStates) and the Druid forms (ExtraStates kind 4)
STACKS = {94, 117, 120, 122, 123, 124, 125, 126, 127}
whitelist |= STACKS | {139, 140}

def par(r, i):
    return n(r['Param%d' % i])

def lin(a, b, lvl): return a + (lvl - 1) * b
def dim(a, b, lvl): return a + (b - a) * ((110 * lvl) // (lvl + 6)) // 100

RUNTIME = re.compile(r"usmc|enm|exm|pnm|pxm|edn|edx|edln|clc|ast\d|pst\d|miss\(|m\d\w\w|mael|rng|len\b|\.ln|\.pa|skill\('[^']+'\.(?!blvl)")
# "+ skill('X'.lnAB)" = X's linear value at the player's CURRENT level of X (Lycanthropy's life bonus on the Druid forms). The table
# stores X's id + ParamA / ParamB; the plugin adds ParamA + (level - 1) * ParamB at runtime (0 while X has no level).
LEVELREF = re.compile(r"\+\s*skill\('([^']+)'\.ln(\d)(\d)\)")

def value(r, calc, lvl, active=None):
    """calc at skill level lvl; skill('X'.blvl) = 1 for X == active, else 0; skill('X'.lnAB) left out (LEVELREF).
    None if not evaluable here."""
    calc = LEVELREF.sub('', calc.strip())
    if not calc or RUNTIME.search(calc): return None
    e = re.sub(r"skill\('([^']+)'\.blvl\)", lambda m: '1' if m.group(1).lower() == active else '0', calc)
    env = {'min': min, 'max': max, 'lvl': lvl, 'toht': n(r['ToHit']) + (lvl - 1) * n(r['LevToHit'])}
    for a, b in ((1, 2), (3, 4), (5, 6), (7, 8)):
        env['ln%d%d' % (a, b)] = lin(par(r, a), par(r, b), lvl)
        env['dm%d%d' % (a, b)] = dim(par(r, a), par(r, b), lvl)
    for i in range(1, 13): env['par%d' % i] = par(r, i); env['pa%d' % i] = par(r, i)
    e = e.replace('/', '//')
    try:
        return int(eval(e, {'__builtins__': {}}, env))
    except Exception:
        return None

def cstr(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'

lines = []
for r in skills:
    states = {state_id.get(r.get(c, '')) for c in ('aurastate', 'passivestate')}
    if not (states & whitelist) or not r['skilldesc'] or not r['charclass']: continue
    d = desc.get(r['skilldesc'])
    if d is None: continue
    sid = n(r['*Id'])
    for pre in ('desc', 'dsc2'):
        for i in range(1, 7):
            kind = d.get('%sline%d' % (pre, i), '')
            if kind not in ('74', '75'): continue
            ta = d.get('%stexta%d' % (pre, i), '')
            fmt = text.get(ta, ta)
            ca, cb = d.get('%scalca%d' % (pre, i), ''), d.get('%scalcb%d' % (pre, i), '')
            if '%' not in fmt: continue
            if re.search(r'%(?!\+?d|%)', fmt.replace('%%', '')): continue   # only %d / %+d / %% (printf-safe)
            if kind == '75' and fmt.count('%d') + fmt.count('%+d') < 2: continue
            # toht on an attack skill (Frenzy, Maul, Feral Rage, charges) is the attack's own bonus, not what the state gives
            if 'toht' in ca + cb and states & STACKS: continue
            va = [value(r, ca, l) for l in range(1, 61)]
            vb = [value(r, cb, l) for l in range(1, 61)] if kind == '75' else [0] * 60
            if any(v is None for v in va + vb) or not any(va): continue
            refs = list(dict.fromkeys(m.lower() for m in re.findall(r"skill\('([^']+)'\.blvl\)", ca + ' ' + cb)))
            # bonus per hard point of each synergy skill, per skill level (Cyclone Armor's is a % of the base value)
            syn = []
            for ref in refs[:3]:
                if ref not in by_name: continue
                pa = [value(r, ca, l, ref) - va[l - 1] for l in range(1, 61)]
                if any(v != 0 for v in pa): syn.append((n(by_name[ref]['*Id']), pa))
            while len(syn) < 3: syn.append((0, [0] * 60))
            lref = (0, 0, 0)   # skill id, base, per level of "+ skill('X'.lnAB)" in the first value
            m = LEVELREF.search(ca)
            if m and m.group(1).lower() in by_name:
                x = by_name[m.group(1).lower()]
                lref = (n(x['*Id']), par(x, int(m.group(2))), par(x, int(m.group(3))))
            lines.append('\t{ %d, %d, %s, { %s }, { { %s } }, { %s }, { %s }, { %d, %d, %d } },  // %s' % (
                sid, 1 if kind == '74' else 2, cstr(fmt), ', '.join(str(s[0]) for s in syn),
                ' }, { '.join(', '.join(map(str, s[1])) for s in syn),
                ', '.join(map(str, va)), ', '.join(map(str, vb)), *lref, r['skill']))

open(out, 'w', encoding='utf-8').write(
    '// Generated by suite/ui-bundle/tools/gen_buff_desc.py from vanilla 3.4.95032 skills.txt, skilldesc.txt, states.txt, skills.json,\n'
    '// item-modifiers.json: the effect lines (skilldesc types 74/75) of every Status HUD skill, values at skill levels 1..60.\n'
    + '\n'.join(lines) + '\n')
print(len(lines), 'lines')
