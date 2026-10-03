# Release builds

What a player downloads, and how it is made. Started 2026-10-02.

## The folder a player sees

```
SMAS-PC-Port/
├── SMASPort.exe
├── SMASEditor.exe
├── SDL3.dll  libssl-3-x64.dll  libcrypto-3-x64.dll  z.dll
├── cacert.pem
├── smas.apworld      the Archipelago world, for multiworld hosts
├── LICENSE  NOTICES.md  README.txt
└── (made on first run, always beside the exe)
    ├── Assets/       from the player's ROM
    ├── Save/         global.sav, normal/, randomizer/, ap/, packs/
    ├── Packs/
    ├── Captures/
    ├── settings.ini
    └── imgui.ini
```

It is portable: everything the apps write stays in this one folder, the way
Ship of Harkinian does it, so the folder can be moved or copied whole.

## Making it

```
cmake --preset windows-dist
cmake --build --preset windows-dist
cmake --install build/windows-dist --config Release
```

The folder lands in `dist/SMAS-PC-Port/` (git-ignored); zip that. The
`windows-dist` preset is `windows-release` plus:

- **`SMAS_PORTABLE`** (`Platform/DataRoot.h`). Both apps make the exe's
  folder their working directory at startup, after turning their
  command-line paths absolute, so a shortcut with another "Start in", a
  terminal elsewhere or a pack dropped on the exe still finds `Assets/` and
  `Save/`. Development builds leave it off and run from the repo root, so
  the probes and the docs' commands are unchanged. It also turns the
  SMB1 legacy `capture.*` files off by default (they went into the working
  directory's root).
- **`X_VCPKG_APPLOCAL_DEPS_INSTALL`**, so `cmake --install` deploys the
  DLLs vcpkg's libraries need beside the installed exes.
- Builds only `SMASPort`, `SMASEditor` and `apworld`, which runs
  `APWorld/build_apworld.py` (Python 3.8+ must be installed) so the
  release carries an APWorld made from the same commit's catalogue.

The `install()` rules at the end of `CMakeLists.txt` are the list of what
ships. Nothing else goes in: none of the `Tools/` executables, no `.lib`,
and **never `Assets/`, `rom/` or anything extracted from the ROM**.

## Data the port ships

Anything the game needs that is not from the ROM is compiled into the exe
or listed in the install rules -- never read from `Source/` or `docs/` at
run time, since those folders are not in a release. Today the only such
file read at run time is `cacert.pem`.

**The randomizer's hub maps** (`Source/Randomizer/Maps/hub`, made with
`SMASEditor --randomizer-maps`, `docs/EDITOR_PLAN.md` §9a) will be
compiled into `SMASPort.exe` when the randomizer starts using them, not
installed as a folder. The generator and the APWorld's regions are built
from the hub's exact contents, so a player-editable copy could make a seed
or a multiworld disagree with its own logic. The editor keeps editing the
source folder; the build embeds it.

## Not yet decided

- A version folder name or zip name (`SMAS-PC-Port-v0.8`).
- Whether the release keeps the developer panels (F1, Dev Tools).
