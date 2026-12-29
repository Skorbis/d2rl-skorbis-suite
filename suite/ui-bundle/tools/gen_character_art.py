"""Skorbis UI Bundle - the Character window of the controller with our Advanced Stats in it (d2rmm/mod.js padCharacter, plugin/src/character_pad.h).

    python gen_character_art.py <game ui folder> <our window art> <out folder>

<game ui folder>  = hd/global/ui of the game (3.4.95032), read out of its storage.
<our window art>  = the finished sprites of gen_controller_windows.py (pad_character, pad_stats_scroll).
None of it is in this repository. <out folder> = the data mod's hd/global/ui/panel/skorbis.
Every box is the game's own, narrower or lower: a strip out of its middle is left out, nothing is stretched. The sizes stand in character_pad.h too.
  pad_st_row      a row of a stat page: label | value (both looks, the look "column" has the low one)
  pad_st_low      the low row
  pad_st_attr     an attribute with its bracket            } the narrower boxes of the look "column"
  pad_st_one      a value of the middle column             }
  pad_st_two      the same with two values                 }
  pad_st_res      a value of the right column              }
  pad_st_pick     the box with the name of the filter
  pad_st_line     the upright line, pad_st_end its short piece in the bar at the bottom
  pad_st_scroll   the groove of the scroll bar
Every picture has a .lowend at half size.
"""
import sys

from PIL import Image

from gen_controller_windows import joined, read_sprite, save

ROW, LABEL = 848, 598                     # = RowW, LabelW


def lower(img, height, at, soft=24):
    return img if height == img.height else joined(img, at, at + img.height - height, soft)


def narrower(img, width, at, soft=24):
    turned = img.transpose(Image.Transpose.TRANSPOSE)
    return lower(turned, width, at, soft).transpose(Image.Transpose.TRANSPOSE)


def cut(img, divider, *at):               # the game's dark line between two cells
    img = img.copy()
    high = img.height - 27
    line = lower(divider, high, high // 2, 8)
    for x in at:
        img.alpha_composite(line, (x, 15))
    return img


def main(game, art, out):
    sheet = f'{game}/controller/panel/charactersheet/v2/charactersheet_'
    inset, divider, attribute = (read_sprite(sheet + n) for n in ('inset', 'divider', 'basestatinset'))
    save(cut(narrower(inset, ROW, 420), divider, LABEL), out, 'pad_st_row')
    low = lower(narrower(inset, ROW, 420), 62, 34)
    line = lower(divider, 46, 20, 8)
    low.alpha_composite(line, (LABEL, 7))
    save(low, out, 'pad_st_low')
    save(cut(narrower(inset, 550, 270), divider, 262), out, 'pad_st_one')
    save(cut(narrower(inset, 550, 270), divider, 262, 402), out, 'pad_st_two')
    save(cut(narrower(inset, 542, 270), divider, 400), out, 'pad_st_res')
    # 197 less in the cell of the name, 29 less in the one of the value
    save(narrower(narrower(attribute, 696 - 29, 610), 470, 260), out, 'pad_st_attr')
    # its end without the bracket and without the bar between the cells, twice: once as it is, once turned round
    end = narrower(attribute, 696 - 62, 505).crop((696 - 62 - 328, 10, 696 - 62, 118))
    pick = Image.new('RGBA', (656, 108))
    pick.paste(end.transpose(Image.Transpose.FLIP_LEFT_RIGHT), (0, 0))
    pick.paste(end, (328, 0))
    save(lower(pick, 62, 34), out, 'pad_st_pick')
    # the rail over the bar at the bottom, turned upright; its sides go over into the stone
    rail = read_sprite(f'{art}/pad_character').crop((300, 1335, 300 + 1122, 1349)).transpose(Image.Transpose.ROTATE_270)
    side = Image.new('L', rail.size, 255)
    for x, a in enumerate((60, 160)):
        for at in (x, rail.width - 1 - x):
            side.paste(a, (at, 0, at + 1, rail.height))
    rail.putalpha(side)
    save(rail, out, 'pad_st_line')
    save(rail.crop((0, 0, rail.width, 62)), out, 'pad_st_end')
    save(lower(read_sprite(f'{art}/pad_stats_scroll'), 1080, 600), out, 'pad_st_scroll')


if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
