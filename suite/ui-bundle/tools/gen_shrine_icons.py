# Status HUD icons for effects that are no skill: the ten shrines, three potions and Delirium (st_<look>_<frame>.sprite + .lowend.sprite,
# next to the skill icons of gen_buffhud_icons.py; frame numbers = StateIconFrame in plugin/src/statushud/tracker.cpp).
# Drawn here: every symbol but the four resistances. From the game: the empty plate (gl_00.sprite, made by
# gen_buffhud_icons.py before) and the shapes of the four resistances (?_elementicons.sprite, data\\hd\\global\\ui\\panel\\hireling).
# Usage: python gen_shrine_icons.py <icons folder with gl_00.sprite> <hireling folder> [<out folder>] [--mana 1|2|3] [--sheet <png>]
# Four looks (setting "Shrine icons"): gold, goldcolour, silver, silvercolour - with colours = resistances, mana and what is in a potion.
import argparse, math, os, struct
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SIZE, LOW, SS = 78, 39, 12          # drawn 12 times bigger, then scaled down
BIG = SIZE * SS


def P(x, y): return (x * BIG / 100, y * BIG / 100)      # shapes use a 100 x 100 plate


class Shape:
    def __init__(self):
        self.im = Image.new('L', (BIG, BIG), 0)
        self.d = ImageDraw.Draw(self.im)

    def poly(self, pts, v=255): self.d.polygon([P(*p) for p in pts], fill=v); return self
    def disc(self, x, y, rx, ry=None, v=255):
        ry = rx if ry is None else ry
        self.d.ellipse([P(x - rx, y - ry), P(x + rx, y + ry)], fill=v); return self
    def line(self, pts, w, v=255):
        self.d.line([P(*p) for p in pts], fill=v, width=int(w * BIG / 100), joint='curve')
        for p in pts: self.disc(p[0], p[1], w / 2 * 0.98, v=v)
        return self
    def blade(self, a, b, w, v=255):                     # straight bar without round ends
        dx, dy = b[0] - a[0], b[1] - a[1]; n = math.hypot(dx, dy); ox, oy = -dy / n * w / 2, dx / n * w / 2
        return self.poly([(a[0] + ox, a[1] + oy), (b[0] + ox, b[1] + oy), (b[0] - ox, b[1] - oy), (a[0] - ox, a[1] - oy)], v)


def bez(p0, p1, p2, p3, n=24):
    out = []
    for i in range(n + 1):
        t = i / n; u = 1 - t
        out.append(tuple(u ** 3 * a + 3 * u * u * t * b + 3 * u * t * t * c + t ** 3 * d for a, b, c, d in zip(p0, p1, p2, p3)))
    return out


