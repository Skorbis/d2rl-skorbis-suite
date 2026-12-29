"""Skorbis Merc Bundle + UI Bundle - art of the mercenary window with a controller (shared/d2rmm/merc_window.js buildPad, d2rmm/mod.js controllerWindow).

    python make_controller_doll.py <game ui folder> <out folder>

<game ui folder> = hd/global/ui of the game (3.4.95032), read out of its storage; not in this repository.
<out folder>     = a folder for the two panel folders: skorbis/pad_merc goes into both data mods, skorbismerc/merc_pad_box_* into the Merc Bundle.
  pad_merc             the game's window in its own size: the slots stand closer together and higher, the bar with the name is lower, five rows of
                       values on both sides, room for the bar "Merc 2 / 5" at the bottom
  merc_pad_box_<slot>  the box of one extra slot, drawn on top when that slot is on
+ a .lowend at half size each. The boxes are the ones of the player's own inventory with a controller. Nothing is stretched.
"""
import os
import struct
import sys

from PIL import Image, ImageOps

SLOTS = {        # slot -> (x, y) in the window (= merc_window.js and mod.js), (x, y, w, h) of the same slot in the inventory's picture
    'right_arm': ((179, 50), (28, 143, 196, 392)), 'left_arm': ((931, 50), (798, 145, 196, 392)),
    'head': ((553, 26), (411, 16, 196, 196)), 'torso': ((553, 246), (411, 238, 196, 294)),
    'gloves': ((179, 466), (28, 560, 196, 196)), 'feet': ((931, 466), (798, 558, 196, 196)),
    'belt': ((553, 564), (410, 558, 196, 98)), 'rring': ((415, 564), (264, 560, 98, 98)),
    'lring': ((789, 564), (661, 560, 98, 98)), 'neck': ((789, 191), (655, 178, 98, 98)),
}
ALWAYS = ('right_arm', 'left_arm', 'head', 'torso')
EDGE = (13, 11, 13, 13)                 # the frame around a slot: left, top, right, bottom
STONE = (4390, 188)                     # the stone of the right side in the game's plate (mainpanelbg)
BAND, ROW, STEP = 682, 876, 88          # top of the bar with the name, first row of values, step


def read_sprite(path):
    with open(path + '.sprite', 'rb') as f:
        data = f.read()
    _, _, _, w, h = struct.unpack_from('<4sHHII', data, 0)
    return Image.frombytes('RGBA', (w, h), data[0x28:0x28 + w * h * 4])


def write_sprite(img, path):
    w, h = img.size
    px = img.tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)


def save(img, out, name):
    img = img.crop((0, 0, img.width + 1 & ~1, img.height + 1 & ~1))
    write_sprite(img, f'{out}/{name}.sprite')
    write_sprite(img.resize((img.width // 2, img.height // 2), Image.LANCZOS), f'{out}/{name}.lowend.sprite')


def box_of(inventory, name):
    x, y, w, h = SLOTS[name][1]
    return inventory.crop((x - EDGE[0], y - EDGE[1], x + w + EDGE[2], y + h + EDGE[3]))


def window(game):
    old = read_sprite(f'{game}/controller/panel/hirelinginventory/v2/hirelinginventorybg')
    plate = read_sprite(f'{game}/controller/panel/mainpanelbg')
    inventory = read_sprite(f'{game}/controller/panel/inventorypanel/v2/inventorybg')
    new = Image.new('RGBA', old.size)
    rows = lambda top, bottom: old.crop((0, top, old.width, bottom))
    # the stone behind the slots: the rim is the window's, the stone the one of the plate, so nothing of the old boxes is left
    new.paste(rows(0, 624), (0, 0))
    new.paste(rows(624 - (BAND - 624), 624), (0, 624))
    new.paste(plate.crop((STONE[0] + 14, STONE[1] + 14, STONE[0] + 14 + old.width - 30, STONE[1] + BAND)), (15, 14))
    for name in ALWAYS:
        (x, y), _ = SLOTS[name]
        new.alpha_composite(box_of(inventory, name), (x - EDGE[0], y - EDGE[1]))
    # the bar with the name, 39 rows less
    y = BAND
    for top, bottom in ((629, 650), (672, 785), (802, 848)):
        new.paste(rows(top, bottom), (0, y))
        y += bottom - top
    # the values: plain stone, five rows of the game's boxes, plain stone. The fifth box on the right is the fourth once more
    new.paste(rows(848, 848 + ROW - y), (0, y))
    for i, top in enumerate((894, 985, 1079, 1173, 1271)):
        new.paste(rows(top - 8 if i else top, top + STEP - 8), (0, ROW + STEP * i - (8 if i else 0)))
    new.paste(old.crop((660, 1173, 1286, 1173 + 84)), (660, ROW + STEP * 4))
    y = ROW + STEP * 5 - 8
    new.paste(rows(1353, old.height), (0, y + 45))         # above it the same stone mirrored, so nothing shows where they meet
    new.paste(ImageOps.flip(rows(1353, 1393)), (0, y + 5))
    new.paste(rows(1388, 1393), (0, y))
    return new, inventory


def main(game, out):
    for folder in ('skorbis', 'skorbismerc'):
        os.makedirs(f'{out}/{folder}', exist_ok=True)
    picture, inventory = window(game)
    save(picture, f'{out}/skorbis', 'pad_merc')
    for name in SLOTS:
        if name not in ALWAYS:
            save(box_of(inventory, name), f'{out}/skorbismerc', 'merc_pad_box_' + name)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
