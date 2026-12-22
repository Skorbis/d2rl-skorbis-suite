"""Skorbis Merc Bundle - the small arrow on the bar of the mercenary window.

    python make_bar_arrow.py <belt_uparrow.sprite> <out folder>

The game's own arrow above the belt (data/hd/global/ui/panel/hud_02) without the line it stands on; <out folder> = the data mod's
hd/global/ui/panel/skorbismerc.
"""
import struct
import sys

from PIL import Image

from make_paperdoll import save

TOP, HEIGHT, HALF = 256, 20, 20   # the two middle columns are 256 and 257; rows 0 to 18 = above the gold line


def main(source, out):
    data = open(source, 'rb').read()
    w, h = struct.unpack_from('<II', data, 8)
    game = Image.frombytes('RGBA', (w, h), data[40:40 + w * h * 4])
    arrow = Image.new('RGBA', (2 * HALF, HEIGHT))
    for y in range(HEIGHT - 1):
        for x in range(TOP - y, TOP + 2 + y):   # one pixel wider on both sides per row
            arrow.putpixel((x - TOP - 1 + HALF, y), game.getpixel((x, y)))
    save(arrow, out, 'merc_bar_arrow')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
