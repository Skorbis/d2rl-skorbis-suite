"""Skorbis Safeguards Bundle - art of the vault window, made from the Skorbis stash art (UI Bundle, tools/gen_stash_art.py).

Usage: python gen_vault_art.py <...\\SkorbisUIBundle\\hd\\global\\ui\\panel\\skorbis> <...\\SkorbisSafeguardsBundle\\hd\\global\\ui\\panel\\skorbissafeguards>
Copies under our own names, so the window works without the UI Bundle: vault_bg (the shared stash page: 16 x 12 cells, page bar, gold plate),
vault_side (side bar top), vault_cell / vault_cur / vault_box (page grid cell, frame of the open page, search box); the 2 frames of the tab art
become vault_tab / vault_tab_on, and narrower (five tabs in the place of four) vault_tab5 / vault_tab5_on. Each with its .lowend.sprite.
vault_pad_bg = the shared page of the stash for a controller. vault_pad_bar = a copy of the QoL Bundle's armory_pad_bar (gen_armory_art.py), made by hand.
Sprites are not in git (.gitignore). Needs Pillow.
"""
import os, shutil, struct, sys
from PIL import Image

src, out = sys.argv[1:3]
os.makedirs(out, exist_ok=True)
for a, b in (('stash_shared', 'vault_bg'), ('stash_sidebartop', 'vault_side'), ('sg_cell', 'vault_cell'), ('sg_cur', 'vault_cur'), ('sg_box', 'vault_box'),
             ('pad_stash_shared', 'vault_pad_bg')):
    for end in ('.sprite', '.lowend.sprite'):
        shutil.copyfile(os.path.join(src, a + end), os.path.join(out, b + end))


def frames(name, targets, share=1.0):   # share = how much of the width
    for end in ('.sprite', '.lowend.sprite'):
        d = open(os.path.join(src, name + end), 'rb').read()
        w, h = struct.unpack('<II', d[8:16])
        n = struct.unpack('<I', d[20:24])[0]
        assert d[:4] == b'SpA1' and struct.unpack('<H', d[4:6])[0] == 31 and n == len(targets), (name, end)
        fw = w // n
        for i, t in enumerate(targets):
            rows = b''.join(d[40 + (y * w + i * fw) * 4:40 + (y * w + (i + 1) * fw) * 4] for y in range(h))
            wide = round(fw * share)
            if wide != fw:
                rows = Image.frombytes('RGBA', (fw, h), rows).resize((wide, h), Image.LANCZOS).tobytes()
            head = bytearray(d[:40])
            struct.pack_into('<H', head, 6, wide)
            struct.pack_into('<II', head, 8, wide, h)
            struct.pack_into('<I', head, 20, 1)
            struct.pack_into('<I', head, 32, len(rows))
            open(os.path.join(out, t + end), 'wb').write(bytes(head) + rows)


frames('stash_tabs4', ('vault_tab', 'vault_tab_on'))
frames('stash_tabs4', ('vault_tab5', 'vault_tab5_on'), 4 / 5)
print('vault art:', sorted(f for f in os.listdir(out) if f.startswith('vault_') and 'lowend' not in f))
