# The Battle Factory

The Battle Factory's rules as the Frontier engine runs them: its work block, its draws and its commands. The scene is
3 (fr_script.narc file 1, message bank 365; [frontier-scripts.md](frontier-scripts.md), Scenes), which zone 562's
script starts with 708. Where to look came from the explainer (`~/pt-explainer/out/factory-battle-setup.txt` and
`frontier-factory.txt`, `likely`); each claim below says how it was checked.

## The commands' numbers

Command 92 runs the work set-up (0x022339B4), 93 with 0 runs the new set (0x02233BAC), and 103 runs the switch of
sub-functions (0x02233510). `confirmed` by an exec hook on each routine while the scene ran from the house state of
`script_commands.py` (the trace logged 108, 92, the set-up, 103, 103, 93, the new set, in that order).

## The work block

File 1's entry 0 copies the field variables 0x40B8, 0x40B9 and 0x4003 into its locals and gives them to 92 as
(0x4003, 0x40B8, 0x40B9). 92 makes the block W: with 0x40B8 at 1 the byte W + 4 was 1, with 0x40B9 at 1 the byte
W + 5 was 1, the others 0 (`confirmed` by a scratch exec hook on the new set, reading W + 0 to W + 0x17 there). With
0x4003 at 1 the new set did not run (`likely` a challenge resumed from the save, which the engine refuses for now).

| At | Size | What | Confidence |
|---|---|---|---|
| 4 | 1 | The mode, 0x40B8: 0 singles, 1 doubles, 2 and 3 multi | `confirmed` for the place; the meanings `guess` |
| 5 | 1 | The level, 0x40B9: 0 Level 50, 1 the Open Level | `confirmed` for the place; the meanings `likely` |
| 6 | 1 | The battle in the set, from 0 | `likely` (the explainer) |
| 8 | 2 | Trades made, for the rentals' promotion | `likely` (the explainer) |
| 0xC | 2 | The streak | `likely` (the explainer) |
| 0xE | 2 | Sets cleared, the round every table below is read by | `likely` (the explainer) |

The engine keeps the block as `frontier::FactoryWork` (src/frontier/state.h), with the scene, and saves it with the
script state.

## A new set

What 93 0 writes to the work block W (its first argument), with every draw `rand` the field LCG's high half
(`confirmed` by `tools/harness/frontier_factory_set.py`, on Level 50, singles, no streak, no trade, with the LCG
pinned to three values as the routine starts; every part matched):

| Step | What | Where |
|---|---|---|
| 1 | 14 trainers, each lo + rand % (hi - lo), drawn again on a repeat: positions 6 and 13 from (100, 119), the others from (0, 99) | W + 0x18, u16 each |
| 2 | Six rental sets, each 150 - rand % 150 (sets 1-150), drawn again when the set's species or item (bytes 0 and 0xC of the set, [frontier-sets.md](frontier-sets.md)) is an earlier pick's | W + 0x254, u16 each |
| 3 | Their IVs: 0 | W + 0x260, a byte each |
| 4 | Their records, 0x38 bytes each: for each set, an OT (two draws, low half first) and a personality (two draws, again until its nature, personality % 25, is the set's and it is not shiny with that OT) | W + 0x280 |
| 5 | Slot 4, then slot 5, swaps places with slot rand % 6 (set and record) | |
| 6 | Three foe sets for the first trainer, drawn as in step 2, and also again on any rental's species or item | W + 0x3D2, u16 each |

The personality at record + 0x10 matched for every slot. The OT at record + 0xC matched for every slot but one, the
first pick, in each case moved by the step 5 swaps (`guess`: the swap does not move all of the record); it is not
checked.

The rest is the explainer's reading and not run (`likely`, factory-battle-setup.txt part 2 and frontier-factory.txt
part 2): with no set cleared and no trade, every pick above comes from the first row. `src/frontier/factory.cpp`
holds these tables:
- the trainers' ranges by round (capped at 7), normal and last battle: (0, 99) and (100, 119), then (80, 119) and
  (120, 139), each round 20 higher, up to (180, 219) and (220, 239) at round 6; round 7 on, (200, 299) for both;
- Thorton, the leader, at battle 7 × round + position + 1 = 21 (trainer 309) and 49 (310), unless the mode is multi
  (whether his place still takes a draw is a `guess`);
- the rentals' row by round, capped at 7; the foes' row is the first whose key is above the trainer:

