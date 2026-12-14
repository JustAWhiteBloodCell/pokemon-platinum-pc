"""The Veilstone Gym's bags, the map block's kind 4 (docs/re/map-blocks.md, Kind 4).

From the test-bed script, a warp (190) into zone 133 beside a bag, then the pad held toward it for 10 frames from a
fresh load (the player turns, then pushes). Each case checks where the bag's record ends and the frame its tile
changes (the slide's end), counted from the first held frame:
- (16, 10) pushed right from (15, 10): 2 tiles to (18, 10), the rail grid's wall at 19, at frame 99;
- (8, 7) right from (7, 7): 3 tiles to (11, 7), stopped on the grid's marker 4, at 115;
- (16, 10) left from (17, 10): 3 tiles to (13, 10), the marker 4 at 13, at 115;
- (21, 24) up from (21, 25): 4 tiles to (21, 20), the marker at 20, at 125;
- (20, 17) up from (20, 18): 5 tiles to (20, 12), at 141;
- (23, 11) down from (23, 10): 16 tiles to (23, 27), at 323;
- (4, 22) down from (4, 21): stays, (4, 23) being a wall on the grid.
And the player stays on its tile; after the 2- and 3-tile slides, a walk held back from frame 10 first changes the
player's tile at 214 and 232.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GYM, WARP, END = 133, 190, 2
SIZE, COUNT, BAG_ID = 0x128, 48, 0xFD
ID, TILE_X, TILE_Z = 0x8, 0x64, 0x6C
HELD, FRAMES = 10, 360
OPPOSITE = {"up": "down", "down": "up", "left": "right", "right": "left"}

# (player, key, bag, where it ends, the frame its tile changes or None, the frame the walk back changes the
# player's tile or None)
CASES = [
    ((15, 10), "right", (16, 10), (18, 10), 99, 214),
    ((7, 7), "right", (8, 7), (11, 7), 115, None),
    ((17, 10), "left", (16, 10), (13, 10), 115, 232),
    ((21, 25), "up", (21, 24), (21, 20), 125, None),
    ((20, 18), "up", (20, 17), (20, 12), 141, None),
    ((23, 10), "down", (23, 11), (23, 27), 323, None),
    ((4, 21), "down", (4, 22), (4, 22), None, None),
]


def enter(nds: Nds, at: tuple[int, int]) -> None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(addr, n):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, GYM, 0, *at, 0) + words(END))

    hook = sc.handler(nds, 73)
    nds.hook("exec", hook, on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(300)
    nds.hook("exec", hook, None)


def tile(nds: Nds, r: int) -> tuple[int, int]:
    return nds.u32(r + TILE_X), nds.u32(r + TILE_Z)


def bag(nds: Nds, at: tuple[int, int]) -> int:
    for k in range(COUNT):
        r = sc.PLAYER_RECORD + SIZE * k
        if nds.u32(r) & 1 and nds.u32(r + ID) == BAG_ID and tile(nds, r) == at:
            return r
    raise SystemExit(f"no bag at {at}")


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for player, key, start, end, moved, free in CASES:
        enter(nds, player)
        r = bag(nds, start)
        nds.hold(key)
        changed = walked = None
        for f in range(FRAMES):
            nds.run(1)
            if f == HELD:
                if free:
                    nds.hold(OPPOSITE[key])
                else:
                    nds.hold()
            if changed is None and tile(nds, r) != start:
                changed = f
            if walked is None and tile(nds, sc.PLAYER_RECORD) != player:
                walked = f
        nds.hold()
        got = (tile(nds, r), changed, walked)
        ok = got[:2] == (end, moved) and walked == free
        failed += not ok
        print("ok  " if ok else "FAIL", f"{start} pushed {key} from {player}: ends, slide's end, walk back:", got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
