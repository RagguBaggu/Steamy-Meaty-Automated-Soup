"""Builds the SMAS APWorld.

    py -3.13 APWorld/build_apworld.py                 copy the catalogue, write dist/smas.apworld
    py -3.13 APWorld/build_apworld.py --install DIR   also copy the world into an Archipelago
                                                      checkout's worlds/ (for its tests and Generate)

The catalogue is the port's own Source/Randomizer/Catalog.json (from
Tools/CatalogExport): copied into smas/data/catalog.json, never edited here.
The port's RandomizerCheck fails when the two differ.
"""

from __future__ import annotations

import argparse
import pathlib
import shutil
import zipfile

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent
WORLD = HERE / "smas"
CATALOG = REPO / "Source" / "Randomizer" / "Catalog.json"
SMB3_MAP = REPO / "Source" / "Randomizer" / "Smb3Map.json"


def copy_catalog() -> None:
    target = WORLD / "data" / "catalog.json"
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(CATALOG, target)
    shutil.copyfile(SMB3_MAP, WORLD / "data" / "smb3_map.json")


def world_files() -> list[pathlib.Path]:
    return sorted(p for p in WORLD.rglob("*") if p.is_file() and "__pycache__" not in p.parts)


def build(dist: pathlib.Path) -> pathlib.Path:
    dist.mkdir(parents=True, exist_ok=True)
    out = dist / "smas.apworld"
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for p in world_files():
            z.write(p, pathlib.Path("smas") / p.relative_to(WORLD))
    return out


def install(worlds: pathlib.Path) -> pathlib.Path:
    target = worlds / "smas"
    if target.exists():
        shutil.rmtree(target)
    shutil.copytree(WORLD, target, ignore=shutil.ignore_patterns("__pycache__"))
    return target


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--install", type=pathlib.Path, help="an Archipelago checkout's worlds/ directory")
    parser.add_argument("--dist", type=pathlib.Path, default=HERE / "dist")
    args = parser.parse_args()
    copy_catalog()
    print(f"catalogue: {CATALOG} -> {WORLD / 'data' / 'catalog.json'}")
    print(f"built: {build(args.dist)}")
    if args.install:
        print(f"installed: {install(args.install)}")


if __name__ == "__main__":
    main()