| Key | Level 50 | Open, rentals | Open, foes |
|---|---|---|---|
| 100 | 1-150, IV 0 | 351-486, IV 0 | as rentals |
| 120 | 151-250, 4 | 487-622, 4 | as rentals |
| 140 | 251-350, 8 | 623-758, 8 | as rentals |
| 160 | 351-486, 12 | 759-894, 12 | as rentals |
| 180 | 487-622, 16 | 623-950, 16 | 351-950, 16 |
| 200 | 623-758, 20 | 623-950, 20 | 351-950, 20 |
| 220 | 759-894, 24 | 623-950, 24 | 351-950, 24 |
| 300 | 351-950, 31 | 351-950, 31 | 351-950, 31 |
| 310 | 351-486, 12 | | 759-950, 12 |
| 311 | 351-486, 31 | | 759-950, 31 |

- the promotion: with trades c, the last k rentals come from the next row (range and IV), k 0 for c ≤ 6, 1 for ≤ 13,
  2 for ≤ 20, 3 for ≤ 27, 4 for ≤ 34, else 5; the row of key 300 and those after it never promote. The foes never
  promote.

## 103's cases

103 (b S, b A, b B, v R) runs case S on the work block; A and B are read only where named, and R is written only
where a result is named. The explainer's reading (`~/pt-explainer/out/factory-cmds.txt` part 1), `confirmed` where
marked by `tools/harness/frontier_factory_cases.py` (modes 0 and 1, the LCG pinned at the new set, 7 ok): it runs
each case in place of the scene's first 103 and copies R to a field variable.

| S | What | Confidence |
|---|---|---|
| 0 | W + 7 := A (its meaning unknown) | `confirmed` |
| 4, 5 | R := the streak (W + 0xC); 5 adds 1, at most 9999 | `confirmed` |
| 7 | the game resets, as field command 477 2 | `likely` |
| 10, 21, 22 | save the challenge (The save), kinds 2, 1 and 0; 22 first marks a set won (W + 0xA := 1, sets cleared + 1 up to 8, battle 0) | `confirmed` (`tools/harness/frontier_factory_save.py`) |
| 14, 23 | 14: the battle (W + 6) + 1, R := it; 23: R := the battle | `confirmed` |
| 15, 16 | R := foe A's species; foe A's move B | `confirmed` |
| 18 | R := the type most of the foes' types are, a foe with one type counted once, the first in type order on a tie; 0xFF when none is twice (pl_personal bytes 6 and 7) | `confirmed` for one team (11) |
| 19 | R := sets cleared | `confirmed` (0) |
| 20 | R := the look of trainer W + 0x18[battle + 7 A] by its class (overlay 104 + 0x115B8, 3 when absent) | `confirmed` |
| 24, 26, 27, 38 | link and multi | `likely`; not played |
| 28, 29 | R := 1 in modes 2 and 3, else 0; R := the mode | `confirmed` |
| 30 | a BG3 rectangle in palette A (frontier-scripts.md, The pictures) | `likely` |
| 31, 32 | BG2 moves down one pixel a pass; 32 stops it | `confirmed` (31) |
| 33 | loads the battle's trainers (the engine reads them when needed) | `likely` |
| 34 | the player's three's names into word slots 0-2 (Between battles) | `likely` |
| 35 | R := the set's battle points: byte (sets cleared) of overlay 104 + 0x11D54, 9 from 8 sets; 20 in mode 0 at a streak of 21 or 49 | `confirmed` (round 0, streaks 20, 21, 48) |
| 36 | trades + 1, at most 9999 | `confirmed` |
| 37 | R := 1 in mode 0 at a streak of 20, 2 at 48, else 0 (the leader is next) | `confirmed` |
| 39, 40 | rebuild the foes' and the rentals' records (`guess`: after a resume) | `likely`; not played |
| 41 | R := W + 0xB, then W + 0xB := 1 | `confirmed` |

The engine plays modes 0 and 1 only: 92 refuses modes 2 and 3, which have a partner and four foes.

## Between battles

The order file 1 runs them in: 95 (the rental screen), 99, then for each battle 97 (the battle), 96 and 104, then
100, 98 (the swap screen), 101 and 102; 94 frees the block at the end. `confirmed` by
`tools/harness/frontier_factory_swap.py` (4 ok), which runs 93 0, 99, 102, 103 14, 100, 101 and 102 with the LCG
pinned and the screens' answers written in their place:

