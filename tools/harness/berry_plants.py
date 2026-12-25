"""How a berry patch is drawn (docs/design/berries.md, Sprites): the player warps from the house state of
script_commands.py into zone 120, whose patches 58, 60, 61 and 59 lie side by side at (608 to 611, 828), with their berry and
stage written into the records first. Each run prints when the picture over each patch changes, a letter for each
picture, every second frame of 160, and `picture NAME` with base64 of the screen's zlib RGB at two frames, to compare
with ours. Runs: the four stages with a plant of one berry; four berries with ripe plants; stages 0 and 1, dry, wet and
with mulch. About 40 s.
usage: run.sh berry_plants.py ROM
"""
import base64
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_snow_ice as fs  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

PATCHES_AT, RECORD = 0x0227E1B0 + 0x20C4, 14
MOISTURE, MULCH, HOUR = 10, 12, 60
ZONE, FIRST_PATCH, PLAYER_AT = 120, 58, (609, 830)
EAST = (0, 3, 1, 2)  # each patch's tile, from the first's
# The player's tile is drawn round (128, 90); a tile is 16 wide. A plant is up to 32 high.
LEFT, TOP, WIDE, HIGH, SCREEN = 104, 34, 16, 34, 256 * 192 * 3
RUNS = {"stages": [(7, 2), (7, 3), (7, 4), (7, 5)], "berries": [(1, 5), (22, 4), (43, 5), (64, 5)],
        "soil": [(0, 0), (7, 1, 0), (7, 1, 1), (7, 1, 50)], "wetter": [(7, 1, 25), (7, 1, 51), (7, 1, 75), (7, 1, 100)],
        "mulch": [(0, 0, 0, 1), (0, 0, 0, 4), (7, 1, 100, 2), (7, 3, 100, 3)], "dry": [(7, 2, 0), (7, 3, 0), (7, 4, 0), (7, 5, 0)]}


def records(plants: list) -> bytes:
    out = b""
    for berry, stage, *rest in plants:
        r = bytearray(RECORD)
        r[0], r[1] = berry, stage
        r[2:4] = (HOUR * 5).to_bytes(2, "little")
        r[MOISTURE], r[MULCH] = [*rest, 100 if stage else 0, 0][0], ([*rest, 0, 0][1] if len(rest) > 1 else 0)
        out += r
    return out


def run(nds: Nds, name: str, plants: list) -> None:
    keys = sc.keys

    def planted(n, where):
        keys(n, where)
        n.write(PATCHES_AT + RECORD * FIRST_PATCH, records(plants))

    sc.keys = planted
    try:
        obj = fs.start(nds, ZONE, *PLAYER_AT)
    finally:
        sc.keys = keys
    nds.run(200, render=4)
    print(name, "player at", nds.u32(obj + fs.TILE_X), nds.u32(obj + fs.TILE_Z), "records",
          nds.read(PATCHES_AT + RECORD * FIRST_PATCH, RECORD * 4).hex(" ", RECORD), flush=True)
    seen: list[dict] = [{} for _ in plants]
    rows = ["" for _ in plants]
    for f in range(80):
        nds.run(2, render=1)
        rgb = nds.screens()[:SCREEN]
        for p in range(len(plants)):
            x = LEFT + WIDE * EAST[p]
            box = b"".join(rgb[(y * 256 + x) * 3:(y * 256 + x + WIDE) * 3] for y in range(TOP, TOP + HIGH))
            rows[p] += seen[p].setdefault(box, chr(ord("a") + min(len(seen[p]), 25)))
        if f in (0, 40):
            print("picture", f"{name}-{f}", base64.b64encode(zlib.compress(rgb, 9)).decode(), flush=True)
    for plant, row in zip(plants, rows):
        print(" ", plant, row, flush=True)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    try:
        for name, plants in RUNS.items():
            run(nds, name, plants)
    finally:
        nds.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
