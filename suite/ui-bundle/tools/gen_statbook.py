#!/usr/bin/env python3
"""gen_statbook.py - the stat book's row table (Advanced Stats window).

ONE SOURCE OF TRUTH for which stat goes on which page / section: the lists below. The script reads the game's itemstatcost.txt + item-modifiers.json (enUS) and
writes ../plugin/src/statbook_rows.inc (pages, sections, rows: stat ids, value format, colour, label).

  python gen_statbook.py <game data folder>      e.g. the extracted 3.4 data folder that holds global\\excel + local\\lng

Rules:
- OUT (not a book row): character-sheet stats + item-only properties.
- Per-level / by-time stats are FOLDED: the game adds them into their target stat (itemstatcost op stat1), so the base row's
  effective total already holds them.
- Element min + max = ONE row ("Adds Fire Damage  10-20"), poison shown as total damage over its length (stat 59).
- Layered stats (class / tab / element / skill / aura / monster type) = one summary row (LAYER below).
Design credit: Nugwa, d2r-advanced-stats (MIT) - book idea, pages, label | value rows.
"""
import csv
import json
import os
import re
import sys

# page -> sections -> stat ids (A = by role). Pair ids (min, max) are written as tuples.
A = [
	('Offense', 'Damage', [25, 17, 18, 21, 22, 23, 24, 111, 121, 122, 180, 137, 343, 346]),
	('Offense', 'Elemental Adds', [(48, 49), (50, 51), (54, 55), (52, 53), (57, 58)]),
	('Offense', 'Attack Rating', [19, 119, 123, 124, 179, 342, 345]),
	('Offense', 'Strikes', [141, 136, 135, 337, 344, 347]),
	('Offense', 'Pierce & Defense Break', [115, 116, 120, 156]),
	('Offense', 'On Hit', [60, 62, 117, 112, 113, 134, 150, 81]),
	('Offense', 'Attack Speed', [93, 68]),
	('Spells', 'Spell Damage', [329, 330, 331, 332, 357]),
	('Spells', 'Enemy Resistance', [306, 307, 305, 308, 333, 334, 335, 336, 358, 366]),
	('Spells', 'Immunity Breakers', [189, 190, 187, 191, 192, 193]),
	('Spells', 'Casting', [105]),
	('Defense', 'Armor', [31, 16, 32, 33]),
	('Defense', 'Block', [20, 102, 348]),
	('Defense', 'Avoidance', [338, 339, 340]),
	('Defense', 'Damage Reduction', [36, 34, 35, 114]),
	('Defense', 'Shields', [361, 362]),
	('Defense', 'Recovery & Freeze', [99, 118, 153, 110]),
	('Defense', 'Thorns', [78, 128]),
	('Resistances', 'Resist', [39, 43, 41, 45, 37]),
	('Resistances', 'Max Resist', [40, 44, 42, 46, 38]),
	('Resistances', 'Absorb %', [142, 148, 144, 146]),
	('Resistances', 'Absorb flat', [143, 149, 145, 147]),
	('Skills & Procs', 'Skill Levels', [127, 83, 188, 126, 107, 97]),
	('Skills & Procs', 'Auras from Items', [151]),
	# chance to cast: one section per trigger (Skorbis' review 2026-12-05), rows "Level 15 Chilling Armor | 20%"
	('Skills & Procs', 'On Striking', [198]),
	('Skills & Procs', 'On Attack', [195]),
	('Skills & Procs', 'When Struck', [201]),
	('Skills & Procs', 'On Kill', [196]),
	('Skills & Procs', 'On Death', [197]),
	('Skills & Procs', 'On Level-up', [199]),
	('Skills & Procs', 'Charges', [204, 200]),
	('Skills & Procs', 'Minions', [155]),
	# flat Life / Mana / Stamina + attributes (Skorbis 2026-12-09: also in All Stats, not only the Charm Inventory filter)
	('Utility', 'Attributes', [0, 2, 3, 1]),
	('Utility', 'Life & Mana', [7, 9, 76, 77, 74, 27, 86, 138, 139]),
	('Utility', 'Movement & Stamina', [11, 96, 67, 28, 154]),
	('Utility', 'Finding', [79, 80, 85, 87]),
	('Utility', 'World', [89, 108]),
]
OUT = [75, 91, 125, 152, 157, 158, 205, 252, 253, 254,
       349,   # passive_summon_resist: belongs to the minions, not the character (Skorbis' review)
       341]   # passive_warmth: added into Regenerate Mana (ADD below)
