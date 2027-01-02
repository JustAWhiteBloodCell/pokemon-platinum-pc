# Talking

What A talks to on the field: a person (across a counter too), a sign, a hidden item; a signboard read without A; and
the keys that end a message. The rest of the field: [field-movement.md](field-movement.md).

## Across a counter

`tools/harness/field_counter.py`, in Sandgem's Poké Mart (zone 419); the explainer named the routines:

1. The script command 190 warps the player to (3, 7) facing up. The clerk stands at (3, 5), behind the counter
   tile (3, 6).
2. A is pressed. A talk is told by the field's start of a script, 0x0203E880.

A looks for a person on the faced tile; when that tile's behaviour is 0x80, a counter, it looks on the tile one
further instead. `confirmed` by that run:

| Case | Result |
|---|---|
| as set up | the clerk's script starts across the counter |
| another behaviour given in place of 0x80 | nothing starts |
| the clerk's height raised by 0x8000 (half a tile) | nothing starts |

By the explainer's reading (`likely`, not run):

| Rule |
|---|
| Only 0x80 counts. |
| Only one tile is skipped: a person behind two counter tiles is not reached. |
| The person and the player must be in the same half-tile height unit (height / 0x8000). |
| The person's own facing is not checked. |
| Signs and other background events use the faced tile only, with no counter skip. |

In the engine, `FieldWorld::talk` does the same (`kCounter`, `kTalkHeight`); a field move's tile is still the faced
tile's.

## The message

### The message's keys

A or B turns a message's page and ends the wait after it (49, script-commands). `confirmed`: from the new game's first
control, `make_states.py`'s keys go through the friend's visit, the mother's two talks and the friend's house with B
alone, and the story goes on; an engine whose pages turned with A alone stood at the first page's end.

