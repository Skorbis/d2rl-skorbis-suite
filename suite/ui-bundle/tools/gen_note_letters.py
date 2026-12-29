"""Skorbis UI Bundle - the letters of the page numbers and notes in the shared stash, for the colours the game's text can not have.

    python gen_note_letters.py <exocetblizzardot-medium.otf> <out folder> [<formal436bt.ttf>]

A text box has the one colour its layout gives it, a picture can get any colour (shared/plugin/widget_tint.h): so every letter is a picture in pure
red with the black shadow of the game's text. <out folder> = the data mod's hd/global/ui/panel/skorbis: nl<26|21>_<code in hex>.sprite (+ .lowend).
Size and place are fitted to the game's own text in the page grid (2560 x 1440, 2026-12-25). Per point size: units of 1 em, how far a letter's origin is
above the middle of its box; the room between two letters (0.2 / 0.75) is in stash_search.cpp LetterText, together with the same em.
With the third file: nf<26|24>_, the Formal letters of the stat book for a search colour of one's own (advanced_stats.cpp LetterText), and the lines,
the row and the arrow of the stash search in an own colour (sl_ln_<width>, sl_ln_v, sl_row_<width>, sl_sel_arrow_r).
"""
import os, struct, sys
from PIL import Image, ImageDraw, ImageFont

SIZES = {26: (35.1, 18.3), 21: (27.3, 14.9)}
FORMAL = {26: (33.8, 21.0), 24: (31.2, 16.6)}
PAD, HIGH, FINE = 6, 48, 8   # room beside the letter, height of the picture (its middle = the middle of the box)


def write(im, path):
    w, h = im.size; px = im.tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)


def letter(face, ch, pt, sizes=SIZES):
    em, up = sizes[pt]
    font = ImageFont.truetype(face, round(em * FINE))
    w = int(font.getlength(ch) / FINE + 0.999) + 2 * PAD
    big = Image.new('L', (w * FINE, HIGH * FINE), 0)
    ImageDraw.Draw(big).text((PAD * FINE, round((HIGH / 2 - up) * FINE)), ch, font=font, fill=255)
    a = big.resize((w, HIGH), Image.BOX)
    dark = Image.new('L', a.size, 0)   # the shadow, 3 right and 3 down
    dark.paste(a.point(lambda v: v * 200 // 255), (3, 3))
    px = []
    for front, back in zip(a.tobytes(), dark.tobytes()):
        alpha = front + back * (255 - front) // 255
        px.append((255 * front // alpha if alpha else 255, 0, 0, alpha))
    im = Image.new('RGBA', (w, HIGH)); im.putdata(px)
    return im


def both(im, out, name):
    write(im, os.path.join(out, name + '.sprite'))
    write(im.convert('RGBa').resize((max(1, im.width // 2), max(1, im.height // 2)), Image.BOX).convert('RGBA'), os.path.join(out, name + '.lowend.sprite'))


def main(face, out, formal=None):
    sets = [(face, 'nl', SIZES)] + ([(formal, 'nf', FORMAL)] if formal else [])
    n = 0
    for file, name, sizes in sets:
        for pt in sizes:
            for code in range(33, 127):
                both(letter(file, chr(code), pt, sizes), out, '%s%d_%02x' % (name, pt, code))
                n += 1
    red = (255, 0, 0, 255)
    if formal:
        for w in (4, 8, 16, 32, 64, 128, 256, 512):
            both(Image.new('RGBA', (w, 2), red), out, 'sl_ln_%d' % w)
        for w in (256, 512):
            both(Image.new('RGBA', (w, 51), red), out, 'sl_row_%d' % w)
        both(Image.new('RGBA', (2, 51), red), out, 'sl_ln_v')
        arrow = Image.new('RGBA', (10, 16))
        ImageDraw.Draw(arrow).polygon([(1, 1), (8, 8), (1, 15)], fill=red)
        both(arrow, out, 'sl_sel_arrow_r')
    print('%d letters (+ .lowend) -> %s' % (n, out))


if __name__ == '__main__':
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    main(*sys.argv[1:])
