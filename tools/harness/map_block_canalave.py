"""The Canalave Gym's map block, kind 3 (map-blocks.md, Kind 3), from the house state of script_commands.py: as the
test-bed script's 73 starts, the script after it is rewritten to a warp (190) into the gym, zone 35, at (11, 14)
facing up. The zone's command file runs 371 on entry. Checked, from one load:
- the block (save section 10 + 0x700) holds kind 3 and the ROM table's bits (0xAD0DC0);
- the kind's work (the field system + 4, then + 0x24) starts with the field system, and lift i's (x, height, z) at
  + 0x40 + 3i is overlay 8's record i's end for bit i (0x0224CB68, 16 bytes a record);
- up onto (11, 13), lift 1: the bit flips as the step ends, the player's height rises 0.5 tile every other frame to
  10 tiles (20 rises), and the tile's x and z stay;
- on floor 1, a step onto a tile the floor's grid frees (overlay 8, 0x0224D035 + 0x400 a floor) is taken, and the
  next onto one it blocks is refused, though floor 0's grid frees it.
- lift 10, a slider standing at (18, 10, 22) (its bit set), stepped onto from (19, 22) at height 10 (written for the
  test) going left: the player's x goes down a tile every 4 frames to 11, facing left.
Logged: the frames of the rise, and the frames x changes on the slide.
About 1 min. usage: run.sh map_block_canalave.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "re"))
import script_commands as sc  # noqa: E402
from ndsfs import Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GYM, START, FACING_UP, WARP, END = 35, (11, 14), 0, 190, 2
SAVE = 0x0227E1B0 - 0x14
FIELD_SYSTEM = 0x80  # the script context's field system
KIND_WORK, KIND = (4, 0x24), 3
LIFTS, LIFT_RECORD, LIFT_COUNT, TRIPLES = 0x0224CB68, 16, 24, 0x40
GRIDS, GRID_BYTES, SIDE, FLOOR_TILES = 0x0224D035, 0x400, 32, 10
OVERLAY = 8
TILE_X, TILE_Z, HEIGHT, ONE = 0x64, 0x6C, 0x74, 0x10000
BITS = 0xAD0DC0
LIFT, TOP = 1, 10
SLIDE_FROM, SLIDE_TO, SLIDE_EVERY, FACING_LEFT, FACING, Y_WORD = (19, 22), 11, 4, 2, 0x24, 0x68


def block(nds: Nds) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 10) + 0x700


def height(nds: Nds) -> float:
    return struct.unpack("<i", nds.read(sc.PLAYER_RECORD + HEIGHT, 4))[0] / ONE


def tile(nds: Nds) -> tuple[int, int]:
    return nds.u32(sc.PLAYER_RECORD + TILE_X), nds.u32(sc.PLAYER_RECORD + TILE_Z)


def enter(nds: Nds, at: tuple[int, int], facing: int, zone: int = GYM, before=lambda nds: None) -> int:
    """A fresh load, `before` run on it, warped into the zone at `at`; the field system's address."""
    nds.load(str(sc.HOUSE))
    before(nds)
    sc.keys(nds, sc.TO_HER)
    field = []

    def on73(addr, n):
        if not field:
            field.append(nds.u32(nds.register("r0") + FIELD_SYSTEM))
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, zone, 0, *at, facing) + words(END))

    hook = sc.handler(nds, 73)
    nds.hook("exec", hook, on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(300)
    nds.hook("exec", hook, None)
    return field[0]


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    overlay = rom.overlays[OVERLAY]
    code = rom.file(overlay.file_id)
    records = [code[LIFTS - overlay.ram + LIFT_RECORD * i:][:LIFT_RECORD] for i in range(LIFT_COUNT)]
    grids = code[GRIDS - overlay.ram:][:4 * GRID_BYTES]
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    field = enter(nds, START, FACING_UP)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    b = block(nds)
    kind, bits = nds.u32(b), nds.u32(b + 4)
    check("the block holds kind 3 and the table's bits", (kind, bits) == (KIND, BITS), (kind, hex(bits)))
    work = nds.u32(nds.u32(field + KIND_WORK[0]) + KIND_WORK[1])
    triples = [tuple(nds.read(work + TRIPLES + 3 * i, 3)) for i in range(LIFT_COUNT)]
    want = [tuple(r[7:10] if bits >> i & 1 else r[4:7]) for i, r in enumerate(records)]
    check("the work starts with the field system", nds.u32(work) == field, hex(nds.u32(work)))
    check("lift i's triple is its record's end for bit i", triples == want,
          [i for i in range(LIFT_COUNT) if triples[i] != want[i]])
    check("the player stands at the start, height 0", (tile(nds), height(nds)) == (START, 0), (tile(nds), height(nds)))

    nds.hold("up")
    heights, flipped, began = [], None, None
    for f in range(120):
        nds.run(1)
        if f == 8:
            nds.hold()
        if flipped is None and nds.u32(b + 4) != bits:
            flipped = f
        h = height(nds)
        if h and began is None:
            began = f
        heights.append(h)
        if h == TOP and f > (began or 0) + 4:
            break
    top = heights.index(TOP) if TOP in heights else None
    rises = [round(b - a, 4) for a, b in zip(heights[began - 1:top], heights[began:top + 1])] if began and top else []
    check("lift 1's bit flips", flipped is not None and nds.u32(b + 4) == bits ^ 1 << LIFT,
          (flipped, hex(nds.u32(b + 4))))
    steps = [h for h in rises if h]
    check("the height rises 0.5 a tile every other frame to 10", top is not None and set(steps) == {0.5}
          and len(steps) == 20 and rises[1::2] == [0] * len(rises[1::2]), (began, top, len(rises)))
    check("x and z stay on the lift", tile(nds) == (START[0], START[1] - 1), tile(nds))
    print(f"the step began at frame 0; the bit flipped at {flipped}; the rise ran {began}-{top}")

    # Floor 1's grid: left of the lift (10, 13) is free, and (9, 13) beyond it blocked, though floor 0's grid frees it.
    floor = grids[GRID_BYTES:2 * GRID_BYTES]
    for x, z in ((10, 13), (9, 13)):
        free = floor[z * SIDE + x] == 0
        before = tile(nds)
        nds.hold("left")
        nds.run(20)
        nds.hold()
        nds.run(20)
        check(f"a step onto ({x}, {z}), which floor 1's grid {'frees' if free else 'blocks'}, is "
              f"{'taken' if free else 'refused'}", (tile(nds) == (x, z)) == free and height(nds) == TOP,
              (before, tile(nds), height(nds)))

    # Lift 10 slides along x; its bit is set, so it stands at (18, 10, 22). From (19, 22) at height 10 (written for
    # the test), a step left onto it: x goes a tile every 4 frames, 18 to 11, facing left.
    enter(nds, SLIDE_FROM, FACING_LEFT)
    nds.w32(sc.PLAYER_RECORD + HEIGHT, TOP * ONE)
    nds.w32(sc.PLAYER_RECORD + Y_WORD, 2 * TOP)
    nds.run(4)
    nds.hold("left")
    xs = []
    for f in range(80):
        nds.run(1)
        if f == 6:
            nds.hold()
        xs.append(tile(nds)[0])
    arrived = xs.index(SLIDE_FROM[0] - 1)
    changes = [f for f in range(1, len(xs)) if xs[f] != xs[f - 1]]
    gaps = [b - a for a, b in zip(changes[1:], changes[2:])]
    check("lift 10 slides x 18 to 11, a tile every 4 frames, facing left",
          xs[-1] == SLIDE_TO and set(gaps) == {SLIDE_EVERY} and nds.u32(sc.PLAYER_RECORD + FACING) == FACING_LEFT,
          (arrived, changes, xs[-1]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
