"""Skorbis QoL Bundle - the art of the Armory window, made from the Skorbis stash art and the player's own game files.

    python gen_armory_art.py <out folder> --ui <...\\SkorbisUIBundle\\hd\\global\\ui\\panel\\skorbis> --hd <extracted game data>\\hd [--buttons <folder>]

<out folder> = the data mod's hd/global/ui/panel/skorbisqol. Copies under our own names, so the window works without the UI Bundle:
  armory_bg          the shared stash page with the stone plate of the Chronicle tab over its cells (ends above the page bar)
  armory_pad_plate   with a controller: the same stone down to the frame; _frame = the post between the windows further right, _top = the title bar over
                     our window, _bar = the line with the buttons, all three pieces of the game's plate. armory_empty: a button that shows nothing
  armory_side        the top of the side bar
  armory_tab / _on   the two frames of the five-tab bar
  armory_page_up     the small gold triangle over the page bar: there is a list
  armory_doll        the piece of our inventory window (UI Bundle) with the places for the worn gear, a thin frame around it
  armory_no<n>       plain stone over place n of it, for the page Mercenaries; 4 and 5 lie over the room for the weapon set buttons
  armory_eth<n>      the ground of place n, half see-through, over an ethereal piece
  armory_tree        one skill tree of the page Skills: the game's stone, a plate for the name; _cell = frame of an icon and the box for its points, _keys = the row below, _ring = around a skill on a mouse button (red: tinted),
                     _arrow1 to 4 = down 1 to 4 rows, _arrow_r / _l = slanted, for the next row (1) and further (2), _arrow_s = without a point
  armory_socket      a socket of a worn piece: dark ground, ring in pure red (the plugin gives it the colour of the option "Always Show Sockets"); _soft = for the
                     piece under the pointer when that option is off, as faint as the game's own
  armory_rule<w>     a thin gold line that fades to both ends
  armory_cp_<part>   the colour window (gen_extensions_art.py of the Safeguards Bundle), _field = the field of the name
  al26_ / al21_<hex> the letters in pure red (gen_note_letters.py of the UI Bundle), for the names of the tabs in any colour
  armory_button ...  with --buttons: the pictures of the button (five: the last one is its rest on the stash; <name>.5.sprite is taken first)
Each with its .lowend.sprite. Sprites are not in git (.gitignore). Needs Pillow.
"""
import argparse
import os
import shutil
import struct

from PIL import Image, ImageDraw

ap = argparse.ArgumentParser()
ap.add_argument('out')
ap.add_argument('--ui', required=True)
ap.add_argument('--hd', required=True)
ap.add_argument('--buttons')
a = ap.parse_args()
os.makedirs(a.out, exist_ok=True)


def read(path, frame=0):
    with open(path, 'rb') as f:
        b = f.read()
    _, fw, w, h = struct.unpack('<HHII', b[4:16])
    return Image.frombytes('RGBA', (w, h), b[40:40 + w * h * 4]).crop((frame * fw, 0, (frame + 1) * fw, h))


def write(im, path):
    px = im.convert('RGBA').tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, im.width, im.width, im.height, 0, 1, 0, 0, len(px), 4) + px)