# rows that add a second stat into their value (the tooltip names it): Regenerate Mana + Warmth (Skorbis' review)
ADD = {27: (341, 'Warmth')}
PAGES = ['Offense', 'Spells', 'Defense', 'Resistances', 'Skills & Procs', 'Utility']
HEAD_OF_PAGE = {'Offense': 0, 'Spells': 0, 'Defense': 1, 'Resistances': 1, 'Skills & Procs': 2, 'Utility': 3}   # All Stats headings
HEADS = ['Offense', 'Defense', 'Skills', 'Utility']

# stats without an item text (skill / class passive stats): own labels
PSEUDO = {67: 'Undiminished Move Speed', 68: 'Undiminished Attack Speed', 337: 'Critical Strike', 338: 'Dodge', 339: 'Avoid',
          340: 'Evade', 341: 'Warmth: Mana Regen', 342: 'Weapon Mastery: AR', 343: 'Weapon Mastery: Damage',
          344: 'Weapon Mastery: Crit', 345: 'Throw Mastery: AR', 346: 'Throw Mastery: Damage',
          347: 'Throw Mastery: Crit', 348: 'Weapon Block', 349: 'Summon Resist', 361: 'Psychic Ward',
          362: 'Psychic Ward Max'}
# 67 / 68 hold the base 100 (normal speed) + the skill bonus -> shown minus 100 ('B%'); to check against Stat Tooltips
PSEUDO_FMT = {67: 'B%', 68: 'B%', 342: 'P%', 343: 'P%', 345: 'P%', 346: 'P%', 361: 'N', 362: 'N'}
# labels where the stripped game text reads badly (short, Title Case)
LABEL = {
	0: 'Strength', 2: 'Dexterity', 3: 'Vitality', 1: 'Energy', 7: 'Life', 9: 'Mana', 11: 'Stamina',
	17: 'Enhanced Max Damage', 18: 'Enhanced Min Damage', 21: 'Minimum Damage', 22: 'Maximum Damage', 23: 'Minimum Damage (2nd)',
	24: 'Maximum Damage (2nd)', 25: 'Enhanced Damage', 111: 'Damage', 121: 'Damage to Demons', 122: 'Damage to Undead',
	180: 'Damage vs Monster Type', 137: 'Kick Damage', (48, 49): 'Adds Fire Damage', (50, 51): 'Adds Lightning Damage',
	(54, 55): 'Adds Cold Damage', (52, 53): 'Adds Magic Damage', (57, 58): 'Adds Poison Damage', 19: 'Attack Rating',
	119: 'Bonus to Attack Rating', 123: 'Attack Rating vs Demons', 124: 'Attack Rating vs Undead', 179: 'AR vs Monster Type',
	116: 'Target Defense', 120: 'Monster Defense per Hit', 156: 'Piercing Attack', 60: 'Life Stolen per Hit', 62: 'Mana Stolen per Hit',
	117: 'Prevent Monster Heal', 112: 'Hit Causes Monster to Flee', 113: 'Hit Blinds Target', 134: 'Freezes Target',
	150: 'Slows Target', 81: 'Knockback', 93: 'Increased Attack Speed', 105: 'Faster Cast Rate', 31: 'Defense', 16: 'Enhanced Defense',
	32: 'Defense vs Missile', 33: 'Defense vs Melee', 20: 'Chance to Block', 102: 'Faster Block Rate', 36: 'Physical Damage Reduced',
	34: 'Damage Reduced by', 35: 'Magic Damage Reduced by', 114: 'Damage Taken to Mana', 99: 'Faster Hit Recovery',
	118: 'Half Freeze Duration', 153: 'Cannot Be Frozen', 110: 'Poison Length Reduced', 78: 'Attacker Takes Damage',
	128: 'Attacker Takes Light. Dmg', 39: 'Fire Resist', 43: 'Cold Resist', 41: 'Lightning Resist', 45: 'Poison Resist',
	37: 'Magic Resist', 40: 'Max Fire Resist', 44: 'Max Cold Resist', 42: 'Max Lightning Resist', 46: 'Max Poison Resist',
	38: 'Max Magic Resist', 142: 'Fire Absorb %', 148: 'Cold Absorb %', 144: 'Lightning Absorb %', 146: 'Magic Absorb %',
	143: 'Fire Absorb', 149: 'Cold Absorb', 145: 'Lightning Absorb', 147: 'Magic Absorb', 127: 'All Skills', 83: 'Class Skills',
	188: 'Skill Tab', 126: 'Elemental Skills', 107: 'Single Skills', 97: 'Skills of Other Classes', 151: 'Aura When Equipped',
	198: 'Chance to Cast on Striking', 195: 'Chance to Cast on Attack', 201: 'Chance to Cast if Struck', 196: 'Chance to Cast on Kill',
	197: 'Chance to Cast on Death', 199: 'Chance to Cast on Level-up', 204: 'Charged Skills', 200: 'Finishers Keep Charges',
	155: 'Reanimate', 76: 'Maximum Life', 77: 'Maximum Mana', 74: 'Replenish Life', 27: 'Regenerate Mana', 86: 'Life after each Kill',
	138: 'Mana after each Kill', 139: 'Life after each Demon Kill', 96: 'Faster Run/Walk', 28: 'Stamina Regeneration',
	154: 'Slower Stamina Drain', 79: 'Extra Gold', 80: 'Magic Find', 85: 'Experience Gained', 87: 'Vendor Prices Reduced',
	89: 'Light Radius', 108: 'Monsters Rest in Peace', 141: 'Deadly Strike', 136: 'Crushing Blow', 135: 'Open Wounds',
	115: "Ignore Target's Defense", 329: 'Fire Skill Damage', 330: 'Lightning Skill Damage', 331: 'Cold Skill Damage',
	332: 'Poison Skill Damage', 357: 'Magic Skill Damage', 306: 'Enemy Fire Res. (Item)', 307: 'Enemy Light. Res. (Item)',
	305: 'Enemy Cold Res. (Item)', 308: 'Enemy Poison Res. (Item)', 333: 'Enemy Fire Resistance',
	334: 'Enemy Light. Resistance', 335: 'Enemy Cold Resistance', 336: 'Enemy Poison Resistance', 358: 'Enemy Magic Resistance',
	366: 'Enemy Physical Resistance', 189: 'Fire Immunity Sundered', 190: 'Light. Immunity Sundered',
	187: 'Cold Immunity Sundered', 191: 'Poison Immunity Sundered', 192: 'Phys. Immunity Sundered', 193: 'Magic Immunity Sundered',
}
# layered stats: how the plugin reads them (one summary row until Skorbis picks "one row per ...")
#   C = class (layer = player class), T = skill tab (sum of layers 0..63), E = element (sum 0..7), S = skill (count of skills),
#   K = skill+level packed (from the items), M = monster (monstats row)
#   A = adds the ADD stat (stat2) into the value
LAYER = {83: 'C', 188: 'T', 126: 'E', 107: 'S', 97: 'S', 151: 'S', 198: 'K', 195: 'K', 201: 'K', 196: 'K', 197: 'K', 199: 'K',
         204: 'K', 179: 'M', 180: 'M', 155: 'M'}
