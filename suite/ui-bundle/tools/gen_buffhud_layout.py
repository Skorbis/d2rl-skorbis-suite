# Status HUD layout skorbis-ui-bundle/BuffHud (global/ui/layouts/skorbis-ui-bundle/BuffHudhd.json). The D2RMM data mod
# builds the same layout in mod.js statusHud(); this script is the reference (compare the JSON after a change).
# Based on Buff HUD 1.1.0's BuffHudhd.json (MindH1ve, MIT): same panel / grid / slot names. 8 x 4 slots, slot 00 next to the
# mana orb, filling leftwards then upwards; per slot a gold box frame, one Icon ImageWidget (the plugin sets its sprite from
# tools/gen_buffhud_icons.py), orange stack number, timer bar inside the box, countdown under it in three colours, tooltip
# hover area. Layout units (2160p); on a 1440p screen everything is 2/3. Usage: python gen_buffhud_layout.py [out.json]
import json, sys
ART = 'd2rloader\\skorbis-ui-bundle\\buffhud\\'
PITCH_X, PITCH_Y = 102, 118          # slot pitch
FRAME = 96                           # gold box (icon 78 at 9,9)
SLOT_H = 118                         # box + countdown line
COLS, ROWS = 8, 4                    # auras, buffs, debuffs
GRID_W = (COLS - 1) * PITCH_X + FRAME
GRID_H = (ROWS - 1) * PITCH_Y + SLOT_H
RIGHT, BOTTOM = 818, -205            # right edge / bottom of the grid
BAR = {'x': 12, 'y': 77, 'width': 72, 'height': 7}

def text(name, colour, visible=False):
    return {'type': 'TextBoxWidget', 'name': name, 'fields': {
        'visible': visible, 'text': '', 'fontType': '16pt',
        'rect': {'x': -16, 'y': FRAME - 2, 'width': FRAME + 32, 'height': SLOT_H - FRAME + 6},
        'style': {'pointSize': '$MediumFontSize', 'fontColor': colour,
                  'alignment': {'h': 'center', 'v': 'center'}, 'dropShadow': '$DefaultDropShadow',
                  'options': {'hideOverflow': True}}}}

def bar(name, colour):
    return {'type': 'GrowableImageWidget', 'name': name, 'fields': {
        'visible': False, 'rect': dict(BAR),
        'filename': ART + f'Bar_{colour}_Mid', 'leftCap/filename': ART + f'Bar_{colour}_Cap',
        'rightCap/filename': ART + f'Bar_{colour}_Cap',
        'leftCapOffset': {'x': 0, 'y': 0}, 'rightCapOffset': {'x': 0, 'y': 0}, 'placeCapsOutsideRect': False}}

def slot(i):
    row, col = divmod(i, COLS)
    children = [{'type': 'ImageWidget', 'name': 'Frame', 'fields': {
        'rect': {'x': 0, 'y': 0}, 'filename': ART + 'Slot_Frame'}}]
    children.append({'type': 'ImageWidget', 'name': 'Icon', 'fields': {
        'visible': False, 'rect': {'x': 9, 'y': 9}, 'filename': ART + 'icons\\gl_00'}})
    # Animation timer = Sweep: dark wedge over the icon (tools/gen_buffhud_sweep.py), under the stack number
    children.append({'type': 'ImageWidget', 'name': 'Sweep', 'fields': {
        'visible': False, 'rect': {'x': 9, 'y': 9}, 'filename': ART + 'sweep\\sweep_01'}})
    # stacks / charges: an orange number (like rune names) in the icon's bottom-right corner
    children.append({'type': 'TextBoxWidget', 'name': 'Stacks', 'fields': {
        'visible': False, 'text': '', 'fontType': '16pt',
        'rect': {'x': 36, 'y': 54, 'width': 56, 'height': 36},
        'style': {'pointSize': '$MediumFontSize', 'fontColor': '$FontColorOrange',
                  'alignment': {'h': 'right', 'v': 'bottom'}, 'dropShadow': '$DefaultDropShadow',
                  'options': {'hideOverflow': True}}}})
    # the skill level: white, top right, like the key on the skill icons
    children.append({'type': 'TextBoxWidget', 'name': 'Level', 'fields': {
        'visible': False, 'text': '', 'fontType': '16pt',
        'rect': {'x': 36, 'y': 7, 'width': 56, 'height': 36},
        'style': {'pointSize': '$MediumFontSize', 'fontColor': '$FontColorWhite',
                  'alignment': {'h': 'right', 'v': 'top'}, 'dropShadow': '$DefaultDropShadow',
                  'options': {'hideOverflow': True}}}})
    children.append({'type': 'ImageWidget', 'name': 'BarBack', 'fields': {
        'visible': False, 'rect': {'x': BAR['x'], 'y': BAR['y']}, 'filename': ART + 'Bar_Back'}})
    children += [bar('BarGold', 'Gold'), bar('BarRed', 'Red'), bar('BarGrey', 'Grey')]
    children += [text('CountWhite', '$FontColorWhite'), text('CountRed', '$FontColorRed'),
                 text('CountBlue', '$FontColorBlue')]
    children.append({'type': 'FocusableWidget', 'name': 'Tooltip', 'fields': {
        'visible': False, 'rect': {'x': 0, 'y': 0, 'width': FRAME, 'height': FRAME},
        'tooltipString': ' ', 'tooltipStyle': '$TooltipStyle'}})
    return {'type': 'Widget', 'name': f'BuffSlot{i:02d}', 'fields': {
        'visible': False,
        'rect': {'x': (COLS - 1 - col) * PITCH_X, 'y': (ROWS - 1 - row) * PITCH_Y, 'width': FRAME, 'height': SLOT_H}},
        'children': children}

layout = {'type': 'Panel', 'name': 'skorbis-ui-bundle/BuffHud',
          # priority -10: under the HUD (100) and the windows (0..10) and their side art (-1), so the belt popup and an open
          # window cover the slots; above the automap (-110)
          'fields': {'anchor': {'x': 0.5, 'y': 1.0}, 'priority': -10},
          'children': [{'type': 'Widget', 'name': 'BuffGrid',
                        'fields': {'rect': {'x': RIGHT - GRID_W, 'y': BOTTOM - GRID_H, 'width': GRID_W, 'height': GRID_H}},
                        'children': [slot(i) for i in range(COLS * ROWS)]}]}
out = sys.argv[1] if len(sys.argv) > 1 else 'BuffHudhd.json'
open(out, 'w', encoding='utf-8').write(json.dumps(layout, indent=2))   # plain JSON, no comments
print(out, 'grid', layout['children'][0]['fields']['rect'])
