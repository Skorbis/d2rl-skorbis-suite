"""Skorbis UI Bundle - the Mini Views sprites.

Writes into <out folder> (= the data mod's hd/global/ui/panel/skorbis; mod.js copies them into the output mod):
  minigrid_<view>          gold frame + dark cell lines (transparent cells); views charm_<w>x<h> (the 6 Charm Inventory
                           sizes 5x4 10x4 6x6 10x6 10x8 10x12), inv 10x6, cube 6x6, belt1..belt4
  minigrid_own_<view>      the same with a black frame, for a frame in an own colour (setting "Frame colour")
  miniframe_<view>         only the frame in pure red, the plugin gives it the colour; the rim is see-through = the dark shade on the black
  minifill_<view>_<a>      dark see-through fill for the cell area, a = 4, 6, 7, 8, 9, 10 (alpha 40 % .. 100 %)
  miniveil_<view>          35 % dark veil over the item pictures ("Dim pictures")
  minitint_<w>x<h>         dark blue item background, w 1..2, h 1..4
  minitile_<q>_<w>x<h>     "Tiles" style: quality-coloured box instead of the picture (unique, set, rare, magic, crafted, normal)
(+ .lowend at half size). Full size: one layout unit = one sprite pixel (the game does not stretch ImageWidget sprites).
Cell 45, frame 4 = mini_views.cpp CellU / FrameU.
Usage: python gen_miniview_sprites.py <out folder>
"""
import os, struct, sys
from PIL import Image, ImageDraw

CELL, FRAME = 45, 4
FILL_LEVELS = (4, 6, 7, 8, 9, 10)
GOLD, GOLD_DARK = (144, 127, 83), (83, 71, 48)
VEIL = 0.35   # "Dim pictures" veil
LINE = tuple(round(c / (1 - VEIL)) for c in (66, 65, 54))   # inner lines brightened: under the veil they look as before
FILL = (7, 6, 9)
QUAL = {'unique': (199, 179, 119), 'set': (60, 220, 60), 'rare': (255, 255, 100), 'magic': (105, 105, 255),
        'crafted': (255, 160, 40), 'normal': (154, 154, 154)}
TINT, TINT_EDGE = (15, 4, 31), (34, 22, 52)

def write(img, path):
    img = img.convert('RGBA'); w, h = img.size; px = img.tobytes()
    open(path, 'wb').write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)

def save(im, out, name):
    write(im, os.path.join(out, name + '.sprite'))
    write(im.resize((max(1, im.width // 2), max(1, im.height // 2)), Image.LANCZOS), os.path.join(out, name + '.lowend.sprite'))

def grid(cols, rows, own=False):
    w, h = cols * CELL + 2 * FRAME, rows * CELL + 2 * FRAME
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    for c in range(1, cols):   # inner cell lines, 2 px centred on the cell borders
        x = FRAME + c * CELL
        d.rectangle((x - 1, FRAME, x, h - FRAME - 1), fill=LINE + (255,))
    for r in range(1, rows):
        y = FRAME + r * CELL
        d.rectangle((FRAME, y - 1, w - FRAME - 1, y), fill=LINE + (255,))
    if own:
        d.rectangle((0, 0, w - 1, h - 1), outline=(0, 0, 0, 255), width=FRAME)
        return im
    d.rectangle((0, 0, w - 1, h - 1), outline=GOLD_DARK + (255,), width=FRAME)       # frame: dark rim, gold body
    d.rectangle((1, 1, w - 2, h - 2), outline=GOLD + (255,), width=FRAME - 2)
    return im

def red_frame(cols, rows):
    w, h = cols * CELL + 2 * FRAME, rows * CELL + 2 * FRAME
    im = Image.new('RGBA', (w, h), (255, 0, 0, 0)); d = ImageDraw.Draw(im)
    d.rectangle((0, 0, w - 1, h - 1), outline=(255, 0, 0, 147), width=FRAME)   # 147 / 255 = GOLD_DARK / GOLD
    d.rectangle((1, 1, w - 2, h - 2), outline=(255, 0, 0, 255), width=FRAME - 2)
    return im

def main(out):
    os.makedirs(out, exist_ok=True)
    views = {'charm_%dx%d' % cr: cr for cr in ((5, 4), (10, 4), (6, 6), (10, 6), (10, 8), (10, 12))}
    views.update({'inv': (10, 6), 'cube': (6, 6)})
    for r in range(1, 5): views['belt%d' % r] = (4, r)
    for name, (c, r) in views.items():
        save(grid(c, r), out, 'minigrid_' + name)
        save(grid(c, r, True), out, 'minigrid_own_' + name)
        save(red_frame(c, r), out, 'miniframe_' + name)
        save(Image.new('RGBA', (c * CELL, r * CELL), FILL + (round(255 * VEIL),)), out, 'miniveil_' + name)
        for a in FILL_LEVELS:
            save(Image.new('RGBA', (c * CELL, r * CELL), FILL + (round(255 * a / 10),)), out, 'minifill_%s_%d' % (name, a))
    for w in (1, 2):
        for h in (1, 2, 3, 4):
            im = Image.new('RGBA', (w * CELL - 4, h * CELL - 4), TINT + (235,))
            ImageDraw.Draw(im).rectangle((0, 0, im.width - 1, im.height - 1), outline=TINT_EDGE + (255,), width=1)
            save(im, out, 'minitint_%dx%d' % (w, h))
            for q, rgb in QUAL.items():
                t = Image.new('RGBA', (w * CELL - 4, h * CELL - 4), rgb + (115,))
                ImageDraw.Draw(t).rectangle((0, 0, t.width - 1, t.height - 1), outline=rgb + (235,), width=2)
                save(t, out, 'minitile_%s_%dx%d' % (q, w, h))

if __name__ == '__main__':
    main(sys.argv[1])
