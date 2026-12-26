# Wild encounters

When a step, Surf or Sweet Scent meets a wild Pokémon, and which one: the grass rule, swarms, roaming Pokémon, the Poké
Radar, the general check, the slots, the encounter tiles and the engine's rule. ROM `CPUE` rev 0, DeSmuME `b549f71b`,
clock 2026-01-01 12:00:00. Runs with no tool named start from `grass-jit.dst`; each other tool names its start in its
docstring. The page names the CPU mode only for the hooked runs of The rule (interpreter) and the distribution run
(JIT).

| Item | What |
|---|---|
| `grass-jit.dst` | from `tools/harness/make_states.py`: the first route with grass (zone 342 is a `guess`), tile (115, 854), facing the grass, one Pokémon in the party (level 6 in battle) |
| How the generator is pinned | [rng.md](rng.md) |
| The records | [encounter-tables.md](encounter-tables.md) |
| Runs with no tool named | `tools/harness/rng_encounters.py` |
| *Draw* | one advance of the LCG |
| A draw's *value* | the new state's high 16 bits (the value every caller below received in `r0`) |
| *Bucket* | value / 656, rounded down: 0 to 99 (99 is 592 values wide, not 656) |

## The rule

On a step onto tall grass, the encounter code makes up to four draws, in this order, on the frame the player arrives:

