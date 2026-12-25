"""The light on people by the time of day (docs/re/field-light.md): the player on Route 201's grass (grass-jit.dst) with
the RTC's reading held at a time. Prints the clock the state itself has, then at each time the colors, 0 to 31, that the
player's place on the top screen holds most.
usage: run.sh field_light_people.py ROM [STATE] [pictures]   STATE: another state's name, as sandgem-out for a town
with two more people. pictures: `picture HOURMINUTE` and base64 of the screen's zlib RGB,
to be kept out of the repository"""
import base64
import sys
import zlib
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from field_light import HOUR, MINUTE, SECOND, SETTLE  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_clock import DATE  # noqa: E402

STATES, STATE = ROOT / ".harness/states", "grass-jit"
PLAYER = (118, 138, 72, 100)  # his place on the screen: x from and to, y from and to
SKY = (0, 4, 8, 12, 17, 18, 19, 21)
W, H, MOST = 256, 192, 10


def colors(screen: bytes) -> list:
    left, right, top, bottom = PLAYER
    seen = Counter(tuple(c >> 3 for c in screen[(y * W + x) * 3:(y * W + x) * 3 + 3])
                   for y in range(top, bottom) for x in range(left, right))
    return seen.most_common(MOST)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    more = [a for a in sys.argv[2:] if a != "pictures"]
    nds.load(str(STATES / f"{more[0] if more else STATE}.dst"))
    nds.run(4, render=4)
    print("the state's clock", [nds.u32(DATE + at) for at in (HOUR, MINUTE, SECOND)], colors(nds.screens()), flush=True)
    for hour in SKY:
        for _ in range(SETTLE):
            for at, value in ((HOUR, hour), (MINUTE, 0), (SECOND, 0)):
                nds.w32(DATE + at, value)
            nds.run(1, render=1)
        screen = nds.screens()[:W * H * 3]
        print(f"{hour:02}:00", colors(screen), flush=True)
        if "pictures" in sys.argv:
            print("picture", f"{hour:02}00", base64.b64encode(zlib.compress(screen, 9)).decode(), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
