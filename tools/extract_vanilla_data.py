#!/usr/bin/env python3
"""Extract vanilla recipe, block loot table, and tag JSON files from a user-owned
Minecraft: Java Edition 26.1 jar into a local data/mc folder.

This repository ships no Minecraft data files. The generated files stay local
and are ignored by Git.
"""

import argparse
import json
import os
import sys
import zipfile
from pathlib import Path

PREFIX = "data/minecraft/"
KEEP_RECIPE_TYPES = {"minecraft:crafting_shaped", "minecraft:crafting_shapeless", "minecraft:smelting"}
AREAS = [
    ("recipe/", "recipe"),
    ("loot_table/blocks/", "loot_table/blocks"),
    ("tags/block/", "tags/block"),
    ("tags/item/", "tags/item"),
]


def default_jar():
    candidates = []
    appdata = os.environ.get("APPDATA")
    if appdata:
        candidates.append(Path(appdata) / ".minecraft" / "versions" / "26.1" / "26.1.jar")
    candidates.append(Path.home() / ".minecraft" / "versions" / "26.1" / "26.1.jar")
    for path in candidates:
        if path.is_file():
            return path
    return None


def iter_source(src):
    if src.is_file() and zipfile.is_zipfile(src):
        with zipfile.ZipFile(src) as zf:
            for info in zf.infolist():
                if info.is_dir():
                    continue
                name = info.filename.replace("\\", "/")
                if name.startswith(PREFIX):
                    yield name[len(PREFIX):], zf.read(info)
        return
    if src.is_dir():
        root = src / "data" / "minecraft"
        if not root.is_dir():
            root = src
        for file in sorted(root.rglob("*.json")):
            if file.is_file():
                yield file.relative_to(root).as_posix(), file.read_bytes()
        return
    raise SystemExit(f"not a jar file or directory: {src}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jar", help="path to 26.1.jar, or an extracted folder containing data/minecraft")
    parser.add_argument(
        "--out",
        default=str(Path(__file__).resolve().parent.parent / "bin" / "data" / "mc"),
        help="output data/mc directory (default: <repo>/bin/data/mc)",
    )
    args = parser.parse_args()

    src = Path(args.jar) if args.jar else default_jar()
    if not src:
        raise SystemExit(
            "26.1.jar not found in the default .minecraft location; pass it explicitly with --jar path\\to\\26.1.jar"
        )
    if not src.exists():
        raise SystemExit(f"source not found: {src}")

    out_root = Path(args.out)
    counts = {name: 0 for _, name in AREAS}
    for rel, data in iter_source(src):
        for prefix, name in AREAS:
            if not rel.startswith(prefix):
                continue
            tail = rel[len(prefix):]
            if not tail.endswith(".json") or ".." in tail.split("/"):
                break
            if name == "recipe":
                try:
                    rtype = json.loads(data.decode("utf-8-sig")).get("type")
                except Exception:
                    break
                if rtype not in KEEP_RECIPE_TYPES:
                    break
            dst = out_root / name / Path(tail)
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(data)
            counts[name] += 1
            break

    print(f"source: {src}")
    print(f"output: {out_root}")
    for _, name in AREAS:
        print(f"  {name}: {counts[name]}")
    if counts["recipe"] == 0 or counts["loot_table/blocks"] == 0:
        raise SystemExit("no vanilla data found in the supplied jar or folder")
    return 0


if __name__ == "__main__":
    sys.exit(main())
