# The field's weather

What weather a zone gets, and how each of the 31 kinds is drawn. The engine's picture:
[design/weather.md](../design/weather.md). `likely` where no run is named: the explainer's reading of overlay 5.
The names (rain, snow) say how a kind looks.

## Which weather

- The zone header's byte 0x14 ([encounter-tables.md](encounter-tables.md)) is the word, set on every zone change, by a
  warp or over a grid's edge. `confirmed` for warps by `tools/harness/weather_kinds.py`: Route 201's byte set to each
  of 0-30 before a warp gives that word, and that picture.
- Values 0x20-0x24 (zones 371, 373, 383, 340 and 165) pick a column of a calendar: a row of 5 bytes for each day of the
  year at 0x020E98F4, 366 rows; a year that is not a leap year passes over the row of 29 February. `confirmed` by
  `tools/harness/weather_calendar.py`: a warp to each zone on four dates of 2026 and 2028, 20 of 20 as the table says.
  The date is the RTC's (its cache at 0x021BF5D8), not the last reading the save keeps, which changes nothing. While the
  DS clock's change is punished the row is 1 (`likely`, the explainer's; the engine has no such time).
- Flag 0x97A (command 464, Flash) makes the word 0 where it would be 16, and 0x97B (465, Defog) where it would be 14.
  Both hold through warps between zones of map type 3 (the header's u16 at 0x16, bits 0-6); a warp into any other type
  clears both, before the new zone's word is chosen. `confirmed` by `tools/harness/weather_zones.py`: zones 284 (16) and
  219 (14) of type 3, Route 201 (type 2) and zone 359 (14, type 4). That a walk over an edge clears neither is `likely`.
- 717's effect 26 leaves the word alone and ends at 718 or the next zone change.

## The kinds

A kind's parts: the DS's fog, one background layer over the 3D picture, and up to 48 sprites. Pictures of all of them:
`tools/harness/weather_kinds.py`. The rows of overlay 5's table at 0x02201D78 (28 bytes) name the sprite art and the
background; the background rows at 0x021F8D90 name palette, tiles and map in `data/weather_sys.narc`, and its members
61-64 the sprites'.

Fog: `slope, offset, color`, faded a level each N steps. Entry i of the 32-entry density table is 4 (i - level / 4),
not below 0, and the level goes from 127 to 0. On the way out it goes a level each step, in kind 5 each second one.
Layers: `row at a/b`, a sixteenths of the layer over b of the picture.

| Kind | Sprites | Layer | Fog, N |
|---|---|---|---|
| 0 | | | |
| 1 | | 5 at 4/12 | |
| 2 | rain | | 3, 0x726F, 0x6B5A, 1 |
| 3 | heavy rain | | 3, 0x6F6F, 0x6B5A, 1 |
| 4 | 3's, with 17's lightning | | 3's |
| 5 | light snow | | 3, 0x726F, 0x6B5A, 1 |
| 6 | snow | | 3, 0x6D6F, 0x6318, 2 |
| 7 | blizzard | 0, moving | 3, 0x6B6F, 0x6318, 1 |
| 8 | | 6 at 16/0, behind the zone | 5, 0x7A0F, 0x7FFF, 2 |
| 9 | falling ash | 3, slowly down | 3, 0x6F2F, 0x3A94, 1 |
| 10 | sandstorm | 1, moving | 3, 0x6EEF, 0x169A, 1 |
| 11 | glitter | | 3, 0x716F, 0x6B5A, 1 |
| 12 | rising motes | | |
| 13 | | 8 at 16/0, behind the zone | |
| 14 | | 6 at 9/7 | 6, 0x7555, 0x7FFF, 1 |
| 15 | | 6 at 9/7 | 7, 0x764F, 0, 1 |
| 16 | | 7, the dark with a round hole | |
| 17 | | 4, lightning | |
| 18, 19 | | | 3, 0x716F or 0x658F, 0x6B5A, 2 |
| 20 | | 2, a glow | |
| 21 | 6's | none seen in 130 frames after a warp; 0 by the table | 3, 0x6F6F, 0x6318, 2 |
| 22 | 10's | | |
| 23 | | 9 at 7/9 | 3, 0x692F, 0x7FFF, 1 |
| 24, 25 | | 10, breathing | 5, 0x6FAF, 0, with a table of its own |
| 26 | | | 3, 0x65EF, 0x1842, 1 |
| 27, 28, 29 | | | 2, 0x672F, 0x7B2D, 0x0014 or 0x5000, 1 |
| 30 | | | 1, 0x4B6F, 0x0421, 1 |

Asked for by a warp, a kind is complete at once, its sprites run ahead; over an edge the old one fades out, then the
new one in. Sprites are drawn from the Mersenne twister, never the main generator (`likely`).

## Its clock

The weather goes a step every second frame. `confirmed` 2026-12-25 by `tools/harness/weather_steps.py`, on the edge
between Routes 206 and 207 with weather words set in their headers:

| What | Kinds | In frames |
|---|---|---|
| The sprites change | 2, 3, 5, 6, 9, 11, 12 (over the edge); 2, 6, 7, 9, 10 (after a warp) | every second one |
| A layer comes and goes | 8 and 14; 13 | 60; 16 |
| The old fog goes | 2, 6, 8, 14 | about 254 |
| A new weather begins after the word changes | 2, 3, 5, 6, 8, 9, 11, 14 | 31 |
| An old one begins to go after it | 8, 13, 14 | 7 to 13 |

One film of the same edge, not kept as a check: the fog of 3 goes as 2's, of 9 and 11 in 277 and 299 frames, and of 5
is still there after 580 (`likely`; by the table 5 takes 508). It also counted the entries of sprite memory each kind
had used so far. They grow as our sprites do when both go at this pace, within about 50 frames: 28 in both for kind 2,
and 48, 47, 42 and 17 for 6, 10, 11 and 12 where we make 52, 52, 50 and 20, off the screen included. Kind 3 uses 70
where we make 49 sprites; why is not known. How many show at once was not counted, as used entries stay in the memory.

Kinds 1, 15, 16, 18, 19, 21, 22, 23 and 26 to 30 are only taken to follow it. Of the lights and breaths, 17, 20, 24 and
25 were seen to change by it. A step of the layer of 7 moves it 24 pixels left and 12 down, and of 10 12 and 6; the
layer of 9 goes a pixel down in about 8 frames (`confirmed` by the best fit of each picture on the one before).

**Lightning** (17, and 4 with 3's rain). The layer's strength, in hundredths of a sixteenth, goes up for two steps by 200
to 679 a step, then down to 0, twice in three by 36 a step and else by 200. The next flash begins 0 to 14 steps after a
fast one, and after a slow one half the step up plus 0 to 119 steps. `likely`: the explainer's numbers; 6 flashes of 17
in 1,500 frames after a warp, by BLDALPHA, fit them. The colors are added to the picture's, which stays whole
(BLDALPHA's second half is 31): between strengths 1 and 8 a color of 10 of 31 goes to 23, where a mix would give about
20 (`confirmed`, 2026-12-25). It has sounds, 0x63D for the slow and 0x63C for the fast (`likely`).

The layers of 8 and 13 show only where the zone draws nothing, and the fog goes by each pixel's own depth: `confirmed`
2026-12-25 beside the same places with the header's byte set to 0 (`weather_kinds.py` takes such places as ZONE:X:Z).
At zone 220's (31, 12), kind 13, every pixel that was black without the weather shows the layer, a purple sky, and no
other pixel changes. In zones 288 (110, 500) and 354 (391, 724), kind 8, the low ground beside the cliffs is white with
fog and the ground at the player's height, in the same rows, is clear. At nine more places of both kinds the
zone fills the screen and no pixel changes; in zone 172 only the moving sea differs, which was not told apart.

## Not known

The light table and moving textures are not weather: [open-items.md](../open-items.md), O21 and O275.
