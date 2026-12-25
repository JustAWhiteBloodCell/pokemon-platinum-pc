# Map loads

What a map load resets in the scripts' memory (the field: [field-movement.md](field-movement.md)). The run starts
from the house state of `script_commands.py`; it does not record the ROM revision or the CPU mode.

Code: `sim::clearMapLoadFlags`, called first in `Game::enterZone`, before the zone's entry level scripts, on every
warp and every edge crossed.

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

**What the clear means for the game's scripts.** Which of these flags and variables the scripts use as per-zone
state is the scripts' affair.

| Claim | Confidence | Evidence |
|---|---|---|
| Cut's trees and Rock Smash's rocks hide by flags 32-61 | as on that page | [talking.md](talking.md), The person talked to |
| So the trees and rocks come back when the player leaves and returns | `likely` | the explainer's reading; not run in the game |
| The temporary flags 0x4000-0x403F are not cleared by a map load | none; not run | the explainer's reading |
