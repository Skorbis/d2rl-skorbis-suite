# Skorbis Ingame Wiki: the band row button of the Mercenaries Skills tables covers the WHOLE bar.
# Writes PANEL\SkorbisWiki\BandBar = bandbar.sprite + bandbar.lowend.sprite (SpA1, 4 frames like SubTab2:
# 0 normal = transparent (the RectangleWidget under it draws the bar), 1 pressed, 2 disabled = transparent, 3 hovered).
# Size = the bar of wide_page's 'bands' block: width WCX + CELL_R - LAB_X + 20 = 2680, height 64.
#   python tools/make_bandbar_sprite.py <out folder> [<out folder> ...]   (d2rmm/hd/global/ui/d2rloader/skorbis-ingame-wiki/wiki)
import os, struct, sys
import numpy as np
from PIL import Image

W, H = 2680, 64
GOLD = (199, 179, 119)


def frame(tint, border):
    a = np.zeros((H, W, 4), np.uint8)
    a[..., :3] = GOLD
    a[..., 3] = tint
    if border:
        a[:2, :, 3] = border; a[-2:, :, 3] = border; a[:, :2, 3] = border; a[:, -2:, 3] = border
    return a


def write(path, img, n):
    h, w = img.shape[:2]; d = img.tobytes()
    with open(path, 'wb') as f:
        f.write(b'SpA1' + struct.pack('<HHIIIIIIII', 31, w // n, w, h, 0, n, 0, 0, len(d), 4) + d)


frames = [frame(0, 0), frame(40, 200), frame(0, 0), frame(22, 150)]
img = np.concatenate(frames, 1)
low = np.array(Image.fromarray(img, 'RGBA').resize((img.shape[1] // 2, H // 2), Image.LANCZOS))
for out in sys.argv[1:]:
    write(os.path.join(out, 'bandbar.sprite'), img, 4)
    write(os.path.join(out, 'bandbar.lowend.sprite'), low, 4)
    print('wrote', os.path.join(out, 'bandbar.sprite'))
