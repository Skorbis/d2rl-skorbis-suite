"""Skorbis UI Bundle - our windows for a controller (d2rmm/mod.js, block "with a controller").

    python gen_controller_windows.py <our window art> <game ui folder> <out folder>

<our window art>  = the finished sprites of the windows for mouse and keyboard (the data mod's hd/global/ui/panel/skorbis);
<game ui folder>  = hd/global/ui of the game (3.4.95032), read out of its storage.
None of it is in this repository. <out folder> = the data mod's hd/global/ui/panel/skorbis.
The frame, the stone and the width are the game's: its two windows stand on one plate (mainpanelbg). Ours is what stands on them. Nothing is stretched.
  pad_inventory, pad_inventory_classic   only the boxes and cells, the game's own, at our places; the stone is the plate's
  pad_cube                               as wide as the game's left window
  pad_stash_<tab>                        16 columns are wider than the game's left window: the post between the two windows stands 210 further right
  pad_character                          the game's window with a lower bar at the top (Advanced Stats has it too)
  pad_stats_scroll                       the scroll bar of Advanced Stats, 136 longer
  pad_stash_search                       the search field on the Personal tab; pad_empty: a button that shows nothing of its own
The mercenary window (pad_merc): merc-bundle/tools/make_controller_doll.py. The Charm Inventory (pad_charms_<size>): qol-bundle/tools/gen_charm_art.py. Every picture has a .lowend at half size.
"""
import struct
import sys

from PIL import Image

TITLE = (56, 132)                         # the strip with the title in our windows: the tab above shows the name
PLATE = 2880                              # the picture of the plate with two windows is the second one of its sprite


def read_sprite(path, whole=False):
    with open(path + '.sprite', 'rb') as f:
        data = f.read()
    _, _, frame, w, h = struct.unpack_from('<4sHHII', data, 0)
    return Image.frombytes('RGBA', (w, h), data[0x28:0x28 + w * h * 4]).crop((0, 0, w if whole else frame, h))


def write_sprite(img, path):
    w, h = img.size
    px = img.tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)


