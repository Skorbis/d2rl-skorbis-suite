# Skorbis Wiki test: a changed copy of the vanilla 3.4 tables (like another item mod above the Wiki mod)
import json, os, shutil, sys

USAGE = ('usage: python make_test_tables.py <tables> <out> <items.json>\n'
         '  <tables>     folder that holds data/global/excel/... (vanilla 3.4 tables)\n'
         '  <out>        new folder for the changed copy (an existing one is deleted first)\n'
         '  <items.json> the game data/hd/items/items.json')
if len(sys.argv) != 4:
    raise SystemExit(USAGE)
SRC, OUT, ITEMS_JSON = sys.argv[1], sys.argv[2], sys.argv[3]
if os.path.exists(OUT):
    shutil.rmtree(OUT)
shutil.copytree(SRC, OUT)
X = OUT + '/data/global/excel/'


def load(name):
    with open(X + name, encoding='utf-8', newline='') as f:
        t = f.read()
    nl = '\r\n' if '\r\n' in t else '\n'
    lines = t.split(nl)
    hdr = lines[0].split('\t')
    rows = [l.split('\t') for l in lines[1:]]
    return hdr, rows, nl


def save(name, hdr, rows, nl):
    with open(X + name, 'w', encoding='utf-8', newline='') as f:
        f.write(nl.join(['\t'.join(hdr)] + ['\t'.join(r) for r in rows]))


def row_by(hdr, rows, col, val):
    i = hdr.index(col)
    for r in rows:
        if len(r) > i and r[i] == val:
            return r
    raise SystemExit('no row ' + val)


def set_cell(hdr, r, col, v):
    i = hdr.index(col)
    while len(r) <= i:
        r.append('')
    r[i] = v


def free_prop(hdr, r, pre='prop', n=12):
    for k in range(1, n + 1):
        if not r[hdr.index(f'{pre}{k}')]:
            return k
    raise SystemExit('no free prop slot')


# 1+2: The Gnasher gets an unknown code (not in properties.txt) and a NEW code with a tooltip
h, rows, nl = load('uniqueitems.txt')
g = row_by(h, rows, 'index', 'The Gnasher')
k = free_prop(h, g); set_cell(h, g, f'prop{k}', 'skorbis-unknown'); set_cell(h, g, f'min{k}', '5'); set_cell(h, g, f'max{k}', '10')
k = free_prop(h, g); set_cell(h, g, f'prop{k}', 'skorbis-known'); set_cell(h, g, f'min{k}', '3'); set_cell(h, g, f'max{k}', '3')
# 3: a new unique on the Hand Axe (no own picture -> base picture)
n = list(g); set_cell(h, n, 'index', 'Skorbis Test Axe'); set_cell(h, n, '*ID', '9001') if '*ID' in h else None
rows.insert(rows.index(g) + 1, n)
# 4: uniques on two new bases
for code, name in [('zzx', 'Skorbis Model Axe'), ('zzy', 'Skorbis New Axe')]:
    m = list(g); set_cell(h, m, 'index', name); set_cell(h, m, 'code', code)
    rows.insert(rows.index(g) + 2, m)
save('uniqueitems.txt', h, rows, nl)

# properties.txt: skorbis-known with a tooltip (same stat as +str)
h, rows, nl = load('properties.txt')
s = list(row_by(h, rows, 'code', 'str')); set_cell(h, s, 'code', 'skorbis-known'); set_cell(h, s, '*Tooltip', '+# to Skorbis Known')
rows.insert(len([r for r in rows if r != ['']]), s)
save('properties.txt', h, rows, nl)

# weapons.txt: two new bases copied from the Hand Axe
h, rows, nl = load('weapons.txt')
ha = row_by(h, rows, 'code', 'hax')
for code, name in [('zzx', 'Model Axe'), ('zzy', 'New Model Axe')]:
    w = list(ha)
    for c, v in [('code', code), ('name', name), ('normcode', code), ('ubercode', ''), ('ultracode', ''), ('namestr', code)]:
        set_cell(h, w, c, v)
    rows.insert(rows.index(ha) + 1, w)
save('weapons.txt', h, rows, nl)

# setitems.txt: a partial bonus with an unknown code on Warlord's Lust
h, rows, nl = load('setitems.txt')
w = row_by(h, rows, 'index', "Warlord's Lust")
for k in range(1, 6):
    if not w[h.index(f'aprop{k}a')]:
        set_cell(h, w, f'aprop{k}a', 'skorbis-setcode'); set_cell(h, w, f'amin{k}a', '7'); set_cell(h, w, f'amax{k}a', '7'); break
save('setitems.txt', h, rows, nl)

# gems.txt: El Rune gets an unknown shield mod in a free slot
h, rows, nl = load('gems.txt')
el = row_by(h, rows, 'code', 'r01')
for k in range(1, 4):
    if not el[h.index(f'shieldMod{k}Code')]:
        set_cell(h, el, f'shieldMod{k}Code', 'skorbis-gemcode'); set_cell(h, el, f'shieldMod{k}Min', '2'); set_cell(h, el, f'shieldMod{k}Max', '2'); break
save('gems.txt', h, rows, nl)

# hd/items/items.json: zzx reuses the Hand Axe model, zzy has a new model nobody knows
with open(ITEMS_JSON, encoding='utf-8') as f:
    ij = json.load(f)
ij.append({'zzx': {'asset': 'axe/hand_axe'}})
ij.append({'zzy': {'asset': 'axe/skorbis_new_axe'}})
os.makedirs(OUT + '/data/hd/items', exist_ok=True)
with open(OUT + '/data/hd/items/items.json', 'w', encoding='utf-8') as f:
    json.dump(ij, f, indent=1)
print('test tables in', OUT)
