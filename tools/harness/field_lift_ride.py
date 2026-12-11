"""The lifts' ride frame by frame (script-commands/600-699.md, Commands 603 and 604; field-movement.md, Lifts), set up as
script_lift_ride.py does: a warp (190) onto the lift's tile, 604, a cry. The player's height (+0x74 of the player's
record) is read every frame from the 604 to the cry. Checked:
- zone 291 from (11, 23), down from 144.0: the height first changes 4 frames after the 604, to the lift's 143.0
  (it was the ground's 16.0 before), then by 1.0 every 2 frames, N = 128 steps, the last at 16.0; the cry 4 frames
  after the last change;
- zone 176 from (8, 15), up from 0 by 2.0 a step, N = 80, to 160.0, the same frames.
About 1 min. usage: run.sh field_lift_ride.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

RIDE = 604
FIRST_STEP, STEP_FRAMES, END_FRAMES = 4, 2, 4  # frames from the 604 to the first step, between steps, after the last
FRAMES = 1200


def heights(nds: Nds, zone: int, x: int, z: int) -> tuple[list, int | None]:
    """The player's height at each frame from the 604's, and the frame of the cry counted the same way."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, started, cried, out = [0], [], [], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, x, z, 0, RIDE, 76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RIDE): lambda a, n: started.append(frame[0]),
             sc.CRY: lambda a, n: cried.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if started:
            out.append(struct.unpack("<i", nds.read(sc.PLAYER_RECORD + 0x74, 4))[0] / 4096)
        if cried:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return out, (cried[0] - started[0]) if cried and started else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    bad = 0

    def check(name, ok, got):
        nonlocal bad
        bad += 0 if ok else 1
        print(("ok   " if ok else "FAIL ") + name + ": " + repr(got))

    for name, place, start, step, steps in (("Iron Island, down", (291, 11, 23), 144.0, -1.0, 128),
                                            ("the League, up", (176, 8, 15), 0.0, 2.0, 80)):
        seen, cry = heights(nds, *place)
        changes = [d for d in range(1, len(seen)) if seen[d] != seen[d - 1]]
        expected = [FIRST_STEP + STEP_FRAMES * k for k in range(steps)]
        each = all(seen[d] == start + step * (k + 1) for k, d in enumerate(changes))
        check(name, changes == expected and each
              and cry == expected[-1] + END_FRAMES,
              {"first": seen[:1], "changes": changes[:3] + changes[-2:], "count": len(changes), "last": seen[-1:],
               "cry": cry})
    print("all ok" if bad == 0 else f"{bad} failed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
