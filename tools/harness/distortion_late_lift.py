"""Zone 580's lift down is drawn only once flag 0x977 is on (distortion-world.md, 580's lift down). From the test-bed
script, warps (190) to 579, which loads overlay 9, then to 580 at (85, 85), a tile above the lift's. Checked, by the
pixels of the platform's floor below the player:
- flag clear: nothing of it is there, and no sound 0x5CC;
- the flag set by hand there: sound 0x5CC once, within two frames; the platform comes in over 120 to 132 frames;
- the flag set before the zone: the platform is whole at once, without the sound;
- flag clear, a step down onto the lift: it rides, and nothing is drawn.
About 2 min. usage: run.sh tools/harness/distortion_late_lift.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import distortion_floors as df  # noqa: E402
import field_fill as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

ZONE, ABOVE, FACING_DOWN, STORY = 580, (85, 85), 1, 6
FLAG, SOUND, HEIGHT = 0x977, 0x5CC, 0x74
WIDTH, SPOT = 256, (100, 100)  # a pixel of the platform's floor, well left of the player
SETTLE, STEP, LAST = 100, 6, 180
COMES = (120, 132)
RED_OVER_BLUE = 0  # the floor is red, the backdrop behind it blue


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    heard, frame, failed = [], [0], 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print("\nok  " if ok else "\nFAIL", name + ":", got, flush=True)

    def pixel():
        nds.run(6, render=6)  # the first picture rendered after a pause is an old one
        at = (SPOT[1] * WIDTH + SPOT[0]) * 3
        return tuple(nds.screens()[at:at + 3])

    def sounds():
        return [f for f, n in heard if n == SOUND]

    def floor(p):
        return p[0] - p[2] > RED_OVER_BLUE

    def enter():
        df.enter(nds, ZONE, *ABOVE, FACING_DOWN, STORY)
        nds.run(SETTLE)

    nds.hook("exec", ff.SOUND, lambda a, n: heard.append((frame[0], nds.register("r0"))))
    enter()
    before = pixel()
    check("flag clear: no platform, no sound", not floor(before) and not sounds(), (before, sounds()))
    heard.clear()
    sc.set_flag(FLAG)(nds)
    seen = []
    for frame[0] in range(1, LAST + 1):
        if frame[0] % STEP == 0:
            nds.run(1, render=1)
            at = (SPOT[1] * WIDTH + SPOT[0]) * 3
            seen.append((frame[0], tuple(nds.screens()[at:at + 3])))
        else:
            nds.run(1)
    whole = seen[-1][1]
    done = next(f for f, p in seen if p == whole)
    check("the flag set: the sound once, within two frames", sounds() in ([1], [2]), sounds())
    check("the platform comes in", floor(whole) and COMES[0] <= done <= COMES[1], (done, whole))

    heard.clear()
    press = nds.press

    def flagged(*keys, **more):
        sc.set_flag(FLAG)(nds)
        return press(*keys, **more)

    nds.press = flagged
    enter()
    nds.press = press
    check("the flag set before: whole at once, no sound", pixel() == whole and not sounds(), (pixel(), sounds()))

    enter()
    high = nds.u32(sc.PLAYER_RECORD + HEIGHT)
    nds.hold("down")
    nds.run(20)
    nds.hold()
    nds.run(60)
    low, during = nds.u32(sc.PLAYER_RECORD + HEIGHT), pixel()
    check("flag clear: it rides, nothing drawn", low < high and not floor(during), (high, low, during))
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
