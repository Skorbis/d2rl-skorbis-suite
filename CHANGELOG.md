# Changelog

Newest first. One section per release; each line starts with the bundle: `[safeguards]` `[ui]` `[qol]` `[merc]` `[ingame-wiki]` `[tools]`.

## Skorbis Suite 0.2.0 - 2026-12-30

The second test version, with a new bundle: the **QoL Bundle**. Needs D2R 3.4.95032 and D2RLoader 1.4.2 or newer. Offline only.
Tested at 2560x1440 only. Other resolutions may work, but we have not tried them yet. The controller part was never tested with a real controller or a Steam Deck.
Everything the bundles do: [FEATURES.md](FEATURES.md).

### Read this before you update

- **Back up first:** all files of every character, and the shared stash.
- **You come from 0.1.0: delete the three old `d2rl-skorbis-...` entries on D2RMM's Plugins tab first.** Else *Install Mods* stops with a red conflict. From now on it is one folder per bundle, the plugin is inside.
- **Put the new UI Bundle and the QoL Bundle in together.** The Charm Inventory and Perfect Items are in the QoL Bundle now. With the UI Bundle alone your charms are safe in the save and still work, but there is no window for
  them; a line in the chat says so. Only when both bundles are gone are the charms taken out of the save (with the Safeguards Bundle: into the vault). Beside the UI Bundle of 0.1.0 the QoL Bundle keeps its marks and its Charm Inventory off.
- **You have no Safeguards Bundle, and your Charm Inventory is not 10x4? Write the size down first.** The Install can wipe your settings. If a character does not load afterwards ("BadInventory"), choose that size again; nothing is lost.
  The same counts when you go back to 0.1.0: set the same size there first.
- **You use the extended saves of D2RLoader? Take the charms out of the Charm Inventory before you update.** Else they are taken out of the save once; D2RLoader keeps a copy of the save, and you put them back by hand.
- **Most new helpers are on at first, and some make the game easier.** Each says so and has its own switch in Options > Extensions.
- **Multiplayer:** Map Signs for shrines and wells, Skills in Town, Friendly Auras in Town, Left Button Skills and Summons Stay need the same choice on every PC.
- **New default keys:** Shift+C charms, Shift+V Vault, Shift+O next mercenary, Shift+D deposit, Shift+I identify, Shift+X stash, Shift+Tab look of the big map, and Ctrl+1 / 2 / 3 at the character screen for the difficulty.
- **The numbers of the bundles are counted anew,** one step for each major feature. UI 0.10.0 and Merc 0.5.0 look lower than the 0.15.1 and 0.9.0 of Skorbis Suite 0.1.0, but they are the newer ones.

### With a controller (new, tested only with a simulated one)

- `[ui]` The inventory (10x6), the stash (16x12) and the cube (6x6) show all their cells. Before, items in the new cells of the stash could not be seen.
- `[ui]` The Character window shows six more values, the mercenary window the Physical Resistance. Orb values, belt notches, the marks on the experience bar and item quantities are there too.
- `[ui]` Advanced Stats is part of the Character window. The attributes stay on the left, LT / RT turn the pages Stats, Offense, Spells, Defense, Resistances, Skills and Utility, A shows where a value comes from.
- `[ui]` A second look shows all values of the game at once and Advanced Stats as a column on the right. With a weapon in each hand the two values of an attack stand there in two lines. Choose it in Options > Extensions > Advanced Stats > "With a controller". "The game's tab" there = the window without it.
- `[ui]` The stash search on the Personal tab and the page pop-up on the Shared tab, with letters to pick.
- `[ui]` The Monster HUD shows everything it shows with the mouse, and the Mini Views are there too.
- `[merc]` Dismiss, resurrect and hire through "mercenary options", the extra gear slots in the mercenary window, and arrows there to switch between several mercenaries.
- `[qol]` Charm Inventory: the tab "Inventory" shows your charms beside the inventory. You want a tab of their own? Switch off "Controller: one Inventory tab" in Options > Extensions and restart.
- `[qol]` `[safeguards]` A row over the open stash, Stash, Armory and Vault. The View button goes to the next one and back to the stash.
- `[safeguards]` The Vault stands in the game's own frame, like the stash, and a line at the bottom names its buttons.
- `[ui]` While you pick letters for the stash search, the line at the bottom names their buttons.
- `[safeguards]` Options > Extensions and the window "Vault" have a pointer for the left stick.
- `[ingame-wiki]` `[ui]` The Wiki can be read, and its button is in the controller's pause menu too. This part needs the Skorbis UI Bundle.
- `[qol]` `[ui]` `[safeguards]` Tooltips name no mouse clicks. The Vault shows the button that takes a piece out.

### Large Font Mode (at 2560x1440)

