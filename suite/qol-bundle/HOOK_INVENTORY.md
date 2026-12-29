# Hook Inventory — Skorbis QoL Bundle

Format: MadMike's HOOK_INVENTORY template (D2RLoader Discord, #plugin-dev, 2026-11-08) - one file per plugin, so plugin
authors can see where their hooks could collide.

## Plugin metadata

| Field | Value |
|---|---|
| Plugin name | Skorbis QoL Bundle (`d2rl-skorbis-qol-bundle.dll`) |
| Plugin ID | skorbis-qol-bundle |
| Release version | 0.12.0 |
| Inventory updated | 2026-12-27 |
| Source revision | 0.12.0 |
| D2R build(s) audited | 3.4.95032 |
| D2RLoader SDK / Plugin ABI | PluginSDK 0.6.0 (tag v0.6.0) / Plugin ABI 5; tested with D2RLoader 1.4.2-beta |
| Audit status | Complete for `suite/qol-bundle/plugin/src` |

## Scope and method

Inspected every file in `suite/qol-bundle/plugin/src`. Role: Shared (the deposit "After pickup" runs on the host) with the NativeHooks flag (the
function wraps below). All addresses are RVAs from the D2R executable's base. Guard rule: if one expected byte does not match, that site installs
nothing and logs why; the rest of the bundle keeps working. Wraps go through the SDK's mutation service and are put back at unload.

Deposit uses SDK services only: no hook, no address.

Identify All has no hook. The scrolls and the items go through SDK transactions. The SDK's item edit does not enter an item in the Chronicle, so two functions of the game are called
afterwards (table below). SDK gap: an item edit that identifies like the game does, with the Chronicle; and a published layout for the command 0x26 (UseItem).

Enchant on Everyone uses SDK services only: no hook, no address. It has three combat listeners: skill do (only when the clicked friend has a stronger Enchant it answers
Handled or Skip), skill result, and timed states with the highest priority (it changes only states this plugin applies itself). SDK gap: `UnitInfo.owner` is empty for
mercenaries and Iron Golems, so the owner is read from the event of a state (row 39) that the listener always refuses.

Belt Refill uses SDK services only: no hook, no address. The moves are item transactions (`Place` into a belt slot). If the loader answers Unsupported to that, it sends the game's own
command 0x53 (GridToBelt) with `sendClientCommand`: 21 bytes = opcode, item id, shared stash id or -1, page, cell (y << 16 | x), belt slot. SDK gap: this command has no layout in the SDK.

Stash Anywhere wraps the item and gold commands of the host with `wrapClientCommandSet` (0x13 to 0x2A, 0x45, 0x46, 0x4E, 0x51 to 0x63, priority -100). They pass unchanged; only while the
stash is open away from the chest it answers 0x27 (BankGold) itself, because the game looks for the chest in the middle of that handler (0x4BA580).

Left Button Skills uses SDK services only: no hook, no address. A table edit listener writes `leftskill` = 1 in 109 rows of skills.txt (passives, Telekinesis, Iron Golem,
Consume, Prayer and Sanctuary stay). The game starts an aura only for the right button, so a host frame callback starts the one of the left button with `startAura` and stops it with `stopAura`; an aura tick
listener only looks whether it still pulses, and whether an item gives the same aura (then ours stays off). The same callback looks at the left skill of this PC's player on the
host: one of those skills there = a mark in the character's data (plugin data, key `left_button`). Switched off, only for a character with that mark, such a skill (an old hotkey, the save)
is changed back with `setActiveSkill`. The game's own check refuses the hotkey on the host, so only the client copy may show the skill: a client update callback looks there, and
the host then selects another skill and the right one again, so that the client gets it.

Many Skill Points uses SDK services only: no hook, no address. It wraps the outgoing client command 0x3B (`wrapOutgoingClientCommand`) and, with Ctrl held, writes a
number into bytes 3 and 4 (points minus one). It leaves a command alone that has a number already, so the game's Shift + click and other plugins keep theirs.