def save(img, out, name):
    img = img.crop((0, 0, img.width & ~1, img.height + 1 & ~1))   # sprites have an even size
    write_sprite(img, f'{out}/{name}.sprite')
    write_sprite(img.resize((img.width // 2, img.height // 2), Image.LANCZOS), f'{out}/{name}.lowend.sprite')


def without(img, cuts):
    keep, at = [], 0
    for top, bottom in cuts:
        keep.append((at, top))
        at = bottom
    keep.append((at, img.height))
    out, y = Image.new('RGBA', (img.width, sum(b - a for a, b in keep))), 0
    for a, b in keep:
        out.paste(img.crop((0, a, img.width, b)), (0, y))
        y += b - a
    return out


def inventory(game, name, swap):
    """The game's boxes at the places of ours (PAD.inventory in mod.js). Its picture is the inventory's moved by its anchor: 196, 43."""
    old = read_sprite(f'{game}/controller/panel/inventorypanel/v2/{name}')
    out = Image.new('RGBA', (1300, 1436))

    def put(box, x, y):
        out.alpha_composite(old.crop(box), (x, y))
    # x, y of the slot in the old picture, its size, x, y of ours. Around it the frame: 13 at the sides and below, 11 above
    for x, y, w, h, nx, ny in ((411, 16, 196, 196, 661, 70), (411, 238, 196, 294, 661, 290), (410, 558, 196, 98, 661, 608), (264, 560, 98, 98, 523, 608), (661, 560, 98, 98, 897, 608),
                               (655, 178, 98, 98, 897, 235), (28, 560, 196, 196, 287, 510), (798, 558, 196, 196, 1039, 510)):
        put((x - 13, y - 11, x + w + 13, y + h + 13), nx - 13, ny - 11)
    above = 57 if swap else 11                            # the strip I / II over the weapons
    for x, y, nx in ((28, 143, 287), (798, 145, 1039)):
        put((x - 13, y - above, x + 209, y + 405), nx - 13, 90 - above)
    for row in range(6):                                  # ten cells of the game, six times; the last row brings the line below
        source = 850 + 98 * (0 if row == 0 else 3 if row == 5 else 1)
        put((14, source - (5 if row == 0 else 0), 1006, source + (103 if row == 5 else 98)), 266, 720 + 98 * row - (5 if row == 0 else 0))
    put((250, 704, 766, 816), 268, 1313)                  # the belt
    put((316, 1257, 702, 1374), 882, 1312)                # the gold box
    return out


def cube(art):
    """The middle of our window: it is the game's picture with more cells, so the bars go on to the edge."""
    img = without(read_sprite(f'{art}/cube_panel'), [TITLE])
    left, top = (img.width - 1305) // 2, 82
    return img.crop((left, top, left + 1305, top + 1409))


SHIFT = 233                               # so much further right stands the post beside the stash


def stash(art, plate, name):
    """75 rows above the game's window: the frame over it is drawn again, with the post further right. Below the cells 149 rows are left."""
    img = read_sprite(f'{art}/stash_{name}')
    out = Image.new('RGBA', (1660, 1545))

    def frame(x0, y0, x1, y1):
        return plate.crop((PLATE + x0, y0, PLATE + x1, y1))
    for y0, y1 in ((100, 176), (1574, 1645)):             # above and below: a plain piece over the old joint, then the joint at the new place
        out.paste(frame(1130, y0, 1390, y1), (1130 - 74, y0 - 100))
        out.paste(frame(1130, y0, 1390, y1), (1390 - 74, y0 - 100))
        out.paste(frame(1390, y0, 1500, y1), (1390 - 74 + SHIFT, y0 - 100))
    out.paste(frame(1418, 170, 1464, 1580), (1418 - 74 + SHIFT, 70))
    out.paste(img.crop((86, 153, 1663, 1413)), (0, 75))   # tabs and cells
    low = img.crop((86, 1443, 1663, 1592))                # both doors
    if name in ('socketables', 'materials'):              # the plate for the two buttons
        middle = without(img.crop((516, 1411, 1232, 1632)), [(40, 112)])
    else:
        page = without(img.crop((516, 1417, 1232, 1505)), [(19, 26), (62, 69)])
        gold = without(img.crop((516, 1527, 1232, 1642)), [(34, 74)])
        middle = Image.new('RGBA', (716, 149))
        middle.paste(page, (0, 0))
        middle.paste(gold, (0, 74))
    low.paste(middle, (516 - 86, 0))
    out.paste(low, (0, 1335))
    return out


def joined(img, upper, lower, soft=24):
    """The rows above `upper`, then the rows from `lower` on. The last `soft` rows go over into each other, so no edge shows in the stone."""
    out = Image.new('RGBA', (img.width, upper + img.height - lower))
    out.paste(img.crop((0, 0, img.width, upper)), (0, 0))
    out.paste(img.crop((0, lower, img.width, img.height)), (0, upper))
    a, b = (img.crop((0, y - soft, img.width, y)) for y in (upper, lower))
    fade = Image.linear_gradient('L').resize((img.width, soft))
    out.paste(Image.composite(b, a, fade), (0, upper - soft))
    return out


def character(game):
    """The game's Character window with a lower bar at the top: 78 rows less above the experience bar, 58 below it, 136 more in the dark stone."""
    img = read_sprite(f'{game}/controller/panel/charactersheet/v2/charactersheet_bg')
    height = img.height
    img = joined(img, 900, 900 - 136)                     # from below to the top, so the numbers are the game's
    img = joined(img, 262, 262 + 58)
    img = joined(img, 86, 86 + 78)
    assert img.height == height, img.height
    return img


def main(art, game, out):
    plate = read_sprite(f'{game}/controller/panel/mainpanelbg', whole=True)
    for name in ('personal', 'shared', 'socketables', 'materials'):
        save(stash(art, plate, name), out, 'pad_stash_' + name)
    save(inventory(game, 'inventorybg', True), out, 'pad_inventory')
    save(inventory(game, 'inventorybg_classic', False), out, 'pad_inventory_classic')
    save(cube(art), out, 'pad_cube')
    save(character(game), out, 'pad_character')
    save(joined(read_sprite(f'{game}/controller/panel/advancedcharactersheet/advancedcharactersheet_scrollbar'), 700, 700 - 136), out, 'pad_stats_scroll')
    # the search field of the Personal tab, as low as the page bar of the Shared tab
    save(without(read_sprite(f'{art}/ss_bar').crop((0, 4, 694, 92)), [(19, 26), (62, 69)]), out, 'pad_stash_search')
    save(Image.new('RGBA', (8, 8)), out, 'pad_empty')


if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
