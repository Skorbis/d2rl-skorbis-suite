"""Skorbis UI Bundle - the Belt Notches sprites (HUD widgets SkNotch00-15).

    python gen_notch_sprites.py <out folder>

<out folder> = the data mod's hd/global/ui/panel/skorbis (mod.js copies the sprites into the output mod).
Shapes: dot (18x18), barh (26x11, under a slot), barv (11x26, on a slot's right edge). Per shape:
  notch_<shape>_c<nn>   filled notch in Extensions palette colour nn (potions)
  notch_<shape>_h<nn>   hollow notch in palette colour nn (Town Portal / Identify scrolls)
  notch_<shape>_other   grey (anything else in the belt)
  notch_<shape>_empty   dark (empty row)
(+ .lowend at half size). Thin black edge, no rim.
"""
import os, struct, sys
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_extensions_art import PALETTE

SHAPES = {'dot': (18, 18), 'barh': (26, 11), 'barv': (11, 26)}
FIXED = {'other': (170, 170, 170), 'empty': (55, 50, 40)}
SS = 8  # supersampling


def write(img, path):
    img = img.convert('RGBA'); w, h = img.size; px = img.tobytes()
    open(path, 'wb').write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)


def save(im, out, name):
    write(im, os.path.join(out, name + '.sprite'))
    write(im.resize((max(1, im.width // 2), max(1, im.height // 2)), Image.LANCZOS), os.path.join(out, name + '.lowend.sprite'))


def draw(shape, rgb, hollow):
    w, h = SHAPES[shape]
    im = Image.new('RGBA', (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    edge = 1.6 * SS
    box = (0, 0, w * SS - 1, h * SS - 1)
    inner = (edge, edge, w * SS - 1 - edge, h * SS - 1 - edge)
    col = tuple(rgb) + (255,)
    if shape == 'dot':
        d.ellipse(box, fill=(0, 0, 0, 230))
        d.ellipse(inner, fill=col)
        if hollow:
            r = (w * SS) * 0.22
            c = (w * SS) / 2
            d.ellipse((c - r, c - r, c + r, c + r), fill=(0, 0, 0, 240))
    else:
        rad = min(w, h) * SS * 0.3
        d.rounded_rectangle(box, rad, fill=(0, 0, 0, 230))
        d.rounded_rectangle(inner, max(1, rad - edge), fill=col)
        if hollow:
            t = min(w, h) * SS * 0.28
            d.rounded_rectangle((inner[0] + t, inner[1] + t, inner[2] - t, inner[3] - t), max(1, rad - edge - t), fill=(0, 0, 0, 240))
    return im.resize((w, h), Image.LANCZOS)


def main(out):
    os.makedirs(out, exist_ok=True)
    n = 0
    for shape in SHAPES:
        for name, rgb in FIXED.items():
            save(draw(shape, rgb, False), out, 'notch_%s_%s' % (shape, name)); n += 1
        for i, (_, r, g, b) in enumerate(PALETTE):
            for hollow in (False, True):
                save(draw(shape, (r, g, b), hollow), out, 'notch_%s_%s%02d' % (shape, 'h' if hollow else 'c', i)); n += 1
    print('%d notch sprites (+ .lowend) -> %s' % (n, out))


if __name__ == '__main__':
    main(sys.argv[1])