- `[ui]` The windows are larger and stand at the screen edges like the game's own, with larger text. The HUD has room for the larger text.
- `[safeguards]` Larger text in the vault window and in Options > Extensions.
- `[qol]` The windows Charm Inventory, Armory and Waypoint are larger, with larger text.
- `[merc]` The Mercenary window and the mercenary lists fit and have larger text, the portrait tooltip too.
- `[ingame-wiki]` Long tab names stay inside their tabs, with a controller too.

### Skorbis Safeguards Bundle 0.4.0

**New**
- `[safeguards]` The Vault button, a plate with a keyhole, opens the window Vault. It stands on the stash, and it can go into the inventory too. Needs the UI Bundle.
- `[safeguards]` Vault window: a new button "Take all out". It takes one item after the other into your inventory, each as safely as a click on it. What finds no room stays in the vault, and the window says how many are left.
- `[safeguards]` New in Options > Extensions: Shared Stash Pages. A slider for D2RLoader's own setting, up to 999 pages in total. It works after a restart, only goes up, and keeps a copy of the loader's settings file.
- `[safeguards]` Options > Extensions: a click on a colour opens a window with a palette and an own colour by sliders or numbers.
- `[safeguards]` The vault takes the item of an Iron Golem, never twice: after a crash or a lost connection it looks at your character's own save first.
- `[safeguards]` The vault takes old gear from the Armory (QoL Bundle) when your inventory, your stash and all shared pages are full. The window shows it at once, and the tooltip says when you can take it out.

**Changed**
- `[safeguards]` The window "Safeguarded Items" and its key are called "Vault" now, like its button.
- `[qol]` `[safeguards]` The windows Armory and Vault have the buttons of the stash at the bottom: Vault, Armory and a chest. The chest leads back to your stash.
- `[safeguards]` New default key: Shift+V opens the window Vault.
- `[safeguards]` You take the Merc Bundle out? A chat line says that your extra mercenaries and their gear are stored and come back with the bundle, and that an Act 4 mercenary is an Iron Wolf until then.
- `[safeguards]` Options > Extensions: a click on a bundle's name in the left list of the settings folds it, like in the overview.
- `[safeguards]` Options > Extensions: when a module is switched on but can not run, the list shows the reason in red, like the module's own page.
- `[safeguards]` Options > Extensions: with fresh settings the profile is called "Default", not "Custom".
- `[safeguards]` Console: `skvault` says "The vault is empty." when nothing is in it.
- `[safeguards]` Vault window: "Required Strength", "Required Dexterity" and "Required Level" are red only when the character you play now has too little.

**Fixed**
- `[safeguards]` The vault could double an item. When you played without the Safeguards Bundle for a while and then with it again, everything you had sold, used or dropped in between came into the vault as "lost". Now it asks you: the window Vault has a tab "Not sure", and for each item you say "I lost it" or "I sold or used it".
- `[safeguards]` When your mercenary was dead and you left the game outside town, the vault's copy did not have his gear.
- `[safeguards]` The vault now also keeps a safety copy of charms that lie on a page of another plugin, for example Dimentio's Charm Inventory. Before, these charms were in no copy.
- `[safeguards]` The vault shows rings, amulets, jewels and charms with their own picture, no longer always the first one.
- `[safeguards]` The vault gives nothing out when you have the same item with you already (copied characters): the game would delete one of the two at the next start.
- `[safeguards]` Options > Extensions: Escape closes the pause menu again after you typed in the search box and closed the options with the X.
- `[safeguards]` Options > Extensions: the list of modules on the left scrolls with the mouse wheel. It ended after 20 rows, so the last modules could only be opened from the overview.
- `[safeguards]` Options > Extensions: a long name no longer runs into its description, and a long reason why a module is off no longer runs over the check box (its own page shows it in full).
- `[safeguards]` Options > Extensions: while you type in the search box, the first click on a check box or on "Settings >" counts. Until now it only ended the typing.
- `[safeguards]` Options > Extensions: a search on a module's page shows the names of the settings whole. When there is no room, the heading in front is cut, not the name.
- `[safeguards]` Options > Extensions: the texts on the pages of the Merc Bundle and of other plugins end before the scroll bar.
- `[ui]` `[safeguards]` Options > Extensions: when a settings file can not be read for a moment, nothing is written into it, so no settings are lost.
- `[ui]` `[safeguards]` A profile saved with an older version no longer leaves new buttons without a place.

### Skorbis UI Bundle 0.10.0

