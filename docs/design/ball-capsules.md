# The Ball Capsules

Command 169 ([script-commands/100-199.md](../re/script-commands/100-199.md)) opens a PC's Ball Capsule editor: twelve
capsules of up to eight seals, and which party member has which capsule. The burst of the seals as a ball opens waits for
the move animations ([O307](../open-items.md)).

| Evidence | What it runs |
|---|---|
| `tools/harness/ball_capsules.py` | Made seals, capsules and members in RAM; the save's bytes, the members' and the sounds after keys and touches |
| `tools/harness/ball_capsules_save.py` | A save play wrote, with a capsule and its member: the game loads both, and its own save has them unchanged |
| Scratch runs, not kept (their pictures are the game's) | The rows marked "scratch" |

| Part | Files |
|---|---|
| The rules | `src/sim/ball_capsules.*` |
| The screen: stages, keys, mouse, times | `src/apps/ball_capsules_screen.*` |
| Its pictures | `src/apps/ball_capsules.h`, `src/apps/ball_capsules_view.cpp` |
| In the field menus, and what it does to the game | `src/apps/ball_capsules_menus.cpp` |
| A member's capsule in the state | `formats::HeldCapsule`, `src/script/state_capsules.cpp` |
| Tests | `tests/ball_capsules_test.cpp`, `tests/play_capsules_test.cpp`, `tests/save_test.cpp` |

The party's capsules are in the script state, the designs and the case in play's goods. The screen itself is not: a state
loaded while the script waits on 169 opens it anew.

## Bytes

| Where | What | Confidence |
|---|---|---|
| Save section 21, + 0 | 12 designs of 24 bytes: 8 places of a seal's id (0 none), x and y, the seal's middle on the lower screen | `confirmed` |
| Section 21, + 0x120 | The seals in the case, a byte each by id - 1 | `confirmed` |
| A party member's battle values, + 5 | Its capsule's number, 1 to 12; 0 for none | `confirmed` |
| The same, + 0x4C | 24 bytes, the member's own copy of the design | `confirmed` |

## Rules

| What | Does | Confidence |
|---|---|---|
| Opening | A capsule without seals loses its member | `confirmed` |
| SET | The member gets the number and a copy of the design, once the party screen's last message is left | `confirmed` |
| REMOVE | The number is 0; the member's copy stays | `confirmed` |
| SHIFT | Two capsules change places, and their members' numbers; the members' copies stay | `confirmed` |
| A seal picked from the list | The first free place; one less in the case at once | `confirmed` |
| A seal let go | Stays up to 60 pixels from (190, 70); past that it goes back to the case | `confirmed` |
| CONFIRM | Writes the capsule, and its member's copy; a capsule without seals loses its member, whose copy stays | `confirmed` |
| The next move in the grid | Sorts the capsule's seals from the front, the last touched first; the member's copy keeps its order | `confirmed` |
| CANCEL, then YES | The case and the capsule as they were | `confirmed` |
| No free place, or none left in the case | Refused with a sound | `confirmed` |
| CONFIRM, also with no change | Adds 2 to the score | `confirmed` (scratch) |

## One screen

The DS shows the grid or the preview above, and the capsule or its editor below. Play shows one at a time: the grid, then
the editor, the preview while it runs, and SET's party screen, with black between them.

| Part | Files of `application/custom_ball/data/cb_data.narc` (tiles, map) |
|---|---|
| Grid | 0x10C, 0x11C; its capsules 0x10A and cursors 0x113 |
| The preview's stage | 0x10D, 0x11D |
| Editor | the capsule 0x10B, 0x11B, moved 56 right and 16 up; the panel over it 0x10B, 0x11A |
| Seals | the member that the ARM9 code's seal table names |
| Texts | bank 8; the seals' names, bank 12; the party screen's 34, 29, 42 and 129 of bank 453 |

## Keys and mouse

The game's grid and menus take keys, its editor only the stylus. The sounds are the game's (`confirmed`).

| Where | Input | Does | Sound |
|---|---|---|---|
| Grid | Left, Right | Go round all twelve | 0x5DC |
| Grid | Up, Down | A row; nothing past the first and the last | 0x5DC |
| Grid | A, or a click on a capsule | The menu: SET or REMOVE with seals on it, EDIT, SHIFT, QUIT | 0x5DC |
| Grid | B | Leaves; during SHIFT, back to the first capsule | 0x5DD |
| Editor | Drag a seal with the mouse | From the list, on the capsule, or off it | 0x5EB, 0x5EA |
| Editor | The pad moves an arrow; A picks up and lets go | The same (ours) | the same |
| Editor | L, R, or their buttons | The list's pages | 0x6C5 |
| Editor | SELECT, or its button | The preview | 0x5DD |
| Editor | START, or CONFIRM | Writes the capsule | 0x5E2 |
| Editor | B, or CANCEL | Back; after a change it asks first | 0x5DD |

## Where play differs

| What | Game | Play |
|---|---|---|
| A seal picked up | Leaves the save's case at once | Leaves the screen's count; the case changes at CONFIRM, so that no kept state loses a seal |
| Where a touch puts a seal | 1 pixel right of it and under it (`confirmed`) | Under the pointer |
| CANCEL's question | Two buttons to touch | The YES/NO menu |
| Into and out of the editor | The capsule slides, the upper screen goes through black | Through black |
| The preview | The ball, the Pokémon at 53 frames, the seals' burst, away at about 228, over at about 260 | The Pokémon alone, at those times |

## Its pictures

Beside the game's, by colour bits (`ball_capsules_test` with `PT_CAPSULE_PICTURES`; the game's are scratch):

| Picture | Pixels that differ |
|---|---|
| The grid; the grid with its menu | 0 |
| The editor, at the corner marks' same step | 0 |
| The preview's stage before the Pokémon | 148, the ball, not drawn |
| CANCEL's question | not compared: the menu is ours |

The picture is drawn anew each frame while the screen is open, since the marks and icons move: 256 x 192 pixels, 192 KB.
With the sanitizers on it takes 14 ms for the editor, 10 ms for the grid and 4 ms for the stage; a release build is not
timed.
