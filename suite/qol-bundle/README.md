# Skorbis QoL Bundle (Quality of Life)

A D2RLoader plugin (`d2rl-skorbis-qol-bundle.dll`) plus a small D2RMM data mod ("Skorbis QoL Bundle"), part of the Skorbis D2RLoader Suite.
Overview of all bundles: [FEATURES.md](../../FEATURES.md). To keep its settings after a D2RMM Install, install the
[Skorbis Safeguards Bundle](../safeguards-bundle/README.md) too.

**Needs:** D2R 3.4.95032 with **D2RLoader 1.4.2 or newer**. On an older loader the plugin loads, but Deposit and the marks are off and the
log says so. Offline play only. The bundle works alone. With the [Skorbis UI Bundle](../ui-bundle/README.md) its buttons stand in slots on the stash and in the
inventory, and you choose where. With the [Skorbis Safeguards Bundle](../safeguards-bundle/README.md) you change the settings in the game (Options > Extensions).

## What you get (0.12.0)

**On the map and on the ground**

- **Map Signs** (module Map Signs) - round signs on the small and the big map for good drops (uniques, sets, runes from Ist, shards, keys,
  organs, essences, statues), chests and super chests (the ones at fixed places that
  always drop and try again for something magic, like in Lower Kurast; sparkling chests count as normal chests), and a green circle for other things to open. A far drop stays on the map until it is picked up.
  "Shrines and wells" (needs a restart): Icons (default; wells red for life, blue for mana, purple for water, and a symbol on each shrine for its type), Icons + names, or Retail (the game's own marks).
  The icons change a game table, so **in multiplayer every PC needs the same choice**: Retail on all, or icons on all.
  "Icon look": Painted (default), Painted with stone wells, Round signs, Plain shapes, First drawings; "Chests (Painted)": Straight (default) or Round lid. Console `sksign`.
  "How far": how near you must be before chests and other things, or shrines and wells, come on the map (Monster Dots have their own); then they stay, also
  when you came by with the map off. A thing a player had and dropped again gets no sign.
- **Monster Dots** (module Monster Dots) - dots on the map for monsters near you by rank, a skull for bosses. The dots, the names and the circle of Map Signs can have any colour.
- **Waypoint Compass** (module Waypoint Compass) - a small compass that points to the nearest waypoint of the area, also to one that you have not
  found yet. Beside the small map, toward the middle of the screen, never on the map or its text; without a small map at the top right (the map text of the UI Bundle makes room, without
  that bundle it stands left of the text). Settings: with the Automap or always, size (64 pixels at first), level with the top (at first) or the bottom of the small map, move, dim or hidden in an area
  without a waypoint, the text "Waypoint Compass" beside it and its colour. No hook. Console `skcompass`.
  Based on [Waypoint Compass](https://github.com/adhdandy/d2rl-waypoint-compass) by adhdandy (MIT, [CREDITS.md](../../CREDITS.md)).
- **Map Reveal** (module Map Reveal, on at first) - when you have explored a set share of an area, the rest of its map appears by itself. "Explored": 85 % at
  first; 0 % = the whole area as soon as you enter it, 100 % = never. Per area, not per act. "Also show chests, shrines and wells" (on at first) puts the signs of
  Map Signs on what stands at fixed places in the whole area, super chests too, with the choices you made there ("How far" does not count then). Things the game places by
  chance come when you are nearer. Only your map changes: no monsters, chests or drops come earlier. Works on the map of each player alone. No hook. Console `skreveal`.
- **Map Tips** (module Map Tips, on at first) - the tooltip of a normal key shows the name of the area you are in and where its next way or goal lies, for
  example "Coming in, go left to Level 2." Left and right are as your character looks when it comes in. Tips for 76 areas of Acts 1 to 5; towns and areas
  without a sure tip show nothing. The tips are in English and fit the maps of the normal game; an area that another mod changed into another one gets none. They
  show nothing the game keeps secret. **Your own tips:** write them into `skorbis-map-tips.txt` beside the settings file (made when you turn the module on), one
  line per area, `101 = my tip`; save it and hover a key again. An update never changes that file. Our list to copy from: `skorbis-map-tips-default.txt`. No hook.
  Console `skmaptip` (the number of this area and its tip). Idea: [Map Assistance](https://github.com/Pyre-Flies/D2R-Mods/tree/main/plugins/map-assistance) by
  PyreFly, after Kryszard's PD2 Loot Filter ([CREDITS.md](../../CREDITS.md)).
- **Ground Effects** (module Ground Effects; ring of fire and sparkles: D2RMM options) - an orange pillar of light on high runes (from Vex), a ring of fire on middle runes (from
  Ko), sparkles on low runes, a gold pillar of light on uniques, a green one on set items. A switch and any colour for each pillar, size and brightness. Console `skfxground`.
- **Label Signs** (module Label Signs) - a round sign before the name in the labels of items on the ground (Alt, or the item under the
  mouse). One colour or full colour (the game's item pictures, loaded from your game), three potion looks, sizes 100 / 130 / 160 %, a switch for each kind, "only the sign" for all but uniques and sets (at first on for potions, scrolls, books, keys, arrows, bolts and gold). Gold gets a gold sign instead of "250 Gold", or the sign with the number. Console `sklabel`.
  Drops hidden by the active Loot Filter get no sign and no effect.
- **Label Borders** (module Label Borders, off at first) - a border around the names of good drops (Alt, or the item under the mouse). Three looks: a thin line (at
  first), a line that glows, a line + dark colour behind the name; the circle of the sign before the name follows it. A switch and any colour for uniques, sets, high
  runes (from Vex, or another one), other runes, rare, magic and crafted items; the first three are ticked. Perfect items always have one in the colour of Perfect
  Items, drops that meet a ticked rule of the Loot Filter in the colour of Loot Filter Marks. A drop that shows only its sign has none. Console `skborder`.
- **Loot Filter Marks** (module Loot Filter Marks, on at first, does nothing until you tick a rule) - one tick box more in the window of a rule of the game's Loot Filter: "Light pillar + map sign". A drop that meets the rule gets a light blue pillar and a light blue pentagram on the map; a drop without a sign of its own (rare, magic, armor ...) gets the pentagram in front of its name too. The module says pillar, map sign or both, sign in the name or not, and the colour. Only rules that are on and show something; if a drop meets several, one ticked rule is enough. The order: perfect first, then the rule, then the normal colour; a perfect drop that meets a ticked rule has the pentagram in a purple circle. The ticks are kept in a file of the bundle, the game's filter files stay as they are. A tick follows when you rename a rule or a profile; a deleted rule loses it. Two rules of a profile with the same name share it. No hook.
- **Perfect items on the ground** (modules Ground Effects and Map Signs, on at first, each with its own switch and colour) - a unique, a set item or a runeword with every roll at its best gets a purple pillar of light instead of its normal one, and a unique or set item keeps its sign on the map in a purple circle. **Also before you identify it**: you see that it is perfect, never its name or its stats. The PC that hosts the game knows the rolls, so as a guest in a TCP/IP game you see it only after identifying. The defense counts too when it can roll: a Harlequin Crest with 141 defense is perfect. An item on which nothing can roll, not even its defense (Stone of Jordan), never gets it. A drop the Loot Filter hides gets nothing. No hook. Console `skperfect` lists the answers for the drops.
- **Perfect Items** (module Perfect Items) - uniques, sets and runewords with every ranged roll at its best end: a "Perfect" line on top of the
  tooltip, an effect around the tooltip box (Embers, Orbit, Static or Off) and an effect on the item in the inventory, the stash (personal, shared
  page, cube grid) and the cube window (Starlight, Embers, Orbit, Static or Off); equipped items too with "Equipped items" (on at first); effect
  size; "Colour" = any colour (purple at first) for the line and the effects. Mercenary gear gets the line and the tooltip effect. While the stash search of the
  Skorbis UI Bundle darkens an item, its effect is dark too. Starlight and Embers are adapted from Unique OC's effects, the way to find the tooltip box
  is Wild Healer's, both with credit. After a game patch that changes that code there is no tooltip effect. Consoles `skperfect` (why the
  last hovered item is / is not perfect) and `skfx`.
  It was in the Skorbis UI Bundle of Skorbis Suite 0.1.0: at the first start its settings come over from `skorbis-ui-bundle.toml`.
- **Coloured pictures** (data mod only, four options) - own colours for item pictures that look alike in the game: the six Colossal Jewels by
  damage type (the colours of the Sunder Charms), coloured glass in the three keys (Terror red, Hate blue, Destruction orange), the five
  Worldstone Shards and the five statues by act. Only the pictures in the windows change, the models on the ground stay the same.

The marks on the map work with the game's own map and with the Automap of the Skorbis UI Bundle, on both maps when it shows two. With the old Skorbis UI
Bundle of Skorbis Suite 0.1.0 (0.15.1), which still had Perfect Items itself, all marks here stay off: update it.

**Skills and fights**

- **Enchant on Everyone** (module Enchant on Everyone, on at first) - one cast of Enchant goes on you, your mercenaries, your summons and your party, 20 yards around
  the caster, for the mana of one cast and with the numbers and the time of the game's own cast. The fire mercenary of Act 3 does the same with his. A stronger Enchant
  stays until its last 10 seconds. With nobody near you a cast is the game's own. Not on hydras, traps, ravens and vines: the game lets them have no Enchant. Bone walls and prisons are no friends. In
  multiplayer the host needs it. No hook. Console `skenchant` (the friends near you and the Enchant they have). Idea "Enchant Everyone" by Wild Healer, our own code.
- **Left Button Skills** (module Left Button Skills, on at first, needs a restart) - the skills of your class that the game lets only the right mouse button have
  can go on the left one too: "Spells, curses and summons" (91 skills) and "Auras" (18), a switch each. Not Telekinesis and Iron Golem: they would act on every item, chest
  and person you click, and Iron Golem uses the item up. Not Consume: a stray click would sacrifice your own demon. Not Prayer and Sanctuary: they cost mana. A click on a monster uses the skill, Shift + click uses it anywhere; without Shift a click on the ground walks, and
  picking up, opening and talking work as always. Without mana a spell does nothing, as with Fire Bolt.
  - **An aura on the left button is on all the time, beside the one on the right button. Two auras at once make the game a lot easier.** With an aura there the left button
    walks and picks up, but does not attack. The same aura on both buttons counts once; an item with the same aura counts instead of the left one.
  - For a hotkey open the list of the button you want, point at the skill and press the key. With the module switched off again these hotkeys do nothing in your own game: the left
    button goes back to the skill it had, or to Attack. That is for characters who had such a skill on the left button once; the plugin remembers it in the character's data file.
    As a guest in a TCP/IP game the hotkeys stay as they are. Switched on again they work as before.
  - It changes a game table (skills.txt, only while the game runs), so **in multiplayer every PC needs the same choice**. The host starts the auras of all players. No hook.
- **Skills in Town** (module Skills in Town, on at first, needs a restart) - Shout, Battle Orders, Battle Command, Teleport, Thunder Storm, Hurricane and Armageddon can be cast in town; the other buffs and the auras work there in the normal game too. No attacks, no curses. It changes game tables (only while the game runs), so in multiplayer every PC needs the same choice. No hook.
- **Friendly Auras in Town** (module Friendly Auras in Town, on at first, needs a restart) - in the normal game an aura in town helps only the one who has it. With this it reaches you, your party, mercenaries and summons there as outside town: the Meditation of a mercenary's Insight, Vigor, Prayer, Might, the spirits of the Druid and so on. The game's own rules decide the rest: range, the better of two, the end. No auras against enemies, nothing on the people in town. It changes game tables (only while the game runs), so in multiplayer every PC needs the same choice. No hook.
- **Buff Refresh** (module Buff Refresh, on at first) - your own buff cast again at a lower level: the better one stays with all its numbers and gets the full time again that it had when it was cast. On you, your party, your mercenaries and your summons. No auras, curses, poison or shrines, and no casts of mercenaries. **It makes prebuffing stronger: more than comfort.** In multiplayer the host needs it. No hook. Console `skstates`.
- **Summons Stay** (module Summons Stay, on at first, needs a restart) - leave a game and your summons are beside you again in the next one, one after the other in the first seconds, at the level your skill has then (items count): skeletons and mages, Clay, Blood and Fire Golem, Valkyrie, wolves, dire wolves, bear, ravens, vines, spirits, shadows, and Goatman, Tainted and Defiler of the Warlock. They keep their share of life; the game's own limits count; a skill you no longer have, or have only from charges, brings nothing. A bound demon counts for the limit of the summoned demons, as in the game. No corpses and no mana are needed: **it makes the game easier.** Not: revived monsters, traps, Hydras, Decoy, and the elements of Skeletal Mages are rolled anew. The Iron Golem and a bound demon are saved by the game itself and are left alone. In multiplayer only for the one who hosts, and because a game table is changed (only while the game runs) every PC needs the same choice. No hook. Console `sksummons`.
- **Several Curses** (module Several Curses, on at first) - more than one curse at the same time. Two limits, each 1, 2, 3, 4 or all; one too many and the oldest goes, 1 = as in the normal game, a
  new number counts for new curses. The same curse again starts its time anew. In multiplayer the host needs it. No hook. Console `skstates`.
  - "Curses on one monster" (all at first): yours and those of your mercenaries, summons and party. **This makes the game a good deal easier**: Amplify Damage and Decrepify add up.
  - "Curses on your side" (3 at first): curses from monsters on you, a mercenary or a summon. **This makes the game harder.** Curses of hostile players on you and your mercenaries work as in the normal game, so one of those can still end a shrine.
  - A curse never ends a shrine and a shrine never ends a curse, also with Shrines off.
  - Curses that tell a monster what to do (Dim Vision, Terror, Confuse, Attract, Taunt, and Howl and Grim Ward) still replace each other, the newest one counts, but they stand beside the others. While Attract
    is on a monster the game lets no other curse on it, so cast it last.
  - "Hit Blinds Target" and "Hit Causes Monster to Flee" are no curses here: they take no place, push nothing out and give way to an order you cast yourself. Dim Vision or Terror that an item CASTS
    ("chance to cast") is a cast like any other.
  - Battle Cry and Taunt take no place in the limit. Cloak of Shadows is a curse for the game, so it counts. Auras like Conviction are none.
- **Shrines** (module Shrines, on at first) - in multiplayer the host needs it. No hook. Console `skstates`.
  - "Shrines at the same time": 1, 2, 3, 4 or all (at first). One too many and the oldest goes; the same shrine again starts its time anew; 1 = as in the normal game. A curse never ends a shrine and a
    shrine never ends a curse, also with Several Curses off.
  - "Always their full time" (on when the module is on): in the normal game "Curse duration reduced by" (Fade, Cleansing, some items) makes your shrines shorter too, here not. That works with
    a reduction below 100 %: from 100 % on the game gives you no shrine at all, with or without this.
  - "Your shrines for friends near you" (on at first): a shrine you use also works for your party, your mercenaries and your summons ("Shared with": allied players, allied players + mercs, or all friendly units, which is what it is at first), 20 yards around you, with the same numbers and the same rules for time
    and limit. Their curses stay. Not for enemies, converted monsters and the dead, and not for shrines that work at once (health, mana, gems, portal ...).
  - "Shrines last longer" (on at first): 1.5, 2, 3, 4 or 5 times, 2 at first. All ten shrines with a time.
  What a shrine gives stays as the game has it. All but the full time change the balance of the game: they are more than comfort. Idea of the longer time: a plugin of r3ni, our own code.
- **Safe after Loading** (module Safe after Loading, on at first) - after a loading screen you take no damage and no curses until you move, attack, cast, change a
  skill, or use an item or an object (chest, waypoint, portal), 60 seconds at most. Steps the game makes by itself (after a door, Dodge, Evade) do
  not end it. Entering the game, waypoint, portal, stairs and doors. No hit counts, no poison, fire or open wound goes on, no curse, poison, cold or slow starts. The aura
  of a monster still works on you, but its hits do not. Your mercenaries and summons are safe too, each of them until it hits something; in multiplayer only the summons. The 60 seconds start when
  the game puts you there, a slow loading screen counts. **This changes the balance of the game**, it is more than comfort. In multiplayer the host needs it. No hook.
  Console `skstates`. Idea "transition-immunity" by Wild Healer, our own code.
- **Many Skill Points** (module Many Skill Points, on at first) - Ctrl + click on a skill in the skill tree spends 5 points at once ("Points: Ctrl + click": 2 to 20).
  The game gives point after point by its own rules and stops when no point is left, at the limit of your level, or at the skill's highest level. Shift + click = all
  points is the game's own, also with this off. The character screen has both already: Ctrl = 5, Shift = all. The tooltip of a skill in the skill tree shows both clicks where a point can go now. Works as a guest in a TCP/IP game too. No hook. The way
  is RuffnecKk's (Bulk Skill Point Allocation, MIT, [CREDITS.md](../../CREDITS.md)).

**Towns, waypoints and the start of a game**

- **Quick NPC** (module Quick NPC, on at first) - hold Ctrl (or Shift or Alt, a setting) and click an NPC: your character walks there and takes a line of the menu by itself. In this order: a dead mercenary comes back, Cain identifies, travel to the next act, trade. The first three lines are only in the menu when there is something to do. A switch for each, all on at first. It is the game's own line, so price, gold and quests count as always; it never gambles. No line for it, several dead mercenaries (Several Mercenaries of the Skorbis Merc Bundle) or an NPC who has a lot to tell first: the menu stays open for you. Not with a controller. No hook; the open menu is read and four functions of the game are called, all byte-checked ([HOOK_INVENTORY.md](HOOK_INVENTORY.md)). Idea: quick-npc of Project-Resurrected, our own code.
- **Remove a Name** (module Remove a Name, on at first) - Anya gets one more line, "Remove Name". Put in an item that has the name of a player (yours or another one's), press
  the button, and the name is off. Free, as often as you like; the reward of her quest is not asked for and not used up. It stays the same item with all it has: rolls, sockets
  and what is in them, runeword, ethereal, durability. Then it goes into the inventory; no room = it stays on the cursor. The plugin compares the item before and after and
  writes a line in its log. Single player and the host of a TCP/IP game; a guest does not see the line. One function wrap and four called functions of the game, all
  byte-checked ([HOOK_INVENTORY.md](HOOK_INVENTORY.md)). Console `skunname`. Idea "Un-Anya-lyse" by Wild Healer, our own code.
- **Waypoint Wheel** (module Waypoint Wheel, on at first) - the mouse wheel over the open Waypoint window changes the act: down = the next one, up = the one before. It stops at both ends and at acts your character can not open yet. Everywhere else the wheel does what it always does. With the window of the game, the taller one of the data mod and Large Font. No hook. Idea: scrollable-waypoints by Synpoo, our own code.
- **Town Places** (module Town Places, on at first, one switch per act) - shorter ways in three towns. Act II: Greiz stands near the town portal, Drognan by the way out of the town, and you arrive near the portal. Act III: Asheara stands near the town portal, Alkor beside the waypoint, and you arrive near them. Act V: Qual-Kehk stands beside the waypoint, Cain up at Malah. It counts from the next new game on. Nothing of it goes into a save and no map file is changed: switched off, the next game has the old places. If another mod changes the map of a town, that town stays as it is. Multiplayer: the host needs it, then it counts for all. Console `skqol places`.
- **Uber Portals** (module Uber Portals, on at first) - the portals to Matron's Den, Forgotten Sands, Furnace of Pain, Uber Tristram and the Colossal Summit that you open with the Horadric Cube in Harrogath stand together in a group and not on top of each other, also when you open them all from the stash without a step. Each one stands on free ground you can walk to, near you. All other portals stay as they are, also the one to the Secret Cow Level. Multiplayer: the host needs it, then it counts for all.
- **Act IV hall without its roof** (option of the data mod in D2RMM, on at first) - takes the roof off the hall with the stash, and the wall over its pillars, so you see who stands there, also from outside. All else in the town stays as it is. Only looks: you walk the same ways as before.
- **Act IV Pillars** (module Act IV Pillars, on at first) - the pillars in the hall with the stash, and those on the way down to Halbu, are always see-through. In the normal game they are that only while you stand behind them. Only looks, only on this PC. One function wrap, byte-checked ([HOOK_INVENTORY.md](HOOK_INVENTORY.md)).
- **Secret Cow Level Waypoint** (module Secret Cow Level, on at first) - a real waypoint stands on a stone plate in the Secret Cow Level, and the portal comes out right there. Careful, it is at the gate of the Cow King's camp. Click it once per difficulty; from then on the row "The Secret Cow Level" (a setting swaps the name to "A Non-existent Level", in orange) at the bottom of Act I in the Waypoint window brings you there (grey = not found yet, blue = you are there). You open the portal of the Horadric Cube as before. **You need no new portal for the next run: more than comfort, it makes the game easier.**
  Two switches: the option "Secret Cow Level Waypoint" of the data mod in D2RMM (then Install Mods) and the module in Options > Extensions. The row also needs the option "Waypoint window"; it is not in the windows for a controller.
  The data mod gives the Secret Cow Level the free waypoint number 39 in `levels.txt`, sets `WarpDist` there and `Scan` for the camp in `lvlprest.txt`, and adds the plate to your own `bivouac.json`; the save keeps its size and loads without this mod. When the Secret Cow Level was there before you switched the module on, the waypoint stands beside the portal, without a plate, until the next game. Multiplayer: the host needs it, guests see and can click the waypoint (the plate only with the option in their own game), the row is only for the host. Console `skcow`.
- **Difficulty Buttons** (module Difficulty Buttons; the hotkeys are on at first, the buttons off) - three buttons at the character screen, Normal, Nightmare and Hell: one click starts the chosen character in that difficulty, without the question which one. A difficulty the character has not opened yet is grey. They stand above Play, or in a row at the bottom (setting "Place of the buttons"). The hotkeys Ctrl+1, Ctrl+2 and Ctrl+3 do the same; other keys: Options > Controls > Skorbis. They count only at the character screen, and not while a window is open or you type. Play itself works as before, and so do all checks of the game: D2RLoader's warning about a character of other mods still comes and waits for your answer. Buttons and hotkeys can be switched off one by one. With a controller there are no buttons. The buttons need the data mod, the hotkeys do not. No hook, one function of the game is called, byte-checked ([HOOK_INVENTORY.md](HOOK_INVENTORY.md)). Console `skqol difficulty`.
- **Skip videos: story** (option of the data mod in D2RMM, off at first) - leaves out the films of the story: the opening, between the acts and at the end. The story itself goes on, the credits stay. The films then do not play from the Cinematics menu either, also not with "View Legacy Cinematics".

**Stash, cube, belt and items**

- **Stash Upgrade** (module Stash Upgrade, on at first) - on a stack in the stash tabs Socketables and Materials: **Shift + right click = one step up** by the recipe of the Horadric Cube ("3 Tal -> 1 Ral"; a recipe that wants a gem takes it from the stash too), with the switch "Alt + right click: one step back down" (off at first) **Alt + right click = one step back down**, which gives back exactly what the step up takes. Runes, gems and rejuvenation potions. A Horadric Cube has to lie in the inventory or the stash. One click = one step, all or nothing: with too few items or a full stack nothing changes, and a line at the stack says so. The tooltip of a stack names the clicks it has ("Shift + Right Click to Upgrade", "Alt + Right Click to Downgrade"). The recipes come from the cube table the game has loaded, so the ones of another mod count too; only simple ones are used (some of the same, with a gem for a rune, make one of the next). **Up costs the same as in the cube, but a step down does not exist in the game: more than comfort.** Works with Stash Anywhere. Mouse only. Single player and the host of a TCP/IP game; a guest gets a line, nothing happens. No hook. Idea: d2rl-rune-gem-quick-upgrade by MadMike, our own code.
- **Cube Tools** (module Cube Tools, on at first) - three switches. "Into the closed cube": Ctrl + Shift + left click on an item in the inventory, and it goes into the Horadric Cube there (the tooltip names the click; with the stash, a vendor, a trade or the cube open the click is the game's own, Ctrl + left click drops as always). Or hold a key of your own (none at first: Options > Controls > Skorbis) and click an item in the inventory, your own stash or the shared stash. Not for worn items. "Empty the cube": Shift + right click on the cube in your inventory or own stash, and everything inside goes into the inventory; what does not fit stays in the cube. The tooltip of the cube has the line "Shift + Right Click to Empty", and a short text says what was moved. "Inventory full: pick up into the cube" (on at first): with the inventory window closed and the cube in your inventory, an item the inventory has no room for goes into the cube, not quest items, potions or scrolls. **You carry more items that way: more than comfort.** A cube in the stash counts for the two clicks while the stash is open. Single player and the host of a TCP/IP game only. Every item moves in one step of D2RLoader, all or nothing. A unique charm you can carry only once (Gheed's Fortune, Annihilus, Hellfire Torch, the Crafted Sunder charms) is never moved while you carry another one: the game would delete it at the next load. No hook. Console `skcube` counts your items. Ideas: cube-quick-move by RuffnecKk, cube-empty and cube-overflow by Wild Healer, our own code.
- **Chests without Keys** (module Chests without Keys, off at first) - a locked chest opens without a key, and your keys stay in their stack. The chest gives what it gives with a key. Doors and quests are as before. It makes the game a little easier. Multiplayer: the host needs it, then it counts for all.
- **Potion Pickup** (module Potion Pickup, on at first) - potions on the ground near you go into the belt by themselves. Each one goes to a column that has potions of the same kind (healing, mana, rejuvenation) and is not full; an empty column stays empty, also one you emptied by hand, so put one potion into it to start it. Rejuvenation potions go into the inventory when the belt has no place for them ("Rejuvenation also into the inventory", on at first). A switch for each of the 12 potions: Greater and Super Healing, Greater and Super Mana and both Rejuvenation potions are on at first. "Range in yards": 3 (as far as a click reaches) to 10, never through a wall. No place = the potion stays where it is. It leaves alone what your Loot Filter hides and what you dropped yourself, and it waits while the stash, the cube, a vendor, a trade, a talk or the pause menu is open. The game's option for picking up gold does not matter. **More than comfort: it makes the game easier.** Single player and the host of a TCP/IP game only; a guest picks up as always. Works with and without Belt Refill. No hook. Idea: potion-auto-pickup by RuffnecKk, our own code.
- **Lock** (module Lock, off at first) - a button in the inventory or on the stash with four modes: open, worn gear, charms, both. A locked item can not be taken off, moved, swapped, dropped, sold, traded, given to a mercenary or get something into a socket. Click = next mode, Shift + click = open. Every character keeps his own mode. In the trade window a worn item can be picked up, but a locked one is never offered. Switching weapons, identifying, repairing and picking up your corpse still work. With a controller use the two keys "Lock: next" and "Lock: open" (Options > Controls > Skorbis, none at first). Works as a guest too. No hook. Console `sklock`.
- **Iron Golem** (module Iron Golem, on at first, needs the [Skorbis Safeguards Bundle](../safeguards-bundle) 0.4.0 or newer) - the item an Iron Golem was made of goes
  into the vault when the golem is gone: killed, unsummoned, another golem in its place, or you died. Save and Exit keeps the golem as always. Only the switch is in this
  bundle, the vault does the work. No hook.

**Deposit** - everything the stash's Gems, Runes and Materials tabs take (Socketables and Materials with the Skorbis UI Bundle) goes from your inventory into the stash at once, in one action:
runes, gems, keys, essences, tokens, organs, Worldstone Shards, and also **rejuvenation potions** (the game counts them as
Materials; two settings leave them out, potions in the belt always stay). By hand it works while the stash is open, in two ways:

- **The deposit button** (switch: Options > Extensions > Deposit > "Deposit button"). With the Skorbis UI Bundle it stands on the stash, in slot 4 (right, outer); without it in the inventory, left of the gold box. In the inventory: stash
  closed = muted, "Open your stash to deposit", a click does nothing; stash open = the chest is open too, "Deposit stash stackables", a click deposits. You can move it to
  another slot on the stash or in the inventory, or hide it (the slots on the stash need the option "Stash 16x12"; without it pick a slot of the inventory): Options > Extensions > Inventory Buttons and Stash Buttons (the tab comes with the
  Skorbis Safeguards Bundle; without it: `[inventory_slots]` and `[stash_slots]` in `skorbis-ui-bundle.toml`). If those lists say None for
  every slot, pick Deposit there.
- **The hotkey** *Deposit materials*: Options > Controls > Skorbis, default **Shift+D**.

**Auto deposit** (off at first, setting below) does it by itself and says on the screen what went in:

- **Stash open** - as soon as you open the stash. What lies in the Horadric Cube stays there.
- **After pickup** - a rune, gem or material you pick up goes straight into the stash, wherever you are; the stash stays closed. With
  the inventory open the game puts a picked up item on the cursor first: it goes on when you put it down in the inventory. Potions
  that go into the belt stay there. Single player and the host of a TCP/IP game only.

Good to know:
- Things in a Horadric Cube that lies in your inventory are deposited too (setting below). The cube itself stays.
- A full stack (99) takes no more: what does not fit stays where it is.
- Everything moves in one step, all or nothing. As a guest in a TCP/IP game (or if the game refuses the step) the items go one after the other.
- It does nothing while the cursor holds an item, a text box has the keys, or a menu or dialog is open. Closing the stash or
  grabbing an item stops it; what was not moved yet stays in the inventory.

**Identify All** (on at first) - identifies everything in your inventory and in a Horadric Cube that lies there, and in your own stash while you look at it.
Magic, rare, set, unique and crafted items; quest items are left alone. In three ways:

- **The Identify button** (two scrolls) in the inventory, far left. With the Skorbis UI Bundle you can put it into any slot of the inventory or the stash, or
  hide it: Options > Extensions > Inventory Buttons and Stash Buttons. If every slot there says None or another button, pick Identify All.
- **The hotkey** *Identify all items*: Options > Controls > Skorbis, default **Shift+I**. With a controller use this one: it can get a controller button there.
- **Shift + right click** on a Tome of Identify in your inventory. A line in its tooltip says so.

**Identify at pickup** (part of Identify All, every switch **off** at first): magic, rare, set, unique and crafted items each have a switch. They are identified
as soon as they lie in your inventory. With the inventory open the game puts a picked up item on the cursor first: it is identified when you put it down.

- Every item uses one scroll: first from the Tome of Identify in your inventory, then the loose Scrolls of Identify there. An empty tome stays. No scroll left:
  the rest stays unidentified. With too few scrolls the inventory comes first, then the cube, then the stash.
- Items in the shared stash can not be identified there: take them out first.
- Uniques and sets are entered in the Chronicle as with a scroll by hand.
- The answer ("5 items identified, 15 scrolls left in the tome + 2 loose.") stands above the button for 6 seconds, or at the top of the screen when the button is not to be seen.
- Single player and the host of a TCP/IP game only.
- It does nothing while the cursor holds an item, a text box has the keys, or a menu, dialog, vendor or trade window is open. At a vendor it says "Close the vendor first."

**Belt Refill** (**on** at first) - you use a potion from the belt, and the next one of the same kind goes from your inventory into that column, the biggest one
first. After the inventory comes a Horadric Cube that lies there (a setting, on at first; not while the window of the cube is open).

- Healing, mana and rejuvenation potions. The size may differ from what was in the column. Other potions and scrolls are left alone.
- A column fills up to the top once a potion of it was used. When it is empty and you have no more, it waits: the next potion of its kind that gets into your
  inventory goes there. That lasts until you leave the game.
- A column that was always empty stays empty. What you take out of the belt by hand stays out; a column you emptied by hand stays empty.
- With auto deposit "After pickup" the belt comes first: a rejuvenation potion that is missing there does not go into the stash.
- It waits while a trade, a vendor or a talk with somebody is open. The belt window can stay closed. Nothing is written into the chat.
- Single player and the host of a TCP/IP game only.

**Stash Anywhere** (on at first) - opens your stash wherever you are, also in a fight, and closes it again.

- **The hotkey** *Open the stash anywhere*: Options > Controls > Skorbis, default **Shift+X**. With a controller it can get a controller button there.
- **The Stash button** in the inventory, a silver chest before a portal; its lid is open while the stash is open (switch *Stash button in the inventory*). The portal is blue; it takes
  the look of the Chronicle's Town Portal reward while your character has that reward switched on. With the Skorbis UI
  Bundle it stands in slot 4 (right, outer), and you can put it into any slot of the inventory, or nowhere; without it it stands right of the gold: **Options > Extensions > Inventory Buttons**. Mouse and keyboard only.
- It is the game's own stash window: your own stash, the shared pages, Runes, Gems and Materials, gold, and everything the Skorbis bundles add to it (page grid, search,
  buttons, Deposit). Items are saved exactly as with the chest.
- Walking closes it, as at the chest; also dying and another area. An item in your hand stays in your hand. Close the stash with the key or the button and the inventory stays open if it was open before (with the button always); else it closes too.
- Click the real chest while this stash is open: it closes, and your character opens the chest.
- A Horadric Cube that lies in the stash can be opened and used from there, as at the chest.
- **Only the Chronicle tab** (Stash Anywhere, off at first) - the stash of the key or the button then opens on the Chronicle tab of the Skorbis UI Bundle and shows nothing else: the other tabs are grey. Chronicle items go in with Ctrl + Left Click or from the hand (controller: X). Nothing comes out there: "Take it out at your stash chest." Deposit, auto deposit, Stash Upgrade, Cube Tools with the stash and gold do nothing in it; the Vault button works. The stash chest itself always stays complete. It counts from the next time you open the stash. Without the UI Bundle, or with its Chronicle Tab off, the stash does not open and a line says why.
- Not while a vendor, a trade, a talk, a menu or a text box is open.
- Single player and the host of a TCP/IP game only. As a guest it says so and does nothing.

**Charm Inventory** (module Charm Inventory, on at first) - charms in their own window, so the inventory stays free for loot. Our own code after Dimentio's Charm Inventory idea and
feature list, with his permission; no other plugin is needed.

- Only charms fit (small, large, grand, sunder), on an extra page of the character save. At first only the charms in this window work; others get the inactive tint. *Inventory charms count too* makes both work.
- Six sizes: 5x4, 10x4 (at first), 6x6, 10x6, 10x8 and 10x12. The window is 1713 high like the other Skorbis windows and stands beside the game's own inventory too.
- Only one of each unique charm goes in (setting, on): a second Annihilus is refused, its tooltip says "Already one in the Charm Inventory". Spare ones may lie in the inventory or the stash.
- **Open it** with Shift+C ("Open Charm Inventory" in Options > Controls > Skorbis), with the bronze charm button or with the console command `skcharm`; Escape closes it. With the Skorbis UI Bundle the button
  stands in slot 1 under the inventory, and you can pick another slot. Without the UI Bundle it stands in the inventory only while one of the four places there is free (Identify All, Deposit, Stash
  Anywhere, Armory or Lock have them; switch one of these buttons off). The key always works.
- **Move charms:** Ctrl + Left Click between the inventory and the open window; Ctrl + Alt + Left Click from the inventory, the cube, the personal and the shared stash straight in, and back, also with the
  window closed; "Move hovered charm" (no key at first). Tooltips name the click.
- With a controller the charms stand beside the inventory in the tab "Inventory" (*Controller: one Inventory tab*, on at first; `controller_one_tab` under `[charm_inventory]`). Off = a tab "Charm Inventory" of its own
  after the inventory. If the one tab can not be shown, the next start has the tab of its own again; `skcharm state` says why. Shift+C and `skcharm` open the window for mouse and keyboard only, with a controller they
  write a line in the chat. A tab of another mod that stands beside the inventory can be covered by the charms: switch the option off then.
- Settings that need a restart: size, inventory charms count too, inactive charm colour, one Inventory tab. At once: only one of each unique charm, Ctrl + Alt + Left Click, tooltip hints, start items for new characters
  (off; the list is `start_item_list = "cm1,cm2"` in the settings file, each a Magic charm, once per new character).
- With the Skorbis UI Bundle its Mini Views show the page, and its stat book and stat tooltips count the charms that work. The Armory (below) brings the charms of a build back into it.

> **The charms are part of the character save.** Without a plugin that has their page, D2RLoader makes a copy of the save and takes them out. The Skorbis UI Bundle keeps the page while this bundle is not
> there: the charms are safe then, but there is no window. Only without both bundles they are taken out; with the [Skorbis Safeguards Bundle](../safeguards-bundle/README.md#before-you-remove-a-bundle) installed they go into its vault.
>
> - **Make it smaller only when it is empty.** A charm outside the new size = the character does not load ("BadInventory"). Nothing is lost: choose the bigger size again.
> - **From Skorbis Suite 0.1.0** (the Charm Inventory was in the UI Bundle there): its settings come over at the first start, a key of your own does not, it is Shift+C again. Back to 0.1.0 later: set the same
>   size there **first**, else the character does not load until you do. Then new again: the size in this bundle's settings counts.
> - **Extended saves** of D2RLoader know which plugin a page belongs to. There the charms of 0.1.0 are taken out once; D2RLoader keeps a copy of the save. Take the charms out of the Charm Inventory before the update, or put them back by hand.
> - **From Dimentio's Charm Inventory:** back up your saves and untick his plugin in D2RMM. The charms of his page show up here. While his plugin runs, this module is off.

**Carry several unique charms** (option of the data mod, **on** at first) - more than one Annihilus, Hellfire Torch, Gheed's Fortune and
Crafted Sunder charm.

- With the **Charm Inventory** off every one of them counts.
- With it on only one of each counts: the one in that window. Spare ones in the inventory give nothing, and there you can
  carry them even without this option. If you also switch on "Inventory charms count too", the spare ones count as well.

> **Careful - charms can be lost.** Where the game's limit of one applies, the game **deletes** the extra unique charms in your inventory when the
> character loads. With the [Skorbis Safeguards Bundle](../safeguards-bundle/README.md#before-you-remove-a-bundle) installed they go into its
> vault. Without it, put the spare ones in the stash **before** you switch this option off, switch on "Inventory charms count too",
> switch the Charm Inventory off or remove the bundles.

**Waypoint window** (option of the data mod, **on** at first) - the Waypoint window as tall as the windows of the Skorbis UI Bundle, for
all acts (both the tabs of the original four acts and the five of the expansion). The rows are a little taller, and there is room for one more
row at the bottom of each act. A mod above this one in the list that changed the Waypoint window already keeps its window (the D2RMM log says so).

With a controller the deposit button stands beside the gold box of the inventory, and the hotkey can get a controller button in Options > Controls. There the
button stays visible when Deposit is off, it only does nothing.

**Armory** (module Armory, on at first; nothing moves until you save a build and click Equip) - five saved builds per character, after the Armory of Diablo III. *Save* keeps what you
wear (both weapon sets; a red or broken piece too, and it says which one), your charms, your stat points, your skill points and the skills on your mouse buttons and skill keys, under a name and a colour of your own (*Rename*, or a right click on the tab).
*Equip* brings it all back with one click: the saved gear comes out of your stash, the shared pages, the inventory or the cube. The pages Equipment, Inventory, Stats and Skills show the build
and what would change; the page Mercenaries shows who was with you and what they wore. At the bottom of the window stand Vault, Armory and a chest, each where it stands on the stash: they swap the windows, and the chest or the Armory button leads back to the stash (`window_row.h`, service `window-row`; the chest without its items: RuffnecKk's, see CREDITS). Worn gear looks as in the inventory: uniques and set pieces in their colour, runes, gems and jewels in the sockets (always, or only under the pointer: as *Always Show Sockets* of the UI Bundle is set). The window opens with its button (at first in slot 2 of the stash: Options > Extensions > Stash Buttons, Inventory Buttons; without the UI Bundle it stands in the
inventory, while one of Lock, Deposit, Stash Anywhere and Identify All has no button there), the hotkey *Armory* (Options > Controls > Skorbis, no key at first) or `skqol armory open`.

- **Old gear** goes into your inventory. No room there: into your own stash, then onto the shared pages. The chat says what lies where.
- **Everything full?** With the Skorbis Safeguards Bundle the pieces that fit nowhere go into its vault, the biggest first and only as many as must, never a charm. The question says so before you click
  Yes. You can take them out there after you left the game and came back with this character: until then nobody can be sure that your character was saved without them. The vault does not take an item that you or
  another character have twice (copied characters), and a build whose piece lies in the vault shows it as missing. Without that bundle nothing changes, and Equip says that there is no room.
- **Something is missing** (sold, on another character ...): the Equip button gets a red sign, and the question warns you. Say yes, and the rest goes on; that place stays empty.
- **Your stash must be open** when you open the Armory, at the chest or with Stash Anywhere; it counts until you close the window or walk away. Looking, naming and saving work everywhere.
  Stash Anywhere with *only the Chronicle tab* does not count: a line says that you need your stash chest.
  Switch *Equip anywhere in town* (**off** at first): then town is enough.
- **Token of Absolution:** one is used up only when points have to be taken back. It comes from the Materials tab; if there is none, a loose one from the
  shared pages, your stash, the cube or your inventory, in this order. No token = nothing changes. Other gear only, or only free points to spend = no token. The window always asks first and says which one it takes.
  Switch *Other points cost nothing* (**off** at first): never a token.
- **Charms** go back to where they lay when you saved: in the character inventory, and in the Charm Inventory (when that is on). They come from your stash, the shared
  pages, the cube or the other of the two. A charm there that is not in the build goes to your stash, then to the shared pages, never into the inventory; no room = nothing changes. Only
  charms move, no other item. Is its place taken by something else, a charm takes the first free place there. A charm that is not found, finds no place, or of which you already carry
  one that can not be moved away is only a warning.
  *Ignore character inventory* on the page Inventory, for each build: no charm in there is moved, and none goes in. (Old gear still goes there first.) The strength and dexterity your charms give count as they are after the switch.
- Everything is checked before the first item moves: there is room for what you take off, level, strength and dexterity are enough, in the right order. If the
  game refuses something on the way, what is done usually goes back; if something does not, the chat names it and its place.
- Everything moves one after the other: the belt first, then the charms one by one and the gear body place by body place. After each step all your items are looked at. Is one
  missing, Equip stops at once, names it and says where your last good save is (not the vault: it is not in D2RLoader Backups; old
  gear that this Equip had put in there before is named too). It takes no token then and moves nothing more in that game.
- Only in your own game, not during a trade, at a shop, with the cube open or an item on the cursor. Mercenaries keep their gear.
- **Mercenaries** are only to look at: *Save* keeps the name, kind, level and worn gear of up to five, living or dead.
  With other players in the game and a game version this bundle does not know, they are not kept, and the answer says it.
- **Lock:** Equip works with your gear or charms locked too. The lock stays as you set it, so what Equip puts on is locked again. Every other way to move a locked item stays shut.
- Point at a piece or a charm and the game's own tooltip shows its text, with the place it is in below. Perfect Items works there too: its line, the effect around the tooltip and the one on the
  pictures ("Equipped items"). Not there: the lines and keys other plugins add to a tooltip, Ctrl for ranges, Shift to compare. What is missing only has its name.
- *Deposit by itself* waits while the window is open.
- Set bonuses do not count for the check. Another belt: empty the upper rows of the old one first.
- The left and right skill are set too, also when no point changes, if you have learned them. The game keeps them for each weapon set: a build has those of the set you had in the hand
  when you saved it, and Equip gives them to the set you hold then.
- The **skill keys** (F1 ...) come back too, after the gear: a skill you have then goes on its saved key, also one that only your gear gives (Enigma's Teleport) or a tome (Town Portal), and
  a key that was empty gets empty. A skill you do not have then leaves its key as it is. That counts for a skill from the weapon set you do not hold, too (Call to Arms on the other hands):
  equip with that set in your hands. A key for the charges of an item is not saved; it stays while you wear that item, else the skill of the build gets it. The skill buttons of a controller are not part of a build.

**With a controller** View on the open stash leads to the Armory, then to the Vault of the Safeguards Bundle and back to the stash; a row at the top names them. Its key opens it too. LT / RT = build, LB / RB = page. A = Equip (asks), X = Save, Y = Rename or
Delete, right stick pressed = weapon set, next mercenary, *Ignore character inventory* or your points on the page Skills, B or Menu = close. The stash is closed then, so it counts as open while you stand where you had it open last.
X never drops an item while the window is open.

The window needs the option **Armory window** of the data mod (**on** at first). Player help: [Armory](https://github.com/Skorbis/d2rl-skorbis-suite/wiki/QoL-Armory) in the Wiki.

## Install

1. Drag the folder `SkorbisQolBundle` onto D2RMM Custom's **Mods** tab (the plugin is inside), tick it and put it in the suite's order (below).
2. *Install Mods* with the game closed, then start the game through D2RLoader.

**Mod list order** (D2RMM's Mods tab, top to bottom - the same for every Skorbis bundle):
1. **Skorbis Safeguards Bundle**
2. **Skorbis UI Bundle**
3. **Skorbis QoL Bundle**
4. **Skorbis Merc Bundle**
5. Your other mods.
6. **Skorbis Ingame Wiki** - always last, so its pages show your other mods' items, recipes and changes too.

Every bundle works without the others; use the ones you want.

Use only one deposit plugin: RuffnecKk's Automatic Materials Deposit (Bulk Currency Deposit) has the same job and the same hotkey.

## Settings

`skorbis-qol-bundle.toml` in the mod's `d2rloader\config` folder, or Options > Extensions > Skorbis QoL Bundle with the Skorbis Safeguards Bundle.
Changes work at once; the few that need a restart say so. The loader writes the file with every setting, its choices and its default when it is missing;
an older file keeps working, what it does not name has its default. Every module has its section with `enabled`; these are the ones with more than colours and looks:

```toml
[bundle]
enabled = true                     # the whole bundle

[deposit]
enabled = true                     # hotkey + button + auto deposit
auto_deposit = "off"               # "off", "stash_open" or "after_pickup"
include_cube_contents = true       # also what lies in the Horadric Cube (auto deposit never does)
rejuvenation_potions = true        # false = Rejuvenation Potions stay
full_rejuvenation_potions = true   # false = Full Rejuvenation Potions stay
inventory_button = true            # the button; the hotkey works either way

[mass_identify]
enabled = true                     # Identify All: hotkey + button + at pickup
button = true                      # the button; the hotkey works either way
pickup_magic = false               # true = identified at pickup
pickup_rare = false
pickup_set = false
pickup_unique = false
pickup_crafted = false

[belt_refill]
enabled = true                     # Belt Refill
from_cube = true                   # also potions from the Horadric Cube

[stash_anywhere]
enabled = true                     # Stash Anywhere
button = true                      # the button in the inventory, when the data mod has one; the hotkey works either way
chronicle_only = false             # true = only the UI Bundle's Chronicle tab opens, and Chronicle items only go in

[stash_upgrade]
enabled = true                     # Stash Upgrade: Shift + right click on a stack = one step up
down = false                       # true = Alt + right click = one step back down

[item_lock]
enabled = false                    # Lock
button = true                      # the button; the two keys work either way

[start_difficulty]
enabled = true                     # Normal, Nightmare and Hell at the character screen
buttons = false                    # the three buttons; the hotkeys work either way
place = "above_play"               # "above_play" or "bottom_row"
hotkeys = true                     # Ctrl+1, Ctrl+2, Ctrl+3 at first

[town_places]
enabled = true                     # Town Places; counts from the next new game on
act2 = true
act3 = true
act5 = true
log_only = false                   # true = only writes the places into the log, moves nothing

[town_auras]
enabled = true                     # Friendly Auras in Town; needs a restart

[uber_portals]
enabled = true                     # Uber Portals

[act4_pillars]
enabled = true                     # Act IV Pillars

[open_chests]
enabled = false                    # Chests without Keys

[cow_waypoint]
enabled = true                     # Secret Cow Level Waypoint; needs its option in D2RMM too

[shrines]
enabled = true                     # Shrines
at_once = "all"                    # shrines at the same time: "1", "2", "3", "4" or "all"
full_time = true                   # "Curse duration reduced by" does not make them shorter
friends = true                     # for friends near you too
friends_who = "all"                # "players" = the players of your party, "players_mercs" = and their mercenaries, "all" = summons too
longer = true                      # they last longer, "times" says how long
times = "2"                        # "1.5", "2", "3", "4" or "5"

[several_curses]
enabled = true                     # Several Curses
on_monsters = "all"                # curses on one monster: "1", "2", "3", "4" or "all"
on_you = "3"                       # on you, a mercenary or a summon: the same choices

[charm_inventory]
enabled = true                     # Charm Inventory (restart)
size = "default"                   # "half" 5x4, "default" 10x4, "six" 6x6, "10x6", "double" 10x8, "triple" 10x12 (restart)
allow_inventory_charms = false     # true = charms in the inventory work too (restart)
one_of_each_unique = true          # only one of each unique charm goes in
inactive_charm_tint = "yellow"     # "yellow", "red", "green", "blue", "pale_red" or "default" (restart)
ctrl_alt_click = true
tooltip_hints = true
start_items = false                # charms for new characters
start_item_list = ""               # for example "cm1,cm2"

[armory]
enabled = true                     # Armory: saved builds
equip_in_town = false              # true = Equip anywhere in town, false = only from the open stash
free_points = false                # true = other stats or skills use up no Token of Absolution
tree_marks = false                 # page Skills: true = the skill keys and L / R also on the trees, not only in the row below them
mark_color = "60,220,255"          # page Skills: the frame and L / R of the skills on the mouse buttons
```

Skip videos: story, Act IV hall without its roof, the Waypoint window, Carry several unique charms and the coloured pictures are not in this file: they are options of the data mod in D2RMM.

## Console and log

- `sksign`, `sklabel`, `skborder`, `skfxground` - what Map Signs + Monster Dots, Label Signs, Label Borders and Ground Effects see and draw.
- `skqol status` - version, game build, each part on or off with the reason, plugins that do the same job, the last deposit.
  The log starts with the same lines. Please send them with a bug report.
- `skqol check` - what a deposit would move now and how full those stacks are. Moves nothing.
- `skqol deposit` - the deposit itself.
- `skqol identify` - what Identify All would identify now and how many scrolls you have. Changes nothing.
- `skqol identify now` - Identify All itself.
- `skqol belt` - the columns of the belt, what belongs there and what Belt Refill would move now. Moves nothing.
- `skqol stash` - Stash Anywhere: is the window open, does the host take moves here, what would the key do. Changes nothing.
- `skqol stash now` - opens or closes the stash.
- `skqol places` - Town Places: what was moved in the last game. `skqol places log` only looks and writes the places into the log, from the next new game on; the same again changes it back.
- `skqol difficulty` - Difficulty Buttons: the buttons, the keys and what the chosen character has opened.
- `sklock` - Lock: the mode of this character. `sklock next`, `open`, `gear`, `charms` or `all` changes it, `sklock items` lists what counts as worn gear and
  charms, `sklock log` writes every item command into the log.
- `skstates` - the shrines, curses and buffs on you, your friends near you and the three monsters next to you: time left, who made them, their numbers; and what this bundle changed last.
  `skstates watch` writes every new one into the log (at most 300), with what became of it and whether it came from a hit; the same again stops it.
- `skcharm` - opens or closes the Charm Inventory. `skcharm state` says who has its page, its size, which charms work and how many are on it; `skcharm log` writes item clicks into the log.
- `skqol armory show 1` - a saved build, where its items are and what stands in the way. `skqol armory save 1 <name>` saves (and replaces) one,
  `skqol armory wear yes` wears the one shown last, `skqol armory open` opens the window, `skqol armory pad` says what the window for a controller is doing.

## Tools

`tools/gen_armory_art.py` makes the art of the Armory window from the art of the UI Bundle and the game's files. `tools/gen_armory_colours.py` lists which uniques and set pieces the game colours (after a game patch). `tools/draw_armory.py` draws the window without the game: the layout
of the data mod with the plugin's own drawing code (`plugin/tests/armory_draw.cpp`).

`tools/gen_waypoint_art.py <out> <game data/hd>` makes the art of the taller Waypoint window and its rows from the game's own art
(`<out>` = `d2rmm/hd/global/ui/panel/skorbisqol`, needs numpy and Pillow). `waypoint_sidebartop` is the UI Bundle's `stash_sidebartop`
under its own name, so the two data mods never write the same file.

`tools/signs/gen_signs.py` paints the signs (`signs.sprite` + `plugin/src/sign_cells.inc`), `tools/gen_sign_pics.py` lists the game's pictures for the full colour
signs, `tools/gen_item_pictures.py` colours the item pictures.
`tools/gen_charm_art.py <master folder> <Dimentio's art> <out>` makes the windows and the button of the Charm Inventory, built from Dimentio's art with his permission.
`tools/gen_identify_button.py` makes the smaller Identify button for the frames of the button slots.

## Hooks

Nine function wraps through D2RLoader (two for the room of the signs in the labels, one to know where a tooltip stands, one for Remove a Name, and one each for Stash Anywhere, Uber Portals, Chests without Keys, Town Places and Act IV Pillars, only when these are switched on) and a few game functions that are only
called or read, all byte-checked. Deposit and Belt Refill need none of them, Identify All only for the Chronicle and the sound. See [HOOK_INVENTORY.md](HOOK_INVENTORY.md).

## Credits

The Charm Inventory follows Dimentio's Charm Inventory: idea, feature list and art with his permission, the code is our own. Deposit by button or hotkey follows RuffnecKk's Automatic Materials Deposit (MIT); auto deposit is our own. The bronze chest of the Deposit button and the silver one of the Stash button are from his Remote Stash, with his
permission. Identify All follows ideas of RuffnecKk (Mass Identify) and Kain (a choice per quality), with our own code. Belt Refill follows an idea of Unique OC, with our own code. Stash Anywhere follows the way of RuffnecKk's Remote Stash (MIT). The places of Town Places in Acts II and III, the plate of the Secret Cow Level Waypoint and the ideas of the Difficulty Buttons, Skip videos and the Act IV hall without its roof are from yinyin333333's QoL-Map & Waypoint, with our own code and none of its files. Map Signs, Monster Dots and Ground Effects have ideas from TurboHUD, Bonesy and Diablo III. Details: **[CREDITS.md](../../CREDITS.md)** (section "Skorbis QoL Bundle").
