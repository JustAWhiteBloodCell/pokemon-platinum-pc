# The Hall of Fame's records

Command 177 ([script-commands/100-199.md](../re/script-commands/100-199.md)) shows the past Hall of Fame entries on a
PC. They are read from the save as it was last written ([saves.md](../re/saves.md#the-hall-of-fame)). 176's own scene is
in [field-menus.md](field-menus.md).

| Evidence | What it runs |
|---|---|
| `tools/harness/hall_records.py` | Three made entries of 1, 6 and 2 members: sounds, cries, what each key shows, and our picture against the game's |
| Scratch runs, not kept (their pictures are the game's) | The rows marked "scratch" below: times, fades, a full ring |

| Part | Files |
|---|---|
| The entries | `formats::readFameRecords` in `src/formats/save_fame.cpp` |
| The screen: keys, mouse, times, picture | `src/apps/hall_records.*` |
| In the field menus | `src/apps/hall_records_menus.cpp` |
| Tests | `tests/hall_records_test.cpp`, `tests/play_hall_test.cpp`, `tests/save_test.cpp` |

Nothing of the screen is in a saved state: a state loaded while the script waits on 177 opens it anew, at the newest
entry.

## Picture

The screen is on the DS's upper screen; the lower one is empty. Its background is `graphic/dendou_pc.narc`: member 0 the
screen, 1 the tiles, 2 the colours. The texts are entries of bank 352 of `msgdata/pl_msg.narc`.

| Part | Place | What |
|---|---|---|
| Title | window at tile (1, 1), 30 x 2 | entry 0: the entry's number, counted from the first made, and its date; the month's short name from bank 414 |
| Members | middles (120, 56), (40, 56), (200, 56), (136, 112), (216, 112), (56, 112) | front pictures with their form and colours, over the windows and the texts; the chosen one in front, the others halfway to what is under them but not showing through each other |
| Lines | window at tile (1, 19), 30 x 4 | nickname, species, gender, level; then entry 2 and the trainer's name |
| Moves, after A | the same window | four names (bank 647) in two columns, up to the first empty move |

## Keys and mouse

| Input | Game | Confidence | Play |
|---|---|---|---|
| Down, Up | The next or the last member. Past an entry's last member, the newer entry's first; before its first, the older entry's last | `confirmed` | the same |
| Left, Right | The older or the newer entry, at its first member | `confirmed` | the same |
| Past the oldest or the newest | Goes round all 30 places, the ones never filled too: these show no member and wrong numbers | `confirmed` (scratch) | goes round the entries there are |
| A | The moves instead of the names, and back; kept for the other members. Sound 0x5DC | `confirmed` | the same |
| B | Leaves. Sound 0x60E | `confirmed` | the same |
| R, SELECT, START | Nothing | `confirmed` | nothing |
| A click on a member | - | ours | chooses it; on the chosen one, or on its lines, as A |
| A click on the title | - | ours | its left half the older entry, its right half the newer |

A member chosen is heard with its cry.

## Times

In frames, from scratch runs (`confirmed` there; no kept script measures them).

| What | Game | Play |
|---|---|---|
| Fade in | after 25 to 49 frames, by the members loaded; 6 steps, 2 frames each | after 20 and 5 a member |
| First cry | about 23 | 24 |
| Another member | the cry at once, the words after 4, the picture after 5 | all at once |
| Another entry | words gone after 4, members after 8; the new members after 19 (two) to 37 (six), the title 3 later, the lines 1 or 2 after it | 19 to 37, 3 and 1 |
| Closing | black from 3 frames after B, the script goes on after about 20 | 3 and 20 |
