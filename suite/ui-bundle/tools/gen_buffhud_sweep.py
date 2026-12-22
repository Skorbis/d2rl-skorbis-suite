# Status HUD "Animation timer = Sweep": see-through sprites laid over the 78 x 78 icon. Step k of STEPS darkens the part of
# the time that is gone (k / STEPS), clockwise from 12 o'clock, like a clock hand; sweephand_ adds a thin gold line at the
# edge of the dark wedge. The plugin swaps the sprite on the slot's Sweep ImageWidget as time passes (setImageSprite).
# Output: <out>/sweep_<kk>.sprite + .lowend.sprite and sweephand_<kk> (kk = 01..STEPS-1; step 0 = nothing, STEPS = all dark).
# Drawn 4x larger and scaled down for smooth edges. Usage: python gen_buffhud_sweep.py <out folder>
import math, os, struct, sys
from PIL import Image, ImageDraw

STEPS = 60
SIZE, LOW = 78, 39
DARK = (0, 0, 0, 150)
HAND = (230, 200, 120, 230)
out = sys.argv[1].rstrip('/\\') + '/'
os.makedirs(out, exist_ok=True)

def write(path, img):
    img = img.convert('RGBA'); w, h = img.size; px = img.tobytes()
    open(path, 'wb').write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, w, w, h, 0, 1, 0, 0, len(px), 4) + px)

def frame(k, hand):
    big = SIZE * 4
    m = Image.new('RGBA', (big, big), (0, 0, 0, 0))
    d = ImageDraw.Draw(m)
    end = -90 + 360 * k / STEPS
    d.pieslice((-big // 2, -big // 2, big + big // 2, big + big // 2), -90, end, fill=DARK)
    if hand:
        a = math.radians(end)
        c = big / 2
        d.line((c, c, c + math.cos(a) * big, c + math.sin(a) * big), fill=HAND, width=8)
    return m

for k in range(1, STEPS + 1):
    for hand, name in ((False, 'sweep'), (True, 'sweephand')):
        if hand and k == STEPS: continue   # all gone: no hand
        img = frame(k, hand)
        write(f'{out}{name}_{k:02d}.sprite', img.resize((SIZE, SIZE), Image.LANCZOS))
        write(f'{out}{name}_{k:02d}.lowend.sprite', img.resize((LOW, LOW), Image.LANCZOS))
print('sweep sprites', STEPS, 'steps ->', out)