**New**
- `[ui]` Chronicle Tab, on at first. A third stash tab with a place for every unique, set item and runeword of the game's Chronicle, and the number you keep of each. What you do not have is a shape in stone.
- `[ui]` Chronicle Tab: uniques stand by the types of the Ingame Wiki, every set has its own box, runewords show their runes. A filter shows what you have or what is missing, and you can search by name.
- `[ui]` Chronicle Tab: Ctrl + Left Click puts an item from the inventory in, and takes the copy you choose out. Point at a copy to read it.
- `[ui]` Chronicle Tab: the items lie on your normal shared stash pages, filled from the last page backwards. Copies are never merged, and nothing is lost without the bundle.
- `[ui]` Chronicle Tab: it has two switches, the option "Chronicle tab" in D2RMM and Options > Extensions. It works with a controller too.
- `[ui]` Automap. The map key (Tab) goes round: only the map text, a small map in the top right corner, the big map, both at once, no map. Or keep the small map always there. A new game starts with what you had last.
- `[ui]` Automap: the look follows "Minimap Overhaul" by AnwjrzlffjBasco. The small map is wide, with clear lines and a frame. The map text and the warnings stand below it.
- `[ui]` Automap: the big map has a dark ground. Shift+Tab makes it see-through as before; you can also set how dark the ground is.
- `[ui]` Automap: corner, size, shape, zoom, frame, colours, the place of the map text and the names of the people in town are settings.
- `[ui]` Stash Buttons, four places for buttons at the bottom of the stash. You choose what goes where in Options > Extensions, as for the inventory. Needs the option "Stash 16x12", mouse and keyboard only.
- `[ui]` Inventory Buttons and Stash Buttons: a button stands in one place only. Pick it for another slot, also in the other window, and it moves there.
- `[ui]` `[qol]` `[safeguards]` The first places of the buttons. Stash: Vault, Armory, an empty slot, Deposit. Inventory: Charm Inventory, Identify All, an empty slot (Lock while it is on), Stash Anywhere. The Charm Inventory stood in slot 4 before. Slots you picked yourself stay as they are.
- `[ui]` Always Show Sockets, on at first. The sockets of your items stay visible without hovering: empty ones as rings, filled ones with their gem, rune or jewel. In the inventory, the stash, the cube, on worn items, on mercenaries and at vendors. Size, opacity and ring colour are settings.
- `[ui]` Area Level. The monster level stands behind the area name, "Worldstone Keep Level 2 (85)", in the map text and when you enter an area. Terror Zones show their raised level.
- `[ui]` Game Timer. The top right corner shows how long this game is running. Load screens and the Esc menu do not count.
- `[ui]` XP Bar. Marks and a number at every 10 %, and a tooltip with level, percent, what is left, XP per hour and the time to the next level.
- `[ui]` Game Info, off at first. Names before the lines of the map text, like "Area: Blood Moor (36)" and "Clock: 20:35".
- `[ui]` Rune Upgrades, off at first. The tooltip of a rune shows what the Horadric Cube makes of it ("3 Thul Runes + Chipped Topaz = Amn Rune") and, in grey, what makes the rune itself. The recipes come from the game, also the ones of other mods.

**Changed**
- `[ui]` Character window: the two groups of values changed places. The five resistances stand on the right, Movement Speed, Attack Speed, Cast Speed, Hit Recovery and Block Recovery on the left.
- `[ui]` The charms are taken out of the save only when both the QoL Bundle and the UI Bundle are gone. With the Safeguards Bundle they go into the vault then.
- `[ui]` Stat Tooltips: the plus buttons of the Character window name the two clicks of the game: Ctrl + Click = 5 points, Shift + Click = all points.
- `[ui]` Any colour, not only the ones of the palette: Belt Notches, the frames of the Mini Views, every kind of number of Floating Numbers, and the search in the stash and in Advanced Stats.
- `[ui]` Stash: the note of a page is written in the same window, and it can have every colour. Notes from before keep theirs.
- `[ui]` Monster HUD: a colour for each kind of monster. Champions have a blue frame and skull, uniques a gold skull, super uniques a gold frame and an orange skull, bosses a gold frame and the horned skull.
- `[ui]` Floating Numbers: critical hits and Deadly Strike are yellow like in Diablo III, a Crushing Blow has its own number in gold.
- `[ui]` Floating Numbers: critical hits stand out. In "Running total" a crit jumps and turns yellow for a moment, and a new best hit jumps more than before.
- `[ui]` Floating Numbers: "One number per hit" moves like in Diablo III: a big start, a small throw, then it falls and fades early. The setting "Hit time" starts at 0.65 s; a time you set before has to be set again.
- `[ui]` Floating Numbers: hidden small hits are now below 1 % of the monster's life and below 5 % of your best recent hit (both are settings), so your hits on a boss show too. Crits and Crushing Blows always show.
- `[ui]` Floating Numbers: they use the game's font Exocet. Formal, Blizzard and the plain font are settings.
- `[ui]` Floating Numbers: damage is a plain number. + and - stand only at what happens to you.
- `[ui]` Mini Views: shown as tiles the belt has drawn signs of the potions and scrolls, not dots.
- `[ui]` Mini Views: identified Colossal Jewels show their real picture, and an unidentified unique or set item no longer shows its own picture.
- `[ui]` Stash: the mouse wheel over the page bar turns the shared pages.
- `[ui]` Stash: the page pop-up opens when you point at the page bar and goes with the mouse. A click keeps it open.
- `[ui]` Stash Navigation works with up to 999 shared pages. A jump over many pages no longer stops the game for a moment, the scroll bars can be dragged, Shift + mouse wheel goes a page of rows, and notes on pages above 200 stay.
- `[ui]` The stash search needs much less time in a full stash. It says so while it still reads.
- `[ui]` A long page note is shortened on the page bar, so it no longer runs over the arrows.
- `[ui]` The game's clock shows 24 hours at first. The D2RMM option "Clock" also has 12 hours and the game's own format.
- `[ui]` Status HUD: it sits a little higher, clear of the numbers on the XP bar.
- `[ui]` On at first now: the number on worn throwing weapons and quivers (Item Quantity), and the tooltips of the icons beside the mana orb (Status HUD).
- `[ui]` Status HUD: a buff from a mercenary (Battle Orders of the Act 5 one) shows its level and his name.
- `[ui]` Status HUD: with several mercenaries, an aura names the mercenary it comes from. Only one of them was right before, the others counted as a summon.
- `[ui]` Status HUD: Delirium (the bone fetish form of the runeword) shows with its level and time, and has its own icon. Before, nothing showed.
- `[ui]` Status HUD: Spirit of Barbs says "Attacker Takes Damage", not "Damage returned %", and the texts use the same words as the game.
- `[ui]` Status HUD: absorb shields (Cyclone Armor, Bone Armor) show the amount once. Cyclone Armor also had a second line that could be a little too low.
- `[ui]` Stat Tooltips and Advanced Stats: what a shrine gives has the name of the shrine, not "Other effects".
- `[ui]` Inventory Buttons: "Frames around the buttons" puts the frames of the Stash Buttons around the ones under the inventory too. Its own switch, off at first.
- `[ui]` `[safeguards]` `[ingame-wiki]` Texts with a number say "1 point", "1 second", "1 setting" and so on, no longer "1 points".

