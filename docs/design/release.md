# Release builds

The engine ships as a Flatpak bundle that runs on Linux, the Steam Deck included, from the desktop or from Steam's
Game Mode as a non-Steam game. The bundle holds the engine and its field rules, nothing of the game: each player
gives their own ROM. Windows is not built yet (open-items.md O10).

## The bundle

`packaging/io.github.justawhitebloodcell.PtEngine.yml` is the Flatpak manifest: the Freedesktop 26.08 runtime and SDK
the README builds with, a Release build of `pt_play` (Vulkan and OpenGL, SDL3 from the runtime), the field rules
`scripts/field/` and the pinned sources of `cmake/sources.cmake`, by the same hashes. The app id and its name, PT
Engine, leave out the game's name.

    tools/package.py                 build/io.github.justawhitebloodcell.PtEngine.flatpak
    tools/package.py --install-deps  fetches the runtime and SDK from Flathub first

`package.py` refuses a manifest whose pinned files differ from `cmake/sources.cmake` (`tools/packaging/test_package.py`),
builds with the host's flatpak-builder or Flathub's `org.flatpak.Builder` into `build/package/`, and writes the
bundle, which names Flathub for its runtime.

`.github/workflows/release.yml` builds and tests on each push to main (the tests skip their ROM parts), uploads the
bundle as an artifact, and attaches it to a release on a `v*` tag.

## The sandbox

The app asks for the GPU (`--device=dri`), gamepads (`--device=input`), Wayland with X11 as a fallback, PulseAudio,
and read-only the folders where the ROM is looked for (The ROM): `~/Emulation/roms`, `/run/media`, `~/ROMs`, `~/roms`
and Downloads. Nothing else of the home folder. A ROM elsewhere comes through the file chooser portal. Its own folders are the Flatpak's
under `~/.var/app/io.github.justawhitebloodcell.PtEngine/`: `config/pokemon-platinum-pc/` (controls and the ROM's
path), `data/game.sav` (the save) and `cache/pokemon-platinum-pc/` (converted assets). The window's title is the
app's name, PT Engine.

## The ROM

`pt_play` with a window and no `--rom` reads the path in `rom-path.txt` in its config folder
(`user::configDirectory`). With none, or one that
names no file, it looks for the ROM: the first `.nds` file whose header says Platinum (US), in EmuDeck's
`~/Emulation/roms/nds`, the same folder on an SD card under `/run/media`, then `~/ROMs`, `~/roms` and `~/Downloads`
(and an `nds` folder in each). Only the header's 512 bytes are read. With none found, it opens the system's
open-file dialog (SDL's, which in the Flatpak is the portal's). It keeps the path found or chosen. The portal's path stays readable on later runs. `--rom` and `PT_ROM` still win, and a run without a
window (`--picture`, `--bench`) still needs one of them. Nothing downloads a ROM. `rom_pick_test` checks the kept
path: read back, replaced, and not kept when it names no file or is empty; and the search, on synthetic images: another
game, a file shorter than a header and a file not named `.nds` are passed over, and EmuDeck's folder comes first.

## On a Steam Deck

1. In Desktop Mode, copy the bundle to the Deck and install it:
   `flatpak install --user io.github.justawhitebloodcell.PtEngine.flatpak` (the runtime comes from Flathub).
2. Put the ROM in `~/Emulation/roms/nds` (EmuDeck's folder, on the Deck or its SD card), `~/ROMs` or Downloads, and
   PT Engine finds it. Elsewhere, run PT Engine once from the application menu and pick it in the dialog. Either is
   remembered.
3. In Steam: Add a Game, Add a Non-Steam Game, tick PT Engine. Steam runs it with `flatpak run`.
4. In Game Mode it starts at the title. Steam Input's gamepad is read as a gamepad; the controls are the engine's
   (docs/design/controls.md).

To give the ROM without the dialog, let the app read its folder and pass it:
`flatpak override --user --filesystem=/path/to/folder:ro io.github.justawhitebloodcell.PtEngine`, then the launch
options `--rom /path/to/folder/game.nds`. If a gamepad is not seen (a Flatpak older than 1.15.6 does not know
`--device=input`), `flatpak override --user --device=all io.github.justawhitebloodcell.PtEngine`.

## Checks

The README's Release row counts these checks, done when they were seen to pass. 5 of 11 are done.

1. Done: `tools/package.py` builds the bundle (2.1 MB: the two programs, the field rules, the desktop file, metainfo
   and icon), on a Linux desktop (KDE, Wayland).
2. Done: `flatpak install --user` installs it there.
3. Done: `flatpak run` with no `--rom` opens the portal's file dialog, filtered to `.nds`.
4. Done: with the path kept in `rom-path.txt` and its folder readable, it runs to the title from the local ROM.
5. Done: `rom_pick_test` passes (the kept path and the search, The ROM).
6. A ROM picked in the dialog runs to the title, and the next run finds it without the dialog.
7. The CI workflow passes on GitHub and uploads the bundle. Runs up to 2026-12-19 failed: the Release build (`-O3`)
   stopped on GCC's array-bounds warning in `tests/zone_test.cpp`, from the test blocks of `tests/model_fixture.h`,
   which `tools/check.py`'s unoptimised build does not give. The fixture now reserves the block's size first; the
   Release build and its tests pass in the SDK locally. The run for that change passed the build and tests and then
   failed in the Bundle step; its log needs a sign-in, so the cause is not known. Building without rofiles-fuse
   (ebf18b19) did not change it. The workflow now uses Flathub's `org.flatpak.Builder`, as a desktop does and as the
   local build that passes does, in place of the distribution's older flatpak-builder. The runs with it, up to
   87d2cde0, still failed in the Bundle step with exit code 1. The step now gives its last 30 lines as the check's
   annotations, which anyone can read. They showed the cause (run 50466135529): the sandboxed builder said "Unable
   to find sdk org.freedesktop.Sdk version 26.08", which the workflow had installed with `--user`. `tools/package.py`
   now gives the builder the host's user installation (`FLATPAK_USER_DIR`). The run for that (cf50bf41) failed the
   same way, though locally the sandboxed builder lists the user SDK with or without it; so the cause is still not
   known. The Bundle step now has the builder install what it needs from Flathub itself (`--install-deps`), and a
   failure adds to the annotations what the sandboxed flatpak sees of the user installation. Its run (11520d0d)
   showed the cause: installing the SDK, the sandboxed builder's flatpak said "Cannot autolaunch D-Bus without X11
   $DISPLAY". The sandboxed builder reaches the host's flatpak over the session bus, which a runner has none of (a
   desktop has one, so the local build passes). The step now runs under `dbus-run-session`.
8. On a Steam Deck in Desktop Mode, the bundle installs and runs to the title.
9. In Game Mode, as a non-Steam game, it starts at the title.
10. Under gamescope, the file dialog shows and a pick goes through.
11. In Game Mode, Steam Input's gamepad plays with the engine's controls.

Not tested: a real Steam Deck (8, 9, 11), gamescope (10), a pick through the dialog to the end (6), and a passing
CI run on GitHub (7).
