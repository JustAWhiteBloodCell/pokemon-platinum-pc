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
A stack (a bag that does not move) on the tile past the bag's last starts its sound 0x62A 8 frames after the slide's end
and is gone 98 after; a slide's sounds are 0x557, 0x54C, then 0x54C stopped with 0x557 and 0x54D at its end. The camera's
target goes with a bag sliding 5 up or 16 down, and not with the others but the 4 up.
And the player stays on its tile; after the 2- and 3-tile slides, a walk held back from frame 10 first changes the
player's tile at 214 and 232.
A at a bag, and at a stack, starts script 0 once, with no sound, and a walk away held from the third frame is as early
as without A. A pressed every 10 frames while a push holds the player starts nothing.
`leave` alone: out of the gym by its door and in again, and out of the Canalave Gym (kind 3) and a dark room of the
Hearthome Gym (kind 2) by theirs: the block's kind and the objects of the bags' id, before and after each door.
usage: run.sh map_block_bags.py ROM [leave]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from map_block_canalave import block  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GYM, WARP, END = 133, 190, 2
SIZE, COUNT, BAG_ID = 0x128, 48, 0xFD
ID, TILE_X, TILE_Z = 0x8, 0x64, 0x6C
HELD, FRAMES = 10, 440
START_SOUND, STOP_SOUND = 0x02005748, 0x020057A4  # r0 the sequence
TARGET = 0x021C5CE4  # the camera's target: x, y, z
PUSH, SLIDE, STOPPED, BREAK = 0x557, 0x54C, 0x54D, 0x62A
BREAKS, GONE = 8, 98
START_SCRIPT = 0x0203E880  # r1 the script's number
BAG_ABOVE, STACK_ABOVE = (20, 18), (20, 12)  # the player's tiles, facing up as the warp leaves them
PUSHED_FROM = (21, 25)
A_EVERY, WALK_FRAMES, HELD_BY_PUSH = 10, 90, 125 + 104 + 4
ZONE = 0x0227F430
# Gyms by the kind of their block: the zone, the player's tile and the way through the door.
DOORS = {4: (GYM, (12, 29), "down"), 3: (35, (16, 26), "down"), 2: (89, (8, 9), "down")}
DOORS_BAGS = 4
THROUGH, SETTLED = 60, 300  # frames the pad is held through a door, and until the next zone stands
OPPOSITE = {"up": "down", "down": "up", "left": "right", "right": "left"}

# The stacks these pushes break, by the bag and the way, and the pushes the camera goes with.
BROKEN = {((16, 10), "right"): (19, 10), ((8, 7), "right"): (12, 7), ((16, 10), "left"): (12, 10),
          ((20, 17), "up"): (20, 11), ((23, 11), "down"): (23, 28)}
FOLLOWED = {(21, 24), (20, 17), (23, 11)}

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


def enter(nds: Nds, at: tuple[int, int], zone: int = GYM) -> None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(addr, n):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, zone, 0, *at, 0) + words(END))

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


def stack_tiles(nds: Nds) -> set[tuple[int, int]]:
    records = [sc.PLAYER_RECORD + SIZE * k for k in range(COUNT)]
    return {tile(nds, r) for r in records if nds.u32(r) & 1 and nds.u32(r + ID) == BAG_ID}


def walk_away(nds: Nds, at: tuple[int, int], way: str, press: bool) -> tuple[int | None, list[int], list[int]]:
    """A for a frame when `press`, then `way` held: the frame the tile changes, the scripts started, the sounds."""
    enter(nds, at)
    scripts, sounds, left = [], [], None
    nds.hook("exec", START_SCRIPT, lambda a, n: scripts.append(nds.register("r1")))
    nds.hook("exec", START_SOUND, lambda a, n: sounds.append(nds.register("r0")))
    for f in range(WALK_FRAMES):
        nds.hold(*(("a",) if press and f < 2 else () if f < 2 else (way,)))
        nds.run(1)
        if left is None and tile(nds, sc.PLAYER_RECORD) != at:
            left = f
    nds.hold()
    nds.hook("exec", START_SCRIPT, None)
    nds.hook("exec", START_SOUND, None)
    return left, scripts, sounds