`skstates` uses SDK services only: no hook, no address. One listener for timed states with the lowest priority, it changes nothing.

Shrines uses SDK services only: no hook, no address. A listener for timed states changes the time of the ten shrine states on players; a listener for used objects
decides nothing, it only lets the module look at the shrine once more after it started. Friends near you get the same
state with `applyTimedState`; these have the origin Plugin and are never shared again. A listener for the end of a Stamina Shrine that a friend has from us fills his stamina, as the
game does it for its own.

Several Curses uses SDK services only: no hook, no address. A listener for timed states (with the flag to choose the curse that goes, last but one) answers AddSeparate, ReplaceExisting or
Reject for curses AND shrines, so that only one place decides; it also does so for Shrines alone. When more than the limit are left, `endTimedState` ends the oldest. A listener for the item effects 8 and 9
(flee and blind from a hit) notes which state comes from a hit, and skips the effect when an order of a player is on the monster. The state alone could not be refused: the game makes the monster
run also when its state was refused.

Safe after Loading uses SDK services only: no hook, no address. Listeners for hits (Cancel), Crushing Blow (0 damage), life ticks (Skip) and timed states (Reject), all only while
a player is safe; an observer of the client commands to walk, attack, cast, change a skill and use an item or an object, a notice before a level change and one callback per host frame. An input listener (stage Unhandled, lowest priority, takes nothing) and the state of keys, mouse and
controller tell a step of the player from one the game made by itself.

The Armory (`armory*.cpp`, on by default) changes the character through the same kind of services, on the host's game thread: items (item transactions, one for each body place and each charm, with moves to
and from the body and the stash (also to and from the Charm Inventory), and the change of the Materials count for the token), stats (base strength, energy, dexterity, vitality, the free points, and life, mana and
stamina that go with them), combat (skill ranks, selected skills), and it reads skills, data tables and units. It uses the overlay's frame callback as a clock only and keeps
its builds in the character's plugin data. Its window takes an input listener (`sk_input.cpp`, stage First, keyboard + mouse, from the first opening on), a key listener and a text
session while a name is typed. For a controller it registers a second panel with a tab beside the inventory, and takes the place `Pad` in the input listener of `first_clicks.cpp` while that window is open. No hook. Two addresses, both only called (table below): the item writer of `sk_item_bytes.cpp`, to see which picture a ring or an
amulet has, and the game's own function to show a skill key (`armory_keys.cpp`). The skill keys are read by two observers (server command 0x7B, client command 0x48) and a notice of a new host
game, and set with the game's own command 0x48. Its Equip is no command of the player, so the Lock (which stops commands and clicks) does not stop it: wanted.
When everything is full, old gear goes into the vault of the Safeguards Bundle through the service `armory-vault` (`armory_vault.cpp`): that bundle takes the item and puts it back, nothing of it is done here.

What D2RLoader counts for each plugin, everything switched on: input listeners 3 of 4 (`first_clicks.cpp` for the clicks of Stash Upgrade, Cube Tools and the Tome, for the wheel of
Waypoint Wheel and for the controller in the Armory window, `player_input.cpp`, `sk_input.cpp`), world action listeners 2 of 4, host frame callbacks 6 of 8, client update callbacks 7 of 8, observers of client commands 2 of 8, of server commands 1 of 8,
sets of command wrappers: client 2 of 8, outgoing 1 of 8.

## Hook sites

