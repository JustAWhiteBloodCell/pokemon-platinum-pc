# Map loads

What a map load resets in the scripts' memory (the field: [field-movement.md](field-movement.md)). The run starts
from the house state of `script_commands.py`; it does not record the ROM revision or the CPU mode.

Code: `sim::clearMapLoadFlags`, called first in `Game::enterZone`, before the zone's entry level scripts, on every
warp and every edge crossed; Strength, Flash and Defog in `FieldWorld::entered`.

## Flags 0-63 and variables 0x4000-0x401F

A map load clears flags 0-63 and variables 0x4000-0x401F, so they hold only while the player stays in a zone.

**Run.** `tools/harness/field_map_flags.py`. Each case starts from a fresh load with flags 30, 63 and 64 set and
variables 0x4000, 0x401F and 0x4020 written to 0x1234. Every row and the line under the table: `confirmed` by this
run.

| Case | Flags 30, 63; variables 0x4000, 0x401F | Flag 64 | Variable 0x4020 |
|---|---|---|---|
| Warp by command 190 to Twinleaf (zone 411) | cleared | kept | kept |
| Walk from Route 202 (zone 343) across its edge into Jubilife (zone 3) | cleared | kept | reads 97, written by something in Jubilife's load, so it shows nothing |
| Stay in Route 202 for as long | kept | kept | kept |

On the walk into Jubilife, the routine the explainer named for the clear (ARM9 0x0203F1C4) starts once.

## The entry's own flags

Run: `tools/harness/field_entry_clears.py`, with flags 0-79 and those near the listed ones set and variables around the
listed ones filled, on warps (190) into Routes 206 and 207 and walks over the edge between them, both ways. Nothing else
that was filled was cleared. `confirmed`:

| Flag or variable | A warp | An edge |
|---|---|---|
| 0x962 (Strength), 0x96D and 0x996, variable 0x4034 | cleared | cleared |
| 0x994 | cleared | kept |
| 0x97A (Flash) and 0x97B (Defog) | cleared, but not into a cave (field-movement.md) | kept |

Flag 0x965 goes too, with any step (script-commands/300-399.md, Command 356).

**What the clear means for the game's scripts.** Which of these flags and variables the scripts use as per-zone
state is the scripts' affair.

| Claim | Confidence | Evidence |
|---|---|---|
| Cut's trees and Rock Smash's rocks hide by flags 32-61 | as on that page | [talking.md](talking.md), The person talked to |
| So the trees and rocks come back when the player leaves and returns | `likely` | the explainer's reading; not run in the game |
| The temporary flags 0x4000-0x403F are not cleared by a map load | none; not run | the explainer's reading |
