# Status HUD slot art: gold box frame (from the ring box of the shared-stone inventory art), timer bars, bar back.
# Usage: python make_buffhud_art.py <inventory background png> <out folder>. (red_tint is written too; the layout does not use it.)
import struct, sys
from PIL import Image
SRC = sys.argv[1]; OUT = sys.argv[2]
def write_sprite(img, path):
    img = img.convert('RGBA'); w, h = img.size; px = img.tobytes()
    open(path, 'wb').write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)
def pair(img, base):
    write_sprite(img, f'{OUT}/{base}.sprite')
    write_sprite(img.resize((max(1, img.width // 2), max(1, img.height // 2)), Image.LANCZOS), f'{OUT}/{base}.lowend.sprite')
    img.save(f'{OUT}/{base}.png')
inv = Image.open(SRC).convert('RGBA')
box = inv.crop((330, 767, 471, 886))          # ring box, outer gold line (141x119)
def nine(src, w, h, b):
    W, H = src.size; out = Image.new('RGBA', (w, h))
    xs = [(0, b, 0, b), (b, W - b, b, w - b), (W - b, W, w - b, w)]
    ys = [(0, b, 0, b), (b, H - b, b, h - b), (H - b, H, h - b, h)]
    for sx0, sx1, dx0, dx1 in xs:
        for sy0, sy1, dy0, dy1 in ys:
            out.paste(src.crop((sx0, sy0, sx1, sy1)).resize((dx1 - dx0, dy1 - dy0), Image.LANCZOS), (dx0, dy0))
    return out
frame = nine(box, 137, 137, 14).resize((96, 96), Image.LANCZOS)
# clear the middle: the icon (78x78 at 9,9) covers it; keep a 9 px rim
px = frame.load()
for y in range(10, 86):
    for x in range(10, 86):
        px[x, y] = (0, 0, 0, 0)
pair(frame, 'slot_frame')
bar = lambda c: Image.new('RGBA', (4, 7), c)
cap = lambda c: Image.new('RGBA', (1, 7), c)
for name, c in [('gold', (214, 182, 104, 255)), ('red', (205, 45, 35, 255)), ('grey', (150, 150, 162, 255))]:
    pair(bar(c), f'bar_{name}_mid'); pair(cap(c), f'bar_{name}_cap')
pair(Image.new('RGBA', (72, 7), (0, 0, 0, 190)), 'bar_back')
# debuff tint over the 78x78 icon (layout units): red, see-through, a stronger 2 px rim
tint = Image.new('RGBA', (78, 78), (190, 20, 20, 115))
tp = tint.load()
for y in range(78):
    for x in range(78):
        if x < 2 or y < 2 or x > 75 or y > 75: tp[x, y] = (220, 30, 30, 230)
pair(tint, 'red_tint')
print('ok')