def a_at_bags(nds: Nds) -> int:
    """A at a bag and at a stack, then A pressed again and again through a push: how many checks fail."""
    failed = 0
    for what, at in (("a bag", BAG_ABOVE), ("a stack", STACK_ABOVE)):
        assert (at[0], at[1] - 1) in (enter(nds, at) or stack_tiles(nds))
        for way in ("down", "left", "right"):  # the first that is open
            plain = walk_away(nds, at, way, False)
            if plain[0] is not None:
                break
        pressed = walk_away(nds, at, way, True)
        ok = pressed[1] == [0] and not plain[1] and pressed[2] == plain[2] and pressed[0] == plain[0] is not None
        failed += not ok
        print("ok  " if ok else "FAIL", f"A at {what}: scripts, sounds, walk away with and without A:", pressed[1],
              pressed[2], pressed[0], plain[0])
    enter(nds, PUSHED_FROM)
    scripts, now = [], [0]
    nds.hook("exec", START_SCRIPT, lambda a, n: scripts.append((now[0], nds.register("r1"))))
    for now[0] in range(HELD_BY_PUSH + 2 * A_EVERY):
        pushing = now[0] < HELD
        nds.hold(*(("up",) if pushing else ("a",) if now[0] % A_EVERY < 2 else ()))
        nds.run(1)
    nds.hold()
    nds.hook("exec", START_SCRIPT, None)
    ok = bool(tile(nds, sc.PLAYER_RECORD) == PUSHED_FROM) and all(f >= HELD_BY_PUSH - 2 for f, _ in scripts)
    failed += not ok
    print("ok  " if ok else "FAIL", "A through a push: scripts started, by frame:", scripts)
    return failed


def leave(nds: Nds) -> int:
    """Out by each gym's door, and for the bags in again: how many checks fail."""
    failed = 0

    def seen(what: str) -> tuple[int, int, int]:
        got = nds.u32(ZONE), nds.u32(block(nds)), len(stack_tiles(nds))
        print(f"  {what}: zone, kind, objects of the bags' id", got, "player", tile(nds, sc.PLAYER_RECORD),
              flush=True)
        return got

    def through(way: str) -> None:
        nds.hold(way)
        nds.run(THROUGH)
        nds.hold()
        nds.run(SETTLED)

    for kind, (zone, at, way) in DOORS.items():
        enter(nds, at, zone)
        inside = seen(f"zone {zone}, inside")
        through(way)
        outside = seen("outside")
        ok = inside[:2] == (zone, kind) and outside[0] != zone and not outside[2]
        if kind == DOORS_BAGS:
            through(OPPOSITE[way])
            again = seen("in again")
            ok = ok and inside[1:] == again[1:] and again[2] > 0
        failed += not ok
        print("ok  " if ok else "FAIL", f"kind {kind} by its door: the kind outside is", outside[1], flush=True)
    return failed


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    if sys.argv[2:] == ["leave"]:
        return 1 if leave(nds) else 0
    failed = 0
    heard = []
    now = [0]
    nds.hook("exec", START_SOUND, lambda a, n: heard.append((now[0], nds.register("r0"))))
    nds.hook("exec", STOP_SOUND, lambda a, n: heard.append((now[0], -nds.register("r0"))))
    for player, key, start, end, moved, free in CASES:
        enter(nds, player)
        r = bag(nds, start)
        nds.hold(key)
        changed = walked = gone = None
        heard.clear()
        stack = BROKEN.get((start, key))
        target = [nds.u32(TARGET), nds.u32(TARGET + 8)]
        followed = False
        for f in range(FRAMES):
            now[0] = f
            nds.run(1)
            if stack and gone is None and stack not in stack_tiles(nds):
                gone = f
            if walked is None and [nds.u32(TARGET), nds.u32(TARGET + 8)] != target:
                followed = True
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
        if moved:
            wanted = [(moved, -SLIDE), (moved, PUSH), (moved, STOPPED)]
            if stack:
                wanted.append((moved + BREAKS, BREAK))
            ours = [h for h in heard if abs(h[1]) in (PUSH, SLIDE, STOPPED, BREAK)]
            ok = ok and ours[2:] == wanted and [h[1] for h in ours[:2]] == [PUSH, SLIDE]
            ok = ok and gone == (moved + GONE if stack else None) and followed == (start in FOLLOWED)
        else:
            ok = ok and [h[1] for h in heard if h[1] in (PUSH, SLIDE)] == [PUSH]
        failed += not ok
        print("ok  " if ok else "FAIL", f"{start} pushed {key} from {player}: ends, slide's end, walk back:", got,
              "stack gone", gone, "camera", followed)
    nds.hook("exec", START_SOUND, None)
    nds.hook("exec", STOP_SOUND, None)
    failed += a_at_bags(nds)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
