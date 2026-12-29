"""Skorbis UI Bundle - the XP Bar marks (HUD widget SkXpMarks): fine lines on the experience bar and a dark plate behind each number.

    python gen_xp_marks.py <out folder>

<out folder> = the data mod's hd/global/ui/panel/skorbis (mod.js copies the sprites into the output mod).
Picture = HUD units 1:1: 1530 x 52, its top left corner at 694, 205 of HUDPanelHD (the bar starts at 694, 234). The game's own
bar art has a knob at every 10 % (148.5 + 153 per step); the numbers 10-90 are text boxes over the plates.
"""
import os, struct, sys
from PIL import Image, ImageDraw

W, H, FIRST, STEP = 1530, 52, 148.5, 153.0
PAD = 1876, 52, 170.0, 191.5   # xp_marks_pad: the longer bar with a controller, picture at 537, 180 (mod.js PAD.hud)


def write(img, path):
    px = img.tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, img.width, img.width, img.height, 0, 1, 0, 0, len(px), 4) + px)


def save(im, out, name):
    write(im, os.path.join(out, name + '.sprite'))
    write(im.resize((im.width // 2, im.height // 2), Image.LANCZOS), os.path.join(out, name + '.lowend.sprite'))


def marks(W, H, FIRST, STEP):
    im = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    zero = FIRST - STEP
    for i in range(1, 100):
        if i % 10 == 0:
            continue
        x = zero + STEP * i / 10
        length, col = (10, (178, 166, 130, 230)) if i % 5 == 0 else (6, (150, 142, 118, 200))
        d.rectangle((round(x) - 1, 31, round(x), 31 + length), fill=col)
    for i in range(9):
        x = FIRST + STEP * i
        d.rounded_rectangle((x - 21, 5, x + 21, 27), 3, fill=(20, 19, 18, 235))
    return im


def main(out):
    os.makedirs(out, exist_ok=True)
    save(marks(W, H, FIRST, STEP), out, 'xp_marks')
    save(marks(*PAD), out, 'xp_marks_pad')


if __name__ == '__main__':
    main(sys.argv[1])
