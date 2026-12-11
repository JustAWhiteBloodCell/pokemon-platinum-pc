"""Commands 360-364, a door a script opens and closes (script-commands/300-399.md, Commands 360-364), from the house
state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `190 411 0 105 876 1` (a warp to
Twinleaf Town, below the house's door), `400 50` (so the screen is shown), `360 3 27 9 11 77` (the house's door,
tag 77), the case's commands and a cry. Both screens are compared with the same script without the case's commands
at the frames in SHOTS, and the sound routine (0x02005748) is hooked. Checked, each from a fresh load:
- 363 77: the door's box (118, 66)-(138, 79) changes from one frame after 363 on and stays changed; sound 1541
  starts in 363's frame; the cry comes in 363's frame;
- 363 77, 361 77: the cry comes 13 frames after 361;
- 363 77, 361 77, 364 77, 361 77, 362 77: sound 1543 in 364's frame, 362 starts 14 frames after the second 361
  (O75), the cry comes in 362's frame, and the door is as it was 30 frames on (6 frames on it still differs);
- 364 77 alone: the box changes and is as it was again 30 frames on.
About 2 min. usage: run.sh script_door.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PLAY = 0x02005748
LEAD = words(190, 411, 0, 105, 876, 1, 400, 50, 360, 3, 27, 9, 11) + bytes([77])
DOOR = (118, 66, 138, 79)
SHOTS = (185, 190, 200, 215, 240, 280, 330)


def door(command: int) -> bytes:
    return words(command) + bytes([77])


def run(nds: Nds, patch: bytes) -> tuple[list, dict]:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    log, frame, shots = [], [0], {}
    hooks = {sc.handler(nds, 73): lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2,
                                                        LEAD + patch + words(76, 25, 0, 2)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0])),
             PLAY: lambda a, n: log.append(("sound", frame[0], nds.register("r0")))}
    for c in (360, 361, 362, 363, 364):
        hooks[sc.handler(nds, c)] = (lambda c: lambda a, n: log.append((c, frame[0])))(c)
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(max(SHOTS) + 1):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1, render=2 if f in SHOTS else 0)
        if f in SHOTS:
            shots[f] = nds.screens()
    for a in hooks:
        nds.hook("exec", a, None)
    return log, shots


def box(a: bytes, b: bytes):
    xs, ys = [], []
    for i in range(0, len(a), 3):
        if a[i:i + 3] != b[i:i + 3]:
            xs.append(i // 3 % 256)
            ys.append(i // 3 // 256)
    return (min(xs), min(ys), max(xs), max(ys)) if xs else None


def at(log, what, nth=0):
    found = [e[1] for e in log if e[0] == what]
    return found[nth] if len(found) > nth else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    _, plain = run(nds, b"")

    def boxes(shots):
        return [box(plain[f], shots[f]) for f in SHOTS]

    def sounds(log):
        return [(e[1], e[2]) for e in log if e[0] == "sound" and e[1] >= at(log, 360)]

    log, shots = run(nds, door(363))
    got = boxes(shots)
    check("363 opens the door and it stays open", got[0] is None and all(b == DOOR for b in got[1:]), got)
    check("363's sound and no wait", sounds(log) == [(at(log, 363), 1541)] and at(log, "cry") == at(log, 363),
          (sounds(log), log))
    log, _ = run(nds, door(363) + door(361))
    check("361 waits 13 frames for the opening", at(log, "cry") - at(log, 361) == 13, log)
    log, shots = run(nds, door(363) + door(361) + door(364) + door(361) + door(362))
    got = boxes(shots)
    check("364's sound, 361 waits 14 frames, 362 does not wait",
          sounds(log) == [(at(log, 363), 1541), (at(log, 364), 1543)] and at(log, 362) - at(log, 361, 1) == 14
          and at(log, "cry") == at(log, 362), (sounds(log), log))
    check("the door is shut 30 frames after 362", all(b is None for b, f in zip(got, SHOTS) if f >= at(log, 362) + 30), got)
    log, shots = run(nds, door(364))
    got = boxes(shots)
    check("364 alone moves the door and leaves it shut", any(got) and got[-1] is None, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
