"""Skorbis UI Bundle - the base sprite of the inventory slot buttons (Inventory Buttons module).

    python gen_slot_buttons.py <out folder>

<out folder> = the data mod's hd/global/ui/panel/skorbis (mod.js copies the sprites into the output mod).
  skbtn_base   transparent 98 x 98, 1 frame: the root ImageWidget of every slot button's child layout
+ a .lowend at half size. The buttons themselves are 98 x 98 sprites with 4 frames side by side (normal, pressed, disabled,
hover); the Charm Inventory button comes from gen_charm_art.py.
"""
import os, struct, sys
from PIL import Image

S = 98


def write(img, path, frames):
    img = img.convert('RGBA'); w, h = img.size; px = img.tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w // frames, w, h, 0, frames, 0, 0, len(px), 4) + px)


def main(out):
    empty = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    write(empty, os.path.join(out, 'skbtn_base.sprite'), 1)
    write(empty.resize((S // 2, S // 2)), os.path.join(out, 'skbtn_base.lowend.sprite'), 1)


if __name__ == '__main__':
    main(sys.argv[1])
