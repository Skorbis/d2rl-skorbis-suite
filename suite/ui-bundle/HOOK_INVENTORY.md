# Hook Inventory — Skorbis UI Bundle

Format: MadMike's HOOK_INVENTORY template (D2RLoader Discord, #plugin-dev, 2026-11-08) - one file per plugin, so plugin
authors can see where their hooks could collide.

## Plugin metadata

| Field | Value |
|---|---|
| Plugin name | Skorbis UI Bundle (`d2rl-skorbis-ui-bundle.dll`) |
| Plugin ID | skorbis-ui-bundle |
| Release version | 0.10.0 |
| Inventory updated | 2026-12-25 |
| Source revision | 0.10.0 |
| D2R build(s) audited | 3.4.95032 (every site below is byte-checked against this build) |
| D2RLoader SDK / Plugin ABI | PluginSDK 0.6.0 (tag v0.6.0) / Plugin ABI 5; tested with D2RLoader 1.4.1-beta and 1.4.2-beta |
| Audit status | Complete for `suite/ui-bundle/plugin/src` |

## Scope and method

Inspected every file in `suite/ui-bundle/plugin/src` (searched for `InstallInlineHook`, `VirtualProtect`, `SetWindowLongPtrW`,
rel32 CALL writes and vtable / import slot writes). Listed: sites where the bundle installs or replaces something in the game
or in Windows. Not listed: D2RLoader SDK services and callbacks (widgets, input, items, combat, overlay, ...), and game
functions that are only CALLED or READ - those are byte-checked too (`*Rva` + expected-bytes constants in
`monster_display.cpp`, `float_native.cpp`, `native_stats.cpp`, `tooltip_box.cpp`,
`statushud/tracker.cpp`).

All addresses are RVAs from the D2R executable's base, in hex. Guard rule for every site: if one expected byte does not
match, that site (and its module part) installs nothing and logs why; the rest of the bundle keeps working. Inline hooks go
through the SDK's `InstallInlineHook`; the vtable, window and import changes are put back when the plugin unloads.