def rot(pts, deg, cx=50, cy=50):
    r = math.radians(deg); c, s = math.cos(r), math.sin(r)
    return [(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in pts]


def armor():
    s = Shape()
    edge = [(24, 24), (50, 18), (76, 24)] + bez((76, 24), (77, 52), (70, 70), (50, 83)) + bez((50, 83), (30, 70), (23, 52), (24, 24))
    s.poly(edge)
    inner = [(50 + (x - 50) * 0.76, 49 + (y - 49) * 0.76) for x, y in edge]
    s.poly(inner, 0)
    s.poly([(50 + (x - 50) * 0.62, 49 + (y - 49) * 0.62) for x, y in edge])
    return s


def combat():
    s = Shape()
    def sword(sign):
        def m(pts): return rot([(50 + sign * (x - 50), y) for x, y in pts], sign * 42)
        return [m([(46, 60), (46, 20), (50, 11), (54, 20), (54, 60)]), m([(37, 60), (63, 60), (63, 65.5), (37, 65.5)]), m([(47, 65), (53, 65), (53, 80), (47, 80)])], m([(50, 82), (50, 82.1)])[0]
    parts, pom = sword(-1)
    for p in parts: s.poly(p)
    s.disc(*pom, 4.6)
    parts, pom = sword(1)
    cut = Shape(); [cut.poly(p) for p in parts]
    s.im = ImageChops.subtract(s.im, cut.im.filter(ImageFilter.MaxFilter(2 * int(1.6 * BIG / 100) + 1))); s.d = ImageDraw.Draw(s.im)
    for p in parts: s.poly(p)
    s.disc(*pom, 4.6)
    return s


def snow(s, cx, cy, r, w, v=255):
    for k in range(6):
        a = k * 60
        def T(p): return rot([(cx + p[0] * r, cy + p[1] * r)], a, cx, cy)[0]
        s.blade(T((0, 0)), T((0, -1)), w, v)
        for sx in (-1, 1):
            s.blade(T((0, -0.50)), T((sx * 0.30, -0.80)), w * 0.8, v)
            s.blade(T((0, -0.24)), T((sx * 0.20, -0.44)), w * 0.7, v)
    return s.disc(cx, cy, w * 0.95, v=v)


ELEMENTS = {}      # letter -> mask, filled by load_elements


def load_elements(folder):
    for k in 'lfip':
        px = read(os.path.join(folder, k + '_elementicons.sprite')); h, w = px.shape[:2]
        im = Image.fromarray(px[..., 3]); box = im.getbbox(); im = im.crop(box)
        n = 0.70 * BIG / max(im.size); im = im.resize((round(im.width * n), round(im.height * n)), Image.BICUBIC)
        im = im.filter(ImageFilter.GaussianBlur(n * 0.42)).point(lambda v: max(0, min(255, int((v - 118) * 14))))    # 44 px -> a sharp edge
        m = Image.new('L', (BIG, BIG), 0); m.paste(im, ((BIG - im.width) // 2, (BIG - im.height) // 2)); ELEMENTS[k] = m


def element(k):
    def make():
        s = Shape(); s.im = ELEMENTS[k]; return s
    return make


def skill():
    s = Shape()
    s.poly(bez((35, 52), (33, 70), (40, 84), (52, 85)) + bez((52, 85), (64, 85), (68, 72), (68, 50)) + [(35, 48)])
    for a, b, w in (((39, 54), (35, 26), 7.4), ((47.5, 50), (46.5, 18), 7.6), ((56, 50), (57.5, 20), 7.4), ((64, 54), (68, 29), 7)): s.line([a, b], w)
    s.line([(40, 74), (29, 62), (24, 52)], 7.6)
    star = []
    for k in range(8):
        r = 8.5 if k % 2 == 0 else 3; a = math.radians(k * 45); star.append((52 + r * math.sin(a), 66 - r * math.cos(a)))
    return s.poly(star, 0)


def drop(s, cx, top, bottom, w, v=255):
    m = top + (bottom - top) * 0.62
    return s.poly(bez((cx, top), (cx + w * 0.25, top + (m - top) * 0.6), (cx + w, m - 4), (cx + w, m + 2)) + bez((cx + w, m + 2), (cx + w, bottom + 1), (cx - w, bottom + 1), (cx - w, m + 2))
                  + bez((cx - w, m + 2), (cx - w, m - 4), (cx - w * 0.25, top + (m - top) * 0.6), (cx, top)), v)


def ring(s, r, w, start, end, head=8.5):
    """part of a circle with an arrow head at its end (degrees, 0 = top, clockwise)"""
    def at(deg, q): a = math.radians(deg); return (50 + q * math.sin(a), 50 - q * math.cos(a))
    n = 40; o = [at(start + (end - start) * i / n, r + w / 2) for i in range(n + 1)]; i_ = [at(start + (end - start) * i / n, r - w / 2) for i in range(n + 1)]
    s.poly(o + i_[::-1]); tip = end + math.degrees(head * 1.5 / r)
    return s.poly([at(end, r + head), at(tip, r), at(end, r - head)])


def mana1():            # a drop inside two turning arrows
    s = Shape(); drop(s, 50, 27, 70, 13.5)
    ring(s, 33, 6, 20, 138); ring(s, 33, 6, 200, 318); return s


def mana2():            # the mana orb with a wave of mana in it
    s = Shape(); s.disc(50, 50, 35); s.disc(50, 50, 29.5, v=0)
    wave = bez((23.5, 48), (34, 36), (43, 40), (51, 47)) + bez((51, 47), (60, 54), (68, 54), (76.5, 45))
    low = Shape().disc(50, 50, 26.5).im; cut = Shape().poly(wave + [(90, 95), (10, 95)]).im
    s.im = ImageChops.lighter(s.im, ImageChops.multiply(low, cut)); s.d = ImageDraw.Draw(s.im)
    s.disc(40, 33, 5, 3.2); return s


def mana3():            # a drop with a light edge that falls into rings
    s = Shape(); drop(s, 50, 11, 60, 16.5)
    s.poly(bez((41, 45), (41, 53), (46, 56), (50, 56)) + bez((50, 56), (45, 53), (44.5, 49), (45, 43)), 0)
    for rx, ry, w in ((17, 5.2, 3.6), (33, 10.5, 4.2)):
        o = Shape().disc(50, 74, rx, ry).im; i = Shape().disc(50, 74 - 0.4, rx - w, ry - w * 0.62).im
        s.im = ImageChops.lighter(s.im, ImageChops.subtract(o, i)); s.d = ImageDraw.Draw(s.im)
    return s


MANA = {1: mana1, 2: mana2, 3: mana3}


def boot(s, dx=0, dy=0, k=1.0, v=255):
    def T(pts): return [(50 + (x - 50) * k + dx, 50 + (y - 50) * k + dy) for x, y in pts]
    return s.poly(T([(42, 18), (64, 18)] + bez((64, 18), (62, 36), (61, 44), (63, 52)) + bez((63, 52), (74, 60), (86, 62), (87, 76)) + [(87, 80), (40, 80)] + bez((40, 80), (42, 60), (45, 44), (42, 18))), v)


def stamina():
    s = Shape(); boot(s, 1, 0)
    s.blade((44, 27), (64, 27), 3, 0); s.blade((40, 73.5), (90, 73.5), 2.6, 0)
    for y, x in ((32, 18), (46, 13), (60, 19)): s.blade((x, y), (38, y), 5)
    return s


def experience():
    s = Shape(); pts = []
    for k in range(10):
        r = 25 if k % 2 == 0 else 10.5; a = math.radians(k * 36); pts.append((50 + r * math.sin(a), 39 - r * math.cos(a)))
    s.poly(pts)
    for y in (66, 78): s.poly([(50, y - 5), (76, y + 6), (76, y + 13), (50, y + 2), (24, y + 13), (24, y + 6)])
    return s


def flask():
    s = Shape()
    s.poly([(41, 14), (59, 14), (59, 20), (41, 20)])
    s.poly([(44, 20), (56, 20), (56, 36)] + bez((56, 36), (66, 44), (75, 54), (75, 66)) + bez((75, 66), (75, 90), (25, 90), (25, 66)) + bez((25, 66), (25, 54), (34, 44), (44, 36)))
    s.poly([(47.5, 23), (52.5, 23), (52.5, 38)] + bez((52.5, 38), (62, 45), (71, 56), (71, 66)) + bez((71, 66), (71, 85), (29, 85), (29, 66)) + bez((29, 66), (29, 56), (38, 45), (47.5, 38)), 0)
    return s


def liquid():
    return Shape().poly([(33.6, 53), (66.4, 53)] + bez((66.4, 53), (69, 58), (69, 62), (69, 66)) + bez((69, 66), (69, 82.5), (31, 82.5), (31, 66)) + bez((31, 66), (31, 62), (31, 58), (33.6, 53)))


def antidote(): s = Shape(); return drop(s, 50, 53, 80, 9)
def thaw():     return snow(Shape(), 50, 67, 12.5, 3)
def stampot():
    s = Shape(); boot(s, -1, 17, 0.36); return s



def delirium():         # the bone fetish's skull with three feathers, the Gidbinn (Act 3's dagger) on its left
    s = Shape()
    def T(pts): return [(61 + (x - 50) * 0.86, 56 + (y - 48) * 0.86) for x, y in pts]
    for q in (((50, 28), (50, 4)), ((38, 31), (26, 10)), ((62, 31), (74, 10))): s.line(T(q), 4.7)
    x, y = T([(50, 44)])[0]; s.disc(x, y, 19.8, 18.1).poly(T([(33, 54), (67, 54), (61, 74), (39, 74)]))
    for q in ([(34, 41), (47, 46), (45, 55), (36, 53)], [(66, 41), (53, 46), (55, 55), (64, 53)], [(50, 53), (46.5, 60), (53.5, 60)]): s.poly(T(q), 0)
    for t in (43, 47.7, 52.3, 57): s.blade(*T([(t, 65), (t, 75)]), 1.46, 0)
    def G(pts): return [(23 + x * 0.76, 50 + y * 0.76) for x, y in pts]
    s.poly(G([(0, -44), (5.6, 2), (8.6, 9), (3, 13), (-3, 13), (-8.6, 9), (-5.6, 2)]))      # blade, its ridge, grip with knobs, ring
    s.blade(*G([(0, -32), (0, 6)]), 1, 90).blade(*G([(0, 12), (0, 35)]), 4)
    for t in (16, 23.5, 31):
        for x, y in G([(-3.4, t), (3.4, t)]): s.disc(x, y, 2.2)
    x, y = G([(0, 40.5)])[0]
    return s.disc(x, y, 4.25).disc(x, y, 2, v=0)


# frame, name, symbol, (liquid colour, mark on it)
ICONS = [
    (0, 'Armor Shrine', armor, None), (2, 'Combat Shrine', combat, None), (4, 'Resist Lightning Shrine', element('l'), None),
    (6, 'Resist Fire Shrine', element('f'), None), (8, 'Resist Cold Shrine', element('i'), None), (10, 'Resist Poison Shrine', element('p'), None),
    (12, 'Skill Shrine', skill, None), (14, 'Mana Recharge Shrine', MANA, None), (16, 'Stamina Shrine', stamina, None),
    (18, 'Experience Shrine', experience, None),
    (20, 'Antidote Potion', flask, ((96, 168, 72), antidote)), (22, 'Thawing Potion', flask, ((214, 160, 60), thaw)),
    (24, 'Stamina Potion', flask, ((190, 186, 170), stampot)), (26, 'Delirium', delirium, None),
]
METAL = {'silver': ((206, 214, 219), (142, 152, 160)), 'gold': ((252, 240, 192), (206, 174, 100)),
         4: ((255, 240, 140), (222, 186, 66)), 6: ((244, 128, 104), (190, 62, 50)), 8: ((170, 206, 255), (92, 134, 212)),
         10: ((166, 220, 136), (84, 146, 74)), 14: ((150, 172, 255), (66, 88, 214))}    # with colours: by frame


LOOKS = ('gold', 'goldcolour', 'silver', 'silvercolour')


def metal(look, seed):
    rng = np.random.default_rng(seed)
    n = Image.fromarray((rng.random((13, 13)) * 255).astype(np.uint8)).resize((BIG, BIG), Image.BICUBIC)
    n2 = Image.fromarray((rng.random((40, 40)) * 255).astype(np.uint8)).resize((BIG, BIG), Image.BICUBIC)
    t = np.linspace(0, 1, BIG)[:, None] * 0.75 + (np.asarray(n) / 255.0 - 0.5) * 0.45 + (np.asarray(n2) / 255.0 - 0.5) * 0.25
    t = np.clip(t, 0, 1)[..., None]
    a, b = (np.array(c, float) for c in METAL[look])
    return Image.fromarray((a * (1 - t) + b * t).astype(np.uint8), 'RGB')


def paint(plate, mask, rgb, glow):
    px = BIG / 100
    out = plate
    if glow:
        halo = mask.filter(ImageFilter.GaussianBlur(5.5 * px)).point(lambda v: int(min(255, v * 1.25) * 0.62))
        out = Image.composite(Image.new('RGB', out.size, glow), out, halo)
    dark = mask.filter(ImageFilter.GaussianBlur(1.1 * px)).point(lambda v: min(255, int(v * 2.4)))
    out = Image.composite(Image.new('RGB', out.size, (18, 10, 6)), out, dark.point(lambda v: int(v * 0.85)))
    out = Image.composite(rgb, out, mask)
    soft = mask.filter(ImageFilter.GaussianBlur(0.9 * px))    # bevel: light from the top left
    e = np.asarray(ImageChops.offset(soft, int(px), int(px)), float) - np.asarray(ImageChops.offset(soft, -int(px), -int(px)), float)
    k = (-e / 255.0 * 95)[..., None] * (np.asarray(mask, float) / 255.0)[..., None]
    return Image.fromarray(np.clip(np.asarray(out, float) + k, 0, 255).astype(np.uint8), 'RGB')


def read(path):
    b = open(path, 'rb').read(); h = struct.unpack('<4sHHIIIIIIII', b[:40])
    assert h[0] == b'SpA1' and h[1] == 31 and h[6] == 1
    return np.frombuffer(b[40:], np.uint8).reshape(h[4], h[3], 4)


def write(path, px):
    h, w = px.shape[:2]; b = px.tobytes()
    open(path, 'wb').write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(b), 4) + b)


def icon(plate, alpha, frame, symbol, fill, look):
    big = Image.fromarray(plate[..., :3], 'RGB').resize((BIG, BIG), Image.BICUBIC)
    base, colours = look.removesuffix('colour'), look.endswith('colour')
    use = frame if colours and frame in METAL else base
    glow = None if use == 'silver' else (226, 176, 84) if use == 'gold' else METAL[use][1]
    if fill:
        body = liquid().im
        mark = fill[1]().im
        tint = np.array(fill[0], float) if colours else np.array(METAL[base][1], float) * 0.92
        colour = np.asarray(metal('silver', 90 + frame), float) / 206.0 * tint
        big = Image.composite(Image.fromarray(np.clip(colour, 0, 255).astype(np.uint8), 'RGB'), big, body)
        big = Image.composite(Image.new('RGB', big.size, (24, 16, 10)), big, mark.point(lambda v: int(v * 0.88)))
    big = paint(big, symbol().im, metal(use, frame), glow)
    def sized(n): return np.dstack([np.asarray(big.resize((n, n), Image.LANCZOS)), np.asarray(Image.fromarray(alpha).resize((n, n), Image.LANCZOS))]).astype(np.uint8)
    return sized(SIZE), sized(LOW)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('icons'); ap.add_argument('elements'); ap.add_argument('out', nargs='?'); ap.add_argument('--mana', type=int, default=1, choices=MANA); ap.add_argument('--sheet')
    a = ap.parse_args()
    src = read(os.path.join(a.icons, 'gl_00.sprite')); load_elements(a.elements)
    def make(look, frame, symbol, fill, which=a.mana): return icon(src, src[..., 3], frame, symbol[which] if symbol is MANA else symbol, fill, look)
    if a.sheet:         # every look, the three mana symbols at the end
        rows = [(f, s, m, which) for f, _, s, m in ICONS for which in ([a.mana])] + [(14, MANA, None, k) for k in MANA]
        W = Image.new('RGB', (len(rows) * 84 + 6, len(LOOKS) * 84 + 6), (16, 14, 12))
        for r, look in enumerate(LOOKS):
            for c, (f, s, m, k) in enumerate(rows): W.paste(Image.fromarray(make(look, f, s, m, k)[0][..., :3]), (6 + c * 84, 6 + r * 84))
        W.save(a.sheet)
    if a.out:
        for look in LOOKS:
            for frame, _, symbol, fill in ICONS:
                for px, end in zip(make(look, frame, symbol, fill), ('.sprite', '.lowend.sprite')): write(os.path.join(a.out, f'st_{look}_{frame:02d}{end}'), px)
        print('state icons', len(LOOKS), 'x', len(ICONS), '- files', 2 * len(LOOKS) * len(ICONS))


if __name__ == '__main__':
    main()
