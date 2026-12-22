# Credits

The Skorbis bundles stand on other people's work. Thank you all.

Every row links the author's **GitHub** (source code) and their **D2RL Hub** pages (https://d2rloader.net/hub - the plugin
page first, then the author's page). "–" = not on the Hub / no public repo. Licence texts and notices are in `licenses\`
(every package ships them). Skorbis' own code is MIT (`LICENSE`). Code, art and data from others below stay their authors'
work, under their own licence or permission - ask them for any other use.

## Built on

| Who | What | GitHub | D2RL Hub |
|---|---|---|---|
| **Dimentio** | D2RLoader and the PluginSDK: every Skorbis plugin is built on the SDK (`third_party/PluginSDK`, MIT, `licenses/LICENSE-D2RLoader-PluginSDK.txt`) | [D2RLoader](https://github.com/D2RLoader) | [Dimentio](https://d2rloader.net/hub/creators/dimentio) |
| **yinyin333333** | D2RMM Custom (D2RMM for D2RLoader), the mod manager the bundles install with (a tool we use, nothing of it ships) | [d2rmm](https://github.com/yinyin333333/d2rmm) | [yinyin333333](https://d2rloader.net/hub/creators/user-ceacd8b25930) |
| **Blizzard Entertainment** | Diablo II: Resurrected - game tables, fonts and art. All Skorbis window art, icons and frames are built from the original game art (fan-made, non-commercial). | – | – |

## Skorbis Safeguards Bundle

| Who | What inspired us | GitHub | D2RL Hub |
|---|---|---|---|
| **Wild Healer** | I Hate TOMLs: config copies kept outside the mod folder and a plugin file name starting with "aaa-" so it loads first - the idea behind the Plugin Settings Guard. The code is our own. | [i-hate-tomls](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/i-hate-tomls) | [I Hate TOMLs](https://d2rloader.net/hub/plugins/i-hate-tomls) |

## Skorbis UI Bundle

Code or art from others:

| Who | What we used | Our module | Licence / permission | GitHub | D2RL Hub |
|---|---|---|---|---|---|
| **Dimentio** | Charm Inventory 1.1.0 (`d2rl-charm-inv`): the idea and feature list for our own Charm Inventory module (own code on the SDK, none of his; his plugin is not needed). Our window art for the 6 sizes is built from his charm inventory art (emblem panels, stone, cells), extended for our 1713-high window. | Charm Inventory | His permission for the rewrite and to use and change his Charm Inventory art for the bundle; his plugin, DLL and .mpq are never shipped | – | [Charm Inventory](https://d2rloader.net/hub/plugins/charm-inventory) · [Dimentio](https://d2rloader.net/hub/creators/dimentio) |
| **CelestialRayOne** | Monster Display 1.0.19: code base, HUD layout and frame art | Monster HUD | MIT (`licenses/LICENSE-CelestialRayOne-plugins.txt`) | [monster-display](https://github.com/CelestialRayOne/d2rloader_plugins/tree/main/plugins/monster-display) (code) · [MonsterDisplay](https://github.com/CelestialRayOne/d2rloader_plugins/tree/main/release/MonsterDisplay) (layout + art) | [CelestialRayOne](https://d2rloader.net/hub/creators/user-e78e4adf019a) |
| **PyreFly** | Floating Damage 1.3.1: monster HP snapshot, critical-strike mark, world-to-screen | Floating Numbers (changed to our look and settings) | Written permission 2026-11-29 (`licenses/NOTICE-PyreFly-FloatingDamage.txt`) | [D2R-Mods / floating-damage](https://github.com/Pyre-Flies/D2R-Mods/tree/main/plugins/floating-damage) | – ¹ |
| **MindH1ve** | Buff HUD 1.1.0: state lists, timers, game-from-unit call | Status HUD (a port); stat tooltips (difficulty) | MIT (`licenses/LICENSE-BuffHUD.txt`) | [d2rl-buff-hud](https://github.com/Lukaszpg/d2rl-buff-hud) | [Buff HUD](https://d2rloader.net/hub/plugins/buff-hud) · [MindH1ve](https://d2rloader.net/hub/creators/user-7fee2b0155ca) |
| **MadMike** | Magic/Phys Resistance Display 0.1.9: the ReadWideUnitStat approach and its byte checks; the hook inventory format (his #plugin-dev proposal) | Stat tooltips (Physical / Magic resistance), [`suite/ui-bundle/HOOK_INVENTORY.md`](suite/ui-bundle/HOOK_INVENTORY.md) | MIT (`licenses/LICENSE-MadMike-character-resistance-display.txt`) | [character-resistance-display](https://github.com/MadMike616/character-resistance-display) | [Magic/Phys Resistance Display](https://d2rloader.net/hub/plugins/magic-phys-resistance-display) · [MadMike](https://d2rloader.net/hub/creators/madmike) |
| **Nugwa** | D2R Advanced Stats ("Stat Book"): the stat book design - pages of label/value rows, All Stats with search, the page/section/row tables and format logic | Advanced Stats (stat book) | MIT (`licenses/LICENSE-Nugwa-d2r-advanced-stats.txt`) | [d2r-advanced-stats](https://github.com/Nugwa628/d2r-advanced-stats) | [Advanced Stats Book](https://d2rloader.net/hub/plugins/advanced-stats-book) · [nugwa](https://d2rloader.net/hub/creators/nugwa) |
| **RuffnecKk** | From his D2RLoader Suite: the item walk (Mass ID) and the difficulty byte (Doll Explosion) | Stat tooltips | MIT (`licenses/LICENSE-RuffnecKk-D2RLoader-Suite.txt`) | [mass-identify](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/mass-identify) · [doll-explosion](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/doll-explosion) | [Mass ID](https://d2rloader.net/hub/plugins/mass-id) · [Doll Explosion](https://d2rloader.net/hub/plugins/doll-explosion) · [RuffnecKk](https://d2rloader.net/hub/creators/user-783f891fe40e) |
| **Wild Healer** | Perfect Frame 1.0.3: how to read the real tooltip box (the TooltipsPanel draw entry and the box offsets). Our own code. | Perfect frame around the hovered item | Credited; permission asked | [perfect-frame](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/perfect-frame) | [Perfect Frame](https://d2rloader.net/hub/plugins/perfect-frame) · [WildHealer](https://d2rloader.net/hub/creators/thewildhealer) |
| **Unique OC** (Ocean) | Stash Page Grid 0.5.39: **the found-item effects (his Gold Orbit, Ice Orbit, Ice Starlight and Gold Embers; in our menu Orbit, Starlight and Embers) are his code**, ported 1:1 (search_selection_styles.hpp, search_selection_glow.hpp) into `suite/ui-bundle/plugin/src/selection_fx.cpp`, only the drawing calls mapped to the D2RLoader overlay; so is the faint still frame on the other matching items (DrawSearchMatchFrame). Our changes on top: the orbit track turns big and round in all four corners, and more colours (orange Starlight, blue Embers, all of them in purple). The **Starlight and Embers effects of our Perfect Items** (`suite/ui-bundle/plugin/src/perfect_fx.cpp`) are adapted from the same two files, with our own sparks, sizes and colours. The **design of our Shared Page Grid** (3 columns of pages beside the stash, page search by number or note, results "Page N \| note", note colours, Exocet in page-bar gold) is his; we rebuilt it as our own code. | Stash Navigation, Perfect Items | Permission (Discord, 2026-12-14): the published source may be modified, any other changes are fine too. Used with credit | [stash-page-grid](https://github.com/jaycachou-svg/stash-page-grid) | [Stash Page Grid](https://d2rloader.net/hub/plugins/stash-page-grid) · [Ocean](https://d2rloader.net/hub/creators/unique_oc) |
| **Finkster**, **jeffjks** | The Wiki's Runewords, Bases, Uniques and Sets pages | Ingame Wiki | see Skorbis Ingame Wiki below | | |

Ideas only (no code taken, our own code):

| Who | What inspired us | GitHub | D2RL Hub |
|---|---|---|---|
| **yinyin333333** | Monster Display, the first inspiration for the monster HUD | [d2rmm](https://github.com/yinyin333333/d2rmm) | [yinyin333333](https://d2rloader.net/hub/creators/user-ceacd8b25930) |
| **Wild Healer** | I Hate TOMLs (plugin settings edited in game instead of in the toml - the idea behind our Options > Extensions tab, and its "Other plugins" pages (finding plugins by their D2RLoader entry point)); Orb Values; Inventory Fill / Cube Fill (our orb values, mini views) | [i-hate-tomls](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/i-hate-tomls) · [orb-values](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/orb-values) · [inventory-fill](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/inventory-fill) · [cube-fill](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/cube-fill) | [I Hate TOMLs](https://d2rloader.net/hub/plugins/i-hate-tomls) · [Orb Values](https://d2rloader.net/hub/plugins/orb-values) · [Inventory Fill](https://d2rloader.net/hub/plugins/inventory-fill) · [Cube Fill](https://d2rloader.net/hub/plugins/cube-fill) |
| **Unique OC** (Ocean) | Stash Page Grid: a page grid for the shared stash, search with grouped results, dimming the items that do not match, item text on hover, page notes, whole-page dimming and the found-item markers - the ideas behind our Stash Navigation. Apart from the effects above, none of his code, art or text is used. | [stash-page-grid](https://github.com/jaycachou-svg/stash-page-grid) | [Stash Page Grid](https://d2rloader.net/hub/plugins/stash-page-grid) |
| **D2Planner** (Maxroll) and **Maxroll** | Frame data and damage rules behind the stat and attack tooltips | – | – ([d2planner](https://maxroll.gg/d2/d2planner)) |

¹ Not on the Hub. The Hub's "Floating Damage" (https://d2rloader.net/hub/plugins/floating-damage) is a different plugin by
RuffnecKk; our Floating Numbers are based on PyreFly's version only.

## Skorbis Merc Bundle

| Who | What inspired us | GitHub | D2RL Hub |
|---|---|---|---|
| **yinyin333333** | MultiMercenary: the design of the Act 4 mercenary - a Necromancer sold by Tyrael, the idea of types by curse (three of his four) and his ten names; the skills were his at first, now our own choice. Also the idea of several mercenaries at the same time; watching how his plugin works showed us which parts of the game matter for it. Our own code and data; none of his code, art or files is used. | – | [yinyin333333](https://d2rloader.net/hub/creators/user-ceacd8b25930) |
| **Kain_Abel_666** | Merc Auras 0.2.0: the idea that the loader's own aura function can keep a mercenary's aura on, and that it takes a regular look at every mercenary. Our own code, written without his. | – | – |
| **RuffnecKk** | Instant Mercenary Auras 1.1.1: the idea of an aura that is on at once, and the list of moments that matter (hire, resurrect, entering the game). None of his code is used. | [instant-mercenary-auras](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/instant-mercenary-auras) | [RuffnecKk](https://d2rloader.net/hub/creators/user-783f891fe40e) |
| **synpoox** | Project Diablo 2 Resurrected: the idea that a mercenary's Whirlwind needs a target some steps away and the sequence move of a monster. Our own code, none of theirs is used. The idea of the war cry mercenary itself is Project Diablo 2's. | [pd2-resurrected](https://github.com/synpoox/pd2-resurrected) | – |
| **D2R modding community** | The merc gear trick (Hireling rows of inventory.txt + the marker in the Helm row of itemtypes.txt), widely shared on the modding forums and Discords | – | – |

Window and box art are built from the original game art. The Act 4 mercenary's look is put together from the game's own files when you install.

## Skorbis Ingame Wiki (D2RMM data mod)

| Who | What we used | Where | Licence / permission | GitHub | Nexus |
|---|---|---|---|---|---|
| **Finkster** | "Runewords Info UI Panel for D2RMM" 2.3: the runeword list generator and its affix formatter (formatAffixes, reorderAffixes), embedded unchanged; the scrollbar notch shape | Runewords page, item stat lines (`suite/ingame-wiki/src/vendor/finkster/mod.js`) | Nexus permissions (re-checked 2026-12-09): upload allowed with credit, modification allowed without permission, assets free to use - credited anyway (`licenses/NOTICE-Finkster-jeffjks-Wiki.txt`) | – | [Runewords Info UI Panel](https://www.nexusmods.com/diablo2resurrected/mods/417) |
| **jeffjks** | "Item Dictionary for D2RMM" 2.12: the Normal / Exceptional / Elite base layout, item frame sprites, the item-code -> picture list, unique pictures + recolouring | Bases, Uniques, Sets pages (`suite/ingame-wiki/data/item_images.json`, `unique_images.json`) | Nexus permissions (re-checked 2026-12-09): upload, modification and asset use allowed with credit to the creator (same notice) | – | [Item Dictionary](https://www.nexusmods.com/diablo2resurrected/mods/582) |

Neither is on the D2RL Hub (D2RMM data mods).

Facts checked against (our own wording; all numbers come from the game tables at Install time):
The Arreat Summit, the PD2 wiki (set grouping, character facts), Maxroll (charm and jewel sections), d2emu and the
Diablo Wiki (terror zone extra items), StrategyWiki (super unique locations).

## Support D2RLoader

Everything here runs on D2RLoader by Dimentio (https://d2rloader.net, Extension Hub https://d2rloader.net/hub).
If you enjoy these bundles, consider supporting D2RLoader's development: **https://ko-fi.com/d2rloader**
