"""Generates a real multiworld from fixtures/players/ and keeps each SMAS slot's slot_data.

    py -3.13 APWorld/make_fixtures.py --archipelago build/Archipelago --python build/ap-venv/Scripts/python.exe

Installs this world into the Archipelago checkout (build_apworld.py), runs its
Generate.py twice on the same seed over every YAML in fixtures/players/ --
several SMAS players with different options, beside another game, which is
docs/AP1_PLAN.md §8's "the same game more than once" case -- checks the two
runs are identical, and writes each SMAS slot's slot_data to
fixtures/slot_data/<name>.json. The port's RandomizerCheck (--only apworld)
reads those through ParseSlotData and RecordsFromArchipelago, so a change on
either side that the other does not follow fails there. Rerun this after
changing what fill_slot_data writes, the level shuffle, or the options.

Generate.py's module updater is skipped: it wants every bundled world's
requirements, and generation only needs the worlds the YAMLs name.
"""

from __future__ import annotations

import argparse
import json
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
PLAYERS = HERE / "fixtures" / "players"
SLOT_DATA = HERE / "fixtures" / "slot_data"
SEED = 777

# Run inside the Archipelago checkout (cwd), by its own interpreter.
GENERATE = """
import os, runpy, sys
sys.path.insert(0, os.getcwd())
import ModuleUpdate
ModuleUpdate.update = lambda *a, **k: None
sys.argv = ["Generate.py"] + sys.argv[1:]
runpy.run_path("Generate.py", run_name="__main__")
"""

DUMP = """
import glob, json, os, pickle, sys, zipfile, zlib
sys.path.insert(0, os.getcwd())
archive = glob.glob(os.path.join(sys.argv[1], "*.zip"))[0]
with zipfile.ZipFile(archive) as z:
    raw = z.read(next(n for n in z.namelist() if n.endswith(".archipelago")))
data = pickle.loads(zlib.decompress(raw[1:]))
out = {info.name: data["slot_data"][p] for p, info in data["slot_info"].items()
       if info.game == "Super Mario All-Stars"}
print(json.dumps({"slot_data": out, "locations": repr(sorted(data["locations"].items()))}))
"""


def generate(python: str, archipelago: pathlib.Path, out: pathlib.Path) -> dict:
    subprocess.run([python, "-c", GENERATE, "--player_files_path", str(PLAYERS), "--outputpath", str(out),
                    "--seed", str(SEED)], cwd=archipelago, input="\n", text=True, check=True,
                   stdout=subprocess.DEVNULL)
    dump = subprocess.run([python, "-c", DUMP, str(out)], cwd=archipelago, text=True, check=True,
                          capture_output=True)
    return json.loads(dump.stdout)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--archipelago", type=pathlib.Path, required=True, help="an Archipelago checkout")
    parser.add_argument("--python", required=True, help="a Python with Archipelago's requirements")
    args = parser.parse_args()
    subprocess.run([sys.executable, str(HERE / "build_apworld.py"), "--install", str(args.archipelago / "worlds")],
                   check=True)
    with tempfile.TemporaryDirectory() as tmp:
        first = generate(args.python, args.archipelago.resolve(), pathlib.Path(tmp) / "a")
        second = generate(args.python, args.archipelago.resolve(), pathlib.Path(tmp) / "b")
    if first != second:
        sys.exit("two generations of one seed differ")
    print(f"deterministic: two generations of seed {SEED} are identical")
    if SLOT_DATA.exists():
        shutil.rmtree(SLOT_DATA)
    SLOT_DATA.mkdir(parents=True)
    for name, data in sorted(first["slot_data"].items()):
        path = SLOT_DATA / f"{name}.json"
        path.write_text(json.dumps(data, sort_keys=True, indent=1) + "\n", encoding="utf-8", newline="\n")
        print(f"{name}: {path.relative_to(HERE.parent)}")


if __name__ == "__main__":
    main()
