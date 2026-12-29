# Features

What each bundle of the Skorbis D2RLoader Suite does. Status: **in** = in the current release.
Every bundle works without the others, and all of them need D2R 3.4.95032 and D2RLoader 1.4.2 or newer. Mod list order in D2RMM: see
[README.md](README.md#install).

## Skorbis Safeguards Bundle (`suite/safeguards-bundle`, 0.4.0)

| Feature | Status |
|---|---|
| Vault: items the game can not keep after a mod was removed are saved by themselves (inventory, stash, cube, belt, worn, Charm Inventory, first mercenary, gold); always on | **in** |
| Window "Vault": it shows the items in their old places, real stats in the tooltip, search, a click takes one out, a button takes all that fit (hotkey or `skvault open`) | **in** |
| Vault, page "Not sure": you played without the Safeguards Bundle in between, so the vault can not know why an item is gone. It asks you: "I lost it" (into the vault) or "I sold or used it" (forgotten); waits until you answer | **in** |
| Vault button: opens that window from the stash or the inventory (button slots of the UI Bundle) | **in** |
| The windows Vault and Armory have the buttons of the stash at the bottom: Vault, Armory (QoL Bundle) and a chest that leads back to the stash | **in** |
| With a controller: a row over the stash, Stash, Armory (QoL Bundle) and Vault; the View button goes on to the next window and back; both stand in the game's own frame | **in** |
| Stand-in mercenaries: a character with one of the Merc Bundle's own mercenaries keeps loading without that bundle | **in** |
| Plugin Settings Guard (`aaa-plugin-settings-guard.dll`): a copy of every plugin config, put back after a D2RMM Install wiped it (any plugin, Skorbis' or not; loads first) | **in** |
| Extensions tab in Options (bundle + feature switches, settings with search and tree, profiles, any colour by a palette or by numbers, orange * when a data mod part is missing) | **in** |
| Extensions tab: a group per Skorbis bundle with its own on/off box, modules and settings (UI, QoL through their settings service; Merc from its toml) | **in** |
| Extensions tab: "Other plugins" - settings pages for every other loaded plugin, built from its toml (+ profiles) | **in** |
| Shared Stash Pages in Options > Extensions: a slider for D2RLoader's own setting, up to 999 pages (only upwards, after a restart, with a copy of the loader's settings file first) | **in** |
| Console command `skext` (tab state, bundles, input, data mod parts) | **in** |

## Skorbis UI Bundle (`suite/ui-bundle`, 0.10.0)

| Feature | Status |
|---|---|
| Windows and grids (D2RMM data mod: taller Character + Mercenary windows, Inventory 10x6, Stash 16x12 + tabs, Cube 6x6) | **in** |
| Advanced Stats window as tall as the Character / Mercenary window (data mod option) | **in** |
| The game's Large Font Mode at 2560x1440: larger windows at the screen edges, larger text (all bundles) | **in** |
| Advanced Stats stat book (pages + sections, All Stats with search, Mercenary, Charm Inventory page; row tooltips: item slots, skills / auras by name, set bonus, base) | **in** |
| Advanced Stats in the Character window of a controller, two looks: pages (the attributes stay on the left; on by default) or all values with the stat book as a column on the right | **in** |
| Stash Navigation > Shared Page Grid (pages beside the stash, page search by number / note, jump, notes + colours) | **in** |
| Stash Navigation > search (all pages + Socketables / Materials, 3 search places, pop-up, jump + marker effects, dimming) | **in** |
| Stash Navigation with up to 999 shared pages: long jumps in portions, scroll bars to drag, Shift + mouse wheel = a page of rows, item texts read a few at a time | **in** |
| Chronicle Tab (a stash tab with a place and a count for every unique, set item and runeword, sets in boxes, on normal shared pages, also with a controller; on by default) | **in** |
| Belt Notches (potion / scroll marks per belt row on the HUD belt) | **in** |
| Orb Values (life / mana values + percentage in the orbs) | **in** |
| Item Quantity (stack numbers in inventory, stash, cube) | **in** |
| XP Bar (marks, a number at every 10 %, tooltip with level, percent, XP per hour and time to the next level) | **in** |
| Area Level (monster level behind the area name: map text + entry text, Terror Zones too) | **in** |
| Game Timer (time of this game in the map text, without load screens and pauses) and a 24-hour clock | **in** |
| Small Automap: always there in a corner, the map key switches to the big map; size, zoom, corner, dark background, frame | **in** |
| Game Info: names before the lines of the map text ("Area:", "Clock:", "Timer:", "Mod:"), off at first | **in** |
| Always Show Sockets (based on PyreFly's plugin, with permission: rings, gems, runes and jewels on every item without hovering; size and opacity) | **in** |
| Rune Upgrades (off by default): the tooltip of a rune shows what the Horadric Cube makes of it, and what makes the rune; read from the game's cube table, so other mods' recipes too | **in** |
| Mini Views (belt, inventory + cube, and the charms of the QoL Bundle's Charm Inventory at the screen edges) | **in** |
| Inventory Buttons (4 assignable button slots under the inventory grid, open to other plugins; at first Charm Inventory, Identify All, Lock while it is on, Stash Anywhere) | **in** |
| Stash Buttons (4 more of these slots at the bottom of the stash, at first Vault, Armory, an empty one, Deposit; frames around them, off at first; mouse and keyboard) | **in** |
| Frames around the buttons of the inventory, the same as on the stash (its own switch, off at first; with and without "Inventory 10x6"; mouse and keyboard) | **in** |
| Keeps the page of the Charm Inventory while the QoL Bundle is not there: the charms stay in the save and go on working, without a window; one line in the chat | **in** |
| Stat Tooltips: Character + Mercenary window values and stat tooltips (breakpoints, sources, resistances, Life / Mana / Stamina, Defense, block) | **in** |
| Stat Tooltips: the plus buttons of the Character window name Ctrl + Click (5 points) and Shift + Click (all points) | **in** |
| Stat Tooltips: attack Damage / Rating tooltips (both skill blocks) | **in** |
| Stat Tooltips: spell + aura tooltips (base at the skill level, synergies, skill damage, cast speed, cooldown; aura level + what it does; summons) | **in** |
| Status HUD: auras, buffs, shrines, potions + debuffs next to the mana orb (8 x 4 icons, countdowns, the level a buff was cast at, stacks, absorb pools, red curses, gold auras), animation timer, tooltips (level sources, source slot, time left, what it does) | **in** |
| Skill key bar 6 per row (game option "Display Active Skill Bindings", rows going up, clear of the Status HUD) | **in** |
| Monster HUD (based on CelestialRayOne's Monster Display, MIT): frame by monster type, exact life + percent, Level + type, affixes, Aura Enchanted with aura level, resistances your hits meet, immunities; D2RMM option Skorbis / Native | **in** |
| Floating Numbers (based in part on PyreFly's Floating Damage, with his permission): damage over every monster you hit, best hit orange, crits gold, damage taken / life gained on you, DPS counter | **in** |
| Its settings pages in Options > Extensions (comes with the Skorbis Safeguards Bundle; without it: skorbis-ui-bundle.toml) | **in** |
| Console command `skui` (version, switches, reload) | **in** |

## Skorbis QoL Bundle (`suite/qol-bundle`, 0.12.0)

| Feature | Status |
|---|---|
| Map Signs and Monster Dots: good drops, chests, wells, shrines and monsters on the map | **in** |
| Waypoint Compass (picture and idea from adhdandy's plugin, MIT): a small compass beside the small map that points to the nearest waypoint of the area; size, place, always or only with the map, text | **in** |
| Map Reveal (on by default): the rest of an area's map appears once you explored a set share of it (0 to 100 %, 85 % at first), with its chests, shrines and wells when wanted | **in** |
| Map Tips (on by default; idea from PyreFly's Map Assistance): the tooltip of a key shows where the next way or goal of the area lies, for 76 areas of Acts 1 to 5; own tips in a text file | **in** |
| Iron Golem: the item it was made of goes into the vault when the golem is gone (killed, unsummoned, replaced, or you died); needs the Safeguards Bundle | **in** |
| Shrines (on by default): different shrines at the same time (1, 2, 3, 4 or all), no curse ends them, and "Curse duration reduced by" (Fade, Cleansing, items) does not make them shorter; they last twice as long (1.5 to 5 times; idea from a plugin of r3ni) and work for your party, mercenaries and summons near you too, each with its own switch. More than comfort: these two make the game easier | **in** |
| Several Curses (on by default): more than one curse at the same time, with a limit each: on a monster (all at first; makes the game easier) and on you, a mercenary or a summon (3 at first; makes the game harder). No curse ends a shrine. Blind and flee from a hit are no curses, your own orders come first | **in** |
| Safe after Loading (on by default; idea from Wild Healer's transition-immunity): no damage and no curses after a loading screen until you act, 60 seconds at most. More than comfort: it makes the game easier | **in** |
| Enchant on Everyone (on by default; idea from Wild Healer's Enchant Everyone): one cast of Enchant goes on you, your mercenaries, your summons and your party, 20 yards around you, for the mana of one cast | **in** |
| Left Button Skills (on by default, needs a restart): 91 spells, curses and summons and 18 auras of the Paladin can go on the left mouse button too; an aura there runs beside the one on the right | **in** |
| Remove a Name (on by default; idea from Wild Healer's Un-Anya-lyse): a line in Anya's menu takes the name of a player off an item, free, without using up the reward of her quest | **in** |
| Many Skill Points (on by default; the way is RuffnecKk's, MIT): Ctrl + click on a skill spends 5 points at once (2 to 20); Shift + click = all is the game's own; both stand in the tooltip of the skill | **in** |
| Secret Cow Level Waypoint (on by default, with its option in D2RMM; makes the game easier): a real waypoint on a stone plate at the gate of the Cow King's camp, and the portal comes out right there. Clicked once per difficulty, the row "The Secret Cow Level" (or "A Non-existent Level", a setting) in Act I of the Waypoint window brings you there without a new portal | **in** |
| Summons Stay (on by default, needs a restart): your summons are beside you again in the next game, at the level your skill has then. Skeletons, mages, golems, Valkyrie, wolves, bear, ravens, vines, spirits, shadows, summoned demons. Not: revived monsters. More than comfort: it makes the game easier | **in** |
| Stash Upgrade (on by default; idea from MadMike's d2rl-rune-gem-quick-upgrade): in the Socketables and Materials tabs, Shift + right click on a rune, gem or rejuvenation potion = one step up by the cube recipe, Alt + right click = one step back down. Needs a Horadric Cube. More than comfort: the game has no step down | **in** |
| Perfect items on the ground: a purple pillar of light, and a purple circle around the sign on the map, for a unique or set item with every roll at its best; also before it is identified (as a guest only after that) | **in** |
| Loot Filter Marks: a tick box in every rule of the game's Loot Filter; drops that meet the rule get a light blue pillar and a light blue pentagram, on the map and in front of the name | **in** |
| Cube Tools (on by default; ideas from RuffnecKk's cube-quick-move and Wild Healer's cube-empty and cube-overflow): Ctrl + Shift + left click (or an own key held + click, there also in the stash) puts an item into the closed Horadric Cube, Shift + right click on the cube empties it into the inventory, and (own switch) a pickup goes into the cube when the inventory is full | **in** |
| Chests without Keys (off by default, makes the game a little easier): locked chests open without a key and use up none; they give what they give with a key | **in** |
| Potion Pickup (on by default; idea from RuffnecKk's potion-auto-pickup): potions near you go into the belt, to a column with the same kind that is not full; rejuvenation potions also into the inventory. A switch for each of the 12 potions, range 3 to 10 yards. More than comfort | **in** |
| Quick NPC (on by default; idea from quick-npc of Project-Resurrected): Ctrl + click (or Shift, Alt) on an NPC walks there and takes the menu line by itself - a dead mercenary comes back, Cain identifies, travel to the next act, trade | **in** |
| Waypoint Wheel (on by default; idea from Synpoo's scrollable-waypoints): the mouse wheel over the open Waypoint window changes the act, down = the next one, up = the one before | **in** |
| Town Places (on by default, one switch per act): in Act II Greiz stands near the town portal and Drognan by the way out, in Act III Asheara near the town portal and Alkor beside the waypoint, and you arrive there too; in Act V Qual-Kehk stands beside the waypoint and Cain up at Malah | **in** |
| Uber Portals (on by default): the portals to Matron's Den, Forgotten Sands, Furnace of Pain, Uber Tristram and the Colossal Summit stand together in a group in Harrogath and not on top of each other, also when you open them all from the stash without a step | **in** |
| Difficulty Buttons: Normal, Nightmare and Hell at the character screen as hotkeys (Ctrl+1, Ctrl+2, Ctrl+3; on by default) and as buttons (off by default), one key or click starts the chosen character there; one that is not open yet is grey | **in** |
| Skills in Town (on by default, needs a restart): Shout, Battle Orders, Battle Command, Teleport, Thunder Storm, Hurricane and Armageddon can be cast in town | **in** |
| Friendly Auras in Town (on by default, needs a restart): your auras, those of your party, mercenaries and summons (from a skill or an item, such as Insight) reach your friends in town too, as outside town | **in** |
| Buff Refresh (on by default): your own buff cast again at a lower level keeps the better one and gives it its full time again. More than comfort: it makes prebuffing stronger | **in** |
| Label Signs: signs before the names of items on the ground | **in** |
| Label Borders (off by default): a border around the names of good drops - thin line, line that glows or line + dark colour; uniques, sets, high runes and more, each with a switch and a colour; perfect items and drops for a ticked Loot Filter rule in their own colour | **in** |
| Ground Effects: ring of fire, sparkles and light pillars on good drops | **in** |
| Perfect Items (perfect line, tooltip effect, grid item effect; any colour, purple at first) | **in** |
| Coloured pictures: Colossal Jewels, keys, Worldstone Shards and statues in their own colours | **in** |
| Deposit: every rune, gem and material (rejuvenation potions too) from the inventory + Horadric Cube into the stash in one action - hotkey (default Shift+D) or a button on the stash or in the inventory; settings to leave out the cube and either kind of potion | **in** |
| Auto deposit (off by default: when the stash opens, or right after picking up with the stash closed), with a short text on the screen | **in** |
| Identify All (on by default): every item in the inventory + Horadric Cube, and in the own stash while it is on the screen, identified at once - button (inventory or stash) or hotkey (default Shift+I) or Shift + right click on the Tome of Identify; one scroll per item, first from the Tome of Identify, then loose ones | **in** |
| Identify at pickup (off by default): a switch each for magic, rare, set, unique and crafted; one scroll per item | **in** |
| Belt Refill (on by default): a potion used from the belt is replaced from the inventory, then from the Horadric Cube, with the same kind (healing, mana, rejuvenation), the biggest first; what you take out by hand stays out | **in** |
| Stash Anywhere (on by default): the game's own stash window opens and closes with a hotkey (default Shift+X) or a button in the inventory wherever you are, with every page, the gold and the buttons; own game only, not as a guest | **in** |
| Stash Anywhere: only the Chronicle tab (off by default, needs Stash Anywhere and the UI Bundle's Chronicle Tab): the stash of the key or button shows the Chronicle tab alone; Chronicle items go in, they come out at the stash chest. No other tab, stacks or gold. The real chest stays complete | **in** |
| Lock (off by default): a button locks worn gear, charms or both, so they can not be taken off, moved, swapped, dropped, sold, traded or given to a mercenary; four modes, kept per character, two keys, also as a guest | **in** |
| Waypoint window (D2RMM data mod option, on at first): as tall as the Skorbis windows, for all acts, with room for one more row at the bottom | **in** |
| Skip videos: story (D2RMM option, off by default): no films of the story | **in** |
| Act IV hall without its roof (D2RMM option, on by default): you see who stands in the hall with the stash. Only looks | **in** |
| Act IV Pillars (on by default): the pillars in the hall and those on the way down to Halbu are always see-through. Only looks | **in** |
| Charm Inventory (on by default): charms in their own page and window (6 sizes), only one of each unique charm, Ctrl / Ctrl + Alt moves, hotkeys, tooltip hints; with a controller the charms stand beside the inventory in the tab Inventory (option: a tab of their own); it stays in the save without this bundle while the UI Bundle is there; after Dimentio's Charm Inventory idea, with his permission | **in** |
| Carry several unique charms (D2RMM data mod option, on by default): Annihilus, Hellfire Torch, Gheed's Fortune, Crafted Sunder charms | **in** |
| Armory (on by default): up to 5 saved builds per character with worn gear, charms (inventory and Charm Inventory), stat points, skill points and the skills on the mouse buttons and the skill keys, each with its own name and colour; pages Gear, Mercenaries (up to 5 and what they wore, only to look at), Inventory, Stats and Skills; switch from the open stash (option: anywhere in town), missing pieces only warn, one Token of Absolution only when points go down (option: none); works with the Lock on; everything full = old gear goes into the vault of the Safeguards Bundle; window (D2RMM data mod option, on at first), button on the stash or in the inventory, hotkey, console; with a controller from the open stash (View) | **in** |
| Console command `skqol` (status, check, deposit, identify, belt, stash, places, difficulty, armory) | **in** |

## Skorbis Merc Bundle (`suite/merc-bundle`, 0.5.0)

| Feature | Status |
|---|---|
| Extra gear slots for the mercenary (D2RMM data mod, one option each): gloves, belt, boots (on), amulet, right ring, left ring (off); same boxes and places as in your own inventory, Ctrl + Click works both ways | **in** |
| Gear keeper: gear in a slot you switched off goes back into your inventory | **in** |
| Gear keeper: hire a new mercenary and the old one's gear goes into your inventory, what does not fit on the ground | **in** |
| More weapons for the game's mercenaries: crossbows (Act 1), tipped maces, orbs and Paladin shields (Act 3), axes, tipped maces, hammers and polearms (Act 5); Sorceress and Paladin skill bonuses count for Act 3 and Act 2 | **in** |
| A mercenary for Act 4 (on at first): a Necromancer, hired from Tyrael after the quest The Fallen Angel; three types, own look, portrait and skill icons | **in** |
| Reworked mercenaries (D2RMM option, on at first; off = the skills of the normal game): new skills for Act 1, 2, 3 and 5, and two new types - a Rogue with Strafe and a Barbarian who throws | **in** |
| Merc auras (on at first): the aura of every mercenary is on at once - new game, hire, resurrect, every area | **in** |
| Keep distance (on at first): the mercenaries of Act 1, 3 and 4 and the Barbarian who throws step back from monsters; the Act 4 one picks Teeth or Bone Spear by the fight | **in** |
| No Death in Town (on at first; idea from RuffnecKk's prevent-merc-death-in-town): poison or fire from the field does not kill a mercenary who stands in town, it just runs out | **in** |
| Several mercenaries (on at first): up to five at the same time, one portrait each, switch between them in the mercenary window, resurrect / hire / dismiss by name at everybody who hires, dismiss with Unsummon, full XP for every living one, all saved with their gear | **in** |
| Console command `skmercb` (status, what your mercenaries wear) | **in** |

## Skorbis Ingame Wiki (`suite/ingame-wiki`, 0.2.1; data mod only, needs no plugin)

| Feature | Status |
|---|---|
| "Wiki" button in both pause menus (Esc); D2RLoader's "Recreate Game" button stays | **in** |
| In-game Wiki (works alone, no plugin needed): Items, Recipes, Characters + Mercenaries, Affixes, World - 99 pages from the game tables, other mods included | **in** |
