"""Skorbis UI Bundle - pictures of the Chronicle tab.

    python gen_chronicle_art.py <out folder> --window-art <Skorbis window art folder> --hd <extracted game data>/hd

<out folder> = the data mod's hd/global/ui/panel/skorbis (git-ignored). Sizes come from plugin/src/chronicle_layout.h.
  stash_tabs5             the 4-tab bar's two frames, cut to 312 wide
  stash_tabnotification5  the same for the "new item" shine
  ch_plate                stone plate over the tab's area (stone of the Materials tab, mirrored to size, thin gold line)
  ch_cell / ch_sel        a place (a stash cell 9-sliced) / its gold frame when chosen
  ch_cellstone            the same with the stone of the game's empty weapon slot: a unique or set item you do not have
  ch_slot0..3             runewords (Weapons, Helmets, Armors, Shields): the place with the game's own empty slot in it; ch_slotdark0..3 = not kept
  ch_socket               the ring a rune sits in
  ch_box                  dark box at the bottom, gold frame, a thin line under the title (the look of the colour window)
  ch_foot                 the stash's own art between its two niches (lies over the cube's buttons)
  pad_ch_plate / _box     with a controller: the plate down to the frame, the wide box
  pad_ch_bar              the game's button line of the controller windows, empty (ours lies over it)
  chronicle/<picture>     the stone shape of each unique and set item, see-through around it, lies on ch_cellstone
"""
import argparse, os, re, struct
import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

ap = argparse.ArgumentParser()
ap.add_argument('out'); ap.add_argument('--window-art', required=True); ap.add_argument('--hd', required=True)
a = ap.parse_args()
SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'plugin', 'src')
L = {m[1]: int(m[2]) for m in re.finditer(r'constexpr int (\w+) = (\d+);', open(os.path.join(SRC, 'chronicle_layout.h'), encoding='utf-8').read())}

def read(path):
    d = open(path, 'rb').read(); w, h = struct.unpack('<II', d[8:16])
    return Image.frombytes('RGBA', (w, h), d[40:40 + w * h * 4])
def write_raw(img, frame_w, path):
    w, h = img.size; px = img.convert('RGBA').tobytes()
    with open(path, 'wb') as f: f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, frame_w, w, h, 0, w // frame_w, 0, 0, len(px), 4) + px)
