# Hook Inventory — Skorbis Safeguards Bundle

Format: MadMike's HOOK_INVENTORY template (D2RLoader Discord, #plugin-dev, 2026-11-08) - one file per plugin, so plugin
authors can see where their hooks could collide.

## Plugin metadata

| Field | Value |
|---|---|
| Plugin name | Plugin Settings Guard (`aaa-plugin-settings-guard.dll`) and Skorbis Safeguards Bundle (`d2rl-skorbis-safeguards-bundle.dll`, Options > Extensions + the vault) |
| Plugin ID | aaa-plugin-settings-guard, skorbis-safeguards-bundle |
| Release version | 0.3.0 |
| Inventory updated | 2026-12-22 |
| Source revision | 0.3.0 |
| D2R build(s) audited | 3.4.95032 |
| D2RLoader SDK / Plugin ABI | PluginSDK 0.6.0 (tag v0.6.0) / Plugin ABI 5; Options > Extensions and the vault need D2RLoader 1.4.2 (SDK input listener + text session); the guard also runs on 1.4.1-beta |
| Audit status | Complete for `suite/safeguards-bundle/plugin/src` |

## Scope and method

Inspected every file in `suite/safeguards-bundle/plugin/src`. Neither plugin changes anything in the game's code. The
vault calls three game functions (V-01 to V-03).
- `aaa-plugin-settings-guard.dll` uses no SDK service: at load it copies config files between `d2rloader\config` and
  `Saved Games\Diablo II Resurrected\mods\<mod>\Skorbis\config-copies` (role: Client).
- `d2rl-skorbis-safeguards-bundle.dll` (role: Client), Options > Extensions: SDK services only: widgets, threads, the UI message listener, the overlay
  frame callback (a poll clock), the input listener + text session (stage First; consumes mouse / keys only while its Options page
  is open), a key listener (blocks hotkeys while one of its boxes is typed in), plugin communication (acquires the Skorbis UI
  Bundle's service `extensions-settings`) and the plugin config calls. It reads the other plugins' `PluginInfo` through their
  exported `D2RLoaderGetPluginInfo` (module walk) and writes their tomls one line at a time on Apply. No window-procedure
  subclass: on loaders without the input listener (1.4.1) the page shows one line instead.
- The vault in the same DLL uses these SDK services: plugin data (a copy of the items in the character's data, the vault in the shared data),
  lifecycle (game started, player loaded / joined / leaving), threads (also every host frame, priority -100), units, inventory and items (lists, places, name
  and tooltip of an item, `executeExistingItemTransaction` Place, `resendInventory`), stats (gold), chat lines, a console command (`skvault`), panels
  (its own panel), overlay (a poll clock), input (an action without a default key), plugin communication (acquires the Skorbis Merc Bundle's service
  `mercenaries`: which mercenaries are extra ones).

## Hook sites

| Site ID | Type | Target | Address / identifier | Operation | Guard / validation | Source reference | Notes | SDK gap |
|---|---|---|---|---|---|---|---|---|
| V-01 | Call (no hook) | Write a unit's items in save format | RVA 0x534EA0 | only its bytes are checked, together with V-02 and V-03 (shared code with the Merc Bundle, which calls it) | first 16 bytes; one wrong byte in V-01 to V-03 = the vault stays off | `sk_item_bytes.cpp` - WriteUnitItems | - | no service writes or reads an item in save format |
| V-02 | Call (no hook) | Read a list of items onto a unit | RVA 0x41F0B0 | taking an item out: a list with this one item, its place set to a free inventory cell first | as V-01, before every item | `sk_item_bytes.cpp` - ReadUnitItems | The game deletes an item whose place is taken, so the free cell is checked before and the item after | same |
| V-03 | Call (no hook) | Write one item in save format | RVA 0x41FFC0 | the copy when the character leaves, the look at the start, the check after taking one out | as V-01 | `sk_item_bytes.cpp` - WriteOneItem | Game thread, inside the SDK's native-unit callback | same |

## Known collision overlaps

| Other plugin | Shared target | Relationship | Evidence / notes |
|---|---|---|---|
| Any plugin that restores its own config after a D2RMM Install | its file in `d2rloader\config` | Both write the file when it is missing | Only a MISSING file is put back; a file that is there is never touched. |

None else identified in the current inventory; this is not a compatibility guarantee.
