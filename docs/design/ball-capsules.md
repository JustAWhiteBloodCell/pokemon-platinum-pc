# The Ball Capsules

Command 169 ([script-commands/100-199.md](../re/script-commands/100-199.md)) opens a PC's Ball Capsule editor: twelve
capsules of up to eight seals, and which party member has which capsule. The rules and the saved state are made; the
screen is not, so 169 still closes at once ([O306](../open-items.md)).

| Evidence | What it runs |
|---|---|
| `tools/harness/ball_capsules.py` | Made seals, capsules and members in RAM; the save's bytes, the members' and the sounds after keys and touches |
| Scratch runs, not kept (their pictures are the game's) | The rows marked "scratch" |

| Part | Files |
|---|---|
| The rules | `src/sim/ball_capsules.*` |
| A member's capsule in the state | `formats::HeldCapsule`, `src/script/state_capsules.cpp` |
| Tests | `tests/ball_capsules_test.cpp`, `tests/save_test.cpp` |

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
