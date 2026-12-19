# The Pokétch's pictures

What the Pokétch's apps draw from `graphic/poketch.narc`, as far as the engine reads it: the color changer's colours
and the marking map's background and sprites. The apps' behaviour and the engine's panel:
[poketch.md](../design/poketch.md).

## The archive

`confirmed` by `tools/re/check_poketch.py` on the ROM (static, 2026-12-19), unless marked. The explainer named the
members and what each app does with them (`~/pt-explainer/out/poketch-apps-2.txt` and `-3.txt`); only what the
checker shows is written here as confirmed. Every member is a 2D file of [graphics-2d.md](graphics-2d.md).

- The archive has 126 members.
- **The colours** (member 0): a 4-bit palette file holding at least 0x200 bytes of 15-bit colours (the top bit clear).
  These are eight colour sets of 0x40 bytes, each two rows of 16 colours. The color changer's colour c (0-7) is set c:
  its first row is the app's palette and its second a second palette (`likely`, from the explainer's reading). The
  set's number is bits 3-5 of the Pokétch's first save byte (`likely`).
- **The marking map's background**: member 115 is a 256 x 192 screen, the whole lower screen, with two bytes an
  entry. Every entry's tile is in member 117 (4-bit tiles, 108 of them), and every entry takes palette row 0. The
  engine draws it in the colour set's first row (`guess`: the row-0 slot is the one the colour set fills).
- **The marking map's sprites**: member 120 is 4-bit tiles, and member 118 is cells (13 of them) with 119 as their
  animations. That they are the six marks and the roamers' dots is a `guess`.

## How the engine reads it

`apps::readPoketchArt` (`src/apps/poketch_art.h`) reads members 0, 115, 117, 118 and 120 with the 2D readers. It
refuses an archive whose colours are not eight 4-bit sets, whose map screen is not 256 x 192, or whose screen names a
tile past member 117's, and names the member in its error. `tests/poketch_art_test.cpp` builds a synthetic archive
with good, cut and wrong members; with `PT_ROM` set, it also reads the player's archive.

Not yet confirmed by a harness run: that the color changer shows set c, and that the map takes row 0 of it. The
check is to set the save's colour bits, open the color changer and the marking map, and compare the lower screen's
colours with the set.