**Fixed**
- `[ui]` Status HUD: a buff cast again at a lower level shows its new level and time, for every buff.
- `[ui]` Floating Numbers: with the inventory or another window open, your own numbers stand beside your character again and no longer in the middle of the screen.
- `[ui]` Floating Numbers: no damage number lies on the window "Vault" any more.
- `[ui]` Floating Numbers: the DPS counter no longer shows over the main menu.
- `[ui]` Floating Numbers: a hidden error is gone. It made D2RLoader write crash reports although nothing had crashed.
- `[ui]` Monster HUD: when it is off, you see the game's own name and life bar. Before, an empty frame stood on the screen all the time.
- `[ui]` Options > Extensions says why Monster HUD or Status HUD is off, and names the other plugin when there is a clash.
- `[ui]` D2RLoader's log no longer shows the red line "Hook or patch failed: safety-check" for the Monster HUD when all is fine.
- `[ui]` No more warnings in D2RLoader's log when Status HUD or Mini views is off in D2RMM.
- `[ui]` Stash: "Cancel" in the game's gold window works where the page grid lies under it (the click went to the grid).
- `[ui]` With the Shared Page Grid hidden or off, a click between Stash and Inventory reaches the game again (the stash chest, the ground).
- `[ui]` With Stash Navigation or the whole UI Bundle switched off, parts of the search and the colour picker for page notes lay open on the stash.
- `[ui]` `[safeguards]` Item Quantity and the vault no longer look at every item of a full shared stash all the time.
- `[ui]` Options > Extensions: labels and help lines that ran into the sliders or under the scroll bar are shorter.
- `[qol]` `[ui]` When a D2RMM Install takes the settings file away, or a power cut leaves it empty, and the Safeguards Bundle is not there to put it back, all your settings come back from their copy at the next start, not only a few of them.

### Skorbis QoL Bundle 0.12.0 (its first public release)

**New: Charm Inventory, from the UI Bundle**
- `[qol]` Charm Inventory: Shift+C opens it. A key you had chosen before is gone: choose it again under Options > Controls > Skorbis.
- `[qol]` Charm Inventory without the UI Bundle: the key always works. There is a button only while one of the four places under the inventory is free.
- `[qol]` Charm Inventory: Ctrl + Alt + Left Click on a charm that can not be moved now, for example as a guest in a TCP/IP game, does nothing. A line says why.
- `[qol]` Charm Inventory: Ctrl + Alt + Left Click says so when there is no room for the charm. Shift+C no longer puts the window over the list of mercenaries.
- `[qol]` Charm Inventory: with a controller the key no longer puts the window for the mouse on the screen, where B could not close it. A line in the chat says where your charms are.
- `[qol]` Charm Inventory: a broken settings file no longer makes the window smaller. You can only take charms out until you choose the size again.
- `[qol]` Carry several unique charms, an option in D2RMM, on at first. More than one Annihilus, Hellfire Torch, Gheed's Fortune and Crafted Sunder charm in your inventory. Before you switch it off or remove the bundle, put the spare charms into the stash.

