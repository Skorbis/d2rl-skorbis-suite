"""Skorbis QoL Bundle - the smaller Identify button for the frames of the Skorbis UI Bundle on the stash.

    python gen_identify_button.py <out folder> <identify_button_4frames.png>

The strip = 392 x 98, PNG with alpha: normal, pressed, disabled, hover side by side. Writes identify_button_framed.sprite + .lowend.sprite to
<out folder>/SkorbisQolBundle/hd/global/ui/panel/skorbisqol. Same way as the Deposit button: gen_stash_buttons.py of the UI Bundle.
Stops when the picture is larger than the opening of the frame.
"""
import os
import sys

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'ui-bundle', 'tools'))
from gen_stash_buttons import framed, save, strip  # noqa: E402

OPENING = (77, 78)   # of the frame


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    frames = framed(strip(sys.argv[2]))
    for i, f in enumerate(frames):
        box = f.getchannel('A').point(lambda v: 255 if v > 60 else 0).getbbox()   # fainter = the glow
        left, right, up, down = 49 - box[0], box[2] - 49, 49 - box[1], box[3] - 49
        print('frame', i, 'picture', box[2] - box[0], 'x', box[3] - box[1], 'at', box[:2])
        if max(left, right) > OPENING[0] / 2 or max(up, down) > OPENING[1] / 2:
            sys.exit(f'frame {i} does not fit the opening {OPENING}')
    save(frames, sys.argv[1], 'SkorbisQolBundle', 'skorbisqol', 'identify_button_framed')


if __name__ == '__main__':
    main()
