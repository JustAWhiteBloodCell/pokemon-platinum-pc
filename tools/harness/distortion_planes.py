"""A plane change, the walk on a region's planes and the hop on 0x5A-0x5D (distortion-world.md, Plane transitions, The
hop on 0x5A-0x5D), from the test-bed script: warps (190) to 579, which loads overlay 9, then to 575 at (31, 23), the
foot of a wall. Checked, by the player's record:
- left there: the player is on the wall at (30, 226, 22) after 32 frames, by even parts each second frame, with sound
  0x647 at the end, and plane 3 (bit 7 + n of the first word of the player's structure is plane n);
- up the wall and along it to (30, 233, 15): a tile every 16 frames of a held key;
- down there: onto the floor above, (31, 233, 15) in plane 2, after 32 frames;
- moved in memory to (50, 233, 40), which only moving platforms reach, then down: over the 0x5B tiles onto
  (50, 233, 43) in 48 frames, an even part each second frame, and up over the 0x5A tiles back to 40, each with sound
  0x647 as it lands and no other, and drawn raised by RAISED's pixels, two frames each.
Then 577 at (105, 161, 56), the foot of its other wall: right there, onto plane 4 at (106, 161, 55); up and right along
it, up onto the ceiling, plane 5, at (106, 170, 61), and up and left there: a tile every 16 frames too.
Then 573 at its grid's (19, 39), (40, 49) of the shared space: down there, over the normal map's 0x5B tiles, the same.
About 5 min. usage: run.sh tools/harness/distortion_planes.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import distortion_floors as df  # noqa: E402
import field_fill as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

ZONE, FOOT, FACING_LEFT, STORY = 575, (31, 23), 2, 0
WALL, TOP, FLOOR, BEFORE, AFTER = (30, 226, 22), (30, 233, 15), (31, 233, 15), (50, 233, 40), (50, 233, 43)
# Zone 577's: the warp in, the wall's first tile, its tiles to walk by key, the ceiling's first tile and its tiles.
OTHER, OTHER_WALL, CEILING = (577, 105, 56, 3, 0), (106, 161, 55), (106, 170, 61)
OTHER_WALKS = [("up", 2, (0, 1, 0)), ("right", 3, (0, 0, 1)), ("up", 3, (0, 1, 0)), ("right", 3, (0, 0, 1)),
               ("up", 3, (0, 1, 0))]
CEILING_WALKS = [("up", 3, (0, 0, 1)), ("left", 2, (-1, 0, 0))]
NORMAL = (573, 40, 49, 1, 5)  # the zone, the tile, facing down, and 0x4055 past its scenes
OLD, NOW, DRAWN = 0x58, 0x64, 0x70  # the tile left, the tile and the place drawn, x, y and z each
HALVES, UNIT = 2, 16 << 12          # a height counts half tiles; a tile's side as 20.12
TURNED, TURN, STEP, HOP = 0x647, 32, 16, 48
SET_PLANE, PLANES = 0x0205F098, 8  # writes the player's plane: r0 the structure; the planes' first bit in its word
HEIGHT = 0x80  # in the player's record: how far over the place the player is drawn, as 20.12 pixels
RAISED = [4, 6, 6, 8, 10, 10, 11, 12, 12, 12, 12, 12, 11, 11, 10, 9, 9, 8, 8, 6, 4, 4, 0, 0]
SETTLE, REST = 60, 40


def tile(nds, at=NOW):
    x, y, z = (nds.u32(sc.PLAYER_RECORD + at + 4 * k) for k in range(3))
    return x, y // HALVES, z


def drawn(nds):
    return struct.unpack("<3i", nds.read(sc.PLAYER_RECORD + DRAWN, 12))


def raised(nds):
    return nds.u32(sc.PLAYER_RECORD + HEIGHT) >> 12


def go(nds, key, frames, held, heights=None):
    """The key held for `held` frames; each frame's place drawn, from the one before the press."""
    out = [drawn(nds)]
    nds.hold(key)
    for f in range(frames):
        if f == held:
            nds.hold()
        nds.run(1)
        out.append(drawn(nds))
        if heights is not None:
            heights.append(raised(nds))
    nds.hold()
    return out


def moving(places):
    """The frames in which the place changes, the first and the last, how many, and the sizes of the changes."""
    at = [f for f in range(1, len(places)) if places[f] != places[f - 1]]
    sizes = {tuple(b - a for a, b in zip(places[f - 1], places[f])) for f in at}
    return (at[0], at[-1], len(at), sorted(sizes)) if at else None


