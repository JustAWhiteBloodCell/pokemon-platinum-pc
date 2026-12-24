"""The field's light by the time of day (docs/re/field-light.md), beside Route 201: the RTC's reading is held at a
time for some frames, and the row the game uses, by its light's direction, is the first of arealight.narc's member 0 that ends
after it. Then the brightness of white ground seen at each time, 0 to 31 a color.

usage: field_light.py ROM [FOLDER]   FOLDER: a picture of the top screen at each time"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from nds import ROOT, Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from script_clock import DATE  # noqa: E402

LIGHTS, SET, NUMBERS, DIRECTION = 168, 0, 41, slice(5, 8)  # the file, its member; numbers a row, the first light's way
USED = 0x0235E6E8  # the direction in use, three s16: found by its bytes in this state
HOUR, MINUTE, SECOND = 0x10, 0x14, 0x18  # of the RTC's reading
SETTLE = 40  # frames: a row on each two, through at most the day's 15
WHITE = (215, 95)
W, H = 256, 192
TIMES = [(0, 0), (3, 59), (4, 0), (4, 30), (5, 0), (11, 29), (12, 0), (15, 0), (18, 30), (23, 59)]


def main() -> int:
    text = bytes(Narc(Rom(Path(sys.argv[1]).read_bytes()).file(LIGHTS)).member(SET)).decode("ascii").split("EOF")[0]
    numbers = [int(n) for n in text.replace("\n", " ").replace(",", " ").split()]
    rows = [numbers[i:i + NUMBERS] for i in range(0, len(numbers), NUMBERS)]
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(ROOT / ".harness/states/twinleaf-edge.dst"))
    nds.run(2)
    bad = 0
    for hour, minute in TIMES:
        for _ in range(SETTLE):
            for at, value in ((HOUR, hour), (MINUTE, minute), (SECOND, 0)):
                nds.w32(DATE + at, value)
            nds.run(1, render=1)
        now = (hour * 60 + minute) * 30
        want = next(tuple(r[DIRECTION]) for r in rows if now < r[0])
        got = struct.unpack("<3h", nds.read(USED, 6))
        screen = nds.screens()[:W * H * 3]
        at = (WHITE[1] * W + WHITE[0]) * 3
        bad += got != want
        print("ok  " if got == want else "FAIL", f"{hour:02}:{minute:02}", got, "white", [c >> 3 for c in screen[at:at + 3]])
        if len(sys.argv) > 2:
            (Path(sys.argv[2]) / f"{hour:02}{minute:02}.ppm").write_bytes(b"P6\n%d %d\n255\n" % (W, H) + screen)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
