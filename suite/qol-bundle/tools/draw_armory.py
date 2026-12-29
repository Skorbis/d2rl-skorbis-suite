"""Skorbis QoL Bundle - pictures of the Armory window without the game: the layout of the data mod + the plugin's own look (armory_look.cpp).

    python draw_armory.py <armorypanelhd.json> <armory_draw.exe> <out folder> --art <folder with skorbisqol sprites> --hd <extracted game data>\\hd [--loader <the loader's pictures>] [--compare <approved pictures>]

Writes <name>.png for every scene of plugin/tests/armory_draw.cpp, with --compare also cmp-<name>.jpg: the approved picture left, ours right.
The layout for a controller (armorypadhd.json) is drawn on the game's plate, or on --frame = a picture of the game (2560 x 1440) with two windows open; it is
compared with pad-<name>.jpg. --large: with the game's option Large Font Mode, compared with b1-large-font.png.
Letters stand as far apart as in the game (2 units at size 26), so a text that would not fit is reported. Exit 1 = something is wrong.
"""
import argparse
import functools
import json
import os
import re
import struct
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ap = argparse.ArgumentParser()
ap.add_argument('layout')
ap.add_argument('exe')
ap.add_argument('out')
ap.add_argument('--art', required=True)
ap.add_argument('--hd', required=True)
ap.add_argument('--loader', help='folder with the pictures of the loader: frontend/hd/final/...')
ap.add_argument('--compare')
ap.add_argument('--frame')
ap.add_argument('--large', action='store_true', help='with the option Large Font Mode: the values of _profilelv.json, which lies with the layout')
ap.add_argument('--only', default='', help='pictures of the scenes that start with this; all scenes are still written and checked by the exe')
ap.add_argument('--plain', action='store_true', help='worn gear without the colours of the game and without sockets, to compare')
a = ap.parse_args()
os.makedirs(a.out, exist_ok=True)
COLOURS = {'$FontColorWhite': (240, 240, 240), '$FontColorGoldYellow': (199, 179, 119), '$FontColorRed': (255, 77, 77), '$FontColorGreen': (0, 255, 0), '$FontColorBlue': (110, 110, 255),
           '$FontColorYellow': (255, 255, 100), '$FontColorOrange': (255, 168, 0), '$FontColorVeryLightGray': (240, 240, 240), '$FontColorLightGray': (148, 148, 148)}
with open(a.layout, encoding='utf-8') as f:
    PANEL = json.load(f)
# values that differ in Large Font Mode are names; both profiles of the same output know them, one of our lines for each
NAMES = {}
profile = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(a.layout))), '_profilelv.json' if a.large else '_profilehd.json')
if os.path.isfile(profile):
    with open(profile, encoding='utf-8-sig') as f:
        for own in re.findall(r'^\s*"(SkorbisLf\w+)": (.*),\s*$', f.read(), re.M):
            NAMES['$' + own[0]] = json.loads(own[1])


def known(value):
    if isinstance(value, dict):
        return {k: known(v) for k, v in value.items()}
    if isinstance(value, list):
        return [known(v) for v in value]
    if isinstance(value, str) and value.startswith('$SkorbisLf'):
        value = NAMES[value]
        return {'$MediumFontSize': 26, '$SmallFontSize': 22}.get(value, value) if isinstance(value, str) else value
    return value


PANEL = known(PANEL)
PERCENT = NAMES['$SkorbisLfTextPercent']['pointSize'] if a.large else 100
PAD = PANEL['children'][0]['name'] == 'SkaPadBox'
SCALE = PANEL['fields']['rect'].get('scale', 1)
# with a controller: the paper is the game's plate (its corner is at -1440, -757 from the panel's anchor), in the units of the window
SIZE, FROM = ((round(2880 / SCALE), round(1763 / SCALE)), (round((PANEL['fields']['rect']['x'] + 1440) / SCALE) - 86, round((PANEL['fields']['rect']['y'] + 757) / SCALE) - 78)) if PAD else ((1750, 1981 if a.large else 1713), (0, 0))   # large: the base below the window too
SIGNS = {'\ue013': ('A', (60, 200, 60)), '\ue014': ('B', (220, 50, 40)), '\ue015': ('X', (50, 120, 230)), '\ue016': ('Y', (230, 200, 40)), '\ue00b': ('LB', None), '\ue00c': ('RB', None),
         '\ue00d': ('LT', None), '\ue00e': ('RT', None), '\ue009': ('R', None)}   # letters of the game's font, here only drawn like them


