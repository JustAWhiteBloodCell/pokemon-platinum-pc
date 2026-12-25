"""The prints people leave in sand and snow (docs/design/overworld-view.md, Prints), from the house state of
script_commands.py with a warp, as field_snow_ice.py.
`fade`: a step right on zone 250's sand, whose ground is one colour: the least blue of the print's pixels at each change,
by the frame since the press. The step's own first frame is seen 4 frames after the press. The print is whole up to
frame 40, then lighter and lighter, and gone at 70.
`looks`: the same walk with bits 6-9 of the player's look's word (overlay 5's table at 0x021FC194) as they are, 0 and 2:
the pixels of prints left on the way: some, none, and more, for a bicycle's track covers the tile.
`pictures`: two steps right and two down on sand, light snow (0xA8, 0xA9) and deep snow, and by bicycle on sand, as
`picture NAME-FRAME` and base64 of the top screen's zlib RGB, each second frame, to be kept out of the repository.
`others`: the same pictures, each fourth frame, of someone who walks by themselves on sand, deep and light snow.
`dust`: the same, each frame, of a jump down a ledge on Route 201, onto open ground and into tall grass; and the frame
the game starts the dust (0x021F3638) and where (0x021DF84C): the landing tile's south edge, as the jump ends.
`water`: a step right on puddles (0x16, 0x1D) and mud (0xA4): the frames and tiles x of the calls that start a ring
(0x021F2AE4, 0x021F2C38), one on the tile left as the step starts, one on the tile reached as it ends; and three steps
from a beach into shallow water: one call that starts a splash (0x021F331C), in the first step onto it. Pictures too.
usage: run.sh character_prints.py ROM fade|looks|pictures|others|dust|water...   About 2 min each.
"""
import base64
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import encounter_roamer as er  # noqa: E402
import field_snow_ice as fs  # noqa: E402
import script_surf_encounters as surf  # noqa: E402
from battle_wild import FIELD  # noqa: E402
from nds import Nds  # noqa: E402

LOOKS, ROW, END, PRINT_BITS, PRINT_SHIFT = 0x021FC194, 8, 0xFFFF, 0xF << 6, 6
SAND = (250, 43, 35)
WIDE, SCREEN = 256, 256 * 192 * 3
WALK, STEP, SETTLED = 90, 16, 12
LIGHTER, GONE = 40, 70  # the frames since the press at which a print starts to fade and is gone
MIDDLE, TOP, BOTTOM = 112, 60, 125  # left of the player's sprite, and the rows the prints lie on
OTHERS = {"beach": (418, 188, 858), "deep snow": (383, 347, 396), "light snow": (165, 361, 219)}
LEDGES = {"ground": (342, 105, 848), "grass": (342, 118, 849)}
DUST, PLACE, UNIT, TILE = 0x021F3638, 0x021DF84C, 0x1000, 16  # as character_grass.py has PLACE
RINGS = {"puddle 0x16": (0x021F2AE4, 261, 17, 12), "puddle 0x1D": (0x021F2AE4, 313, 10, 8), "mud": (0x021F2C38, 371, 544, 855)}
SHORE, SPLASH, SHORE_TILES = (373, 683, 856), 0x021F331C, 2  # the third tile of the walk is the first of 0x17
CASES = {"sand": (*SAND, False), "a9": (411, 118, 888, False), "a8": (165, 352, 209, False), "deep": (340, 308, 234, False),
         "bike": (*SAND, True)}


def top_screen(nds: Nds) -> bytes:
    return nds.screens()[:SCREEN]


def show(nds: Nds, name: str) -> None:
    print("picture", name, base64.b64encode(zlib.compress(top_screen(nds), 9)).decode(), flush=True)


def prints(rgb: bytes) -> list[tuple[int, int, int]]:
    """The colours of the prints' pixels left of the player: sand's are browner than the white ground and gray shadows."""
    out = []
    for y in range(TOP, BOTTOM):
        row = rgb[y * WIDE * 3:(y * WIDE + MIDDLE) * 3]
        out += [c for c in zip(row[::3], row[1::3], row[2::3]) if c[0] > c[2] and min(c) > 160]
    return out


