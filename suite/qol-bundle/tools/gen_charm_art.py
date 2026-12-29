"""Skorbis QoL Bundle - art of the Charm Inventory (charm_inventory.cpp): its window, its tab for a controller, its button.

    python gen_charm_art.py <master folder> <Dimentio's art> <out folder>

<master folder> = the folder with the PNG masters (not in this repository: the backgrounds are built from Dimentio's
                  charm inventory art, used with his permission - see CREDITS.md);
<Dimentio's art> = hd/global/ui/d2rloader/charm-inv out of his Charm Inventory 1.1.0 (not in this repository either);
<out folder>    = the data mod's hd/global/ui/panel/skorbisqol (mod.js copies the sprites into the output mod).
Every master is checked against its sha256 below, so a build always ships the tested art.
  charminv_bg_<size>   our 1162 x 1713 window per size (half 5x4, default 10x4, six 6x6, 10x6, double 10x8,
                       triple 10x12; the size is a plugin setting)
  charminv_button      our bronze charm button, 4 frames 98 x 98 (normal, pressed, disabled, hover)
  charminv_button_framed   the same, smaller, for the frames of the UI Bundle (made like the other buttons: gen_stash_buttons.py there)
  pad_charms_<size>    the tab for a controller: Dimentio's controller window, as wide as the game's, with our cells; 6x6 and 10x6 are sizes of ours
+ a .lowend at half size.
"""
import hashlib, os, struct, sys

import numpy as np
from PIL import Image

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'ui-bundle', 'tools'))
from gen_controller_windows import read_sprite  # noqa: E402
from gen_controller_windows import save as save_pad  # noqa: E402
from gen_stash_buttons import framed, strip  # noqa: E402
from gen_stash_buttons import write as write_frames  # noqa: E402

MASTERS = {
    'charminv_bg_half_1162x1713.png': ('charminv_bg_half', 1, '627e5044214a1e9df0636024fb53aa1f267e79b6ca75c2043808e298615d72b0'),
    'charminv_bg_default_1162x1713.png': ('charminv_bg_default', 1, 'ae7fbaeb04d2a2fb9535dc3306f867ae00f8dcb1692fb5ed2c9b81e504a34a94'),
    'charminv_bg_double_1162x1713.png': ('charminv_bg_double', 1, '64032a15531daf52a052ff2fe9ab20f18334979902a2ed42ad65f33be7b01b32'),
    'charminv_bg_six_1162x1713.png': ('charminv_bg_six', 1, '693674a7863ddddfd4cdfa15569227d33ef29f453fc6cb0c655d5f649259530c'),
    'charminv_bg_10x6_1162x1713.png': ('charminv_bg_10x6', 1, 'cfffdade54c817441e58052557aff836dd6c155c143eb95cd37636248cf03fe7'),
    'charminv_bg_triple_1162x1713.png': ('charminv_bg_triple', 1, 'e8eff306e74564bc3c3a993089a492dfe33a36752169f4692c71c9a526793650'),
    'charminv_button_4frames_98.png': ('charminv_button', 4, 'e1b1e5f1424cca7e29d466e9179f074219c682207eb0081b13ba5e09f450bc0b'),
}


def write(img, path, frames):
    img = img.convert('RGBA'); w, h = img.size; px = img.tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w // frames, w, h, 0, frames, 0, 0, len(px), 4) + px)


def half(img):
    """Half the size, colours weighted by their alpha: no bright rim from see-through pixels."""
    px = np.asarray(img, np.float32)
    solid = Image.fromarray(np.dstack([px[..., :3] * (px[..., 3:] / 255), px[..., 3:]]).astype(np.uint8))
    out = np.asarray(solid.resize((img.width // 2, img.height // 2), Image.LANCZOS), np.float32).copy()
    out[..., :3] = np.clip(out[..., :3] / np.maximum(out[..., 3:] / 255, .02), 0, 255)
    return Image.fromarray(out.astype(np.uint8))


PAD_GRIDS = {   # size: columns, rows, where the cells stand in the window for the mouse, where they stand here (charmPad in mod.js), Dimentio's picture on top
    'half': (5, 4, (336, 1103), (408, 893), 'half'), 'default': (10, 4, (91, 1103), (163, 893), None), 'six': (6, 6, (287, 907), (359, 697), 'half'),
    '10x6': (10, 6, (91, 907), (163, 697), None), 'double': (10, 8, (91, 711), (163, 501), 'double'), 'triple': (10, 12, (91, 319), (163, 109), 'triple'),
}


def pad(out, dimentio, size):
    columns, rows, (fx, fy), (x, y), top = PAD_GRIDS[size]
    img = read_sprite(f'{dimentio}/charminv_controller_bg')
    if top:
        img.alpha_composite(read_sprite(f'{dimentio}/charminv_controller_bg_{top}'), (140, 870 if top == 'half' else 54))
    cells = read_sprite(f'{out}/charminv_bg_{size}').crop((fx - 2, fy - 2, fx + 98 * columns + 2, fy + 98 * rows + 2))
    img.paste(cells, (x - 2, y - 2))
    return img


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    src, dimentio, out = sys.argv[1:]
    os.makedirs(out, exist_ok=True)
    bad = 0
    for master, (name, frames, want) in MASTERS.items():
        p = os.path.join(src, master)
        if not os.path.isfile(p):
            print('MISSING', p); bad += 1; continue
        with open(p, 'rb') as f:
            got = hashlib.sha256(f.read()).hexdigest()
        if got != want:
            print('SHA256 MISMATCH', master, got); bad += 1; continue
        img = Image.open(p)
        write(img, os.path.join(out, name + '.sprite'), frames)
        write(img.resize((img.width // 2, img.height // 2), Image.LANCZOS), os.path.join(out, name + '.lowend.sprite'), frames)
        print('ok', name)
    if bad:
        sys.exit(1)
    small = framed(strip(os.path.join(src, 'charminv_button_4frames_98.png')), (1.2, 1, 1.18, 1))
    write_frames(small, os.path.join(out, 'charminv_button_framed.sprite'))
    write_frames([half(f) for f in small], os.path.join(out, 'charminv_button_framed.lowend.sprite'))
    for size in PAD_GRIDS:
        save_pad(pad(out, dimentio, size), out, 'pad_charms_' + size)
    print('ok charminv_button_framed, pad_charms_*')


if __name__ == '__main__':
    main()
