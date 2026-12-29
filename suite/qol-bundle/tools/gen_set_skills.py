"""Skorbis QoL Bundle - what the game's item sets add to skills, and the tree and element of every skill of a class, for the page
Skills of the Armory (plugin/src/armory_set_skills.inc).

    python gen_set_skills.py <folder with the game's excel .txt files> <armory_set_skills.inc>

The loader can not give these columns by name, so the plugin has them as a table of the unchanged game (3.4.95032).
"""
import csv
import sys


def rows(name):
    with open('%s/%s.txt' % (sys.argv[1], name), encoding='utf-8', errors='replace', newline='') as f:
        return list(csv.DictReader(f, delimiter='\t'))


STATS = {'item_addclassskills': 83, 'item_nonclassskill': 97, 'item_singleskill': 107, 'item_elemskill': 126, 'item_allskills': 127, 'item_addskill_tab': 188}
props = {r['code']: (r['func1'], STATS[r['stat1']], r['val1']) for r in rows('properties') if r['stat1'] in STATS and r['func1'] in ('1', '10', '21', '22')}
skills = {r['skill'].lower(): i for i, r in enumerate(rows('skills'))}
sets = [r for r in rows('sets') if r['index'] and r['index'] != 'Expansion']
items = [r for r in rows('setitems') if r['index'] and r['index'] != 'Expansion']      # as the game numbers them: the separator has no number
number = {r['index']: i for i, r in enumerate(sets)}
of = [number[r['set']] for r in items]


def gift(code, param, least, most, what):
    func, stat, val = props[code]
    assert least == most, what
    layer = 0 if func == '1' else int(val) if func == '21' else int(param) // 3 * 8 + int(param) % 3 if func == '10' else int(param) if param.isdigit() else skills[param.lower()]
    return stat, layer, int(least)


out = []
for i, r in enumerate(sets):
    size = of.count(i)
    for k in ('P', 'F'):
        for n in range(1, 9):
            for end in ('a', 'b') if k == 'P' else ('',):
                code = r.get('%sCode%d%s' % (k, n, end))
                if code in props:
                    out.append((i, -1, n if k == 'P' else size) + gift(code, *(r['%s%s%d%s' % (k, c, n, end)] for c in ('Param', 'Min', 'Max')), what=r['index']) + (r['index'],))
for i, r in enumerate(items):
    for n in range(1, 6):
        for end in 'ab':
            code = r.get('aprop%d%s' % (n, end))
            if code in props:
                assert r['add func'] == '2', r['index']                                # 2 = by the number of pieces worn
                assert not any(r['prop%d' % k] == code and r['par%d' % k] == r['apar%d%s' % (n, end)] for k in range(1, 10)), r['index']   # WithoutSet could not tell them apart
                out.append((of[i], i, n + 1) + gift(code, *(r['a%s%d%s' % (c, n, end)] for c in ('par', 'min', 'max')), what=r['index']) + (r['index'],))
desc = {r['skilldesc']: r for r in rows('skilldesc')}
kinds = []
table = rows('skills')
for first in (6, 36, 66, 96, 126, 221, 251, 373):                                       # = FirstSkill in armory_plan.h
    assert len({r['charclass'] for r in table[first:first + 30]}) == 1
    kinds += [int(desc[r['skilldesc']]['SkillPage']) - 1 + 4 * (r['EType'] == 'fire') for r in table[first:first + 30]]
with open(sys.argv[2], 'w', encoding='utf-8', newline='\n') as f:
    f.write('// made by tools/gen_set_skills.py from the tables of the game (3.4.95032), do not edit\n')
    f.write('constexpr std::array<std::uint8_t, %d> SetOf {%s};   // SetItems row -> Sets row\n' % (len(of), ', '.join(map(str, of))))
    f.write('struct SetGift { int set, item, from; SkillGift gives; };   // item -1 = the set itself, else only with this piece; from = so many different pieces are worn\n')
    f.write('constexpr SetGift SetGifts[] {\n' + ''.join('\t{%d, %d, %d, {%d, %d, %d}},   // %s\n' % g for g in out) + '};\n')
    f.write('// for a loader that does not give the columns: the tree of a skill (0 to 2), + 4 = fire. 30 for each class\nconstexpr std::array<std::uint8_t, %d> KindOf {%s};\n' % (len(kinds), ', '.join(map(str, kinds))))
print(len(of), 'pieces,', len(out), 'bonuses')