| # | Check | Passes when | Code returns to | Confidence |
|---|---|---|---|---|
| 1 | First-steps gate, only while the step counter is below 5 | bucket < 5 | 0x022417ED | `confirmed` |
| 2 | General check | bucket < 40, changed by the ground and the date ([below](#the-general-check)); 30 on the harness clock's 1 January | 0x02241849 | `confirmed` |
| 3 | Rate check | bucket < the record's grass rate | 0x022418E5 | `confirmed` |
| 4 | Slot | slot by bucket ([Slots](#slots)) | 0x0224190B | `confirmed` |

A battle starts only if every check made passes; the first check that fails ends the step's encounter code. Then the
wild Pokémon is built: 9 to 284 more draws seen (a fifth caller, returning to 0x02241B23).

Chance per step, record 140 (rate 30), on 1 January:

    first five steps:  5 % × 30 % × 30 % = 0.45 %
    after that:              30 % × 30 % = 9 %

On a day not listed the 30 of check 2 is 40, and the chance after the first five steps is 12 %. The 0.45 % explains the
0.3 % of the [first distribution run](#first-distribution-run-one-step-first-grass): every trial was the state's second
step.

### Evidence

| Fact | Run | What it showed |
|---|---|---|
| Order and callers | interpreter; a write hook on the LCG reading `r14`; a battle seed and three quiet seeds | the four checks above, in order, with their return addresses |
| The step's other draws | the same | at frames 2, 8 and sometimes 12 of the step, from callers returning to 0x02065317 and 0x0206533F, made whether or not the player is in grass |
| Edges | interpreter; the steps below | the table below |
| First steps | edges | check 1's edge is 3280 for the step that enters the grass and for steps 2 to 5 |

The edge runs:

1. Exec hooks at the four return addresses set `r0`: the earlier checks to 0, the check under test to v.
2. The check passes when the next check is reached.
3. A binary search finds the first v that fails.

| Check | Passes for v | Fails from v |
|---|---|---|
| 1 | 0-3279 | 3280 (5 × 656) |
| 2 | 0-19679 | 19680 (30 × 656) |
| 3 | 0-19679 | 19680 (30 × 656) |
| 3, with the record's rate word in RAM set to 60 before the step | | 39360 (60 × 656); checks 1 and 2 stay |

So check 3 reads the record's rate as loaded at 0x022A1580. Check 2's 30 does not follow that word: it is the general
check's.

The step counter is at **0x0229F9F0** (one byte seen):

- 0 in the state, +1 per step, stays at 5.
- Steps 1-5 call check 1; step 6 on does not, walking back over the same tiles included.
- Written to 5 before the first step: check 1 is not called on steps 1-6.
- Written to 0 before step 7: check 1 is called again on steps 7 and 8.
- What sets it back to 0 (a battle, a map change, or something else) is not known.

### Swarms

With 539's mark set ([saves.md](saves.md), 0x8072) and today's zone ([encounter-tables.md](encounter-tables.md#swarms))
the player's, grass slots 0 and 1 change species, each at the slot's own level:

| Grass slot | Species |
|---|---|
| 0 | the record's first swarm species (+ 0x64) |
| 1 | the record's second swarm species (+ 0x68) |

`confirmed` by `tools/harness/encounter_swarm.py` (12 of 12; zone 342 written into the table, markers in the record):

- the day's words 5 and 27 both picked entry 5;
- slots 2, 3, 4 and 11 kept theirs;
- with the mark clear, or the word another entry's, slots 0 and 1 kept their own.

The explainer's reading (`likely`): Sweet Scent's slot changes the same way, and water has no swarm slots.

### Roaming Pokémon

All `confirmed` by `tools/harness/encounter_roamer.py` unless a row or line says otherwise; the explainer named the
routines and the tables. Modes and cases: `make` 12, `move` 13, `meet` 9, `after` 6, `caught` 3, `ways` 2.

Save section 25 (block 0 + 0x7F24):

| Offset | Holds |
|---|---|
| + 0xC8 | the player's present zone, as the roamers saw it (u32) |
| + 0xCC | the previous zone, as the roamers saw it (u32) |
| + 0xD0 | six records of 0x14 bytes |
| + 0x148 | a byte for each record: its entry of the zone table |

A record, in order: zone, IVs, personality (u32 each), species, HP (u16), level, status, active, a spare byte. The
engine refuses an active record with no such entry, species or level, and brings its HP between 1 and the most; what
the game does with such a record is not measured.

| ARM9 address | Holds |
|---|---|
| 0x020EFB44 | 29 zones (u32) |
| 0x020EFBB8 | 12 bytes an entry: a u16 count and up to five neighbours (u16, entries of the first table) |

A pick of one of n:

    pick = draw / (0xFFFF / n + 1)

**A jump:** a pick of the 29, made again while it is the roamer's own entry or the player's previous zone.

**Making one** (command 540):

1. Personality: two draws, the low half first.
2. IVs: two draws, 15 bits each.
3. HP full.
4. A jump from entry 0. It may start in the player's present zone.

**Moving**, as the player walks into another zone:

1. With no active roamer, or with flag 0x967 set (a Great Marsh visit), nothing is drawn or written.
2. Else the two zones shift if the new one is not + 0xC8.
3. Each active roamer in order draws. Below 0x1000 it jumps. Else it goes to its neighbour, or to a pick of them, made
   again while it is the previous zone. With one neighbour that is the previous zone it jumps.

| Way into the zone | Effect | Confidence |
|---|---|---|
| On foot across the border (0x02070430) | the steps above | `confirmed` |
| A door and a script's warp (0x02070494) | move none, and only shift the two zones | `likely` |
| Fly and the like | every roamer jumps | `likely`, the explainer's reading |

**Meeting one**, on grass, after the general and the rate check pass:

| Case | Effect | Confidence |
|---|---|---|
| An active roamer in the zone, a draw of 0x8000 or more | meets it; with two or more, a pick says which | `confirmed` |
| A draw below 0x8000 | an ordinary battle's draws follow | `confirmed` |
| A repel, a roamer below the lead's level | keeps it off, and then nothing is met | `confirmed` |
| The battle's Pokémon | the record's: species, level, HP, personality and status | `confirmed` |
| Surfing and Sweet Scent | the same, Sweet Scent without the repel; never with a rod | `likely`, the explainer's reading |

**After a wild battle** met by a step:

1. The first active record of the foe's species is cleared to zeros if it fell or was caught, and else takes its HP and
   status.
2. Then every active roamer in the zone jumps.

| Case | Effect | Confidence |
|---|---|---|
| A foe of no active record's species | the roamers in the zone jump when a draw / 656 is below 30; the draw (0x022460EB) is made with no roamer active too | `confirmed` |
| After Sweet Scent, a rod and deep mud | the same | `likely`, the explainer's reading |
| After a lost battle, the Great Marsh's, a honey tree's, a scripted one or a trainer's | not | `likely`, the explainer's reading |

In play (`sim/roamers.h`): 540's roamers, their moves, meetings and what a battle leaves, and the save's records. Not in
play: Fly's jump (O148). In battle a roamer flees: [battle.md](battle.md), A roamer's flight.

### The Poké Radar

Item 431. `confirmed` by `tools/harness/encounter_radar.py` (its modes named in each row or line) unless a row or line
says otherwise; the explainer named the routines.

    a draw's percent = draw / 656
    "one in n"       : draw / (0xFFFF / n + 1) = 0

| Fact | Mode | Confidence |
|---|---|---|
| Charge: the byte at section 25 + 0x150, one more a step up to 50, only while the Radar is in the Key Items pocket | `charging` | `confirmed` |
| Using it at 50 on grass empties the charge | `use` | `confirmed` |
| At 49 it is refused and the charge kept | `use` | `confirmed` |
| A repel does not stop a patch's battle: a level 3 one was met with it working | `slots` | `confirmed` |

**State:** the field's block, not in the save. Seven words: the chain's kind, its length, species, level, active, no
chain yet, on a patch. From + 0x1C, four patches of 0x28 bytes: tile x and z, kind, counts, goes on, shiny, one word
not known, and where it is drawn (x, height, z in 1/65536 of a tile).

**Placing** (`place`, 51 of 51): four draws, one for each square round the player, 9x9, 7x7, 5x5, 3x3. Each picks one of
its 32, 24, 16 or 8 border tiles, in this order: the top row from the left, the bottom row, then the sides row by row,
left before right. A tile that is not grass does not count; with none, the block is cleared.

**Each patch that counts**, outer first, goes on if a percent is below its bound:

| Patch | Bound | Bound after a catch |
|---|---|---|
| 1st (9x9) | 88 | 98 (`likely`) |
| 2nd (7x7) | 68 | 78 (`likely`) |
| 3rd (5x5) | 48 | 58 |
| 4th (3x3) | 28 | 38 |

After a catch: `after`, 12 of 12; draws of 48 on the third and of 29 and 31 on the last went on. 98 and 78 stay
`likely`, as no draw told them from 88 and 68.

| Patch | Kind | Shiny |
|---|---|---|
| Goes on | the chain's kind | only in a chain, a draw: one in 8200 - 200 × the length, and at best one in 200 |
| Does not go on | a draw: 0 below 50 percent, else 1 | |

**Stepping on one** (`step`, `after`): always a battle, at any value of the first draw.

| Case | Effect |
|---|---|
| A patch that goes on, in a chain | no slot drawn: the chain's species and level, and the chain is one longer |
| Any other patch | a slot drawn as usual |
| Kind 1 | slots 4, 5, 10 and 11 take the record's four Radar species (+ 0x7C; `slots`, 8 of 8) |
| No chain | starts one of length 1 with its species, level and kind |
| In a chain, the same species | one longer, with the patch's kind and the chain's level |
| In a chain, another species | ends it |

**A shiny one's personality** (2 of 2): 15 draws.

1. The low three bits of the first and second draw are the low three of the low and the high half.
2. Then the low bit of a draw each is bit 3 to 15 of the low half.
3. The high half's bits 3 to 15 are the low half's, turned over where the trainer's two ids differ.

A lead with Synchronize or Cute Charm draws first (`likely`).

**After the battle** (`after`, 24 battles): four more draws, just before the battle's seed, place the next patches
round the tile of the battle. After a win or a catch, their own draws follow the roamers' one draw. A flight, or a
chain that another species ended, clears the block.

**The best chains** (`best`, 11 tables): section 25 + 0xBC, three of a species and a length (u16 each).

| Fact | Confidence |
|---|---|
| A chain's place is chosen at its first link: the first empty one, else the lowest length, the later of a tie (the block's byte + 0xD0) | `confirmed` |
| Every link is written there if it is longer than what stands there, the first one too; then the three are ordered, longest first, ties as they were | `confirmed` |
| After that the place is the last one with the chain's length | `likely` |
| The table is not searched for the species, so it can be there twice | `likely` |

**Walking off** (`walk`, `reach`): a patch counts from 8 tiles left or up to 7 right or down of the tile the step starts
from. With none left, the block is cleared. The explainer reads a test against the camera's view (`likely`), which the
reach fits.

**Refused or no patch** (`told`):

| Case | Effect | Confidence |
|---|---|---|
| Refused | the bag closes, and at 49 script 0x230A starts with the steps missing in variable 0x8000 | `confirmed` |
| No patch | the bag closes | `confirmed` |
| No patch | the script is 0x230B, with no number | `likely` |
| A partner along, off grass or on the bicycle | the bag refuses as it does a rod | `likely` |

**The shakes** (`told`; `look` for the rest): all patches that count start in one frame, by the routine at 0x021F3154,
whose fourth argument is the look. The first picture is on the screen 3 frames later.

| Look | Argument | Last picture gone at | Steps of two frames, the last key's own among them | Player, held to the left, walks a tile (frames after the effect) | Pad free at about |
|---|---|---|---|---|---|
| kind 0 | 0 | 85 | 41 | 102 | 84 |
| kind 1 | 1 | 53 | 25 | 70 | 52 |
| shiny | 2 | 85 | 41 | 102 | 84 |

A free step takes 18, which gives the pad's times. After a battle the same (`likely`). A patch that goes on looks
no different (`likely`).

**Its music** (`look`): sequence 1150 starts 2 frames after the effect and still plays when the shakes are over.

**What ends a chain** (`likely`, except the battle's end): a zone's border or a warp, getting on the bicycle, starting
to surf, and any battle that did not begin on a patch. Menus and ordinary scripts do not.

#### Its pictures

`confirmed` by `look pictures`: the engine's pictures beside the game's on one tile, by eye, the first three of each
look. Each look is model 0x54 of fldeff.narc with:

| Look | Keys | Textures | Its list of keys ends at |
|---|---|---|---|
| kind 0 | 0xAB | 1 | 40 |
| kind 1 | 0xAC | 2 | 24 |
| shiny | 0xAD | 3 | 39 |

The model lies 9 units south of its tile's corner: of eight places tried in the engine, the only one whose picture
falls where the game's does (108 of 115 pixels).

A list of picture keys (`confirmed`: `tools/re/check_picture_keys.py` reads all 12 members of fldeff.narc with no tag):

1. a u32 count;
2. that many u16 frames, rising from 0;
3. then a byte a key for the texture and one for the palette, by their places in the texture member.

**Not measured:** a chain that crosses a zone's border or a bicycle ride, a partner, and a roamer (a patch leaves its
test out, `likely`).

### The general check

`confirmed` by `tools/harness/encounter_date.py` (26 of 26):

    bound = base + the day's change

| Ground | Base |
|---|---|
| deep grass (behaviour 3), or on the bike | 70 |
| anywhere else | 40 |

| Fact | Where |
|---|---|
| The list of 43 days | overlay 6: 12 rows at 0x0224954C (file 0xB40C), a month each, of a count and the address of that many u16s |
| A day's u16 | the day in the high byte, which of the five changes in the low one |
| The changes | 0x02249538 (file 0xB3F8), i32 each: 0, -5, +5, -10, +10 |
| A day not listed | changes nothing |
| The change is left out | while the minutes at block 0 + 0x44 are not 0; the game sets them to 1440 when the console's clock was changed |

Each case put the first draw in the bucket just below the bound, which met a Pokémon, and in the bound's own, which
did not:

| Ground | Dates |
|---|---|
| Water | 1 January; a listed day for each of the five changes; 2 January (not listed); 1 January with those minutes at 100 |
| Grass | 1 and 2 January |
| Grass, on the bike | 1 and 2 January |
| Deep grass (zone 407) | 1 and 2 January |

The bounds 1 and 100 are the explainer's reading (`likely`): no listed day reaches them.

Engine: `sim::generalCheck` is this rule and `formats::readMeetingDays` reads the list from the ROM. Play does not read
the minutes at 0x44: a save whose console clock was changed within the last day gets the day's change anyway.

## Slots

| Bucket | Slot | Weight (percent) |
|---|---|---|
| 0-19 | 0 | 20 |
| 20-39 | 1 | 20 |
| 40-49 | 2 | 10 |
| 50-59 | 3 | 10 |
| 60-69 | 4 | 10 |
| 70-79 | 5 | 10 |
| 80-84 | 6 | 5 |
| 85-89 | 7 | 5 |
| 90-93 | 8 | 4 |
| 94-97 | 9 | 4 |
| 98 | 10 | 1 |
| 99 | 11 | 1 (0.90 %) |

`confirmed`: marker species 1 + *i* written into slot *i* of record 140 in RAM, checks forced to pass and the slot draw
set to the middle of each of the 100 buckets and to both sides of every edge; the battler's species gave the slot every
time.

### The hour

Slots 2 and 3 take their species by the clock's hour, and keep their own levels. The other slots keep theirs.

| Hours | Species of slots 2 and 3 |
|---|---|
| 4:00 to 9:59 | their own |
| 10:00 to 19:59 | the record's two day species (+0x6C, +0x70) |
| 20:00 to 3:59 | the record's two night species (+0x74, +0x78) |

`confirmed` by `tools/harness/rng_hours.py`. It fixes the emulator's clock at one hour, then makes grass-jit.dst's
encounter step with seeds that start a battle (record 140, Route 201: own 396 and 401, day 396 and 399, night 401 and
399). At hours 0, 3, 4, 7, 9, 10, 12, 16, 17, 19, 20, 21 and 23, each period's edges, slot 2 and slot 3 gave the pair
above and the other slots their own species. At 12:00 first, markers in those slots did not show and the day ids did.

The explainer read the periods first (`~/pt-explainer/out/wild-time-swarm-radar.txt`): 0-3, 4-9, 10-16, 17-19 and
20-23, where 10-16 and 17-19 both take the day pair.

**Not measured:** the two daily features of slots 6 and 7, and the dual-slot pairs of slots 8 and 9; the engine plays
none of them on.

## The wild Pokémon in battle

The wild battler is at **0x022C5814** (battler 1 of [battle.md](battle.md)): species at +0x00 and level at +0x34.
`confirmed` by the markers: every battle showed its slot's marker species and level.

## Distribution run: 400 pinned battles

**Run** (`rng_encounters.py dist`, JIT, no hooks). Each trial:

1. Load; one step.
2. On the second step, pin a quiet seed.
3. Once its three background draws are made, pin seed *S*, so that the encounter code's draws are *S*'s next four.
4. Observed: a battle when the tile reads (0, 0) 300 frames later; the slot from the markers.

*S*: the first 400 values of `random.Random(3)` that the rule predicts start a battle, and a control of the first 200 of
`random.Random(4)`, unfiltered.

**Test.**

1. Every trial's outcome must equal the rule's prediction: battle or not, and the slot.
2. The 400 slots against the weights above, chi-square goodness of fit, slots 10 and 11 pooled so every expected count
   is at least 5, 10 degrees of freedom; it fails if p < 0.01.

**Result.** 400 of 400 battles as predicted, slot included; 200 of 200 controls as predicted (1 battle, 199 none).

| Slot | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Observed | 82 | 77 | 41 | 38 | 36 | 49 | 20 | 9 | 16 | 25 | 3 | 4 |
| Expected | 80.1 | 80.1 | 40.0 | 40.0 | 40.0 | 40.0 | 20.0 | 20.0 | 16.0 | 16.0 | 4.0 | 3.6 |

Chi-square 13.86, p = 0.18: passes. Slots 7 and 9 are the largest misses, within chance at this size.

## First distribution run: one step, first grass

| Trials | Battles |
|---|---|
| 1,000 of the second step, seeds pinned at the step's start (`random.Random(2)`, the first 1,000) | 3, 0.3 % (95 % Clopper-Pearson 0.06 % to 0.87 %) |
| 60 of the first step | none |

Both agree with 0.45 % above.

## Encounter tiles

**Which tiles draw** (`confirmed` for behaviour 0x02). The field keeps a table at 0x020ED8C4 (`sim::kTileAttributes`,
ARM9 offset 0xED8C4; the same bytes in the ROM's ARM9 code): one byte per tile behaviour, the low byte of a block's
permission word ([maps.md](maps.md)), 256 in all, each 0-3.

| Bit | Set for | Reading |
|---|---|---|
| 1 | 0x02, 0x03, 0x05, 0x06, 0x08, 0x0B, 0x10, 0x11, 0x12, 0x15, 0x22, 0x24, 0x25, 0x2A, 0x72, 0x77, 0x7B, 0xA6 and 0xA7 | meets wild Pokémon |
| 0 | 0x10-0x15, 0x19, 0x22, 0x2A, 0x50-0x53, 0x73, 0x78 and 0x7C | water |

The pointer to the table and both readings came from the explainer (`likely`). `tools/harness/field_grass.py` makes the
step into Route 201's first grass with a seed that starts a battle, after changing the table:

| Table | Result |
|---|---|
| as it is | a battle |
| bit 1 cleared everywhere | none |
| bit 1 left only on 0x02 | a battle |
| bit 1 left only on any one of the other 18 | none |

So the first grass tile has behaviour 0x02, and bit 1 of its byte decides whether the step draws. That bit 0 means
water, and what each of the other behaviours is, is a `likely` and a `guess`.

## The engine's rule

- `sim::grassStep` (`src/sim/encounter.cpp`) is the rule above over the field's generator: it makes the same draws,
  keeps the step counter, and gives the slot, species and level, or no battle, at the hour it is given (The hour; past
  23 is refused).
- `sim::wild::arrive` (`src/sim/wild_begin.cpp`) calls it when the player walks or runs onto a tile whose byte has bit 1
  and not bit 0, with a party member able to fight, and the zone names a record. It then builds the wild Pokémon
  ([battle.md](battle.md), The wild Pokémon) and starts the battle.
- `apps::Game` checks after every field step that ended one tile on, unless a script runs or moves the player.
- The field's generator draws only for this. The game's other draws on a step (at frames 2, 8 and sometimes 12) are not
  explained, so the engine's generator follows the game's only where a run pins it before each step (open-items.md,
  O39).
- A party-less player makes no draw (a `guess`).
- A zone that names no record meets nothing on any tile, water included: the record is asked before the tile (the
  explainer's reading of the encounter check, `likely`). Zones 573-583 name none, and the void around the Distortion
  World's floors has water's bits, so the engine refused a step there as surfing not played until 2026-12-24.

**When the check runs** (`confirmed`). The field's encounter check (0x021D249C, overlay 5, where to look from the
explainer) runs once a step, on the frame the player arrives on the new tile, just before the encounter's first draw
(an exec hook over three steps; the step's other draws come before and after it).

- `tools/harness/battle_walk.py` pins the field generator there, which pins exactly what the engine draws.
- The step counter (0x0229F9F0) counts each grass step (1, 2, 3 in the walks) and reads 0 once a battle has started;
  the engine sets it to 0 when a battle begins.
- `tests/play_test.cpp` walks the 24 recorded walks again through `apps::Game`: 24 of 24 the same, every step's tile,
  counter and battle or not ([battle.md](battle.md), The engine's turn).

**Test.** With `PT_ROM` and `PT_ENCOUNTER_TRIALS` set to the output of `rng_encounters.py dist`, `tests/rng_test.cpp`
plays every trial of the distribution run again from its seed (record 140 read from the ROM, step counter 1, 12:00):
600 of 600 the same, battle or not and the slot. Eight battle trials of that run were made again with a longer wait for
the battle to start (the first run gave up too soon); the replay takes each seed's last run.

## On water

`confirmed` by `tools/harness/script_surf_encounters.py` on Route 218 (zone 388, surf rate 10): surfing from (80, 745)
one step right, with the field generator pinned as the encounter check (0x021D249C) starts on the new tile.

| Trials | Seeds |
|---|---|
| Random and picked | 30 random seeds and 20 picked ones, 11 battles |
| Step counts 0 and 200 | 12 picked |
| `cap`, step counts 7 and 6 | 5 seeds whose first bucket is 5-29 and second below 10 |

On a water tile the check draws from the field generator, and a Pokémon comes only when each bucket (value / 656) is
below its bound:

1. The steps gate, as on grass: while the step counter (0x0229F9F0) is below 8 - rate / 10, it rises by one and the
   bucket must be below 5.
2. The [general check](#the-general-check), as on grass (30 on the harness clock's 1 January).
3. The record's surf rate (+ 0xCC).

| Gate fact | Confidence | Evidence |
|---|---|---|
| At rate 10 the gate ends at 7 | `confirmed` | at count 7 the 5 `cap` seeds each met a Pokémon after two draws and the counter stayed 7; at count 6 none did and it went to 7 |
| Grass's rate 30 gives 5, its measured end | `confirmed` | the step counter in [Evidence](#evidence) |
| The same rule for the other rates (the two zones with 15, grass records not 30) | `likely` | the explainer's reading |

The slot is the next draw's bucket over the weights 60, 30, 5, 4, 1. With `slots`, the draw pinned at each edge
(9 of 9):

| Slot | Weight | Buckets pinned that gave it |
|---|---|---|
| 0 | 60 | 0 and 59 |
| 1 | 30 | 60 and 89 |
| 2 or 3 | 5, 4 | 90, 94, 95 and 98 |
| 4 | 1 | 99 |

Slots 2 and 3 hold the same species and levels there, so the edge between them, 95, is `likely`. The level (15 of 15
battles):

    level = the slot's lowest + the next draw modulo (highest - lowest + 1)

The counter read 0 once a battle began. Sweet Scent on water takes the surf table's slot and level draws alone (the
explainer's reading, `likely`; not run). `sim::waterStep` and `sim::waterScent` (`src/sim/encounter.cpp`) are this
rule; a zone with no record meets nothing on water, as on grass.

## Sweet Scent

`confirmed` by `tools/harness/field_party_use.py` ([field-movement.md](field-movement.md), From the party menu): used
from the party menu on a grass tile of Route 201, with the field generator pinned to five values.

| Fact | Confidence |
|---|---|
| The encounter slot is drawn 320 frames after the A every time, and a wild battle starts | `confirmed` |
| No first-steps gate and no rate check | `confirmed` |
| On plain ground nothing is drawn | `confirmed` |
| The tile must be an encounter tile and the record's rate (grass, or surf on water) non-zero | `likely`, the explainer's reading |
| The slot and Pokémon are drawn as a step's | `likely`, the explainer's reading |
| The step counter goes back to 0 after a Sweet Scent battle, as after a step's | `guess`; `wild_test` (sweetScent) is synthetic |

Engine: `sim::scentDraw`, the slot draw alone, none at rate 0; and `sim::wild::scent`, which makes `wild::arrive`'s
checks around it and returns false where nothing is met (the caller then starts script 2028).

## Beside a companion

With flag 0x961 set and a trainer in variable 0x403F (Eterna Forest's companion is trainer 608), one step's rate checks
start a battle against two wild Pokémon ([battle-doubles.md](battle-doubles.md#two-wild-pokémon-beside-a-companion)).

1. The checks of the rule above, once.
2. The slot draw and the first Pokémon's draws, as for one alone: the first is the one met without the companion.
3. A slot draw of its own and the second Pokémon's draws. No second rate check.

The companion's party is built in between and leaves the field generator as it was. `confirmed` by
`tools/harness/field_wild_pair.py meet` on Eterna Forest's grass: three seeds, each with the companion (two foes) and
without (one, the same as the first of the two). No roamer is looked for beside a companion: `guess`. The same on water
and by Sweet Scent: `guess`.

## Not tried

- What resets the step counter; whether it counts steps anywhere or only in grass.
- The lead Pokémon (abilities, items), repels, night and other replacements, other terrain; the rods.
- Other zones and records.
