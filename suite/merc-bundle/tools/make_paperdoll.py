"""Skorbis Merc Bundle - art of the merc window's gear slots.

    python make_paperdoll.py <art folder> <out folder>

<art folder> = hd/global/ui/panel/skorbis of the UI Bundle's data mod, with inventory_background.sprite (the player's inventory) and
               merc_panel_ui.sprite (the mercenary window: the same stone, only head, torso and both weapon boxes), not in this
               repository; <out folder> = the data mod's hd/global/ui/panel/skorbismerc.
  merc_paperdoll   head, torso and both weapon boxes with the stone around them; the places of the six extra slots are plain stone
  merc_box_<slot>  the box of one extra slot, drawn on top when that slot is on
+ a .lowend at half size each. Both pictures use the same stone, so the pieces meet without a seam.
"""
import struct
import sys

from PIL import Image

BASE = (78, 150, 1086, 906)   # left, top, right, bottom in the window
BOXES = {'gloves': (78, 655, 326, 906), 'rring': (326, 755, 470, 906), 'belt': (470, 755, 690, 906),
         'lring': (690, 755, 838, 906), 'feet': (838, 655, 1086, 906), 'neck': (690, 340, 842, 490)}

TORSO = (468, 424, 692, 746)


def write_sprite(img, path):
    w, h = img.size
    px = img.tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)


def save(img, out, name):
    img = img.crop((0, 0, img.width & ~1, img.height & ~1))
    write_sprite(img, f'{out}/{name}.sprite')
    write_sprite(img.resize((img.width // 2, img.height // 2), Image.LANCZOS), f'{out}/{name}.lowend.sprite')


def read_sprite(path):
    with open(path + '.sprite', 'rb') as f:
        data = f.read()
    w, h = struct.unpack_from('<II', data, 8)
    return Image.frombytes('RGBA', (w, h), data[0x28:0x28 + w * h * 4])


def main(art, out):
    inventory = read_sprite(f'{art}/inventory_background')
    window = read_sprite(f'{art}/merc_panel_ui')
    window.paste(inventory.crop(TORSO), TORSO)            # there it has its gold lines
    save(window.crop(BASE), out, 'merc_paperdoll')
    for name, box in BOXES.items():
        save(inventory.crop(box), out, 'merc_box_' + name)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
