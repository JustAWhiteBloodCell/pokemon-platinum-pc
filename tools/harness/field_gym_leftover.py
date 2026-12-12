"""Hearthome's zones 93 and 95 and command 370 (script-commands/300-399.md, Command 369; O110), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `190 zone 0 x z
facing` and a cry, a warp. Checked, each from a fresh load:
- warped to (9, 14) of zone 93 or 95 and walking up onto (9, 13), the trigger there (file 99's or 100's entry 1,
  while variable 0x4000 is 0) runs 370, and in the 1,000 frames after the step no command 2 ends a script; the
  player's height (+0x74) has gone far below the floor (0xE3A04000 by then: sinking, in the dark);
- warped to (3, 16) of zone 91 (Hearthome's Gym) facing down, a walk down crosses (3, 17), the one warp of the ROM
  into zones 93 and 95-100 (zone 91's warp 0), and ends at (3, 18) without warping (a shorter press stops on
  (3, 17) itself, also without warping).
About 1 min. usage: run.sh field_gym_leftover.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

UP, DOWN = 0, 1
FLOOR_FAR_BELOW = 0x80000000  # a negative height
SETTLE, WATCH = 90, 1000


def arrive(nds: Nds, zone: int, x: int, z: int, facing: int) -> bool:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    cried = []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, x, z, facing) + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: cried.append(True)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(600):
        if f == 4:
            nds.hold()
        nds.run(1)
        if cried:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    nds.run(SETTLE)
    return bool(cried)


def walk(nds: Nds, key: str, frames: int, watched=(), press=10) -> list:
    log = []
    hooks = {sc.handler(nds, c): (lambda c: lambda a, n: log.append(c))(c) for c in watched}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold(key)
    nds.run(press)
    nds.hold()
    nds.run(frames)
    for a in hooks:
        nds.hook("exec", a, None)
    return log


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    p = sc.PLAYER_RECORD
    for zone in (93, 95):
        arrived = arrive(nds, zone, 9, 14, UP)
        log = walk(nds, "up", WATCH, (370, 2))
        got = (log, nds.u32(p + 0x64), nds.u32(p + 0x6C), hex(nds.u32(p + 0x74)))
        check(f"zone {zone}: the trigger runs 370, which does not end, the player sinking",
              arrived and log == [370] and got[1:3] == (9, 13) and nds.u32(p + 0x74) & FLOOR_FAR_BELOW, got)
    arrived = arrive(nds, 91, 3, 16, DOWN)
    walk(nds, "down", 200, press=20)
    got = (nds.u32(p + 0x64), nds.u32(p + 0x6C))
    check("zone 91: a walk down crosses (3, 17) without warping", arrived and got == (3, 18), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