**A message whose text ends at a wait** (0x25BC, [text.md](text.md); 5,046 of `pl_msg`'s 46,053, in 302 banks).
`confirmed` at MID by `tools/harness/field_last_wait.py` on the friend's first message at their door in Twinleaf Town,
49 runs, and by pictures. Frames count from the press, on the frame before the keys are read. The `confirmed` covers
the first two rows too (commit 67a3df0d names the same tool for them).

| Case | What happens |
|---|---|
| the page has printed | the message stays with the arrow until a press, and the script waits with it |
| the press | plays the page sound and takes the arrow away; the text stays, and the script goes on |
| A, B | do the same |
| X, the pad | do nothing |
| the next command, a key pressed while the page printed | 5 frames after the press, 4 after the frame that reads it |
| the next command, no key pressed while the page printed | 7 frames after the press, 6 after the frame that reads it |
| a key held since before the wait | does nothing until it is let go and pressed again |
| a press while the text prints | does nothing for the wait; it speeds the text at most |
| a press on the second frame of a pass, gone at the next | not seen |
| a page no key sped, a press in the first 5 frames of the arrow | lost |
| a page no key sped, a press in the next 2 frames | takes 9 |

Play takes the last two like any other press. Why is not known.

From the ROM's scripts (the same tool):

| Uses of 44 | Count | Followed by a wait for a key (48-50), so two presses |
|---|---|---|
| with such a message | 1,651 | 7 |
| with another message | 3,137 | 1,832 |

Text printed whole (43) is taken to need no press (`likely`).

## The person talked to

`tools/harness/field_talked_id.py`, on the test bed of `script_commands.py`: her local id (her record's +0x08) is
written before A is pressed, and command 73's operand is made 0x800D. With her id 0, 5 and 37, the sound routine is
asked for 0, 5 and 37. `confirmed`: a talk puts the id of the person talked to in variable 0x800D.

| Fact | Confidence |
|---|---|
| Cut's trees (look 86, script 10000) and Rock Smash's rocks (look 85, script 10001) remove the person talked to by 101 on 0x800D | `likely`, explainer |
| That 101 also sets their hide flag (32-61) | `likely`, explainer |
| Those flags are cleared on the next map load ([map-load.md](map-load.md)), so the tree and the rock come back | |

In the engine:

- Talking to Eterna's tree (zone 65, id 14) with a party member that knows Cut runs to the cut-in, the tree goes and
  flag 32 is set. A rock of zone 199 (id 1) does the same with Rock Smash. `play_test`'s `cutAndSmash` does both.
- `FieldWorld::talk` sets 0x800D to the person's id once their script has started.

## Signs

`tools/harness/field_signs.py`: command 190 warps the player beside a sign, and A is pressed. A read is told by the
field's start of a script, 0x0203E880, number in r1.

A reads a sign of the zone's event file ([events.md](events.md), Signs) on the faced tile when the player faces the
way its facing word names:

| Word 16 | Reads facing | Confidence | Checked |
|---|---|---|---|
| 0 | up | `confirmed` | Valley Windworks' door (zone 200, script 4): from below; not from the left, right or above |
| 1 | right | `confirmed` | zone 136: from its side |
| 2 | left | `confirmed` | zone 10: from its side and one other |
| 3 | down | `confirmed` | zone 306: from its side and three others |
| 4 | any way | `confirmed` | zone 200's hidden item, below: from all four sides |
| 5 | left or right | `confirmed` | zone 384: from both sides |
| 6 | up or down | `likely` | the explainer's reading; no sign of the ROM has it |

### Hidden items (kind 2)

All 262 kind-2 events have facing word 4 and scripts from 8000 up.

`confirmed` by `field_signs.py`, zone 200's hidden item (script 8000, at (236, 651)):

| Case | Result |
|---|---|
| A from each of the four sides | its script starts |
| the script runs | it sets flag 730, the script less 7270 |
| flag 730 set first | A starts nothing |

By the explainer's reading (`likely`), a script from 8000 to 8799 starts with these, from ARM9's table at 0x020EA378:

| Variable | Value |
|---|---|
| 0x8000 | the item |
| 0x8001 | the count |
| 0x8002 | that flag |

The table, also by the explainer's reading (`likely`): 8-byte entries.

| Field | Type |
|---|---|
| item | u16 |
| count | u8 |
| a byte, 0-2 | not read |
| zero | u16 |
| index: the script less 8000 | u16 |

Its 257 entries are keyed by that index (0-283), not by position (read from the ROM).

### Order and the rest

The explainer's reading (`likely`, not run):

| Rule |
|---|
| A person on the faced tile (or across a counter) wins over a sign. |
| A sign wins over the faced tile's behaviour (field-movement.md, Facing furniture). |
| The first sign in file order that reads wins. |
| Signs read only on planes 0 and 1 (all of the field outside the Distortion World). |
| No height, bike or surf test. |
| A sign leaves 0x800D as it was. |
| Kind 1 (two signs: zone 84's script 5 and zone 415's script 4) also starts without A ([Signboards](#signboards)). |

A sign that command 395 moved reads on its new tile only ([script-commands/300-399.md](script-commands/300-399.md),
Command 395; `likely`: the game reads the loaded copy it writes).

In the engine, `FieldWorld::talk` does all of this except the plane test, through `FieldSource::signs` and
`hiddenItems`, `readsFacing` and the field state's moved signs.

### Signboards

A signboard (looks 91-96, [looks.md](looks.md#boards); 212 people in 65 zones) is read without A. `confirmed` by
`tools/harness/field_boards.py` on zone 33's board at (35, 722), script 16, by the calls of the script starter
(0x0203E880):

| Case | Result |
|---|---|
| a step that ends facing up below the board, on foot or with B held | starts its script on the walk's last frame |
| a turn that ends facing up there, though up was let go before | starts it |
| standing there facing up, up held | starts it at once |
| standing there facing up, nothing held | nothing happens |
| a step that ends there facing another way | starts nothing |
| A closes the board, up still held | starts it again 7 frames after the press, with no step into the board between |
| A closes the board, nothing held | it stays closed |
| zone 415's sign of kind 1, script 4 | the same |

The engine's fifth step after the press starts it again: the game reads the key two frames late
(`tests/play_talk_test.cpp`: the fifth step is the game's seventh frame).

By the explainer's reading (`likely`, not run) it comes after the step's other checks (sight, triggers, warps, wild
Pokémon) and before A. In the engine: `FieldWorld::readBoard`, called by play as a step or a turn ends and on an idle
frame with up held. That the script's first command waits a frame after a step, as a trigger's does, is a `guess`.