**Functions that are only called** (since 2026-12-24, `game_call.h`): when another plugin hooked one through D2RLoader and its hook can call
the original (the loader's diagnostics: tracked inline hook, call-through yes), we call it as usual and log one line with the plugin's id. A
change the loader does not know, a byte patch or a hook without a way on still switches the module off. Sites we hook ourselves and code we
read addresses or offsets from need the exact bytes, as before.

A site exists only where the loader had no service for it (the "SDK gap" column; details in each source file's head). H-01,
H-03 and H-07 are for D2RLoader 1.4.1 only: on 1.4.2 and newer the bundle uses the SDK service and installs nothing there.

## Hook sites

| Site ID | Type | Target | Address / identifier | Operation | Guard / validation | Source reference | Notes | SDK gap |
|---|---|---|---|---|---|---|---|---|
| H-01 | Inline | Monster panel data builder | RVA 0x0CEA50 | `InstallInlineHook` -> HookedBuilder (remembers the hovered unit, calls the original first) | entry bytes + the module's other witnesses | `monster_display.cpp` - install | Monster HUD, D2RMM option Skorbis only. Only on D2RLoader 1.4.1; 1.4.2+ uses the hover display listener. Based on CelestialRayOne's Monster Display (MIT). | closed in SDK 0.6.0 |
| H-02 | Inline | Monster panel update | RVA 0x1F84E0 | `InstallInlineHook` -> fills the HUD widgets after the stock update | entry bytes + witnesses | `monster_display.cpp` - install | Same module as H-01; off while D2RLoader's own monster HUD is on. | no event after the monster panel update; no widget function for a health bar's value, text width or frame scale |
| H-03 | Inline | Damage apply (combat) | RVA 0x44CE80 | `InstallInlineHook` -> ApplyHook (reads the critical-strike flag, calls the original) | entry bytes + 4 crit witnesses (0x44C030, 0x44C320, 0x44C374, 0x44C3C8) | `float_native.cpp` - ApplyHook | Floating Numbers (crit colour). Only on D2RLoader 1.4.1; 1.4.2+ uses the hit result listener (HitCritical). Mismatch = numbers without the crit colour. | closed in SDK 0.6.0 |
| H-07 | Win32 input / message | Game top window procedure | N/A | `SetWindowLongPtrW(GWLP_WNDPROC)` subclass, one for all modules | the visible top window of the game process; at unload the old procedure goes back only while ours is still the top one | `sk_input.cpp` (shared code) - WindowProc | Mouse, wheel and typed text for the stat book and stash search. Only on D2RLoader 1.4.1; 1.4.2+ uses the input listener and text sessions. | closed in SDK 0.6.0 |
| H-08 | Import slot | `GetCursorPos` in the game image | Dynamic: import slots found by their value at runtime | slot -> FilteredGetCursorPos | value must equal the real `GetCursorPos`; put back on unload | `sk_input.cpp` (shared code) - cursor filter | Stops the game's stash item hover under our search lists and under the Chronicle Tab (one filter for both, `StashSearchCursor`). | no way to block the game's item hover (consuming the mouse moves in the 0.6.0 input listener does not stop it) |
| H-09 | Function wrap | Item widget: draw the item's picture | RVA 0x2A72D0 | SDK `stageFunctionWrap` -> IconHook (calls the original, then the game's socket drawing) | 9 code witnesses (list in the source); one differs = none of H-09 to H-11 | `always_sockets.cpp` - Install | Always Show Sockets, D2RLoader 1.4.2+. Way and addresses from PyreFly's Always Show Sockets. | no event after an item's picture is drawn |
| H-10 | Function wrap | Item widget: draw the item's sockets | RVA 0x2A73C0 | SDK `stageFunctionWrap` -> SocketsHook (leaves out the second drawing on a hovered item) | same as H-09 | `always_sockets.cpp` - Install | Same module. | same as H-09 |
| H-11 | Function wrap | Draw one UI sprite | RVA 0x858510 | SDK `stageFunctionWrap` -> DrawHook: size, place and opacity, only while an item's sockets are drawn; every other sprite goes straight through | same as H-09 | `always_sockets.cpp` - Install | Same module. Called: 0x858990 (load a sprite, 23 bytes checked), 0x846210 (HD switch). | no way to change a sprite while the game draws it |
| H-12 | Function wrap | HUDWarningsPanel: build the map text (area, difficulty, ...) | RVA 0x14751E0 | SDK `stageFunctionWrap` -> BuildTextHook: calls the original, then adds the level behind the area name in the panel's own string (+0x198) | 20 bytes at the start, also at the called functions 0xC7A30 (area name) and 0x1732D0 (append); one differs = not installed | `area_level.cpp` - InstallMap | Area Level, map text only. The entry text and the level itself need no hook. Called: 0x90C70 (terror zone level) | reverted when the plugin unloads |
| H-13 | Function wrap | Automap: what the map shows for a unit (mark, kind of name) | RVA 0xD78F0 | SDK `stageFunctionWrap` -> UnitMarkHook: calls the original, then, only with "NPC names" off, sets the kind of name 4 (someone to talk to) to none | 20 bytes at the start; one differs = not installed | `small_map.cpp` - InstallNames | Automap, names of NPCs only. The marks, the stash and party names stay | reverted when the plugin unloads |
| H-14 | Function wrap | TooltipsPanel::Draw | RVA 0x880550 | SDK `stageFunctionWrap` -> Draw: calls the original, then, only while the pointer is on a plus button of the Character window, reads the box it drew | 20 entry bytes + 3 code witnesses; one differs = not installed | `plus_tips.cpp`, `tooltip_box.h` (shared) | Stat Tooltips: the thin line over the two clicks. Refused = no thin line. The QoL Bundle wraps the same function (its Q-03), the loader calls both. Method found by Wild Healer (Perfect Frame); our own code. | no tooltip rectangle service |

## Known collision overlaps

| Other plugin | Shared target | Relationship | Evidence / notes |
|---|---|---|---|
| D2R Ragdoll Physics Mod 1.1.0 by 4Spartah (`d2r-ragdoll`) | RVA 0x48FE80 (server unit by id): its inline hook through the loader, call-through yes; we only call the function | Both work | In UI 0.15.1 (Skorbis Suite 0.1.0) Monster HUD and Status HUD stayed off then. Seen on a player's PC 2026-12-24 (`d2rl mutations`). Tested in the game with the mod itself (1.1.0, loaded before our plugins) and with a small plugin of our own that hooks the same function. |
| CelestialRayOne's Monster Display, yinyin333333's monster display | RVA 0x0CEA50 (ours only on D2RLoader 1.4.1), 0x1F84E0 | Same inline entries | Their source hooks the same two functions. Only one of them can be installed; our module then logs "a hook was refused". Use one monster HUD. |
| MadMike's Melee Splash 0.3.6 | RVA 0x44CE80 (ExecuteEvents) | Same inline entry, if the addresses still match on 3.4.95032 | Only on D2RLoader 1.4.1 (H-03). His inventory lists the same RVA (audited on an older build). Not tested together. |
| PyreFly's Always Show Sockets | RVA 0x2A73A0, 0x2A73C0, 0x2A76EA, 0x0C71E3 | Same functions | Ours stands down when his DLL is loaded (settings page shows why). Not tested together. |

None else identified in the current inventory; this is not a compatibility guarantee.

## Audit notes

H-06 (vtable entry RVA 0x1D76B00, the tooltip box of Perfect Items) is gone since Skorbis Suite 0.2.0: Perfect Items is in the Skorbis QoL Bundle now, which uses its own
function wrap Q-03.

Rune Upgrades has no hook and no address, but it knows the places in a row of the compiled cube table (`rune_upgrades.cpp`, CubeRow: row of 0x16C bytes,
inputs from 0x14, 10 bytes each, first output at 0x5E). Checked in game build 3.4.95032: input matcher 0x529D50, output parser 0x3E5E60. After a game
patch look there again; a row of another size, or items that do not exist, keep the module quiet.

Floating Numbers sets a clip as large as the screen around its drawing: it calls 0xCEAED0 (the list of things to draw), 0xD03A30 and 0xD03760 (clip on and off).
0xCEAED0 follows the pointer at 0x34F0E50 and the one at +0x1A80 behind it without a check; both are read first (`float_clip.h`, the places come out of the
checked bytes), and while one is null there is no call and no clip.

After a game patch every RVA above (and the called / read addresses in the source) must be checked again; until then the
byte checks keep the changed sites off. Monster HUD and Floating Numbers are based on CelestialRayOne's and PyreFly's work,
see CREDITS.md.

The page of the Charm Inventory (`charm_page.cpp`) is held with SDK services only while the QoL Bundle does not have it: `InventoryService` (custom player page "charms", 10 x 12 cells, an item policy that lets nothing in, the rule which charms work). No hook, no address, no item is moved.
