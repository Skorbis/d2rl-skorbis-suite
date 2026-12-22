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
}
FILES = {
    "shared/plugin/inventory_slots_api.h": ["suite/ui-bundle/plugin/src/inventory_slots_api.h"],
}
# Options > Extensions: the tab lives in the Safeguards Bundle, the UI Bundle describes its settings with the same model and
# hands them over through the "extensions-settings" service; both use the same input + toml code.
for _name in ["settings_model.h", "settings_palette.inc", "statbook_fontw.inc", "sk_input.h", "sk_input.cpp",
              "sk_toml.h", "sk_toml.cpp", "extensions_api.h"]:
    FILES["shared/plugin/" + _name] = ["suite/ui-bundle/plugin/src/" + _name, "suite/safeguards-bundle/plugin/src/" + _name]
# Items as bytes (the game's own writer + reader, one owner of the byte witnesses): the Merc Bundle's store and the Safeguards vault.
for _name in ["sk_item_bytes.h", "sk_item_bytes.cpp", "merc_list_api.h"]:
    FILES["shared/plugin/" + _name] = ["suite/merc-bundle/plugin/src/" + _name, "suite/safeguards-bundle/plugin/src/" + _name]
# Item pictures (code / unique / set row -> the game's own sprite): the UI Bundle's Mini Views and the Safeguards vault window.
FILES["shared/plugin/item_art.inc"] = ["suite/ui-bundle/plugin/src/item_art.inc", "suite/safeguards-bundle/plugin/src/item_art.inc"]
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
