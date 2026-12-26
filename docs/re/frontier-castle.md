# The Battle Castle

The Battle Castle's rules as the Frontier engine runs them: its work block, its draws, its Castle Points (CP) and
its commands. Its scenes are 11-13 (fr_script.narc file 0, message bank 200; [frontier-scripts.md](frontier-scripts.md),
Scenes).

| Item | Source |
|---|---|
| Where to look | the explainer: `~/pt-explainer/out/castle-cmds.txt`, `castle-battle-setup.txt` and `castle-160.txt`, `likely`; each claim below says how it was checked |
| Engine | `src/frontier/castle.cpp` and `commands_castle.cpp` |
| Not made | the modes with a partner (2 and 3) |

## The commands

| Command | Operands | What | Engine |
|---|---|---|---|
| 80, 81 | - | the window of the player's CP shows, and goes; a second window, or none, is a fault | made |
| 151 | v resume, v mode, v slot × 3, h V | the work block for a new challenge (A new set) or, with resume 1, the one the save keeps (The saved challenge); V is not written | made |
| 152 | v resume | with 0, the set's 14 trainers and the first foe (A new set); with 1, the kept set | made |
| 153 | - | the work block is freed | made |
| 154, 157 | - | the player's and the foe's screens: heal, rent, ranks; check, level, summary, moves (The screens) | the rules, not the screens: play closes each at once (O247) |
| 155, 156 | - | the party taken back from the battle, and the battle (The battle) | made in the single mode |
| 158 | - | the foe party at level 50 from the foe's records | made: the records are kept as they are |
| 159 | - | the next foe: the three of the trainer of the battle in the set | made |
| 160 | b case, b A, b B, h V | the Castle's cases (160's cases) | the cases below |
| 161 | h V | V := 1 when the last battle was won, else 0 | made |
| 162, 163 | | the link's packets | not made: no link |
| 166 | v mode, h V | V := the mode's CP | made |
| 167 | v mode, v amount | the CP less the amount, at least 0; the CP used more, at most 9999 | made |
| 169 | b which | the opening line of foe trainer 0 or 1: bank 614, entry 3 × the trainer, as the Tower's 133 | made |
| 200 | v facility | the link partner's record in section 27; with no link nothing happens | made |
| 201 | v on | the link's sharing mode; with no link nothing happens | made |

## The work block

151 makes it (0xA28 bytes); the engine keeps the parts below as `frontier::CastleWork`. Offsets from the explainer.

