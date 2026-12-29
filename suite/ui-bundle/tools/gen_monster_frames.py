"""Monster HUD: the frames and skulls by monster kind, made from the frame art that is there already (monsterframe_*).
  python gen_monster_frames.py [preview.png]
champion = normal frame in blue + blue skull, unique = today's frame + gold skull, super unique = that frame in gold + orange skull,
boss = boss frame in gold + the horned boss skull. Writes monsterframe_{champion,super,bossgold}_{left,mid,right} and
monsterframe_skull_{champion,unique,super,boss} (+ .lowend at half size) beside the old files.
"""
import os, struct, sys
import numpy as np
from PIL import Image, ImageFilter
import boss_skull
from hudskull import P, hud, hud_skull

BLUE, GOLD, ORANGE = (84, 140, 255), (236, 190, 78), (255, 138, 30)


def tint(im, colour, k=1.75):   # coloured by the brightness of the old art
    a = np.asarray(im).astype(float)
    t = np.clip(a[..., :3].max(2)[..., None] / 255 * k, 0, 1.25)
    c = np.array(colour, float)
    a[..., :3] = np.clip(c * np.minimum(t, 1) + (255 - c) * np.clip(t - .85, 0, 1) * .8, 0, 255)
    return Image.fromarray(a.astype('uint8'), 'RGBA')


def skull(colour, h=40):   # the skull alone, with a thin dark edge
    s = boss_skull.no_block(hud_skull(colour, 300))
    s = s.crop(s.getbbox())
    s = s.resize((round(s.width * h / s.height), h), Image.LANCZOS)
    o = Image.new('RGBA', (s.width + 8, h + 8))
    o.alpha_composite(s, (4, 4))
    k = Image.new('RGBA', o.size, (8, 5, 3, 255))
    k.putalpha(o.getchannel('A').filter(ImageFilter.MaxFilter(5)))
    k.alpha_composite(o)
    return k


def write(im, name):
    head = bytearray(open(P + 'unique_skull.sprite', 'rb').read()[:32]) + bytes(8)
    for end, pic in (('.sprite', im), ('.lowend.sprite', im.resize((max(1, im.width // 2), max(1, im.height // 2)), Image.LANCZOS))):
        struct.pack_into('<H', head, 6, pic.width)
        struct.pack_into('<II', head, 8, pic.width, pic.height)
        open(P + name + end, 'wb').write(bytes(head) + pic.tobytes())


art = {}
for new, old, colour in (('champion', 'normal', BLUE), ('super', 'unique', GOLD), ('bossgold', 'boss', GOLD)):
    for part in ('left', 'mid', 'right'):
        art[new + '_' + part] = tint(hud(old + '_' + part), colour)
for name, colour in (('champion', BLUE), ('unique', GOLD), ('super', ORANGE)):
    art['skull_' + name] = skull(colour)
art['skull_boss'] = boss_skull.boss().resize((100, 100), Image.LANCZOS)
for name, im in art.items():
    write(im, name)
    print(name, im.size)
if len(sys.argv) > 1:
    v = Image.new('RGB', (1000, 130), (40, 38, 34))
    x = 5
    for im in art.values():
        v.paste(im, (x, 5), im)
        x += im.width + 8
    v.save(sys.argv[1])
