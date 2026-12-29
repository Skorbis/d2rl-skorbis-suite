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
| **QQundalf** | Shared Stash Enhancer 0.1.0 (MIT): the idea to raise D2RLoader's setting `add_shared_tabs` with a slider in the game. Our own code (Shared Stash Pages in Options > Extensions). | – ([Shared Stash Enhancer](https://www.nexusmods.com/diablo2resurrected/mods/1289) on Nexus) | – |

## Skorbis UI Bundle

Code or art from others:

| Who | What we used | Our module | Licence / permission | GitHub | D2RL Hub |
|---|---|---|---|---|---|
| **CelestialRayOne** | Monster Display 1.0.19: code base, HUD layout and frame art | Monster HUD | MIT (`licenses/LICENSE-CelestialRayOne-plugins.txt`) | [monster-display](https://github.com/CelestialRayOne/d2rloader_plugins/tree/main/plugins/monster-display) (code) · [MonsterDisplay](https://github.com/CelestialRayOne/d2rloader_plugins/tree/main/release/MonsterDisplay) (layout + art) | [CelestialRayOne](https://d2rloader.net/hub/creators/user-e78e4adf019a) |
| **PyreFly** | Floating Damage 1.3.1: monster HP snapshot, critical-strike mark, world-to-screen | Floating Numbers (changed to our look and settings) | Written permission 2026-11-29 (`licenses/NOTICE-PyreFly-FloatingDamage.txt`) | [D2R-Mods / floating-damage](https://github.com/Pyre-Flies/D2R-Mods/tree/main/plugins/floating-damage) | – ¹ |
| **PyreFly** | Always Show Sockets 1.4.0+rev.0: the way (the game's socket drawing after every item picture), the game addresses, the look and its default values | Always Show Sockets | Written permission 2026-12-22 (`licenses/NOTICE-PyreFly-AlwaysShowSockets.txt`) | [D2R-Mods / always-show-sockets](https://github.com/Pyre-Flies/D2R-Mods/tree/main/plugins/always-show-sockets) | – |
| **MindH1ve** | Buff HUD 1.1.0: state lists, timers, game-from-unit call | Status HUD (a port); stat tooltips (difficulty) | MIT (`licenses/LICENSE-BuffHUD.txt`) | [d2rl-buff-hud](https://github.com/Lukaszpg/d2rl-buff-hud) | [Buff HUD](https://d2rloader.net/hub/plugins/buff-hud) · [MindH1ve](https://d2rloader.net/hub/creators/user-7fee2b0155ca) |
| **MadMike** | Magic/Phys Resistance Display 0.1.9: the ReadWideUnitStat approach and its byte checks; the hook inventory format (his #plugin-dev proposal) | Stat tooltips (Physical / Magic resistance), [`suite/ui-bundle/HOOK_INVENTORY.md`](suite/ui-bundle/HOOK_INVENTORY.md) | MIT (`licenses/LICENSE-MadMike-character-resistance-display.txt`) | [character-resistance-display](https://github.com/MadMike616/character-resistance-display) | [Magic/Phys Resistance Display](https://d2rloader.net/hub/plugins/magic-phys-resistance-display) · [MadMike](https://d2rloader.net/hub/creators/madmike) |
| **Nugwa** | D2R Advanced Stats ("Stat Book"): the stat book design - pages of label/value rows, All Stats with search, the page/section/row tables and format logic | Advanced Stats (stat book) | MIT (`licenses/LICENSE-Nugwa-d2r-advanced-stats.txt`) | [d2r-advanced-stats](https://github.com/Nugwa628/d2r-advanced-stats) | [Advanced Stats Book](https://d2rloader.net/hub/plugins/advanced-stats-book) · [nugwa](https://d2rloader.net/hub/creators/nugwa) |
| **RuffnecKk** | From his D2RLoader Suite: the item walk (Mass ID) and the difficulty byte (Doll Explosion) | Stat tooltips | MIT (`licenses/LICENSE-RuffnecKk-D2RLoader-Suite.txt`) | [mass-identify](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/mass-identify) · [doll-explosion](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/doll-explosion) | [Mass ID](https://d2rloader.net/hub/plugins/mass-id) · [Doll Explosion](https://d2rloader.net/hub/plugins/doll-explosion) · [RuffnecKk](https://d2rloader.net/hub/creators/user-783f891fe40e) |
| **RuffnecKk** | The frame around the buttons on the stash (he made it with ChatGPT) | Stash Buttons | His permission | – | – |
| **Unique OC** (Ocean) | Stash Page Grid 0.5.39: **the found-item effects (his Gold Orbit, Ice Orbit, Ice Starlight and Gold Embers; in our menu Orbit, Starlight and Embers) are his code**, ported 1:1 (search_selection_styles.hpp, search_selection_glow.hpp) into `suite/ui-bundle/plugin/src/selection_fx.cpp`, only the drawing calls mapped to the D2RLoader overlay; so is the faint still frame on the other matching items (DrawSearchMatchFrame). Our changes on top: the orbit track turns big and round in all four corners, and more colours (orange Starlight, blue Embers, all of them in purple). (The effects of Perfect Items: see Skorbis QoL Bundle.) The **design of our Shared Page Grid** (3 columns of pages beside the stash, page search by number or note, results "Page N \| note", note colours, Exocet in page-bar gold) is his; we rebuilt it as our own code. | Stash Navigation | Permission (Discord, 2026-12-14): the published source may be modified, any other changes are fine too. Used with credit | [stash-page-grid](https://github.com/jaycachou-svg/stash-page-grid) | [Stash Page Grid](https://d2rloader.net/hub/plugins/stash-page-grid) · [Ocean](https://d2rloader.net/hub/creators/unique_oc) |
| **AnwjrzlffjBasco** | Minimap Overhaul 2.2: the look of the small and the big map (wide small map, clear lines, dark ground). The code is our own, no file of his is in the bundle. | Automap | Nexus permissions (checked 2026-12-25): upload, modification and asset use allowed with credit to the creator (`licenses/NOTICE-AnwjrzlffjBasco-MinimapOverhaul.txt`) | – | – ([Minimap Overhaul](https://www.nexusmods.com/diablo2resurrected/mods/901) on Nexus) |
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

## Skorbis QoL Bundle

| Who | What we used | Our module | Licence / permission | GitHub | D2RL Hub |
|---|---|---|---|---|---|
| **Dimentio** | Charm Inventory 1.1.0 (`d2rl-charm-inv`): the idea and feature list for our own Charm Inventory module (own code on the SDK, none of his; his plugin is not needed). Our window art for the 6 sizes is built from his charm inventory art (emblem panels, stone, cells), extended for our 1713-high window. With a controller: his own controller window, with our cells and two more sizes. | Charm Inventory | His permission for the rewrite and to use and change his Charm Inventory art for the bundle; his plugin, DLL and .mpq are never shipped | – | [Charm Inventory](https://d2rloader.net/hub/plugins/charm-inventory) · [Dimentio](https://d2rloader.net/hub/creators/dimentio) |
| **RuffnecKk** | Automatic Materials Deposit 1.3.0 (Bulk Currency Deposit): the deposit in one action, which items count (inventory + optional cube contents), a fresh look at the items before they move, the list of dialogs that block it. The moves themselves run on D2RLoader's own functions. | Deposit by button / hotkey (our own button, settings file and console command; auto deposit is our own idea and code) | MIT (`licenses/LICENSE-RuffnecKk-D2RLoader-Suite.txt`) | [bulk-currency-deposit](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/bulk-currency-deposit) | [Automatic Materials Deposit](https://d2rloader.net/hub/plugins/automatic-materials-deposit) · [RuffnecKk](https://d2rloader.net/hub/creators/user-783f891fe40e) |
| **Blizzard** | The idea of the Armory in Diablo III: save a build, switch to it with one click, a missing piece only warns. The window uses only art of the player's own game. | Armory (our own code) | idea only | – | – |
| **RuffnecKk** | Remote Stash 2.4.0: the way to use the stash away from the chest - what the host checks for items and for gold, and that only the player who opened it is let through. The code is our own, on D2RLoader's functions, with one function wrap. | Stash Anywhere | MIT (`licenses/LICENSE-RuffnecKk-D2RLoader-Suite.txt`) | [remote-stash](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/remote-stash) | [Remote Stash](https://d2rloader.net/hub/plugins/remote-stash) |
| **RuffnecKk** | The chest in the art of two buttons (from his Remote Stash, he made it with ChatGPT): bronze for Deposit, silver for Stash Anywhere, bronze without the items for the way back to the stash in the windows Armory and Vault; the open lids are our own drawings, the portal behind the silver one is the game's | Deposit button, Stash Anywhere button, the chest in the windows Armory and Vault | His permission 2026-11-03 | [remote-stash](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/remote-stash) | [Remote Stash](https://d2rloader.net/hub/plugins/remote-stash) |
| **Wild Healer** | Perfect Frame 1.0.3: how to read the real tooltip box (the TooltipsPanel draw entry and the box offsets). Our own code. | Perfect Items (the effect around the tooltip), Label Signs, Map Signs | His permission | [perfect-frame](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/perfect-frame) | [Perfect Frame](https://d2rloader.net/hub/plugins/perfect-frame) · [WildHealer](https://d2rloader.net/hub/creators/thewildhealer) |
| **adhdandy** | Waypoint Compass 0.6.12: the picture of the compass (made smaller) and the way to find the waypoints of a level | Waypoint Compass | MIT (`licenses/LICENSE-adhdandy-waypoint-compass.txt`) | [d2rl-waypoint-compass](https://github.com/adhdandy/d2rl-waypoint-compass) | – |
| **Wild Healer** | Enchant Everyone: the idea that one cast of Enchant goes on everyone near you. Idea only, our own code. | Enchant on Everyone | Credited | [enchant-everyone](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/enchant-everyone) | [WildHealer](https://d2rloader.net/hub/creators/thewildhealer) |
| **Wild Healer** | Un-Anya-lyse: the idea that Anya can take the name off an item again, with a line in her menu. Idea only, our own code. | Remove a Name | Credited | [un-anya-lyse](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/un-anya-lyse) | [WildHealer](https://d2rloader.net/hub/creators/thewildhealer) |
| **RuffnecKk** | Bulk Skill Point Allocation: that the game's command for a skill point has room for a number of points, and Ctrl + click = 5. Our own code, on D2RLoader's own functions. | Many Skill Points | MIT (`licenses/LICENSE-RuffnecKk-D2RLoader-Suite.txt`) | [bulk-skill-point-allocation](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/bulk-skill-point-allocation) | [RuffnecKk](https://d2rloader.net/hub/creators/user-783f891fe40e) |
| **Project-Resurrected** | bind-and-summon 1.0.1: the idea that summons are there again in the next game. Idea only, our own code. | Summons Stay | MIT (d2r-tools) | [d2r-tools](https://github.com/Project-Resurrected/d2r-tools) | – |
| **MadMike** | d2rl-rune-gem-quick-upgrade 1.1.80: the idea of a step up and down on the stacks of the stash, and the two clicks. Idea only, our own code. | Stash Upgrade | MIT | [d2rl-rune-gem-quick-upgrade](https://github.com/MadMike616/d2rl-rune-gem-quick-upgrade) | [MadMike](https://d2rloader.net/hub/creators/madmike) |
| **RuffnecKk** | cube-quick-move: the idea that a click puts an item into the closed cube. Idea only, our own code. | Cube Tools | MIT (`licenses/LICENSE-RuffnecKk-D2RLoader-Suite.txt`) | [cube-quick-move](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/cube-quick-move) | [RuffnecKk](https://d2rloader.net/hub/creators/user-783f891fe40e) |
| **Wild Healer** | cube-empty and cube-overflow: the ideas that a middle click empties the cube and that a full inventory picks up into the cube. Ideas only (from the descriptions), our own code. | Cube Tools | Credited | [cube-empty](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/cube-empty) · [cube-overflow](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/cube-overflow) | [WildHealer](https://d2rloader.net/hub/creators/thewildhealer) |
| **RuffnecKk** | potion-auto-pickup 1.3.3: the idea that chosen potions near the character go into the belt, and a range. Idea only, our own code. | Potion Pickup | MIT (`licenses/LICENSE-RuffnecKk-D2RLoader-Suite.txt`) | [potion-auto-pickup](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/potion-auto-pickup) | [RuffnecKk](https://d2rloader.net/hub/creators/user-783f891fe40e) |
| **Project-Resurrected** | quick-npc 1.0.1: the idea of Ctrl + click on an NPC for trade, identify, the mercenary and travel, by the game's own menu line. Idea only, our own code. | Quick NPC | MIT (d2r-tools) | [d2r-tools](https://github.com/Project-Resurrected/d2r-tools) | – |
| **Synpoo** (Project-Resurrected) | scrollable-waypoints 1.0.1: the idea that the mouse wheel changes the act in the Waypoint window. Idea only, our own code. | Waypoint Wheel | MIT (d2r-tools) | [d2r-tools](https://github.com/Project-Resurrected/d2r-tools) | – |
| **yinyin333333** | QoL-Map & Waypoint 9.1: the places of Greiz, Drognan, Asheara and Alkor, of the arrival and the town portal in Acts II and III, and the spot beside the waypoint of Act V; the ideas of a cow waypoint on a stone plate right under the portal, of the Act IV town without its roof, of buttons for the difficulty at the character screen and of skipping the videos. Our own code; no file of his is used. | Town Places, Secret Cow Level Waypoint, Act IV hall without its roof, Difficulty Buttons, Skip videos | Nexus permissions (checked 2026-12-26): changes and upload allowed with credit to the creator | – ([QoL-Map & Waypoint](https://www.nexusmods.com/diablo2resurrected/mods/906) on Nexus) | [yinyin333333](https://d2rloader.net/hub/creators/user-ceacd8b25930) |
| **Project Diablo 2** | The ideas that curses and shrines do not push each other out, that war cries are no curses, that your shrines help the friends near you, and that Cain stands up at Malah in Harrogath. Ideas only, no code or data of theirs. | Several Curses, Shrines, Town Places | – | – | – |
| **Wild Healer** | transition-immunity: the idea that nobody hurts you after a loading screen until you act. Idea only, our own code. | Safe after Loading | Credited | [transition-immunity](https://github.com/wild-healer/D2R-Tools/tree/main/plugins/transition-immunity) | [WildHealer](https://d2rloader.net/hub/creators/thewildhealer) |
| **Unique OC** (Ocean) | Stash Page Grid 0.5.39: the **Starlight and Embers effects of our Perfect Items** (`suite/qol-bundle/plugin/src/perfect_fx.cpp`) are adapted from his found-item effects (search_selection_styles.hpp, search_selection_glow.hpp), with our own sparks, sizes and colours. | Perfect Items | Permission (Discord, 2026-12-14): the published source may be modified, any other changes are fine too. Used with credit | [stash-page-grid](https://github.com/jaycachou-svg/stash-page-grid) | [Stash Page Grid](https://d2rloader.net/hub/plugins/stash-page-grid) · [Ocean](https://d2rloader.net/hub/creators/unique_oc) |

Ideas only (no code taken, our own code):

| Who | What inspired us | GitHub | D2RL Hub |
|---|---|---|---|
| **Bonesy** (locbones) | Ground Effects: the idea of a ring of fire and sparkles on runes, from "Rune Display" in D2RLaunch, and which two effects of the game it uses. No code or file of it is in the bundle. | [D2RLaunch-WPF](https://github.com/locbones/D2RLaunch-WPF) | – |
| **r3ni** | A plugin shown on Discord: shrines that last longer, with a setting. Only a picture of its settings was seen; our own code. | – | – |
| **RuffnecKk** | Mass Identify (Mass ID): the idea to identify everything at once with the Tome of Identify. Our own code. | [mass-identify](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/mass-identify) | [Mass ID](https://d2rloader.net/hub/plugins/mass-id) |
| **Kain_Abel_666** | auto-identify: the idea to identify items at pickup, with a choice per quality. Our own code, written without his. | [Kains_D2RLoader_Plugins](https://github.com/kainabel666/Kains_D2RLoader_Plugins) | – |
| **Unique OC** (Ocean) | auto-belt-refill: the idea that the belt fills itself from the inventory. Our own code, written without his. | [auto-belt-refill](https://github.com/jaycachou-svg/auto-belt-refill) | – |
| **PyreFly** | Map Assistance: map tips for the area you are in, in the tooltip of keys, with a text file the player can change. Our own code and our own words; the left / right tips were checked against its list. | [map-assistance](https://github.com/Pyre-Flies/D2R-Mods/tree/main/plugins/map-assistance) | – |
| **Kryszard** | PD2 Loot Filter: map tips on keys, the idea behind PyreFly's Map Assistance. | [Kryszard-s-PD2-Loot-Filter](https://github.com/Kryszard-POD/Kryszard-s-PD2-Loot-Filter) | – |
| **Maxroll** | The left / right tips of our Map Tips were checked against the [map reading guide](https://maxroll.gg/d2/resources/map-reading). No text of it is used. | – | – |
| **TurboHUD** (for Diablo III) | Map Signs and Monster Dots: monsters as dots by rank, chests and other things to open on the map. Code and pictures are our own. | – | – |
| **Blizzard Entertainment** (Diablo III) | Map Signs: the look of the chest, well, shrine and boss icons, the star for uniques and the sign for sets. Ground Effects: the look of the light pillars. Drawn by us, no file of Diablo III is in the bundle. | – | – |

## Skorbis Merc Bundle

| Who | What inspired us | GitHub | D2RL Hub |
|---|---|---|---|
| **yinyin333333** | MultiMercenary: the design of the Act 4 mercenary - a Necromancer sold by Tyrael, the idea of types by curse (three of his four) and his ten names; the skills were his at first, now our own choice. Also the idea of several mercenaries at the same time; watching how his plugin works showed us which parts of the game matter for it. Our own code and data; none of his code, art or files is used. | – | [yinyin333333](https://d2rloader.net/hub/creators/user-ceacd8b25930) |
| **Kain_Abel_666** | Merc Auras 0.2.0: the idea that the loader's own aura function can keep a mercenary's aura on, and that it takes a regular look at every mercenary. Our own code, written without his. | – | – |
| **RuffnecKk** | Instant Mercenary Auras 1.1.1: the idea of an aura that is on at once, and the list of moments that matter (hire, resurrect, entering the game). None of his code is used. | [instant-mercenary-auras](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/instant-mercenary-auras) | [RuffnecKk](https://d2rloader.net/hub/creators/user-783f891fe40e) |
| **RuffnecKk** | prevent-merc-death-in-town 1.1.5: the idea that damage over time does not kill a mercenary in town. Our own code. | [prevent-merc-death-in-town](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite/tree/main/plugins/prevent-merc-death-in-town) | [RuffnecKk](https://d2rloader.net/hub/creators/user-783f891fe40e) |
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
