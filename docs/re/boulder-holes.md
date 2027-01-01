# Boulder holes

What a hole is in the Distortion World (zones 579 and 580), which pushes it allows and how a boulder falls into it.
ROM `CPUE` rev 0; runs start from the house state of `script_commands.py` (`field-house-jit.dst`) in interpreter mode.
Pushing itself: [field-movement.md](field-movement.md), Strength.

## Runs

| Run | Start | Push |
|---|---|---|
| `tools/harness/field_holes.py` | warp into zone 579 | boulder 0x80 right from (75, 68) onto (76, 68), a pit |
| `tools/harness/field_fill.py`, through | zone 580, the progress word written to bits 3-5 as it loads (as after all three boulders sank in 579) | boulder 0x82 from (86, 56) left onto (85, 56), value 0xFFFFFFFF |
| `tools/harness/field_fill.py`, fill | as above | boulder 0x82 from (86, 56) down to (86, 60), then left onto (85, 60), value 8 |
| `tools/harness/audio_boulder.py` | the runs of `field_holes.py` (zone 579) and `field_strength.py` (zone 245, no hole) | the sounds asked |

## The table

Overlay 9 holds the holes. `confirmed`: the harness reads them from RAM after a warp into zone 579; the engine reads
them from the ROM (`sim::parseHoles`), and `field_test` finds the rows the harness shows.

| Fact | Value |
|---|---|
| File offset in overlay 9 | 0x97BC |
| RAM | 0x0225311C, the overlay loaded at 0x02249960 |
| Row | 12 bytes: u32 zone, s16 x, s16 z, u32 value |
| End | a row of zone 593 (the zone count) |
| Rows in the ROM | 14 |
| Zone 579 | 3 rows, each value 17 |
| Zone 580 | 11 rows, values 6, 7, 8 and 0xFFFFFFFF |

## The push

In zones 579 and 580 a boulder is pushed onto a hole tile even when the tile would stop it (the hole tiles are
walls), whatever the row's value. `likely`: the explainer's reading.

| Fact | Confidence | Evidence |
|---|---|---|
| Each push counts game record 0x37 on the frame it starts, hole or not | `confirmed` | `field_fill.py`, its pushes in zone 580 |
| Each push asks sound 0x627 on the frame it starts, hole or not | `confirmed` | `field_fill.py` in zone 580; `audio_boulder.py` in zone 579 and, with no hole, in zone 245 |

## The fall

The row's value picks the fall.

| Value | Fall | Confidence | Evidence |
|---|---|---|---|
| 17 | a pit | `confirmed` | `field_holes.py` |
| 6, 7 or 8, while progress bit 6, 7 or 8 is clear | a hole filled once | `confirmed` for 8 | `field_fill.py`, fill |
| any other, 0xFFFFFFFF included, or 6-8 with the bit set | the boulder falls through | `confirmed` for 0xFFFFFFFF | `field_fill.py`, through |

Common to every fall, from the runs of `field_holes.py` and `field_fill.py` (no confidence word given):

| Fact | Value |
|---|---|
| Boulder k's id | 0x80 + k |
| Boulder reaches the hole's tile | 31 frames into the push, as any push |
| First update of the fall | 3 frames after the boulder reached the hole's tile |
| Updates | one every 2 frames |

### 17, a pit

`confirmed` by `field_holes.py` unless the row says otherwise.

1. The height drops 0x8000 an update until it is at most 0x730000, and then takes 0x730000 (from 0x810000: 28 drops,
   the last 57 frames after the boulder reached the tile).
2. On that frame:

| Change | Value |
|---|---|
| Progress word | bit 3 + k set, bit k cleared |
| Record's zone word (+0x0C; the explainer first read it as a movement code) | 0x244, zone 580, whose list then holds the boulder |
| Boulder | stays on the tile as floor |
| Player | does not move |
| Sound | 0x623 (`confirmed` by `tools/harness/audio_boulder.py`) |

### 6, 7 or 8, a hole filled once

