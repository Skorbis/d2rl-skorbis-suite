"""Skorbis UI, QoL and Safeguards Bundle - sprites of the button slots on the stash and in the inventory.

    python gen_stash_buttons.py <out folder> <folder with the 4-frame strips> <frame picture>

<out folder> gets one folder per data mod, each with the mod's own paths (hd/global/ui/panel/...): copy them into the mod folders.
<folder with the 4-frame strips> = vault_plain_4frames.png and deposit_ready_4frames.png, 392 x 98, PNG with alpha:
normal, pressed, disabled, hover side by side. <frame picture> = the frame, with alpha (BOX below = its outline).

  SkorbisUIBundle          stash_slotframe               the frame, 137 x 98, 1 frame; its opening is 77 x 78 (stash and inventory)
  SkorbisQolBundle         deposit_button_ready          the open chest: while the stash is open
                           deposit_button_ready_framed   the same, smaller, to stand in the opening of the frame
  SkorbisSafeguardsBundle  vault_buttonbase              transparent 98 x 98, the root of the button's child layouts
                           vault_button                  door closed, open under the mouse
                           vault_button_framed           smaller, and a bit brighter at rest: the frame is bright
+ a .lowend at half size, frame by frame.
"""
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageFilter

S, FRAME_W = 98, 137
BOX = (232, 86, 1354, 891)   # the outline of the frame in its picture
INNER = 84   # a 98 cell drawn this large leaves its picture at 72 of the 77 units of the opening


def write(frames, path):
    px = np.concatenate([np.asarray(f) for f in frames], axis=1)
    h, w = px.shape[:2]
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w // len(frames), w, h, 0, len(frames), 0, 0, w * h * 4, 4) + px.tobytes())


def save(frames, out, mod, folder, name):
    where = os.path.join(out, mod, 'hd', 'global', 'ui', 'panel', folder)
    os.makedirs(where, exist_ok=True)
    write(frames, os.path.join(where, name + '.sprite'))
    write([f.resize((f.width // 2, f.height // 2), Image.LANCZOS) for f in frames], os.path.join(where, name + '.lowend.sprite'))
    print('ok', mod, name, len(frames), 'x', frames[0].size)


def strip(path):
    im = Image.open(path).convert('RGBA')
    if im.size != (4 * S, S):
        sys.exit(f'{path}: {im.size}, expected {4 * S} x {S}')
    return [im.crop((i * S, 0, i * S + S, S)) for i in range(4)]


def sharp(im, size):
    small = im.resize(size, Image.LANCZOS)
    out = small.convert('RGB').filter(ImageFilter.UnsharpMask(.7, 70, 0))
    out.putalpha(small.getchannel('A'))
    return out


def framed(frames, gain=(1, 1, 1, 1)):
    """Smaller, and the picture in the middle of the opening (all four moved like the first one)."""
    solid = frames[0].getchannel('A').point(lambda v: 255 if v > 200 else 0).getbbox()
    down = round((S / 2 - (solid[1] + solid[3]) / 2) * INNER / S)
    out = []
    for im, k in zip(frames, gain):
        px = np.asarray(sharp(im, (INNER, INNER)), np.float32) * np.array([k, k, k, 1], np.float32)
        cell = Image.new('RGBA', (S, S))
        cell.paste(Image.fromarray(np.clip(px, 0, 255).astype(np.uint8)), ((S - INNER) // 2, (S - INNER) // 2 + down))
        out.append(cell)
    return out


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    out, strips, frame = sys.argv[1:]
    save([sharp(Image.open(frame).convert('RGBA').crop(BOX), (FRAME_W, S))], out, 'SkorbisUIBundle', 'skorbis', 'stash_slotframe')
    deposit = strip(os.path.join(strips, 'deposit_ready_4frames.png'))
    save(deposit, out, 'SkorbisQolBundle', 'skorbisqol', 'deposit_button_ready')
    save(framed(deposit), out, 'SkorbisQolBundle', 'skorbisqol', 'deposit_button_ready_framed')
    vault = strip(os.path.join(strips, 'vault_plain_4frames.png'))
    save([Image.new('RGBA', (S, S))], out, 'SkorbisSafeguardsBundle', 'skorbissafeguards', 'vault_buttonbase')
    save(vault, out, 'SkorbisSafeguardsBundle', 'skorbissafeguards', 'vault_button')
    save(framed(vault, (1.3, 1, 1.18, 1)), out, 'SkorbisSafeguardsBundle', 'skorbissafeguards', 'vault_button_framed')


if __name__ == '__main__':
    main()
