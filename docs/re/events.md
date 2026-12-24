# Events

ROM as in [rom.md](rom.md). Each zone's events: signs and other things to read, people and objects, warps, and
triggers on the ground. It covers where each stands and which script it runs. Scripts themselves are in
[game-scripts.md](game-scripts.md).

**Evidence.** `tools/re/check_events.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed` here, on
all 534 event files and all 593 zones. Layouts and ranges are `confirmed`. **The meaning of most fields is a `guess`**
from where the values fall, until the harness shows them ([Harness questions](#harness-questions)).

## Where

`fielddata/eventdata/zone_event.narc` (FAT id 331): 534 members. A zone names its file in word 0x10 of its header
([encounter-tables.md](encounter-tables.md)). Every file is some zone's (`confirmed`).

## File

Four sections, one after another, each a 4-byte count and that many records. Together they fill the file exactly.
`confirmed`.

| Section | Record | In the ROM |
|---|---|---|
| Signs | 20 bytes | 682 |
| People | 32 bytes | 3,555 |
| Warps | 12 bytes | 1,213 |
| Triggers | 16 bytes | 186 |

Positions are in tiles from the zone grid's top-left corner. Every event lies inside the zone's grid: width and depth
are 32 tiles per block of the grid ([maps.md](maps.md)). `confirmed`. Little-endian.

### Signs (20 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Script number |
| 2 | 2 | 0-2; guess: how it is read (kind 2: 262 events, all facing word 4, scripts from 8000 up; hidden items) |
| 4 | 4 | x |
| 8 | 4 | z |
| 12 | 4 | Zero (guess: height) |
| 16 | 2 | 0-5: which way the player must face to read it ([talking.md](talking.md), Signs; 0-4 `confirmed`, 5 `guess`) |
| 18 | 2 | Zero |

### People (32 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Local id (0-50); guess: what scripts call the person by |
| 2 | 2 | Look: 1-262; guess: which sprite |
| 4 | 2 | 0-54: the movement code, held in the person's record at +0x14 and read by script command 685 (`confirmed`, `field_people.py` and game-scripts.md); what each code does: [field-movement.md](field-movement.md#people-who-move-by-themselves) |
| 6 | 2 | 0-7; guess: a kind, as trainer or item |
| 8 | 2 | 0-1339; guess: a flag that hides the person when set |
| 10 | 2 | Script number; 0 or 0xFFFF for none (249 people) |
| 12 | 2 | 0-3: facing up, down, left, right |
| 14 | 2 | 0-117; guess: a parameter of the kind (sight range for trainers) |
| 16 | 2 | 0-6: how many steps a trainer of sight kinds 4 to 6 takes between two stops ([field-movement.md](field-movement.md#people-who-move-by-themselves)) |
| 18 | 2 | Zero |
| 20 | 2 × 2 | 0-13 and 0-10: how many tiles they may walk from this one in x and z (`confirmed` by `field_own_movement.py`) |
| 24 | 2 | x |
| 26 | 2 | z |
| 28 | 2 | Zero |
| 30 | 2 | 0-30; the height in tiles, 0x10000 each of the person's y; the person then stands on the ground nearest it (`confirmed` by `tools/harness/person_heights.py`, zones 35, 65, 350 and 363; one far from the player keeps the height as it is until their map block is held: field-movement.md, Far people) |

### Warps (12 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | x |
| 2 | 2 | z |
| 4 | 2 | Target zone, below 593, or 0xFFF (6 warps) |
| 6 | 2 | A warp of the target zone's event file: the player arrives there (`likely`) |
| 8 | 4 | Zero |

Word 6 is always a warp of the target zone (`confirmed`). Guess: target 0xFFF goes back to where the player came from.

### Triggers (16 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Script number |
| 2 | 2 × 2 | x, z |
| 6 | 2 × 2 | Width, depth (at least 1); the area lies inside the grid |
| 10 | 2 | Zero |
| 12 | 2 | Value (0-12) |
| 14 | 2 | A saved variable, 0x4000-0x7FFF ([variables](game-scripts.md#variables)) |

A walk that ends on a tile of the area runs the script while the variable equals the value (`confirmed` by
`tools/harness/field_trigger.py`; [field-movement.md](field-movement.md#step-triggers), Step triggers).

## Scripts

A script number picks a file and an entry as [game-scripts.md](game-scripts.md#script-numbers) describes: 1-1999 the
zone's own file (header word 4), 2000 and up the shared files. The checker resolves every number in signs, people,
triggers and the zone's level scripts (4,699 in all). Each names an existing entry, **except one**: a sign of zone
45 names number 45, past the 22 entries of its file (`confirmed`). The game resolves signs as people, with no bound
check, so it would read past the file (the explainer's reading). The sign is `likely` never read: no tile beside it
at (256, 808) is walkable (collision bit 15 clear, behaviour not 0xFF), as `pt_story` checks it
([battle](battle.md#coverage)). The engine must refuse it, not crash.

## In the engine

`src/formats/event.*` reads an event file into its four sections, refusing anything the checker refuses as layout.
`tests/event_test.cpp` builds files in the test. With `PT_ROM` set, it also reads every file of the ROM.

## Harness questions

1. People: which fields are sprite, movement, facing, flag and wander range. Change one in memory and watch the
   person. Word 8 as a flag: set it and see the person go.
2. Signs: what word 2 changes (guess: kind 2 marks hidden items). Word 16 is answered in talking.md, Signs.
3. Warps: that word 6 picks the arrival warp, and where target 0xFFF leads.
4. Triggers: that the script runs only while the variable equals the value.
5. Heights: what people word 30 changes.
