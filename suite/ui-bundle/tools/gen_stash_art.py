"""Skorbis UI Bundle - the sprites of the stash search.

    python gen_stash_art.py <out folder> --hd <extracted game data/hd folder> --window-art <Skorbis window art folder>

<out folder> = the data mod's hd/global/ui/panel/skorbis (mod.js copies the sprites into the output mod). Every sprite is made at
its DRAW size (the game does not stretch ImageWidget sprites) from the game's own art, cut / 9-sliced / rotated like the approved design,
+ a .lowend at half size. Our own drawing; design of the page grid + search: Unique OC (none of his art is used here).

  ss_pw_t / _m / _b       wide panel strips 1160 wide (top 60, middle 100, bottom 60): the plugin stacks them to any height
  ss_note                 note editor 440 x 434: panel + text field (charactersheet_inset) + the 40 colour swatches
  ss_btn / ss_btn_lit     note editor buttons 192 x 54 (escapeoptions_button frames 0 / 1)
  ss_row_w                result rows 1116 x 62 (stash + pop-up), charactersheet_inset 9-sliced
  ss_sel_w/_p/_c          controller selector round a result row / pop-up page 262x54 / swatch 44x40
  ss_in_p                 search box I5 (chronicle_inputbox left/center/right) of the pop-up, 1080 x 60
  sg_cell                 Shared Page Grid cell 150 x 131 = one stash grid cell (from the Skorbis stash art) 9-sliced
  sg_cur / sg_match       gold frames 150 x 131: current page (3 px, light gold) / page matching the search (2 px, page-bar gold)
  sg_box                  grid search box 465 x 70: flat dark field, thin stone border (Skorbis v3)
  ss_bar                  Personal tab search bar 694 x 94 = the Shared page bar cut from the stash art, its text field
                          stretched over the arrow slots (posts kept, Skorbis v6l..v6r)
  ss_belt                 belt_uparrow scaled to 465 wide (Shared tab: opens the page list)
  ss_div_*                advancedcharactersheet_divider at 10 px: 1116 (lists), 940 (group header lines)
  ss_g_t / _m / _b        scroll groove pieces 28 wide (advancedcharactersheet_scrollbar), ss_knob = its gold knob 24 wide
  ss_arrow                small gold arrow of the hovered row
  sn_*                    page note editor, design B (Skorbis 2026-12-08): sn_panel 470 x 552
                          (black 85 % + stone border + the 40 swatches), sn_box 272 x 70 (= sg_box look), sn_btn / sn_btn_lit
                          212 x 66 (page cell 9-sliced, lit = gold frame), sn_sel 48 x 48 gold frame of the picked swatch.
                          Only needs sg_cell: python gen_stash_art.py <out folder> --note-b (reads <out>/sg_cell.sprite)
  sp_*                    Shared tab pop-up: sp_box 663 x 70 (= sg_box look, edges
                          on the page bar's gold frame), sp_cell 208 x 112 (stash cell 9-sliced like sg_cell), sp_cur 208 x 112.
                          Only needs sg_cell: python gen_stash_art.py <out folder> --popup (reads <out>/sg_cell.sprite)
"""
import os, struct, sys
from PIL import Image, ImageDraw

GOLD = (199, 179, 119, 255)
# 40 note colours, 8 x 5 (the mockup's palette; the plugin has the same list in stash_search.cpp)
WHITE, ORANGE, GREY = (215, 215, 215), (255, 168, 0), (110, 110, 110)
PALETTE = [WHITE, GOLD[:3], (0, 255, 0), (255, 255, 100), (110, 110, 255), ORANGE, (220, 90, 70), GREY,
           (255, 140, 140), (255, 190, 120), (255, 235, 160), (180, 240, 140), (140, 230, 200), (150, 215, 255), (180, 170, 255), (230, 160, 255),
           (230, 60, 60), (240, 130, 30), (230, 200, 40), (90, 200, 60), (40, 190, 160), (60, 150, 240), (120, 100, 240), (200, 80, 220),
           (150, 30, 30), (160, 80, 20), (150, 130, 30), (40, 120, 40), (20, 110, 100), (30, 80, 160), (70, 50, 150), (120, 40, 130),
           (255, 255, 255), (170, 170, 170), (120, 120, 120), (80, 80, 80), (160, 130, 90), (120, 95, 60), (196, 156, 100), (240, 220, 180)]
