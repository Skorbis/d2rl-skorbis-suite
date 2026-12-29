# Skorbis Merc Bundle

A D2RLoader plugin (`d2rl-skorbis-merc-bundle.dll`) plus a D2RMM data mod ("Skorbis Merc Bundle"), part of the Skorbis D2RLoader Suite.
Overview of all bundles: [FEATURES.md](../../FEATURES.md). To keep its settings after a D2RMM Install, install the
[Skorbis Safeguards Bundle](../safeguards-bundle/README.md) too.

**Needs:** D2R 3.4.95032 and **D2RLoader 1.4.2 or newer**.
Offline play only. The bundle works alone: its data mod makes the mercenary window taller for the new slots. With the
[Skorbis UI Bundle](../ui-bundle/README.md) you also get, in the same window: tooltips on Life, Strength, Dexterity, Damage, Defense and the
resistances, tooltips and levels on the skill icons and the stat book's Mercenary page
on the new slots.

> **Removing the bundle is safe with the [Skorbis Safeguards Bundle](../safeguards-bundle/README.md#before-you-remove-a-bundle) installed** (enter
> the game once with every character first): its own mercenaries become plain ones of the game, gear the game can not keep goes into the vault, and the
> mercenaries on top of the first one wait with their gear in a file beside your save until the bundle is back.
>
> **Without the Safeguards Bundle do this first,** with every character: dismiss or replace all your mercenaries by ones of the normal game. Their gear
> goes into your inventory. Else the game deletes what is in the extra slots and weapons only this bundle allows, and a character with the Act 4
> mercenary, the Rogue with Strafe or the Barbarian who throws can not enter ("bad hireables") until the bundle is back.
>
> Switching single slots or the Act 4 mercenary off is safe, and so is a missing plugin as long as the data mod is installed - with one exception: a **Paladin
> shield on the Act 3 mercenary** needs the plugin. If the plugin does not run (removed, or not ready for a new game version), the game deletes that
> shield when the character loads. Back up your saves before the first install.
>
> **With several mercenaries your save is more than one file.** The `.d2s` keeps the first mercenary only. The others, with all their gear, are in the
> file with the same name that ends in `.d2rlp`, in the same folder. Always copy, restore or rename all files of a character together. An old `.d2s`
> beside a newer `.d2rlp` can lose a piece of gear.

## What you get

**Extra gear slots** for your mercenary, at the same places and with the same boxes as in your own inventory. One option per slot in D2RMM:

| Slot | At first |
|---|---|
| Gloves, belt, boots | on |
| Amulet, right ring, left ring | off |

- All stats of the gear count, as in the other slots. A belt holds no potions.
- By hand or with Ctrl + Click, both ways. As everywhere, a mercenary wears only identified items and needs the level and strength for them.
- The gear is saved with the mercenary, also while he or she is dead.
- With the UI Bundle: its tooltips and stat book cover the new slots too; so do the perfect items marks of the QoL Bundle.

**Gear keeper** - no gear of your mercenary gets lost while the bundle is installed:

- **You switch a slot off** and something is still worn there: it goes into your inventory when you enter the game. No room = your mercenary keeps
  it, the stats still count, and a chat line tells you. Make room and enter the game again.
- **You hire a new mercenary:** all gear of the old one goes into your inventory. What does not fit lies on the ground next to you. The game's
  question before a hire says so: its last line, "Hiring a new one will destroy those items forever.", is another one while the gear keeper is on.

**More weapons** - what each mercenary can hold, on top of what the normal game allows:

| Mercenary | Normal game | New |
|---|---|---|
| Act 1, Rogue | bows, Amazon bows | crossbows |
| Act 2, Desert Mercenary | spears, polearms, javelins | - |
| Act 3, Iron Wolf | swords; shields | tipped maces, Sorceress orbs; Paladin shields |
| Act 5, Barbarian with Frenzy | one-handed swords, one in each hand | one-handed axes, tipped maces, one-handed hammers, in both hands |
| Act 5, Barbarian with Bash | swords | axes, tipped maces, hammers (all one- and two-handed), polearms |
| Act 5, Barbarian who throws (reworked mercenaries; without them he takes what the one with Frenzy does) | - | throwing axes, throwing knives, javelins, in both hands |

- Tipped maces = Mace, Morning Star, Flail and their better versions. Clubs stay out. Throwing weapons are only for the one who throws, and he never runs out of them.
- **Skill bonuses:** the Act 3 mercenary counts as a Sorceress, so "+ to Sorceress skills" on his gear makes his spells stronger. The Act 2 one counts as a Paladin: "+ to Paladin
  skills" makes his aura stronger (Jab is an Amazon skill and stays as it is). The game does the same with Amazon and Barbarian gear in Act 1 and 5.
