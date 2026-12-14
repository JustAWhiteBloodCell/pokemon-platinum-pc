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

Checked on Valley Windworks' door (zone 200, script 4, word 0: up only, not from the left, right or above), its
kind-2 event (script 8000, word 4: all four sides), and signs of zones 10 (word 2), 306 (word 3) and 136 (word 1),
each from its side and from one or more others. Word 5, on one sign of the ROM (zone 384), was not run; the engine
reads it from no side (`guess`).

In the ROM, kind 2 (word 2) has 262 events, all with facing word 4 and scripts from 8000 up (`guess`: hidden items);
kind 1 has two. The kind is not read: the engine treats every kind alike. Which wins when a person and a sign share
the faced tile is not run; the engine takes the person first, then the sign, then the faced tile's behaviour
(field-movement.md, Facing furniture) (`guess`).

A sign that command 395 moved reads on its new tile only ([script-commands/300-399.md](script-commands/300-399.md),
Command 395; `likely`: the game reads the loaded copy it writes). In the engine, `FieldWorld::talk` does this through
`FieldSource::signs` (`readsFacing`) and the field state's moved signs.