def walk(nds: Nds, steps: int) -> list[list[tuple[int, int, int]]]:
    """The prints' pixels by frame, `steps` to the right from the sand's tile."""
    out = []
    for frame in range(WALK):
        nds.hold(*(("right",) if frame < steps * STEP - STEP // 2 else ()))
        nds.run(1, render=1)
        out.append(prints(top_screen(nds)) if frame >= SETTLED else [])
    return out


def fade(nds: Nds) -> int:
    fs.start(nds, *SAND)
    rows, last = [], None
    for frame, seen in enumerate(walk(nds, 1)):
        darkest = min((c[2] for c in seen), default=None)  # the blue, which the ground has most of
        if darkest != last:
            rows.append((frame, darkest))
            last = darkest
    lighter, gone = rows[1][0], rows[-1][0]
    ok = (lighter, gone) == (LIGHTER, GONE) and rows[-1][1] is None
    print("ok  " if ok else "FAIL", "by frame, the least blue:", rows, flush=True)
    return not ok


def looks(nds: Nds) -> int:
    counts = {}
    for name, kind in (("as it is", None), ("nothing", 0), ("a bicycle's", 2)):
        fs.start(nds, *SAND)
        look, word = nds.u32(LOOKS), nds.u32(LOOKS + 4)
        if look != 0:
            print("FAIL the table does not start with look 0:", hex(look), flush=True)
            return 1
        if kind is not None:
            nds.w32(LOOKS + 4, word & ~PRINT_BITS | kind << PRINT_SHIFT)
        counts[name] = max(len(seen) for seen in walk(nds, 2))
        nds.w32(LOOKS + 4, word)
        print(f"look 0, word {word:#x}, prints {name}: at most {counts[name]} pixels", flush=True)
    ok = counts["nothing"] == 0 < counts["as it is"] < counts["a bicycle's"]
    print("ok  " if ok else "FAIL", "the bits give the prints", flush=True)
    return not ok


def pictures(nds: Nds) -> int:
    for name, (zone, x, z, bike) in CASES.items():
        fs.start(nds, zone, x, z, bike=bike)
        for frame in range(WALK):
            half = 10 if bike else 28
            nds.hold(*(("right",) if frame < half else ("down",) if frame < 2 * half else ()))
            nds.run(1, render=1)
            if frame % 2 == 0:
                show(nds, f"{name}-{frame}")
    return 0


def others(nds: Nds) -> int:
    for name, (zone, x, z) in OTHERS.items():
        fs.start(nds, zone, x, z)
        for frame in range(400):
            nds.run(1, render=1)
            if frame % 4 == 0:
                show(nds, f"{name.replace(' ', '-')}-{frame}")
    return 0


def dust(nds: Nds) -> int:
    failed = 0
    for name, (zone, x, z) in LEDGES.items():
        player, starts, now, lands = fs.start(nds, zone, x, z), [], [0], None

        def place(addr, size):
            at = struct.unpack("<3i", nds.read(nds.register("r2"), 12))
            if starts and starts[-1][1] is None:
                starts[-1] = (starts[-1][0], (at[0] // UNIT, at[2] // UNIT))

        nds.hook("exec", DUST, lambda a, n: starts.append((now[0], None)))
        nds.hook("exec", PLACE, place)
        tile = nds.u32(player + fs.TILE_Z)
        for now[0] in range(110):
            nds.hold(*(("down",) if now[0] < 45 else ()))
            nds.run(1, render=1)
            if nds.u32(player + fs.TILE_Z) != tile:
                tile, lands = nds.u32(player + fs.TILE_Z), now[0]
            show(nds, f"dust-{name}-{now[0]}")
        nds.hook("exec", DUST, None)
        nds.hook("exec", PLACE, None)
        ok = starts == [(lands, (x * TILE + TILE // 2, (tile + 1) * TILE))]
        failed += not ok
        print("ok  " if ok else "FAIL", f"dust on {name}: {starts}, on tile {x}, {tile} at {lands}", flush=True)
    return failed


def started(nds: Nds, name: str, addr: int, zone: int, x: int, z: int, steps: int) -> tuple[list, list]:
    """The player's calls of `addr` as (frame, tile x given), and the (frame, tile x) of each step's end."""
    player, calls, ends, now = [0], [], [], [0]
    player[0] = fs.start(nds, zone, x, z)
    nds.hook("exec", addr, lambda a, n: calls.append((now[0], nds.register("r1"))) if nds.register("r0") == player[0] else None)
    tile = x
    for now[0] in range(steps * STEP + 40):
        nds.hold(*(("right",) if now[0] < steps * STEP - STEP // 2 else ()))
        nds.run(1, render=1)
        if nds.u32(player[0] + fs.TILE_X) != tile:
            tile = nds.u32(player[0] + fs.TILE_X)
            ends.append((now[0], tile))
        show(nds, f"{name.replace(' ', '-')}-{now[0]}")
    nds.hook("exec", addr, None)
    return calls, ends


def water(nds: Nds) -> int:
    failed = 0
    for name, (addr, zone, x, z) in RINGS.items():
        calls, ends = started(nds, name, addr, zone, x, z, 1)
        ok = calls == [(1, x), *ends]
        failed += not ok
        print("ok  " if ok else "FAIL", f"rings on {name}: {calls}, the step ends at {ends}", flush=True)
    calls, ends = started(nds, "shore", SPLASH, *SHORE, 3)
    ok = len(calls) == 1 and ends[0][0] < calls[0][0] <= ends[0][0] + SHORE_TILES
    failed += not ok
    print("ok  " if ok else "FAIL", f"splashes: {calls}, the steps end at {ends}", flush=True)
    return failed


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    quiet = er.meet_seed([(60 * 656, 0x10000)])
    nds.hook("exec", surf.CHECK, lambda a, n: nds.w32(FIELD, quiet))
    failed = sum({"fade": fade, "looks": looks, "pictures": pictures, "others": others, "dust": dust, "water": water}[part](nds) for part in sys.argv[2:])
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
