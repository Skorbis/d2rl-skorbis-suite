# Skorbis UI Bundle

A D2RLoader plugin (`d2rl-skorbis-ui-bundle.dll`) plus a D2RMM data mod ("Skorbis UI Bundle"), part of the Skorbis D2RLoader
Suite. Overview of all bundles: [FEATURES.md](../../FEATURES.md).

**Needs:** D2R 3.4.95032 and **D2RLoader 1.4.2 or newer**.

> **Keep your settings:** a D2RMM *Install Mods* wipes every plugin's settings (`d2rloader\config`). Install the
> [Skorbis Safeguards Bundle](../safeguards-bundle/README.md) to keep them: it puts them back at the next game start.

> **Settings in the game:** the Extensions tab (overview, settings, profiles,
> other plugins) is part of the [Skorbis Safeguards Bundle](../safeguards-bundle/README.md). This
> bundle hands its settings to the tab; without the Safeguards Bundle they are in
> `d2rloader\config\skorbis-ui-bundle.toml` (changes there work at once).

## What you get (0.15.1)

- **Windows and grids** (data mod, one option each) - taller Character window with a 10-field box (the game fills the 4
  resistances; the other 6 values come with Stat Tooltips), taller Mercenary window with a clean background and room for 11 skill icons,
  Inventory 10x6,
  Stash 16x12 with Personal / Shared / Socketables / Materials tabs, Horadric Cube 6x6 (needs Stash 16x12), Advanced Stats
  window as tall as the Character / Mercenary window (longer list, fewer scrolls).
  **Save warning:** items outside the vanilla grids only exist while the grid options are on. With the [Skorbis Safeguards Bundle](../safeguards-bundle/README.md#before-you-remove-a-bundle)
  installed they go into its vault when you switch a grid off; without it, move them out first. Back up your saves.
- **Stat book in the Advanced Stats window** (comes with the data mod option "Advanced Stats window"; on / off = module Advanced Stats in Options > Extensions) - "Filter:" dropdown with
  All Stats (under Offense / Defense / Skills / Utility), the pages Offense, Spells, Defense, Resistances, Skills & Procs,
  Utility and each of their sections, and Charm Inventory (only what the charms in the Charm Inventory page give, summed from
  their item stats; rows at 0 hidden; hover = how many charms); a search slot (match in blue, orange or
  purple, bold + underlined; setting "Search colour"); label | value rows with raw totals, 0 = grey; one row per skill / skill tab / class / aura; chance to cast per
  trigger (On Striking, When Struck, ...) as "Level 15 Chilling Armor | 20%"; charges; hover a row = where it comes from
  (item slots, the rest = skills, auras, base); while the Stat Tooltips module is on, the row tooltips use its style -
  raw total, item slots as in the Character window (Main-Hand, Off-Hand ...), skills / auras / curses by name (merc auras too),
  set bonus, base (quests, stat points, mercenary base) - no breakpoints, penalties or caps; also on skill rows and the merc page. While the merc window is open the book shows the mercenary
  ("Mercenary: <page>", no Charm Inventory / Immunity Breakers). Settings: hide rows at 0, open at (All Stats / last used /
  a page), coloured values (off = white). Console `skbook` (`skbook src` = the item stat entries in the loader log).
  Design credit: Nugwa, d2r-advanced-stats (MIT).
- **Stash Navigation** (data mod option "Stash Navigation (page grid + search)", needs Stash 16x12, + module Stash Navigation) -
  sections with their own on/off in Options > Extensions:
  - *Shared Page Grid* - the shared pages as a 3 x 11 grid in the gap between Stash and Inventory (the bottom row ends with
    the stash; wheel or the thin scroll bar for the rest, it follows the shown page). Number and note in the page's colour
    (default = the gold of the page bar), current page with a gold frame. Search box on top: type a page number ("11") or
    part of a note ("mag"); the results drop down as "Page 34 | Magic" with the matched part in the search colour and matching pages get
    a gold frame. Click a row (or Enter) = the stash goes to that page. Esc / x clears. Right-click a page = note editor (text
    + 40 colours); the page bar shows the note: "Page 34 / 99 - Magic" (notes in `[stash_notes]` of the settings file). The
    first time, the notes and colours of Unique OC's Stash Page Grid (`stash-page-grid.toml` in the same config folder) are
    imported once. Settings: grid on every stash tab (default: on; off = only on the Shared tab), note on the page bar. Console `skstash`.
  - *Item Search* - one search over the personal stash, every shared page and the Socketables / Materials tabs (the item
    text, all typed words must match), results grouped by page, hover = item text, click = jump + a marker effect on the item
    (Orbit, Starlight or Embers - Unique OC's own effects, with credit), "Search colour" = Blue, Orange or Purple for the text and the effect, the other items dimmed. Search places: the page grid's box, the
    Personal tab box and a pop-up on the Shared page bar arrow. To jump from the Personal tab to a shared page the plugin
    clicks the Shared tab itself (the mouse pointer jumps there for a moment) - the game has no message to pick a stash tab.
  Other stash plugins: do not run a second page grid or stash search (Unique OC's Stash Page Grid, StashSearch.dll) at the
  same time - they draw over the same place and take the mouse there.
  Design: Unique OC's Stash Page Grid. Our own code, except the marker effects (`selection_fx.cpp` = his code, with
  credit) - see CREDITS.
- **Stat Tooltips** (module Stat Tooltips + the Character / Mercenary window widgets) - the Character window's
  Physical Resistance, Movement Speed, Attack Speed, Cast Speed, Hit Recovery and Block Recovery values with tooltips:
  breakpoints and frames per class (weapon / form tables, dual wield), where each value comes from (slot by slot, skills,
  auras, set bonuses). Tooltips on Strength / Dexterity / Vitality / Energy, the four resistances (difficulty, maximum),
  Life / Mana / Stamina (base, levels, attributes, quests, items) and Defense (chance to be hit, chance to block). Mercenary
  window: Physical Resistance value + tooltips on Life, Strength, Dexterity, Damage, Defense, the resistances and the skill icons (his own level and what each item
  adds, damage with synergies, frames per attack or cast and the next step). Charms
  count as our Charm Inventory says. Attack Damage / Attack Rating
  tooltips on both skill blocks (damage maths, critical chance, Crushing Blow, Open Wounds, attack speed, accuracy, chance
  to hit, on hit, chance to cast). Settings: Character window, Mercenary window. Console `skbp`, `skmerc`. Spell tooltips (base damage at
  the skill level, synergies, skill damage %, enemy resistance, cast speed + cooldown), aura tooltips (level + its sources, what
  it does) and summons.
- **Belt Notches** (data mod option "Belt notches" + module Belt Notches) - one small mark per belt row on each HUD belt slot
  (only as many rows as the worn belt has), next potion first: potion colours, hollow marks for Town Portal / Identify scrolls,
  dark for an empty row. Settings: dots or bars, right edge, under or above the slot (Top = clear of the controller hotkey numbers), size, the colours (40-colour palette), position
  nudge. Console `skbelt`.
- **Orb Values** (data mod option "Orb values" + module Orb Values) - life and mana in the middle of the orbs instead of the
  line above them: "1072 / 1072" with a gold "100%" below (Both), Values, Percent or Off (the game's own line). Console `skorb`.
- **Item Quantity** (data mod option "Item quantity numbers" + module Item Quantity) - a small white number bottom-right on
  keys, quivers, tomes and throwing weapons in the inventory, the stash (personal + the shown shared page) and the cube
  window, drawn by the game (under tooltips and window art); option "On equipped weapons" (off by default) adds the hand
  slots (quiver, throwing weapons). Console `skqty`.
- **Perfect Items** (plugin only, module Perfect Items) - uniques, sets and runewords with every ranged roll at its best end:
  a "Perfect" line on top of the tooltip, an effect around the tooltip box (Embers, Orbit, Static or Off) and an
  effect on the item in the inventory, the stash (personal, shared page, cube grid) and the cube window (Starlight,
  Embers, Orbit, Static or Off); equipped items too with "Equipped items" (off by default); effect size; "Colour" =
  Purple, Orange or Blue for the line and the effects. Starlight and Embers are adapted from Unique OC's effects, with
  credit. Merc gear gets the line and the tooltip effect. The tooltip box is read from the game (own hook, method by
  Wild Healer); after a game patch that changes that code the tooltip effect stays off. Consoles `skperfect` (why the
  last hovered item is / is not perfect) and `skfx`.
- **Mini Views** (data mod option "Mini views" + module Mini Views) - see-through copies of the Charm Inventory and the Belt (far left; the
  charm view has the Charm Inventory's size and needs it on) and the Inventory and Horadric Cube (far right) at the screen edges, with gold labels. Items show their real picture (rings, amulets, charms and
  jewels with their own picture variant, read from the game; after a game patch that moves it they show their first picture) or
  quality-coloured tiles (the belt then shows the Belt Notches dots in their colours). The game draws them under open windows
  and tooltips. Our Charm Inventory window counts as a left window. Settings: each view Off / On / While key held (shown, and taking up space, only while the hotkey "Show Mini Views (hold)" is down, so the views above it move up and down with the key - Options > Controls > Skorbis, no default key), Belt side (Left, or Right on top of the right stack), Pictures / Tiles, dim pictures, item backgrounds, labels, dark box, position nudge.
  The Charm Inventory view comes with Charm Inventory. Console `skmini`. Idea "Inventory Fill / Cube Fill" by Wild Healer.
- **Inventory Buttons** (plugin module Inventory Buttons; the data mod always writes the small button layouts) - 4 button slots
  under the inventory grid: two left of the gold box, two right of it. Settings: Slot 1..4 = None or any loaded button feature;
  a button picked for a second slot moves there. Empty slots show nothing. Other plugins can put their buttons into the
  slots through the shared service "inventory-slots" (`plugin/src/inventory_slots_api.h`). The Charm Inventory button sits in
  slot 4 by default (see below); while slot 1 was never set it shows the first button another plugin adds. Console `skslots`.
- **Charm Inventory** (plugin module + data mod windows) - our own charm inventory, no other plugin needed (own code on
  the D2RLoader SDK after Dimentio's Charm Inventory idea and feature list, with his permission). Charms go into an extra page
  "charms" in their own window, 1713 high like the other Skorbis windows, one look per size: 5x4 and 10x4 with the big charm
  emblem, 6x6, 10x6 and 10x8 with a smaller emblem, 10x12 plain stone, our knot pattern behind the cells. Only charms (small, large, grand,
  sunder) fit. By default only charms in the page give their bonuses; other charms get the inactive tint.
  Only one of each unique charm goes in (setting, on): a second Annihilus is refused, its tooltip says "Already one in the Charm
  Inventory". Spare ones can lie in the inventory, where they give nothing.
  Open: Inventory Buttons slot 4 (bronze charm button), hotkey "Open Charm Inventory" (Options > Controls > Skorbis, no default
  key) or console `skcharm`; Escape closes it. Moves: Ctrl + Left Click between inventory and the open window; Ctrl + Alt + Left
  Click from inventory / cube / personal + shared stash straight into the page (window open or closed) and back; hotkey "Move
  hovered charm to/from Charm Inventory". Charm tooltips say "Ctrl + Left Click to Move" (not "Drop") while the window is open; with the window closed our
  "Ctrl + Alt + Left Click" hint is added. Plugin service "charms" v1 (isCharmPageOpen / toggleCharmPage / moveHoveredCharm).
  Settings (Options > Extensions > Charm Inventory): size (default 10x4), inventory charms count too, inactive charm colour -
  these three need a Diablo II restart - only one of each unique charm, Ctrl + Alt + Left Click, tooltip hints, start items for new
  characters (off; list = `start_item_list = "cm1,cm2"` in the toml, each a Magic charm, once per new character).
  SAVE WARNING: the page is part of the character save. Without the UI bundle the loader backs up the save and takes those
  charms out. With the Skorbis Safeguards Bundle installed these charms, and the spare unique ones below, go into its vault. Make the size smaller only with an empty page: a charm outside the new size = the loader refuses the character
  ("BadInventory", nothing lost) until the size is big enough again. SPARE UNIQUE CHARMS (a second Annihilus, Torch, Gheed's Fortune or
  Crafted Sunder charm in the inventory): put them in the stash before you switch on "Inventory charms count too", switch Charm Inventory or the
  bundle off or remove it. The game's limit of one comes back then, and the game deletes the extra ones when the character loads. Coming from Dimentio's Charm Inventory: back up your saves
  and untick his plugin in D2RMM - his page's charms show up in ours (retail saves keep one custom page). While his plugin is
  loaded our module stays off (grey note in Extensions). Window art from `tools/gen_charm_art.py`, built from Dimentio's art
  with his permission (CREDITS.md). Console `skcharm` (toggle), `skcharm state`, `skcharm log`.
- **Status HUD** (data mod option "Status HUD" + module Status HUD; a port of Buff HUD 1.1.0 by MindH1ve, MIT) - your auras,
  buffs and debuffs as icons next to the mana orb, 8 x 4 slots: gold auras first, then buffs, red debuffs last. Countdowns
  (red under 10 s, blue for item procs and absorb pools), the level the buff was cast at (bottom right, colour or off in the settings; it stays when your skill level changes, until you cast again), stack numbers (orange, top right: Frenzy, Maul, Feral Rage, Assassin charges),
  animation timer Off / Bars / Sweep / Sweep + hand. Tooltips (optional): name and level, where it comes from (items,
  mercenary, summon, the monster that cursed you), your skill level now when it is another one, time left, what it does.
  Shrines (all ten with a time) and antidote, thawing and stamina potions have their own icons; setting "Shrine icons": Gold, Gold + colours,
  Silver or Silver + colours. No engine hook. Console `skstatus`.
- **Skill key bar: 6 per row** (data mod option) - with the game option "Display Active Skill Bindings" on, 6 bound skills per
  row from the game's own start, rows going up, clear of the Status HUD.
- **Monster HUD** (data mod option "Monster HUD": Skorbis or Native; based on CelestialRayOne's Monster Display 1.0.19, MIT) -
  a frame by monster type (steel, gold with a skull for uniques, a big frame and double-width bar for act bosses), exact life
  and percent, "Level N <type>", affixes, Aura Enchanted with the aura's level, the resistances your hits meet (sunder and
  -enemy resistance counted) and the immunities (Text, Icons or Game). Native = D2RLoader's own HUD ("Show monster details" on).
  Two engine hooks, byte-checked on D2R 3.4.95032; the module stays off on any other build. Console `skmd`.
- **Floating Numbers** (module; based in part on PyreFly's Floating Damage, with his permission) - the damage you, your
  mercenary and your summons deal above every monster you hit (one running total per monster, or one number per hit that pops,
  rises and spreads); a new best hit flashes orange, crits are gold; damage you take (red) and life you gain (green) beside your
  character; optional DPS counter (last 5 s). Small hits (thorns, auras) hidden or merged. The crit mark comes from
  D2RLoader's hit events. Console `skfloat`, `skfloat test`.
- **Settings** - every module has its on/off switch and settings in `d2rloader\config\skorbis-ui-bundle.toml`. With the
  [Skorbis Safeguards Bundle](../safeguards-bundle/README.md) they are in the game too: Options > Extensions > Skorbis UI Bundle
  (overview, settings with search, colours, profiles, Apply / Default / Discard). Changes from the tab work at once,
  hand edits of the toml do too.
- **Console** - `skui` shows the version, the bundle switch and the features; `skui reload` re-reads the settings file.
- **Data mod parts** - in Options > Extensions a module whose part of this data mod is missing (its option unticked in D2RMM)
  gets an orange * and the footer note "Data mod part missing: tick it in D2RMM + Install".

## Install

1. D2RMM Custom: drag the release zip's `d2rl-skorbis-ui-bundle` folder (one DLL) onto the Plugins tab, copy the
   `SkorbisUIBundle` folder into the mods folder.
   To keep your settings and set them in the game (Options > Extensions), add the Skorbis Safeguards Bundle too (its
   `d2rl-skorbis-safeguards-bundle` folder on the Plugins tab, its `SkorbisSafeguardsBundle` folder in the mods folder).
2. Tick the mods and put them in the suite's order (below).
3. Install Mods (game closed), start the game through D2RLoader.

**Mod list order** (D2RMM's Mods tab, top to bottom - the same for every Skorbis bundle):
1. **Skorbis Safeguards Bundle**
2. **Skorbis UI Bundle**
3. **Skorbis Merc Bundle**
4. Your other mods.
5. **Skorbis Ingame Wiki** - always last, so its pages show your other mods' items, recipes and changes too.

Every bundle works without the others; use the ones you want.

## Engine hooks

Most of the bundle uses the D2RLoader SDK only. Where the SDK has no service yet, the bundle has its own byte-checked hooks
(Monster HUD, the Perfect Items tooltip box and the stash search's cursor filter). Every site, its guard and known overlaps with other plugins: [HOOK_INVENTORY.md](HOOK_INVENTORY.md).

**A red line about `0x1F8771` in the log is harmless when `accepted` follows it.** D2RLoader changes the same spot in the game for
its own monster health bar. Monster HUD notices it, checks that only this known kind of change is there, and starts normally
(`... - accepted` a few lines further down). If the log says `does not match what this module expects` instead, Monster HUD
stays off.

## Build

The plugin builds from this repository alone (Visual Studio 2022 or newer, CMake 3.29 or newer, x64; the PluginSDK is the submodule
`third_party/PluginSDK`, so clone with `--recurse-submodules` or run `git submodule update --init`):

```
cmake -S suite/ui-bundle/plugin -B build-local/ui -A x64
cmake --build build-local/ui --config Release
```

**The data mod's sprites are NOT in this repository.** They are made from the game's own art (Blizzard files), so they
cannot be shared here. To get a working data mod, take the `SkorbisUIBundle` folder from a release zip; the layouts, `mod.js`
and `mod.json` in `suite/ui-bundle/d2rmm` are the same as in the zip.

The scripts in `suite/ui-bundle/tools` show how the sprites and the generated tables are made (Python 3 + Pillow + numpy; each
script's head has its Usage line; `<game data>` =
the game's extracted `data` folder, `<out>` = a folder under `suite/ui-bundle/d2rmm/hd/global/ui/...`):

| Script | Makes |
|---|---|
| `gen_notch_sprites.py`, `gen_slot_buttons.py`, `gen_miniview_sprites.py`, `gen_buffhud_sweep.py` `<out>` | Belt Notches, Inventory Buttons, Mini Views, Status HUD timer sprites (drawn) |
| `gen_buffhud_icons.py <game spell icons> <out>`, `make_buffhud_art.py <inventory background png> <out>` | Status HUD icons and frame (from the game art) |
| `gen_shrine_icons.py <icons folder> <hireling folder> [<out>]` | Status HUD icons of the shrines and potions (drawn; the plate and the four resistance symbols from the game art) |
| `gen_buffhud_layout.py [out.json]` | Status HUD layout |
| `gen_stash_art.py <out> --hd <game data>/hd --window-art <window art>` | Stash Navigation sprites (from the game art + the Skorbis window art) |
| `copy_window_art.py <window art> <out>`, `gen_charm_art.py <window art> <out>` | the taller windows (Skorbis window art, built from the game art) and the Charm Inventory window (built from Dimentio's charm inventory art, with his permission) |
| `gen_statbook.py <game data>`, `gen_statbook_states.py <game data>/global/excel`, `gen_buff_desc.py <excel> <strings> <buff_rows.inc> <out>`, `gen_monster_names.py <excel> <out>`, `gen_item_art.py <game data> <file list> <out>` | the tables in `plugin/src` (output is committed - only needed when the game tables change) |

The other generated tables in `plugin/src` (`*.inc`, `weapon_data.h`) are committed as they are. `settings_model.h`, `settings_palette.inc`,
`statbook_fontw.inc`, `sk_input.*`, `sk_toml.*` and `extensions_api.h` are copies of `shared/plugin` (shared with the Safeguards Bundle;
edit them there, then `python tools/sync_shared.py`).

## Credits

More in [CREDITS.md](../../CREDITS.md).