def save(im, name):
    write(im, os.path.join(a.out, name + '.sprite'))
    write(im.resize((max(1, im.width // 2), max(1, im.height // 2)), Image.LANCZOS), os.path.join(a.out, name + '.lowend.sprite'))


def own(name, frame=0):
    return read(os.path.join(a.ui, name + '.sprite'), frame)


def stone(bottom):
    """The shared stash page with the stone plate from y 229 to `bottom`: its own lower edge stays, the middle is made longer."""
    bg, plate, top, edge = own('stash_shared'), own('ch_plate'), 229, 14
    body = plate.crop((0, 0, plate.width, min(plate.height - edge, bottom - edge - top)))
    bg.alpha_composite(body, (83, top))
    rest = bottom - edge - (top + body.height) + 20
    bg.alpha_composite(plate.crop((0, 300, plate.width, 300 + rest)), (83, top + body.height - 20))
    bg.alpha_composite(plate.crop((0, plate.height - edge, plate.width, plate.height)), (83, bottom - edge))
    return bg


save(stone(1414), 'armory_bg')
# with a controller: the stone from the tabs down to the frame, on the game's plate for two windows (the second picture of its sprite)
save(stone(1561).crop((83, 153, 1661, 1561)), 'armory_pad_plate')
game = read(os.path.join(a.hd, 'global', 'ui', 'controller', 'panel', 'mainpanelbg.sprite'), 1)
SHIFT = 233                                            # so much further right stands the post between the windows, as beside our stash
frame = Image.new('RGBA', (1660, 1546))
for y0, y1 in ((100, 176), (1574, 1645)):              # above and below: a plain piece over the old joint, then the joint at the new place
    for x0, x1, x in ((1130, 1390, 1130), (1130, 1390, 1390), (1390, 1500, 1390 + SHIFT)):
        frame.paste(game.crop((x0, y0, x1, y1)), (x - 74, y0 - 100))
frame.paste(game.crop((1418, 170, 1464, 1580)), (1418 - 74 + SHIFT, 70))
save(frame, 'armory_pad_frame')
save(game.crop((0, 1661, 2880, 1763)), 'armory_pad_bar')
save(Image.new('RGBA', (8, 8)), 'armory_empty')
save(own('stash_sidebartop'), 'armory_side')
save(own('stash_tabs5', 0), 'armory_tab')
save(own('stash_tabs5', 1), 'armory_tab_on')
save(own('ss_belt'), 'armory_page_up')

# the worn gear: the same place of our own inventory window, and of our mercenary window, which has the same stone without the places a mercenary does not need
def window(name):
    out = own(name).crop((81, 172, 1081, 896))
    ImageDraw.Draw(out).rectangle((0, 0, 999, 723), outline=(92, 82, 64, 255), width=3)
    return out


doll, bare = window('inventory_background'), window('merc_panel_ui')
save(doll, 'armory_doll')
# plain stone over place n on the page Mercenaries: left, top, right, bottom on the doll (= COVERS in mod.js). 4 and 5: the room for the buttons of the weapon sets
for body, box in ((2, (609, 164, 764, 330)), (6, (245, 583, 389, 721)), (7, (609, 583, 757, 721)), (8, (389, 583, 609, 721)), (9, (757, 478, 997, 721)), (10, (3, 478, 245, 721)),
                  (4, (3, 3, 262, 64)), (5, (750, 3, 997, 64))):
    save(bare.crop(box), 'armory_no%d' % body)
# over an ethereal piece: the ground of its place once more, so strong that 45 % of the piece is left, as in the inventory (a picture can not be made see-through)
for body, (x, y, w, h) in ((1, (392, 16, 215, 213)), (3, (392, 256, 215, 314)), (4, (16, 61, 217, 412)), (5, (769, 61, 217, 412)), (8, (392, 595, 215, 118)), (9, (769, 498, 217, 215)), (10, (16, 498, 217, 215))):
    im = doll.crop((x, y, x + w, y + h))               # = SLOTS in mod.js
    im.putalpha(140)
    save(im, 'armory_eth%d' % body)

# ---- the page Skills: the game's own skill tree art in our places. TREE: icons of 92, 160 and 130 apart, the first at 20, 104 of a tree of 504 x 872 (= page 5 in mod.js)
trees = os.path.join(a.hd, 'global', 'ui', 'spells', 'skill_trees')
raw, wall = read(os.path.join(trees, 'baskilltree.sprite')), read(os.path.join(trees, 'panel_skilltreebg.sprite'))
tree = wall.crop((60, 130, 564, 1002))
tree.paste(raw.crop((300, 3, 592, 86)).resize((504, 84), Image.LANCZOS).convert('RGB'), (0, 0))          # the plate for its name = a tab that is not open
shade, draw = Image.new('RGBA', tree.size), None
draw = ImageDraw.Draw(shade)
for i in range(14):                                    # the wall lies deeper than its frame
    draw.rectangle((7 + i, 91 + i, 496 - i, 864 - i), outline=(0, 0, 0, 150 - i * 11))
for box, edge in (((0, 0, 503, 871), (0, 0, 0)), ((1, 1, 502, 870), (62, 57, 50)), ((2, 2, 501, 869), (92, 82, 66)), ((3, 3, 500, 868), (92, 82, 66)), ((4, 4, 499, 867), (52, 47, 40)), ((5, 5, 498, 866), (14, 13, 12)),
                  ((6, 6, 497, 865), (14, 13, 12))):
    draw.rectangle(box, outline=edge + (255,))
for y, edge in ((84, (14, 13, 12)), (85, (52, 47, 40)), (86, (92, 82, 66)), (87, (92, 82, 66)), (88, (52, 47, 40)), (89, (14, 13, 12)), (90, (14, 13, 12))):
    draw.line((5, y, 498, y), fill=edge + (255,))
tree.alpha_composite(shade)
save(tree, 'armory_tree')

row = Image.new('RGBA', (1536, 156))                   # below the trees, for the skill bindings
for i in range(2):
    row.paste(wall.crop((128, 700, 896, 856)).transpose(Image.FLIP_LEFT_RIGHT) if i else wall.crop((128, 700, 896, 856)), (i * 768, 0))
row.paste(raw.crop((320, 3, 572, 86)).resize((1536, 84), Image.LANCZOS).crop((0, 0, 1536, 40)).convert('RGB'), (0, 0))
dark = Image.new('RGBA', row.size)
line = ImageDraw.Draw(dark)
for i in range(8):
    line.rectangle((7 + i, 47 + i, 1528 - i, 148 - i), outline=(0, 0, 0, 120 - i * 14))
for i, edge in enumerate(((0, 0, 0), (62, 57, 50), (92, 82, 66), (92, 82, 66), (52, 47, 40), (14, 13, 12), (14, 13, 12))):
    line.rectangle((i, i, 1535 - i, 155 - i), outline=edge + (255,))
    line.line((5, 40 + i, 1530, 40 + i), fill=((14, 13, 12), (52, 47, 40), (92, 82, 66), (92, 82, 66), (52, 47, 40), (14, 13, 12), (14, 13, 12))[i] + (255,))
row.alpha_composite(dark)
save(row, 'armory_keys')
ring = Image.new('RGBA', (100, 100))                   # around a skill on a mouse button: pure red, the plugin gives it the player's colour
for i in range(5):
    ImageDraw.Draw(ring).rectangle((i, i, 99 - i, 99 - i), outline=(255 if i in (1, 2, 3) else 120, 0, 0, 255))
save(ring, 'armory_ring')

cell = Image.new('RGBA', (152, 107))
cell.alpha_composite(raw.crop((262, 214, 324, 276)).resize((44, 44), Image.LANCZOS), (107, 56))           # the box for the points, beside the lower corner
around = raw.crop((110, 126, 260, 276))
around.paste((0, 0, 0, 0), (0, 146, 150, 150))         # the arrow below starts here
cell.alpha_composite(around.resize((107, 107), Image.LANCZOS), (0, 0))
save(cell, 'armory_cell')

shaft, point = raw.crop((165, 470, 205, 610)), raw.crop((150, 622, 222, 662))


def arrow(length, tip=True):
    """An arrow of the game, 50 wide, straight down."""
    out, end = Image.new('RGBA', (50, length)), point.resize((50, 28), Image.LANCZOS)
    if length > 28 or not tip:
        out.paste(shaft.resize((28, length - (24 if tip else 0)), Image.LANCZOS), (11, 0))
    if tip:
        out.paste(end, (0, length - 28), end)
    strong = out.getchannel('A').point(lambda v: min(255, round(v * 1.25)))
    out.putalpha(strong)
    return out


for down in range(1, 5):
    save(arrow(down * 130 - 105), 'armory_arrow%d' % down)
save(arrow(50, False), 'armory_arrow_s')
for name, size, length in (('1', 84, 100), ('2', 128, 161)):    # slanted: its point in the lower corner of a square, the other end cut at the upper one
    big = Image.new('RGBA', (400, 400))
    big.paste(arrow(length), (200 - 25, 200 - length))
    turned = big.rotate(45, resample=Image.BICUBIC, center=(200, 200)).crop((200 - size + 4, 200 - size + 4, 204, 204))
    save(turned, 'armory_arrow_r' + name)
    save(turned.transpose(Image.FLIP_LEFT_RIGHT), 'armory_arrow_l' + name)

for name, colour, edge, ground in (('armory_socket', (255, 0, 0), 204, 102), ('armory_socket_soft', (214, 178, 128), 110, 64)):
    big, side = Image.new('RGBA', (784, 784), colour + (0,)), 784
    far, half = side * .44, side * .018
    ImageDraw.Draw(big).ellipse((392 - far, 392 - far, 392 + far, 392 + far), fill=(0, 0, 0, ground))
    ImageDraw.Draw(big).ellipse((392 - far - half, 392 - far - half, 392 + far + half, 392 + far + half), outline=colour + (edge,), width=round(2 * half))
    save(big.resize((98, 98), Image.LANCZOS), name)

for w in (460, 660, 700, 880):
    line = Image.new('RGBA', (w, 2))
    for x in range(w):
        for y in (0, 1):
            line.putpixel((x, y), (150, 132, 86, round(255 * min(1, min(x, w - x) / (w * .22)))))
    save(line, 'armory_rule%d' % w)

for part in ('bg', 'bar', 'ramp', 'knob', 'btn', 'sel', 'hov'):
    for end in ('.sprite', '.lowend.sprite'):
        shutil.copyfile(os.path.join(a.ui, 'set_cp_' + part + end), os.path.join(a.out, 'armory_cp_' + part + end))
field = Image.new('RGBA', (522, 70), (5, 5, 5, 255))
ImageDraw.Draw(field).rectangle((0, 0, 521, 69), outline=(83, 71, 48, 255), width=3)
save(field, 'armory_cp_field')

for size in (26, 21):
    for code in range(33, 127):
        for end in ('.sprite', '.lowend.sprite'):
            shutil.copyfile(os.path.join(a.ui, 'nl%d_%02x%s' % (size, code, end)), os.path.join(a.out, 'al%d_%02x%s' % (size, code, end)))
if a.buttons:
    for name in ('armory_button', 'armory_button_framed'):
        for end in ('.sprite', '.lowend.sprite'):
            five = os.path.join(a.buttons, name + '.5' + end)
            shutil.copyfile(five if os.path.exists(five) else os.path.join(a.buttons, name + end), os.path.join(a.out, name + end))
print('armory art:', len([f for f in os.listdir(a.out) if 'lowend' not in f]), 'sprites ->', a.out)
