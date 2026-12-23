# The Battle Arcade

The Battle Arcade's rules as the Frontier engine runs them: its work block, its draws, its records and its
commands. Its scenes are 15 and 16 (fr_script.narc file 2, message bank 537; [frontier-scripts.md](frontier-scripts.md),
Scenes). Where to look came from the explainer (`~/pt-explainer/out/arcade-cmds.txt` and `arcade-battle-setup.txt`,
`likely`); each claim below says how it was checked. The engine is `src/frontier/arcade.cpp` and
`commands_arcade.cpp`; the modes with a partner (2 and 3) are not made. The Arcade has no points of its own like the
Castle's CP: its board and panels give the challenge its rules.

## The commands

| Command | Operands | What | Engine |
|---|---|---|---|
| 57 | - | the real party healed (HP, PP, status) as the field's 334 heals it; not the copies | made |
| 73 | h record, x amount | game record `record` gains the amount, up to its cap (here 0x43, for panels 28 and 31) | made |
| 86 | x sound | the sound stops at once | made: asked of whoever plays sounds |
| 121 | b slot, x item | the item's name in word slot `slot` | made |
| 184 | x resume, x mode, x slot × 3, v V | the work block for a new challenge (A new challenge); V is not written | made, not a resume |
| 185 | x resume | with 0, the set's 14 trainers, the first foe and the board's speed (A new set) | made, not a resume |
| 186 | - | the work block is freed | made |
| 187, 188 | - | the battle, and the copies taken back from it (The battle) | not yet |
| 189 | - | the foe party at level 50 with no held item, from the foe's records | made: the records are kept as they are |
| 190 | - | the next foe: the three of the trainer of the battle in the set | made |
| 191 | b case, x A, x B, v V | the Arcade's cases (191's cases) | the cases below |
| 192 | v V | V := 1 when the last battle was won, else 0 | made |
| 193, 194, 200 | | the link's packets; the partner's record | not made: no link |
| 195, 197 | - | the board, and its landed panel applied (The board) | not yet |
| 196 | b which | the opening line of foe trainer 0 or 1 | not yet |
| 198 | x side, x member, x on | a member's held-item mark shows or goes | made: a picture, not drawn yet |
| 201 | x on | the link's sharing mode; with no link nothing happens | made (frontier-castle.md) |

The operands' sizes are `confirmed` by `tools/re/check_frontier_scripts.py`'s walk of every file.

## The work block

184 makes it (0xA88 bytes); the engine keeps the parts below as `frontier::ArcadeWork`. Offsets from the explainer.

