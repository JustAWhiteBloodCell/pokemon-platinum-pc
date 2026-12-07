"""The town map's way in and out and its cursor's cells (town-map.md, Fades), from `grass-jit.dst` with every badge and
Sandgem open, Fly picked as field_party_use.py picks it. A frame number counts the first frame of the A on Fly as 1,
and after it the first frame of the map's A or B. Checked, by the main engine's master brightness (0x0400006C), the top
screen's lit pixels row by row, OAM entry 4 (the cursor) and the first call of the cursor's step routine:
- the party screen darkens to 2, 5, 7, 10, 13 and 16 sixteenths on frames 6, 8, ..., 16; the brightness is back to 0
  on 44 with nothing lit;
- the map shows in a circle about (128, 96): on frames 45, 47 and 49 each row's lit span is 128 - h to 128 + h - 1,
  h the whole part of the root of r squared less the row's distance from 96 squared, r 42, 85 and 127 (row 0 aside);
  from 51 all of it;
- the step routine first runs on frame 72; the cursor's tiles are 0 or 4 (cells 0 and 1), 4 on 80 to 113, 0 on 114;
- B, then A on Twinleaf: the circle at r 128, 85 and 42 on 23, 25 and 27 after the press, black from 29; after B
  the party screen comes back on 56 (any pixel lit) and is whole from 66; after A the field on 105, and the location
  changes 346 frames after the A.
About 4 min. usage: run.sh town_map_ways.py ROM
"""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import field_fly as ff  # noqa: E402
import field_party_use as fp  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

STEP = 0x021D18F8  # town_map_fly.py
W, H = 256, 192


def lit_rows(nds):
    top = nds.screens()[:W * H * 3]
    rows = []
    for y in range(H):
        xs = [x for x in range(W) if top[(y * W + x) * 3] | top[(y * W + x) * 3 + 1] | top[(y * W + x) * 3 + 2]]
        rows.append((xs[0], xs[-1]) if xs else None)
    return rows


def circle(r):
    rows = []
    for y in range(H):
        left = r * r - (y - 96) ** 2
        h = math.isqrt(left) if left > 0 else 0
        rows.append((128 - h, 127 + h) if h else None)
    return rows


def matches(rows, r):
    """The lit spans fit the circle of `r` (row 0 aside, which keeps the frame before's): a span whose ends are both on
    the screen exactly, one that reaches an edge within it, where the map's own dark pixels may sit."""
    want = circle(r)
    exact = 0
    for y in range(1, H):
        if want[y] is None or rows[y] is None:
            if want[y] != rows[y]:
                return False
        elif want[y][0] > 0 and want[y][1] < W - 1:
            exact += 1
            if rows[y] != want[y]:
                return False
        elif rows[y][0] < want[y][0] or rows[y][1] > want[y][1]:
            return False
    return exact > 0


def run(nds, calls, frame, final, results):
    calls.clear()
    frame[0] = 0
    nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
    nds.write(fp.BADGES, b"\xff")
    ff.set_flag(nds, ff.TOWNS + 1, True)
    entry = nds.read(fp.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", entry)
    sections = bt.crypt(list(struct.unpack_from("<64H", entry, 8)), check)
    species = sections[16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("A")]
    nds.write(fp.PARTY, bt.edited(entry, species, (19, 33)))
    for key, wait in fp.MENU:
        nds.press(key)
        nds.run(wait)
    bright, cells, shots = {}, {}, {}

    def go(n, keys=(), shoot=()):
        nds.hold(*keys)
        for _ in range(n):
            frame[0] += 1
            nds.run(1, render=1)
            bright[frame[0]] = nds.u32(0x0400006C) & 0xFFFF
            if frame[0] in shoot:
                shots[frame[0]] = lit_rows(nds)
            if calls:
                cells[frame[0]] = struct.unpack_from("<H", nds.read(0x07000004 + 4 * 8, 2))[0] & 1023
    go(4, ("a",), ())
    go(116, (), (44, 45, 47, 49, 51))
    results.append(("party darkens 2, 5, 7, 10, 13, 16 on 6-16 and stays black to 43",
                    [bright[f] & 31 for f in (5, 6, 8, 10, 12, 14, 16, 43)] == [0, 2, 5, 7, 10, 13, 16, 16]))
    results.append(("black on 44", shots[44][96] is None))
    for f, r in ((45, 42), (47, 85), (49, 127)):
        results.append((f"circle r {r} on {f}", matches(shots[f], r)))
    results.append(("the whole map on 51", shots[51][96] == (0, 255) or shots[51][96][1] - shots[51][96][0] > 250))
    results.append(("the step routine first on 72", calls[0] == 72))
    results.append(("cursor tiles 4 on 80-113, 0 on 79 and 114",
                    cells[79] == 0 and all(cells[f] == 4 for f in range(80, 114)) and cells[114] == 0))
    if final == "b":
        frame[0] = 0
        go(4, ("b",), ())
        go(70, (), (22, 23, 25, 27, 29, 55, 56, 66))
    else:
        nds.hold("down")
        nds.run(3)
        nds.hold()
        nds.run(37)  # the A's frame parity as field_fly.py's: the game reads the keys every other frame
        before = fp.location(nds)
        frame[0] = 0
        go(4, ("a",), ())
        go(120, (), (22, 23, 25, 27, 29, 104, 105))
        moved = None
        while moved is None and frame[0] < 400:
            go(1)
            if fp.location(nds) != before:
                moved = frame[0]
        results.append(("A: the location changes on 346", moved == 346))
    results.append((f"{final.upper()}: whole map on 22", shots[22][96] is not None and shots[22][96][1] - shots[22][96][0] > 250))
    for f, r in ((23, 128), (25, 85), (27, 42)):
        results.append((f"{final.upper()}: circle r {r} on {f}", matches(shots[f], r)))
    results.append((f"{final.upper()}: black on 29", all(row is None for row in shots[29])))
    if final == "b":
        results.append(("B: black on 55, the party lit on 56 and whole on 66",
                        all(row is None for row in shots[55]) and any(shots[56]) and bright[66] == 0))
    else:
        results.append(("A: black on 104, the field lit on 105",
                        all(row is None for row in shots[104]) and any(shots[105])))


def main() -> int:
    results, calls, frame = [], [], [0]
    nds = Nds(sys.argv[1], jit=False)
    nds.hook("exec", STEP, lambda a, s: calls.append(frame[0]))
    run(nds, calls, frame, "b", results)
    run(nds, calls, frame, "a", results)
    for name, ok in results:
        print("ok  " if ok else "FAIL", name)
    return 0 if all(ok for _, ok in results) else 1


if __name__ == "__main__":
    sys.exit(main())
