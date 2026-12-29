# Hook Inventory — Skorbis Safeguards Bundle

Format: MadMike's HOOK_INVENTORY template (D2RLoader Discord, #plugin-dev, 2026-11-08) - one file per plugin, so plugin
authors can see where their hooks could collide.

## Plugin metadata

| Field | Value |
|---|---|
| Plugin name | Plugin Settings Guard (`aaa-plugin-settings-guard.dll`) and Skorbis Safeguards Bundle (`d2rl-skorbis-safeguards-bundle.dll`, Options > Extensions + the vault) |
| Plugin ID | aaa-plugin-settings-guard, skorbis-safeguards-bundle |
| Release version | 0.4.0 |
| Inventory updated | 2026-12-22 |
| Source revision | 0.4.0 |
| D2R build(s) audited | 3.4.95032 |
| D2RLoader SDK / Plugin ABI | PluginSDK 0.6.0 (tag v0.6.0) / Plugin ABI 5; Options > Extensions and the vault need D2RLoader 1.4.2 (SDK input listener + text session); the guard also runs on 1.4.1-beta |
| Audit status | Complete for `suite/safeguards-bundle/plugin/src` |

## Scope and method

Inspected every file in `suite/safeguards-bundle/plugin/src`. Neither plugin changes anything in the game's code. The
vault calls four game functions (V-01 to V-04).
- `aaa-plugin-settings-guard.dll` uses no SDK service: at load it copies config files between `d2rloader\config` and
  `Saved Games\Diablo II Resurrected\mods\<mod>\Skorbis\config-copies` (role: Client).
- `d2rl-skorbis-safeguards-bundle.dll` (role: Client), Options > Extensions: SDK services only: widgets, threads, the UI message listener, the overlay
  frame callback (a poll clock), the input listener + text session (stage First; consumes mouse / keys only while its Options page
  is open), a key listener (blocks hotkeys while one of its boxes is typed in), plugin communication (acquires the Skorbis UI
  Bundle's service `extensions-settings`) and the plugin config calls. It reads the other plugins' `PluginInfo` through their
  exported `D2RLoaderGetPluginInfo` (module walk) and writes their tomls one line at a time on Apply. No window-procedure
  subclass: on loaders without the input listener (1.4.1) the page shows one line instead.
- Shared Stash Pages in the same DLL changes one number (`add_shared_tabs`) in D2RLoader's own settings file `d2rloader\config\d2rloader.toml`, after a copy of it. No call into the game.
- The vault in the same DLL uses these SDK services: plugin data (a copy of the items in the character's data, the vault in the shared data),
  lifecycle (game started, player loaded / joined / leaving), threads (also every host frame, priority -100), units, inventory and items (lists, places, name
  and tooltip of an item, `executeExistingItemTransaction` Place, `resendInventory`), stats (gold), chat lines, a console command (`skvault`), panels
  (its own panel, the Vault button as a child layout of the stash and of the inventory, a UI state listener), overlay (a poll clock, the answer at the Vault button), input (an action without a default key), plugin communication (acquires the Skorbis Merc Bundle's service
  `mercenaries`: which mercenaries are extra ones, and the Skorbis QoL Bundle's services `iron-golem`: the switch, and `armory-vault`: where it offers to take worn gear,
  and the Skorbis UI Bundle's service `inventory-slots`: the slot of the Vault button).

## Hook sites

| Site ID | Type | Target | Address / identifier | Operation | Guard / validation | Source reference | Notes | SDK gap |
|---|---|---|---|---|---|---|---|---|
| V-01 | Call (no hook) | Write a unit's items in save format | RVA 0x534EA0 | only its bytes are checked, together with V-02 and V-03 (shared code with the Merc Bundle, which calls it) | first 16 bytes; one wrong byte in V-01 to V-03 = the vault stays off | `sk_item_bytes.cpp` - WriteUnitItems | - | no service writes or reads an item in save format |
| V-02 | Call (no hook) | Read a list of items onto a unit | RVA 0x41F0B0 | taking an item out: a list with this one item, its place set to a free inventory cell first. An Equip of the Armory that is taken back (`vault_armory.cpp`): the same with the item's own bytes, so onto its place on the player's body | as V-01, before every item | `sk_item_bytes.cpp` - MakeUnitItems, ReadUnitItems; `vault.cpp` - MakeOne | The game deletes an item whose place is taken, so the free cell (or the free place on the body) is checked before and the item after | same |
| V-03 | Call (no hook) | Write one item in save format | RVA 0x41FFC0 | the copy when the character leaves, the look at the start, the check after taking one out | as V-01 | `sk_item_bytes.cpp` - WriteOneItem | Game thread, inside the SDK's native-unit callback | same |
| V-04 | Call (no hook) | Which golem is this player's | RVA 0x4FF1A0 | the first pet of a type (3 = golem), a dying one too; asked every host frame while the Iron Golem switch of the QoL Bundle is on | first 32 bytes; a wrong one = only the Iron Golem part stays off | `vault_rescue.cpp` - GolemOf | The game's save code asks the same before it writes the golem | `UnitInfo::owner` is empty for a golem |
| V-05 | **Write** (8 bytes, no hook) | The count of the game's list of item numbers | game object +0x1AA70 = 0 (the list: pointer +0x1AA68, count +0x1AA70, room +0x1AA78, 16 bytes for each number) | right before V-02, and only there. The reader puts the number of every item it makes on that list, runes in sockets too, and deletes an item whose number is on it. Without this an item could come out of the vault only once in a game. The game itself sets the count to 0 right before and right after it loads a character with his shared stash, so the list protects one load and nothing later. In its place the vault looks for itself before it takes an item out: is one like it with the character, on his mercenaries, on his corpse or in his Iron Golem, it stays | the exact 11 bytes at RVA 0x422AD3, where the game reads the list's place (a hook there is a no), and the list itself: count not above its room and below a million, first and last number readable. Asked before every item. Anything else = nothing is written, Equip puts nothing into the vault, and what was made in this game is not made a second time. RVA 0x483C27 (7 bytes, the game's own "count = 0") is looked at for the log only: D2RLoader replaces that function | `sk_item_bytes.cpp` - LookAtList, MakeUnitItems | Host's game thread. One line in the log at the start of each game says if it can be done. After every making the sockets are counted: fewer than stored = destroyed again, it stays in the vault | no service makes an item from its bytes |

**Functions that are only called** (since 2026-12-24, `game_call.h`): when another plugin hooked one through D2RLoader and its hook can call
the original (the loader's diagnostics: tracked inline hook, call-through yes), we call it as usual and log one line with the plugin's id. A
change the loader does not know, a byte patch or a hook without a way on still switches the module off. Sites we hook ourselves and code we
read addresses or offsets from need the exact bytes, as before.

## Known collision overlaps

| Other plugin | Shared target | Relationship | Evidence / notes |
|---|---|---|---|
| Any plugin that restores its own config after a D2RMM Install | its file in `d2rloader\config` | Both write the file when it is missing | Only a MISSING file is put back; a file that is there is never touched. |

None else identified in the current inventory; this is not a compatibility guarantee.
