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
| 154, 157 | - | the player's and the foe's screens: heal, rent, ranks; check, level, summary, moves | not yet |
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

The player's copies of the party (+ 0x28: no held items, levels above 50 brought to 50) and the screens' arrays
(+ 0x370) are not kept yet.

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
| 27, 28 | the CP for a battle won; the party after it (castle-cmds.txt part 4) | not yet: no party copies |
| 38 | V := the set's battle points: 0, 3, 3, 4, 4, 5, 5, 7 by sets cleared, 7 past; 20 in the single mode at a streak of 21 or 49 | made |
| 40 | V := 1 when the next battle is the 21st of the streak, 2 the 49th, else 0; single mode only | made |
| 43 | V := + 0x13, then + 0x13 := 1 | made |
| 7, 10, 37, 39 | Rest's reset; Rest's store; the trainers' names; Frontier flag 10 | not yet |
| 9, 18, 24, 26, 29-36, 41, 42, 44 | the link and partner modes, and unused cases | not made |

All `likely`, from the explainer's reading; not run in the harness yet.

## The records

Save section 23's u16 records (record n at + 2n), from base B = 0x46 for the single mode and 0x4E for the double:
B + 0 the best streak, + 1 the streak, + 2 the CP, + 3 the CP used, + 4 the CP at the best streak, + 5, + 6, + 7 the
healing, rental and information ranks (1-3). All stop at 9999. The store (160 21 and 22) writes the streak, raises
the best to it and then writes the CP at it, and sets the mode's bit of + 0x1620 from + 0x27. `likely`.
