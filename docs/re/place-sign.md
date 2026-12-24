# The sign with a place's name

A sign slides in at the top left of the field when the player enters another place. The explainer said where to look
(overlay 5, 0x021DD9E8). `confirmed` by `tools/harness/place_sign.py` where nothing else is said: a walk from Twinleaf
Town to Route 201.

- A zone header's byte 0x12 is its place, an entry of bank 433; byte 0x13 less 1 is the sign's picture, 0 for no sign.
- On foot over a zone's edge the sign comes only when the place byte changes. After a warp it always comes, for the same
  place too, but into a room: a zone whose header byte 0x16 has 4 or 5 in its low 7 bits. Seen by
  `tools/harness/place_sign_warps.py`: out of a house into its town, and between two caves of one place, a sign; into
  the house none. Kind 5 is `likely`, from the code.
- After script command 190 none shows (house to zone 65). Fly, Dig, a new game and a loaded save bring one: `likely`.
- After a warp the sign starts to slide before the picture comes back: 16 frames before when out of a house, 8 to 11
  between caves and out of one. The engine takes 16 outdoors and 10 elsewhere.
- Picture n is members 2n (tiles) and 2n + 1 (colors) of `arc/area_win_gra.narc`, 9 in all: its first 85 tiles, 17 to a
  row, 136 x 40 pixels with the shadow, at the screen's corner. The name is in font 0 at y 16, its letters color 3
  and their shadow color 2. Its x is 14 for "Route 201", of which all 274 pixels match, and 12 to 15 by the name's
  width: `likely`, x = 8 + (e + 8) / 2, where e is what the width lacks of a multiple of 8; 12 when it lacks nothing.
- It moves 4 pixels a pass of 2 frames. From the zone's change, it first shows after 6 frames, 34 pixels up, is all in
  after 24, starts back up after 146 and is gone after 164.
- A new place while a sign is up sends it out early, and then its own comes: `likely`, not run. What a menu, a script or
  a battle does to it is not known.

The engine: `apps::PlaceSign`, under the message box and the menus.