assert len(PALETTE) == 40


def read_sprite(path, frames=1, crop=True):
    d = open(path, 'rb').read()
    w, h = struct.unpack('<II', d[8:16])
    im = Image.frombytes('RGBA', (w, h), d[40:40 + w * h * 4])
    if frames > 1:
        im = im.crop((0, 0, w // frames, h))
    return im.crop(im.getbbox()) if crop else im


def write(img, path):
    img = img.convert('RGBA'); w, h = img.size; px = img.tobytes()
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)


def save(im, out, name):
    write(im, os.path.join(out, name + '.sprite'))
    write(im.resize((max(1, im.width // 2), max(1, im.height // 2)), Image.LANCZOS), os.path.join(out, name + '.lowend.sprite'))


def nine(src, b, w, h):
    """9-slice: corners kept, edges + middle stretched (as in the mockup)."""
    w, h = int(w), int(h)
    W, H = src.size
    bx, by = min(b, w // 2), min(b, h // 2)
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    pieces = [((bx, by, W - bx, H - by), (bx, by, w - bx, h - by)),
              ((bx, 0, W - bx, by), (bx, 0, w - bx, by)), ((bx, H - by, W - bx, H), (bx, h - by, w - bx, h)),
              ((0, by, bx, H - by), (0, by, bx, h - by)), ((W - bx, by, W, H - by), (w - bx, by, w, h - by)),
              ((0, 0, bx, by), (0, 0, bx, by)), ((W - bx, 0, W, by), (w - bx, 0, w, by)),
              ((0, H - by, bx, H), (0, h - by, bx, h)), ((W - bx, H - by, W, H), (w - bx, h - by, w, h))]
    for s, t in pieces:
        tw, th = t[2] - t[0], t[3] - t[1]
        if tw > 0 and th > 0:
            out.alpha_composite(src.crop(s).resize((tw, th), Image.LANCZOS), (t[0], t[1]))
    return out


def hslice(fr, w, l=30, r=30):
    out = Image.new('RGBA', (w, fr.height), (0, 0, 0, 0))
    out.alpha_composite(fr.crop((0, 0, l, fr.height)), (0, 0))
    out.alpha_composite(fr.crop((l, 0, fr.width - r, fr.height)).resize((w - l - r, fr.height)), (l, 0))
    out.alpha_composite(fr.crop((fr.width - r, 0, fr.width, fr.height)), (w - r, 0))
    return out


def hscaled(src, w, h, side):
    s = h / src.height
    sc = src.resize((max(1, round(src.width * s)), int(h)), Image.LANCZOS)
    e = max(1, round(side * s))
    out = Image.new('RGBA', (int(w), int(h)), (0, 0, 0, 0))
    out.alpha_composite(sc.crop((0, 0, e, sc.height)), (0, 0))
    out.alpha_composite(sc.crop((e, 0, sc.width - e, sc.height)).resize((int(w) - 2 * e, sc.height)), (e, 0))
    out.alpha_composite(sc.crop((sc.width - e, 0, sc.width, sc.height)), (int(w) - e, 0))
    return out


def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__); sys.exit(1)
    out = args[0]
    if '--hd' not in args or '--window-art' not in args:
        print(__doc__); sys.exit('give --hd (extracted game data\\hd) and --window-art (the Skorbis window art folder)')
    hd = args[args.index('--hd') + 1]
    win = args[args.index('--window-art') + 1]
    ui = os.path.join(hd, 'global', 'ui')
    S = lambda rel, frames=1: read_sprite(os.path.join(ui, rel + '.sprite'), frames)
    os.makedirs(out, exist_ok=True)

    LOGBG = S(r'controller\panel\messagelog\v2\messagelogbg')
    PARTY3 = S(r'controller\panel\party\v2\partygroupborder_3slots')
    SEL = S(r'controller\panel\controllerselector\controllerselectorborder')
    INSET = S(r'controller\panel\charactersheet\v2\charactersheet_inset')
    DIV = S(r'controller\panel\advancedcharactersheet\advancedcharactersheet_divider')
    GROOVE = S(r'panel\advancedcharactersheet\advancedcharactersheet_scrollbar')
    KNOB = S(r'panel\advancedcharactersheet\advancedcharactersheet_scrollindicator')
    BTN = S(r'controller\panel\escapemenu\escapeoptions_button')
    CHL, CHM, CHR = (S(r'panel\chronicle\chronicle_inputbox_' + p) for p in ('left', 'center', 'right'))
    BELT = S(r'panel\hud_02\belt_uparrow')
    STASH = read_sprite(os.path.join(win, 'stash_shared.sprite'), crop=False)

    def fill(w, h):
        return LOGBG.crop((40, 40, 40 + min(w, 1700), 40 + min(h, 1330))).resize((w, h))

    def panel(w, h):
        im = fill(w, h)
        im.alpha_composite(nine(PARTY3, 24, w, h))
        return im

    def selector(w, h):
        """controllerselectorborder round a w x h box: sprite (w+43) x (h+38), drawn at box x-15, y-18 (mock_v5.selector)."""
        W_, H_ = w + 43, h + 38
        top, mid, bot = (hslice(SEL.crop((i * 150, 0, i * 150 + 150, 48)), W_) for i in range(3))
        im = Image.new('RGBA', (W_, H_), (0, 0, 0, 0))
        for y in range(48, H_ - 48, 48):
            im.alpha_composite(mid.crop((0, 0, W_, min(48, H_ - 48 - y))), (0, y))
        im.alpha_composite(top.crop((0, 0, W_, min(48, H_))), (0, 0))
        im.alpha_composite(bot.crop((0, max(0, 48 - H_), W_, 48)), (0, max(0, H_ - 48)))
        return im

    def search_input(w, h):
        l = CHL.resize((round(45 * h / 113), h), Image.LANCZOS)
        r = CHR.resize((round(45 * h / 113), h), Image.LANCZOS)
        im = Image.new('RGBA', (w, h), (0, 0, 0, 0))
        im.alpha_composite(l, (0, 0))
        im.alpha_composite(CHM.resize((w - l.width - r.width, h), Image.LANCZOS), (l.width, 0))
        im.alpha_composite(r, (w - r.width, 0))
        return im

    # wide panel strips
    big = panel(1160, 1160)
    save(big.crop((0, 0, 1160, 60)), out, 'ss_pw_t')
    save(big.crop((0, 530, 1160, 630)), out, 'ss_pw_m')
    save(big.crop((0, 1100, 1160, 1160)), out, 'ss_pw_b')
    # note editor with field + swatches
    note = panel(440, 434)
    note.alpha_composite(nine(INSET, 22, 404, 58), (18, 52))
    d = ImageDraw.Draw(note)
    for i, col in enumerate(PALETTE):
        x, y = 22 + (i % 8) * 50, 126 + (i // 8) * 46
        d.rectangle((x, y, x + 38, y + 34), fill=col + (255,))
    save(note, out, 'ss_note')
    fw = BTN.width // 4
    for name, f in (('ss_btn', 0), ('ss_btn_lit', 1)):
        save(hscaled(BTN.crop((f * fw, 0, f * fw + fw, BTN.height)), 192, 54, 90), out, name)
    # rows + selectors
    save(nine(INSET, 22, 1116, 62), out, 'ss_row_w')
    for name, (w, h) in (('ss_sel_w', (1116, 62)), ('ss_sel_p', (262, 54)), ('ss_sel_c', (44, 40))):
        save(selector(w, h), out, name)
    # Shared Page Grid: cell = one stash grid cell 9-sliced (b 13 = border kept at the stash's own scale), frames, search box
    cell = STASH.crop((89, 229, 89 + 98, 229 + 98))
    save(nine(cell, 13, 150, 131), out, 'sg_cell')
    note_b(out, nine(cell, 13, 150, 131))
    popup(out, cell)
    for name, col, wd in (('sg_cur', (214, 190, 120, 255), 4), ('sg_match', GOLD, 3)):
        fr = Image.new('RGBA', (150, 131), (0, 0, 0, 0))
        ImageDraw.Draw(fr).rectangle((3, 3, 146, 127), outline=col, width=wd)
        save(fr, out, name)
    # result list background: black 75 % pieces 1116 / 880 wide, 100 high + 64..1 (the plugin stacks them to the
    # exact height, no overlap). Pictures, not a rectangle: under a see-through rectangle the stash grid takes the hover and the
    # rows' item text never shows.
    for w in (1116, 880):
        for h in (100, 64, 32, 16, 8, 4, 2, 1):
            save(Image.new('RGBA', (w, h), (0, 0, 0, 191)), out, 'sl_bg_%d_%d' % (w, h))
    box = Image.new('RGBA', (465, 70), (14, 13, 12, 255))
    bd = ImageDraw.Draw(box)
    bd.rectangle((0, 0, 464, 69), outline=(72, 66, 58, 255), width=4)
    bd.rectangle((4, 4, 460, 65), outline=(30, 28, 25, 255), width=2)
    save(box, out, 'sg_box')
    # search box (I5) of the pop-up
    save(search_input(1080, 60), out, 'ss_in_p')
    # Personal tab bar: the Shared page bar, its text field stretched over the arrow slots (as in the mockup)
    bar = STASH.crop((528, 1413, 1222, 1507)).copy()
    field = bar.crop((85, 14, 610, 84))
    e, fwid = 11, 669 - 22
    f2 = Image.new('RGBA', (fwid, field.height), (0, 0, 0, 0))
    f2.alpha_composite(field.crop((0, 0, e, field.height)), (0, 0))
    f2.alpha_composite(field.crop((e, 0, field.width - e, field.height)).resize((fwid - 2 * e, field.height), Image.LANCZOS), (e, 0))
    f2.alpha_composite(field.crop((field.width - e, 0, field.width, field.height)), (fwid - e, 0))
    bar.alpha_composite(f2, (22, 14))
    save(bar, out, 'ss_bar')
    save(BELT.resize((465, round(BELT.height * 465 / BELT.width)), Image.LANCZOS), out, 'ss_belt')
    for w in (1116, 940):
        save(DIV.resize((w, 10), Image.LANCZOS), out, 'ss_div_%d' % w)
    # scroll groove pieces (scaled to 28 wide, ends 20 source px) + knob 24 wide
    s = 28 / GROOVE.width
    g = GROOVE.resize((28, max(1, round(GROOVE.height * s))), Image.LANCZOS)
    eg = max(1, round(20 * s))
    save(g.crop((0, 0, 28, eg)), out, 'ss_g_t')
    save(g.crop((0, g.height // 2 - 50, 28, g.height // 2 + 50)), out, 'ss_g_m')
    save(g.crop((0, g.height - eg, 28, g.height)), out, 'ss_g_b')
    save(KNOB.resize((24, round(KNOB.height * 24 / KNOB.width)), Image.LANCZOS), out, 'ss_knob')
    arrow = Image.new('RGBA', (10, 16), (0, 0, 0, 0))
    ImageDraw.Draw(arrow).polygon([(1, 1), (8, 8), (1, 15)], fill=GOLD)
    save(arrow, out, 'ss_arrow')
    print('groove top %d px, belt %dx%d, knob %dx%d' % (eg, 465, round(BELT.height * 465 / BELT.width), 24,
                                                        round(KNOB.height * 24 / KNOB.width)))


# ---- page note editor, design B - geometry = stash_search.cpp Note* constants ------------------------------------------
NOTE_B = dict(W=470, H=552, SW=40, SP=52, SX=28, SY=170, BOXW=272, BTNW=212, BTNH=66)


def note_b(out, cell=None):
    if cell is None:
        cell = read_sprite(os.path.join(out, 'sg_cell.sprite'), crop=False)
    n = NOTE_B
    pan = Image.new('RGBA', (n['W'], n['H']), (0, 0, 0, 217))
    d = ImageDraw.Draw(pan)
    d.rectangle((0, 0, n['W'] - 1, n['H'] - 1), outline=(72, 66, 58, 255), width=3)
    d.rectangle((3, 3, n['W'] - 4, n['H'] - 4), outline=(30, 28, 25, 255), width=1)
    for i, col in enumerate(PALETTE):
        x, y = n['SX'] + (i % 8) * n['SP'], n['SY'] + (i // 8) * n['SP']
        d.rectangle((x - 2, y - 2, x + n['SW'] + 1, y + n['SW'] + 1), outline=(72, 66, 58, 255), width=1)
        d.rectangle((x - 1, y - 1, x + n['SW'], y + n['SW']), outline=(20, 18, 14, 255), width=1)
        d.rectangle((x, y, x + n['SW'] - 1, y + n['SW'] - 1), fill=col + (255,))
    save(pan, out, 'sn_panel')
    box = Image.new('RGBA', (n['BOXW'], 70), (14, 13, 12, 255))
    bd = ImageDraw.Draw(box)
    bd.rectangle((0, 0, n['BOXW'] - 1, 69), outline=(72, 66, 58, 255), width=4)
    bd.rectangle((4, 4, n['BOXW'] - 5, 65), outline=(30, 28, 25, 255), width=2)
    save(box, out, 'sn_box')
    btn = nine(cell, 13, n['BTNW'], n['BTNH'])
    save(btn, out, 'sn_btn')
    lit = btn.copy()
    ImageDraw.Draw(lit).rectangle((2, 2, n['BTNW'] - 3, n['BTNH'] - 3), outline=(214, 190, 120, 255), width=3)
    save(lit, out, 'sn_btn_lit')
    sel = Image.new('RGBA', (n['SW'] + 8, n['SW'] + 8), (0, 0, 0, 0))
    ImageDraw.Draw(sel).rectangle((0, 0, n['SW'] + 7, n['SW'] + 7), outline=(214, 190, 120, 255), width=3)
    save(sel, out, 'sn_sel')
    # arrow of the marked item's list row in the search colours (blue, orange, purple)
    for name, col in (('sl_sel_arrow', (130, 197, 255)), ('sl_sel_arrow_o', (255, 168, 0)), ('sl_sel_arrow_p', (190, 100, 255))):
        arrow = Image.new('RGBA', (10, 16), (0, 0, 0, 0))
        ImageDraw.Draw(arrow).polygon([(1, 1), (8, 8), (1, 15)], fill=col + (255,))
        save(arrow, out, name)
    print('note editor B sprites written')


# ---- Shared tab pop-up - geometry = stash_search.cpp PBox* / PC* ---------------------------------------------------------
def popup(out, cell=None):
    """cell = one stash grid cell (98 x 98 crop); without it the 150 x 131 sg_cell is 9-sliced again (same border)."""
    if cell is None:
        cell = read_sprite(os.path.join(out, 'sg_cell.sprite'), crop=False)
    save(nine(cell, 13, 208, 112), out, 'sp_cell')
    fr = Image.new('RGBA', (208, 112), (0, 0, 0, 0))
    ImageDraw.Draw(fr).rectangle((3, 3, 204, 108), outline=(214, 190, 120, 255), width=4)
    save(fr, out, 'sp_cur')
    box = Image.new('RGBA', (663, 70), (14, 13, 12, 255))
    bd = ImageDraw.Draw(box)
    bd.rectangle((0, 0, 662, 69), outline=(72, 66, 58, 255), width=4)
    bd.rectangle((4, 4, 658, 65), outline=(30, 28, 25, 255), width=2)
    save(box, out, 'sp_box')
    print('pop-up sprites written')


if __name__ == '__main__':
    if '--note-b' in sys.argv[1:]:
        note_b(sys.argv[1])
    elif '--popup' in sys.argv[1:]:
        popup(sys.argv[1])
    else:
        main()