- The weapon you see in his hand does not change, as in the normal game (the Barbarian with the war cries has Korlic's axe, the one who throws has Madawc's). "(Paladin Only)" and the like stay red in his window, the items work all the same.

**Reworked mercenaries** (on at first, one option in D2RMM for all of them) - on = new skills, and two new types for hire. Off = the skills of the normal game.
It is about skills only: what they may wear, auras at once and keep distance are the same either way.

| Mercenary | What changes |
|---|---|
| Act 1, Rogue | + Pierce level 5 (55 %) from mercenary level 36 |
| Act 2, Desert Mercenary | + Fend: one swing hits up to 4 enemies in his reach |
| Act 3, Iron Wolf fire | Meteor instead of Fire Bolt, + Fire Mastery from level 49 |
| Act 3, Iron Wolf cold | Frozen Orb instead of Ice Blast, + Cold Mastery from level 49 |
| Act 3, Iron Wolf lightning | Nova instead of Charged Bolt, + Lightning Mastery from level 49 |
| Act 5, Barbarian with Bash | a support mercenary: Battle Orders instead of Bash, War Cry instead of Stun, + Whirlwind. He keeps Battle Cry |
| Act 5, Barbarian with Frenzy | + Berserk, now and then: magic damage, for a moment he has no defense |
| **New:** Act 1, Rogue, physical | Magic Arrow, Slow Missiles, from mercenary level 36 Strafe (up to 10 arrows) and Pierce |
| **New:** Act 5, Barbarian who throws | Double Throw, Shout, Throwing Mastery (with its chance to pierce), Increased Speed |
| Act 4 | nothing, he is the same either way |

- Mercenaries you already have get the new skills at the next start of the game, and the old ones again when you switch the option off. They and their gear stay.
- Switched off, the two new types become what they are made from: a Rogue with Fire Arrow and a Barbarian with Frenzy. Switch it on again and they throw and shoot as before.
  **They keep all their gear both ways**, also what they could not put on now: he fights with the javelins as with swords, and he throws the axes of Madawc while he holds swords.
- The one who throws keeps his distance like the mercenaries of Act 1 and 3. His own damage goes into each throw, it grows with his level. Without a throwing weapon in both hands he throws the axes of Madawc, one at a time.
- Strafe without a bow does her own damage only.
- Only for characters of the expansion, not for Classic ones.
- The Act 3 mercenary casts Nova only when an enemy is near enough to be hit, else Lightning.
- The Act 5 ones shout Battle Orders or Shout as soon as he or you have none (not in town, and only near you), and he whirls through the enemies, never far away from you.
- The masteries grow slowly: at mercenary level 79 fire 6, cold 4, lightning 3. "+ skills" on his gear counts for them too.
- The skill levels by mercenary level stand in the Skorbis Ingame Wiki, and on the icons in the mercenary window (UI Bundle).
- Two cells of `skills.txt` change with the option: Fend may be cast by a plugin, and a mercenary does not repeat Battle Orders and Shout while they last. Nothing changes for you as a player.

**Auras at once** (on at first) - the aura of an Act 2 mercenary is on as soon as he is there: in a new game, after a hire or a resurrect, in every area and in town. The normal game starts
it by chance, and only in a fight.

- For all your mercenaries, each with his own aura, at the level the game gives him.
- Once the game starts the same aura itself, only one of the two counts: nothing heals or hits twice.
- When he wears an item with the same aura as his own, the game decides alone as before.
- Own switch: *Merc auras*, works at once. Not together with Kain's Merc Auras or RuffnecKk's Instant Mercenary Auras: they do the same.

**Keep distance** (on at first) - in the normal game a mercenary who fights from afar hardly moves and stands in the middle of the monsters. With this he steps back when one
comes close, stays near you and casts from there.

- For the mercenaries of Act 1, 3 and 4 and the one of Act 5 who throws. The setting *who* can limit it to the one of Act 4.
- Monsters all around him: he can not get out and fights where he stands.
- Own switch, works at once. Only alone in the game, not in a TCP/IP game with more players.

**No Death in Town** (on at first) - a poisoned or burning mercenary who comes to town with you does not die of it there.

- Poison, fire and open wounds still take his life in town, but never the last of it. They run out in their own time, then he recovers.
- For every mercenary: the one of Act 4, the one who throws and all of several mercenaries. In the field he can die of poison as always.
- Own switch, works at once. In a TCP/IP game the host needs it, and it counts for the mercenaries of everybody.

**A mercenary for Act 4** (on at first) - a Necromancer, hired from Tyrael once the quest *The Fallen Angel* is done. Before you hire him: read "Removing the bundle"
at the top. Without the Safeguards Bundle he has to leave before the bundle does.