**New: Armory**
- `[qol]` Armory, on at first. Save up to 5 builds per character, each with a name and a colour: worn gear, charms, stat points, skill points, the skills on the mouse buttons and the skill keys. Switch to one of them with one click from your open stash. Nothing moves until you save a build and click Equip.
- `[qol]` Armory: its pages show gear, mercenaries, inventory, stats and skills of a build, and what would change. Point at an item to read it.
- `[qol]` Armory: old gear goes into your inventory, then your stash, and the chat says where it is. When everything is full, it goes into the vault of the Safeguards Bundle. Take it out there after you left the game and came back with this character.
- `[qol]` Armory: charms go back to their saved places in the inventory and the Charm Inventory, the others go to the stash. A check box leaves the ones in the inventory alone.
- `[qol]` Armory: a missing piece only warns, its place stays empty.
- `[qol]` Armory: it uses one Token of Absolution only when points have to be taken back, and it asks first. A setting makes every change free.
- `[qol]` Armory: the page Mercenaries shows who was with you and what they wore. Only to look at, Equip never touches them.
- `[qol]` Armory: its button stands on the stash, and you can give it a key.

**New: map and drops**
- `[qol]` Map Signs, on at first. Round signs on the small and the big map for good drops: uniques, sets, runes from Ist up, shards, keys, organs, essences and statues. A sign stays until the item is picked up.
- `[qol]` Map Signs: chests, super chests (the ones at fixed places with the better drops), shrines, wells and other things to open are on the map too, until they are used. A symbol on every shrine shows its type. In multiplayer every PC needs the same choice for shrines and wells.
- `[qol]` Map Signs: kinds, size, look and how near you must be ("How far") are settings.
- `[qol]` Monster Dots, on at first. Dots on the map for monsters near you: white for normal monsters, small gold for minions, blue for champions, gold for uniques, orange for super uniques, and a horned skull for bosses.
- `[qol]` Ground Effects, on at first. Good drops light up on the ground: an orange pillar of light for high runes, a ring of fire for middle runes, sparkles for low ones, a gold pillar for uniques and a green one for set items. Each has its own switch, the pillars have any colour.
- `[qol]` Label Signs, on at first. A round sign before the name of an item on the ground, for runes, gems, potions, scrolls, keys, uniques, sets and more. Potions, scrolls, keys, arrows and gold show only the sign at first.
- `[qol]` A drop that your Loot Filter hides gets no sign and no effect.
- `[qol]` Waypoint Compass, on at first. A small compass beside the small map points to the nearest waypoint of the area. Size, place, only with the map or always, and its name beside it are settings. Based on Waypoint Compass by adhdandy.
- `[qol]` Map Reveal, on at first. Explore a set share of an area (85 % at first) and the rest of its map appears by itself. 0 % = the whole area as soon as you enter it. A switch, on at first, also shows the chests, shrines, wells and other things that stand at fixed places.
- `[qol]` Map Tips, on at first. The tooltip of a normal key shows the area you are in and where its next way or goal lies ("Coming in, go left to Level 2."), for 76 areas of Acts 1 to 5. You can write your own tips in a text file, an update never changes them. Idea: PyreFly's Map Assistance.
- `[qol]` Label Borders, off at first. A border around the names of good drops: a thin line, a line that glows, or a line with a dark colour behind the name. Uniques, sets, high runes, other runes, rare, magic and crafted items each have a switch and a colour.
- `[qol]` Label Borders: perfect items and drops for a ticked Loot Filter rule always have a border, in the colours you chose for them.
- `[qol]` Loot Filter Marks. A tick box "Light pillar + map sign" in the window of every rule of the game's Loot Filter. Drops that meet a ticked rule get a light blue pillar and a light blue pentagram on the map. Pillar, map sign or both, and the colour, are settings.
- `[qol]` Coloured pictures. The Colossal Jewels, the three keys, the Worldstone Shards and the statues have their own colours. Four options in D2RMM, on at first.

