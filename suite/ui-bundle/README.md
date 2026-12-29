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

> **Take it out in D2RMM, not only its plugin.** With the mod ticked and the plugin off or not allowed, the stash is dark and can not be used. Nothing is lost: allow the plugin again,
> or untick the bundle and install again.

## What you get (0.10.0)

- **Windows and grids** (data mod, one option each) - taller Character window with a 10-field box (the game fills the 4
  resistances; the other 6 values come with Stat Tooltips), taller Mercenary window with a clean background and room for 11 skill icons,
  Inventory 10x6,
  Stash 16x12 with Personal / Shared / Socketables / Materials tabs, Horadric Cube 6x6 (needs Stash 16x12), Advanced Stats
  window as tall as the Character / Mercenary window (longer list, fewer scrolls).
  **Save warning:** items outside the vanilla grids only exist while the grid options are on. With the [Skorbis Safeguards Bundle](../safeguards-bundle/README.md#before-you-remove-a-bundle)
  installed they go into its vault when you switch a grid off; without it, move them out first. Back up your saves.
- **Stat book in the Advanced Stats window** (comes with the data mod option "Advanced Stats window"; on / off = module Advanced Stats in Options > Extensions) - "Filter:" dropdown with
  All Stats (under Offense / Defense / Skills / Utility), the pages Offense, Spells, Defense, Resistances, Skills & Procs,
  Utility and each of their sections, and Charm Inventory (only what the charms in the Charm Inventory of the QoL Bundle give, summed from
  their item stats; rows at 0 hidden; hover = how many charms); a search slot (match in blue or any
  colour, bold + underlined; setting "Search colour"); label | value rows with raw totals, 0 = grey; one row per skill / skill tab / class / aura; chance to cast per
  trigger (On Striking, When Struck, ...) as "Level 15 Chilling Armor | 20%"; charges; hover a row = where it comes from
  (item slots, the rest = skills, auras, base); while the Stat Tooltips module is on, the row tooltips use its style -
  raw total, item slots as in the Character window (Main-Hand, Off-Hand ...), skills / auras / curses by name (merc auras too),
  set bonus, base (quests, stat points, mercenary base) - no breakpoints, penalties or caps; also on skill rows and the merc page. While the merc window is open the book shows the mercenary
  ("Mercenary: <page>", no Charm Inventory / Immunity Breakers). Settings: hide rows at 0, open at (All Stats / last used /
  a page), coloured values (off = white), the look with a controller (see "With a controller"). Console `skbook` (`skbook src` = the item stat entries in the loader log, `skbook pad` = more about the look with a controller).
  Design credit: Nugwa, d2r-advanced-stats (MIT).
- **Stash Navigation** (data mod option "Stash Navigation (page grid + search)", needs Stash 16x12, + module Stash Navigation) -
  sections with their own on/off in Options > Extensions:
  - *Shared Page Grid* - the shared pages as a 3 x 11 grid in the gap between Stash and Inventory (the bottom row ends with
    the stash; wheel or the thin scroll bar for the rest, it follows the shown page). Number and note in the page's colour
    (default = the gold of the page bar), current page with a gold frame. Search box on top: type a page number ("11") or
    part of a note ("mag"); the results drop down as "Page 34 | Magic" with the matched part in the search colour and matching pages get
    a gold frame. Click a row (or Enter) = the stash goes to that page. Esc / x clears. Right-click a page = note editor (text
    + any colour: palette with names, or Red / Green / Blue 0 to 255); the page bar shows the note: "Page 34 / 99 - Magic" (notes in `[stash_notes]` of the settings file). The
    first time, the notes and colours of Unique OC's Stash Page Grid (`stash-page-grid.toml` in the same config folder) are
    imported once. Settings: grid on every stash tab (default: on; off = only on the Shared tab), note on the page bar. Console `skstash`.
    The mouse wheel over the page bar turns the pages one by one.
    Up to 999 pages: the scroll bar can be dragged, Shift + mouse wheel goes a page of rows, a page number in the search box and Enter is the fastest way. A jump over many pages shows " - to 999" on the page bar while
    it runs; a click elsewhere or a page turn ends it. In a very full stash the search reads the items' texts a few at a time after the first opening and says "Still reading" in the list until it is done.
  - *Item Search* - one search over the personal stash, every shared page and the Socketables / Materials tabs (the item
    text, all typed words must match), results grouped by page, hover = item text, click = jump + a marker effect on the item
    (Orbit, Starlight or Embers - Unique OC's own effects, with credit), "Search colour" = blue at first, or any colour, for the text and the effect, the other items dimmed. Search places: the page grid's box, the
    Personal tab box and a pop-up on the Shared page bar: it opens when you point at the page's name, a click keeps it open for typing. To jump from the Personal tab to a shared page the plugin
    clicks the Shared tab itself (the mouse pointer jumps there for a moment) - the game has no message to pick a stash tab.
  Other stash plugins: do not run a second page grid or stash search (Unique OC's Stash Page Grid, StashSearch.dll) at the
  same time - they draw over the same place and take the mouse there.
  Design: Unique OC's Stash Page Grid. Our own code, except the marker effects (`selection_fx.cpp` = his code, with
  credit) - see CREDITS.
- **Chronicle Tab** (on by default: data mod option "Chronicle tab", needs Stash 16x12, + module Chronicle Tab) - a third
  stash tab, before Socketables and Materials, with a fixed place for each of the 637 uniques (403), set items (135) and runewords (99) of
  the game's Chronicle. Grouped like the Ingame Wiki: Uniques by weapon, armor and jewelry types; Sets (Common, Uncommon, Class) with a box
  for each set, its pieces and "3 / 5"; Runewords (Weapons, Helmets, Armors, Shields). Every place is as big as a 2x4 item, the items show at
  their real size and in the colour the game gives them (its own numbers, read at the install). An item you do not have is a stone shape, like the empty slots of the character. Runewords show the empty slot of their
  category with the runes in their sockets and the rune names; dim = none kept. The number in the lower right corner = how many you keep; a
  complete set gets a gold frame. Filter All / Have / Missing (sets stay whole: with Missing the pieces you have go dark), and a search by
  item or set name over everything.
  Put in: Ctrl + Left Click an identified item in the inventory while the tab is open, or take it in the hand and click on the tab. Take out: click a place, then Ctrl + Left Click the copy
  you want in the box below; the mouse on a copy shows its item text like the stash search does. Ctrl + Left Click a place with one copy takes
  it at once. A plain click never takes an item out. A second click on the place closes the box.
  - *Where the items are:* on your normal shared stash pages; the tab is a sorted view of them. It counts the Chronicle items on all shared
    pages. New ones fill the pages from the end: the last page first, on it the last free spot, never below page 6 (setting "Lowest shared page
    for new items"). With 5 shared pages or fewer, add pages in D2RLoader (`add_shared_tabs`) or lower that setting. Without the bundle the
    items simply lie on those pages.
  - Copies are never merged: every one keeps its rolls, sockets and what is in them.
  - A runeword that fits several kinds of items (Spirit) shows in each of them and counts once. The box below names the base of each copy.
  - A second Annihilus, Hellfire Torch or Gheed's Fortune is not handed out while the character has one (the game deletes spare ones).
  - *With a controller:* D-pad or left stick over the places and the buttons above them, A on a place = to its copies with their item text, A on a
    copy = take it out, X on an item in the inventory = put it in (the game's "drop" on X is off on this tab), X on the tab = name search with
    letters to pick, Y = All / Have / Missing, LB / RB = page and then the next type, B = one step back. With an item in the hand: A on the tab or X.
    A line at the bottom names the buttons.
  - Not in it: quest items, the crafted Sunder charms (not in the game's Chronicle). Single player or the host only.
    Some uniques have a colour of their own in the game; the tab shows the plain picture. Console `skchron`.
  With the Stash Anywhere of the Skorbis QoL Bundle the stash can open for this tab alone ("Only the Chronicle tab"): items go in, the other tabs are grey.
- **Stat Tooltips** (module Stat Tooltips + the Character / Mercenary window widgets) - the Character window's
  Physical Resistance, Movement Speed, Attack Speed, Cast Speed, Hit Recovery and Block Recovery values with tooltips:
  breakpoints and frames per class (weapon / form tables, dual wield), where each value comes from (slot by slot, skills,
  auras, set bonuses). Tooltips on Strength / Dexterity / Vitality / Energy, the four resistances (difficulty, maximum),
  Life / Mana / Stamina (base, levels, attributes, quests, items) and Defense (chance to be hit, chance to block). Mercenary
  window: Physical Resistance value + tooltips on Life, Strength, Dexterity, Damage, Defense, the resistances and the skill icons (his own level and what each item
  adds, damage with synergies, frames per attack or cast and the next step). Charms
  count as the Charm Inventory of the Skorbis QoL Bundle says. Attack Damage / Attack Rating
  tooltips on both skill blocks (damage maths, critical chance, Crushing Blow, Open Wounds, attack speed, accuracy, chance
  to hit, on hit, chance to cast). The plus buttons name the two clicks the game has there: Ctrl = 5 points, Shift = all. Settings: Character window, Mercenary window. Console `skbp`, `skmerc`. Spell tooltips (base damage at
  the skill level, synergies, skill damage %, enemy resistance, cast speed + cooldown), aura tooltips (level + its sources, what
  it does) and summons.
- **Belt Notches** (data mod option "Belt notches" + module Belt Notches) - one small mark per belt row on each HUD belt slot
  (only as many rows as the worn belt has), next potion first: potion colours, hollow marks for Town Portal / Identify scrolls,
  dark for an empty row. Settings: dots or bars, right edge, under or above the slot (Top = clear of the controller hotkey numbers), size, the colours (any, see Options > Extensions), position
  nudge. Console `skbelt`.
- **Orb Values** (data mod option "Orb values" + module Orb Values) - life and mana in the middle of the orbs instead of the
  line above them: "1072 / 1072" with a gold "100%" below (Both), Values, Percent or Off (the game's own line). Console `skorb`.
- **Item Quantity** (data mod option "Item quantity numbers" + module Item Quantity) - a small white number bottom-right on
  keys, quivers, tomes and throwing weapons in the inventory, the stash (personal + the shown shared page) and the cube
  window, drawn by the game (under tooltips and window art); option "On equipped weapons" (on by default) adds the hand
  slots (quiver, throwing weapons). Console `skqty`.
- **XP Bar** (data mod option "XP bar" + module XP Bar) - fine marks and a number at every 10 % on the experience bar, and a
  better tooltip: level, experience, percent of this level, what is left, this game, per hour, time to the next level. Marks and
  tooltip have their own switches. "Per hour" counts this game without load screens and pauses. Console `skxp`.
- **Area Level** (plugin only, module Area Level) - the monster level behind the area name for your difficulty, "Worldstone Keep
  Level 2 (85)", in the map text and in the text when you enter an area. Towns have none, a Terror Zone shows its raised level.
  Console `skarea`.
- **Game Timer** (data mod option "Game timer" + module Game Timer) - the time of the current game, 00:12:34, at the top right, below
  the map text (always, or only with the map). Load screens and the Esc menu do not count. Console `sktimer`.
- **Automap** (data mod option "Automap" + module Automap) - the map key (Tab) goes round: only the map text, the game's small map (top right at
  first), the big map, both at once, no map; a new game starts with the last one. Or: small map always there, the key switches
  to the big one; or small map on / off. The small map is wide, with a frame. The big map has a dark ground and clear lines, or is
  see-through like the game's own (setting Look, or a key, at first Shift+Tab: Options > Controls > Skorbis). Settings: corner, shape, width, move, zoom, clear lines, dark background, frame, the colours of ground, background and frame, NPC names on or off, map text all below the map or above and
  below it, Terror Zone text below or left of the map. The warnings (hostile player, worn gear, low ammo) stand below the map text. One
  function wrap, for the NPC names. Console `skmap`. The look comes from "Minimap Overhaul" by AnwjrzlffjBasco ([CREDITS.md](../../CREDITS.md)).
- **Game Info** (same data mod option, module Game Info, off at first) - names before the lines of the map text: "Area:", "Clock:",
  "Timer:", "Mod:" (the game writes "Difficulty:" itself).
- **Clock** (data mod option "Clock") - the game's clock in 24 hours (default) or 12 hours. Game default = the format of your language.
- **Always Show Sockets** (plugin only, module Always Show Sockets) - the sockets of an item stay visible without hovering:
  empty ones as rings, filled ones with their gem, rune or jewel. The game draws them, so tooltips cover them; inventory,
  stash, cube, worn items, mercenary and vendor windows. Settings: Picture size (rings follow) and Picture opacity (default
  65 % and 80 %), Ring colour (any). Off = the game's own sockets on hover. Stands down when PyreFly's own Always Show Sockets is installed.
  Based on PyreFly's
  [Always Show Sockets](https://github.com/Pyre-Flies/D2R-Mods/tree/main/plugins/always-show-sockets), with permission. Console `sksock`.
- **Rune Upgrades** (plugin only, module Rune Upgrades, off at first) - the tooltip of a rune shows what the Horadric Cube makes of it:
  "3 Thul Runes + Chipped Topaz = Amn Rune", and below in grey what makes the rune itself (its own switch, on at first). Everywhere the
  game shows the tooltip of the item. Read from the loaded cube table, so the recipes of other mods are right too; names in the language of
  your game. Recipes with a kind of item in them ("any chipped gem"), a certain quality or a condition are left out. No hook. Console `skrune` (the last rune you pointed at; its recipes, in the log).
- **Mini Views** (data mod option "Mini views" + module Mini Views) - see-through copies of the Charm Inventory and the Belt (far left; the
  charm view needs the Charm Inventory of the Skorbis QoL Bundle and has its size) and the Inventory and Horadric Cube (far right) at the screen edges, with gold labels. Items show their real picture (rings, amulets, charms and
  jewels with their own picture variant, read from the game; after a game patch that moves it they show their first picture) or
  quality-coloured tiles (the belt then shows the drawn signs of potions and scrolls in the Belt Notches colours). The game draws them under open windows
  and tooltips. The window of the Charm Inventory counts as a left window. Settings: each view Off / On / While key held (shown, and taking up space, only while the hotkey "Show Mini Views (hold)" is down, so the views above it move up and down with the key - Options > Controls > Skorbis, no default key), Belt side (Left, or Right on top of the right stack), Pictures / Tiles, dim pictures, item backgrounds, labels, colour of the frames (any), dark box, position nudge.
  Console `skmini`. Idea "Inventory Fill / Cube Fill" by Wild Healer.
- **Inventory Buttons** (plugin module Inventory Buttons; the data mod always writes the small button layouts) - 4 button slots
  under the inventory grid: two left of the gold box, two right of it. Settings: Slot 1..4 = None or any loaded button feature;
  a button picked for a second slot moves there. Empty slots show nothing. Other plugins can put their buttons into the
  slots through the shared service "inventory-slots" (`plugin/src/inventory_slots_api.h`). At first, all of the
  Skorbis QoL Bundle: slot 1 Charm Inventory, slot 2 Identify All, slot 3 empty (Lock once it is switched on, or the first button of a
  plugin made for the older service), slot 4 Stash Anywhere. "Frames around the buttons" (off at first) draws the frame of the
  Stash Buttons behind every slot in use, with or without the data mod option "Inventory 10x6"; the outer two slots then stand 8 units
  further out. Mouse and keyboard only. Console `skslots`.
- **Stash Buttons** (plugin module Stash Buttons, needs the data mod option "Stash 16x12") - 4 more of these slots at the bottom of the
  stash, two on each side, on every tab. Settings: Slot 1..4 as above, "Frames around the buttons" (off at first). A slot lists only the
  buttons that fit its window: Charm Inventory goes only into the inventory, Vault (Skorbis Safeguards Bundle, stash slot 1 at first),
  Deposit (Skorbis QoL Bundle, stash slot 4), its Armory (stash slot 2) and Identify All into both, Stash Anywhere only into the inventory. A button stands in one slot only, over both windows. If the settings file (`[inventory_slots]`, `[stash_slots]`)
  names one twice, the first slot counts, the inventory before the stash; the log says so. Slots
  the file named before an update stay as they are; a button whose first place they hold goes into a free slot, once (`first_places` in `[inventory_slots]` marks that). Mouse and keyboard only.
- **Your charms stay safe** - the Charm Inventory is a part of the [Skorbis QoL Bundle](../qol-bundle/README.md). Its charms lie on an extra page of the character save, and
  without a plugin that has this page D2RLoader takes them out of the save. So this bundle keeps the page while the QoL Bundle is not there, is an older one or could not
  take it. Your charms stay where they are and go on working by your settings, but there is no window: nothing goes in and nothing comes out until the QoL Bundle is
  installed. One line in the chat says so, once per game start ("Your 12 charms are safe. Install the Skorbis QoL Bundle to see them."), and a page "Charm Inventory" in
  Options > Extensions. It does not depend on the bundle's on/off box. Console `skui` says who has the page and how many charms are on it.
- **Status HUD** (data mod option "Status HUD" + module Status HUD; a port of Buff HUD 1.1.0 by MindH1ve, MIT) - your auras,
  buffs and debuffs as icons next to the mana orb, 8 x 4 slots: gold auras first, then buffs, red debuffs last. Countdowns
  (red under 10 s, blue for item procs and absorb pools), the level the buff was cast at (bottom right, colour or off in the settings; it stays when your skill level changes, until you cast again), stack numbers (orange, top right: Frenzy, Maul, Feral Rage, Assassin charges),
  animation timer Off / Bars / Sweep / Sweep + hand. Tooltips (on at first): name and level, where it comes from (items,
  mercenary, summon, the monster that cursed you), your skill level now when it is another one, time left, what it does.
  Shrines (all ten with a time) and antidote, thawing and stamina potions have their own icons; setting "Shrine icons": Gold, Gold + colours,
  Silver or Silver + colours. No engine hook. Console `skstatus`.
- **Skill key bar: 6 per row** (data mod option) - with the game option "Display Active Skill Bindings" on, 6 bound skills per
  row from the game's own start, rows going up, clear of the Status HUD.
- **Monster HUD** (data mod option "Monster HUD": Skorbis or Native; based on CelestialRayOne's Monster Display 1.0.19, MIT) -
  a frame and skull by monster type (steel; blue for champions; dark gold with a gold skull for uniques; bright gold frame with an orange skull for super uniques; a big
  gold frame with the horned skull and a double-width bar for act bosses), exact life
  and percent, "Level N <type>", affixes, Aura Enchanted with the aura's level, the resistances your hits meet (sunder and
  -enemy resistance counted) and the immunities (Text, Icons or Game). Native = D2RLoader's own HUD ("Show monster details" on).
  Two engine hooks, byte-checked on D2R 3.4.95032; the module stays off on any other build. Console `skmd`.
- **Floating Numbers** (module; based in part on PyreFly's Floating Damage, with his permission) - the damage you, your
  mercenary and your summons deal above every monster you hit (one running total per monster, or one number per hit that starts big,
  is thrown up a little, falls and fades, like in Diablo III); critical hits and Deadly Strike jump out in yellow, a Crushing Blow in gold with a number of its own, a new best hit in orange, in both styles; damage you take (red) and life you gain (green) beside your
  character; optional DPS counter (last 5 s). All seven colours are settings, these are the defaults. Small hits (thorns, auras) hidden or merged: small = below 1 % of
  the monster's life and below 5 % of your best recent hit (both are settings); crits and Crushing Blows always show. Font: Exocet (default),
  Formal, Blizzard or Plain. The crit mark comes from
  D2RLoader's hit events. Console `skfloat`, `skfloat test`.
- **Settings** - every module has its on/off switch and settings in `d2rloader\config\skorbis-ui-bundle.toml`. With the
  [Skorbis Safeguards Bundle](../safeguards-bundle/README.md) they are in the game too: Options > Extensions > Skorbis UI Bundle
  (overview, settings with search, colours, profiles, Apply / Default / Discard). Changes from the tab work at once,
  hand edits of the toml do too.
- **Console** - `skui` shows the version, the bundle switch and the features; `skui reload` re-reads the settings file.
- **Data mod parts** - in Options > Extensions a module whose part of this data mod is missing (its option unticked in D2RMM)
  gets an orange * and the footer note "Data mod part missing: tick it in D2RMM + Install".

## With a controller (made for 2560x1440, not tested with a real controller yet)

- Inventory 10x6, Stash 16x12 and Cube 6x6 in the controller's windows. Frame, size and letters are the game's, the slots stand as in our windows for the mouse. Only the stash is wider, with our four tabs; the pages turn with the game's buttons. The stash needs "Inventory 10x6".
- Stash search: go down from the cells to the search field (Personal tab) or to the page bar (Shared tab, opens the page pop-up). You pick letters, results and pages with the D-pad or the left stick; the help line under the letters shows the buttons. A result on another stash tab: the same press changes the tab too, for a tab further away press again. The page grid beside the stash and the page notes need the mouse.
- The Character window and Advanced Stats have a lower bar at the top, so more values fit.
- Stat book in the Character window (needs "Character window" of the data mod and the module Advanced Stats). Options > Extensions > Advanced Stats > "With a controller" chooses the look, at once while you play:
  - *Pages* (at first) - the attributes always stand on the left, the rest is a page: Stats (the game's values), Offense, Spells, Defense, Resistances, Skills, Utility. LT / RT turn the pages.
  - *Column on the right* - all values of the game in narrower columns, the stat book beside them. LT / RT change its filter: All Stats, the six pages, Charm Inventory. "Open at" counts here.
  - *The game's tab* - the Character window as it is without the stat book, Select opens the game's own Advanced Stats.
  - D-pad or left stick = row, right stick = scroll, A = details on / off (where the marked value comes from). To the left out of the first column = the plus buttons (hold A), or the game's values when you have no points (up and down go from name to name there). No search. Your mercenary's Advanced Stats is the game's own list.
- The hotkeys can get a controller button in Options > Controls.
- Character window: six more values. The speeds and recoveries stand at the top, the five resistances below them. Mercenary window: Physical Resistance. Hold the pointer on a value for its tooltip.
- HUD: orb values, belt notches, marks on the experience bar, item quantities, Status HUD, Monster HUD and Mini Views (belt and cube in the corners beside the statues, the wide ones just above the wings).
- The [Skorbis Ingame Wiki](../ingame-wiki/README.md) with a controller: this bundle's plugin turns its pages and scrolls. The Wiki has a button in the controller's pause menu only when this bundle is installed too.
- Only with the mouse: the page grid, writing page notes, the search of the stat book, the stat book of your mercenary (the game's own Advanced Stats list shows).

## Install

1. D2RMM Custom: drag the release zip's `SkorbisUIBundle` folder onto the Mods tab (the plugin is inside).
   To keep your settings and set them in the game (Options > Extensions), add the `SkorbisSafeguardsBundle` folder too.
2. Tick the mods and put them in the suite's order (below).
3. Install Mods (game closed), start the game through D2RLoader.

**Mod list order** (D2RMM's Mods tab, top to bottom - the same for every Skorbis bundle):
1. **Skorbis Safeguards Bundle**
2. **Skorbis UI Bundle**
3. **Skorbis QoL Bundle**
4. **Skorbis Merc Bundle**
5. Your other mods.
6. **Skorbis Ingame Wiki** - always last, so its pages show your other mods' items, recipes and changes too.

Every bundle works without the others; use the ones you want.

## Engine hooks

Most of the bundle uses the D2RLoader SDK only. Where the SDK has no service yet, the bundle has its own byte-checked hooks
(for example Monster HUD and the stash search's cursor filter). Every site, its guard and known overlaps with other plugins: [HOOK_INVENTORY.md](HOOK_INVENTORY.md).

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
| `gen_note_letters.py <exocet font> <out>` | the letters of page numbers and notes in the stash that are not gold or grey (a text box has only one colour) |
| `gen_belt_signs.py <signs.sprite> <sign_cells.inc> <out>` | the belt of the Mini Views as tiles: signs of the QoL Bundle's ground labels |
| `gen_notch_sprites.py`, `gen_miniview_sprites.py`, `gen_buffhud_sweep.py` `<out>` | Belt Notches, Mini Views, Status HUD timer sprites (drawn) |
| `gen_stash_buttons.py <out> <strips> <frame picture>` | the frame of the button slots, the open chest of the QoL Bundle's deposit button and the Safeguards Bundle's Vault button, one folder per data mod |
| `gen_buffhud_icons.py <game spell icons> <out>`, `make_buffhud_art.py <inventory background png> <out>` | Status HUD icons and frame (from the game art) |
| `gen_shrine_icons.py <icons folder> <hireling folder> [<out>]` | Status HUD icons of the shrines, potions and Delirium (drawn; the plate and the four resistance symbols from the game art) |
| `gen_buffhud_layout.py [out.json]` | Status HUD layout |
| `gen_stash_art.py <out> --hd <game data>/hd --window-art <window art>` | Stash Navigation sprites (from the game art + the Skorbis window art) |
| `gen_chronicle_art.py <out> --window-art <window art> --hd <game data>/hd`, `gen_chronicle_items.py <excel> <game data> <out .inc>` | Chronicle Tab: sprites and the stone shapes of the items (sizes from `chronicle_layout.h`) and the item list (output is committed) |
| `copy_window_art.py <window art> <out>` | the taller windows (Skorbis window art, built from the game art) |
| `gen_statbook.py <game data>`, `gen_statbook_states.py <game data>/global/excel`, `gen_buff_desc.py <excel> <strings> <buff_rows.inc> <out>`, `gen_monster_names.py <excel> <out>`, `gen_item_art.py <game data> <file list> <out>` | the tables in `plugin/src` (output is committed - only needed when the game tables change) |

Offline tests of the Chronicle Tab's rules: configure with `-DSKORBIS_TESTS=ON`, build, run `chronicle_test`.

The other generated tables in `plugin/src` (`*.inc`, `weapon_data.h`) are committed as they are. `settings_model.h`, `settings_palette.inc`,
`statbook_fontw.inc`, `sk_input.*`, `sk_toml.*` and `extensions_api.h` are copies of `shared/plugin` (shared with the Safeguards Bundle;
edit them there, then `python tools/sync_shared.py`).

## Credits

More in [CREDITS.md](../../CREDITS.md).
