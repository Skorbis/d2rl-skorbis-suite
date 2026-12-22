"""Skorbis Safeguards Bundle - the sprites of the Extensions tab in the game's Options window.

    python gen_extensions_art.py <out folder> [--inc <settings_palette.inc>]

<out folder> = the data mod's hd/global/ui/panel/skorbissafeguards (mod.js copies the sprites into the output mod; the plugin
names them PANEL\\SkorbisSafeguards\\...). --inc: shared/plugin/settings_palette.inc, then python tools/sync_shared.py (the UI
Bundle maps colours with the same palette). Every sprite is made at
its DRAW size (the game does not stretch ImageWidget sprites), + a .lowend at half size:
  ext_tri_o / ext_tri_c               fold triangles (gold open / gold closed)
  ext_hi_tree / ext_hi_dd             tree row highlight (440 x 44, gold bar left) / dropdown row highlight (621 x 40)
  ext_line_l / ext_line_s             gold header lines, 1630 / 1140 wide
  ext_vline                           vertical divider (4 x 1060)
  ext_tr_260x60 / set_tr_90x60        transparent click areas ("Settings >", "Reset" - a button needs a sprite)
  set_sw_<nn>                         colour swatch (80 x 44) for palette colour nn (00..39)
  set_lp_pal / set_lp_palsel          colour picker (8 x 5 cells of 48) and its selection ring
Everything else on the tab is the game's own art. --inc writes the palette for the plugins (settings_palette.inc).
"""
import os, struct, sys
from PIL import Image, ImageDraw

# 40 colours = 8 columns x 5 rows ("the game's colours, no RGB typing"). Every default colour of the bundle is in it.
PALETTE = [
    # row 1 - the game's item / text colours
    ('White', 255, 255, 255), ('Grey', 113, 113, 113), ('Magic Blue', 105, 105, 255), ('Rare Yellow', 255, 255, 100),
    ('Set Green', 0, 255, 0), ('Unique Gold', 199, 179, 119), ('Crafted Orange', 255, 168, 0), ('Text Red', 255, 77, 77),
    # row 2 - reds, oranges, yellows
    ('Red', 220, 40, 40), ('Light Red', 230, 50, 50), ('Dark Red', 150, 20, 20), ('Red Orange', 255, 90, 40),
    ('Amber', 255, 191, 0), ('Thawing Yellow', 240, 210, 60), ('Dull Gold', 160, 140, 90), ('Beige', 230, 220, 180),
    # row 3 - greens and teals
    ('Green', 60, 200, 70), ('Dark Green', 0, 128, 0), ('Pale Green', 160, 230, 150), ('Lime', 170, 255, 60),
    ('Teal', 0, 165, 195), ('Cyan', 60, 220, 255), ('Pale Cyan', 165, 235, 250), ('Sea Green', 40, 160, 120),
    # row 4 - blues and purples
    ('Mana Blue', 40, 90, 230), ('Potion Blue', 50, 90, 240), ('Portal Blue', 60, 110, 255), ('Sky Blue', 135, 206, 250),
    ('Navy', 20, 40, 140), ('Purple', 174, 0, 255), ('Rejuv Purple', 170, 60, 220), ('Lavender', 180, 160, 255),
    # row 5 - light, dark, pinks
    ('Snow', 240, 240, 240), ('Silver', 192, 192, 192), ('Light Grey', 170, 170, 170), ('Dark Grey', 80, 80, 80),
    ('Pink', 255, 150, 200), ('Magenta', 220, 60, 160), ('Brown', 140, 90, 40), ('Black', 20, 20, 20),
]
assert len(PALETTE) == 40 and len({(r, g, b) for _, r, g, b in PALETTE}) == 40

GOLD = (199, 179, 119, 255); DGOLD = (176, 150, 92, 255); GOLD_DARK = (83, 71, 48)
CELL, GAP, PAD = 48, 6, 12   # palette cells (plugin PalCell / PalGap / PalPad)


def write(img, path):
    img = img.convert('RGBA'); w, h = img.size; px = img.tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)