**New: Perfect Items, from the UI Bundle**
- `[qol]` Perfect Items is in the QoL Bundle now (it was in the UI Bundle). It looks and works the same, and its settings come over by themselves at the first start. The UI Bundle alone has it no more.
- `[qol]` Perfect items stand out on the ground, **also before you identify them**. A unique, a set item or a runeword with every roll at its best gets a purple pillar of light, a unique or set item also a purple circle around its sign on the map. The defense counts too when it can roll. As a guest you see it only after you identified the item.
- `[qol]` Perfect Items: any colour. The effects have it exactly, the "Perfect" line has the nearest colour the game's text can have.
- `[qol]` Perfect Items: worn perfect items have the effect too (on at first now).
- `[qol]` Perfect Items: uniques that can have a different number of sockets, like Crown of Ages, are marked when every roll is at its best.
- `[qol]` Perfect Items: items whose four resists or four attributes can roll (Skin of the Vipermagi, Annihilus) get their "Perfect" line now.
- `[qol]` Perfect Items: a stat that only grows with your level is no roll any more. An item with nothing else on it no longer counts as perfect, and a perfect item with such a stat counts at every level.
- `[qol]` Perfect Items: a worn set piece is only "Perfect" when its own rolls are. The bonus of the set, and jewels or runes in its sockets, no longer count as its rolls.
- `[qol]` Perfect Items: from the second game on without a restart, a few pieces could show "Perfect" although they are not, or miss it. Now every game starts afresh.
- `[qol]` Perfect Items: a stash page that you open with an item in your hand gets its marks as soon as the hand is empty. Before, it had none until the next game.
- `[qol]` Perfect Items: a guest in a TCP/IP game sees the marks as fast as the host, now for runewords too.
- `[qol]` Perfect Items: the frames no longer shine through the open rows of the belt, the question of a smith, the gold window and other boxes of the game.

**New: stash, cube and belt**
- `[qol]` Deposit, on at first. The Deposit button on the stash or Shift+D puts every rune, gem and material from your inventory and the Horadric Cube there into the stash at once, rejuvenation potions too. The way is RuffnecKk's.
- `[qol]` Deposit by itself: when you open the stash, or right after picking up. Off at first.
- `[qol]` Deposit with a controller: the button in the inventory says "Open your stash first." while the stash is closed.
- `[qol]` Stash Anywhere, on at first. Shift+X or a button in the inventory opens your stash wherever you are, also in a fight, and closes it again. It is the game's own window with every page, the gold and the buttons. In your own game, not as a guest.
- `[qol]` Stash Anywhere: with the switch "Only the Chronicle tab" (off at first) it shows only the Chronicle tab of the UI Bundle. Items go in there, you take them out at your stash chest.
- `[qol]` Stash Upgrade, on at first. On a stack of runes, gems or rejuvenation potions in the stash, Shift + right click makes one step up by the recipe of the Horadric Cube (3 Tal = 1 Ral). You need a Horadric Cube in the inventory or the stash. The tooltip names the click.
- `[qol]` Stash Upgrade: Alt + right click = one step back down, with a switch of its own, off at first. The game has no step down, so it makes the game easier.
- `[qol]` Identify All, on at first. A button or Shift+I identifies everything in your inventory and your cube at once, and in your own stash while you look at it. Shift + right click on your Tome of Identify does the same.
- `[qol]` Identify All: every item uses one scroll, first from your Tome of Identify, then the loose ones. Uniques and sets come into the Chronicle as with a scroll by hand.
- `[qol]` Identify at pickup (off at first): choose magic, rare, set, unique or crafted, and these items are identified when you pick them up, with one scroll each.
- `[qol]` Cube Tools, on at first. The Horadric Cube without opening it: Ctrl + Shift + left click on an item in the inventory, and it goes into the cube. Shift + right click on the cube, and everything inside goes into the inventory. The tooltips name both clicks.
- `[qol]` Cube Tools: a key of your own + click works too, there also with items in the stash.
- `[qol]` Cube Tools: when the inventory is full, an item you pick up goes into the cube (own switch, on at first). It makes the game easier: you carry more.
- `[qol]` Belt Refill, on at first. When you use a potion from the belt, the next one of the same kind goes from your inventory into that column, the biggest one first, then from your Horadric Cube. Healing, mana and rejuvenation potions; what you take out of the belt by hand stays out.
- `[qol]` Potion Pickup, on at first. Potions near you go into the belt by themselves, to a column with the same kind; rejuvenation potions into the inventory too when the belt is full. A switch for each of the 12 potions, and the range. What your Loot Filter hides and what you drop yourself stays on the ground. More than comfort: it makes the game easier.
- `[qol]` Lock, off at first. A button in the inventory or on the stash locks your worn gear, your charms or both. A locked item can not be taken off, moved, swapped, dropped, sold, traded or given to a mercenary, and nothing goes into its sockets.
- `[qol]` Lock: each click goes one step on (open, worn gear, charms, both), Shift + click opens the lock at once. Every character keeps his own lock. Two keys do the same, also for a controller.
- `[qol]` Chests without Keys, off at first. Locked chests open without a key and use up none. They give what they give with a key. In multiplayer the host needs it.

