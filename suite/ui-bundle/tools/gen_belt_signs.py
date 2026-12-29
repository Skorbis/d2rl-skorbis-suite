"""Skorbis UI Bundle - the signs of potions and scrolls for the belt of the Mini Views ("Tiles").

    python gen_belt_signs.py <signs.sprite> <sign_cells.inc> <out folder>

The signs are the ones of the ground labels (Skorbis QoL Bundle, tools/signs), cut out of its finished sheet: panel/skorbisqol/signs.sprite,
order in plugin/src/sign_cells.inc. Here they are pure red, the plugin gives them the colours of Belt Notches (shared/plugin/widget_tint.h).
<out folder> = the data mod's hd/global/ui/panel/skorbis: belt_sign_<code>.sprite, 41 x 41 for a cell of 45 (+ .lowend at half size).
"""
import re, struct, sys, os
from PIL import Image

CODES = ['hp%d' % i for i in range(1, 6)] + ['mp%d' % i for i in range(1, 6)] + 'rvs rvl yps wms vps tsc isc'.split()
CELL, ROW, SIZE = 96, 12, 41


def write(im, path):
    w, h = im.size; px = im.tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)


def main(sheet, cells, out):
    b = open(sheet, 'rb').read()
    w, h = struct.unpack('<II', b[8:16])
    im = Image.frombytes('RGBA', (w, h), b[40:40 + w * h * 4])
    names = re.findall(r'"([^"]+)",', open(cells, encoding='utf-8').read())
    for code in CODES:
        k = names.index(code)
        s = im.crop((k % ROW * CELL, k // ROW * CELL, k % ROW * CELL + CELL, k // ROW * CELL + CELL))
        most = max(max(p[:3]) for p in s.getdata() if p[3] > 200)
        red = Image.new('RGBA', s.size)
        red.putdata([(min(255, round(255 * max(p[:3]) / most)), 0, 0, p[3]) for p in s.getdata()])
        for size, tail in ((SIZE, ''), (SIZE // 2 + 1, '.lowend')):
            pre = red.convert('RGBa').resize((size, size), Image.LANCZOS).convert('RGBA')
            write(pre, os.path.join(out, 'belt_sign_%s%s.sprite' % (code, tail)))
    print('%d belt signs (+ .lowend) -> %s' % (len(CODES), out))


if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
