# Events

Each zone's events: signs and other things to read, people and objects, warps, and triggers on the ground: where each
stands and which script it runs. ROM as in [rom.md](rom.md). Most claims come from a static checker; rows that name a
harness tool do not record its start state or CPU mode. Scripts themselves are in [game-scripts.md](game-scripts.md).

**Evidence.** `tools/re/check_events.py ROM.nds` (static, 2026-12-06) checks, on all 534 event files and all 593
zones, the four sections' layout, the zero words, the ranges of the signs, warps and triggers and of people word 12,
that every event lies inside its grid, where warps lead, that script numbers resolve and that every file is some
zone's. Every other `confirmed` row names its own run or test, or says no checker tests it. Layouts and ranges are
`confirmed`; `check_events.py` tests the ranges of people words 0, 2, 4, 6, 8, 14, 16, 20, 22 and 30 and of the
triggers' value, each end met. **The meaning of most fields is a `guess`**
from where the values fall, until the harness shows them ([Harness questions](#harness-questions)).

## Where

| Fact | Value | Confidence |
|---|---|---|
| File | `fielddata/eventdata/zone_event.narc` (FAT id 331) | |
| Members | 534 | |
| A zone's file | word 0x10 of its header ([encounter-tables.md](encounter-tables.md)) | |
| Every file is some zone's | yes | `confirmed` |

## File

Four sections, one after another, each a 4-byte count and that many records. Together they fill the file exactly.
`confirmed`. Little-endian.

| Section | Record | In the ROM |
|---|---|---|
| Signs | 20 bytes | 682 |
| People | 32 bytes | 3,555 |
| Warps | 12 bytes | 1,213 |
| Triggers | 16 bytes | 186 |

Positions are in tiles from the zone grid's top-left corner. Every event lies inside the zone's grid: width and depth
are 32 tiles per block of the grid ([maps.md](maps.md)). `confirmed`.

### Signs (20 bytes)

| Offset | Size | Range | Field | Confidence of the meaning |
|---|---|---|---|---|
| 0 | 2 | | Script number | |
| 2 | 2 | 0-2 | how it is read; kind 2 marks hidden items (kind 2: 262 events, all facing word 4, scripts from 8000 up) | `guess` |
| 4 | 4 | | x | |
| 8 | 4 | | z | |
| 12 | 4 | zero | height | `guess` |
| 16 | 2 | 0-5 | which way the player must face to read it ([talking.md](talking.md), Signs) | 0-4 `confirmed`; 5 `confirmed` for left and right (`field_signs.py`, zone 384) |
| 18 | 2 | zero | | |

### People (32 bytes)

| Offset | Size | Range | Field | Confidence of the meaning |
|---|---|---|---|---|
| 0 | 2 | 0-50 | Local id: what scripts call the person by | `guess` for what scripts call it by |
| 2 | 2 | 1-262 | Look: which sprite | `guess` for which sprite |
| 4 | 2 | 0-54 | the movement code ([field-movement.md](field-movement.md#people-who-move-by-themselves) says what each does) | `confirmed`, row below |
| 6 | 2 | 0-7 | a kind, as trainer or item | `guess` |
| 8 | 2 | 0-1339 | a flag that hides the person when set | `guess` |
| 10 | 2 | | Script number; 0 or 0xFFFF for none (249 people) | |
| 12 | 2 | 0-3 | facing up, down, left, right | |
| 14 | 2 | 0-117 | a parameter of the kind (sight range for trainers) | `guess` |
| 16 | 2 | 0-6 | how many steps a trainer of sight kinds 4 to 6 takes between two stops ([field-movement.md](field-movement.md#people-who-move-by-themselves)) | |
| 18 | 2 | zero | | |
| 20 | 2 | 0-13 | how many tiles they may walk from this one in x | `confirmed`, row below |
| 22 | 2 | 0-10 | how many tiles they may walk from this one in z | `confirmed`, row below |
| 24 | 2 | | x | |
| 26 | 2 | | z | |
| 28 | 2 | zero | | |
| 30 | 2 | 0-30 | the height in tiles | `confirmed`, row below |

| Field | Fact | Evidence |
|---|---|---|
| Word 4 | held in the person's record at +0x14 and read by script command 685 | `confirmed`: `field_people.py` and game-scripts.md |
| Words 20 and 22 | the tiles they may walk from this one | `confirmed` by `field_own_movement.py` |
| Words 8 and 10 | script 0xFFFF: the person stands for one of another zone; word 8 is that zone, and the one person there with the same id has flag 0 | `confirmed` by `check_events.py`: all 47, of which 42 stand on that person's tile |
| Word 30 | 0x10000 of the person's y each tile; the person then stands on the ground nearest it | `confirmed` by `tools/harness/person_heights.py`, zones 35, 65, 350 and 363 |
| Word 30, far person | one far from the player keeps the height as it is until their map block is held | field-movement.md, Far people |

### Warps (12 bytes)

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0 | 2 | x | |
| 2 | 2 | z | |
| 4 | 2 | Target zone, below 593, or 0xFFF (6 warps) | |
| 6 | 2 | A warp of the target zone's event file: the player arrives there | `likely` |
| 8 | 4 | Zero | |

Guess: target 0xFFF goes back to where the player came from.

### Triggers (16 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Script number |
| 2 | 2 | x |
| 4 | 2 | z |
| 6 | 2 | Width (at least 1) |
| 8 | 2 | Depth (at least 1) |
| 10 | 2 | Zero |
| 12 | 2 | Value (0-12) |
| 14 | 2 | A saved variable, 0x4000-0x7FFF ([variables](game-scripts.md#variables)) |

The area lies inside the grid. A walk that ends on a tile of the area runs the script while the variable equals the
value (`confirmed` by `tools/harness/field_trigger.py`; [field-movement.md](field-movement.md#step-triggers), Step
triggers).

## Scripts

### Script numbers

A script number picks a file and an entry as [game-scripts.md](game-scripts.md#script-numbers) describes:

| Number | File |
|---|---|
| 1-1999 | the zone's own file (header word 4) |
| 2000 and up | the shared files |

The checker resolves every number in signs, people, triggers and the zone's level scripts (4,699 in all). Each names
an existing entry, **except one**.

| Fact about zone 45's sign at (256, 808) | Confidence | Evidence |
|---|---|---|
| It names number 45, past the 22 entries of its file | `confirmed` | `check_events.py` |
| The game resolves signs as people, with no bound check, so it would read past the file | | the explainer's reading |
| It is never read: no tile beside it is walkable (collision bit 15 clear, behaviour not 0xFF) | `likely` | `pt_story` checks it ([battle](battle.md#coverage)) |

The engine must refuse it, not crash.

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