def save(img, name, frames=1):
    os.makedirs(a.out, exist_ok=True)
    write_raw(img, img.width // frames, os.path.join(a.out, name + '.sprite'))
    fw = max(1, img.width // frames // 2)
    write_raw(img.resize((fw * frames, max(1, img.height // 2)), Image.LANCZOS), fw, os.path.join(a.out, name + '.lowend.sprite'))
def nine(img, w, h, b):
    o = Image.new('RGBA', (w, h)); W, H = img.size
    xs, ys = [(0, b, 0, b), (b, W - b, b, w - b), (W - b, W, w - b, w)], [(0, b, 0, b), (b, H - b, b, h - b), (H - b, H, h - b, h)]
    for x0, x1, X0, X1 in xs:
        for y0, y1, Y0, Y1 in ys: o.paste(img.crop((x0, y0, x1, y1)).resize((X1 - X0, Y1 - Y0), Image.LANCZOS), (X0, Y0))
    return o

art = lambda n: read(os.path.join(a.window_art, n + '.sprite'))
personal = art('stash_personal')

tabs = art('stash_tabs4'); fw = tabs.width // 2
new = Image.new('RGBA', (L['TabW'] * 2, tabs.height))
for i in range(2):   # keep both ends and the gem in the middle, take the rest out left and right of it
    f = tabs.crop((fw * i, 0, fw * (i + 1), tabs.height)); q = (fw - L['TabW']) // 2; e = 60
    piece = Image.new('RGBA', (L['TabW'], tabs.height)); x = 0
    for x0, x1 in ((0, e), (e + q, fw - e - q), (fw - e, fw)):
        piece.paste(f.crop((x0, 0, x1, tabs.height)), (x, 0)); x += x1 - x0
    new.paste(piece, (L['TabW'] * i, 0))
save(new, 'stash_tabs5', 2)
shine = art('stash_tabnotification'); save(shine.resize((L['TabW'], shine.height), Image.LANCZOS), 'stash_tabnotification5')

stone = art('stash_materials').crop((440, 250, 1080, 690))
def plate_of(height):
    plate = Image.new('RGBA', (L['PlateW'], height))
    for j in range(height // stone.height + 1):
        for i in range(L['PlateW'] // stone.width + 1):
            s = stone
            if i % 2: s = s.transpose(Image.FLIP_LEFT_RIGHT)
            if j % 2: s = s.transpose(Image.FLIP_TOP_BOTTOM)
            plate.paste(s, (i * stone.width, j * stone.height))
    plate = ImageEnhance.Brightness(plate).enhance(0.72); plate.putalpha(255)
    d = ImageDraw.Draw(plate)
    d.rectangle((0, 0, plate.width - 1, plate.height - 1), outline=(12, 11, 10, 255), width=4)
    d.rectangle((3, 3, plate.width - 4, plate.height - 4), outline=(108, 78, 44, 255), width=2)
    return plate
save(plate_of(L['PlateH']), 'ch_plate')
save(plate_of(L['PadPlateH']), 'pad_ch_plate')
W, H, AT = L['PicW'], L['PicH'], (L['PicX'], L['PicY'])   # the item's area in a place
cell = nine(personal.crop((187, 327, 285, 425)), L['TileW'], L['TileH'], 12); cell.putalpha(255); save(cell, 'ch_cell')
sel = Image.new('RGBA', cell.size); ImageDraw.Draw(sel).rectangle((0, 0, cell.width - 1, cell.height - 1), outline=(226, 200, 124, 255), width=4); save(sel, 'ch_sel')
box = Image.new('RGBA', (L['BoxW'], L['BoxH']), (12, 11, 10, 255)); ImageDraw.Draw(box).rectangle((0, 0, L['BoxW'] - 1, L['BoxH'] - 1), outline=(150, 132, 86, 255), width=2)
for x in range(30, L['BoxW'] - 30):   # the thin line under the title, it fades to both ends
    w = L['BoxW'] - 60; k = min(1, min(x - 30, w - x + 30) / (w * .22)); box.putpixel((x, L['BoxLine']), tuple(round(v * (1 - k) + q * k) for v, q in zip((12, 11, 10), (150, 132, 86))) + (255,))
save(box, 'ch_box')
box = Image.new('RGBA', (L['PadBoxW'], L['PadBoxH']), (12, 11, 10, 255)); d = ImageDraw.Draw(box); d.rectangle((0, 0, L['PadBoxW'] - 1, L['PadBoxH'] - 1), outline=(150, 132, 86, 255), width=2); save(box, 'pad_ch_box')
# the game's button line at the bottom of its two windows, without the signs: ours lies over it (mainpanelbg, its second picture)
bar = read(os.path.join(a.hd, 'global', 'ui', 'controller', 'panel', 'mainpanelbg.sprite')).crop((2880, 1661, 5760, 1763)); save(bar, 'pad_ch_bar')
foot = personal.crop((L['FootX'], L['FootY'], L['FootX'] + L['FootW'], L['FootY'] + L['FootH'])); foot.putalpha(255); save(foot, 'ch_foot')

# ---- the game's empty slots -----------------------------------------------------------------------------------------------------
ui = lambda p: read(os.path.join(a.hd, 'global', 'ui', *p.split('/')) + '.sprite')
DOLL = ui('panel/hireling/hireablepanel/hireables_paperdoll')   # 0 bow, 1 spears, 2 swords, 3 shield
rgb = lambda im: np.asarray(im.convert('RGB')).astype(float)
picture = lambda c, alpha=255: Image.fromarray(np.dstack([np.clip(c, 0, 255), np.broadcast_to(alpha, c.shape[:2])]).round().astype('uint8'), 'RGBA')
blur = lambda m, r: np.asarray(Image.fromarray(np.clip(m, 0, 255).astype('uint8')).filter(ImageFilter.GaussianBlur(r))).astype(float)
shift = lambda m, dx, dy: np.roll(np.roll(m, dy, 0), dx, 1)
def outline(polygons, scale, soft):
    m = Image.new('L', (W * 4, H * 4), 0)
    for p in polygons: ImageDraw.Draw(m).polygon([(x * scale, y * scale) for x, y in p], fill=255)
    return m.resize((W, H), Image.LANCZOS).filter(ImageFilter.GaussianBlur(soft))

def empty_slot():   # the bow's slot without the bow: covered with stone from other spots of the same picture
    src = np.asarray(DOLL.crop((0, 0, W, H)).convert('L')).astype(float)
    m = Image.new('L', (W, H), 0)
    ImageDraw.Draw(m).polygon([(196, 0), (172, 8), (120, 70), (74, 140), (50, 205), (40, 300), (38, 392), (84, 392), (128, 262), (196, 96)], fill=255)
    bow = np.asarray(m) > 0; fine = src - blur(src, 12); out = fine.copy(); left = bow.copy()
    for dy, flip in ((-150, 0), (150, 0), (0, 1), (-190, 0), (190, 0), (-110, 1), (110, 1), (-230, 1), (230, 1)):
        f, b = (fine[:, ::-1], bow[:, ::-1]) if flip else (fine, bow)
        yy = np.arange(H) - dy; yc = np.clip(yy, 0, H - 1)
        take = left & ~b[yc] & ((yy >= 14) & (yy < H - 14))[:, None]; out[take] = f[yc][take]; left &= ~take
    for dy in range(-280, 281, 20):
        for dx in (0, -60, 60, -100, 100):
            yy, xx = np.arange(H) - dy, np.arange(W) - dx
            yc, xc = np.clip(yy, 0, H - 1)[:, None], np.clip(xx, 0, W - 1)[None]
            take = left & ((yy >= 14) & (yy < H - 14))[:, None] & ((xx >= 10) & (xx < W - 10))[None] & ~bow[yc, xc]
            out[take] = fine[yc, xc][take]; left &= ~take
    y, x = np.mgrid[0:H, 0:W]; edge = np.minimum.reduce([x, y, W - 1 - x, H - 1 - y])
    light = np.array([src[(edge == k) & ~bow].mean() if ((edge == k) & ~bow).any() else np.nan for k in range(W // 2)])
    light[60:] = np.nanmean(light[40:60]); light = np.convolve(np.pad(light, 3, 'edge'), np.ones(7) / 7, 'valid')
    return light[edge] + out, out
STONE, FINE = empty_slot()
TINT = rgb(DOLL.crop((605, 8, 785, 80))).mean((0, 1)); TINT = TINT / (TINT @ [.299, .587, .114])
stone = STONE[..., None] * TINT

# ---- runewords: one empty slot per category ---------------------------------------------------------------------------------------
own_slot = lambda n: ui('panel/inventory/inventory_paperdoll_' + n).crop((0, 0, W, H))
# outlines in the character's slot pictures: only the piece itself, nothing of the stone around it
AXE = [(142,68),(108,80),(72,110),(60,150),(55,200),(64,270),(90,350),(130,405),(180,445),(235,465),(243,455),(215,425),(202,385),(204,345),(225,315),(260,300),(285,298),(315,350),(390,500),(430,590),(480,690),(520,800),(530,860),(570,950),(620,1080),(645,1160),(652,1186),(690,1182),(710,1155),(690,1120),(660,1060),(620,970),(590,900),(560,830),(545,790),(490,670),(440,555),(400,460),(350,350),(335,285),(325,265),(345,250),(400,232),(455,232),(460,205),(443,160),(400,195),(340,215),(300,212),(265,190),(255,205),(250,235),(225,258),(190,262),(160,240),(125,190),(115,160),(125,110)]
BLADE = [(698,96),(660,130),(600,210),(540,310),(480,400),(425,485),(385,550),(330,640),(285,705),(262,755),(262,780),(330,808),(350,780),(410,680),(465,575),(520,480),(600,340),(655,230),(690,130)]
GUARD = [(202,738),(230,762),(262,778),(302,788),(335,822),(392,846),(386,856),(345,856),(295,842),(245,806),(215,772)]
GRIP = [(250,830),(180,958),(108,1092),(135,1112),(152,1078),(240,932),(294,846)]
HELM = [(375,43),(415,43),(455,58),(487,85),(503,120),(511,170),(512,215),(515,250),(505,267),(480,257),(466,256),(430,301),(395,333),(355,351),(351,330),(357,288),(330,300),(327,342),(314,347),(317,290),(317,218),(308,195),(299,160),(315,150),(313,110),(329,75),(350,54)]
CHEST = [(704,35),(713,48),(750,54),(794,41),(800,49),(827,62),(823,100),(837,182),(821,215),(823,262),(831,292),(815,320),(770,339),(730,344),(690,333),(650,306),(644,285),(655,255),(649,190),(641,150),(654,95),(667,54),(690,44)]
def weapons():   # the character's sword and axe, the bow of the Act 1 mercenary behind them
    m = Image.new('L', (788, 1568), 0); d = ImageDraw.Draw(m)
    for p in (BLADE, GUARD, GRIP, AXE): d.polygon([(x, y + 200) for x, y in p], fill=255)
    d.ellipse((60, 1300, 134, 1376), fill=255)
    m = np.asarray(m.resize((197, H), Image.LANCZOS).filter(ImageFilter.GaussianBlur(.7)).crop((0, 0, W, H))).astype(float)
    A, shadow = (m / 255)[..., None], (blur(shift(m, 5, 7), 5) / 255 * (1 - m / 255))[..., None]
    return rgb(DOLL.crop((2, 0, 2 + W, H))) * .92 * (1 - .7 * shadow) * (1 - A) + rgb(own_slot('weapon')) * 1.12 * A
def piece(name, points):
    m = outline([points], 4, .8); b = m.getbbox(); at = (round(W / 2 - (b[0] + b[2]) / 2), round(H / 2 - (b[1] + b[3]) / 2))
    mask = Image.new('L', (W, H), 0); mask.paste(m, at); mask = np.asarray(mask).astype(float)
    src = Image.new('RGB', (W, H)); src.paste(own_slot(name).convert('RGB'), at)
    A, shadow = (mask / 255)[..., None], (blur(shift(mask, 5, 7), 6) / 255 * (1 - mask / 255))[..., None]
    return stone * (1 - .65 * shadow) * (1 - A) + rgb(src) * A
FADE = 1 - 115 / 255   # mod.js ChFade: the dark layer over picture and runes of a runeword you do not have
KEPT, MISSING = 1.35, .62
slots = (weapons(), piece('headarmor', [((x - 210) / 2, y / 2) for x, y in HELM]), piece('chestarmor', [((x - 610) / 1.3, y / 1.3) for x, y in CHEST]), rgb(DOLL.crop((599, 0, 599 + W, H))))
def place(c):   # the slot pictures are as wide as two cells, the area of a place is a little wider
    p = cell.copy(); p.paste(picture(c).resize((L['AreaW'], H), Image.LANCZOS), (L['AreaX'], L['PicY'])); return p
def slot(c):   # a runeword: its area starts lower, below the line with the runes
    h = L['RwPicH']; p = cell.copy(); p.paste(picture(c).crop((0, (H - h) // 2, W, (H - h) // 2 + h)).resize((L['AreaW'], h), Image.LANCZOS), (L['AreaX'], L['RwPicY'])); return p
save(place(stone), 'ch_cellstone')
for i, c in enumerate(slots): save(slot(c * KEPT), 'ch_slot%d' % i); save(slot(c * MISSING / FADE), 'ch_slotdark%d' % i)

ring = ui('panel/gemsocket').crop((6, 6, 92, 92)); y, x = np.mgrid[0:86, 0:86]
r = np.array(ring); r[(x - 43) ** 2 + (y - 43) ** 2 < 36 ** 2] = 0
socket = Image.new('RGBA', (98, 98)); ImageDraw.Draw(socket).ellipse((9, 9, 89, 89), fill=(0, 0, 0, 150)); socket.alpha_composite(Image.fromarray(r, 'RGBA').resize((98, 98)))
save(socket.resize((L['SocketS'],) * 2, Image.LANCZOS), 'ch_socket')

# ---- the stone shapes ---------------------------------------------------------------------------------------------------------------
BRIGHT = 1.7   # how clear a missing item is (Skorbis: number 2 of three)
def relief(item):   # an item's picture pressed into the stone: its shape and its shadow, the rest see-through
    p = item.crop(item.getbbox()); q = min(1, (W - 10) / p.width, (H - 20) / p.height)
    if q < 1: p = p.resize((max(1, round(p.width * q)), max(1, round(p.height * q))), Image.LANCZOS)
    im = Image.new('RGBA', (W, H)); im.alpha_composite(p, (max(0, round((W - p.width) / 2)), max(0, round((H - p.height) / 2))))
    m, l = np.asarray(im.getchannel('A')).astype(float), np.asarray(im.convert('RGB').convert('L')).astype(float)
    lo, hi = np.percentile(l[m > 40], (4, 97)); l = np.where(m > 8, np.clip((l - lo) / max(30, hi - lo), 0, 1) * 255, 0)
    soft = blur(l, 1.0); A = blur(m, 1.2) / 255; shadow = .62 * blur(shift(m, 6, 8), 6) / 255 * (1 - A)
    edge = (blur(shift(m, 2, 2), 1.4) - blur(shift(m, -2, -2), 1.4)) / 255      # light from the upper left
    inner = (blur(shift(l, 1, 1), .8) - blur(shift(l, -1, -1), .8)) / 255
    body = np.clip(16 + FINE * .9 + soft / 255 * 13 + (soft - blur(l, 7)) / 255 * 22 - edge * 30 - inner * 26, 3, 82) * BRIGHT
    alpha = 1 - (1 - A) * (1 - shadow)                                          # shape over shadow (black) in one see-through picture
    c = np.where(alpha > 0, A * body / np.maximum(alpha, 1e-6), 0)
    return Image.fromarray(np.dstack([c, alpha * 255]).round().astype('uint8'), 'LA')
def save_relief(im, name):   # grey in steps of 3 and see-through in steps of 4 before the tint: no eye sees it, the download gets half as big
    for ext, p in (('.sprite', im), ('.lowend.sprite', im.resize((im.width // 2, im.height // 2), Image.LANCZOS))):
        c, m = (np.asarray(x).astype(float) for x in p.split()); m = np.minimum(255, np.round(m / 4) * 4); c = np.where(m > 0, np.round(c / 3) * 3, 0)
        write_raw(picture(c[..., None] * TINT, m), p.width, os.path.join(a.out, 'chronicle', name + ext))
os.makedirs(os.path.join(a.out, 'chronicle'), exist_ok=True)
done, size = {}, 0
for line in open(os.path.join(SRC, 'chronicle_items.inc'), encoding='utf-8'):
    if line[0] != '{': continue
    s = re.findall(r'"((?:[^"\\]|\\.)*)"', line); pic = s[8].replace('\\\\', '/').lower()
    if not pic: continue
    w, h = (int(v) for v in re.findall(r'-?\d+', re.sub(r'"[^"]*"', '', line))[5:7]); name = pic.rsplit('/', 1)[1]
    old = done.setdefault(name, (pic, w, h))
    if old[0] != pic or (old[1:] != (w, h) and w != 2): raise SystemExit('two pictures with one name, or one picture for two widths: ' + pic)
    done[name] = (pic, w, min(old[2], h))   # Blood Raven's Charge (2 x 4) has a 2 x 3 picture: in the higher box it keeps its size, the full width holds it
for name, (pic, w, h) in done.items():
    w, h = min(W, w * L['ItemCell'] + L['ReliefRim']), min(H, h * L['ItemCell'] + L['ReliefRim'])   # chronicle_logic.h PicSpot
    im = relief(ui(pic)).crop(((W - w) // 2, (H - h) // 2, (W + w) // 2, (H + h) // 2)); size += w * h * 5
    save_relief(im, name)
print('sprites written, %d stone shapes = %.1f MB' % (len(done), size / 1e6))
