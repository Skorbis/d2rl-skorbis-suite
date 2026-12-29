#!/usr/bin/env python3
"""The art below our windows in Large Font Mode: the game's own strip (SidePanel_LV), made shorter, because our windows are taller.

    python gen_large_font_art.py <sidepanel_lv.sprite> <suite folder>

<sidepanel_lv.sprite> = data/hd/global/ui/panel/docking_bar/sidepanel_lv.sprite of the game (1162 x 360);
<suite folder> = the folder with ui-bundle, safeguards-bundle, qol-bundle and merc-bundle; every data mod gets its own copy
(d2rmm/hd/global/ui/panel/<its folder>/lffoot_<width>.sprite + .lowend.sprite) in the widths of its windows, with whole arches.
"""
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HEIGHT = 268                              # from the lower edge of our windows (1713) to the end of the screen, at their scale 1.0909
CUT_Y = 170                               # rows leave the straight part of the arches
LEFT, RIGHT, ARCH = 162, 881, 119         # an arch from column to column in the left and in the right half of the strip
WIDTHS = {1162: (0, 0), 1633: (2, 2), 1750: (3, 2)}   # width: arches more in the left, right half
FOLDERS = {"ui-bundle": ("skorbis", (1162, 1633, 1750)), "safeguards-bundle": ("skorbissafeguards", (1750,)),
           "qol-bundle": ("skorbisqol", (1162, 1750)), "merc-bundle": ("skorbismerc", (1162,))}


def load(path: str) -> np.ndarray:
    data = Path(path).read_bytes()
    magic, version, _, width, height = struct.unpack_from("<4sHHII", data)
    if magic != b"SpA1" or version != 31 or (width, height) != (1162, 360):
        sys.exit(f"{path}: not the game's 1162 x 360 strip")
    return np.frombuffer(data, np.uint8, width * height * 4, 40).reshape(height, width, 4)


def arches(art: np.ndarray, start: int, more: int) -> np.ndarray:
    one = art[:, start:start + ARCH]
    return np.concatenate([art[:, :start]] + [one] * more + [art[:, start:]], 1)


def save(image: Image.Image, path: Path) -> None:
    w, h = image.size
    pixels = image.convert("RGBA").tobytes()
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack("<4sHHIIIIIIII", b"SpA1", 31, w, w, h, 0, 1, 0, 0, len(pixels), 4) + pixels)


def main() -> None:
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    art = load(sys.argv[1])
    cut = art.shape[0] - HEIGHT
    art = np.concatenate([art[:CUT_Y], art[CUT_Y + cut:]], 0)
    for bundle, (folder, widths) in FOLDERS.items():
        out = Path(sys.argv[2]) / bundle / "d2rmm/hd/global/ui/panel" / folder
        for width in widths:
            left, right = WIDTHS[width]
            image = Image.fromarray(arches(arches(art, RIGHT, right), LEFT, left), "RGBA").resize((width, HEIGHT), Image.LANCZOS)
            save(image, out / f"lffoot_{width}.sprite")
            save(image.resize((width // 2, HEIGHT // 2), Image.LANCZOS), out / f"lffoot_{width}.lowend.sprite")
        print(out, widths)


if __name__ == "__main__":
    main()
