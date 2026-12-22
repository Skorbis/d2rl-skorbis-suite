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
> - playing with a controller,
> - Large Font Mode: it has known problems, please leave it off,
> - TCP/IP games,
> - Classic and Lord of Destruction characters,
> - the vault in these cases: TCP/IP, a very full stash (thousands of items), Classic and Lord of Destruction characters.

| Bundle | Version | What it does |
|---|---|---|
| [Skorbis Safeguards Bundle](suite/safeguards-bundle/README.md) | 0.3.0 | Keeps your items and plugin settings safe when mods change |
| [Skorbis UI Bundle](suite/ui-bundle/README.md) | 0.15.1 | Bigger windows, stash search, charm page, tooltips, HUD |
| Skorbis QoL Bundle | – | planned |
| [Skorbis Merc Bundle](suite/merc-bundle/README.md) | 0.9.0 | Up to five mercenaries, more gear slots, an Act 4 mercenary |
| [Skorbis Ingame Wiki](suite/ingame-wiki/README.md) | 0.2.0 | A Wiki in the pause menu, made from your game tables |

**[The Wiki](https://github.com/Skorbis/d2rl-skorbis-suite/wiki)** shows every bundle with pictures. All features as a list: [FEATURES.md](FEATURES.md).

**Needs D2R 3.4.95032 and D2RLoader 1.4.2 or newer**, for every bundle (plugins built with PluginSDK 0.6.0, a submodule in `third_party/PluginSDK`).
**Offline play only** - never take a modded game onto Battle.net.

## Versions

- The suite has its own number: Skorbis Suite 0.1.0, then 0.2.0 and so on. That is the name of the release and the zip.
- Every bundle in it has its own version too (the table above). A new feature = 0.3.0 -> 0.4.0, a fix = 0.3.0 -> 0.3.1.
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
Skorbis-Suite-0.1.0.zip
  Skorbis-Suite-0.1.0\
    README.md, FEATURES.md, CHANGELOG.md, CREDITS.md, LICENSE
    licenses\                         third-party licences and notices
    suite\                            the README of each bundle, to read (nothing to install)

    for D2RMM's Plugins tab:
    d2rl-skorbis-safeguards-bundle\   aaa-plugin-settings-guard.dll, d2rl-skorbis-safeguards-bundle.dll
    d2rl-skorbis-ui-bundle\           d2rl-skorbis-ui-bundle.dll
    d2rl-skorbis-merc-bundle\         d2rl-skorbis-merc-bundle.dll

    for D2RMM's Mods tab:
    SkorbisSafeguardsBundle\          the vault window, the Extensions tab, stand-in mercenaries
    SkorbisUIBundle\                  windows, grids, HUD parts
    SkorbisMercBundle\                gear slots, the Act 4 mercenary, new skills
    SkorbisIngameWiki\                the Wiki (needs no plugin)
```

A bundle = its plugin folder **and** its mod folder: always install both. The Ingame Wiki is a mod folder only.

1. Unpack the zip and close the game.
2. Open D2RMM Custom's **Plugins** tab and drag the three folders `d2rl-skorbis-safeguards-bundle`, `d2rl-skorbis-ui-bundle` and
   `d2rl-skorbis-merc-bundle` onto it. They show up as three entries. Tick them.
3. Drag the four folders `SkorbisSafeguardsBundle`, `SkorbisUIBundle`, `SkorbisMercBundle` and `SkorbisIngameWiki` onto the **Mods** tab
   (or copy them into D2RMM Custom's `mods` folder), then click *Refresh List* there.
4. Tick the mods and put the list in this order, top to bottom:
   1. **Skorbis Safeguards Bundle**
   2. **Skorbis UI Bundle**
   3. **Skorbis Merc Bundle**
   4. Your other mods.
   5. **Skorbis Ingame Wiki** - always last, so its pages show your other mods' items, recipes and changes too.

   Every bundle works without the others; use the ones you want. Keep the Safeguards Bundle with them: it protects your items and settings.
5. Click *Install Mods*, then start the game through D2RLoader.
6. Look around: Options > Extensions has the settings of every bundle, Esc has the Wiki button, Options > Controls > Skorbis has the hotkeys.

**A later release:** do the same with the new zip. Each plugin folder replaces its old entry; replace the mod folders. Your profiles and
saves stay. Your settings come back after the Install as long as the Safeguards Bundle is ticked - without it every plugin starts
with its default settings after an Install.

**Removing a bundle:** keep the Skorbis Safeguards Bundle installed and enter the game once with every character before you untick
another bundle. Items the game can not keep then go into its vault. How it works and what is not covered:
[Safeguards Bundle](suite/safeguards-bundle/README.md#before-you-remove-a-bundle).

## Found a bug?

Please [open an issue](https://github.com/Skorbis/d2rl-skorbis-suite/issues) with:
- what you did, what happened, and what you expected. A screenshot helps.
- the versions: Skorbis Suite, D2RLoader, D2R, and which other mods and plugins you use.
- the logs of that game, copied **before** you start the game again:
  - `d2rloader.log` in the game folder's `d2rloader\logs`
  - the bundle's own log in `mods\<your mod>\d2rloader\logs`: `skorbis-safeguards-bundle.log`, `aaa-plugin-settings-guard.log`,
    `skorbis-ui-bundle.log` or `skorbis-merc-bundle.log`
- for a crash: the newest file in the game folder's `d2rloader\crashes`.
- for a lost item or mercenary: stop playing that character, and copy all its files and the shared stash first. Do not post saves unless asked.

The logs contain folder names of your PC, and these can have your Windows user name in them. Look through them before you post.

## Credits and licence

Skorbis' own code: MIT ([LICENSE](LICENSE)). Code, ideas and art from others are listed in [CREDITS.md](CREDITS.md), with their
licences in `licenses/`.

Diablo II: Resurrected and its art belong to Blizzard Entertainment. This is a fan-made, non-commercial project.
No Blizzard game files are in this repository.
