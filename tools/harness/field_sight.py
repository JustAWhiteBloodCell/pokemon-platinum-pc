#!/usr/bin/env python3
"""Trainer sight (field-movement.md, Trainer sight). Route 202 (zone 343) has a trainer at (166, 813), event 0: sight
kind 1, range 5 (event word 14), facing down, script 3000, so trainer 1. From the house state of script_commands.py,
the test-bed script after 73 is rewritten to warp to zone 343 (190) onto a tile, facing down, and end. Then the field
runs 300 frames with nothing held, or with left held from frame 200 for 10 frames.

A sighting is the call of the routine that fills the script's approach records (0x0203E8B0). Predicted:
- 5 tiles below the trainer: seen; 6 below: not; beside its column: not;
- 5 below with flag 0x550 + 1 set (beaten): not;
- from beside its column, a walk left onto the column: seen 2 frames after the player's next tile (+0x64 of the
  player's record) changes, before the walk ends.
Prints one line a case, exits 1 if any differs. About 1 min. usage: run.sh tools/harness/field_sight.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ROUTE_202, TRAINER_X, TRAINER_Z, TRAINER = 343, 166, 813, 1
WARP, END, FACING_DOWN = 190, 2, 1
REGISTER = 0x0203E8B0  # fills the approach records (the explainer's reading)
NEXT_X = 0x64  # the player's record: the tile a step goes to, set as it starts
FIRST_BEATEN, FRAMES, PRESS, HELD = 0x550, 300, 200, 10
SEEN_AFTER = 2  # frames from the next tile changing to the sighting


def run(nds: Nds, x: int, z: int, beaten: bool, walk: bool) -> tuple[int | None, int | None]:
    """The frame of the sighting, if any, and the frame the player's next x changed, if it did."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    if beaten:
        sc.set_flag(FIRST_BEATEN + TRAINER)(nds)
    done, seen, frame = [False], [], [0]

    def on73(addr, size):
        if not done[0]:
            done[0] = True
            # The context's word at +8 is the script position: here, command 73's operand.
            at = nds.u32(nds.register("r0") + 8) + 2
            nds.write(at, words(WARP, ROUTE_202, 0, x, z, FACING_DOWN) + words(END))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", REGISTER, lambda a, s: seen.append(frame[0]))
    nds.hold("a")
    moved, before = None, None
    for frame[0] in range(FRAMES + PRESS):
        if frame[0] == 4:
            nds.hold()
        if walk and frame[0] == PRESS:
            nds.hold("left")
        if walk and frame[0] == PRESS + HELD:
            nds.hold()
        nds.run(1)
        nx = nds.u32(sc.PLAYER_RECORD + NEXT_X)
        if frame[0] > PRESS and moved is None and nx != before:
            moved = frame[0]
        before = nx
    nds.hook("exec", sc.handler(nds, 73), None)
    nds.hook("exec", REGISTER, None)
    return (seen[0] if seen else None), moved


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    # (name, x, z, beaten, walk, seen)
    cases = [("5 below", TRAINER_X, TRAINER_Z + 5, False, False, True),
             ("6 below", TRAINER_X, TRAINER_Z + 6, False, False, False),
             ("beside", TRAINER_X + 1, TRAINER_Z + 3, False, False, False),
             ("5 below, beaten", TRAINER_X, TRAINER_Z + 5, True, False, False),
             ("walk onto the column", TRAINER_X + 1, TRAINER_Z + 3, False, True, True)]
    for name, x, z, beaten, walk, want in cases:
        seen, moved = run(nds, x, z, beaten, walk)
        ok = (seen is not None) == want
        if walk:
            ok = ok and moved is not None and seen == moved + SEEN_AFTER
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: seen at {seen}, next tile at {moved}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
