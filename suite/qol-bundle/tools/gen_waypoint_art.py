"""Skorbis QoL Bundle - art of the taller Waypoint window (mod.js waypointWindow).

    python gen_waypoint_art.py <out folder> <extracted game data/hd folder>

<out folder> = the data mod's hd/global/ui/panel/skorbisqol (mod.js copies the sprites into the output mod). Everything is the game's own
art, made higher: a strip of it is used a second time where the pattern repeats best.
The side bar piece above the hinge (waypoint_sidebartop) is not made here: it is the UI Bundle's stash_sidebartop under its own name
(tools/copy_window_art.py of the UI Bundle).

  waypoint_bg        window 1162 x 1713 (the game's waypoints_base, 1507 high)
  waypoint_overlay   shade over the rows, 206 higher
  waypoint_row       row to travel to, 137 high instead of 129 (4 more above and below the picture), 3 frames
  waypoint_row_off   not found yet, 2 frames
  waypoint_row_here  where you are, 3 frames
+ a .lowend at half size.
"""
import os, struct, sys
import numpy as np
from PIL import Image

TALLER, ROW_EDGE, ROW_MORE = 206, 12, 4


def read(path):
    d = open(path, 'rb').read()
    w, h, _, frames = struct.unpack('<4I', d[8:24])
    return np.frombuffer(d, np.uint8, w * h * 4, 40).reshape(h, w, 4), struct.unpack('<H', d[6:8])[0], frames


def write(px, path, step, frames):
    h, w = px.shape[:2]
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sHHIIIIIIII', b'SpA1', 31, step, w, h, 0, frames, 0, 0, w * h * 4, 4) + px.tobytes())


def save(px, out, name, step, frames):
    write(px, os.path.join(out, name + '.sprite'), step, frames)
    # halve every frame by itself: the frames stand side by side
    pitch = px.shape[1] // frames
    half = [np.asarray(Image.fromarray(px[:, i * pitch:(i + 1) * pitch]).resize((pitch // 2, px.shape[0] // 2), Image.LANCZOS)) for i in range(frames)]
    write(np.concatenate(half, axis=1), os.path.join(out, name + '.lowend.sprite'), min(step // 2, pitch // 2), frames)
    print('ok', name, px.shape[1], 'x', px.shape[0])


def higher(px, more, top, bottom):
    """Repeat the strip [y, y + more) where the picture before and after it looks most alike."""
    a = px.astype(int)
    y = min(range(top, bottom - more), key=lambda v: np.abs(a[v - 3:v + 3] - a[v + more - 3:v + more + 3]).mean())
    return np.concatenate([px[:y + more], px[y:]])


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    out, game = sys.argv[1], os.path.join(sys.argv[2], 'global', 'ui', 'panel', 'waypoints')
    os.makedirs(out, exist_ok=True)
    for name, source in (('waypoint_bg', 'waypoints_base'), ('waypoint_overlay', 'waypoints_overlay')):
        px, step, frames = read(os.path.join(game, source + '.sprite'))
        save(higher(px, TALLER, 300, px.shape[0] - 120), out, name, step, frames)
    for name, source in (('waypoint_row', 'waypoints_button'), ('waypoint_row_off', 'waypoints_button_disabled'), ('waypoint_row_here', 'waypoints_button_active')):
        px, step, frames = read(os.path.join(game, source + '.sprite'))
        e, m, h = ROW_EDGE, ROW_MORE, px.shape[0]
        save(np.concatenate([px[:e + m], px[e:h - e], px[h - e - m:]]), out, name, step, frames)


if __name__ == '__main__':
    main()