`confirmed` for value 8 by `field_fill.py`, fill, unless the row says otherwise.

| Updates | Height drop an update | Other |
|---|---|---|
| 8 | 0x2000 | drawn x moves 0x2000 on the way the boulder was pushed each update (a tile in all) |
| 4 | 0x4000 | |

On the last of those 12 updates (25 frames after the boulder reached the tile):

| Change | Value |
|---|---|
| Progress word | that bit (6, 7 or 8) set, bit 3 + k cleared |
| Id | 0x90 + k |
| Tile | one on, and 4 tile heights (0x20000) down |
| Sound | 0x623 |

32 updates later (89 frames after the boulder reached the tile), by value:

| Value | Progress bit cleared | Zone 580's own script that starts | Confidence |
|---|---|---|---|
| 6 | 15 | 5 | `likely`: the explainer's reading (commit 2f9deb18); value 6 is not run |
| 7 | 14 | 7 | `likely`: the explainer's reading (commit 2f9deb18); value 7 is not run |
| 8 | 13 | 6 | `confirmed`, `field_fill.py` |

The scripts are in script file 387: a cry, a message, and a figure leaves.

| Fact | Value | Confidence |
|---|---|---|
| Shake | the picture is up and down one pixel (the record's +0x8C, 0x1000) by turns, up first, for the first 7 of those 32 updates: frames 27 to 40 | `confirmed`, `tools/harness/boulder_looks.py` |
| Flag 0x9AD | set on the update after the script starts, with bits 6, 7 and 8 all set | `likely`, the explainer's reading |

### Falls through

`confirmed` for 0xFFFFFFFF by `field_fill.py`, through. Value 6-8 with its bit set is not run.

| Updates | Height drop an update |
|---|---|
| 8 | 0x2000 |
| 4 | 0x4000 |
| 40 | 0x8000 |

On the last (105 frames after the boulder reached the tile):

| Change | Value |
|---|---|
| Progress word | bit k set, bit 3 + k cleared |
| Boulder | deleted |
| Sound | none |
| Hole | stays |
| Player, zone | do not change |

## The word on entering

Zone 573's level script runs 754, which clears the special slot, and overlay 9's first setup then writes the word anew.
Run: `tools/harness/distortion_second_entry.py`, 2027-01-01: 221's own tail into 573, with the slot as a first visit
leaves it (the word 0xFC38, the three boulders sunk; lift bits 0x7D7) planted as 754 starts.

| Flag 0x9AD | The word in 573 | Confidence |
|---|---|---|
| clear | 0x7: the boulders are back in 579 | `confirmed` |
| set | 0x1DC0: bits 6, 7 and 8 (the holes filled) and 10, 11 and 12 (579's scenes) | `confirmed` |

The lift bits are 0x88 in both. So a player who filled the three holes, then lost to Cyrus or Giratina, need not do it
again. 582's own level script runs 754 too; what the word is in 581 after that is the explainer's reading (`likely`) and
not made.

## In the engine

| Part | What it does |
|---|---|
| `FieldWorld::holeAt` | answers from the table |
| The rules' input | a boulder beside the player is pushable when the tile past it is a hole, whatever stops it |
| `FieldState::fall` | starts when a push ends on a hole and plays the fall of the hole's kind, one handler a kind, as above |
| `FieldState::holeScript` | asks a filled hole's script, which play starts, setting flag 0x9AD with it when bits 6-8 are all set (`sim::allFilled`) |
| People's heights | the zone's own, so the pit's floor is 0x730000 less zone 579's origin of 128 tiles ([distortion-world.md](distortion-world.md)) |
| `FieldState::distortion` | the progress word: kept and saved, decides which listed people are up; a warp into the Distortion World from outside it writes it as above (`FieldWorld::enter`) |
| `apps::AudioCues` | play sounds 0x627 and 0x623 |

The drawing slides and shakes a filled hole's boulder (`apps::fallShift`). Not copied (O96): game record 0x37.
