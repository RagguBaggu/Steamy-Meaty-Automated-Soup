# The SMAS APWorld

The Archipelago world for this port: game "Super Mario All-Stars", for
Archipelago 0.6.8 or later. The design is `docs/AP1_PLAN.md` (§5, §10); the
port's half of the protocol is `Source/Archipelago/` and
`Source/Randomizer/ArchipelagoRun.h` (the `slot_data` format).

- `smas/` is the world. `smas/data/catalog.json` is a copy of the port's
  `Source/Randomizer/Catalog.json` (from `Tools/CatalogExport`). Never edit
  the copy. `RandomizerCheck --only apworld` fails when the two differ.
- `build_apworld.py` refreshes that copy and writes `dist/smas.apworld`
  (gitignored). `--install <checkout>/worlds` also copies the world into an
  Archipelago checkout.
- `fixtures/players/` holds the YAMLs of a test multiworld: four SMAS players
  on different options, plus another game. `make_fixtures.py` generates it
  with that checkout's `Generate.py`, twice on one seed. It requires the two
  runs to be identical and writes each SMAS slot's `slot_data` to
  `fixtures/slot_data/`, which `RandomizerCheck --only apworld` checks.

```
py -3.13 APWorld/build_apworld.py --install build/Archipelago/worlds
cd build/Archipelago && ../ap-venv/Scripts/python.exe -m pytest worlds/smas/test -q
py -3.13 APWorld/make_fixtures.py --archipelago build/Archipelago --python build/ap-venv/Scripts/python.exe
```

To play: put `dist/smas.apworld` in an Archipelago install's
`custom_worlds/`, and use a YAML like those in `fixtures/players/`.