| Offset | What |
|---|---|
| + 0x10, + 0x11 | the mode (the field's 0x40BE), the battle in the set from 0 |
| + 0x12 | the next board's cursor jumps at random (panel 26); the board clears it as it opens |
| + 0x13 | the board's landed panel, 0-31; 32 for none |
| + 0x14 | the battle's condition word from panels 18-23; the board clears it |
| + 0x18, + 0x1A | the streak, at most 9999; the sets cleared, at most 8 |
| + 0x1C, + 0x1D | the board's speed, 0-7; the board's score, 0-24 (The board) |
| + 0x1E | 191 51 gives it, then sets it: the notice of Dahlia's battle comes once |
| + 0x1F | the landed panel changed nothing (every member immune) |
| + 0x20 | a draw the board keeps: it picks the member and the item of some panels |
| + 0x28 | the last battle: 1 won |
| + 0x2F | 1 when the set is cleared: the save's "the streak goes on" bit |
| + 0x70, + 0x74 | the player's copies (A new challenge) and the foe's party |
| + 0x78 | the 14 trainers; 7-13 are a partner's foes |
| + 0x330 | the foe's three records (0x38 bytes each: species, item, moves, trainer id, personality, IVs) |
| + 0x412 | the real party's held items of the three slots, at 184 |

The board's saved words (+ 0x418), the trainers' records for their lines (+ 0xF4, + 0x204) and the link's words are
not kept.

## A new challenge

184 with resume 0 reads bit `mode` of save section 23 + 0x1624. Set: the streak is the mode's streak record (The
records). Clear: the streak is 0. The sets cleared are the streak / 7, the speed 3, the score 0 and the panel none.
It copies the three slots entered as the Castle does (frontier-castle.md, The party's copies): each copy loses its
held item, which + 0x412 notes, and one above level 50 is at 50. The real party is not changed.

`confirmed` by `tools/harness/frontier_arcade_set.py`, which gives the party a level-50 Turtwig, a level-60 Chimchar
and a level-40 Piplup holding Leftovers with 150 and sets the bit and the streak record before 184: in seven cases
the mode, battle, random flag, panel (32), streak (0 with the bit clear; 14, 30 and 52 kept), sets cleared and speed
are as above, the copies are at levels 50, 50 and 40 with no items, and + 0x412 holds 0, 0 and Leftovers.

## A new set

185 with 0 draws, from the field generator, as the Castle's 152 (frontier-castle.md, A new set):
1. the 14 trainers, one draw each in the rounds' ranges by sets cleared, drawn again when equal to an earlier one;
   in the single mode only, battle 21 is Dahlia (311) and 49 (312), with no draw;
2. the first foe's three, of trainer + 0x78[battle]: draws over the trainer's list of sets, a set drawn again while
   its species or item is an earlier pick's;
3. each member: two draws of a trainer id, then two a try until the nature is the set's and it is not shiny; IVs by
   the trainer as the Castle's.

Then the board's speed: 5 from 7 sets cleared, 4 from 4, else 3. 190 draws the next foe the same way, after the
menu's Continue (not right after the win). 189 makes the foe party from the records with no draws: each member at
level 50 with no held item.

`confirmed` by `tools/harness/frontier_arcade_set.py` for seven cases over both modes and three pinned states of the
generator, with 0, 2, 4 and 7 sets cleared: the 14 trainers (Dahlia at battle 21 in the single mode, a drawn trainer
in the double), the foe's species, IVs (3, 9, 12, 31) and personalities, and the speed are the game's. 190's draws
are `likely`.

## 191's cases

| Case | What | Engine |
|---|---|---|
| 4, 5 | V := the streak; the streak + 1, at most 9999 | made |
| 11, 25, 29-37, 39, 41-44, 46 | pictures: the panel's picture, icons, item marks, palettes, an effect | made: not drawn yet |
| 12 | V := the BP of the landed panel: 1 for panel 28, else 3 | made |
| 14, 23 | the battle + 1, V := it; V := the battle | made |
| 15 | V := the held item of the first member, of the player's (A = 0) or the foe's side | made: the foe holds nothing, as no panel is played |
| 16 | V := the landed panel | made |
| 17 | V := the mode | made |
| 20 | V := the look of trainer + 0x78[battle + 7 A] by its class, as the Castle's 160 20 | made |
| 21 | the save after a loss or Retire (The records) | made |
| 22 | the set is cleared: + 0x2F := 1, the sets + 1 (at most 8), the battle 0, then the save | made |
| 28 | V := 1 when linked | made: 0 |
| 45 | V := the set's BP: 0, 2, 2, 2, 2, 4, 4, 5 by sets cleared (after 22 raised it), 6 past; 20 in the single mode at a streak of 21 or 49 | made |
| 47 | V := + 0x1F | made |
| 48 | V := 1 when the next battle is the 21st of the streak, 2 the 49th, else 0; single mode only | made |
| 51 | V := + 0x1E, then + 0x1E := 1 | made |
| 7, 10 | a soft reset; the save for Rest | not yet: no resume |
| 38, 40 | a trainer's name or the player's in a word slot; the trainers' records for 196 | not yet |
| 2, 3, 9, 18, 19, 6, 24, 49, 50, 52 | unused by the scripts, and the link | not made |

All are `likely`, from the explainer's reading; `frontier_arcade_test` checks the engine plays them so.

## The records

Save section 23's u16 records (record n at + 2n): the best streak 0x5E and the streak 0x5F for the single mode, 0x60
and 0x61 for the double. Both stop at 9999. The save (191 21 and 22) writes the streak, raises the best when beaten,
and sets the mode's bit of + 0x1624 from + 0x2F: so a loss or Retire clears it. Rest's save (191 10) leaves the bit.
The saved block of a challenge under way (+ 0x8E0) is not kept, as no resume is made. `likely`.

## The battle

188 gives the battle copies of both sides as the panel left them, then heals + 0x70 and + 0x74 fully; with panel 27
the two sides change places for that battle. 187 takes back only the held items (a berry or item from panels 15 and
16 that was not used up stays), lowers the levels panel 17 raised, and sets the score from the side the player
fought with: for 0, 1, 2 or 3 fainted 6, 4, 2 or 0; for 0, 1, 2 or 3 with a status 8, 6, 4 or 0; and by a third
count (`guess`: turns) below 3, 5, 7 or 9: 10, 6, 4 or 2. The score is not saved. `likely`; not made.

## The board

The board (195) opens with 34 draws of the field generator: one kept whole at + 0x20, one whose low four bits are the
start cell, then for each of the 16 cells one draw mod 100 for the class and one for the panel in it. The panels
0-31 in the pool are those whose bit for the sets cleared is set in a table of overlay 108, and for 24-29 and 31 also
a bit for the streak mod 7; the classes are panels 0-8, 9-17, 18-26 and 27-31, weighted by a row the score picks.
An empty class still takes its draw and gives the first panel of the next class. The cursor moves at the speed's
step and stops on a touch of the centre or after 900 frames; no key stops it. In random mode each step is one more
draw. 197 then applies the panel: 0-8 to the foe's side and 9-17 to the player's (HP cut, poison, paralysis, burn,
sleep on one (one more draw), freeze on one, a berry, an item, three levels up), 18-23 the weather or Trick Room,
24 and 25 the speed, 26 random, 27 the sides swapped, 28 and 31 BP, 29 no battle, 30 nothing. `likely`; not made.