| Type | Skills |
|---|---|
| Decrepify | Teeth, Bone Spear, Bone Armor, Decrepify |
| Amplify Damage | Teeth, Bone Spear, Bone Armor, Amplify Damage |
| Dim Vision | Teeth, Bone Spear, Bone Armor, Dim Vision |

- He casts Bone Armor again when it is gone. For that one cell of `skills.txt` changes (Bone Armor counts as an armor spell for the game's AI), nothing changes for you as a player.

- He wears a helm, armor and your extra slots. Right hand: wands, daggers, throwing knives and tipped maces (Mace, Morning Star, Flail and their better versions);
  he only casts, the knives are not used up. Left hand: shields and the Necromancer's shrunken heads, no shields of another class.
- He picks Teeth or Bone Spear by the fight: Bone Spear when enough monsters stand in its line or only few are there, Teeth against a wide group.
- Every seller of mercenaries can resurrect him, and Tyrael too. He has his own look, portrait and skill icons.
- Switched off again, Tyrael sells nobody, and a mercenary you already hired stays with you.

**Several mercenaries** (on at first) - up to five at the same time, you choose the maximum. They all follow you, fight, level up and come along to the next act.

- **Hire:** a new mercenary comes on top of the ones you have. When you have as many as you allow, a list asks who leaves for the new one.
- **Portraits:** one per living mercenary, side by side, each with a life bar. The gold name is the one your mercenary window shows. Right click opens the
  window with that one, a potion dropped on a portrait heals that one, and the mouse over it shows type, level and life.
- **Mercenary window:** a bar "Merc 2 / 5 - Name" says which one you see (his number in the list, dead ones count) and how many you may have, also with only one. It switches between them - arrows, mouse wheel, or the list of all that opens when you point at the name (a click keeps it open), free places as "Not hired". Gear goes to
  the one you see. A dead one is shown dark with the title "Mercenary - Dead": you can read the gear, but not change it before you resurrect. Are all of them dead, the key of the mercenary window still opens it (right after you loaded the game the dead ones can not be shown, then a line in the chat says so). The key "Next mercenary" is in Options > Controls > Skorbis, at first Shift+O.
- **Everybody who hires** (Kashya, Greiz, Asheara, Tyrael, Qual-Kehk) has a new menu once you have two:

| Line | What it does |
|---|---|
| Resurrect mercenaries (3): price | brings back everybody who is dead. When the gold runs out, the rest stays dead. Only one dead: that name and price |
| mercenary options > resurrect mercenary | pick one, with the price |
| mercenary options > hire mercenary | the game's hire window |
| mercenary options > dismiss mercenary | pick one, then yes or no. The last one can not be dismissed |

- **Dismiss with a skill:** choose Unsummon as your right skill and right click a mercenary ("Dismiss Name" stands above). The same question comes first; you
  can switch the question off.
- The gear of one who leaves goes into your inventory, what does not fit lies on the ground next to you.
- **XP:** every living mercenary gets what a single one would get. You and the first one get exactly what the normal game gives.
- **With a controller:** "mercenary options" at everybody who hires opens the same lists as menus of the game: resurrect, hire and dismiss, with
  the question before anybody leaves ("No" stands first). The mercenary window has the extra gear slots too, and under the skills "Merc 2 / 5"
  with two arrows to switch. At the maximum "hire mercenary" first asks who leaves.

Offline and alone: in a TCP/IP game with more players a hire replaces as always, and the gear keeper does nothing - take the gear off before you hire.
The bundle is made for the new graphics, the old ones (key G) are not supported.

## Install

1. Drag the folder `SkorbisMercBundle` onto D2RMM Custom's **Mods** tab (the plugin is inside), tick it and put it in the suite's order (below). Pick your slots in
   its settings.
2. *Install Mods* with the game closed, then start the game through D2RLoader.

**Mod list order** (D2RMM's Mods tab, top to bottom - the same for every Skorbis bundle):
1. **Skorbis Safeguards Bundle**
2. **Skorbis UI Bundle**
3. **Skorbis QoL Bundle**
4. **Skorbis Merc Bundle**
5. Your other mods.
6. **Skorbis Ingame Wiki** - always last, so its pages show your other mods' items, recipes and changes too.

Every bundle works without the others; use the ones you want.

Do not use it together with other mods that change the mercenary window or what a mercenary may wear, such as yinyin's MultiMercenary.

## Settings

The slots: D2RMM, *settings* of the data mod. The rest is in `skorbis-merc-bundle.toml` in the mod's `d2rloader\config` folder, or Options > Extensions >
Skorbis Merc Bundle with the Skorbis Safeguards Bundle. Changes there work at once, no restart needed.

```toml
[bundle]
enabled = true              # gear keeper + Tyrael's hire line; the slots and a hired mercenary stay, they are data

[gear_keeper]
enabled = true
return_gear = true          # gear from a slot that is switched off -> inventory
hire_to_inventory = true    # the old mercenary's gear -> inventory, then the ground

[act_4_mercenary]
enabled = true              # false = Tyrael sells nobody

[merc_auras]
enabled = true              # false = the game starts a mercenary's aura by chance

[keep_distance]
enabled = true              # false = the game's way
who = "Act 1, 3 and 4"      # or "Act 4"

[no_death_in_town]
enabled = true              # false = poison can kill him in town

[several_mercenaries]
enabled = true              # false = a hire replaces, as in the normal game
maximum = 5                 # 1 to 5
ask_before_dismiss = true   # false = a mercenary is dismissed without the question
```

## Several mercenaries: where they are saved

| Who | File (folder of your saves) |
|---|---|
| The first one with all gear | `Name.d2s`, by the game itself, as always |
| The others: name, type, experience, dead or alive, all gear with what is in the sockets | `Name.d2rlp`, written by D2RLoader together with the save |

- **Back up all files of the character together, and restore them together.** If the two files do not belong together you get a warning in the chat when
  you enter the game.
  - Newer `.d2s`, older `.d2rlp`: a piece of gear that would be there twice keeps its mercenary waiting in the file, nothing is doubled.
  - Older `.d2s`, newer `.d2rlp`: a piece you moved in between can be in neither of them. Nobody can bring it back.
  - `.d2rlp` missing or damaged: your save loads with the first mercenary, and a warning tells who is missing. Put the file back before you hire.
- **Waiting in the file ("parked"):** a mercenary who can not come into the game stays in the file with all gear. That happens when you switch the module
  off, lower the maximum, or the data mod is missing. They come back by themselves in the next game with room. A chat line tells you who and why.
- Not saved: gear on the ground, and which mercenary was shown.
- **You want to stop using it:** dismiss the others first, their gear goes to your inventory. Or just switch it off: then they wait in the file.
- **You remove the bundle:** the first one stays in your save, so what stands at the top about removing the bundle counts for that one (Act 4 mercenary, extra slots). The others
  wait in the file until the bundle is back.

## Console and log

`skmercb status` - version, game build, which slots are on, the gear keeper, the Act 4 mercenary, several mercenaries, plugins that do not go together with this one, and what
your mercenaries wear. The log starts with the same lines. Please send them with a bug report.

For several mercenaries: `skmercb next` shows the next one, `skmercb dismiss` sends the shown one away **at once, without the question**. If you think a piece of gear is
gone, `skmercb items` and `skmercb store` write all items and the stored mercenaries into the log - send that too. Any other word, like `skmercb help`, lists these commands.

## How it works

The data mod gives the Hireling rows of `inventory.txt` places for the six slots, and lets a mercenary wear those item types (`itemtypes.txt`). These two tables
always know all six, so gear in a slot that is off still loads; the options only decide what the window shows.

What a mercenary may hold is data as well (`itemtypes.txt`, `monstats.txt`), and so is the class he counts as (`hireling.txt`). The game allows one class per mercenary, so
the Paladin shields of the Act 3 one are the plugin's part.

The new skills are rows in `hireling.txt`. Two of them need the plugin, without a hook: the game lets a mercenary strike
one target with Fend, so the plugin lets him strike the next ones through D2RLoader's own cast function, and it swaps a Nova that would reach nobody for Lightning.
Whirlwind for the Act 5 one: the move comes from one of the Ancients (a cell in `monstats.txt` and an entry in his list of moves, made from the game's own files at install). The
game's own choice of it always ends as a normal blow, because he stands next to his target and has no way to spin along. So the plugin starts it, with a point behind the enemies.

The Act 4 mercenary is data too: rows in the mercenary and monster tables, his names, and a look put together from the game's own Necromancer and Iron Wolf files
at install. Those rows are always there, whatever the setting says, so a character who has him loads. The plugin makes Tyrael sell him.

## Hooks

For the Act 4 mercenary the plugin changes one row of the game's NPC table and calls one game function. For the Paladin shields it wraps four game functions. Several mercenaries wrap ten game functions and call more through
D2RLoader, only when you switch them on. Everything is checked first. See [HOOK_INVENTORY.md](HOOK_INVENTORY.md).

## Credits

The Act 4 mercenary follows the design of **yinyin333333**: his four types with their skills and numbers, and his names. The merc gear trick is a community one, shared on the modding forums and Discords. Details: **[CREDITS.md](../../CREDITS.md)** (section "Skorbis Merc Bundle").