def places(node, out):
    for c in node.get('children', []):
        r = c['fields'].get('rect', {})
        if 'width' in r:
            assert c['name'] not in out, 'two parts with the name ' + c['name']
            out[c['name']] = (r['x'], r['y'], r['width'], r['height'])
        elif 'scale' in r:                             # a picture as large as its sprite
            out[c['name']] = (r['x'], r['y'], 1, 1)
        places(c, out)
    return out


@functools.lru_cache(None)
def sprite(name, frame=0):
    name = name.replace('\\', '/').lower()
    path = os.path.join(a.art, name.split('/')[-1] + '.sprite') if name.startswith('panel/skorbisqol/') else os.path.join(a.hd, 'global', 'ui', name + '.sprite')
    if a.loader and not os.path.isfile(path):
        path = os.path.join(a.loader, name + '.sprite')
    with open(path, 'rb') as f:
        b = f.read()
    _, fw, w, h = struct.unpack('<HHII', b[4:16])
    step = w // max(1, struct.unpack('<I', b[20:24])[0])
    return Image.frombytes('RGBA', (w, h), b[40:40 + w * h * 4]).crop((frame * step, 0, frame * step + fw, h))


@functools.lru_cache(None)
def font(size):
    return ImageFont.truetype(os.path.join(a.hd, 'ui', 'fonts', 'exocetblizzardot-medium.otf'), size * 1.3)


