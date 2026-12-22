# Skorbis Ingame Wiki: the scroll bar handles, one picture per height (the game does not stretch the handle: it uses the picture's
# own height, also for how far the handle can travel). Writes scrollhandle<H>.sprite + .lowend.sprite for
# H = HANDLE_MIN, HANDLE_MIN + HANDLE_STEP, ... HANDLE_MAX (the same three numbers as in src/layout.js).
# The two ends of the picture stay, the middle gets longer.
#   python tools/make_scrollhandle_sprites.py d2rmm/hd/global/ui/d2rloader/skorbis-ingame-wiki/wiki/scrollhandle.sprite \
#          d2rmm/hd/global/ui/d2rloader/skorbis-ingame-wiki/wiki
#   (scrollhandle.sprite = the base picture; the mod copies only scrollhandle<H>, see WIKI_ART in src/pause_menu.js)
import os, struct, sys
import numpy as np
from PIL import Image

HANDLE_MIN, HANDLE_STEP, HANDLE_MAX = 66, 16, 1218
TOP, BOTTOM = 12, 11          # rows of the ends
MID0, MID1 = 12, 48           # the even part of the middle (without the scratch above the lower end)


def read(path):
    with open(path, 'rb') as f:
        b = f.read()
    w, h = struct.unpack('<II', b[8:16])
    return np.frombuffer(b, np.uint8, w * h * 4, 40).reshape(h, w, 4)


def write(path, img):
    h, w = img.shape[:2]; d = img.tobytes()
    with open(path, 'wb') as f:
        f.write(b'SpA1' + struct.pack('<HHIIIIIIII', 31, w, w, h, 0, 1, 0, 0, len(d), 4) + d)


src, out = read(sys.argv[1]), sys.argv[2]
os.makedirs(out, exist_ok=True)
n = 0
for h in range(HANDLE_MIN, HANDLE_MAX + 1, HANDLE_STEP):
    img = src
    if h != src.shape[0]:
        mid = Image.fromarray(src[MID0:MID1].copy(), 'RGBA').resize((src.shape[1], h - TOP - BOTTOM), Image.BICUBIC)
        img = np.concatenate([src[:TOP], np.array(mid), src[-BOTTOM:]], 0)
    write(os.path.join(out, 'scrollhandle%d.sprite' % h), img)
    write(os.path.join(out, 'scrollhandle%d.lowend.sprite' % h), np.array(Image.fromarray(img, 'RGBA').resize((img.shape[1] // 2, h // 2), Image.LANCZOS)))
    n += 1
print('wrote %d handles to %s' % (n, out))
