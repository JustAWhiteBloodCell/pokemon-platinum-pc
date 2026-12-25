# The Battle Arcade

The Battle Arcade's rules as the Frontier engine runs them: its work block, its draws, its records and its
commands. Its scenes are 15 and 16 (fr_script.narc file 2, message bank 537; [frontier-scripts.md](frontier-scripts.md),
Scenes).

- Where to look came from the explainer (`~/pt-explainer/out/arcade-cmds.txt` and `arcade-battle-setup.txt`,
  `likely`); each claim below says how it was checked.
- Engine: `src/frontier/arcade.cpp`, `arcade_board.cpp` and `commands_arcade.cpp`. The modes with a partner (2 and 3)
  are not made.
- The Arcade has no points of its own like the Castle's CP: its board and panels give the challenge its rules.

## The commands

The operands' sizes are `confirmed` by `tools/re/check_frontier_scripts.py`'s walk of every file.

| Command | Operands | What | Engine |
|---|---|---|---|
| 57 | - | the real party healed (HP, PP, status) as the field's 334 heals it; not the copies | made |
| 73 | h record, x amount | game record `record` gains the amount, up to its cap (here 0x43, for panels 28 and 31) | made |
| 86 | x sound | the sound stops at once | made: asked of whoever plays sounds |
| 121 | b slot, x item | the item's name in word slot `slot` | made |
| 184 | x resume, x mode, x slot × 3, v V | the work block for a new challenge (A new challenge); V is not written | made |
| 185 | x resume | with 0, the set's 14 trainers, the first foe and the board's speed (A new set) | made |
| 186 | - | the work block is freed | made |
| 187, 188 | - | the battle, and the copies taken back from it (The battle) | made: the single mode |
| 189 | - | the foe party at level 50 with no held item, from the foe's records | made: the records are kept as they are |
| 190 | - | the next foe: the three of the trainer of the battle in the set | made |
| 191 | b case, x A, x B, v V | the Arcade's cases (191's cases) | the cases below |
| 192 | v V | V := 1 when the last battle was won, else 0 | made |
| 193, 194, 200 | | the link's packets; the partner's record | not made: no link |
| 195, 197 | - | the board, and its landed panel applied (The board; The panels) | made: the rules; no picture yet |
| 196 | b which | the opening line of foe trainer 0 or 1 | made |
| 198 | x side, x member, x on | a member's held-item mark shows or goes | made: a picture, not drawn yet |
| 201 | x on | the link's sharing mode; with no link nothing happens | made (frontier-castle.md) |

## The work block

184 makes it (0xA88 bytes); the engine keeps the parts below as `frontier::ArcadeWork`. Offsets from the explainer.

