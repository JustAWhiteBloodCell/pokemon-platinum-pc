"""How long the field's moving textures keep each picture (docs/re/moving-textures.md): beside the sea of zone 172 and a
wall of zone 263, the frames where a part of the picture changes. A time t in the table is t + 1 passes of 2 frames.

usage: moving_textures.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WARP, END = 190, 2
LOAD, FRAMES = 400, 150
W = 256
PASS = 2
# (zone, tile, the part of the top screen looked at: left, top, right, bottom; the times of its texture's row)
CASES = [
    (172, (848, 599), (0, 130, 256, 158), {9}),  # "sea"
    (263, (20, 28), (0, 48, 48, 128), {4, 20}),  # "dun16_wall.1"
]


def gaps(nds: Nds, zone: int, tile: tuple, part: tuple) -> list[int]:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(addr, n):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, zone, 0, *tile, 0) + words(END))

    hook = sc.handler(nds, 73)
    nds.hook("exec", hook, on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(LOAD)
    nds.hook("exec", hook, None)
    left, top, right, bottom = part
    nds.run(2, render=2)
    last, changes = None, []
    for f in range(FRAMES):
        nds.run(1, render=1)
        screen = nds.screens()
        now = b"".join(screen[(y * W + left) * 3:(y * W + right) * 3] for y in range(top, bottom))
        if last is not None and now != last:
            changes.append(f)
        last = now
    return [b - a for a, b in zip(changes, changes[1:])]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for zone, tile, part, times in CASES:
        got = gaps(nds, zone, tile, part)
        ok = set(got) == {(t + 1) * PASS for t in times}
        failed += not ok
        print("ok  " if ok else "FAIL", f"zone {zone}: frames between changes", got, flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
