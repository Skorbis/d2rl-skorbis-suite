"""Skorbis UI Bundle - art of our Charm Inventory window (module Charm Inventory, charm_inventory.cpp).

    python gen_charm_art.py <master folder> <out folder>

<master folder> = the folder with the PNG masters (not in this repository: the backgrounds are built from Dimentio's
                  charm inventory art, used with his permission - see CREDITS.md);
<out folder>    = the data mod's hd/global/ui/panel/skorbis (mod.js copies the sprites into the output mod).
Every master is checked against its sha256 below, so a build always ships the tested art.
  charminv_bg_<size>   our 1162 x 1713 window per size (half 5x4, default 10x4, six 6x6, 10x6, double 10x8,
                       triple 10x12; the size is a plugin setting)
  charminv_button      our bronze charm button, 4 frames 98 x 98 (normal, pressed, disabled, hover)
+ a .lowend at half size.
"""
import hashlib, os, struct, sys
from PIL import Image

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


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, out = sys.argv[1], sys.argv[2]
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
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
