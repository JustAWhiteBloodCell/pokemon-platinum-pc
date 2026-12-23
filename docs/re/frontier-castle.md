# The Battle Castle

The Battle Castle's rules as the Frontier engine runs them: its work block, its draws, its Castle Points (CP) and
its commands. Its scenes are 11-13 (fr_script.narc file 0, message bank 200; [frontier-scripts.md](frontier-scripts.md),
Scenes). Where to look came from the explainer (`~/pt-explainer/out/castle-cmds.txt`, `castle-battle-setup.txt` and
`castle-160.txt`, `likely`); each claim below says how it was checked. The engine is `src/frontier/castle.cpp` and
`commands_castle.cpp`; the modes with a partner (2 and 3) are not made.

## The commands

| Command | Operands | What | Engine |
|---|---|---|---|
| 80, 81 | - | the window of the player's CP shows, and goes; a second window, or none, is a fault | made |
| 151 | v resume, v mode, v slot × 3, h V | the work block for a new challenge (A new set); V is not written | made, not a resume |
| 152 | v resume | with 0, the set's 14 trainers and the first foe (A new set) | made, not a resume |
| 153 | - | the work block is freed | made |
| 154, 157 | - | the player's and the foe's screens: heal, rent, ranks; check, level, summary, moves (The screens) | the rules, not the screens |
| 155, 156 | - | the battle, and the party taken back from it | not yet |
| 158 | - | the foe party at level 50 from the foe's records | made: the records are kept as they are |
| 159 | - | the next foe: the three of the trainer of the battle in the set | made |
| 160 | b case, b A, b B, h V | the Castle's cases (160's cases) | the cases below |
| 161 | h V | V := 1 when the last battle was won, else 0 | made |
| 162, 163 | | the link's packets | not made: no link |
| 166 | v mode, h V | V := the mode's CP | made |
| 167 | v mode, v amount | the CP less the amount, at least 0; the CP used more, at most 9999 | made |
| 169 | b which | the opening line of foe trainer 0 or 1 | not yet |
| 200 | v facility | the link partner's record in section 27 | not made: no link |
| 201 | v on | the link's sharing mode; with no link nothing happens | made |

## The work block

151 makes it (0xA28 bytes); the engine keeps the parts below as `frontier::CastleWork`. Offsets from the explainer.

