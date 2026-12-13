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
