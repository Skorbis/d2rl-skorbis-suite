"""Skorbis UI Bundle - the item list of the Chronicle tab (plugin/src/chronicle_items.inc).

    python gen_chronicle_items.py <tables> <data> <out .inc> [<mod.js of the data mod>]

  <tables> = folder with uniqueitems.txt, setitems.txt, sets.txt, runes.txt, itemtypes.txt, weapons.txt, armor.txt, misc.txt (the real 3.4 tables)
  <data>   = an extracted 3.4 game data folder (hd/items/*.json, hd/global/ui/items/*.sprite, local/lng/strings/item-names.json + item-runes.json)

The list is the game's own rule: every unique and set item whose "disableChronicle" is empty and that has a base item. Left out:
the quest items in uniqueitems.txt (Horadric Staff, Khalim's Will ...). id = "*ID" = the row the loader reports for an item.
Runewords: every row of runes.txt with complete = 1; recognised by the string id of their name (key "Runeword..").
Order = the place of every item in the tab, grouped like the Skorbis Ingame Wiki: uniques by category, type, kind of base, level; sets by
Common / Uncommon / Class, set (level, name; Class: name), body slot; runewords by name.

With <mod.js>: also its line "const CHRONICLE_COLOURS" = the items whose picture the game colours (invtransform of the item, InvTrans of its base; a base
with InvTrans 0 is never coloured): colour -> part of the picture that takes it -> ids. Part = the number InvTrans or, when the game names the
picture itself (SpriteColoringHelper in globaldatahd.json, "colorRangeOverride" and "colorTransformOverride"), the picture.
"""
import csv, json, os, re, sys

tables, data, out = sys.argv[1:4]
modjs = sys.argv[4] if len(sys.argv) > 4 else None
def rd(name):
    with open(os.path.join(tables, name + '.txt'), encoding='cp1252', newline='') as f:
        return list(csv.DictReader(f, delimiter='\t', quoting=csv.QUOTE_NONE))
def js(name):
    o = {}
    for e in json.load(open(os.path.join(data, 'hd', 'items', name + '.json'), encoding='utf-8-sig')): o.update(e)
    return o

base = {}
for t in ('weapons', 'armor', 'misc'):
    for r in rd(t):
        if r.get('code'): base[r['code']] = (t, r)
names = {r['Key']: r['enUS'] for f in ('item-names', 'item-runes') for r in json.load(open(os.path.join(data, 'local', 'lng', 'strings', f + '.json'), encoding='utf-8-sig'))}
assets = {'code': js('items'), 'u': js('uniques'), 's': js('sets')}
root = os.path.join(data, 'hd', 'global', 'ui', 'items')
files = {os.path.relpath(os.path.join(d, f), root).replace('\\', '/')[:-7] for d, _, fs in os.walk(root) for f in fs if f.endswith('.sprite') and not f.endswith('.lowend.sprite')}

def resolve(asset):
    if asset.startswith('../'): return asset[3:] if asset[3:] in files else None
    return next((top + '/' + asset for top in ('misc', 'armor', 'weapon') if top + '/' + asset in files), None)
def keys(n):   # "KhalimFlail" -> khalim_flail, "McAuley's Taboo" -> mc_auleys_taboo / mcauleys_taboo
    a = re.sub(r'(?<=[a-z])(?=[A-Z0-9])', '_', n)
    return [re.sub(r'[^a-z0-9_]', '', s.lower().replace(' ', '_').replace('-', '_')) for s in (n, a)]
def picture(kind, r, code):
    asset = next((assets[kind][k]['normal'] for k in keys(r['index']) if k in assets[kind]), None)
    p = resolve(asset) if asset else None
    if p is None: p = resolve(assets['code'][code]['asset'])
    if p is None: sys.exit('no picture for ' + r['index'])
    return p

