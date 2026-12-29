# Skorbis D2RLoader Suite

Plugin bundles and [D2RMM](https://github.com/yinyin333333/d2rmm/releases/latest) data mods for Diablo II: Resurrected (Reign of the Warlock) on [D2RLoader](https://d2rloader.net/download.html), by Skorbis.

Runs on [D2RLoader](https://d2rloader.net) by Dimentio. If you enjoy these bundles, consider supporting D2RLoader's development: **[ko-fi.com/d2rloader](https://ko-fi.com/d2rloader)**

> **Early test version - expect bugs.** Everything before 1.0.0 is a test version. Each feature was tried in the game, but nobody has played
> through the whole game with the suite yet. If you want to help: play, and [tell me what breaks](#found-a-bug).
>
> **Back up your saves before you install, and again now and then - always ALL files of a character together** (`Name.d2s`, `Name.d2rlp`
> and every other `Name.*` file) **and the shared stash** (the `.d2i` files). They are in `Saved Games\Diablo II Resurrected\mods\<your mod>`.
> Mercenaries, their gear and the copy the vault works with are in the `.d2rlp` file, so a `.d2s` alone is not a full backup.
>
> **Not tested yet:**
> - a full playthrough, from a new character to Hell,
> - other resolutions than 2560x1440, and other game languages than English,
> - a real controller (only a simulated one was used), and a Steam Deck,
> - Large Font Mode at other resolutions than 2560x1440 (there our windows are made for it),
> - TCP/IP games,
> - Classic and Lord of Destruction characters,
> - the vault in these cases: TCP/IP, a very full stash (thousands of items), Classic and Lord of Destruction characters.

| Bundle | Version | What it does |
|---|---|---|
| [Skorbis Safeguards Bundle](suite/safeguards-bundle/README.md) | 0.4.0 | Keeps your items and plugin settings safe when mods change |
| [Skorbis UI Bundle](suite/ui-bundle/README.md) | 0.10.0 | Bigger windows, stash search, tooltips, HUD |
| [Skorbis QoL Bundle](suite/qol-bundle/README.md) | 0.12.0 | A window for charms, saved builds, signs on the map and on drops, marks on perfect items, and many small helpers for stash, belt, fights and towns |
| [Skorbis Merc Bundle](suite/merc-bundle/README.md) | 0.5.0 | Up to five mercenaries, more gear slots, an Act 4 mercenary |
| [Skorbis Ingame Wiki](suite/ingame-wiki/README.md) | 0.2.1 | A Wiki in the pause menu, made from your game tables |

**[The Wiki](https://github.com/Skorbis/d2rl-skorbis-suite/wiki)** shows every bundle with pictures. All features as a list: [FEATURES.md](FEATURES.md).

**Needs D2R 3.4.95032 and D2RLoader 1.4.2 or newer**, for every bundle (plugins built with PluginSDK 0.6.0, a submodule in `third_party/PluginSDK`).
**Offline play only** - never take a modded game onto Battle.net.

## Versions

- The suite has its own number: Skorbis Suite 0.1.0, then 0.2.0 and so on. That is the name of the release and the zip.
- Every bundle in it has its own version too (the table above), 0.x.z:
  - x goes up for a major feature or a major change, and z starts at 0 again: 0.4.2 -> 0.5.0.
  - z goes up for everything else, small features, fixes and patches: 0.4.0 -> 0.4.1.
- The numbers of the bundles were counted anew for Skorbis Suite 0.2.0: one step for each major feature. So the UI Bundle 0.10.0 and the Merc Bundle 0.5.0 are
  **newer** than the 0.15.1 and 0.9.0 of Skorbis Suite 0.1.0. When in doubt, look at the number of the suite.
- Below 1.0.0 every release is a test version (see the note above). 1.0.0 = the first stable release.
- What is new in a release: [CHANGELOG.md](CHANGELOG.md).

## Install

You need:
- D2R 3.4.95032
- [D2RLoader 1.4.2 or newer](https://d2rloader.net/download.html)
- [D2RMM Custom](https://github.com/yinyin333333/d2rmm/releases/latest) (D2RMM for D2RLoader)

**Back up your saves first** (see the note at the top).

Download `Skorbis-Suite-<version>.zip` from the [Releases](https://github.com/Skorbis/d2rl-skorbis-suite/releases) page, not "Source code".
It looks like this:

```
Skorbis-Suite-<version>.zip
  Skorbis-Suite-<version>\
    README.md, FEATURES.md, CHANGELOG.md, CREDITS.md, LICENSE
    licenses\                         third-party licences and notices
    suite\                            the README of each bundle, to read (nothing to install)

    for D2RMM's Mods tab:
    SkorbisSafeguardsBundle\          the vault window, the Extensions tab, stand-in mercenaries
    SkorbisUIBundle\                  windows, grids, HUD parts
    SkorbisQolBundle\                 Charm Inventory, Armory, map signs, stash, belt and town helpers
    SkorbisMercBundle\                gear slots, the Act 4 mercenary, new skills
    SkorbisIngameWiki\                the Wiki (needs no plugin)
```

One folder = one whole bundle. Its plugin (the DLL) is inside, in `d2rloader\plugins`, and D2RMM installs it with the mod. The Ingame Wiki has none.

1. Unpack the zip and close the game.
2. **Only if you had Skorbis Suite 0.1.0:** open D2RMM Custom's **Plugins** tab and delete the entries `d2rl-skorbis-safeguards-bundle`,
   `d2rl-skorbis-ui-bundle` and `d2rl-skorbis-merc-bundle`. With an old one still ticked there, *Install Mods* stops with a "conflicts" error.
3. Drag the five folders `SkorbisSafeguardsBundle`, `SkorbisUIBundle`, `SkorbisQolBundle`, `SkorbisMercBundle` and `SkorbisIngameWiki` onto the **Mods** tab
   (or copy them into D2RMM Custom's `mods` folder), then click *Refresh List* there.
4. Tick the mods and put the list in this order, top to bottom:
   1. **Skorbis Safeguards Bundle**
   2. **Skorbis UI Bundle**
   3. **Skorbis QoL Bundle**
   4. **Skorbis Merc Bundle**
   5. Your other mods.
   6. **Skorbis Ingame Wiki** - always last, so its pages show your other mods' items, recipes and changes too.

   Every bundle works without the others; use the ones you want. Keep the Safeguards Bundle with them: it protects your items and settings.
5. Click *Install Mods*, then start the game through D2RLoader. If it asks whether to allow the changes of the mod, allow them: without
   that no plugin runs.
6. Check: D2RLoader's plugin list shows every Skorbis bundle you ticked. One is missing = its plugin does not run, see
   [Found a bug?](#found-a-bug)
7. Look around: Options > Extensions has the settings of every bundle, Esc has the Wiki button, Options > Controls > Skorbis has the hotkeys.

**A later release:** do the same with the new zip. Drag the new folders onto the **Mods** tab again: D2RMM
replaces the old ones and keeps the options you picked in their *settings*. Your profiles and
saves stay. Your settings come back after the Install as long as the Safeguards Bundle is ticked - without it every plugin starts
with its default settings after an Install.

**You come from Skorbis Suite 0.1.0?**
- The Charm Inventory is in the **QoL Bundle** now. Install it together with the new UI Bundle, else you do not see your charms. They are safe until then.
- You do not have the Safeguards Bundle, and your Charm Inventory has another size than 10x4? Write the size down before you update. If a character does not load
  afterwards ("BadInventory"), choose that size again in Options > Extensions or in `skorbis-qol-bundle.toml`. Nothing is lost.
- More about it: [Charm Inventory](https://github.com/Skorbis/d2rl-skorbis-suite/wiki/QoL-Charm-Inventory#you-come-from-skorbis-suite-010) in the Wiki.

**Removing a bundle:** keep the Skorbis Safeguards Bundle installed and enter the game once with every character before you untick
another bundle. Items the game can not keep then go into its vault. The charms in the Charm Inventory stay in
the save as long as the QoL Bundle or the UI Bundle is there. How it works and what is not covered:
[Safeguards Bundle](suite/safeguards-bundle/README.md#before-you-remove-a-bundle).

## Found a bug?

Please [open an issue](https://github.com/Skorbis/d2rl-skorbis-suite/issues) with:
- what you did, what happened, and what you expected. A screenshot helps.
- the versions: Skorbis Suite, D2RLoader, D2R, and which other mods and plugins you use.
- the logs of that game, copied **before** you start the game again:
  - `d2rloader.log` in the game folder's `d2rloader\logs`
  - the bundle's own log in `mods\<your mod>\d2rloader\logs`: `skorbis-safeguards-bundle.log`, `aaa-plugin-settings-guard.log`,
    `skorbis-ui-bundle.log`, `skorbis-qol-bundle.log` or `skorbis-merc-bundle.log`
- for a crash: the newest file in the game folder's `d2rloader\crashes`.
- for a lost item or mercenary: stop playing that character, and copy all its files and the shared stash first. Do not post saves unless asked.

The logs contain folder names of your PC, and these can have your Windows user name in them. Look through them before you post.

## Credits and licence

Skorbis' own code: MIT ([LICENSE](LICENSE)). Code, ideas and art from others are listed in [CREDITS.md](CREDITS.md), with their
licences in `licenses/`.

Diablo II: Resurrected and its art belong to Blizzard Entertainment. This is a fan-made, non-commercial project.
No Blizzard game files are in this repository.
