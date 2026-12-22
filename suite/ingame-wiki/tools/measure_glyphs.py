# Skorbis Wiki data mod - glyph table for the game font (Exocet Blizzard Mixed Caps).
# Pillow getlength(ch) at size 1000 for every glyph.
# The mod divides by 1000 itself (float maths: getlength/1000*FONT_EM+FONT_TRACK(+FONT_SPACE)).
#   python measure_glyphs.py <font.otf> [out.json]
# <font.otf> = exocetblizzardot-medium.otf, extracted from the game files. The font itself is
# NOT in the repo (Blizzard file); only the measured advances are.
import hashlib, json, os, sys
from PIL import ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
if len(sys.argv) < 2:
    raise SystemExit('usage: python measure_glyphs.py <font.otf> [out.json]')
FONT = sys.argv[1]
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, '..', 'data', 'glyphs.json')

chars = [chr(c) for c in range(0x20, 0x7F)] + [chr(c) for c in range(0xA0, 0x180)]
chars += list('\u2013\u2014\u2018\u2019\u201C\u201D\u2022\u2026\u00D7')
font = ImageFont.truetype(FONT, 1000)
adv = {}
for ch in chars:
    adv[ch] = font.getlength(ch)
data = {
    'font': os.path.basename(FONT),
    'font_sha256': hashlib.sha256(open(FONT, 'rb').read()).hexdigest(),
    'size': 1000,
    'advance': adv,
}
os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
    json.dump(data, f, ensure_ascii=True, indent=0, sort_keys=False)   # repr floats = exact round trip in JS
print(len(adv), 'glyphs ->', OUT)