def in_pairs(heights, first):
    """The heights from the hop's first frame, one of each two."""
    return heights[first - 1:first - 1 + 2 * len(RAISED):2]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed, heard, player = 0, [], [0]

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print("\nok  " if ok else "\nFAIL", name + ":", got, flush=True)

    def plane():
        return (nds.u32(player[0]) >> PLANES & 31).bit_length()

    df.enter(nds, ZONE, *FOOT, FACING_LEFT, STORY)
    nds.run(SETTLE)
    nds.hook("exec", ff.SOUND, lambda a, n: heard.append((nds.frame, nds.register("r0"))))
    nds.hook("exec", SET_PLANE, lambda a, n: player.__setitem__(0, nds.register("r0")))

    start = nds.frame
    seen = moving(go(nds, "left", TURN + REST, 4))
    turned = [f - start for f, n in heard]
    check("onto the wall", tile(nds) == WALL and plane() == 3 and seen is not None and seen[2] == TURN // 2
          and [n for _, n in heard] == [TURNED], (tile(nds), plane(), seen, "0x647 at", turned))

    for key, count in (("up", TOP[1] - WALL[1]), ("right", WALL[2] - TOP[2])):
        seen = moving(go(nds, key, STEP * count + REST, STEP * count - STEP // 2))
        check(f"{count} tiles {key} the wall", seen is not None and seen[1] - seen[0] + 1 <= STEP * count,
              (tile(nds), seen))
    check("at its top", tile(nds) == TOP, tile(nds))

    heard.clear()
    seen = moving(go(nds, "down", TURN + REST, 4))
    check("onto the floor above", tile(nds) == FLOOR and plane() == 2 and seen is not None and seen[2] == TURN // 2,
          (tile(nds), plane(), seen, [n for _, n in heard]))

    shift = [b - a for a, b in zip(tile(nds), BEFORE)]
    for at, unit in ((OLD, 1), (NOW, 1), (DRAWN, UNIT)):
        for k in (0, 2):
            where = sc.PLAYER_RECORD + at + 4 * k
            nds.w32(where, nds.u32(where) + shift[k] * unit)
    nds.run(REST)
    for key, there in (("down", AFTER), ("up", BEFORE)):
        nds.press(key)  # the turn
        nds.run(REST)
        heard.clear()
        start = nds.frame
        heights = []
        seen = moving(go(nds, key, HOP + REST, 4, heights))
        check(f"the hop {key}", tile(nds) == there and plane() == 2 and seen is not None and seen[2] == HOP // 2
              and [n for _, n in heard] == [TURNED],
              (tile(nds), plane(), seen, [(f - start, hex(n)) for f, n in heard]))
        check("its heights", in_pairs(heights, seen[0]) == RAISED, in_pairs(heights, seen[0]))
    def walks(steps, on):
        for key, count, way in steps:
            before = tile(nds)
            seen = moving(go(nds, key, STEP * count + REST, STEP * count - STEP // 2))
            check(f"plane {on}: {count} tiles {key}", tile(nds) == tuple(a + count * b for a, b in zip(before, way))
                  and plane() == on and seen is not None and seen[1] - seen[0] + 1 <= STEP * count,
                  (before, tile(nds), seen))

    df.enter(nds, *OTHER)
    nds.run(SETTLE)
    seen = moving(go(nds, "right", TURN + REST, 4))
    check("onto the other wall", tile(nds) == OTHER_WALL and plane() == 4 and seen is not None and seen[2] == TURN // 2,
          (tile(nds), plane(), seen))
    walks(OTHER_WALKS, 4)
    seen = moving(go(nds, "up", TURN + REST, 4))
    check("onto the ceiling", tile(nds) == CEILING and plane() == 5 and seen is not None and seen[2] == TURN // 2,
          (tile(nds), plane(), seen))
    walks(CEILING_WALKS, 5)

    df.enter(nds, *NORMAL)
    nds.run(SETTLE)
    x, _, z = tile(nds)
    heard.clear()
    start = nds.frame
    heights = []
    seen = moving(go(nds, "down", HOP + REST, 4, heights))
    check("the hop on the normal map", tile(nds)[0] == x and tile(nds)[2] == z + 3 and seen is not None
          and seen[2] == HOP // 2 and [n for _, n in heard][:1] == [TURNED],
          ((x, z), tile(nds), seen, [(f - start, hex(n)) for f, n in heard]))
    check("its heights", in_pairs(heights, seen[0]) == RAISED, in_pairs(heights, seen[0]))
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
