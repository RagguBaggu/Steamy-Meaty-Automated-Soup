Steamy Meaty Automated Soup
A native PC port of Super Mario All-Stars
=========================================

This folder holds no Nintendo data. The port needs your own copy of
Super Mario All-Stars (USA) for the SNES, as a .sfc or .smc ROM file.


Getting started
---------------

1. Run SMASPort.exe.
2. The first time, it asks for your ROM. Pick the file; the port copies
   the graphics, music and level data it needs into the Assets folder
   beside it. After that, the ROM file is not needed again.
3. Play.

If Windows says MSVCP140.dll or VCRUNTIME140.dll was not found, install
Microsoft's Visual C++ Redistributable (x64) and try again:
https://aka.ms/vs/17/release/vc_redist.x64.exe


Controls (keyboard; change them in the menu under Settings > Controls)
--------

  D-pad          Arrow keys
  B / A          Z / X
  Y / X          A / S
  L / R          Q / W
  Start          Enter
  Select         Right Shift

  Escape         The menu (settings, the randomizer, Archipelago)
  F11            Full screen
  F12            Save a capture of the current frame (to Captures)

Controllers work too, and can be set up on the same page.


What's in this folder
---------------------

  SMASPort.exe     The game
  SMASEditor.exe   The level and overworld editor
  *.dll            Libraries the two programs use
  cacert.pem       Certificates for connecting to Archipelago servers
  smas.apworld     The Archipelago world, for whoever hosts a multiworld
                   (see "Archipelago" below)
  LICENSE          The GNU General Public License, version 3
  NOTICES.md       Licences of the components this port uses

Made when you play:

  Assets\          Data copied from your ROM. Delete it to import again.
  Save\            Your save files. Back this folder up to keep them.
  Packs\           Content packs made with the editor, or downloaded
  Captures\        Frame captures (F12)
  settings.ini     Your settings
  imgui.ini        Menu window positions

Everything stays in this folder, so the whole folder can be moved or
copied to another computer. Keep Save\ and settings.ini when you install
a newer version over this one.


Archipelago
-----------

To play in an Archipelago multiworld, the host needs smas.apworld:
double-click it with Archipelago installed (or copy it into Archipelago's
custom_worlds folder). Archipelago's Launcher can then make a template
YAML of this game's options ("Generate Template Options"). In the port,
press Escape and open Network > Archipelago to connect.


Licence
-------

The port is free software under the GNU General Public License, version 3
or later (see LICENSE). That covers this port's own work, not Nintendo's
game. Super Mario All-Stars is a trademark of Nintendo; this project is
not affiliated with or endorsed by Nintendo.
