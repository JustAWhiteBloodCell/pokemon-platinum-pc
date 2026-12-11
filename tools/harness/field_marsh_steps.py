#!/usr/bin/env python3
"""The Great Marsh's step count in the field (script-commands/500-599.md, Commands 514 and 795), from `grass-jit.dst`
(Route 201,
zone 342, plain ground). Save section 6's steps (+ 0x96) and balls (+ 0x98) and flag 0x967 are set, then left is held
for one step. Prints, by case, the steps before and after and the frames they changed, and the scripts started.
About 1 min. usage: run.sh field_marsh_steps.py ROM STATE.dst
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
import script_marsh as sm  # noqa: E402

START = 0x0203E880  # starts a script at a step's end, its number in r1 (the explainer's reading)
STEP_FRAMES = 160
LOCATION = 0x0227F430  # bag_use.py: the zone and tile


def step(nds: Nds, state: str, flag: int, steps: int, balls: int) -> dict:
    scripts, frame = [], [0]
    nds.load(state)
    field = sm.section(nds, sm.FIELD)
    nds.w16(field + sm.STEPS, steps)
    nds.w16(field + sm.BALLS, balls)
    byte = nds.read(sm.FLAG_BYTE, 1)[0] & ~(1 << sm.MARSH_FLAG % 8) | flag << sm.MARSH_FLAG % 8
    nds.write(sm.FLAG_BYTE, bytes([byte]))
    nds.run(10)
    nds.hook("exec", START, lambda a, n: scripts.append((frame[0], nds.register("r1"))))
    changed, last, where, moved = [], steps, nds.read(LOCATION, 20), []
    for f in range(1, STEP_FRAMES + 1):
        frame[0] = f
        nds.hold(*(["left"] if f <= 17 else []))
        nds.run(1)
        now = nds.u16(field + sm.STEPS)
        if now != last:
            changed.append((f, now))
            last = now
        if nds.read(LOCATION, 20) != where:
            where = nds.read(LOCATION, 20)
            moved.append(f)
    nds.hold()
    nds.hook("exec", START, None)
    if len(sys.argv) > 3:
        shot = Path(sys.argv[3]) / f"marsh-{flag}-{steps}-{balls}.ppm"
        nds.run(1, render=1)
        shot.write_bytes(b"P6\n256 192\n255\n" + bytes(nds.screens()[:256 * 192 * 3]))
    return {"steps": changed, "moved": moved, "scripts": scripts}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    state = sys.argv[2]
    for flag, steps, balls in [(0, 5, 30), (1, 5, 30), (1, 498, 30), (1, 499, 30), (1, 600, 30), (1, 5, 0)]:
        print(f"flag {flag} steps {steps} balls {balls}:", step(nds, state, flag, steps, balls), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