# the Wiki's types: category -> [(type, itemtypes codes)] (chronicle_logic.h has the button texts in the same order)
UNIQUE = [
    [('Axes', ['axe']), ('Maces', ['club', 'mace', 'hamm']), ('Swords', ['swor']), ('Daggers', ['knif']), ('Throwing', ['tkni', 'taxe', 'jave']), ('Spears', ['spea']),
     ('Polearms', ['pole']), ('Bows', ['bow']), ('Crossbows', ['xbow']), ('Scepters', ['scep']), ('Staves', ['staf']), ('Wands', ['wand']),
     ('Class', ['abow', 'aspe', 'ajav', 'h2h', 'h2h2', 'orb'])],
    [('Helmets', ['helm', 'circ', 'phlm', 'pelt']), ('Armors', ['tors']), ('Shields', ['shie', 'head', 'ashd', 'grim']), ('Gloves', ['glov']), ('Boots', ['boot']), ('Belts', ['belt'])],
    [('Amulets', ['amul']), ('Rings', ['ring']), ('Charms & Jewels', ['scha', 'mcha', 'lcha', 'jewl', 'cjwl'])]]
SLOT = [['helm', 'circ', 'phlm', 'pelt'], ['tors'], ['boot'], ['belt'], ['glov'], ['shie', 'head', 'ashd', 'grim'], None, ['amul'], ['ring']]
FACET = {'dmg-ltng': 'Lightning', 'dmg-cold': 'Cold', 'dmg-fire': 'Fire', 'dmg-pois': 'Poison'}
# runewords: item type -> category (0 Weapons, 1 Helmets, 2 Armors, 3 Shields)
RUNEWORD = {'tors': 2, 'helm': 1, 'shld': 3, 'pala': 3, 'ashd': 3, 'head': 3, 'grim': 3, **{t: 0 for t in ('axe', 'scep', 'hamm', 'mace', 'club', 'swor', 'pole', 'spea', 'staf',
            'wand', 'miss', 'mele', 'weap', 'h2h', 'knif')}}
clean = lambda s: re.sub(r'ÿc.', '', s).strip()
types = {r['Code']: r for r in rd('itemtypes') if r.get('Code')}
sets = {r['index']: r for r in rd('sets')}
members = {}
for r in rd('setitems'):
    if r['set'] and r['item'] and r['disableChronicle'] in ('', '0'): members.setdefault(r['set'], []).append(r)
def set_order(s):   # as the Wiki sorts them
    its = members[s]; lv = [int(r['lvl req'] or 0) for r in its]; name = clean(names.get(sets[s]['name'], s))
    if any(types[base[r['item']][1]['type']].get('Class') for r in its): return (2, 0, name)
    return (0 if sets[s].get('version') == '0' or max(lv) <= 20 else 1, min(lv), name)

with open(os.path.join(data, 'global', 'ui', 'layouts', 'globaldatahd.json'), encoding='utf-8-sig') as f: named = set(re.findall(r'"data/hd/global/ui/items/([^"]+)"', f.read()))
rows, colours = [], {}
for kind, table, col in (('u', 'uniqueitems', 'code'), ('s', 'setitems', 'item')):
    for r in rd(table):
        code = r[col]
        if not code or not r['*ID'] or r['disableChronicle'] not in ('', '0'): continue
        where, b = base[code]
        if b.get('quest') not in ('', '0', None): continue
        name = clean(names.get(r['index'], r['index']))
        if r['index'] == 'Rainbow Facet':
            props = [r['prop%d' % i] for i in range(1, 13)]
            name = 'Facet: %s, %s' % (next(FACET[p] for p in props if p in FACET), 'Death' if any('death' in p.lower() for p in props) else 'Level-up')
        codes = [b.get(c) or code for c in ('normcode', 'ubercode', 'ultracode')] if where != 'misc' else [code] * 3
        if code not in codes: codes[0] = code
        t, lvl, uid = b['type'], int(r['lvl req'] or 0), int(r['*ID'])
        if kind == 'u':
            cat, ty, sub = next((c, i, l.index(t)) for c, g in enumerate(UNIQUE) for i, (_, l) in enumerate(g) if t in l)
            order, st, stkey = (0, cat, ty, sub, lvl, uid), '', ''
        else:
            so = set_order(r['set']); cat, ty = so[0], 0
            slot = next((i for i, l in enumerate(SLOT) if l and t in l), 6)
            order, st, stkey = (1,) + so + (slot, uid), so[2], sets[r['set']]['name']
        rows.append((order, 0 if kind == 'u' else 1, 1 << cat, ty, uid, codes, lvl, int(b['invwidth']), int(b['invheight']), int(r.get('carry1') or 0), name, r['index'], st, stkey, '',
                     picture(kind, r, code)))
        part, pic = b['InvTrans'] or '0', rows[-1][-1]
        if r['invtransform'] and part != '0': colours.setdefault(r['invtransform'], {}).setdefault(pic if pic in named else part, []).append(kind.upper() + str(uid))
