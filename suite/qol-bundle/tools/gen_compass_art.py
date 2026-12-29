"""Skorbis QoL Bundle - the pictures of the Waypoint Compass.

Usage: python gen_compass_art.py <compass.png> <out folder>
compass.png = the picture of "Waypoint Compass" 0.6.12 by adhdandy (github.com/adhdandy/d2rl-waypoint-compass, src/compass.png, MIT,
licenses/LICENSE-adhdandy-waypoint-compass.txt). Writes compass_<size>.sprite (+ .lowend at half size) for the data mod's
hd/global/ui/panel/skorbisqol: the overlay makes a picture smaller without mip maps, so the plugin takes the one that is nearest to what it needs.
Small ones are a little brighter and sharper, or the pointer is lost. The middle of the picture = the middle it turns around.
"""
import os, struct, sys
from PIL import Image, ImageEnhance, ImageFilter

SIZES = (48, 64, 96, 128, 192, 256)

def write(img, path):
    img = img.convert('RGBA'); w, h = img.size; px = img.tobytes()
    open(path, 'wb').write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)

def picture(art, size):
    im = Image.new('RGBA', (size, size)); inner = size - 2   # one clear pixel round it, or the edge shows when it is turned
    small = art.resize((inner, inner), Image.LANCZOS)
    if size <= 128: small = small.filter(ImageFilter.UnsharpMask(1.0, 90 if size <= 64 else 60, 0))
    r, g, b, a = small.split()
    rgb = ImageEnhance.Brightness(Image.merge('RGB', (r, g, b))).enhance(1.35 if size <= 96 else 1.2)
    im.paste(Image.merge('RGBA', (*rgb.split(), a)), (1, 1))
    return im

art = Image.open(sys.argv[1]).convert('RGBA')
os.makedirs(sys.argv[2], exist_ok=True)
for size in SIZES:
    im = picture(art, size)
    write(im, os.path.join(sys.argv[2], 'compass_%d.sprite' % size))
    write(im.resize((size // 2, size // 2), Image.LANCZOS), os.path.join(sys.argv[2], 'compass_%d.lowend.sprite' % size))
print('%d pictures -> %s' % (len(SIZES), sys.argv[2]))