| Command | What | Confidence |
|---|---|---|
| 95 | the rental screen (The screens); its answers go to W + 0x4DC (u16 each), the first three the rentals taken | `confirmed` |
| 99 | the player's three (W + 0x4D4) are those rentals; their set ids go to W + 0x4E8 | `confirmed` for the set ids |
| 100 | the beaten foe's set ids (W + 0x3D2) become W + 0x254's first three, the swap's offer; three new foe sets are drawn for trainer W + 0x18[battle] as a new set's, also again on a species or item of the player's three or of the beaten three | `confirmed` |
| 98 | W + 0x4DC-0x4E6 := 0-5, then the swap screen (The screens): the player's slot given at W + 0x4DC (0xFF none), the foe's taken at W + 0x4DE | `likely` for the 0-5; `confirmed` for the answers |
| 101 | with a swap, the beaten foe's Pokémon takes the player's slot, with its set id (the offer's); trades + 1 (at most 9999) and game record 0x40 + 1 | `confirmed` for the set id and the trades; the record `likely` |
| 102 | the foe's three (W + 0x4D8) are made from its records | `likely` |
| 96, 97, 104 | 97 the battle, 96 its result to W + 0x14, 104 R := it | `likely`; 96 and 97 wait on the battle |
| 94 | the block is freed | `likely` |

The engine keeps the screens as `frontier::State::factoryScreen`, stepped by the keys while 95 or 98 waits, and
103 34 puts the three's species' names in word slots 0-2 (`guess`: the game's nicknames, which a rental's are).

## The screens

Overlay 105 runs both screens; on close the six u16 answers go to W + 0x4DC. Seen in the harness's pictures while
pressing keys, and the answers `confirmed` by `tools/harness/frontier_factory_screens.py` (5 ok). The rules the
pictures showed are `likely`; the explainer's reading
(`~/pt-explainer/out/factory-screens-hall-castle-arcade.txt`, A) agrees with them.

The rental screen shows the six rentals as balls.
- Left and right move the cursor over the six, wrapping (left from the first goes to the sixth).
- A opens the ball's menu: SUMMARY, RENT (REMOVE on a ball taken), CANCEL. B or CANCEL closes the menu.
- RENT takes the ball. REMOVE gives it back, and the later picks move up.
- B on the row gives back the last ball taken; with none taken, it does nothing.
- With three taken (two in modes 2 and 3, the explainer's reading) it asks "Are you OK with the chosen 3
  Pokémon?". YES closes with the slots in the order taken, so the answers are (0, 2, 3, 0, 0, 0) for slots 0, 2
  and 3. NO gives back the last ball taken; B does too (a `guess`: the box closed as for NO).

The swap screen shows the player's three, then the beaten foe's three.
- On the player's side the d-pad moves over the three and a CANCEL box, wrapping (left from the first is
  CANCEL).
- A opens the ball's menu: SUMMARY, EXCHANGE, CANCEL. EXCHANGE goes to the foe's side.
- The foe's side's cursor runs over the three, then BACK and CANCEL. A on a ball asks "Will you accept this
  Pokémon?"; YES closes with the player's slot and the foe's (2, 2 for the third of each), and NO goes back.
- BACK returns to the player's side (a `guess`: at the ball given).
- B on either side, or A on CANCEL, asks "Cancel the Pokémon trade?". YES closes with 0xFF, 0xFF; NO returns.

A key is read once the screen's slides have ended, which in the harness was 60 frames after a side opened. The
engine reads keys at once and does not make SUMMARY's page, the pictures or the sounds (O243).

## The save

103 10, 21 and 22 save the challenge, through W + 0x4F4, which points at section 23 + 0x8E0, the Frontier's
challenge record (saves.md). `confirmed` by `tools/harness/frontier_factory_save.py` (26 ok), which runs 21, 22, 10
and 21 again in modes 0 and 1 at both levels, with streaks that fall from one to the next:

- Records 10 + 4 (2 mode + level) to + 3: the best streak, the last streak, the best trades, the last trades. Each
  save writes the last two; 21 and 22 also keep the best, the larger of the record and the work block's.
- The challenge record: + 0 = 0x10 | mode << 1 | level, + 1 the battle (W + 6), + 4 the 14 trainers (W + 0x18),
  + 0x20 the player's set ids (W + 0x4E8) and + 0x3C the foe's (W + 0x3D2). After each side's ids (4 places), a
  byte each (0 in every run; the explainer's field 0x47, a `guess`) and the personalities (`likely`).
- Section 23 + 0x1618: bit mode + 4 level is W + 0xA, set after 22.

The explainer reads mode 3 writing W + 0xA to game record 0x66 or 0x68 as well; 92 makes modes 0 and 1 only, so
the engine does not. A resumed challenge (0x4003 at 1) is not read back yet.

