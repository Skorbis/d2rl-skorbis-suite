# Skorbis Safeguards Bundle

Keeps your items and your plugin settings safe and lets you set every plugin in the game: two small D2RLoader plugins plus a D2RMM data mod
("Skorbis Safeguards Bundle"). The goal: remove any other Skorbis bundle whenever you like and keep playing, with no item lost. Part of the Skorbis D2RLoader Suite; overview of all bundles: [FEATURES.md](../../FEATURES.md).
It works alone and with any other D2RLoader plugins, Skorbis' or not.

**Needs:** D2R 3.4.95032 and **D2RLoader 1.4.2 or newer**.

## What you get (0.3.0)

- **The vault: no item lost when you remove a mod** - with this bundle installed you can remove every other Skorbis bundle and keep playing
  with your saves. The game deletes an item whose place or type is gone (a bigger inventory, an extra gear slot, a mod's own weapon). The
  Safeguards Bundle notices it and puts a copy in the vault. It is always on, there is nothing to set.
  - **How it works:** when you leave a game, a copy of all your items is kept beside your save: worn, inventory, belt, cube, stash, shared stash,
    Charm Inventory, your mercenary's gear and your gold. When you come back, it is compared with what the game loaded. What the game deleted
    goes into the vault, and a chat line tells you.
  - **The window "Safeguarded Items"** opens with a hotkey (Options > Controls > Skorbis, no key at first) or with `skvault open` in the D2RLoader
    console. Four tabs (Stash, Character, Mercenary, Other), the items in their old places, a list of pages at the side, a search box that also
    looks through the stats. The tooltip shows the item's real stats and where it was.
  - **Click an item** and it goes into your inventory, exactly as it was: only its place is new. No room = it stays in the vault. A click on the
    gold takes as much as you can carry. The vault is take out only.
  - All your characters share one vault. Softcore and hardcore are apart, and so are Classic, Lord of Destruction and Reign of the Warlock.
  - The game crashed after you took an item out? You have it once: with your character if it was saved, else in the vault again.
- **Stand-in mercenaries** - the game refuses a character whose mercenary is of a type it does not know ("bad hireables"). When you remove the
  Skorbis Merc Bundle, its own mercenaries become plain ones of the game, with their level: the Act 4 mercenary an Iron Wolf (he keeps his
  name), the Rogue with Strafe a Rogue with Fire Arrow, the Barbarian who throws a Barbarian with Frenzy. Put the bundle back and they are
  the old ones again. Nobody can hire a stand-in.
- **Plugin Settings Guard** (`aaa-plugin-settings-guard.dll`) - every D2RMM *Install Mods* rebuilds the mod folder and wipes
  `d2rloader\config`, so every plugin's settings go back to their defaults: the Skorbis bundles' tomls, Dimentio's
  `charm-inv.toml`, anything else in that folder. The Plugin Settings Guard keeps a copy of every `.toml` and `.txt` config in

  `Saved Games\Diablo II Resurrected\mods\<mod>\Skorbis\config-copies`

  and, when the game starts, puts back each file that is **missing** - before the other plugins load and read their settings
  (D2RLoader loads plugins A-Z by file name; "aaa-" puts this one first). A file that is there stays as it is (your hand edits
  win) and becomes the new copy. Options > Extensions and the Skorbis UI Bundle refresh a copy each time they write a file.
  The loader log has one line per start: `Plugin Settings Guard 0.3.0: N config(s) put back after a wipe ...; M copied to ...`.
- **Options > Extensions** (`d2rl-skorbis-safeguards-bundle.dll` + the data mod) - a 5th tab
  next to Video / Audio / Gameplay / Controls with the settings of every plugin:
  - **Overview** - one group per bundle with its on/off box (the Skorbis UI and Merc Bundles), a row per feature (A-Z) with
    its own box and "Settings >"; the header folds the group. Search box (bundles, features and settings).
  - **Settings view** - tree on the left, the feature's settings on the right in the game's Options style: check boxes,
    < value >, sliders, colours with a palette and Reset, headings. The search filters the settings here.
  - **Profiles** - save, rename, delete, export / import through the clipboard; kept in
    `Saved Games\Diablo II Resurrected\mods\<mod>\Skorbis\profiles`. "Default" loads every default. The profile in use is kept
    in `d2rloader\config\skorbis-safeguards-bundle.toml`.
  - **Apply / Default / Discard** and the game's "Settings have changed" box when you leave the tab with unsaved changes.
    Unsaved changes show in purple; a red * marks settings that need a game restart.
  - **Other plugins** - every other loaded D2RLoader plugin gets a page under "Other plugins", built from its own
    `d2rloader\config\<id>.toml`: check boxes for true/false, < value > for a text whose comment lists "Supported values", sliders
    for numbers, headings for [sections], the comments as notes; other values are shown read-only. Known plugins get nicer names
    (first: Dimentio's Charm Inventory). Apply changes only that value's line and keeps `<id>.toml.bak`; the plugin uses it at the
    next game start (red *). Profiles hold these settings too, except keys a plugin marks as "must match in multiplayer" (its
    `[d2rl] match` list, e.g. the charm inventory size). The plugins are found by their D2RLoader entry point
    (`D2RLoaderGetPluginInfo`) - the SDK has no plugin list.
  - **Orange \*** - a Skorbis feature whose part of its data mod is missing (its option unticked in D2RMM) gets an orange * on its
    row, in the tree and after its settings title, plus the footer note "Data mod part missing: tick it in D2RMM + Install".
  - The Skorbis UI Bundle hands its pages over through a small plugin service (`extensions-settings`); the Merc Bundle
    and every other plugin are read from their toml. Changes apply at once where the bundle can (UI and Merc read their
    settings live); a red * says when a restart is needed.
- **Console** - `skext` shows the tab's state (for bug reports): mode, which bundles answered, input, profile in use, and which
  features found their part of their data mod. `skvault` lists the vault, `skvault open` opens the window, `skvault take <number>` takes one out.
- No game hooks, no window hook: the windows use the SDK's input listener and text box. For the vault the plugin calls three functions of the game that
  read and write an item as it is in a save ([HOOK_INVENTORY.md](HOOK_INVENTORY.md)).

## Before you remove a bundle

1. **Install the Safeguards Bundle first and enter the game once with every character** (enter, then *Save and Exit*). That makes the first copy. A
   character without a copy is not covered.
2. Untick the other bundles (data mod **and** plugin), *Install Mods*, play. The Safeguards Bundle stays ticked.
3. A chat line tells you what went into the vault. Take it out when you like.

Good to know:
- **Keep all files of a character together.** The `.d2s` is the save, the `.d2rlp` beside it holds the copy. When you put back an older save, the
  two do not fit together: nothing is compared that time, and a chat line says so.
- **Several mercenaries:** the game saves only the first one. The others wait with all their gear in the Merc Bundle's part of the `.d2rlp` file and
  come back with the Merc Bundle. They do not go into the vault.
- **Charm Inventory:** without the Skorbis UI Bundle, D2RLoader takes the charms out of the save and keeps a recovery copy of the save. The
  charms are in the vault too. Use the vault, and do not put the recovery copy back as well, or you have them twice.
- **Fewer shared stash pages** (D2RLoader's setting): the items on the hidden pages stay in the stash file and wait there. They do not go into the vault.
- **Not covered:** the pages for gems, runes and materials, the gold in the shared stash, and items on your corpse. The game keeps these
  pages and that gold by itself.
- **TCP/IP games:** only the host's own character is covered. For a guest, both sides need D2RLoader's full transfer of the plugins' character data.
- **Update the Safeguards Bundle and the Merc Bundle together** when a release has both.
- The vault works with D2R 3.4.95032. On another game version it stays off and touches nothing; what is in it stays there.
- **Not tested yet:** TCP/IP games, a very full stash (thousands of items), Classic and Lord of Destruction characters. Back up all files of a
  character before you remove a bundle.

## Settings

- **Without the Safeguards Bundle** (unticked, or not installed) nothing puts the settings back: after an *Install Mods* every
  plugin starts with its default settings, and there is no Extensions tab - set the bundles in their toml files
  (`d2rloader\config`). The copies in `config-copies` stay where they are - tick the Safeguards Bundle again, *Install Mods*,
  start the game, and the missing files come back.
- **Reset one plugin to its defaults:** delete its file in `d2rloader\config` AND its copy in `config-copies`.

## Install

Needs D2R 3.4.95032, D2RLoader 1.4.2 or newer and D2RMM Custom.

1. Close the game.
2. D2RMM Custom: drag the release zip's `d2rl-skorbis-safeguards-bundle` folder onto the **Plugins** tab and tick it (two
   plugins: Plugin Settings Guard + Skorbis Safeguards Bundle). Copy the `SkorbisSafeguardsBundle` folder into the mods folder
   and tick it.
3. Put the mods in the suite's order (below) - the Safeguards Bundle at the top.
4. *Install Mods*, then start the game through D2RLoader. From now on your settings come back after every Install.

**Mod list order** (D2RMM's Mods tab, top to bottom - the same for every Skorbis bundle):
1. **Skorbis Safeguards Bundle**
2. **Skorbis UI Bundle**
3. **Skorbis Merc Bundle**
4. Your other mods.
5. **Skorbis Ingame Wiki** - always last, so its pages show your other mods' items, recipes and changes too.

Every bundle works without the others; use the ones you want.

**Updating:** drag the new folder onto the Plugins tab; it replaces the old entry.

**A yellow "An assertion was caught and ignored" line in the console is harmless** when it says `Name of toggled panel is not a
child of SettingsPanel` and names `SkorbisExtensionsPanel`. The game has a fixed list of its own Options pages and notes once per
game start that ours is not on it; the page opens and works normally.

## Build

Builds from this repository alone (Visual Studio 2022 or newer, CMake 3.29 or newer, x64; the PluginSDK is the submodule
`third_party/PluginSDK`):

```
cmake -S suite/safeguards-bundle/plugin -B build-local/safeguards -A x64
cmake --build build-local/safeguards --config Release
```

Two DLLs: `aaa-plugin-settings-guard.dll` and `d2rl-skorbis-safeguards-bundle.dll`. Their file names and plugin ids
(`aaa-plugin-settings-guard`, `skorbis-safeguards-bundle`) never change: the load order and the players' copies depend on them.
Some source files are shared with the Skorbis UI Bundle (`shared/plugin`, copied by `python tools/sync_shared.py`; edit them there).

The data mod is `suite/safeguards-bundle/d2rmm` (`mod.js`, `mod.json`) plus its sprites in `hd/global/ui/panel/skorbissafeguards`.
The sprites are drawn, no game art needed - make them with
`python suite/safeguards-bundle/tools/gen_extensions_art.py suite/safeguards-bundle/d2rmm/hd/global/ui/panel/skorbissafeguards`
(Python 3 + Pillow; the art of the vault window: `tools/gen_vault_art.py`, made from the UI Bundle's stash art; `--inc shared/plugin/settings_palette.inc` also writes the colour palette for the plugins).

## Credits

The ideas (config copies, "aaa-" to load first, a settings page for every plugin) come from Wild Healer's "I Hate TOMLs"
(https://github.com/wild-healer/D2R-Tools); the code is our own. More in [CREDITS.md](../../CREDITS.md).
