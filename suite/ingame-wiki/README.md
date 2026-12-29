# Skorbis Ingame Wiki (D2RMM data mod)

Part of the Skorbis D2RLoader Suite. Overview of all bundles: [FEATURES.md](../../FEATURES.md).

## For players

**Skorbis Ingame Wiki** adds a **Wiki** button to both pause menus (Esc; D2RLoader's "Recreate Game" button stays) and the in-game
Wiki behind it. During D2RMM's Install it reads the game tables *after* every other mod and writes the 99 Wiki pages - Items,
Recipes, Characters (with Mercenaries), Affixes and World. So the pages always match your game - vanilla, or with other mods
(new uniques, changed set bonuses, new runewords, new cube recipes, changed mercenaries...).

**Needs:** D2R 3.4.95032, D2RLoader 1.4.2 or newer and D2RMM Custom. **Works alone** - no plugin needed, with or without the other Skorbis bundles.

**Mod list order** (D2RMM's Mods tab, top to bottom - the same for every Skorbis bundle):
1. **Skorbis Safeguards Bundle**
2. **Skorbis UI Bundle**
3. **Skorbis QoL Bundle**
4. **Skorbis Merc Bundle**
5. Your other mods.
6. **Skorbis Ingame Wiki** - always last, so its pages show your other mods' items, recipes and changes too.

Every bundle works without the others; use the ones you want.

"Your other mods" = anything that changes items, cube recipes, affixes, monsters, zones or mercenaries. Then *Install Mods* (game
closed). Change another mod later = Install again, the pages follow.

**What you see:**
- Items and properties of other mods appear like the vanilla ones, with their own text.
- A property that another mod adds **without** a tooltip text (properties.txt `*Tooltip` empty, or a code the table lacks) shows
  as a **grey** `code: value` line, so you still see that it is there. D2RMM's log names each such code once, with the items.
- A new unique or set item without its own picture shows its base item's picture.
- A property that rolls ONE option of a group (3.4 property groups: Opalvein, Rogue's Bow, the crafted sunder charms) shows
  a gold "One of the following:" line and every option below it.
- Runewords: a property the runeword formatter cannot show is left out (D2RMM's log names it).

**With a controller** (needs the Skorbis UI Bundle of Skorbis Suite 0.2.0 or newer, its plugin does the work): LB / RB = main tabs, LT / RT = sub tabs, D-pad left / right = third row,
sticks = scroll, D-pad up / down = sections, A = next level of a mercenary, B = close. Without that bundle the controller's pause menu gets no Wiki button.

**Turn it off:** untick Skorbis Ingame Wiki + Install = no Wiki button, no pages.

**A yellow "An assertion was caught and ignored" line in the console is harmless** when it says `Name of toggled panel is not a
child of SettingsPanel` and names a `SkorbisWiki...` page: the game notes once per game start that the page is not one of its own
Options pages; the page opens and works normally.

**Credits:** the Runewords list uses Finkster's "Runewords Info UI Panel for D2RMM" script (Nexus 417); the Bases, Uniques and
Sets layout and pictures come from jeffjks' "Item Dictionary for D2RMM" (Nexus 582). Details: **[CREDITS.md](../../CREDITS.md)**
(section "Skorbis Ingame Wiki") and `licenses/NOTICE-Finkster-jeffjks-Wiki.txt`.

## Development

Status 0.2.1: ALL 99 Wiki pages are written - Items 33, Recipes 18 (incl. Other), Characters 5, Mercenaries 17
(5 pages + 12 level-band pages), Affixes 17, World 9.
Mercenaries: skills, types, stats and gear come from the tables (hireling, monstats, itemtypes, inventory). A mod that adds a Necromancer for Act 4 gets 4 more pages.
The tables folder for an offline run needs `inventory.txt` too.

**No plugin:** the pages are panels in the layouts folder `global/ui/layouts/skorbis-ingame-wiki/` (panel names
`skorbis-ingame-wiki/SkorbisWiki...`), the art is in `hd/global/ui/d2rloader/skorbis-ingame-wiki/wiki/`. No plugin has the id
`skorbis-ingame-wiki`; the game opens the pages and finds the art without one (tested on D2RLoader 1.4.2).
`src/pause_menu.js` adds the Wiki button to both pause layouts (and D2RLoader's "Recreate Game" row when it is missing - D2RMM
reads the vanilla pause layouts, ours replace the loader's).
The root page `d2rmm/global/ui/layouts/skorbis-ingame-wiki/skorbiswikihd.json` is a plain file (copied, not generated).
Reference for byte checks = the last accepted offline output (or the installed pages).

With a controller: `controller\skorbis-ingame-wiki\skorbiswikihd.json` is the root page with places for the button signs, `pages.txt` beside it the list of pages
(`pad_page` in `src/layout.js`: neighbours of every tab, height, sections). The UI Bundle's `wiki_pad.cpp` reads it. The pages themselves are the same files as for the mouse.

## Folders
| Path | What |
|---|---|
| `d2rmm/mod.json` | D2RMM mod info (name, version, options) |
| `d2rmm/mod.js` | **GENERATED** by `tools/make_modjs.py` – never edit it by hand |
| `d2rmm/hd/global/ui/d2rloader/skorbis-ingame-wiki/wiki/` | The Wiki's art: tabs, picture frames, cube signs, notches (copied by the list `WIKI_ART` in `src/pause_menu.js`) and the scroll bar handles `scrollhandle<H>` (made by `tools/make_scrollhandle_sprites.py` from `scrollhandle.sprite` in the same folder, which is not shipped). Pictures are not in git (Blizzard-derived art) |
| `d2rmm/global/ui/layouts/skorbis-ingame-wiki/skorbiswikihd.json` | The root page (opens the first tab) |
| `src/*.js` | The sources, concatenated in the order of `SRC_ORDER` (make_modjs.py) into one scope |
| `src/vendor/finkster/` | Finkster's Runewords Info UI Panel 2.3 script, unchanged (its affix formatter) |
| `data/glyphs.json` | Glyph advances of the game font (Exocet Blizzard Mixed Caps), from `tools/measure_glyphs.py` |
| `data/item_images.json`, `data/unique_images.json` | Item Dictionary (jeffjks) code -> picture lists (whole-number floats of the recolouring keep their `.0`: make_modjs marks them, `pyFloats()` restores them) |
| `data/misc_texts.json` | Hand-written Miscellaneous texts (Materials, Potions, Quests) |
| `data/world_texts.json` | Hand-written World texts (super unique places keyed by the superuniques.txt `Superunique` column, unused rows, monster modifier texts); written by hand |
| `data/attack_anim.json` | Attack animation frames per class, mode and weapon (our breakpoint table, from the game's animdata) |
| `tools/run_offline.js` | D2RMM stand-in: runs `d2rmm/mod.js` on a tables folder, writes the pages, compares |

Why one generated file: a D2RMM mod is ONE `mod.js` run in a sandbox (QuickJS); it cannot `require` or read its own files.

## Build + check
`<D2RMM>` = the D2RMM Custom folder (its Electron runs the script as Node), `<tables>` = a folder with the game's
extracted `data\` folder in it (vanilla 3.4: `<tables>\data\global\excel\*.txt` and `<tables>\data\global\ui\layouts\*.json`, including
`pauselayouthd.json` + `pauselayoutgardenhd.json` for the Wiki button), `<ref>` = a reference folder from an earlier accepted run (made with `--affixes-out`, see below).
```
python tools\make_modjs.py
set ELECTRON_RUN_AS_NODE=1
"<D2RMM>\D2RMM Custom.exe" tools\run_offline.js <tables> <out folder> ^
   --ref <ref>\out\global\ui\layouts\skorbis-ingame-wiki --affixes-ref <ref>\items_affixes.json
```
Expected: `99 byte-identical, 0 different`, affixes `6 of 6 equal`, `warnings 0 errors 0`.
New reference: the same command without `--ref`/`--affixes-ref`, out folder `<ref>\out`, plus `--affixes-out <ref>\items_affixes.json`.
The two pause layouts the mod writes go to `<out folder>\json\` (to look at, not compared).
After a real D2RMM Install: `--ref` = the installed layouts folder of the game's mod -> must also be 99/99.

`--pre <other mod.js>` (repeatable) runs another D2RMM mod first in the same stand-in, like a mod ABOVE the Wiki in the list.
Tested with a small test mod (not in the repo): only
Unique Axes differs, 1 warning (`skorbis-test` without tooltip), and the real Install wrote the same 33 files.

## Rules (byte-identical output)
- Python `round()` = half to even -> `pyRound()`; `//` -> `floorDiv()`; `int(cell)` -> `num()`.
- Pages are written with `D2RMM.writeTxt` and our own `pyJson()` (= Python `json.dump(indent=1, ensure_ascii=False)`), so the
  bytes are the same in the harness and in a real Install. A float Python prints as `1.0` needs `new PyFloat(1)`.
- Text widths: `pen_w()` with `data/glyphs.json` = Pillow's `getlength()/1000 * FONT_EM + FONT_TRACK (+ FONT_SPACE)` (measured once).
- Every table is read through `tsvFile()` (a missing cell = `''`, a fresh copy per call). Finkster's script runs with a read-only
  D2RMM stand-in (`finkster_d2rmm()`): its own writes (helppanel, properties tooltips, runes order) never reach the output.
- The folder name of the pages (`skorbis-ingame-wiki/` panel names and messages, art path
  `d2rloader\skorbis-ingame-wiki\wiki\`) is set in `save()` (`NS` in layout.js).
- Runewords: Finkster's script runs a SECOND time, patched (make_modjs.py `RW_PATCHES`: slot loops 1..16,
  `dmg/lvl` + `extra-mag` in the priority list; each patch must match the expected number of times or the build stops). `runes.txt`
  is read with PickMode 0 property groups expanded (`expandAllGroups`). Runeword codes Finkster cannot show -> D2RMM log warning.
- Other mods:
  - A unique / set / gem property that gives no text (no `*Tooltip` in properties.txt, or a code properties.txt lacks) becomes a
    GREY `code: value` line (`UNKNOWN_MARK` in front, `affix_lines()` / the gem `HANG` line draw it grey) + ONE D2RMM warning
    per code with the item names. Codes that give no text on vanilla 3.4 already are in `AFX_SILENT` (affixes.js) and stay
    hidden, so the vanilla pages do not change. Crafting + magic affixes (plugin pages) drop such codes silently. Runewords:
    Finkster drops codes he does not know; the existing warning names them (no grey line there).
  - Pictures (`base_picture()`, pages_bases.js): unique by name -> Item Dictionary by base code -> a known code with the same
    `hd\items\items.json` asset (a new base that reuses a vanilla model). No guessed sprite paths (the grimoires' sprite is
    `tome`, their asset `tome_book`). Debug lines (D2RMM log level DEBUG) list the items shown with their base picture / with no picture; a BASE item
    with no picture is a warning.
  - Test: `python tools/make_test_tables.py <tables> <out folder> <items.json>` (`<items.json>` = the game's
    `data\hd\items\items.json`; an existing `<out folder>` is deleted first) = a changed copy of the 3.4 tables (new codes on The Gnasher, a
    Warlord's Lust bonus and El Rune, new uniques, two new bases + an items.json) -> `tools/run_offline.js <out folder> ...`:
    4 pages differ (Weapon Bases, Unique Axes, Common Sets, Runes) + 4 warnings. For vanilla with the picture fallback active
    add `data\hd\items\items.json` (extracted from the game's CASC storage) to the tables folder to test the picture fallback.
- hireling.txt's LAST column (`equivalentcharclass`) read '' through readTsv in a real D2RMM Install, while the harness had
  'ama' / 'bar' (cause unknown) -> `equivalent_class()` reads it from `D2RMM.readTxt`. Always compare a real
  Install with the offline run (installed pages vs the offline folder) before trusting the harness for a new table.
- Ethereal pictures: only the `eth_<base>` pictures in our art folder (blade, broad_axe, glaive, shadowkiller,
  `ETH_PICTURES` in pages_uniques.js); any other always-ethereal unique keeps its plain picture.