**New: skills and fights**
- `[qol]` Enchant on Everyone, on at first. One cast of Enchant goes on you, your mercenaries, your summons and your party, 20 yards around you, for the mana of one cast. A stronger Enchant stays. Idea by Wild Healer.
- `[qol]` Buff Refresh, on at first. Your own buff cast again at a lower level keeps the better one and gives it its full time again. It makes prebuffing stronger: more than comfort.
- `[qol]` Left Button Skills, on at first, needs a restart. Spells, curses, summons and auras that the game lets only the right mouse button have can go on the left one too. An aura there runs beside the one on the right button, which makes the game a lot easier. In multiplayer every PC needs the same choice.
- `[qol]` Skills in Town, on at first, needs a restart. Shout, Battle Orders, Battle Command, Teleport, Thunder Storm, Hurricane and Armageddon can be cast in town. Yes, Teleport works in town. In multiplayer every PC needs the same choice.
- `[qol]` Friendly Auras in Town, on at first, needs a restart. Your auras, those of your party, mercenaries and summons reach your friends in town too, as outside town. So the Meditation of a mercenary's Insight fills your mana there. In multiplayer every PC needs the same choice.
- `[qol]` Summons Stay, on at first, needs a restart. Leave a game, and your summons are beside you again in the next one, at the level your skill has then: skeletons, mages, golems, Valkyrie, wolves, bear, ravens, vines, spirits, shadows and the demons a Warlock summons. No corpses and no mana are needed, so it makes the game easier. Not: revived monsters, traps, Hydras and Decoy.
- `[qol]` Summons Stay in multiplayer: only for the one who hosts, and every PC needs the same choice.
- `[qol]` Several Curses, on at first. More than one curse at the same time, with two limits, each 1, 2, 3, 4 or all. One too many and the oldest goes.
- `[qol]` Several Curses on a monster (all at first): it makes the game easier. On you, a mercenary or a summon (3 at first): it makes the game harder.
- `[qol]` Several Curses: "Hit Blinds Target" and "Hit Causes Monster to Flee" push no curse out and give way to your own.
- `[qol]` Shrines, on at first. Different shrines at the same time, 1, 2, 3, 4 or all (all at first). It makes the game easier.
- `[qol]` Shrines: they last twice as long (1.5 to 5 times). It makes the game easier. Idea from a plugin of r3ni.
- `[qol]` Shrines: "Curse duration reduced by" (Fade, Cleansing, some items) does not make them shorter any more.
- `[qol]` Shrines: the ones you use also work for your party, your mercenaries and your summons near you, 20 yards around you. You choose who. It makes the game easier.
- `[qol]` Shrines and Several Curses: a curse does not end a shrine and a shrine does not end a curse.
- `[qol]` Safe after Loading, on at first. After a loading screen you take no damage and no curses until you move, attack, cast or use something, 60 seconds at most. It makes the game easier. Idea by Wild Healer.
- `[qol]` Many Skill Points, on at first. Ctrl + click on a skill in the skill tree spends 5 points at once, 2 to 20 by a setting. The tooltip of the skill names this click and the game's own Shift + click = all points. The way is RuffnecKk's.
- `[qol]` Iron Golem, on at first, needs the Safeguards Bundle. The item you made your Iron Golem of is not lost any more. When the golem dies, you die, you unsummon it or make a new one, the item goes into the vault. Save and Exit keeps the golem as always.

**New: towns and waypoints**
- `[qol]` Quick NPC, on at first. Ctrl + click on an NPC (or Shift, Alt) walks there and takes the line of the menu by itself: a dead mercenary comes back, Cain identifies, travel to the next act, trade. A switch for each.
- `[qol]` Remove a Name, on at first. Anya has one more line that takes the name of a player off an item. Free, as often as you like, and the reward of her quest is not used up. The item stays the same in everything else.
- `[qol]` Waypoint Wheel, on at first. The mouse wheel over the open Waypoint window changes the act: down = the next one, up = the one before.
- `[qol]` A Waypoint window as tall as the windows of the UI Bundle, for all acts. An option in D2RMM, on at first.
- `[qol]` Town Places, on at first. Greiz, Drognan, Asheara and Alkor stand nearer to the town portal, the waypoint or the way out, and in Acts 2 and 3 you arrive there too; in Act 5 Qual-Kehk stands beside the waypoint and Cain up at Malah. One switch per act. Counts from the next new game on. In multiplayer the host needs it.
- `[qol]` Uber Portals, on at first. The portals to the Pandemonium areas, to Uber Tristram and to the Colossal Summit stand together in a group in Harrogath, not on top of each other, also when you open them all from the stash without a step. In multiplayer the host needs it.
- `[qol]` Act IV Pillars, on at first. The pillars in the hall and those on the way down to Halbu are always see-through, not only while you stand behind them. Only looks.
- `[qol]` Act IV hall without its roof, an option in D2RMM, on at first. The roof over the hall with the stash and the wall over its pillars are gone, so you see who stands there. Only looks.
- `[qol]` Secret Cow Level Waypoint, on at first. A real waypoint on a stone plate at the gate of the Cow King's camp, and the portal comes out right there. Click it once per difficulty, then the row "The Secret Cow Level" in Act I of the Waypoint window brings you there without a new portal. It makes the game easier.
- `[qol]` Secret Cow Level Waypoint: it has two switches, the option in D2RMM and Options > Extensions. A setting changes the name of the row to "A Non-existent Level".
- `[qol]` Difficulty Buttons. At the character screen Ctrl+1, Ctrl+2 and Ctrl+3 start the chosen character in Normal, Nightmare or Hell (on at first). Three buttons do the same with a click (off at first). A difficulty the character has not opened yet is grey.
- `[qol]` Skip videos: story, an option in D2RMM, off at first. It leaves out the films of the story (the opening, between the acts, the ends), also with "View Legacy Cinematics". The story itself and the credits stay as they are.

