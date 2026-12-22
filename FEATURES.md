# Features

What each bundle of the Skorbis D2RLoader Suite does. Status: **in** = in the current release.
Every bundle works without the others, and all of them need D2R 3.4.95032 and D2RLoader 1.4.2 or newer. Mod list order in D2RMM: see
[README.md](README.md#install).

## Skorbis Safeguards Bundle (`suite/safeguards-bundle`, 0.3.0)

| Feature | Status |
|---|---|
| Vault: items the game can not keep after a mod was removed are saved by themselves (inventory, stash, cube, belt, worn, Charm Inventory, first mercenary, gold); always on | **in** |
| Window "Safeguarded Items": the vault with the items in their old places, real stats in the tooltip, search, a click takes one out (hotkey or `skvault open`) | **in** |
| Stand-in mercenaries: a character with one of the Merc Bundle's own mercenaries keeps loading without that bundle | **in** |
| Plugin Settings Guard (`aaa-plugin-settings-guard.dll`): a copy of every plugin config, put back after a D2RMM Install wiped it (any plugin, Skorbis' or not; loads first) | **in** |
| Extensions tab in Options (bundle + feature switches, settings with search and tree, profiles, orange * when a data mod part is missing) | **in** |
| Extensions tab: a group per Skorbis bundle with its own on/off box, modules and settings (UI Bundle through its settings service; Merc from its toml) | **in** |
| Extensions tab: "Other plugins" - settings pages for every other loaded plugin, built from its toml (+ profiles) | **in** |
| Console command `skext` (tab state, bundles, input, data mod parts) | **in** |

## Skorbis UI Bundle (`suite/ui-bundle`, 0.15.1)

| Feature | Status |
|---|---|
| Windows and grids (D2RMM data mod: taller Character + Mercenary windows, Inventory 10x6, Stash 16x12 + tabs, Cube 6x6) | **in** |
| Advanced Stats window as tall as the Character / Mercenary window (data mod option) | **in** |
| Advanced Stats stat book (pages + sections, All Stats with search, Mercenary, Charm Inventory page; row tooltips: item slots, skills / auras by name, set bonus, base) | **in** |
| Stash Navigation > Shared Page Grid (pages beside the stash, page search by number / note, jump, notes + colours) | **in** |
| Stash Navigation > search (all pages + Socketables / Materials, 3 search places, pop-up, jump + marker effects, dimming) | **in** |
| Belt Notches (potion / scroll marks per belt row on the HUD belt) | **in** |
| Orb Values (life / mana values + percentage in the orbs) | **in** |
| Item Quantity (stack numbers in inventory, stash, cube) | **in** |
| Perfect Items (perfect line, tooltip effect, grid item effect; purple, orange or blue) | **in** |
| Mini Views (belt, inventory + cube, charms at the screen edges) | **in** |
| Inventory Buttons (4 assignable button slots under the inventory grid, open to other plugins; Charm Inventory button in slot 4) | **in** |
| Charm Inventory: charms in their own page and window (6 sizes), only one of each unique charm, Ctrl / Ctrl + Alt moves, hotkeys, tooltip hints; after Dimentio's Charm Inventory idea, with his permission | **in** |
| Stat Tooltips: Character + Mercenary window values and stat tooltips (breakpoints, sources, resistances, Life / Mana / Stamina, Defense, block) | **in** |
| Stat Tooltips: attack Damage / Rating tooltips (both skill blocks) | **in** |
| Stat Tooltips: spell + aura tooltips (base at the skill level, synergies, skill damage, cast speed, cooldown; aura level + what it does; summons) | **in** |
| Status HUD: auras, buffs, shrines, potions + debuffs next to the mana orb (8 x 4 icons, countdowns, the level a buff was cast at, stacks, absorb pools, red curses, gold auras), animation timer, tooltips (level sources, source slot, time left, what it does) | **in** |
| Skill key bar 6 per row (game option "Display Active Skill Bindings", rows going up, clear of the Status HUD) | **in** |
| Monster HUD (based on CelestialRayOne's Monster Display, MIT): frame by monster type, exact life + percent, Level + type, affixes, Aura Enchanted with aura level, resistances your hits meet, immunities; D2RMM option Skorbis / Native | **in** |
| Floating Numbers (based in part on PyreFly's Floating Damage, with his permission): damage over every monster you hit, best hit orange, crits gold, damage taken / life gained on you, DPS counter | **in** |
| Its settings pages in Options > Extensions (comes with the Skorbis Safeguards Bundle; without it: skorbis-ui-bundle.toml) | **in** |
| Console command `skui` (version, switches, reload) | **in** |

## Skorbis QoL Bundle - planned

## Skorbis Merc Bundle (`suite/merc-bundle`, 0.9.0)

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
| Several mercenaries (on at first): up to five at the same time, one portrait each, switch between them in the mercenary window, resurrect / hire / dismiss by name at everybody who hires, dismiss with Unsummon, full XP for every living one, all saved with their gear | **in** |
| Console command `skmercb` (status, what your mercenaries wear) | **in** |

## Skorbis Ingame Wiki (`suite/ingame-wiki`, 0.2.0; data mod only, needs no plugin)

| Feature | Status |
|---|---|
| "Wiki" button in both pause menus (Esc); D2RLoader's "Recreate Game" button stays | **in** |
| In-game Wiki (works alone, no plugin needed): Items, Recipes, Characters + Mercenaries, Affixes, World - 99 pages from the game tables, other mods included | **in** |
