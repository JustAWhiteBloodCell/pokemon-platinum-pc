# The sign with a place's name

The sign that slides in at the top left of the field when the player enters another place: when it comes, its
picture and its timing. ROM `CPUE` rev 0; both runs below use the interpreter (`jit=False`).

The explainer said where to look (overlay 5, 0x021DD9E8). Rows and tables with no confidence word are `confirmed`
by `place_sign.py`, or by the run they name. The engine: `apps::PlaceSign`, under the message box and the menus.

## Runs

| Tool | Start | What it does |
|---|---|---|
| `tools/harness/place_sign.py` | `twinleaf-edge.dst` | a walk from Twinleaf Town over the edge to Route 201 |
| `tools/harness/place_sign_warps.py` | `field-house-jit.dst`, then a warp by command 190 | out of a house into its town, into the house, between two caves of one place, out of a cave |

## Zone header bytes

| Byte | Meaning |
|---|---|
| 0x12 | the place, an entry of bank 433 |
| 0x13 | the sign's picture + 1; 0 for no sign |
| 0x16 | low 7 bits 4 or 5: a room (see [When it comes](#when-it-comes)) |

## When it comes

| Way in | Sign | Confidence | Evidence |
|---|---|---|---|
| On foot over a zone's edge | only when byte 0x12 changes | `confirmed` | `place_sign.py` |
| On foot over a zone's edge as a script walks the player | as without the script, while it still runs | `confirmed` | `script_border.py`: Route 201 to Twinleaf Town, the same 20 steps in and out, a frame sooner by its count |
| A warp | always, for the same place too, except into a room | `confirmed` | `place_sign_warps.py`: out of a house into its town, a sign; between two caves of one place, a sign |
| A warp into a room (byte 0x16 low 7 bits 4 or 5) | none | `confirmed`; kind 5 `likely` | `place_sign_warps.py`: into the house, none; kind 5 from the code |
| Script command 190 | none | `confirmed` | house to zone 65 |
| Fly, Dig, a new game, a loaded save | one | `likely` | |
| A new place while a sign is up | the sign goes out early, then the new place's sign comes | `likely` | not run |

## The picture

| Fact | Value |
|---|---|
| Picture n | members 2n (tiles) and 2n + 1 (colors) of `arc/area_win_gra.narc`, 9 in all |
| Tiles used | the first 85, 17 to a row |
| Size | 136 x 40 pixels with the shadow |
| Place | the screen's corner |
| Name | font 0, y 16 |
| Name colors | letters color 3, their shadow color 2 |

The name's x is 14 for "Route 201": all 274 pixels match (`confirmed`). For other names it is 12 to 15 by the name's
width (`likely`):

x = 8 + (e + 8) / 2

where e is what the width lacks of a multiple of 8; x is 12 when it lacks nothing.

## Timing

The sign moves 4 pixels a pass of 2 frames.

| Frames after the zone's change (walk) | The sign |
|---|---|
| 6 | first shows, 34 pixels up |
| 24 | all in |
| 146 | starts back up |
| 164 | gone |

After a warp the sign starts to slide before the picture comes back (`place_sign_warps.py`):

| Warp | Frames the slide starts before the picture |
|---|---|
| Out of a house | 16 |
| Between caves, and out of a cave | 8 to 11 |

The engine takes 16 frames outdoors and 10 elsewhere.

## Open

- What a menu or a battle does to the sign is not known.
