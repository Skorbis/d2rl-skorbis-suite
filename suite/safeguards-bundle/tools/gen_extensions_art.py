"""Skorbis Safeguards Bundle - the sprites of the Extensions tab in the game's Options window.

    python gen_extensions_art.py <out folder> [--inc <settings_palette.inc>]
    python gen_extensions_art.py <out folder> --window      only the colour window (UI Bundle: hd/global/ui/panel/skorbis, for the page notes of the stash)

<out folder> = the data mod's hd/global/ui/panel/skorbissafeguards (mod.js copies the sprites into the output mod; the plugin
names them PANEL\\SkorbisSafeguards\\...). --inc: shared/plugin/settings_palette.inc, then python tools/sync_shared.py (the UI
Bundle maps colours with the same palette). Every sprite is made at
its DRAW size (the game does not stretch ImageWidget sprites), + a .lowend at half size:
  ext_tri_o / ext_tri_c               fold triangles (gold open / gold closed)
  ext_hi_tree / ext_hi_dd             tree row highlight (440 x 44, gold bar left) / dropdown row highlight (621 x 40)
  ext_line_l / ext_line_s             gold header lines, 1630 / 1140 wide
  ext_vline                           vertical divider (4 x 1060)
  ext_tr_260x60 / set_tr_90x60        transparent click areas ("Settings >", "Reset" - a button needs a sprite)
  set_sw                              red colour box (80 x 44): the plugin turns it into the colour of the setting
  set_cp_bg                           the colour window: frame, palette cells, number boxes, arrows, buttons (1060 x 560)
  set_cp_btn / set_cp_field           the button under the pointer / the field of the note (stash only)
  set_cp_sel / set_cp_hov             ring round the chosen cell / the cell under the mouse
  set_cp_bar / set_cp_ramp            a slider's ground, all red / red growing from clear to full: coloured by the plugin = a colour run
  set_cp_knob / set_cp_big            the slider's knob / the red boxes "before" and "now" (coloured by the plugin)
Everything else on the tab is the game's own art. --inc writes the palette for the plugins (settings_palette.inc).
"""
import os, struct, sys
from PIL import Image, ImageDraw

# The palette of the colour window, 8 in a row. GAME = the colours the game's own text can have (console "color_test": 39 names, these are
# the 22 that look different, by its names, values read from the screen); MORE = ours, every default colour of the bundles is in one of the two.
GAME = [
    ('White', 255, 255, 255), ('Light Gray', 240, 240, 240), ('Dark Gray', 105, 105, 105), ('Black', 14, 14, 14),
    ('Red', 255, 77, 77), ('Soft Red', 208, 62, 62), ('Red Orange', 255, 0, 0), ('Orange', 255, 168, 0),
    ('Yellow', 255, 255, 100), ('Pale Gold', 208, 194, 125), ('Gold', 199, 179, 119), ('Beige', 238, 214, 141),
    ('Bright Green', 0, 255, 0), ('Green', 0, 200, 0), ('Dark Green', 0, 128, 0), ('Cyan', 6, 165, 221),
    ('Sky Blue', 130, 197, 255), ('Blue', 110, 110, 255), ('Lavender', 170, 170, 255), ('Violet', 154, 72, 252),
    ('Purple', 174, 0, 255), ('Pink', 255, 128, 255),
]
MORE = [
    ('Potion Red', 220, 40, 40), ('Scroll Red', 230, 50, 50), ('Dark Red', 150, 20, 20), ('Flame', 255, 90, 40),
    ('Amber', 255, 191, 0), ('Thawing Yellow', 240, 210, 60), ('Old Gold', 160, 140, 90), ('Cream', 230, 220, 180),
    ('Antidote Green', 60, 200, 70), ('Pale Green', 160, 230, 150), ('Lime', 170, 255, 60), ('Sea Green', 40, 160, 120),
    ('Teal', 0, 165, 195), ('Ice Blue', 60, 220, 255), ('Pale Cyan', 165, 235, 250), ('Navy', 20, 40, 140),
    ('Potion Blue', 50, 90, 240), ('Portal Blue', 60, 110, 255), ('Rejuvenation Purple', 170, 60, 220), ('Magenta', 220, 60, 160),
    ('Rose', 255, 150, 200), ('Brown', 140, 90, 40), ('Silver', 192, 192, 192), ('Ash', 80, 80, 80),
]
PALETTE = GAME + MORE
assert len(GAME) == 22 and len(MORE) == 24 and len({c[1:] for c in PALETTE}) == len({c[0] for c in PALETTE}) == 46

RED = (255, 0, 0, 255)   # what the plugin turns into any colour (shared/plugin/widget_tint.h)
GOLD = (199, 179, 119, 255); DGOLD = (176, 150, 92, 255); GOLD_DARK = (83, 71, 48)
# the colour window, units from its corner (= options_colour.inc)
CP_W, CP_H, CP_CELL, CP_PITCH, CP_GX, CP_GY1, CP_GY2 = 1060, 560, 44, 52, 34, 130, 328
CP_BX, CP_BW, CP_BY, CP_STEP, CP_BH, CP_NX, CP_NW = 566, 340, 163, 66, 22, 940, 98
CP_BTN = (500, 490, 180)   # the first button, the way to the next one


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


