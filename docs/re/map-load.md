# Map loads

What a map load resets in the scripts' memory (the field: [field-movement.md](field-movement.md)).

## Flags 0-63 and variables 0x4000-0x401F

`confirmed` by `tools/harness/field_map_flags.py`, from the house state of `script_commands.py`, each case from a
fresh load with flags 30, 63 and 64 set and variables 0x4000, 0x401F and 0x4020 written to 0x1234:

- a warp by command 190 to Twinleaf (zone 411) clears flags 30 and 63 and variables 0x4000 and 0x401F, and keeps flag
  64 and variable 0x4020;
- walking from Route 202 (zone 343) across its edge into Jubilife (zone 3) clears the same four and keeps flag 64
  (0x4020 then reads 97, written by something in Jubilife's load, so it shows nothing there); the routine the explainer
  named for the clear (ARM9 0x0203F1C4) starts once on that walk;
- standing in Route 202 for as long changes none of the six.

So flags 0-63 and variables 0x4000-0x401F hold only while the player stays in a zone. Which of them the game's
scripts use that way is the scripts' affair: Cut's trees and Rock Smash's rocks hide by flags 32-61
([talking.md](talking.md), The person talked to), so they come back when the player leaves and returns, by the
explainer's reading (`likely`, not run in the game). By its reading the temporary
flags 0x4000-0x403F are not cleared here; that is not run.

In the engine: `sim::clearMapLoadFlags`, called first in `Game::enterZone`, before the zone's entry level scripts,
on every warp and every edge crossed.
