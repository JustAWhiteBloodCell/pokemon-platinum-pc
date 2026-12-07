"""A bump into a person (field-movement.md, Strength), from the house state of script_commands.py: the player walked
below the test-bed person (TO_HER) and left standing 40 frames, then up held 140 frames. The player's motion counter
(record + 0xFA, 0x022A1B12: 16 when a bump starts, down one every 2 frames; field-movement.md, Timings) is read after
each frame. Checked: the player stays on (4, 7) facing up, and a bump starts on frames 1, 35, 69, 103 and 137 of the hold,
every 34 frames, as into a wall.
About 10 s. usage: run.sh field_bump_person.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

COUNTER = sc.PLAYER_RECORD + 0xFA


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER + ",none:40")
    nds.hold("up")
    starts, tiles, last = [], set(), 0
    for f in range(140):
        nds.run(1)
        counter = nds.u16(COUNTER)
        if counter == 16 and last != 16:
            starts.append(f)
        last = counter
        tiles.add((nds.u32(sc.PLAYER_RECORD + 0x58), nds.u32(sc.PLAYER_RECORD + 0x60), nds.u32(sc.PLAYER)))
    nds.hold()
    checks = [("bumps every 34 frames", starts == [1, 35, 69, 103, 137], starts),
              ("stays, facing up", tiles == {(4, 7, 0)}, tiles)]
    for name, ok, got in checks:
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
    return 0 if all(ok for _, ok, _ in checks) else 1


if __name__ == "__main__":
    sys.exit(main())
