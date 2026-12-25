"""Command 388 0 at a row of berry patches (docs/design/berries.md, Watering): the player warps from the house state of
script_commands.py to below zone 120's patches 58, 60, 61 and 59 (608 to 611, 828), facing up, with one berry planted in
each and no moisture; the script then runs `388 0; 388 1`, a cry and 2, with keys held as each case says. Printed, with
frames from the 388: each change of the player's tile and facing, of the patches' moistures from west to east, each
form asked for (overlay 5's 0x021DFB54, r1), and the cry, when the script goes on. `place`: instead, for one step right,
the player's drawn place on every frame, in units of a tile. `can`: instead, for three cases, the frames on which the
white pixels left of the player, the can's, change, each shape a number by its first showing. `pictures`: also `picture NAME` and
base64 of the screen's zlib RGB on some frames, to be kept out of the repository. About 1 min.
usage: run.sh berry_watering.py ROM [place | can] [pictures]
"""
import base64
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from berry_plants import FIRST_PATCH, MOISTURE, PATCHES_AT, RECORD, SCREEN, records  # noqa: E402
from field_snow_ice import FACING, FIELD_SYSTEM, MAP_OBJECT, PLAYER, TILE_X, TILE_Z  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

ZONE, ROW_Z, UP, WATER, CRY = 120, 829, 0, 388, 76
WEST_TO_EAST = (0, 2, 3, 1)  # the patches at x 608 to 611, from FIRST_PATCH
FORM_REQUEST, READY, FRAMES = 0x021DFB54, 400, 700
SHOTS = (2, 10, 30, 60, 100, 160)
PLACE = 0x70  # a person's drawn place, 16.16 tiles
CAN_X, CAN_Y, WHITE = (112, 124), (84, 102), 200  # on the screen, left of the player; the least of a white's channels
STEP, STEP_SHOTS = (38, 82), range(40, 84, 4)
# The first tile, and the keys with the frames they are held from the 388 on.
CASES = {
    "no key": (609, []),
    "right for 2": (609, [("", 40), ("right", 2)]),
    "right held": (608, [("", 40), ("right", 200)]),
    "left held": (609, [("", 40), ("left", 200)]),
    "right at 60, then left": (609, [("", 60), ("right", 4), ("", 60), ("left", 4)]),
    "down": (609, [("", 40), ("down", 4)]),
    "up": (609, [("", 40), ("up", 4)]),
    "a and b": (609, [("", 40), ("a", 4), ("", 20), ("b", 4)]),
    "right from the start": (609, [("right", 60)]),
}


def run(nds: Nds, name: str, x: int, plan: list, pictures: bool, place: bool = False,
        can: bool = False) -> None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    nds.write(PATCHES_AT + RECORD * FIRST_PATCH, records([(7, 3, 0)] * 4))
    got, frame, log = {}, [0], []

    def on73(addr, size):
        got["fs"] = nds.u32(nds.register("r0") + FIELD_SYSTEM)
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(190, ZONE, 0, x, ROW_Z, UP, WATER, 0, WATER, 1, CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, WATER): lambda a, n: got.setdefault("at", frame[0]),
             FORM_REQUEST: lambda a, n: log.append((frame[0], "form", nds.register("r1"))),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for at, f in hooks.items():
        nds.hook("exec", at, f)
    nds.hold("a")
    shapes, cans = {}, []
    last, left = None, [k for keys, n in plan for k in [keys] * n]
    for f in range(READY + FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if "at" in got:
            key = left.pop(0) if left else ""
            nds.hold(*([key] if key else []))
        shown = pictures and "at" in got and f - got["at"] in (STEP_SHOTS if place else SHOTS)
        nds.run(1, render=1 if shown or can and "at" in got else 0)
        if "at" not in got:
            continue
        if shown:
            print("picture", f"{name.replace(' ', '-')}-{f - got['at']}",
                  base64.b64encode(zlib.compress(nds.screens()[:SCREEN], 9)).decode(), flush=True)
        if can:
            screen = nds.screens()
            shape = tuple((x, y) for y in range(*CAN_Y) for x in range(*CAN_X)
                          if min(screen[(y * 256 + x) * 3:(y * 256 + x) * 3 + 3]) >= WHITE)
            number = shapes.setdefault(shape, len(shapes))
            if not cans or cans[-1][1] != number:
                cans.append((f - got["at"], number))
        player = nds.u32(nds.u32(got["fs"] + PLAYER) + MAP_OBJECT)
        wet = [nds.read(PATCHES_AT + RECORD * (FIRST_PATCH + p) + MOISTURE, 1)[0] for p in WEST_TO_EAST]
        if place and STEP[0] <= f - got["at"] <= STEP[1]:
            where = [v / 65536 for v in struct.unpack("<3i", nds.read(player + PLACE, 12))]
            print(f"  frame {f - got['at']}: place {where}", flush=True)
        now = (nds.u32(player + TILE_X), nds.u32(player + TILE_Z), nds.u32(player + FACING), wet)
        if now != last:
            log.append((f, *now))
            last = now
        if "cry" in got and f > got["cry"] + 4:
            break
    if can:
        print(f"{name}: the can's shapes", cans, "white pixels", [len(k) for k in shapes], flush=True)
    for at in hooks:
        nds.hook("exec", at, None)
    start = got.get("at", 0)
    print(f"{name}: goes on at {got.get('cry', start) - start}", [(f - start, *row) for f, *row in log if f >= start],
          flush=True)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    if "place" in sys.argv:
        run(nds, "right for 2", *CASES["right for 2"], "pictures" in sys.argv, True)
        return 0
    if "can" in sys.argv:
        for name in ("no key", "right for 2", "right held"):
            run(nds, name, *CASES[name], "pictures" in sys.argv, can=True)
        return 0
    for name, (x, plan) in CASES.items():
        run(nds, name, x, plan, "pictures" in sys.argv and name in ("no key", "right held"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
