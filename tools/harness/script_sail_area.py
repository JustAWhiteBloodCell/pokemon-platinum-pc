#!/usr/bin/env python3
"""Where 573 of kind 3 finds Canalave's ship (script-commands/500-599.md, Command 573), from the house state of
script_commands.py: for each tile of x 42-48, z 746-752 of zone 33 (the ship, model 0x22, stands on tile (47, 749)),
the test-bed script after 73 is rewritten to warp (190) there, wait 60 frames and run `573 3 3 288 100 502` and a cry.
A tile is a trip when 573 runs and the game's error routine (0x02022974, the explainer's) is not called within 20
frames. Checked: the trips are exactly x 44-46 by z 747-751, 1 to 3 tiles west of the ship and up to 2 north or south.
About 40 min. usage: run.sh tools/harness/script_sail_area.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_sail as ss  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

KIND, FACING_RIGHT, IRON_ISLAND, LANDING = 3, 3, 288, (100, 502)
XS, ZS = range(42, 49), range(746, 753)
TRIPS = {(x, z) for x in range(44, 47) for z in range(747, 752)}
FRAMES, AFTER = 600, 20


def trip(nds: Nds, start: tuple) -> bool | None:
    """True for a trip, False for the error routine, None when 573 did not run."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, got, frame = [], {}, [0]

    def on73(addr, size):
        if not done:
            done.append(1)
            warp = words(190, ss.HARBOUR, 0, *start, ss.START_FACING, ss.COUNT, ss.WAIT, 0x8004)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, warp + words(ss.SAIL) + bytes([KIND, FACING_RIGHT])
                      + words(IRON_ISLAND, *LANDING, ss.CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, ss.SAIL): lambda a, n: got.setdefault("573", frame[0]),
             ss.ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "573" in got and (f - got["573"] > AFTER or "error" in got):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return ("error" not in got) if "573" in got else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    found = set()
    for z in ZS:
        row = ""
        for x in XS:
            got = trip(nds, (x, z))
            row += "?" if got is None else "T" if got else "."
            if got:
                found.add((x, z))
        print(z, row, flush=True)
    ok = found == TRIPS
    print(f"{'ok  ' if ok else 'FAIL'} the trips are x 44-46 by z 747-751")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