| Offset | What |
|---|---|
| + 0x10 | the mode (the field's 0x40BE) |
| + 0x11 | the battle in the set, from 0 |
| + 0x12 | the next board's cursor jumps at random (panel 26); the board clears it as it opens |
| + 0x13 | the board's landed panel, 0-31; 32 for none |
| + 0x14 | the battle's condition word from panels 18-23; the board clears it |
| + 0x18 | the streak, at most 9999 |
| + 0x1A | the sets cleared, at most 8 |
| + 0x1C | the board's speed, 0-7 |
| + 0x1D | the board's score, 0-24 (The board) |
| + 0x1E | 191 51 gives it, then sets it: the notice of Dahlia's battle comes once |
| + 0x1F | the landed panel changed nothing (every member immune) |
| + 0x20 | a draw the board keeps: it picks the member and the item of some panels |
| + 0x28 | the last battle: 1 won |
| + 0x2F | 1 when the set is cleared: the save's bit that the streak goes on |
| + 0x70 | the player's copies (A new challenge) |
| + 0x74 | the foe's party |
| + 0x78 | the 14 trainers; 7-13 are a partner's foes |
| + 0x330 | the foe's three records (0x38 bytes each: species, item, moves, trainer id, personality, IVs) |
| + 0x412 | the real party's held items of the three slots, at 184 |

Not kept: the board's noted stats (+ 0x94), the trainers' records for their lines (+ 0xF4, + 0x204) and the link's
words.

## A new challenge

184 with resume 0 reads bit `mode` of save section 23 + 0x1624:

| Field | Value |
|---|---|
| streak, bit set | the mode's streak record (The records) |
| streak, bit clear | 0 |
| sets cleared | the streak / 7 |
| speed | 3 |
| score | 0 |
| panel | none |

It copies the three slots entered as the Castle does (frontier-castle.md, The party's copies):

- each copy loses its held item, which + 0x412 notes;
- a copy above level 50 is at 50;
- the real party is not changed.

`confirmed` by `tools/harness/frontier_arcade_set.py`, in seven cases:

| Part | What |
|---|---|
| Setup | the party gets, by command 150 (the tool's docstring), a level-50 Turtwig, a level-60 Chimchar and a level-40 Piplup holding Leftovers; the bit and the streak record are set before 184 |
| Work block | the mode, battle, random flag, panel (32), streak (0 with the bit clear; 14, 30 and 52 kept), sets cleared and speed are as above |
| Copies | levels 50, 50 and 40, with no items |
| + 0x412 | 0, 0 and Leftovers |

## A new set

185 with 0 draws, from the field generator, as the Castle's 152 (frontier-castle.md, A new set):

1. The 14 trainers: one draw each in the rounds' ranges by sets cleared, drawn again when equal to an earlier one.
   In the single mode only, battle 21 is Dahlia (311) and 49 (312), with no draw.
2. The first foe's three, of trainer + 0x78[battle]: draws over the trainer's list of sets, a set drawn again while
   its species or item is an earlier pick's.
3. Each member: two draws of a trainer id, then two a try until the nature is the set's and it is not shiny. IVs by
   the trainer as the Castle's.

Then the board's speed: 5 from 7 sets cleared, 4 from 4, else 3.

| Command | Next foe |
|---|---|
| 190 | draws the next foe the same way, after the menu's Continue (not right after the win) |
| 189 | makes the foe party from the records with no draws: each member at level 50 with no held item |

`confirmed` by `tools/harness/frontier_arcade_set.py` for seven cases over both modes and three pinned states of the
generator, with 0, 2, 4 and 7 sets cleared. These are the game's:

- the 14 trainers (Dahlia at battle 21 in the single mode, a drawn trainer in the double);
- the foe's species, IVs (3, 9, 12, 31) and personalities;
- the speed.

190's draws are `likely`.

## 191's cases

All are `likely`, from the explainer's reading; `frontier_arcade_test` checks the engine plays them so.

| Case | What | Engine |
|---|---|---|
| 4 | V := the streak | made |
| 5 | the streak + 1, at most 9999 | made |
| 11, 25, 29-37, 39, 41-44, 46 | pictures: the panel's picture, icons, item marks, palettes, an effect | made: not drawn yet |
| 12 | V := the BP of the landed panel: 1 for panel 28, else 3 | made |
| 14 | the battle + 1, V := it | made |
| 23 | V := the battle | made |
| 15 | V := the held item of the first member, of the player's (A = 0) or the foe's side | made |
| 16 | V := the landed panel | made |
| 17 | V := the mode | made |
| 20 | V := the look of trainer + 0x78[battle + 7 A] by its class, as the Castle's 160 20 | made |
| 21 | the save after a loss or Retire (The records) | made |
| 22 | the set is cleared: + 0x2F := 1, the sets + 1 (at most 8), the battle 0, then the save | made |
| 28 | V := 1 when linked | made: 0 |
| 45 | V := the set's BP (table below) | made |
| 47 | V := + 0x1F | made |
| 48 | V := 1 when the next battle is the 21st of the streak, 2 the 49th, else 0; single mode only | made |
| 51 | V := + 0x1E, then + 0x1E := 1 | made |
| 7 | a soft reset | made |
| 10 | the save for Rest (The saved challenge) | made |
| 38 | who the panel acts on, in word slot A: the foe trainer's name (message bank 21) for panels 0-8, else the player's | made |
| 40 | the trainers' records for 196 | made: it does nothing, as the engine's 196 reads the work block (`src/frontier/commands_arcade.cpp`) |
| 2, 3, 9, 18, 19, 6, 24, 49, 50, 52 | unused by the scripts, and the link | not made |

Case 45's BP, by sets cleared (after 22 raised it):

| Sets cleared | BP |
|---|---|
| 0 | 0 |
| 1-4 | 2 |
| 5, 6 | 4 |
| 7 | 5 |
| past 7 | 6 |
| single mode, at a streak of 21 or 49 | 20 |

## The records

Save section 23's u16 records (record n at + 2n). `likely`.

| Record | What |
|---|---|
| 0x5E | the best streak, single mode |
| 0x5F | the streak, single mode |
| 0x60 | the best streak, double mode |
| 0x61 | the streak, double mode |

- Both stop at 9999.
- The save (191 21 and 22) writes the streak, raises the best when beaten, and sets the mode's bit of + 0x1624 from
  + 0x2F: so a loss or Retire clears it.
- Rest's save (191 10) leaves the bit.

## The saved challenge

Rest (191 10, and the saves of 21 and 22) keeps the challenge in the challenge record at + 0x8E0, which the Castle
uses too (frontier-castle.md, The saved challenge), and writes the streak to its record. `likely`, from the explainer;
`frontier_arcade_test` (`rests`) checks that the engine plays it so.

| Offset | What |
|---|---|
| + 0 | bits 0-2 the mode, bit 3 a challenge is kept, bit 4 the next board is random |
| + 1 | the battle in the set |
| + 2 | the board's speed |
| + 3 | the three party slots |
| + 6 | the copies' held items, four u16 |
| + 0xE | the 14 trainers, u16 |
| + 0x2A | the foe's sets, four u16 |

Not kept: the score, the landed panel and + 0x1E.

| Command | With resume 1 |
|---|---|
| 184 | reads the mode, battle, speed, random flag and slots, takes the streak from its record and copies the party again |
| 185 | puts back the held items, the trainers and the sets |

The foe's records stay empty: the scene goes to its menu, whose Continue draws the next foe with 190.

## The battle

- 188 gives the battle copies of both sides as the panel left them, then heals + 0x70 and + 0x74 fully. With panel
  27 the two sides change places for that battle.
- 187 takes back only the held items: a berry or item from panels 15 and 16 that was not used up stays.
- 187 lowers the levels panel 17 raised.
- 187 sets the score from the side the player fought with, by the counts below. The score is not saved.

| Count | For | Score |
|---|---|---|
| fainted | 0, 1, 2 or 3 | 6, 4, 2 or 0 |
| with a status | 0, 1, 2 or 3 | 8, 6, 4 or 0 |
| a third count (`guess`: turns) | below 3, 5, 7 or 9 | 10, 6, 4 or 2 |

188 and 187 as above are `likely`: no battle of the Arcade was compared with the game's.

The engine plays the single mode's battles:

- it refuses one in fog or Trick Room, which its battles do not have, and the modes with more battlers;
- after panel 27 it takes the foe's items as the held items of the player's copies (`guess`: the side the player
  fought with).

## The board

`confirmed` by `tools/harness/frontier_arcade_board.py`: nine boards over scores in all five rows, 0-4 and 6 sets
cleared and speeds 0-7, two of them random, end on the predicted panel with the predicted generator, + 0x20 and
+ 0x12, and a touch stops one early with no draw more. The length of the opening is `likely`.

The board (195) opens with 34 draws of the field generator:

1. one kept whole at + 0x20;
2. one whose low four bits are the start cell;
3. for each of the 16 cells, one draw mod 100 for the class and one for the panel in it.

| Rule | What |
|---|---|
| Pool | the panels 0-31 whose bit for the sets cleared (6 for more) is set in a table of overlay 108 |
| Pool, panels 24-29 and 31 | also a bit for the streak mod 7 |
| Classes | panels 0-8, 9-17, 18-26 and 27-31, weighted by a row the score picks |
| An empty class | still takes its draw and gives the first panel of the next class |

| Table (offset in its overlay) | What |
|---|---|
| 108 + 0x1B9C | the least score of rows 0-3 of the weights, a byte each; below them all, row 4 |
| 108 + 0x1BA0 | panels 27, 24, 25, 26, 28, 29 and 31: bit n for a streak mod 7 of n |
| 108 + 0x1BAF | frames a step of the cursor for speeds 0-7, every second byte |
| 108 + 0x1BD0 | the weights: five rows of four percentages |
| 108 + 0x1C38 | panels 0-31: bit n for n sets cleared |
| 104 + 0x11E28, 0x11EB2, 0x11E58 | the berries of panels 6 and 15 for 0-2, 3-5 and 6 or more sets cleared: 8, 20 and 10 u16 |
| 104 + 0x11E6C, 0x11E98, 0x11E82 | the items of panels 7 and 16, as the berries: 11, 13 and 11 u16 |

The cursor (a frame here is two of the emulator's):

| Rule | What |
|---|---|
| Opening | it waits for the opening, 82 frames |
| Step | it goes to the next cell at each step, or with + 0x12 set to the low four bits of one more draw |
| Stop | on a touch of the centre (128, 96), radius 32, or after 900 frames |
| Keys | no key stops it, so the engine takes A for the touch (a PC change, as it has one screen) |

## The panels

197 applies the landed panel. Panels 0-8 act on the foe's three, 9-17 do the same to the player's.

`confirmed` by `frontier_arcade_board.py`, which runs all 32 on two sets with chosen draws and reads the six members'
HP, status, items and levels and the work block. The rules' immune abilities did not all come up there: those are
`likely`, as are the words' meanings, which no battle showed.

| Panel | What |
|---|---|
| 0, 9 | the HP become the most less a part (formula below) |
| 1, 10 | poison; not on types 3 (Poison) and 8 (Steel), nor ability 17 (Immunity) |
| 2, 11 | paralysis; not on type 4 (Ground), nor ability 7 (Limber) |
| 3, 12 | a burn; not on type 10 (Fire), nor ability 41 (Water Veil) |
| 4, 13 | sleep for the low two bits of a draw + 2 turns, for one member; not abilities 15 (Insomnia) and 72 (Vital Spirit) |
| 5, 14 | one member frozen; not type 15 (Ice), nor ability 40 (Magma Armor) |
| 6, 15 | a berry for all three, the same: entry + 0x20 mod the length of the list by sets cleared |
| 7, 16 | an item, in the same way |
| 8, 17 | three levels more |
| 18 | + 0x14 := 0x3E9, sun |
| 19 | + 0x14 := 2, rain |
| 20 | + 0x14 := 0xA, sandstorm |
| 21 | + 0x14 := 5, hail |
| 22 | + 0x14 := 0xE, fog |
| 23 | + 0x14 := 0x3EA, Trick Room |
| 24 | the speed + 1, at most 7 |
| 25 | the speed - 1, at least 0 |
| 26 | + 0x12 := 1: the next board is random |
| 27-31 | nothing here: 27 swaps the sides in 188, 28 and 31 give BP and 29 skips the battle in the script |

Panels 0 and 9, where cut means cut to a whole number:

    HP = most - (cut(most x 1.2) - most)

- The one member of sleep and freeze is + 0x20 mod 3, or the next one that is not immune.
- When all are immune + 0x1F is set and nothing is drawn.