| Site ID | Type | Target | Address / identifier | Operation | Guard / validation | Source reference | Notes | SDK gap |
|---|---|---|---|---|---|---|---|---|
| Q-01 | Function wrap | Measure the label of an item on the ground | RVA 0x1FA9F0 | SDK `stageFunctionWrap` -> MeasureHook: calls the original, then makes the label higher and wider for the sign | 20 entry bytes | `label_signs.cpp` - InstallRoom | Label Signs. Refused = signs as high as the label, half of them outside it. | no way to give a label more room |
| Q-02 | Function wrap | Draw the box of such a label | RVA 0x1FA8E0 | SDK `stageFunctionWrap` -> BoxHook: the box keeps its own height and starts under the middle of the sign; no box with "sign only" | 20 entry bytes | `label_signs.cpp` - InstallRoom | Same transaction as Q-01. | same as Q-01 |
| Q-03 | Function wrap | TooltipsPanel::Draw | RVA 0x880550 | SDK `stageFunctionWrap` -> Wrap: calls the original, then reads the boxes it drew | 20 entry bytes + 3 code witnesses | `tip_box.cpp`, `tooltip_box.h` (shared) | The sign and the border of the label under the mouse; no marks over a tooltip; the effect of Perfect Items around the tooltip, also in the Armory window; the thin line of Many Skill Points. Method found by Wild Healer (Perfect Frame); our own code. | no tooltip rectangle service |
| Q-04 | Function wrap | May this item be personalized? | RVA 0x36B1D0 | SDK `stageFunctionWrap` -> MayName: while the window was opened by our line in Anya's menu, and only on the UI thread, the answer is "has a name"; at any other time it only calls the original | 24 entry bytes + 17 other places (all of Remove a Name, below) | `unpersonalize.cpp` - Wrap | Remove a Name. One difference = no wrap and no line in the menu. | no way to say which items the imbue window takes |
| Q-05 | Function wrap | May an item stand in this place? (inventory change of the host) | RVA 0x474700 | SDK `stageFunctionWrap` -> Place: during a command of the player who opened the stash with Stash Anywhere, a place on page 4 (stash) counts as near the chest (the function's own third argument); all else goes on unchanged | 28 entry bytes + the check of the page and the chest at 0x4747BC (20 bytes) | `stash_anywhere.cpp` | Installed only once Stash Anywhere is switched on. Refused = Stash Anywhere stays off. | no way to use the stash away from the chest |
| Q-06 | Function wrap | The host makes a portal (game, player, room, x, y, destination, out, class, ..) | RVA 0x432CE0 | SDK `stageFunctionWrap` -> MakePortal: only for the red portal (class 60) to the areas 133 to 137, opened in Harrogath: another x and y when the game's place is too near to another portal. The game refuses that place = it is called again with its own values | 48 entry bytes | `uber_portals.cpp` - MakePortal | Uber Portals. Installed when it is switched on for the first time; while it is off, the wrap only calls on. | the place of a portal of the cube can not be chosen and an object can not be moved |
| Q-07 | Function wrap | Take a key for a locked object (game, player); the loader's name is Game::Item::ConsumeObjectKey (Redirected, revision 1) | RVA 0x4712A0 | SDK `stageFunctionWrap` -> TakeKey: only while a player opens a chest (OperateFn 4, known from `registerObjectOperateListener`) it answers 1 and takes no key. Doors (OperateFn 8) go on unchanged | 32 entry bytes, revision 1 of the loader's function | `open_chests.cpp` - TakeKey | Chests without Keys. Installed as Q-06. | the lock of a chest can not be decided |
| Q-08 | Function wrap | The game lays out an area that is one fixed map (bank, level, grid, flags, map, one) | RVA 0x3E0B20 | SDK `stageFunctionWrap` -> LayOut: calls the original first; then only for the towns of Acts 2, 3 and 5 (area 40 / 75 / 109, map 301 / 529 / 863) of the host: new places for two people each and, in Acts 2 and 3, for the entries of arrival and town portal. All or nothing per town, no entry more or less | 48 entry bytes (they hold an address of this build) | `town_places.cpp` - LayOut | Town Places. Installed when it is switched on, or only looks, for the first time; while it is off, the wrap only calls on. | `registerLevelGeneratedListener` tells only the number of the area; no service moves a person of the town or a place to arrive |
| Q-09 | Function wrap | Once per picture: the walls round the player, and which of them hide him | RVA 0x6B5C20 | SDK `stageFunctionWrap` -> Walls: calls the original first; then only in the town of Act IV (area 103) it marks the walls of the pillars as hiding him too, in the game's own list of 20 x 20 tiles. The game's own fade does the rest | 48 entry bytes + 56 at 0x6B5D10 and 96 at 0x6B5D90, which have the offsets in them | `act4_pillars.cpp` - Walls | Act IV Pillars. Installed as Q-06. Reads the room (+0x40 map, +0x74 kind, +0x90 area) and the area's number (+0x1F8). | the scenery can not be reached |

## Called and read without a hook

| What | Address (3.4.95032) | Check | Source |
|---|---|---|---|
| Does the active Loot Filter show this item? (called) | RVA 0x1C1120, filter object 0x2358E20, the item's unit 0x9A5D0 | 22 and 6 entry bytes + the getter at 0x1BF9F7 | `ground_native.cpp` |
| Labels on the screen: place, size, item (read) | RVA 0x29EF670 (mouse), 0x29F26F0 (controller) | the getters at 0x1517917 and 0x1519B67 | `ground_native.cpp` |
| Controller mode? (called) | RVA 0x77E10 | the call at 0x14FE105 | `ground_native.cpp` |
| Is this chest a super chest? (called on the host's game thread) | RVA 0x4903D0, with the host's game 0x405790 and its unit 0x48FE80 | 23 / 25 / 28 entry bytes + the read at 0x4903F1 | `ground_native.cpp` |
| Small or big map? (called) | RVA 0xD3480 | 7 entry bytes | `map_look.cpp` |
| The player's mercenaries: unit id, dead or not, number of the name (layout, only read, on the host inside `withNativePlayer`) | player +0x10 -> +0x98 -> entries of 0x20 bytes per pet type (7 = mercenary) -> chain: flags +0, unit +4, name +0xC, next +0x18. Also the name number at +0x36 of a loaded monstats row | the game's own code that reads the same offsets: 51 bytes at 0x4FF25C, 4 at 0x4FF2AF, 5 at 0x34B261, 10 at 0x34B27A. One difference = the list is not read: alone in the game all mercenaries count, with other players none are kept | `armory_mercs_game.cpp` (SDK gap: the owner and the name of a mercenary) |
| How strong the game draws the map: the map panel (0x846170, vtable 0x1FDC8A8), its opacities and scale, the fade mode 0x2A2CF8C, the setting 0xE04B0 / 0xD2E490 | see left | 13 to 20 entry bytes each | `map_look.cpp` |
| Is a load screen up? (called) | RVA 0x847530 | 8 entry bytes | `game_state.cpp` |
| Map Reveal: load a room of the client's copy and let it go again, draw a room on the map (called) | RVA 0x328680, 0x328780, 0xD6550 | 32 entry bytes each | `map_reveal.cpp` |
| Map Reveal: the layer of the map that is on now (read) | RVA 0x2A2CF68 | the read at 0xD2288 (14 bytes) | `map_reveal.cpp` |
| Stash Anywhere: gold on a shared page away from the chest: the page's unit, is it the player's page, the player's client, send the new gold (called on the host's game thread) | RVA 0x48FE80, 0x4F6130, 0x48FDE0, 0x47DFD0 | 28 / 43 / 23 / 35 entry bytes | `stash_anywhere.cpp` |
| Identify All: enter an identified unique or set item in the Chronicle (called on the host's game thread) | RVA 0x424970 | 26 entry bytes, 21 at 0x4249A8 (its test of the item flag 0x10000000), 13 at 0x4249C6, 12 at 0x4260B0 | `identify_game.cpp` |
| Identify All: the sound of identifying (called on the host's game thread) | RVA 0x491960 | 29 entry bytes, 22 at 0x491990 | same |
| Difficulty Buttons: the record of the chosen character, no parameter (called on the UI thread, only while the character screen is open) | RVA 0x5FF3D0 | all 246 bytes; before the call the plugin checks itself that a character is chosen and that its number is inside the list | `start_difficulty.cpp` |
| Difficulty Buttons: in that record the name (+0x10), the progress (+0x122, bits 0x1F00) and Classic (+0x124); the mode, the choice and the list (read) | RVA 0x32EF888, 0x32EF8C8, 0x32EFA10 | the same 246 bytes, which have the addresses in them | same |
| Remove a Name: open the window as "Personalize" does (called, UI thread) | RVA 0x10DD30 | 28 entry bytes, 26 at 0x10DD5A, 15 at 0x1E3E20 | `unpersonalize.cpp`, places in `unpersonalize_item.cpp` |
| Remove a Name: end the waiting of the window, answer 4 of command 0x58 (called, UI thread) | RVA 0x1E3C00 | 41 entry bytes, the jump at 0x1E3D34, 17 at 0x1E3C46 | same |
| Remove a Name: set a flag of an item, set its name; Armory: take the flag 0x4000 "may not be worn" off a piece before it goes on (called on the host's game thread) | RVA 0x36D8F0, 0x36DFA0 | 28 and 24 entry bytes, 12 at 0x36D96F, 7 at 0x36D98B, 12 at 0x36E010 | same |
| Remove a Name: state of the window, the item in it (read) | RVA 0x2A96964, 0x2A9696C | 15 at 0x1E3990, 12 at 0x1E5B2D and the 17 at 0x1E3C46, which have the addresses in them | same |
| Remove a Name: item data +0x10, in it flags +0x18 and name +0x5F (read) | - | 8 at 0x34A52B, 6 at 0x34B9F6, 7 at 0x36B3AE, 7 at 0x36B3EC and the places in the two setters | same |
| Remove a Name: an item as bytes, to compare before and after; Armory: the picture number of a ring or an amulet (called on the host's game thread) | RVA 0x41FFC0 (0x534EA0 and 0x41F0B0 are checked too, not called). The part of this shared file that makes items and empties the game's list of item numbers (0x422AD3, 0x483C27) is not used here: only the vault of the Safeguards Bundle uses it | 16 entry bytes each | `sk_item_bytes.cpp` |
| Armory: show a skill key on the client (called on the UI thread, after the command 0x48 was sent). The function behind server command 0x7B; it writes one of 16 entries of 0x1C bytes at 0x2A488D0 and sends nothing. The SDK can not send a server command and has no call for the client's skill keys | RVA 0x118A30 | all 261 bytes, which have the address of the entries in them. Different = the host still gets the keys, the game shows them from the next game on | `armory_keys.cpp` |

A check that fails switches off only its part: signs and effects then ignore the Loot Filter, or Label Signs stays off, or super chests show as normal
chests, or the marks are drawn in full strength. When another plugin hooked a called function through D2RLoader and its hook can call the original, we
call it as usual and log one line with the plugin's id (`game_call.h`).

## Known collision overlaps

| Other plugin | Shared target | Relationship | Evidence / notes |
|---|---|---|---|
| Skorbis UI Bundle 0.15.1 (Skorbis Suite 0.1.0) | vtable entry RVA 0x1D76B00 -> 0x880550 | Its Perfect Items hook swaps the vtable entry and calls the function we wrap (Q-03) | Both read only; they work in any load order. Our Perfect Items stays off then. |
| Wild Healer's Perfect Frame | vtable entry RVA 0x1D76B00 -> 0x880550 | It swaps the vtable entry, we wrap the function behind it (Q-03) | Both read only. Not tested together. |
| An old Skorbis UI Bundle with its own Label Signs | RVA 0x1FA9F0, 0x1FA8E0 | It wrapped the same two functions | The marks here stay off then. Its Label Signs can not wrap a second time: its signs are as high as the label. Update it. |
| Wild Healer's Un-Anya-lyse | A line in Anya's menu for the same job | Not known: its code was not read | Use one of the two. Not tested together. |
| D2R Ragdoll Physics Mod by 4Spartah (`d2r-ragdoll`) | RVA 0x48FE80 | Its inline hook through the loader, call-through yes; we only call the function | Both work. |
| RuffnecKk's Automatic Materials Deposit (Bulk Currency Deposit) | Hotkey Shift+D | Same job, same default key | No shared hook. Use one of the two; `skqol status` names it when both are loaded. |
| RuffnecKk's Remote Stash (`ruffneckk-remote-stash`) | RVA 0x474700, commands 0x18 and 0x27 | Same job: it hooks the same check and the gold command | Not tested together. Use one of the two. |
| RuffnecKk's Bulk Skill Point Allocation | The client command 0x3B | Same job. It writes its number before the command reaches our wrapper, then we leave it alone | Read, not tested together. Use one of the two. |

None else identified in the current inventory; this is not a compatibility guarantee.

## Audit notes

Only called, no hook: 0x34B440 (unit -> its room, 32 bytes checked), by the Waypoint Compass. It reads the list of objects of the level from there (places in the game's data: top of
`waypoint_compass.cpp`); a read that fails is caught and the compass stays dim.

Map Reveal uses the same function and reads the rooms of the level (places: top of `map_reveal.cpp`). It loads rooms only when the level data carries the client's mark, a few
milliseconds per update, and lets each go in the same call. The host's copy is never touched. A call that fails switches the module off until Diablo II starts again.
SDK gap: `revealLevelMap` needs every room of the level loaded.

Remove a Name wraps the outgoing client command 0x2E through the SDK. While our window is open the command never leaves, the plugin does its own work on the host's game thread
instead; at any other time it goes on to the game. The item stays the same unit on the cursor. The fields of the command are checked by what they
hold: the kind, the item that is in the window, and on the host Anya and the item on the cursor. The window is closed with the SDK (`closeStockPanel`). SDK gaps: no
service that opens the imbue window for an NPC, none that changes the flags or the name of an item.

After a game patch every RVA above must be checked again; until then the byte checks keep the changed sites off.

Skills in Town uses SDK services only: no hook, no address. A table edit listener writes `InTown` = 1 for seven rows of skills.txt and `Town` = 1 for the missiles of the three shouts.

Buff Refresh uses SDK services only: no hook, no address. Five combat listeners. Skill start: only notes whether an item did the cast by itself. Timed states: changes nothing, after the game has refused a weaker cast `setTimedStateExpiry` moves the end of the better buff. Skill do: answers
Handled for a weaker armor, Fade, Venom and the like, so the better one stays. Missile collision: a missile of a weaker shout passes who has the better one. Skill result: the game has just written the weaker shout into the buff of
the one who shouts; `setTimedStateStat` (or `applyTimedState`) and `setStat` for life, mana and stamina put back what was there. SDK gap: no notice before the game writes a shout into a buff.

Waypoint Wheel uses SDK services only: no hook, no address. The input listener of `first_clicks.cpp` (stage First, mouse buttons + wheel, registered only while one of its modules is on) takes the wheel over the open Waypoint window and selects the
next tab with `setTabSelection`; the loader refuses a tab the game has switched off.

Potion Pickup uses SDK services only: no hook, no address of its own. The host picks up with `pickUpGroundItem` (placement `Place`: an exact belt slot, or the first free inventory cell that `findPlacement` gave). An item change notice (host, PickedUp and Dropped)
only remember which potions a player had: those stay on the ground. Whether the Loot Filter shows a drop is the check of the marks (`ground_native.cpp`).

Quick NPC has no hook and writes nothing. A world action listener takes the click with the key held and starts the same click again with `startWorldAction`. When the menu is open it is read and one of its lines is called, as the menu does on a click. D2R 3.4.95032:

| What | RVA | Check | Use |
|---|---|---|---|
| Close a dialog | 0x1E9390 | 48 entry bytes, exact | not called: its code holds the address of the open dialog (0x2A969B0, read) |
| Click on "Resurrect" | 0x113130 | 60 entry bytes, exact | called when it stands in the open menu; its code holds the addresses of the NPC's menu (0x2A487B0) and of the NPC's unit id (0x2A4875C, behind it "talks to an NPC"), both read |
| Click on "trade" | 0x112F30 | 48 entry bytes | called when it stands in the open menu |
| Click on "identify items" | 0x114000 | 48 entry bytes | the same |
| Click on "go east", "sail east", "travel to Harrogath" | 0x1162F0 | 48 entry bytes | the same, only with one of these three texts |

With the Skorbis Merc Bundle its own line for one dead mercenary is called too. One failed check = the module is off and says why. SDK gap: a plugin can not select a line of an NPC's menu.

Cube Tools uses SDK services only: no hook, no address. `registerListener` (item clicks) takes a click with Ctrl + Shift (inventory, no other window open) or while the player's own key is held; an input listener (stage First, mouse buttons) takes the right button with Shift from down to up
while the pointer is on the cube, which `getUiFocus` tells; the items move with `executeExistingItemTransaction` (Move), one item each. For a full inventory `wrapClientCommandSet` looks at command 0x16 (pick up) on the host and
`pickUpGroundItem` puts the item into the cube; in every other case the command goes on to the game unchanged. The "only one" number of a unique charm (`carry1`) is read from the loaded table with `readColumn`. All of them are registered only while their switch is on.

Perfect items on the ground use SDK services only: no hook, no address. The rolls and the defense are read on the host's game thread (`forEachGroundItem`, `getItemDetails`, `readStat`) and judged with `getItemPreviewTooltip` on the UI thread, one drop at a time.

Loot Filter Marks has no hook and calls nothing new: it asks the Loot Filter check at 0x1C1120 (already in the table above, byte-checked) about one rule at a time, with a filter object of our own that holds a copy of just this rule. The names of the profiles and rules are read from the game's filter object (0x2358E20), nothing is written there. Checks for the places that are read: the code at 0x1BF818, 0x1BF884, 0x1BF905, 0x1BF931, 0x1BF944, 0x1BF99A, 0x1C125F, 0x1C1275, 0x1C1296, 0x1BFF70, 0x1BFFB8, 0x14B09D8 and 0x14B09E1 (`ground_native.cpp`). One of them different = the module is off, everything else works.

Stash Upgrade uses SDK services only: no hook, no address. An input listener (stage First, mouse buttons only, registered only while the module is on) takes Shift + right click and Alt + right click on a stack of the stack tabs; the game does nothing with them there (it asks for Ctrl).
One step is one `executeExistingItemTransaction` on the host's game thread with an `AdvancedStashChange` for each stack; the counts are read before and after. The recipes are read from the loaded table CubeMain; the SDK names only two of its columns, so the size of a row (0x16C), those two places and every item number are checked, and a difference = no recipe is used.

Summons Stay uses SDK services only: no hook, no address. A table edit listener writes `ItemEffect` = 1 for the summon skills of skills.txt that have it empty (the game asks this column only when an item casts a skill). The list is a block of ours in the
character's data file. `castSkill` brings the summons back; for a skeleton `spawnMonster` makes the corpse that the skill uses up. A listener for new monsters only notes whose summon it is.

Secret Cow Level Waypoint has no hook and no patch. The SDK can not make an object and has no call for the contents of a map or the place of a portal, so the host calls the game's own functions, D2R 3.4.95032:

| Called function | RVA | Check | Use |
|---|---|---|---|
| Add an entry to the contents of a room (bank, room, type, class, mode, x, y) | 0x360BF0 | 48 entry bytes | once per Secret Cow Level, when `registerLevelGeneratedListener` says that it is laid out: the waypoint (class 119) at 42 / 4 of the Cow King's camp. The entry comes from the game's own store, the game gives it back with the room |
| Make a unit (type, class, x, y, game, room, flags, mode, 0, 0) | 0x490410 | 48 entry bytes | only when the first way was not possible: the waypoint beside the portal, with the values the game uses for a waypoint of a map |
| Unit -> its room | 0x34B440 | 48 entry bytes | the room for it; its level, copy and size are compared with what the SDK says first |

One value of the game is written: the marks of that one room (room + 0x50) get 0x30000 = has a waypoint, as the game does it for a map file with one. From then on the game makes the object and lets portals and travels come out there. Before that every step is compared with what the SDK says about the player's room; any difference = nothing is written and the second way is taken.
The place of the second way comes from `findFreeTile`. If a call fails, the module stays off until Diablo II starts again; it never tries a second time. The row is a child layout of the Waypoints panel (`isWaypointActive`, `movePlayerToLevel`, `getTabSelection`).
SDK gap: a plugin can not create an object, and the list of the Waypoint window ends at nine places per act.

Uber Portals chooses the place for a portal in the loader's event for the cube (`registerCubeListener`), before the recipe runs, with `findFreeTile` step by step from the player, so he can walk there: first on a grid of 6 steps round the portal next to him, as the game does it with town portals (5 steps, 0x435DD0), else the nearest place with room; the wrap Q-06 only uses it.

Difficulty Buttons has no hook and no patch. The buttons are a panel of its own; a press sends the messages of the game's own Play button and of the buttons in its difficulty window. The one function it calls is in the table above.

Friendly Auras in Town uses SDK services only: no hook, no address. A table edit listener takes the bits 0x2000 (no town rooms) and 0x100 (no units in town) out of `aurafilter` for 14 auras of the Paladin, the Tainted's Resist Fire and the 3 of the Druid's spirits in skills.txt, and sets `InTown` = 1 for those three. A timed state listener refuses the state of these auras in town for 17 kinds of people and animals that have no `npc` flag, and for a mercenary's kind (the Kurast guards are the same row) until the loader has named the player behind him: a yes is kept for the game; asked with `applyTimedState` of an unused state (39) that our listener refuses, as Enchant on Everyone does.

Lock uses SDK services only: no hook, no address. While it is switched on it wraps 25 outgoing client commands (`wrapOutgoingClientCommandSet`, priority 1000: before every other plugin's): 0x19, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x22, 0x28, 0x2B, 0x2C, 0x2E, 0x32, 0x33, 0x4E, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x60, 0x63. A command that names a locked item is stopped (`Rejected`), every other one goes on unchanged. An `ItemInteractionService` listener (inventory and custom pages, priority 1000) consumes the clicks on locked charms that send no such command. A UI state listener writes down the locked items when the trade window opens: an offer (0x2B) or an accept (0x2C) that takes one of them is stopped. The mode of each character is one value in the loader's shared plugin data. Switched off, none of them is registered. The UI Bundle asks through its plugin service "item-lock" before its Chronicle tab moves a charm on the host; the Charm Inventory asks directly.

Stash Anywhere with "Only the Chronicle tab": Q-05 has no new address and no new bytes. While the stash is open that way, during a command of this player a place on page 4 gets the answer 0 (the game's own "no chest near"), also beside a real chest; forced calls (the game puts something back) always go through. It says yes only for the Chronicle tab's own move: command 0x45 with the item and cell the UI Bundle announced, or the UI Bundle's item transaction on that thread. Commands 0x14, 0x27, 0x45, 0x46, 0x55 and 0x63 are refused by the command wrapper before the game sees them; the client then gets its items again (SDK `resendInventory`). SDK `registerObjectOperateListener` sees the real chest (class 0x10B) being used and ends the mode.
The tab itself is the UI Bundle's, asked through its plugin service "chronicle-only" (`chronicle_only_api.h`).

The Charm Inventory uses SDK services only: no hook, no address, no write into the game. The page is a custom player page (`InventoryService`: page "charms", its size, an item policy and the rule which charms work, all set while the plugins load), the windows are registered panels bound to it (`PanelService`), the moves are item transactions on the host's game thread. The save itself is written by D2RLoader. A normal save has one such page: the UI Bundle holds it while this bundle does not, the two ask each other through exports of their DLLs (`charm_page_rule.h`, `charm_page_api.h`).