**Also**
- `[qol]` The short answers of Deposit, Stash Anywhere, the Lock and the cube stand at the top of the screen, where the game shows the name of an area.
- `[qol]` Console `skstates`: the shrines, curses and buffs on you, on your friends near you and on the monsters next to you, with the time left and who made them.

### Skorbis Merc Bundle 0.5.0

**New**
- `[merc]` No Death in Town, on at first. Poison or fire from the field does not kill a mercenary who stands in town, it just runs out.
- `[merc]` New default key: Shift+O shows the next mercenary. Your own keys stay (Options > Controls > Skorbis).

**Changed**
- `[merc]` Mercenary window: the list opens when you point at the name and goes with the mouse. A click keeps it open.
- `[merc]` Several mercenaries: when all of them are dead, the key of the mercenary window opens it all the same, so you can look at their gear.
- `[merc]` Mercenary window: the ground of the gear places is as dark as in the inventory.
- `[merc]` Gear keeper: the question before you hire a new mercenary no longer says that the items of the old one are destroyed. It says where they go. With the Gear keeper off it is the game's own text.
- `[merc]` Several mercenaries: the chat line about parked mercenaries names the box that is really off: the bundle's or that of Several mercenaries, and says "1 piece".
- `[merc]` Console: `skmercb` with a word it does not know lists its commands.

**Fixed**
- `[merc]` Several mercenaries: the game no longer crashes when the window of a dead mercenary is open and the mouse is on an item in the inventory. The item is compared with the gear of the one you see.
- `[merc]` Auras: a mercenary's aura could stay on beside the new one when his level or gear changed at the wrong moment.
- `[merc]` The Mercenary window shows Physical Resistance also without the Skorbis UI Bundle.
- `[ui]` `[merc]` `[safeguards]` Work together with plugins that hook the same game functions, like the D2R Ragdoll Physics Mod: before, Monster HUD, Status HUD and several mercenaries stayed off with it.

## Skorbis Suite 0.1.0 - 2026-12-22

The first release: an early test version. Back up all files of your characters before you install it. Needs D2R 3.4.95032 and D2RLoader 1.4.2 or newer.
Everything the bundles do: [FEATURES.md](FEATURES.md).

**Skorbis Safeguards Bundle 0.3.0**
- `[safeguards]` The vault: remove any other Skorbis bundle and keep playing. Items the game can not keep are saved by themselves, and you take them out in the window "Safeguarded Items".
- `[safeguards]` Stand-in mercenaries: a character with one of the Merc Bundle's own mercenaries still loads after you removed that bundle.
- `[safeguards]` Plugin Settings Guard: the settings of all your plugins come back after a D2RMM Install.
- `[safeguards]` Options > Extensions: the settings of every plugin in the game, with search and profiles.

**Skorbis UI Bundle 0.15.1**
- `[ui]` Bigger grids: Inventory 10x6, Stash 16x12, Horadric Cube 6x6, and taller Character, Mercenary and Advanced Stats windows.
- `[ui]` Stash Navigation: all shared pages in one grid with notes and colours, and a search through the whole stash.
- `[ui]` Charm Inventory: charms in their own window, six sizes.
- `[ui]` Stat Tooltips and the stat book: where every number comes from, breakpoints, damage of attacks and spells, all stats with search.
- `[ui]` Status HUD: auras, buffs, shrines, potions and debuffs as icons, with the time left and the level they were cast at.
- `[ui]` Monster HUD, Floating Numbers, Orb Values, Belt Notches, Item Quantity, Mini Views, Inventory Buttons, a skill key bar with 6 per row.
- `[ui]` Perfect Items: uniques, sets and runewords with perfect rolls stand out.

**Skorbis Merc Bundle 0.9.0**
- `[merc]` Up to five mercenaries at the same time, each with a portrait, gear and full experience.
- `[merc]` A mercenary for Act 4: a Necromancer, hired from Tyrael.
- `[merc]` More gear slots (gloves, belt, boots, amulet, two rings) and more weapon types.
- `[merc]` Reworked mercenaries with new skills and two new types: a Rogue with Strafe and a Barbarian who throws.
- `[merc]` No gear lost when you hire a new one, auras on at once, and those who fight from afar keep their distance.

**Skorbis Ingame Wiki 0.2.0**
- `[ingame-wiki]` A Wiki button in the pause menu with 99 pages: items, recipes, characters, mercenaries, affixes and the world, made from your own game tables, other mods included.