| Offset | What |
|---|---|
| + 0x10, + 0x11 | the mode (the field's 0x40BD), the battle in the set from 0 |
| + 0x12, + 0x13 | a member fainted in the last battle; Darach has announced his battle (160 43) |
| + 0x14, + 0x16 | the streak; the sets cleared, at most 8 |
| + 0x1C | the last battle: 1 won |
| + 0x20 | the CP before 151's 10 |
| + 0x24 | the three party slots entered (the field's 0x4002, 0x4005, 0x4006) |
| + 0x27 | 1 when the set is cleared: the save's "the streak goes on" bit |
| + 0x30 | the 14 trainers; 7-13 are a partner's foes |
| + 0x26C, + 0x274, + 0x278 | the foe's set ids, IVs and personalities |
| + 0x28 | the party's copies (The party's copies) |
| + 0x370, + 0x374, + 0x378, + 0x37C | by foe: looked at; its level 0 normal, 1 raised, 2 lowered; summary bought; moves bought |
| + 0x394 | the copies' PP the award counts from |

The real party's held items (+ 0x36A), the two trainers' records (+ 0x4C) and the screens' cursor (+ 0x380) are
not kept.

## The party's copies

151 copies the three slots entered: each copy loses its held item, and one above level 50 is at 50 with that level's
experience and its stats worked out again. The real party is not changed, and keeps its items. Only HP and PP carry
from battle to battle: after each battle won or passed (160 28) a fainted copy has 1 HP, no copy has a status, the PP
are noted again and the foe's screen's marks are cleared. 152 with 0 notes the PP first. `confirmed` by
`tools/harness/frontier_castle_award.py`: with 150 giving a level-50 Turtwig, a level-60 Chimchar and a level-40
Piplup holding Leftovers, the copies are at levels 50, 50 and 40 with no items while the party's Piplup keeps its
item; and after 160 28 in seven cases the HP, status, PP noted and marks are as above. In the engine play gives the copies (`facilityParty`): the HP of a copy brought to 50 stays short of its
most by as much as before (`guess`), and its most PP are the moves' own, as play keeps no PP Ups.

## A new set

151 with resume 0 reads bit `mode` of save section 23 + 0x1620. Set: the streak is record B + 1 and the CP and ranks
stay. Clear: the streak is 0, the CP and the CP used 0, and the three ranks 1. Then the sets cleared are the streak / 7,
+ 0x20 the CP, and the CP rises by 10. `likely`.

152 with 0 then draws, from the field generator:
1. the 14 trainers, one draw each in the Factory's ranges by sets cleared (frontier-factory.md, A new set), drawn
   again when equal to an earlier one; in the single mode only, battle 21 is Darach (313) and 49 (314);
2. the first foe's three, of trainer + 0x30[0]: draws modulo the length of the trainer's list of sets
   (pl_btdtr.narc); a set is drawn again while its species or item is an earlier pick's, up to 50 times;
3. each member as the Factory's: two draws of a trainer id, then two a try until the personality's nature is the
   set's and it is not shiny; all IVs by the trainer, 3 below trainer 100, then 6, 9, 12, 15, 18, 21 by 20s, else 31.

`confirmed` by `tools/harness/frontier_castle_set.py` in the single and double modes for three pinned states of the
generator: the mode, battle, streak, sets and slots, the 14 trainers, and the foe's set ids, IVs and personalities
are the game's; `frontier_castle_test` repeats the three. Darach's places, later rounds and the 50 rejections are
the explainer's reading. 159 draws the next foe the same way, with nothing else excluded (`guess`).

## 160's cases

| Case | What | Engine |
|---|---|---|
| 0, 1, 6, 8, 11-13 | nothing | made |
| 2 | the mode := A | made |
| 3 | V := word A of the screens' cursor (+ 0x380) | made: 0, as no screen writes it |
| 4, 5 | V := the streak; the streak + 1, at most 9999 | made |
| 14, 23 | the battle + 1, V := it; V := the battle | made |
| 15, 16 | V := foe A's species; foe A's move B | made |
| 17, 19 | V := the mode; the sets cleared | made |
| 20 | V := the look of trainer + 0x30[battle + 7 A] by its class, as the Factory's 103 20 | made |
| 21 | the streak is lost: the three ranks 1, then the records' store | made |
| 22 | the set is cleared: + 0x27 := 1, the sets + 1 (at most 8), the battle 0, then the records' store | made |
| 25 | V := + 0x12 | made |
| 27 | V := the CP for a battle won (Castle Points); a fainted copy sets + 0x12 | made, not game record 0x41 |
| 28 | after a battle won or passed (The party's copies) | made |
| 38 | V := the set's battle points: 0, 3, 3, 4, 4, 5, 5, 7 by sets cleared, 7 past; 20 in the single mode at a streak of 21 or 49 | made |
| 40 | V := 1 when the next battle is the 21st of the streak, 2 the 49th, else 0; single mode only | made |
| 43 | V := + 0x13, then + 0x13 := 1 | made |
| 7, 10, 37, 39 | Rest's reset; Rest's store; the trainers' names; Frontier flag 10 | not yet |
| 9, 18, 24, 26, 29-36, 41, 42, 44 | the link and partner modes, and unused cases | not made |

27 and 28 are `confirmed` (Castle Points; The party's copies); the others are `likely`, from the explainer's reading,
and not run in the harness yet.

## The records

Save section 23's u16 records (record n at + 2n), from base B = 0x46 for the single mode and 0x4E for the double:
B + 0 the best streak, + 1 the streak, + 2 the CP, + 3 the CP used, + 4 the CP at the best streak, + 5, + 6, + 7 the
healing, rental and information ranks (1-3). All stop at 9999. The store (160 21 and 22) writes the streak, raises
the best to it and then writes the CP at it, and sets the mode's bit of + 0x1620 from + 0x27. `likely`.

## Castle Points

The CP for a battle won (160 27), right after the win: for each copy standing 3, and 3 more at full HP, 2 at half or
more (half being the most HP halved and rounded down), else 1, and 1 with no status; for the PP the team used since they were noted, 8 for 5 or less, 6 to 10, 4 to
15, else nothing; 7 for each foe whose level was raised; at least 1. The CP rise by it, at most 9999, and so does game
record 0x41, which the engine does not keep. A Pass gives none. `confirmed` by
`tools/harness/frontier_castle_award.py`, which sets the copies' HP and status, the PP noted and the foe levels, then
runs 160 27: the CP rose as the rule says in seven cases (25, 29, 35, 29 with every foe lowered, 22, 18, and 1 with
all fainted), and + 0x12 was set when a copy had fainted. The rounding of half was found there (63 of 127 is half).
PP used is counted as a signed total, so PP healed after they were noted count less (`guess`; not run).

## The screens

The screens spend CP from the record, as 167 does (the CP used rise too), and raise ranks in the records. A choice is
refused, costing nothing, for a rank too low, then for CP short of its cost, then when it would change nothing; the
screen says why and its menu stays open. A choice a rank too low is shown greyed. `confirmed` by
`tools/harness/frontier_castle_screens.py`, which sets the CP, the ranks and the first copy's HP and status, opens
154 or 157 and presses keys, then reads the CP, the CP used, the ranks, the copy and + 0x370 to + 0x37F, in 24 cases:
HP healed (10), refused for CP short and for a full copy; PP refused at rank 1; HP and PP at rank 3 on a poisoned
copy (12, still poisoned); the healing rank raised (100) and refused at 3; a look (1) and a second one free; level
+ 5 (1), - 5 (15), + 5 then - 5 (16, back to 50); a summary (2) and a second one free; the moves refused at
information rank 1 and bought at 2 (5); the information rank raised (50) and refused at 2; the rental rank raised
from 1 (100) and from 2 (150); and the rentals below. Not run: the PP healed (8) and the healing rank from 2.
`frontier_castle_test` checks the engine against the same rules.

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

## Rentals

154's rental gives a copy a berry from rental rank 1, or a held item from rank 2 (at rank 1 it is refused); the copy
loses any item it held, with nothing given back. Overlay 107's tables, u16 each, give the lists:

| Offset in overlay 107 | What |
|---|---|
| 0x8326 | the items shown at rental rank 1, 2 and 3: 12, 12 and 27 |
| 0x8332 | the berries shown: 8, 8 and 32 |
| 0x84A4, 0x84DA | the 27 items' ids, then their CP (5 to 20) |
| 0x854C, 0x858C | the 32 berries' ids, then their CP (2 or 5) |

The offsets are the explainer's; the tables' values are read by `frontier::readCastleRentals`, which
`frontier_castle_test` checks on the player's ROM. `confirmed` by `tools/harness/frontier_castle_screens.py`: at
rental rank 1 the first berry (Cheri Berry, 149) costs 2 and the seventh (157) 5, and the copy holds it; the items
are refused; at rank 2 the first item (221) costs 10. That a rank shows only the first entries of each list, and
that a held item is lost, are `likely` (not run).