rune = {c: names[c].replace(' Rune', '') if c in names else c for c in base if re.fullmatch(r'r\d\d', c)}
for n, r in enumerate(rd('runes')):
    if r['complete'] != '1': continue
    cats = sorted({RUNEWORD[r['itype%d' % i]] for i in range(1, 7) if r['itype%d' % i]})
    runes = [r['Rune%d' % i] for i in range(1, 7) if r['Rune%d' % i]]
    if not cats or len(cats) > 2: sys.exit('runeword ' + r['Name'])
    name = clean(names[r['Name']])
    rows.append(((2, name, n), 2, sum(1 << c for c in cats), 0, n, ['', '', ''], max(int(base[c][1]['levelreq'] or 0) for c in runes), 0, 0, 0, name, r['Name'], '', '',
                 ' '.join(rune[c] for c in runes), ''))
rows.sort(key=lambda r: r[0])
if len({(r[1], r[4]) for r in rows}) != len(rows): sys.exit('double id')
q = lambda s: '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'
sprite = lambda p: q('ITEMS\\' + p.replace('/', '\\')) if p else '""'
with open(out, 'w', encoding='utf-8', newline='\n') as f:
    f.write('// Generated by suite/ui-bundle/tools/gen_chronicle_items.py from the 3.4.95032 game files - do not edit.\n'
            '// {kind (0 unique, 1 set, 2 runeword), categories (bits), type, id, {codes: normal, exceptional, elite}, required level, width, height, carry-one group,\n'
            '//  English name, string key, set, set key, runes, picture (runewords: none)}\n')
    for _, k, cats, ty, i, c, l, w, h, carry, name, key, st, stkey, runes, pic in rows:
        f.write('{%d, %d, %d, %d, {%s}, %d, %d, %d, %d, %s, %s, %s, %s, %s, %s},\n' % (k, cats, ty, i, ', '.join(q(x) for x in c), l, w, h, carry, q(name), q(key), q(st), q(stkey), q(runes),
                sprite(pic)))
print(len(rows), [sum(r[1] == k for r in rows) for k in range(3)], 'runewords per category', [sum(r[1] == 2 and bool(r[2] >> c & 1) for r in rows) for c in range(4)])
if modjs:
    line = 'const CHRONICLE_COLOURS = ' + json.dumps({c: {p: ' '.join(sorted(v, key=lambda x: (x[0], int(x[1:])))) for p, v in sorted(parts.items())} for c, parts in sorted(colours.items())}) + ';'
    text = open(modjs, encoding='utf-8', newline='').read()
    new, n = re.subn(r'^const CHRONICLE_COLOURS = [^\r\n]*', lambda _: line, text, flags=re.M)
    if n != 1: sys.exit('no line CHRONICLE_COLOURS in ' + modjs)
    open(modjs, 'w', encoding='utf-8', newline='').write(new)
    print(sum(len(v) for parts in colours.values() for v in parts.values()), 'coloured pictures')
