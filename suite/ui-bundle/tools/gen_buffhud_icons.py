# Status HUD icons: one single-frame sprite per skill icon for the D2RMM data mod
# (hd\global\ui\d2rloader\skorbis-ui-bundle\buffhud\icons\<set>_<frame>.sprite + .lowend.sprite; on 3.4.95032 the output
# is byte-identical to the 3.3 one).
# The HUD shows ONE ImageWidget per slot and switches its picture with setImageSprite (no frame index in the SDK,
# a sprite is drawn at its own size) -> every icon is cut out of the game's sheet and scaled to its draw size:
# 78 x 78, lowend 39 x 39.
# Sets: am so ne pa ba dr as wa gl (the game's colours; gl = SubMenu\Skillicon), red_<set> for every sheet (debuffs,
# the skill menu's "Throw" look, same recolour maths), gold_dr / gold_pa (aura look). Only EVEN frames: skilldesc
# IconCel is always even (odd = pressed look), checked on 3.4 skilldesc.txt (2026-11-29).
# Usage: python gen_buffhud_icons.py <folder with the vanilla data\hd\global\ui\spells copy> <out folder>
import os, struct, sys
import numpy as np
from PIL import Image

src, out = sys.argv[1].rstrip('/\\') + '/', sys.argv[2].rstrip('/\\') + '/'
os.makedirs(out, exist_ok=True)
SHEETS = [('am', 'amazon/amskillicon'), ('so', 'sorceress/soskillicon'), ('ne', 'necromancer/neskillicon'),
          ('pa', 'paladin/paskillicon'), ('ba', 'barbarian/baskillicon'), ('dr', 'druid/drskillicon'),
          ('as', 'assassin/asskillicon'), ('wa', 'warlock/waskillicon'), ('gl', 'submenu/skillicon')]
GOLD = {'dr', 'pa'}
SIZE, LOW = 78, 39

def lum(a): return 0.3 * a[..., 0] + 0.59 * a[..., 1] + 0.11 * a[..., 2]
def red(a):
    L = lum(a); o = a.copy(); g = L * (0.07 + 0.22 * L / 166)
    o[..., 0] = L + 10 * (1 - L / 255); o[..., 1] = g; o[..., 2] = g * 0.9
    return o
def gold(a):
    L = lum(a); o = a.copy()
    o[..., 0] = L * (1.06 - 0.0011 * L); o[..., 1] = L * (0.55 + 0.0016 * L); o[..., 2] = L * (0.06 + 0.003 * L)
    return o

def read_sheet(path):
    d = open(path, 'rb').read()
    h = struct.unpack('<4sHHIIIIIIII', d[:40])          # SpA1, 31, frame w, total w, h, 0, frames, 0, 0, bytes, 4
    assert h[0] == b'SpA1' and h[1] == 31 and h[9] == h[3] * h[4] * 4
    a = np.frombuffer(d[40:], np.uint8).reshape(h[4], h[3], 4)
    stride = h[3] // h[6]                                # frame + padding (130 + 2)
    return [a[:, i * stride:i * stride + h[2]] for i in range(h[6])]

def scaled(frame, size):
    # premultiplied resize, so transparent edges don't darken
    f = frame.astype(np.float32) / 255.0
    pm = np.dstack([f[..., :3] * f[..., 3:4], f[..., 3:4]])
    im = Image.fromarray((pm * 255 + 0.5).astype(np.uint8), 'RGBA').resize((size, size), Image.LANCZOS)
    p = np.asarray(im).astype(np.float32) / 255.0
    al = p[..., 3:4]
    rgb = np.where(al > 0, p[..., :3] / np.maximum(al, 1e-6), 0)
    return np.clip(np.dstack([rgb, al]) * 255 + 0.5, 0, 255).astype(np.uint8)

def write(path, px):
    h, w = px.shape[:2]
    b = px.tobytes()
    open(path, 'wb').write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(b), 4) + b)

count = 0
for key, base in SHEETS:
    frames = read_sheet(src + base + '.sprite')
    for i in range(0, len(frames), 2):
        f = frames[i].astype(np.float32)
        variants = [(key, f), ('red_' + key, red(f))]
        if key in GOLD: variants.append(('gold_' + key, gold(f)))
        for name, v in variants:
            v = v.copy(); v[..., 3] = f[..., 3]
            v8 = np.clip(v, 0, 255).astype(np.uint8)
            write(f'{out}{name}_{i:02d}.sprite', scaled(v8, SIZE))
            write(f'{out}{name}_{i:02d}.lowend.sprite', scaled(v8, LOW))
            count += 1
print('icons', count, 'files', count * 2)