def save(im, out, name):
    write(im, os.path.join(out, name + '.sprite'))
    write(im.resize((max(1, im.width // 2), max(1, im.height // 2)), Image.LANCZOS), os.path.join(out, name + '.lowend.sprite'))


def tri(open_, c):
    im = Image.new('RGBA', (28, 28), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    d.polygon([(4, 8), (24, 8), (14, 22)] if open_ else [(8, 4), (8, 24), (22, 14)], fill=c)
    return im


def hi(w, h, bar):
    im = Image.new('RGBA', (w, h), (52, 43, 24, 200)); d = ImageDraw.Draw(im)
    if bar: d.rectangle((0, 0, 5, h - 1), fill=GOLD)
    return im


def line(w):
    im = Image.new('RGBA', (w, 4), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    for x in range(w):   # gold, fading out at both ends like PauseMenu\Divider
        a = int(255 * min(1.0, x / 60, (w - 1 - x) / 60))
        d.point((x, 1), fill=GOLD[:3] + (a,)); d.point((x, 2), fill=DGOLD[:3] + (a // 2,))
    return im


def box(w, h, fill, edge, width, edge2=None):
    im = Image.new('RGBA', (w, h), fill); d = ImageDraw.Draw(im)
    d.rectangle((0, 0, w - 1, h - 1), outline=edge + (255,), width=width)
    if edge2: d.rectangle((width, width, w - 1 - width, h - 1 - width), outline=edge2 + (255,), width=1)
    return im


def main(out):
    os.makedirs(out, exist_ok=True)
    save(tri(True, GOLD), out, 'ext_tri_o'); save(tri(False, GOLD), out, 'ext_tri_c')
    save(hi(440, 44, True), out, 'ext_hi_tree'); save(hi(621, 40, False), out, 'ext_hi_dd')
    save(line(1630), out, 'ext_line_l'); save(line(1140), out, 'ext_line_s')
    v = Image.new('RGBA', (4, 1060), (0, 0, 0, 0)); dv = ImageDraw.Draw(v)
    for y in range(1060):
        a = int(200 * min(1.0, y / 80, (1059 - y) / 80)); dv.line((1, y, 2, y), fill=(95, 82, 55, a))
    save(v, out, 'ext_vline')
    save(Image.new('RGBA', (260, 60), (0, 0, 0, 0)), out, 'ext_tr_260x60')
    save(Image.new('RGBA', (90, 60), (0, 0, 0, 0)), out, 'set_tr_90x60')
    for i, (_, r, g, b) in enumerate(PALETTE):
        save(box(80, 44, (r, g, b, 255), (0, 0, 0), 2, (90, 80, 60)), out, 'set_sw_%02d' % i)
    pw, ph = 8 * (CELL + GAP) - GAP + 2 * PAD, 5 * (CELL + GAP) - GAP + 2 * PAD + 60
    p = box(pw, ph, (16, 14, 11, 248), GOLD[:3], 3, GOLD_DARK); d = ImageDraw.Draw(p)
    for i, (_, r, g, b) in enumerate(PALETTE):
        x = PAD + (i % 8) * (CELL + GAP); y = PAD + (i // 8) * (CELL + GAP)
        d.rectangle((x, y, x + CELL - 1, y + CELL - 1), fill=(r, g, b, 255), outline=(0, 0, 0, 255), width=2)
    save(p, out, 'set_lp_pal')
    ring = Image.new('RGBA', (CELL + 10, CELL + 10), (0, 0, 0, 0)); d = ImageDraw.Draw(ring)
    d.rectangle((0, 0, CELL + 9, CELL + 9), outline=(255, 240, 180, 255), width=3)
    save(ring, out, 'set_lp_palsel')


def write_inc(path):
    with open(path, 'w', newline='\n') as f:
        f.write('// Generated by tools/gen_extensions_art.py - the colour palette of the Extensions tab (8 x 5).\n')
        for name, r, g, b in PALETTE:
            f.write('{"%s", %d, %d, %d},\n' % (name, r, g, b))


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1])
    if '--inc' in sys.argv:
        write_inc(sys.argv[sys.argv.index('--inc') + 1])
