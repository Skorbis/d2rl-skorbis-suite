# Hook Inventory — Skorbis UI Bundle

Format: MadMike's HOOK_INVENTORY template (D2RLoader Discord, #plugin-dev, 2026-11-08) - one file per plugin, so plugin
authors can see where their hooks could collide.

## Plugin metadata

| Field | Value |
|---|---|
| Plugin name | Skorbis UI Bundle (`d2rl-skorbis-ui-bundle.dll`) |
| Plugin ID | skorbis-ui-bundle |
| Release version | 0.15.1 |
| Inventory updated | 2026-12-22 |
| Source revision | 0.15.1 |
| D2R build(s) audited | 3.4.95032 (every site below is byte-checked against this build) |
| D2RLoader SDK / Plugin ABI | PluginSDK 0.6.0 (tag v0.6.0) / Plugin ABI 5; tested with D2RLoader 1.4.1-beta and 1.4.2-beta |
| Audit status | Complete for `suite/ui-bundle/plugin/src` |

## Scope and method

Inspected every file in `suite/ui-bundle/plugin/src` (searched for `InstallInlineHook`, `VirtualProtect`, `SetWindowLongPtrW`,
rel32 CALL writes and vtable / import slot writes). Listed: sites where the bundle installs or replaces something in the game
or in Windows. Not listed: D2RLoader SDK services and callbacks (widgets, input, items, combat, overlay, ...), and game
functions that are only CALLED or READ - those are byte-checked too (`*Rva` + expected-bytes constants in
`monster_display.cpp`, `float_native.cpp`, `native_stats.cpp`, `tooltip_box.cpp`, `charm_drop_line.cpp`,
`statushud/tracker.cpp`).

All addresses are RVAs from the D2R executable's base, in hex. Guard rule for every site: if one expected byte does not
match, that site (and its module part) installs nothing and logs why; the rest of the bundle keeps working. Inline hooks go
through the SDK's `InstallInlineHook`; the CALL, vtable, window and import changes are put back when the plugin unloads.

A site exists only where the loader had no service for it (the "SDK gap" column; details in each source file's head). H-01,
H-03, H-04, H-05 and H-07 are for D2RLoader 1.4.1 only: on 1.4.2 and newer the bundle uses the SDK service and installs nothing there.

## Hook sites

| Site ID | Type | Target | Address / identifier | Operation | Guard / validation | Source reference | Notes | SDK gap |
|---|---|---|---|---|---|---|---|---|
| H-01 | Inline | Monster panel data builder | RVA 0x0CEA50 | `InstallInlineHook` -> HookedBuilder (remembers the hovered unit, calls the original first) | entry bytes + the module's other witnesses | `monster_display.cpp` - install | Monster HUD, D2RMM option Skorbis only. Only on D2RLoader 1.4.1; 1.4.2+ uses the hover display listener. Based on CelestialRayOne's Monster Display (MIT). | closed in SDK 0.6.0 |
| H-02 | Inline | Monster panel update | RVA 0x1F84E0 | `InstallInlineHook` -> fills the HUD widgets after the stock update | entry bytes + witnesses | `monster_display.cpp` - install | Same module as H-01; off while D2RLoader's own monster HUD is on. | no event after the monster panel update; no widget function for a health bar's value, text width or frame scale |
| H-03 | Inline | Damage apply (combat) | RVA 0x44CE80 | `InstallInlineHook` -> ApplyHook (reads the critical-strike flag, calls the original) | entry bytes + 4 crit witnesses (0x44C030, 0x44C320, 0x44C374, 0x44C3C8) | `float_native.cpp` - ApplyHook | Floating Numbers (crit colour). Only on D2RLoader 1.4.1; 1.4.2+ uses the hit result listener (HitCritical). Mismatch = numbers without the crit colour. | closed in SDK 0.6.0 |
| H-04 | CALL | Tooltip footer builder A | RVA 0x2C3E40 (calls 0x2C4E00) | rel32 CALL -> stub near the game -> hook, which calls the original builder | 3 witnesses per site | `charm_drop_line.cpp` - Sites | Charm Inventory: "Move" instead of "Drop" while our window is open. Only on D2RLoader 1.4.1; 1.4.2+ uses the item tooltip edit listener (ActionFooter). | closed in SDK 0.6.0 |
| H-05 | CALL | Tooltip footer builder B | RVA 0x226B22 (calls 0x2276C0) | same as H-04 | 3 witnesses | `charm_drop_line.cpp` - Sites | Same as H-04. | same as H-04 |
| H-06 | vtable | TooltipsPanel::Draw | RVA 0x1D76B00 (entry -> 0x880550) | entry swapped for a hook that calls the original, then reads the drawn tooltip box | 4 code witnesses; entry must point at the stock Draw, else the other plugin's hook is chained | `tooltip_box.cpp` | Perfect Items tooltip effect. Method found by Wild Healer (Perfect Frame); our own code. | no tooltip rectangle service |
| H-07 | Win32 input / message | Game top window procedure | N/A | `SetWindowLongPtrW(GWLP_WNDPROC)` subclass, one for all modules | the visible top window of the game process; at unload the old procedure goes back only while ours is still the top one | `sk_input.cpp` (shared code) - WindowProc | Mouse, wheel and typed text for the stat book and stash search. Only on D2RLoader 1.4.1; 1.4.2+ uses the input listener and text sessions. | closed in SDK 0.6.0 |
| H-08 | Import slot | `GetCursorPos` in the game image | Dynamic: import slots found by their value at runtime | slot -> FilteredGetCursorPos | value must equal the real `GetCursorPos`; put back on unload | `sk_input.cpp` (shared code) - cursor filter | Stops the game's stash item hover under our search lists. | no way to block the game's item hover (consuming the mouse moves in the 0.6.0 input listener does not stop it) |

## Known collision overlaps

| Other plugin | Shared target | Relationship | Evidence / notes |
|---|---|---|---|
| CelestialRayOne's Monster Display, yinyin333333's monster display | RVA 0x0CEA50 (ours only on D2RLoader 1.4.1), 0x1F84E0 | Same inline entries | Their source hooks the same two functions. Only one of them can be installed; our module then logs "a hook was refused". Use one monster HUD. |
| MadMike's Melee Splash 0.3.6 | RVA 0x44CE80 (ExecuteEvents) | Same inline entry, if the addresses still match on 3.4.95032 | Only on D2RLoader 1.4.1 (H-03). His inventory lists the same RVA (audited on an older build). Not tested together. |
| Wild Healer's Perfect Frame | vtable entry RVA 0x1D76B00 | Same vtable entry | Ours chains to the other hook when the entry is not stock. Not tested together. |

None else identified in the current inventory; this is not a compatibility guarantee.

## Audit notes

After a game patch every RVA above (and the called / read addresses in the source) must be checked again; until then the
byte checks keep the changed sites off. Monster HUD and Floating Numbers are based on CelestialRayOne's and PyreFly's work,
see CREDITS.md.
