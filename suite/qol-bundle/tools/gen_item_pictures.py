"""Skorbis QoL Bundle - coloured item pictures (D2RMM options "Coloured pictures: ..."): colossal jewels, Pandemonium keys, Worldstone Shards, statues.

    python gen_item_pictures.py <folder with the game's data/hd/global/ui/items/misc> <out folder>

<out folder> = the data mod's hd/global/ui/panel/skorbisqol/items (mod.js copies the pictures to the places the game reads).
The game's own pictures get a colour, nothing else changes. HALF = how much colour the statues get (1 = all of it, like the jewels).
"""
import os, struct, sys
import numpy as np
from PIL import Image, ImageFilter

HALF = .5
# middle tones of the game's own Sunder Charms
JEWELS = dict(fire=(230, 137, 82), cold=(109, 163, 234), lightning=(202, 170, 66), poison=(122, 225, 92), physical=(242, 229, 203), magic=(116, 104, 91))
ACTS = [(150, 110, 255), (40, 200, 190), (240, 205, 60), (230, 45, 40), (90, 205, 60)]   # act 1-5, like the signs
SHARDS = ['mote_of_anguish', 'mote_of_pain', 'mote_of_hatred', 'mote_of_terror', 'mote_of_destruction']
STATUES = ['talics_anguish', 'korlics_pain', 'madawcs_ire', 'bulkathos_nightmare', 'worusks_end']
KEYS = [('sk_key_terror', (225, 40, 30)), ('sk_key_hate', (45, 105, 245)), ('sk_key_destruction', (240, 140, 25))]


def read(path):
    b = open(path, 'rb').read()
    w, h = struct.unpack_from('<II', b, 8)
    return Image.frombytes('RGBA', (w, h), b[40:40 + w * h * 4]), b[:40]


def rgba(a): return Image.fromarray(a.clip(0, 255).astype('uint8'), 'RGBA')


def mix(a, b, m):   # a -> b by the mask m, the outline stays
    A, B = np.asarray(a).astype(float), np.asarray(b).astype(float)
    o = A * (1 - m[..., None]) + B * m[..., None]
    o[..., 3] = A[..., 3]
    return rgba(o)


def tint(im, colour):
    a = np.asarray(im).astype(float)
    light = a[..., :3].max(2)
    t = light / np.percentile(light[a[..., 3] > 200], 72)
    c = np.array(colour, float)
    a[..., :3] = c * np.minimum(t, 1)[..., None] + (255 - c) * (np.clip(t - 1, 0, 1) * .75)[..., None]
    return rgba(a)


def bronze(im, colour): return mix(im, tint(im, colour), np.full((im.height, im.width), HALF))


def glow(im, colour):   # shards: only the red glow gets the colour, black edges and white lights stay
    a = np.asarray(im).astype(float) / 255
    hi, lo = a[..., :3].max(2), a[..., :3].min(2)
    sat = np.where(hi > 0, (hi - lo) / np.maximum(hi, .01), 0)
    k, v, b = np.array(colour) / 255., hi[..., None], a.copy()
    b[..., :3] = np.where(v < .62, k * v / .62, k + (1 - k) * (v - .62) / .38 * .7)
    return mix(im, rgba(b * 255), np.clip((sat - .18) / .35, 0, 1))


def key(im, colour, s=6, cx=38.5, cy=43, r=29.5, edge=.8, outer=1.05):   # coloured glass in every opening of the star, the metal stays
    w, h = 98, 90
    metal = np.asarray(im.crop((0, 0, w, h)).getchannel('A').resize((w * s, h * s), Image.BICUBIC)).astype(int)
    y, x = np.mgrid[0:h * s, 0:w * s]
    disc = np.hypot(x / s - cx, y / s - cy) < r
    free, label, panes = (metal < 150) & disc, np.zeros((h * s, w * s), int), []
    for p0, q0 in zip(*np.nonzero(free)):
        if label[p0, q0]: continue
        n, todo, size = len(panes) + 1, [(p0, q0)], 0
        label[p0, q0] = n
        while todo:
            p, q = todo.pop()
            size += 1
            for u, v in ((p + 1, q), (p - 1, q), (p, q + 1), (p, q - 1)):
                if 0 <= u < h * s and 0 <= v < w * s and free[u, v] and not label[u, v]:
                    label[u, v] = n
                    todo.append((u, v))
        panes.append(size)
    depth, left = np.zeros(free.shape), Image.fromarray((free * 255).astype('uint8'))   # how far from the metal
    while np.asarray(left).any():
        depth += np.asarray(left) > 0
        left = left.filter(ImageFilter.MinFilter(3))
    middle, c, g = label[int(cy * s), int(cx * s)], np.array(colour, float), np.zeros((h * s, w * s, 4))
    g[..., :3], g[..., 3] = c * edge * .6, np.where(disc, 255, 0)
    for i, size in enumerate(panes, 1):
        if size <= s * s * 4: continue
        m = label == i
        d = depth[m] / depth[m].max()
        v, white = (edge + (1.12 - edge) * d ** .7) * (1 if i == middle else outer), np.clip(d - .5, 0, 1) * (1 if i == middle else .5)
        g[m, :3] = c * v[:, None] + (255 - c) * white[:, None]
    o = Image.new('RGBA', im.size)
    o.paste(rgba(g).filter(ImageFilter.GaussianBlur(s * .35)).resize((w, h), Image.LANCZOS), (0, 0))
    o.alpha_composite(im)
    return o


def small(im, size):   # with the colours weighted by the outline, so no dark edge comes in
    a = np.asarray(im).astype(float)
    p = a[..., 3:] / 255
    b = np.asarray(rgba(np.dstack([a[..., :3] * p, a[..., 3:]])).resize(size, Image.LANCZOS)).astype(float)
    b[..., :3] /= np.maximum(b[..., 3:] / 255, .004)
    return rgba(b)


def main(src, out):
    os.makedirs(out, exist_ok=True)

    def one(path, name, f, colour):
        im, head = read(f'{src}/{path}.sprite')
        low, lowhead = read(f'{src}/{path}.lowend.sprite')
        new = f(im, colour)
        open(f'{out}/{name}.sprite', 'wb').write(head + new.tobytes())
        open(f'{out}/{name}.lowend.sprite', 'wb').write(lowhead + small(new, low.size).tobytes())
    for n, c in JEWELS.items(): one('body_part/fragment_' + n, 'fragment_' + n, tint, c)
    for n, c in zip(SHARDS, ACTS): one('shard/' + n, n, glow, c)
    for n, c in zip(STATUES, ACTS): one('shard/' + n, n, bronze, c)
    for n, c in KEYS: one('key/mephisto_key', n, key, c)


if __name__ == '__main__':
    main(*sys.argv[1:3])