COLOUR = [('fire', 'r'), ('ltng', 'y'), ('light', 'y'), ('cold', 'b'), ('pois', 'g'), ('magic', 'm'), ('mag_', 'm')]
COLOURS = ['w', 'r', 'b', 'y', 'g', 'm', 'o']    # plugin order: white red blue yellow green purple gold
FORMATS = ['N', '+N', 'N%', '+N%', '-N%', 'YN', 'RANGE', 'POIS', 'P%', 'COUNT', 'B%']   # B% = value - 100, signed %


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	root = sys.argv[1]
	isc = list(csv.DictReader(open(os.path.join(root, 'global', 'excel', 'itemstatcost.txt'), encoding='latin-1'), delimiter='\t'))
	isc = [r for r in isc if r['Stat'] and r['Stat'] != 'Expansion']
	byid = {int(r['*ID']): r for r in isc}
	mods = json.load(open(os.path.join(root, 'local', 'lng', 'strings', 'item-modifiers.json'), encoding='utf-8-sig'))
	text = {m['Key']: m['enUS'] for m in mods}

	def gtxt(i):
		r = byid[i]
		return text.get(r['descstrpos'], '') or text.get(r['descstr2'], '')

	def fmt(i):
		if i in PSEUDO_FMT: return PSEUDO_FMT[i]
		if i in PSEUDO: return 'N%'
		t = gtxt(i)
		if '%d' not in t and '%+d' not in t and '%' not in t.replace('%%', ''): return 'YN'
		pct = '%%' in t
		if t.lstrip().startswith('-%d'): return '-N%' if pct else 'N'
		if '%+d' in t: return '+N%' if pct else '+N'
		return 'N%' if pct else 'N'

	def colour(name, i):
		if i in (60, 128): return 'r' if i == 60 else 'y'
		if i in (80, 89): return 'w'   # magic find / light radius: not elements
		if i == 62: return 'b'
		for k, c in COLOUR:
			if k in name: return c
		return 'w'

	rows, used, secs = [], set(), []
	for page, sec, ids in A:
		secs.append((PAGES.index(page), HEAD_OF_PAGE[page], sec))
		for i in ids:
			pair = isinstance(i, tuple)
			a, b = (i if pair else (i, -1))
			for x in (a, b):
				if x < 0: continue
				assert x not in used, x
				used.add(x)
			name = (byid[a]['Stat'] if a in byid else '')
			label = LABEL.get(i) or PSEUDO.get(a)
			if not label:
				label = re.sub(r'%[+]?d%%|%[+]?d|%s|%%|[:]', '', gtxt(a)).strip()
			f = ('POIS' if a == 57 else 'RANGE') if pair else ('COUNT' if LAYER.get(a) in ('S', 'K', 'M') else fmt(a))
			shift = int(byid[a]['ValShift'] or 0) if a in byid else 0
			layer = LAYER.get(a, '-')
			if a in ADD: b, layer = ADD[a][0], 'A'
			rows.append((len(secs) - 1, a, b, FORMATS.index(f), COLOURS.index(colour(name, a)), shift, layer, label))
	for i in OUT: used.add(i)
	unplaced = [i for i, r in sorted(byid.items()) if i not in used and not re.search(r'_(perlevel|bytime)$', r['Stat'])
	            and (r['descfunc'] or r['advdisplay'])]
	out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'plugin', 'src', 'statbook_rows.inc')
	with open(out, 'w', encoding='utf-8', newline='\n') as f:
		f.write('// GENERATED by suite/ui-bundle/tools/gen_statbook.py - do not edit; change the lists there.\n')
		f.write('// pages: %s | All Stats headings: %s\n' % (', '.join(PAGES), ', '.join(HEADS)))
		f.write('#pragma once\n')
		f.write('inline constexpr const char* BookPages[] = {%s};\n' % ', '.join('"%s"' % p for p in PAGES))
		f.write('inline constexpr const char* BookHeads[] = {%s};\n' % ', '.join('"%s"' % h for h in HEADS))
		f.write('struct BookSection { int page; int head; const char* name; };\n')
		f.write('inline constexpr BookSection BookSections[] = {\n')
		for p, h, s in secs: f.write('\t{%d, %d, "%s"},\n' % (p, h, s))
		f.write('};\n')
		f.write('// fmt: %s | col: %s | layer: - none, C class, T tab, E element, S skill, K skill+level, M monster, A adds stat2\n'
		        % (' '.join('%d=%s' % (k, v) for k, v in enumerate(FORMATS)), ' '.join('%d=%s' % (k, v) for k, v in enumerate(COLOURS))))
		f.write('struct BookRow { int sec; int stat; int stat2; int fmt; int col; int shift; char layer; const char* label; };\n')
		f.write('inline constexpr BookRow BookRows[] = {\n')
		for r in rows:
			f.write('\t{%d, %d, %d, %d, %d, %d, \'%s\', "%s"},\n' % (r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7].replace('"', '\\"')))
		f.write('};\n')
	print('%d sections, %d rows -> %s' % (len(secs), len(rows), os.path.normpath(out)))
	# text widths (no text measuring in the SDK): advance of ASCII 32..126 per 1000 em for the two fonts the book uses
	from PIL import ImageFont
	fonts = os.path.join(root, 'hd', 'ui', 'fonts')
	outw = os.path.join(os.path.dirname(out), 'statbook_fontw.inc')
	with open(outw, 'w', encoding='utf-8', newline='\n') as f:
		f.write('// GENERATED by suite/ui-bundle/tools/gen_statbook.py - advance widths of ASCII 32..126 per 1000 em (PIL, size 1000).\n#pragma once\n')
		for var, file in (('ExocetW', 'exocetblizzardot-medium.otf'), ('FormalW', 'formal436bt.ttf')):
			ft = ImageFont.truetype(os.path.join(fonts, file), 1000)
			ws = [int(round(ft.getlength(chr(c)))) for c in range(32, 127)]
			f.write('inline constexpr short %s[95] = {%s};\n' % (var, ', '.join(map(str, ws))))
	print('font widths ->', os.path.normpath(outw))
	# names for the "one row per ..." rows (Skorbis 2026-12-05): skills, classes, skill tabs, elements, monster types, monsters
	strs = {}
	sdir = os.path.join(root, 'local', 'lng', 'strings')
	# skills.json first: another strings file holds an older "skillname9" (Dangerous Strike) - the game shows Critical Strike
	order = ['skills.json', 'monsters.json', 'item-modifiers.json']
	for fn in order + [f for f in sorted(os.listdir(sdir)) if f not in order]:
		if fn.endswith('.json'):
			try:
				for m in json.load(open(os.path.join(sdir, fn), encoding='utf-8-sig')):
					strs.setdefault(m.get('Key'), m.get('enUS', ''))
			except (ValueError, AttributeError):
				pass
	tab = lambda f: [r for r in csv.DictReader(open(os.path.join(root, 'global', 'excel', f), encoding='latin-1'), delimiter='\t')]
	clean = lambda s: re.sub(r'\s+', ' ', re.sub(r'%[+]?d|ÿc.|\[[^\]]*\]', '', s or '')).strip()
	descname = {r['skilldesc']: strs.get(r['str name'], '') for r in tab('skilldesc.txt') if r['skilldesc']}
	skills = [r for r in tab('skills.txt') if r['skill']]
	sk = [''] * (max(int(r['*Id']) for r in skills) + 1)
	for r in skills:
		sk[int(r['*Id'])] = clean(descname.get(r['skilldesc'], '')) or r['skill']
	classes = [r for r in tab('charstats.txt') if r['class'] and r['class'] != 'Expansion']
	cls = [r['class'] for r in classes]
	tabs = [''] * 64
	for ci, r in enumerate(classes):
		for t in range(3):
			k = r.get('StrSkillTab%d' % (t + 1), '')
			tabs[ci * 8 + t] = re.sub(r'^[+\s]*(to\s+)?', '', clean(strs.get(k, ''))) if k else ''
	elems = ['', 'Fire', 'Lightning', 'Magic', 'Cold', 'Poison', '', '']
	ms = []
	for r in tab('monstats.txt'):
		if not r['Id'] or r['Id'] == 'Expansion': continue
		ms.append(clean(strs.get(r['NameStr'], '')) or r['Id'])
	outn = os.path.join(os.path.dirname(out), 'statbook_names.inc')
	q = lambda a: ', '.join('"%s"' % x.replace('\\', '\\\\').replace('"', '\\"') for x in a)
	with open(outn, 'w', encoding='utf-8', newline='\n') as f:
		f.write('// GENERATED by suite/ui-bundle/tools/gen_statbook.py - names for the per-skill / per-monster rows (enUS, 3.4 tables).\n#pragma once\n')
		f.write('inline constexpr const char* SkillNames[] = {%s};\n' % q(sk))
		f.write('inline constexpr const char* ClassNames[] = {%s};\n' % q(cls))
		f.write('inline constexpr const char* TabNames[64] = {%s};\n' % q(tabs))
		f.write('inline constexpr const char* ElemNames[8] = {%s};\n' % q(elems))
		f.write('inline constexpr const char* MonStatNames[] = {%s};\n' % q(ms))
	print('names: %d skills, %d classes, %d tabs, %d monsters -> %s' % (len(sk), len(cls), sum(1 for t in tabs if t), len(ms), os.path.normpath(outn)))
	# labels must fit the label cell: 430 panel units at point size 24, game draws Formal ~1.3x the PIL advance (measured in game)
	fw = ImageFont.truetype(os.path.join(fonts, 'formal436bt.ttf'), 1000)
	for r in rows:
		w = fw.getlength(r[7]) * 24 / 1000 * 1.3
		if w > 430: print('LABEL TOO WIDE (%d > 430): %s' % (w, r[7]))
	if unplaced:
		print('NOT PLACED (shown nowhere):', ', '.join('%d %s' % (i, byid[i]['Stat']) for i in unplaced))
	return 0


if __name__ == '__main__':
	sys.exit(main())