def button(lit):   # Default, Cancel, OK
    return box(166, 46, (70, 62, 46, 255) if lit else (38, 36, 33, 255), GOLD[:3] if lit else (120, 100, 60), 2)


def window(out):   # the colour window
    os.makedirs(out, exist_ok=True)
    p = box(CP_W, CP_H, (16, 14, 11, 255), GOLD[:3], 3, GOLD_DARK)
    ln = line(CP_W - 60); p.alpha_composite(ln, (30, 75))
    d = ImageDraw.Draw(p)
    for cells, top in ((GAME, CP_GY1), (MORE, CP_GY2)):
        for i, (_, r, g, b) in enumerate(cells):
            x = CP_GX + (i % 8) * CP_PITCH; y = top + (i // 8) * CP_PITCH
            d.rectangle((x, y, x + CP_CELL - 1, y + CP_CELL - 1), fill=(r, g, b, 255), outline=(0, 0, 0, 255), width=2)
            d.rectangle((x - 1, y - 1, x + CP_CELL, y + CP_CELL), outline=(58, 51, 38, 255))   # black stays visible
    for k in range(3):
        cy = CP_BY + k * CP_STEP
        for pts in (((CP_BX - 12, cy - 13), (CP_BX - 12, cy + 13), (CP_BX - 28, cy)), ((CP_BX + CP_BW + 12, cy - 13), (CP_BX + CP_BW + 12, cy + 13), (CP_BX + CP_BW + 28, cy))):
            d.polygon(pts, fill=(214, 160, 60, 255), outline=(90, 60, 20, 255))
        d.rectangle((CP_BX - 3, cy - CP_BH // 2 - 3, CP_BX + CP_BW + 2, cy + CP_BH // 2 + 2), fill=(0, 0, 0, 255), outline=GOLD_DARK + (255,), width=2)
        d.rectangle((CP_NX, cy - 21, CP_NX + CP_NW, cy + 21), fill=(5, 5, 5, 255), outline=GOLD_DARK + (255,), width=2)
    for k in range(3): p.paste(button(False), (CP_BTN[0] + k * CP_BTN[2], CP_BTN[1]))
    save(p, out, 'set_cp_bg')
    save(button(True), out, 'set_cp_btn')
    save(box(356, 70, (5, 5, 5, 255), GOLD_DARK, 2), out, 'set_cp_field')
    for name, c in (('set_cp_sel', (255, 240, 180, 255)), ('set_cp_hov', (170, 150, 105, 255))):
        ring = Image.new('RGBA', (CP_CELL + 10, CP_CELL + 10), (0, 0, 0, 0))
        ImageDraw.Draw(ring).rectangle((0, 0, CP_CELL + 9, CP_CELL + 9), outline=c, width=3)
        save(ring, out, name)
    save(Image.new('RGBA', (CP_BW, CP_BH), RED), out, 'set_cp_bar')
    ramp = Image.new('RGBA', (CP_BW, CP_BH)); ramp.putdata([(255, 0, 0, round(255 * x / (CP_BW - 1))) for _ in range(CP_BH) for x in range(CP_BW)])
    save(ramp, out, 'set_cp_ramp')
    knob = Image.new('RGBA', (18, 40), (196, 150, 62, 255)); d = ImageDraw.Draw(knob)
    d.rectangle((0, 0, 17, 39), outline=(50, 34, 12, 255), width=3); d.rectangle((5, 6, 6, 33), fill=(245, 215, 140, 255)); d.rectangle((11, 6, 12, 33), fill=(130, 92, 34, 255))
    save(knob, out, 'set_cp_knob')
    save(box(256, 80, RED, (0, 0, 0), 2), out, 'set_cp_big')


def main(out):
    window(out)
    save(tri(True, GOLD), out, 'ext_tri_o'); save(tri(False, GOLD), out, 'ext_tri_c')
    save(hi(440, 44, True), out, 'ext_hi_tree'); save(hi(621, 40, False), out, 'ext_hi_dd')
    save(line(1630), out, 'ext_line_l'); save(line(1140), out, 'ext_line_s')
    v = Image.new('RGBA', (4, 1060), (0, 0, 0, 0)); dv = ImageDraw.Draw(v)
    for y in range(1060):
        a = int(200 * min(1.0, y / 80, (1059 - y) / 80)); dv.line((1, y, 2, y), fill=(95, 82, 55, a))
    save(v, out, 'ext_vline')
    save(Image.new('RGBA', (260, 60), (0, 0, 0, 0)), out, 'ext_tr_260x60')
    save(Image.new('RGBA', (90, 60), (0, 0, 0, 0)), out, 'set_tr_90x60')
    save(box(80, 44, RED, (0, 0, 0), 2), out, 'set_sw')


def write_inc(path):
    with open(path, 'w', newline='\n') as f:
        f.write('// Generated by tools/gen_extensions_art.py - the palette of the colour window in Options > Extensions: the first PaletteGame = what text of the game can have.\n')
        for name, r, g, b in PALETTE:
            f.write('{"%s", %d, %d, %d},\n' % (name, r, g, b))


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    (window if '--window' in sys.argv else main)(sys.argv[1])
    if '--inc' in sys.argv:
        write_inc(sys.argv[sys.argv.index('--inc') + 1])