| Offset | What |
|---|---|
| + 0x10 | the mode (the field's 0x40BD) |
| + 0x11 | the battle in the set, from 0 |
| + 0x12 | a member fainted in the last battle |
| + 0x13 | Darach has announced his battle (160 43) |
| + 0x14 | the streak |
| + 0x16 | the sets cleared, at most 8 |
| + 0x1C | the last battle: 1 won |
| + 0x20 | the CP before 151's 10 |
| + 0x24 | the three party slots entered (the field's 0x4002, 0x4005, 0x4006) |
| + 0x27 | 1 when the set is cleared: the save's bit that the streak goes on |
| + 0x28 | the party's copies (The party's copies) |
| + 0x30 | the 14 trainers; 7-13 are a partner's foes |
| + 0x26C | the foe's set ids |
| + 0x274 | the foe's IVs |
| + 0x278 | the foe's personalities |
| + 0x370 | by foe: looked at |
| + 0x374 | by foe: its level, 0 normal, 1 raised, 2 lowered |
| + 0x378 | by foe: summary bought |
| + 0x37C | by foe: moves bought |
| + 0x394 | the copies' PP the award counts from |

The engine does not keep these parts:

| Offset | What |
|---|---|
| + 0x36A | the real party's held items |
| + 0x4C | the two trainers' records |
| + 0x380 | the screens' cursor |

## The party's copies

151 copies the three slots entered. The real party is not changed, and keeps its items.

| Rule | When |
|---|---|
| each copy loses its held item | 151 |
| a copy above level 50 is at 50, with that level's experience and its stats worked out again | 151 |
| only HP and PP carry from battle to battle | - |
| a fainted copy has 1 HP | after each battle won or passed (160 28) |
| no copy has a status | after each battle won or passed (160 28) |
| the PP are noted again | after each battle won or passed (160 28) |
| the foe's screen's marks are cleared | after each battle won or passed (160 28) |
| the PP are noted first | 152 with 0 |

`confirmed` by `tools/harness/frontier_castle_award.py`:
- with 150 giving a level-50 Turtwig, a level-60 Chimchar and a level-40 Piplup holding Leftovers, the copies are at
  levels 50, 50 and 40 with no items, while the party's Piplup keeps its item;
- after 160 28, in seven cases, the HP, status, PP noted and marks are as above.

In the engine, play gives the copies (`facilityParty`):

| Copy | Engine |
|---|---|
| HP of a copy brought to 50 | stays short of its most by as much as before (`guess`) |
| most PP | the moves' own and a fifth for each PP Up, as in play (`guess`) |

## A new set

151 with resume 0 reads bit `mode` of save section 23 + 0x1620:

| Bit | Streak | CP, CP used, ranks |
|---|---|---|
| set | record B + 1 | the CP and ranks stay |
| clear | 0 | the CP and the CP used 0, the three ranks 1 |

Then:

    sets cleared = streak / 7
    + 0x20 = CP
    CP = CP + 10

`likely`: the bit, the table and the three lines above.

152 with 0 then draws, from the field generator:
1. The 14 trainers, one draw each in the Factory's ranges by sets cleared (frontier-factory.md, A new set), drawn
   again when equal to an earlier one. In the single mode only, battle 21 is Darach (313) and battle 49 is Darach
   (314).
2. The first foe's three, of trainer + 0x30[0]: draws modulo the length of the trainer's list of sets
   (pl_btdtr.narc). A set is drawn again while its species or item is an earlier pick's, up to 50 times.
3. Each member as the Factory's: two draws of a trainer id, then two a try until the personality's nature is the
   set's and it is not shiny. All IVs are by the trainer:

| Trainer | IVs | Confidence |
|---|---|---|
| below 100 | 3 | `confirmed`: the first foe of set 0 is drawn from 0-99, the only step the runs below met |
| below 120, 140, 160, 180, 200, 220 (by 20s) | 6, 9, 12, 15, 18, 21 | the explainer's reading, `likely` |
| else | 31 | the explainer's reading, `likely` |

| Claim | Confidence | Evidence |
|---|---|---|
| the mode, battle, streak, sets and slots, the 14 trainers, and the foe's set ids, the foe's IVs for the trainers met and personalities are the game's | `confirmed` | `tools/harness/frontier_castle_set.py` in the single and double modes for three pinned states of the generator; `frontier_castle_test` repeats the three |
| Darach's places, later rounds and the 50 rejections | the explainer's reading | - |
| 159 draws the next foe the same way, with nothing else excluded | `guess` | - |

## 160's cases

| Case | What | Engine | Confidence |
|---|---|---|---|
| 0, 1, 6, 8, 11-13 | nothing | made | `likely` |
| 2 | the mode := A | made | `likely` |
| 3 | V := word A of the screens' cursor (+ 0x380) | made: 0, as no screen writes it | `likely` |
| 4 | V := the streak | made | `likely` |
| 5 | the streak + 1, at most 9999 | made | `likely` |
| 14 | the battle + 1, V := it | made | `likely` |
| 23 | V := the battle | made | `likely` |
| 15 | V := foe A's species | made | `likely` |
| 16 | V := foe A's move B | made | `likely` |
| 17 | V := the mode | made | `likely` |
| 19 | V := the sets cleared | made | `confirmed` (rest) |
| 20 | V := the look of trainer + 0x30[battle + 7 A] by its class, as the Factory's 103 20 | made | `likely` |
| 21 | the streak is lost: the three ranks 1, then the records' store | made | `likely` |
| 22 | the set is cleared: + 0x27 := 1, the sets + 1 (at most 8), the battle 0, then the records' store | made | `likely` |
| 25 | V := + 0x12 | made | `likely` |
| 27 | V := the CP for a battle won (Castle Points); a fainted copy sets + 0x12 | made, not game record 0x41 | `confirmed` (Castle Points) |
| 28 | after a battle won or passed (The party's copies) | made | `confirmed` (The party's copies) |
| 38 | V := the set's battle points: 0, 3, 3, 4, 4, 5, 5, 7 by sets cleared, 7 past; 20 in the single mode at a streak of 21 or 49 | made | `likely` |
| 40 | V := 1 when the next battle is the 21st of the streak, 2 the 49th, else 0; single mode only | made | `likely` |
| 43 | V := + 0x13, then + 0x13 := 1 | made | `likely` |
| 7 | a restart of the game, at the end of Rest | made | `likely` |
| 9 | V := 1 when a challenge is kept | made | `confirmed` (rest) |
| 10 | the challenge is kept (The saved challenge) | made | `confirmed` (rest) |
| 31 | the link's bytes + 0xA18, + 0xA19 and + 0xA1B := 0; V is not written | made: nothing | `confirmed` (rest) |
| 34, 35 | V := 1 when the player pays for both; when the mode has a link partner. 0 in modes 0 and 1 | made | `confirmed` (rest) |
| 36 | an ornament of the room changes with the sets cleared, on background 3 (what it shows is a `guess`) | made: nothing | `likely` |
| 37 | the two trainers' names and lines are loaded for the battle | made: nothing | `likely` |
| 39 | V := the byte at section 23 + 0x1621, which then is 1: 0 only at the first visit, for all modes | made | `confirmed` (rest) |
| 18, 24, 26, 29, 30, 32, 33, 41, 42, 44 | the link and partner modes, and unused cases | not made | `likely` |

"rest" is `tools/harness/frontier_castle_rest.py`. The `likely` rows are from the explainer's reading, and not run in
the harness yet.

## The battle

156 fights the trainer of the battle in the set:

| Side | Party |
|---|---|
| player | the three copies as they are (HP, PP, status, held item) |
| foe | its three, healed, at level 50, or at 55 or 45 when 157's level choice was bought |

- The AI flags go by the sets cleared (frontier-scripts.md, The Frontier's battles).
- 155 takes the three copies back whole, slot for slot, and + 0x1C := 1 for a win, 0 for a loss, a forfeit or a draw.
- The real party is not touched.

`likely`, from the explainer's reading; the engine's battle is tested on synthetic data and was not compared with the
game's.

The room has no line after the battle: the trainer's lines for a win and a loss (entries 3 × trainer + 1 and + 2) are
said inside it. A double battle (mode 1) is refused at 156 (O247).

## The saved challenge

160 10 keeps the challenge at section 23 + 0x8E0, before the script saves the game and 160 7 restarts it:

| At | What |
|---|---|
| + 0 | bits 0-2 the mode, bit 3 a challenge is kept |
| + 1 | the battle in the set |
| + 3 | the three party slots, a byte each |
| + 6 | the 14 trainers, u16 |
| + 0x22 | the copies' HP, u16 |
| + 0x2A | the copies' PP, four bytes a copy |
| + 0x3C | the copies' status, u32 |
| + 0x4C | the copies' held items, u16 |
| + 0x54 | the foe's set ids, u16 |

The members' and the foe's parts have four places, of which the single mode fills three. The streak goes to its
record.

| Command | What it does with the record |
|---|---|
| 151 1 | reads the mode, battle, slots and streak and copies the party as for a new challenge, without the 10 CP |
| 152 1 | puts back the HP, PP, status, items, trainers and foe sets |

| Claim | Confidence | Evidence |
|---|---|---|
| the record byte for byte, the streak's record, 160 9 and 39 and all that comes back | `confirmed` | `tools/harness/frontier_castle_rest.py` (28 ok) |
| 152 1 does not note the copies' PP (+ 0x394 stays 0), so the first win after a resume pays the 8 CP for PP whatever was used | `likely` | - |
| 152 1 also makes members of the kept foe sets, four of them with draws of the field generator, which 159 replaces before a battle | `likely` | - |

## The records

Save section 23's u16 records, record n at + 2n, from base B. All stop at 9999. `likely` for this section.

| Mode | B |
|---|---|
| single | 0x46 |
| double | 0x4E |

| Record | What |
|---|---|
| B + 0 | the best streak |
| B + 1 | the streak |
| B + 2 | the CP |
| B + 3 | the CP used |
| B + 4 | the CP at the best streak |
| B + 5 | the healing rank (1-3) |
| B + 6 | the rental rank (1-3) |
| B + 7 | the information rank (1-3) |

The store (160 21 and 22):
1. writes the streak;
2. raises the best to it and then writes the CP at it;
3. sets the mode's bit of + 0x1620 from + 0x27.

## Castle Points

The CP for a battle won (160 27), right after the win. A Pass gives none.

| For | CP |
|---|---|
| each copy standing | 3 |
| each copy standing, at full HP | 3 more |
| each copy standing, at half HP or more (half being the most HP halved and rounded down) | 2 more |
| each copy standing, below half HP | 1 more |
| each copy standing, with no status | 1 |
| the PP the team used since they were noted: 5 or less | 8 |
| the PP used: 6 to 10 | 6 |
| the PP used: 11 to 15 | 4 |
| the PP used: more | nothing |
| each foe whose level was raised | 7 |
| the total | at least 1 |

The CP rise by it, at most 9999, and so does game record 0x41, which the engine does not keep.

| Claim | Confidence | Evidence |
|---|---|---|
| the rule above, and + 0x12 set when a copy had fainted | `confirmed` | `tools/harness/frontier_castle_award.py` sets the copies' HP and status, the PP noted and the foe levels, then runs 160 27: the CP rose as the rule says in seven cases (25, 29, 35, 29 with every foe lowered, 22, 18, and 1 with all fainted) |
| the rounding of half | `confirmed` | the same run: 63 of 127 is half |
| PP used is counted as a signed total, so PP healed after they were noted count less | `guess` | not run |

## The screens

The screens spend CP from the record, as 167 does (the CP used rise too), and raise ranks in the records. A choice is
refused, costing nothing:
1. for a rank too low;
2. then for CP short of its cost;
3. then when it would change nothing.

The screen says why and its menu stays open. A choice a rank too low is shown greyed.

| Screen | Choice | CP | Needs | What |
|---|---|---|---|---|
| 154 | HP | 10 | healing rank 1 | one copy's HP to full |
| 154 | PP | 8 | healing rank 2 | one copy's moves' PP to full |
| 154 | HP and PP | 12 | healing rank 3 | both; not the status |
| 154 | healing rank | 100, then 100 | below 3 | the rank + 1 |
| 154 | rental rank | 100, then 150 | below 3 | the rank + 1 |
| 157 | look | 1 | - | the foe shown; once a foe, free after |
| 157 | level + 5 | 1 | - | 50 to 55, or 45 back to 50 |
| 157 | level - 5 | 15 | - | 50 to 45, or 55 back to 50 |
| 157 | summary | 2 | - | item, nature, ability and stats; once a foe |
| 157 | moves | 5 | information rank 2 | once a foe |
| 157 | information rank | 50 | below 2 | the rank + 1; the price table has a third 50 the screen does not reach |

`confirmed` by `tools/harness/frontier_castle_screens.py`, which sets the CP, the ranks and the first copy's HP and
status, opens 154 or 157 and presses keys, then reads the CP, the CP used, the ranks, the copy and + 0x370 to
+ 0x37F, in 24 cases. `frontier_castle_test` checks the engine against the same rules.

| Choice | Cases run (CP) |
|---|---|
| HP | healed (10); refused for CP short; refused for a full copy |
| PP | refused at rank 1 |
| HP and PP | at rank 3 on a poisoned copy (12, still poisoned) |
| healing rank | raised (100); refused at 3 |
| look | a look (1); a second one free |
| level | + 5 (1); - 5 (15); + 5 then - 5 (16, back to 50) |
| summary | a summary (2); a second one free |
| moves | refused at information rank 1; bought at 2 (5) |
| information rank | raised (50); refused at 2 |
| rental rank | raised from 1 (100); raised from 2 (150) |
| rentals | below (Rentals) |

Not run: the PP healed (8) and the healing rank from 2.

## Rentals

154's rental gives a copy a berry from rental rank 1, or a held item from rank 2 (at rank 1 it is refused); the copy
loses any item it held, with nothing given back. Overlay 107's tables, u16 each, give the lists:

| Offset in overlay 107 | What |
|---|---|
| 0x8326 | the items shown at rental rank 1, 2 and 3: 12, 12 and 27 |
| 0x8332 | the berries shown: 8, 8 and 32 |
| 0x84A4 | the 27 items' ids |
| 0x84DA | the 27 items' CP (5 to 20) |
| 0x854C | the 32 berries' ids |
| 0x858C | the 32 berries' CP (2 or 5) |

The offsets are the explainer's; the tables' values are read by `frontier::readCastleRentals`, which
`frontier_castle_test` checks on the player's ROM.

| Claim | Confidence | Evidence |
|---|---|---|
| at rental rank 1 the first berry (Cheri Berry, 149) costs 2 and the seventh (157) 5, and the copy holds it; the items are refused; at rank 2 the first item (221) costs 10 | `confirmed` | `tools/harness/frontier_castle_screens.py` |
| a rank shows only the first entries of each list | `likely` | not run |
| a held item is lost | `likely` | not run |
