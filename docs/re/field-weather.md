# The field's weather

What weather a zone gets, and how each of the 31 kinds is drawn. The engine's picture:
[design/weather.md](../design/weather.md). `likely` where no run is named: the explainer's reading of overlay 5.
The names (rain, snow) say how a kind looks.

## Which weather

The word is the zone header's byte 0x14 ([encounter-tables.md](encounter-tables.md)).

| Rule | Confidence, evidence |
|---|---|
| The word is set on every zone change, by a warp | `confirmed` by `tools/harness/weather_kinds.py`: Route 201's byte set to each of 0-30 before a warp gives that word, and that picture |
| The word is set on every zone change over a grid's edge | |
| Values 0x20-0x24 pick a column of a calendar ([The calendar](#the-calendar)) | see there |
| Flag 0x97A (command 464, Flash) makes the word 0 where it would be 16 | `confirmed` by `tools/harness/weather_zones.py` (below) |
| Flag 0x97B (465, Defog) makes the word 0 where it would be 14 | `confirmed`, as above |
| Both flags hold through warps between zones of map type 3 (the header's u16 at 0x16, bits 0-6) | `confirmed`, as above |
| A warp into any other map type clears both, before the new zone's word is chosen | `confirmed`, as above |
| A walk over an edge clears neither | `likely` |
| 717's effect 26 leaves the word alone, and ends at 718 or the next zone change | |

`weather_zones.py` warps to zones 284 (16) and 219 (14) of type 3, Route 201 (type 2) and zone 359 (14, type 4).

### The calendar

| Rule | Confidence, evidence |
|---|---|
| Header values 0x20-0x24 (zones 371, 373, 383, 340 and 165) pick a column of the calendar | `confirmed` (below) |
| The calendar: at 0x020E98F4, a row of 5 bytes for each day of the year, 366 rows | `confirmed` (below) |
| A year that is not a leap year passes over the row of 29 February | `confirmed` (below) |
| The date is the RTC's (its cache at 0x021BF5D8), not the last reading the save keeps, which changes nothing | `confirmed` (below) |
| While the DS clock's change is punished, the row is 1 | `likely`, the explainer's; the engine has no such time |

`confirmed` by `tools/harness/weather_calendar.py`: a warp to each zone on four dates of 2026 and 2028, 20 of 20 as
the table says.

## The kinds

A kind's parts: the DS's fog, one background layer over the 3D picture, and up to 48 sprites. Pictures of all of them:
`tools/harness/weather_kinds.py`.

| Table | Address | Names |
|---|---|---|
| Overlay 5's kinds, rows of 28 bytes | 0x02201D78 | the sprite art and the background |
| The backgrounds | 0x021F8D90 | palette, tiles and map in `data/weather_sys.narc` |
| `data/weather_sys.narc`, members 61-64 | | the sprites' art |

Fog column: `slope, offset, color`, faded a level each N steps. The level goes from 127 to 0. Entry i of the 32-entry
density table, not below 0:

    density[i] = 4 (i - level / 4)

| Fog on the way out | Pace |
|---|---|
| Kind 5 | a level each second step |
| Every other kind | a level each step |

Layer column: `row at a/b`, a sixteenths of the layer over b of the picture.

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
| 21 | 6's | none seen in 130 frames after a warp (897aa5b6); 0 by the table; the engine draws none (src/apps/weather_view.cpp) | 3, 0x6F6F, 0x6318, 2 |
| 22 | 10's | | |
| 23 | | 9 at 7/9 | 3, 0x692F, 0x7FFF, 1 |
| 24, 25 | | 10, breathing | 5, 0x6FAF, 0, with a table of its own |
| 26 | | | 3, 0x65EF, 0x1842, 1 |
| 27, 28, 29 | | | 2, 0x672F, 0x7B2D, 0x0014 or 0x5000, 1 |
| 30 | | | 1, 0x4B6F, 0x0421, 1 |

| Case | Rule | Confidence |
|---|---|---|
| Asked for by a warp | the kind is complete at once; its sprites run ahead | |
| Over an edge | the old kind fades out, then the new one in | |
| Sprite randomness | drawn from the Mersenne twister, never the main generator | `likely` |

## Its clock

The weather goes a step every second frame. `confirmed` 2026-12-25 on the edge between Routes 206 and 207 with weather
words set in their headers, by `tools/harness/weather_steps.py`. The tool checks only the rows marked "checked"; the
other rows have neither a checker nor a named run (O311).

| What | Kinds | In frames | `weather_steps.py` |
|---|---|---|---|
| The sprites change, over the edge | 2, 3, 5, 6, 9, 11, 12 | every second one | checked |
| The sprites change, after a warp | 2, 6, 7, 9, 10 | every second one | not checked |
| A layer comes | 8 and 14; 13 | 60; 16 | checked |
| A layer goes | 8 and 14; 13 | 60; 16 | not checked |
| The old fog goes | 2, 6, 8, 14 | about 254 | checked |
| A new weather begins after the word changes | 2, 6, 8, 14 | 31 | checked, by the fog |
| A new weather begins after the word changes | 3, 5, 9, 11 | 31 | not checked |
| An old one begins to go after it | 8, 13, 14 | 7 to 13 | not checked |

One film of the same edge, not kept as a check:

| What | Seen |
|---|---|
| Fog going | the fog of 3 goes as 2's, of 9 and 11 in 277 and 299 frames, and of 5 is still there after 580 (`likely`; by the table 5 takes 508) |
| Kind 5's two values | 580: the film's frames, with the fog still there; 508: 127 levels at a level each second step, two frames a step. The engine takes 508 (`out` 2 in src/apps/weather_view.cpp) |
| Sprite memory used so far, against our sprites | grows as ours does when both go at this pace, within about 50 frames |
| Kind 2 | 28 entries; we make 28 |
| Kinds 6, 10, 11, 12 | 48, 47, 42 and 17 entries; we make 52, 52, 50 and 20, off the screen included |
| Kind 3 | 70 entries; we make 49 sprites; why is not known |
| How many show at once | not counted, as used entries stay in the memory |

| Kinds | By the clock |
|---|---|
| 1, 15, 16, 18, 19, 21, 22, 23, 26 to 30 | only taken to follow it |
| 17, 20, 24, 25 (the lights and breaths) | seen to change by it |

Layer movement, `confirmed` by the best fit of each picture on the one before (no tool repeats it: O311):

| Layer of kind | Movement |
|---|---|
| 7 | 24 pixels left and 12 down a step |
| 10 | 12 pixels left and 6 down a step |
| 9 | a pixel down in about 8 frames |

**Lightning** (17, and 4 with 3's rain). The layer's strength is in hundredths of a sixteenth.

| Part | Rule | Confidence |
|---|---|---|
| Rise | up for two steps, by 200 to 679 a step | `likely`: the explainer's numbers; 6 flashes of 17 in 1,500 frames after a warp, by BLDALPHA, fit them |
| Fall | down to 0, twice in three by 36 a step (slow) and else by 200 (fast) | `likely`, as above |
| After a fast flash | the next begins 0 to 14 steps later | `likely`, as above |
| After a slow flash | the next begins half the step up plus 0 to 119 steps later | `likely`, as above |
| Blend | the colors are added to the picture's, which stays whole (BLDALPHA's second half is 31): between strengths 1 and 8 a color of 10 of 31 goes to 23, where a mix would give about 20 | `confirmed`, 2026-12-25 (no tool repeats it: O311) |
| Sounds | 0x63D for the slow, 0x63C for the fast | `likely` |

**Layers of 8 and 13 and the fog's depth.** The layers of 8 and 13 show only where the zone draws nothing, and the fog
goes by each pixel's own depth. `confirmed` 2026-12-25 beside the same places with the header's byte set to 0
(`weather_kinds.py` takes such places as ZONE:X:Z):

| Place | Kind | Seen |
|---|---|---|
| Zone 220's (31, 12) | 13 | every pixel that was black without the weather shows the layer, a purple sky; no other pixel changes |
| Zones 288 (110, 500) and 354 (391, 724) | 8 | the low ground beside the cliffs is white with fog; the ground at the player's height, in the same rows, is clear |
| Nine more places of both kinds | 8, 13 | the zone fills the screen and no pixel changes |
| Zone 172 | | only the moving sea differs, which was not told apart |

## Not known

- The light table and moving textures are not weather: [open-items.md](../open-items.md), O21 and O275.
- O311: `confirmed` rows with neither a checker nor a named run: the clock rows marked "not checked", the layer
  movement of 7, 9 and 10, and lightning's added blend.
