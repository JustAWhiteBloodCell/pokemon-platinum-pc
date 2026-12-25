# Talking

What A talks to on the field (the rest of the field: [field-movement.md](field-movement.md)).

`confirmed` by `tools/harness/field_counter.py` (Sandgem's Poké Mart, zone 419: the player warped by command 190
to (3, 7) facing up, the clerk at (3, 5) behind the counter tile (3, 6); a talk is told by the field's start of a script,
0x0203E880; the explainer named the routines): A looks for a person on the faced tile, but when that tile's behaviour is
0x80, a counter, on the tile one further instead. The clerk's script starts across the counter; given another
behaviour in place of 0x80, nothing starts; with the clerk's height raised by 0x8000 (half a tile), nothing starts.

By the explainer's reading (`likely`, not run): only 0x80 counts and only one tile is skipped, so a person behind two
counter tiles is not reached; the person and the player must be in the same half-tile height unit (height / 0x8000);
the person's own facing is not checked; signs and other background events use the faced tile only, with no counter
skip.

In the engine, `FieldWorld::talk` does the same (`kCounter`, `kTalkHeight`); a field move's tile is still the faced
tile's.

## The message's keys

A or B turns a message's page and ends the wait after it (49, script-commands). `confirmed`: from the new game's first
control, `make_states.py`'s keys go through the friend's visit, the mother's two talks and the friend's house with B
alone, and the story goes on; an engine whose pages turned with A alone stood at the first page's end.

A message whose text ends at a wait (0x25BC, [text.md](text.md); 5,046 of `pl_msg`'s 46,053, in 302 banks) stays with
the arrow until a press, and the script waits with it. The press plays the page sound and takes the arrow away; the
text stays, and the script goes on. `confirmed` at MID by `tools/harness/field_last_wait.py` on the friend's first
message at their door in Twinleaf Town, 49 runs, and by pictures; frames count from the press, on a pass's first frame:

- A and B do the same. X and the pad do nothing.
- The next command comes 5 frames after the press if a key was pressed while the page printed, else 7.
- A key held since before the wait does nothing until it is let go and pressed again. Neither does a press while the
  text prints: it speeds the text at most. A press on the second frame of a pass and gone at the next is not seen.
- On a page no key sped, a press in the first 5 frames of the arrow is lost too, and one in the next 2 takes 9. Play
  takes both like any other. Why is not known.

Of the 1,651 uses of 44 with such a message, 7 are followed by a wait for a key (48-50) and so take two presses; of the
3,137 with another message, 1,832 are (the same tool, from the ROM's scripts). Text printed whole (43) is taken to need
no press (`likely`).

## The person talked to

`confirmed` by `tools/harness/field_talked_id.py` (the test bed of `script_commands.py`: her local id, her record's
+0x08, written before A is pressed, and command 73's operand made 0x800D): with her id 0, 5 and 37, the sound
routine is asked for 0, 5 and 37. A talk puts the id of the person talked to in variable 0x800D.

Cut's trees (look 86, script 10000) and Rock Smash's rocks (look 85, script 10001) remove the person talked to by
101 on 0x800D, which also sets their hide flag (32-61), by the explainer's reading (`likely`); in the engine,
talking to Eterna's tree (zone 65, id 14) with a party member that knows Cut runs to the cut-in, the tree goes and
flag 32 is set, and a rock of zone 199 (id 1) the same with Rock Smash. Those flags are cleared on the next map load
([map-load.md](map-load.md)), so the tree and the rock come back.

In the engine: `FieldWorld::talk` sets 0x800D to the person's id once their script has started; `play_test`'s
`cutAndSmash` cuts the tree and smashes the rock above.

## Signs

`confirmed` by `tools/harness/field_signs.py` (the player warped by command 190 beside a sign, A pressed; a read is
told by the field's start of a script, 0x0203E880, number in r1): A reads a sign of the zone's event file
([events.md](events.md), Signs) on the faced tile when the player faces the way its facing word names:

| Word 16 | Reads facing |
|---|---|
| 0 | up |
| 1 | right |
| 2 | left |
| 3 | down |
| 4 | any way |
| 5 | left or right |
| 6 | up or down (`likely`: the explainer's reading; no sign of the ROM has it) |

Checked on Valley Windworks' door (zone 200, script 4, word 0: up only, not from the left, right or above), and signs
of zones 10 (word 2), 306 (word 3), 136 (word 1) and 384 (word 5, from both sides), each from its side and from one
or more others.

**Hidden items (kind 2).** All 262 kind-2 events have facing word 4 and scripts from 8000 up. Zone 200's (script
8000, (236, 651)) reads from all four sides; its script then sets flag 730, the script less 7270; with flag 730 set
first, A starts nothing (`confirmed`, the same run). By the explainer's reading (`likely`), a script from 8000 to 8799
starts with 0x8000 = the item, 0x8001 = the count and 0x8002 = that flag, from ARM9's table at 0x020EA378: 8-byte
entries, a u16 item, a u8 count, a byte (0-2, not read), a zero u16 and the u16 index, the script less 8000. Its 257
entries are keyed by that index (0-283), not by position (read from the ROM).

**Order and the rest** (the explainer's reading, `likely`, not run): a person on the faced tile (or across a counter)
wins over a sign, a sign over the faced tile's behaviour (field-movement.md, Facing furniture); the first sign in file
order that reads wins; signs read only on planes 0 and 1 (all of the field outside the Distortion World); no height,
bike or surf test; a sign leaves 0x800D as it was. Kind 1 (two signs: zone 84's script 5 and zone 415's script 4)
also starts without A ([Signboards](#signboards)).

A sign that command 395 moved reads on its new tile only ([script-commands/300-399.md](script-commands/300-399.md),
Command 395; `likely`: the game reads the loaded copy it writes). In the engine, `FieldWorld::talk` does all of this
except the plane test, through `FieldSource::signs` and `hiddenItems`, `readsFacing` and
the field state's moved signs.

### Signboards

A signboard (looks 91-96, [looks.md](looks.md#boards); 212 people in 65 zones) is read without A. `confirmed` by
`tools/harness/field_boards.py` on zone 33's board at (35, 722), script 16, by the calls of the script starter
(0x0203E880):

- A step that ends facing up below the board starts its script on the walk's last frame, on foot or with B held.
- So does a turn that ends facing up there, though up was let go before.
- Standing there facing up, up held starts it at once; with nothing held nothing happens.
- A step that ends there facing another way starts nothing.
- When A closes the board, up still held starts it again 7 frames after the press, with no step into the board
  between; with nothing held it stays closed. The engine's fifth step after the press starts it: the game reads the key
  two frames late.
- Zone 415's sign of kind 1, script 4, does the same.

By the explainer's reading (`likely`, not run) it comes after the step's other checks (sight, triggers, warps, wild
Pokémon) and before A. In the engine: `FieldWorld::readBoard`, called by play as a step or a turn ends and on an idle
frame with up held. That the script's first command waits a frame after a step, as a trigger's does, is a `guess`.
