#!/usr/bin/env python3
"""sync_shared: copy the shared sources (shared/) into the bundles that use them, or check that the copies are the same.

  python tools/sync_shared.py          write: every copy becomes the shared text
  python tools/sync_shared.py --check  change nothing; exit 1 when a copy differs (run it before a merge)

Blocks: a shared .js file is a block from "// ==== shared: <name> v<N> ====" to "// ==== end shared ====". In a mod.js the block
between the same two marker lines (any version) is replaced; the mod.js keeps its own line ends (LF or CRLF).
Files: a shared file is copied byte for byte.
A bundle that is not there is skipped.
Exit: 0 same / written, 1 differs (--check) or a marker is missing, 2 usage error.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

BLOCKS = {
    "shared/d2rmm/merc_window.js": ["suite/ui-bundle/d2rmm/mod.js", "suite/merc-bundle/d2rmm/mod.js"],
    "shared/d2rmm/large_font.js": ["suite/" + _b + "-bundle/d2rmm/mod.js" for _b in ("ui", "safeguards", "qol", "merc")] + ["suite/ingame-wiki/d2rmm/mod.js"],
    "shared/d2rmm/stash_row.js": ["suite/safeguards-bundle/d2rmm/mod.js", "suite/qol-bundle/d2rmm/mod.js"],
}
FILES = {
    "shared/plugin/inventory_slots_api.h": ["suite/ui-bundle/plugin/src/inventory_slots_api.h", "suite/safeguards-bundle/plugin/src/inventory_slots_api.h",
                                            "suite/qol-bundle/plugin/src/inventory_slots_api.h"],
}
# A button of these slots without a place: off and out of the way.
FILES["shared/plugin/slot_button.h"] = [_t.replace("inventory_slots_api.h", "slot_button.h") for _t in FILES["shared/plugin/inventory_slots_api.h"]]
# Where the buttons of the bundles stand at first.
FILES["shared/plugin/first_places.h"] = [_t.replace("inventory_slots_api.h", "first_places.h") for _t in FILES["shared/plugin/inventory_slots_api.h"]]
# Which button stands where: the slots of the UI Bundle, and the profiles in the tab of the Safeguards Bundle.
FILES["shared/plugin/inventory_places.h"] = ["suite/ui-bundle/plugin/src/inventory_places.h", "suite/safeguards-bundle/plugin/src/inventory_places.h"]
# Options > Extensions: the tab lives in the Safeguards Bundle, the UI Bundle describes its settings with the same model and
# hands them over through the "extensions-settings" service; both use the same input + toml code.
for _name in ["settings_model.h", "settings_palette.inc", "statbook_fontw.inc", "sk_input.h", "sk_input.cpp",
              "sk_toml.h", "sk_toml.cpp", "extensions_api.h"]:
    FILES["shared/plugin/" + _name] = ["suite/ui-bundle/plugin/src/" + _name, "suite/safeguards-bundle/plugin/src/" + _name]
# Handing the pages over, small drawing helpers, the names of the monsters, the place of the second map, the light over the stash.
for _name in ["extensions_service.h", "extensions_service.cpp", "overlay_draw.h", "monster_names.inc", "automap_api.h", "stash_light_api.h", "chronicle_only_api.h"]:
    FILES["shared/plugin/" + _name] = ["suite/ui-bundle/plugin/src/" + _name]
# Counting the shared stash pages: Stash Navigation and the Chronicle tab of the UI Bundle, the vault of the Safeguards Bundle.
FILES["shared/plugin/stash_pages.h"] = ["suite/ui-bundle/plugin/src/stash_pages.h", "suite/safeguards-bundle/plugin/src/stash_pages.h"]
# White pictures of windows and the HUD in any colour.
FILES["shared/plugin/widget_tint.h"] = ["suite/ui-bundle/plugin/src/widget_tint.h", "suite/safeguards-bundle/plugin/src/widget_tint.h"]
FILES["shared/plugin/colour_window.h"] = ["suite/ui-bundle/plugin/src/colour_window.h", "suite/safeguards-bundle/plugin/src/colour_window.h"]
# What the QoL Bundle uses of all this (from sk_input.h on: its Armory window).
for _name in ["sk_input.h", "sk_input.cpp", "statbook_fontw.inc", "widget_tint.h", "colour_window.h", "settings_model.h", "settings_palette.inc", "extensions_api.h", "extensions_service.h", "extensions_service.cpp",
              "overlay_draw.h", "monster_names.inc", "automap_api.h", "stash_light_api.h", "chronicle_only_api.h", "sk_toml.h", "sk_toml.cpp"]:
    FILES["shared/plugin/" + _name].append("suite/qol-bundle/plugin/src/" + _name)
# Items as bytes (the game's own writer + reader, one owner of the byte witnesses): the Merc Bundle's store and the Safeguards vault.
for _name in ["sk_item_bytes.h", "sk_item_bytes.cpp", "merc_list_api.h"]:
    FILES["shared/plugin/" + _name] = ["suite/merc-bundle/plugin/src/" + _name, "suite/safeguards-bundle/plugin/src/" + _name]
for _name in ["sk_item_bytes.h", "sk_item_bytes.cpp"]:   # the QoL Bundle compares an item before and after Remove a Name
    FILES["shared/plugin/" + _name].append("suite/qol-bundle/plugin/src/" + _name)
# The QoL Bundle's switch for the Iron Golem's item, asked by the vault of the Safeguards Bundle.
FILES["shared/plugin/iron_golem_api.h"] = ["suite/qol-bundle/plugin/src/iron_golem_api.h", "suite/safeguards-bundle/plugin/src/iron_golem_api.h"]
# The Armory of the QoL Bundle puts old gear into the vault of the Safeguards Bundle.
FILES["shared/plugin/armory_vault_api.h"] = ["suite/qol-bundle/plugin/src/armory_vault_api.h", "suite/safeguards-bundle/plugin/src/armory_vault_api.h"]
# The buttons Vault, stash and Armory at the bottom of the windows Armory and Vault.
FILES["shared/plugin/window_row.h"] = ["suite/qol-bundle/plugin/src/window_row.h", "suite/safeguards-bundle/plugin/src/window_row.h"]
# With a controller: the row Stash / Armory / Vault over the stash, and the frame round the two windows.
FILES["shared/plugin/pad_row.h"] = ["suite/qol-bundle/plugin/src/pad_row.h", "suite/safeguards-bundle/plugin/src/pad_row.h"]
# The UI Bundle asks the Lock of the QoL Bundle before it moves a charm (Chronicle tab).
FILES["shared/plugin/item_lock_api.h"] = ["suite/ui-bundle/plugin/src/item_lock_api.h", "suite/qol-bundle/plugin/src/item_lock_api.h"]
# The Charm Inventory for other plugins.
FILES["shared/plugin/charms_api.h"] = ["suite/qol-bundle/plugin/src/charms_api.h"]
# Who holds the charm page of the save, and how the two bundles ask each other.
for _name in ["charm_page_rule.h", "charm_page_api.h"]:
    FILES["shared/plugin/" + _name] = ["suite/ui-bundle/plugin/src/" + _name, "suite/qol-bundle/plugin/src/" + _name]
# Names of the player skills: the stat book and the Skills page of the Armory.
FILES["shared/plugin/skill_names.inc"] = ["suite/ui-bundle/plugin/src/skill_names.inc", "suite/qol-bundle/plugin/src/skill_names.inc"]
# "May we call this game function?" - also when another plugin hooked it through the loader.
FILES["shared/plugin/game_call.h"] = ["suite/ui-bundle/plugin/src/game_call.h", "suite/safeguards-bundle/plugin/src/game_call.h",
                                    "suite/merc-bundle/plugin/src/game_call.h", "suite/qol-bundle/plugin/src/game_call.h"]
# Large Font Mode: the size a text is really drawn in (the data mods' large_font.js decides it).
FILES["shared/plugin/large_font.h"] = ["suite/ui-bundle/plugin/src/large_font.h", "suite/safeguards-bundle/plugin/src/large_font.h",
                                     "suite/merc-bundle/plugin/src/large_font.h", "suite/qol-bundle/plugin/src/large_font.h"]
# The answer of a button on the screen, where a window lies over the chat (needs overlay_draw.h and large_font.h).
FILES["shared/plugin/screen_notice.h"] = ["suite/safeguards-bundle/plugin/src/screen_notice.h", "suite/qol-bundle/plugin/src/screen_notice.h"]
FILES["shared/plugin/overlay_draw.h"].append("suite/safeguards-bundle/plugin/src/overlay_draw.h")
# Where the tooltip stands, and the clicks at the bottom of a tooltip.
for _name in ["tooltip_box.h", "click_footer.h"]:
    FILES["shared/plugin/" + _name] = ["suite/ui-bundle/plugin/src/" + _name, "suite/qol-bundle/plugin/src/" + _name]
# Item pictures (code / unique / set row -> the game's own sprite): the UI Bundle's Mini Views and the Safeguards vault window.
FILES["shared/plugin/item_art.inc"] = ["suite/ui-bundle/plugin/src/item_art.inc", "suite/safeguards-bundle/plugin/src/item_art.inc", "suite/qol-bundle/plugin/src/item_art.inc"]
for _list in (BLOCKS, FILES):
    for _src in _list:
        _list[_src] = [t for t in _list[_src] if (ROOT / "/".join(t.split("/")[:2])).is_dir()]
END = "// ==== end shared ===="


def block_name(text: str, where: str) -> str:
    m = re.match(r"// ==== shared: ([\w-]+) v\d+ ====", text)
    if not m or not text.rstrip().endswith(END):
        raise SystemExit(f"{where}: must start with '// ==== shared: <name> vN ====' and end with '{END}'")
    return m.group(1)


def replace_block(target: str, block: str, name: str, where: str) -> str | None:
    eol = "\r\n" if "\r\n" in target else "\n"
    pattern = re.compile(r"// ==== shared: " + re.escape(name) + r" v\d+ ====.*?" + re.escape(END), re.S)
    found = pattern.findall(target)
    if len(found) != 1:
        print(f"{where}: {len(found)} '{name}' blocks found, expected 1")
        return None
    return pattern.sub(lambda _: block.replace("\n", eol), target)


def main() -> int:
    args = sys.argv[1:]
    if args not in ([], ["--check"]):
        print(__doc__)
        return 2
    check = args == ["--check"]
    bad = 0
    for src, targets in BLOCKS.items():
        block = (ROOT / src).read_text(encoding="utf-8").replace("\r\n", "\n").rstrip("\n")
        name = block_name(block, src)
        for t in targets:
            path = ROOT / t
            old = path.read_bytes().decode("utf-8")
            new = replace_block(old, block, name, t)
            if new is None:
                bad += 1
            elif new != old:
                if check:
                    print(f"DIFFERS: {t} (block {name}) - run python tools/sync_shared.py")
                    bad += 1
                else:
                    path.write_bytes(new.encode("utf-8"))
                    print(f"written: {t} (block {name})")
    for src, targets in FILES.items():
        data = (ROOT / src).read_bytes()
        for t in targets:
            path = ROOT / t
            if path.is_file() and path.read_bytes() == data:
                continue
            if check:
                print(f"DIFFERS: {t} (copy of {src}) - run python tools/sync_shared.py")
                bad += 1
            else:
                path.write_bytes(data)
                print(f"written: {t} (copy of {src})")
    print("sync_shared: " + ("OK" if not bad else f"{bad} problem(s)"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