def tinted(im, colour):   # pure red -> the colour, as widget_tint.h
    r, g, b = colour >> 16 & 255, colour >> 8 & 255, colour & 255
    red, _, _, alpha = im.split()
    return Image.merge('RGBA', [red.point(lambda v, c=c: v * c // 255) for c in (r, g, b)] + [alpha])


def coloured(im, field):
    """The game's colour of a unique: hue, saturation and value of the pixels in recolorRange (middle, how far around it) are moved, then the tint goes over them.
    The game's own shader is not known: near to it, not the same."""
    p = np.asarray(im).astype(float) / 255
    hsv = np.asarray(im.convert('RGB').convert('HSV')).astype(float) / 255
    take = np.ones(p.shape[:2], bool)
    for i, part in enumerate(('hue', 'saturation', 'value')):
        middle, around = field['recolorRange'][part]
        off = np.abs(hsv[..., i] - middle)
        take &= (np.minimum(off, 1 - off) if i == 0 else off) <= around
    move, tint = field['hsvTransform'], field['tint']
    h, s, v = (hsv[..., 0] + move[0]) % 1, np.clip(hsv[..., 1] * (1 + move[1]), 0, 1), np.clip(hsv[..., 2] * (1 + move[2]), 0, 1)
    k = [np.clip(np.minimum((n + h * 6) % 6, 4 - (n + h * 6) % 6), 0, 1) for n in (5, 3, 1)]
    new = np.stack([v - v * s * q for q in k], -1)
    new = new * (1 - tint[3]) + np.array(tint[:3]) * v[..., None] * tint[3]
    p[..., :3] = np.where(take[..., None], new, p[..., :3])
    return Image.fromarray((p * 255).round().clip(0, 255).astype('uint8'), 'RGBA')


problems = []
WORDS = {}
for name in ('skills', 'ui', 'ui-controller'):
    path = os.path.join(a.hd, '..', 'local', 'lng', 'strings', name + '.json')
    if os.path.isfile(path):
        with open(path, encoding='utf-8-sig') as f:
            WORDS.update({e['Key']: e['enUS'] for e in json.load(f)})


class Paper:
    def __init__(self, state):
        self.im = Image.new('RGBA', SIZE)
        self.d = ImageDraw.Draw(self.im)
        self.state = state

    def letter(self, ch, size):
        if ch in SIGNS:
            return size * (1.75 if SIGNS[ch][1] else 2.4)
        return self.d.textlength(ch, font=font(size)) + size / 13

    def width(self, t, size):
        return sum(self.letter(ch, size) for ch in t)

    def sign(self, ch, x, y, size):
        name, colour = SIGNS[ch]
        w, h = self.letter(ch, size) - 4, size * 1.6
        self.d.rounded_rectangle((x, y - h / 2, x + w, y + h / 2), min(w, h) / 2 - 2 if colour else 10, fill=(20, 20, 20), outline=colour or (170, 170, 170), width=4)
        self.d.text((x + w / 2, y), name, font=font(size), fill=colour or (240, 240, 240), anchor='mm')

    def text(self, name, t, x, y, w, h, style):
        size, colour, align = style['pointSize'], style['fontColor'], style['alignment']['h']
        colour = COLOURS[colour] if isinstance(colour, str) else (colour['r'], colour['g'], colour['b'])
        lines = [t]
        if style.get('options', {}).get('lineWrap'):
            lines, line = [], ''
            for word in t.split(' '):
                more = (line + ' ' + word).strip()
                if line and self.width(more, size) > w:
                    lines.append(line)
                    line = word
                else:
                    line = more
            lines.append(line)
            if len(lines) * size * 1.3 > h + 2:
                problems.append('%s: %d lines do not fit: %s' % (name, len(lines), t))
        high = size * 1.3
        top = y + (0 if style['alignment'].get('v') == 'top' else (h - high * len(lines)) / 2) + high / 2
        for i, line in enumerate(lines):
            wide = self.width(line, size)
            if wide > w + 1:
                problems.append('%s: %d wide, has %d: %s' % (name, wide, w, line))
            px = x if align == 'left' else x + w - wide if align == 'right' else x + (w - wide) / 2
            for ch in line:
                if ch in SIGNS:
                    self.sign(ch, px, top + i * high, size)
                    px += self.letter(ch, size)
                    continue
                self.d.text((px + 2, top + i * high + 2), ch, font=font(size), fill=(0, 0, 0), anchor='lm')
                self.d.text((px, top + i * high), ch, font=font(size), fill=colour, anchor='lm')
                px += self.letter(ch, size)

    def draw(self, node, ox, oy):
        for c in node.get('children', []):
            f, name = c['fields'], c['name']
            r = f['rect']
            x, y, w, h = r['x'], r['y'], r.get('width', 0), r.get('height', 0)
            s = self.state.get(name)
            if t0 := f.get('text', ''):
                f = {**f, 'text': WORDS.get(t0[1:], t0) if t0.startswith('@') else t0}
            t, file, tint, enabled = f.get('text', ''), f.get('filename', ''), -1, True
            if s:
                if s[0] == '0':
                    continue
                enabled = s[1] == '1'
                x, y, w, h = (int(v) for v in s[2:6])
                tint, file, t = int(s[6]), s[7] or file, s[8] or t
            x, y = x + ox, y + oy
            kind = c['type']
            if x < -3000 or file.startswith('$'):
                continue
            if kind == 'Widget':
                self.draw(c, x, y)
            elif kind == 'RectangleWidget':
                q = f['color']
                self.im.alpha_composite(Image.new('RGBA', (w, h), tuple(round(v * 255) for v in q)), (x, y))
            elif kind == 'ImageWidget' and x > -200:
                im = sprite(file, f.get('frame', 0))
                if file.lower().startswith('panel\\inventory') or file.lower().startswith('panel\\hireling'):
                    w, h = im.size                         # as large as the sprite, as in the game
                if 'scale' in r:
                    im = im.resize((round(im.width * r['scale']), round(im.height * r['scale'])), Image.LANCZOS)
                    w, h = im.size
                if (s and s[7]) or (w, h) != im.size and file.lower().startswith('frontend'):
                    k = min(w / im.width, h / im.height)
                    im = im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS) if abs(k - 1) > .001 else im
                    x, y = x + (w - im.width) // 2, y + (h - im.height) // 2
                if a.plain and re.match(r'Sk[am](So|Ge)\d', name):
                    continue
                if f.get('useAdvancedColoring') and not a.plain:
                    im = coloured(im, f)
                if tint >= 0:
                    im = tinted(im, tint)
                self.im.alpha_composite(im, (max(0, x), max(0, y)))
            elif kind == 'ButtonWidget':
                b = sprite(file, 0 if enabled else f.get('disabledFrame', 0))
                self.im.alpha_composite(b, (x, y))
                if f.get('textString'):
                    self.text(name, f['textString'], x, y, b.width, b.height, {'pointSize': f['pointSize'], 'fontColor': '$FontColorWhite' if enabled else {'r': 120, 'g': 120, 'b': 120}, 'alignment': {'h': 'center'}})
            elif kind == 'TextBoxWidget' and t:
                style = f['style'] if isinstance(f['style'], dict) else {'pointSize': 28, 'fontColor': {'r': 240, 'g': 226, 'b': 184}, 'alignment': {'h': 'right', 'v': 'top'}} if 'Hotkey' in f['style'] else {'pointSize': 40, 'fontColor': '$FontColorGoldYellow', 'alignment': {'h': 'center'}}
                self.text(name, t, x, y, w, h, style)


spots = os.path.join(a.out, 'places.txt')
with open(spots, 'w', encoding='utf-8') as f:
    for name, r in places(PANEL, {}).items():
        f.write('%s %d %d %d %d\n' % ((name,) + r))
bad = subprocess.run([os.path.abspath(a.exe), spots, a.out] + ([str(PERCENT)] if a.large else [])).returncode
for file in sorted(os.listdir(a.out)):
    if not file.endswith('.txt') or file == 'places.txt' or not file.startswith(a.only):
        continue
    with open(os.path.join(a.out, file), encoding='utf-8') as f:
        rows = [line.rstrip('\n').split('\t') for line in f]
    paper = Paper({r[0]: r[1:] for r in rows})
    paper.draw(PANEL['children'][0] if PAD else PANEL, *FROM)
    for one in problems:
        print(file[:-4], '-', one)
    bad += len(problems)
    problems.clear()
    if PAD:   # as large as the approved pictures: 1940 x 1200 out of a screen of 2560 x 1440
        if a.frame:
            flat = Image.open(a.frame).convert('RGB')
        else:
            flat = Image.new('RGB', (2560, 1440))
            flat.paste(sprite('controller/panel/mainpanelbg', 1).resize((1920, 1175), Image.LANCZOS).convert('RGB'), (320, 67))
        ours = paper.im.resize((1920, 1175), Image.LANCZOS)
        flat.paste(ours, (320, 67), ours)
        flat = flat.crop((310, 60, 2250, 1260))
    else:
        flat = Image.new('RGB', paper.im.size, (20, 20, 22))
        flat.paste(paper.im, (0, 0), paper.im)
    flat.save(os.path.join(a.out, file[:-4] + '.png'))
    want = os.path.join(a.compare, 'pad-' + file[:-4] + '.jpg' if PAD else 'b1-' + ('large-font' if a.large and file == 'gear.txt' else file[:-4]) + '.png') if a.compare else ''
    if PAD and os.path.isfile(want):
        both = Image.new('RGB', (1940, 2420), (90, 20, 90))
        both.paste(Image.open(want).convert('RGB'), (0, 0))
        both.paste(flat, (0, 1220))
        both.save(os.path.join(a.out, 'cmp-' + file[:-4] + '.jpg'), quality=90)
    elif os.path.isfile(want):
        both = Image.new('RGB', (3520, 1713), (90, 20, 90))
        both.paste(Image.open(want).convert('RGB').resize((1750, 1713)), (0, 0))
        both.paste(flat, (1770, 0))
        both.resize((2112, 1028), Image.LANCZOS).save(os.path.join(a.out, 'cmp-' + file[:-4] + '.jpg'), quality=92)
print('done, %d problems' % bad)
sys.exit(1 if bad else 0)
