"""The round shadow under people (docs/design/overworld-view.md, Shadows). Prints numbers but for `picture` lines.
`tiles`: for each tile behaviour of the ROM's maps a warp onto one such tile (field_snow_ice.py's start), then the two
bits of the player's flags, 0x8000 (a shadow is made) and 0x100000 (none now). `step`: Route 201, two steps into the
grass and two back: the frames either bit or the tile changes. `jump`: down the ledge of field_ledge.py, the same bits
and the jump's height, and `picture jump-FRAME` every 4 frames. `bridge`: over Route 208's bridge from
field_bridges.py's start, the bits, the tile and the mark of who is on a bridge. `rooms`: the bits and a picture in
some rooms and caves. `hours`: Sandgem (sandgem-out.dst) with the RTC's reading held at an hour of each part of the
day, long enough for the shadow to settle, then the top screen as `picture HOUR` and base64 of its zlib RGB, to be
kept out of the repository. `ease`: there the hour goes from 12 to 18 and to 21: the depth the library draws the
shadows with by frame, and the alpha found in memory.
usage: run.sh character_shadow.py ROM tiles|step|jump|bridge|rooms|hours|ease
"""
import array
import base64
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "re"))
import check_maps as maps  # noqa: E402
import encounter_roamer as er  # noqa: E402
import field_snow_ice as fs  # noqa: E402
import script_surf_encounters as surf  # noqa: E402
from battle_wild import FIELD  # noqa: E402
from field_bridges import BIT, OVER, OVER_FROM  # noqa: E402
from field_ledge import HEIGHT  # noqa: E402
from field_light import HOUR, MINUTE, SECOND  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_clock import DATE  # noqa: E402

MADE, NONE_NOW = 0x8000, 0x100000
ROUTE, ROUTE_X, ROUTE_Z = 342, 115, 852  # one tile left of tall grass
HOURS, SETTLE, DRAWN = (7, 12, 18, 21, 2), 400, 4  # hours; frames an hour is held, the last ones drawn
# The Hearthome Gym's dark room, a lit room of it, the Underground, 197 and its neighbour, two caves.
ROOMS = ((89, 12, 8), (88, 12, 8), (2, 10, 12), (197, 6, 2), (199, 2, 18), (285, 17, 6), (244, 7, 30))
LEDGE_X, LEDGE_Z, SHOT_EVERY = 105, 848, 4
BLOCKED, SCREEN = 0x8000, 256 * 192 * 3
DRAWN_SCALE, ONE, EASE = 0x021C5B78, 0x1000, 200  # the size of the model the 3D library draws, 20.12; frames
RAM, RAM_SIZE, ALPHA = 0x02000000, 0x400000, 31 << 16  # of a word of polygon attributes


def tiles_by_kind(path: str) -> dict[int, tuple[int, int, int, bool]]:
    """By behaviour: a zone, a tile of it, and whether it can be walked on, such a tile first."""
    data = Path(path).read_bytes()
    rom = Rom(data)
    ids = {name: i for i, name in rom.names.items()}
    blocks, grids = Narc(rom.file(ids[maps.BLOCKS])), Narc(rom.file(ids[maps.MATRICES]))
    start, _, ram, size = rom.header.arm9
    arm9, base = data[start:start + size], maps.ZONE_TABLE - ram
    out = {}
    for zone in range(1, maps.ZONES):
        grid = struct.unpack_from("<H", arm9, base + maps.ZONE_SIZE * zone + 2)[0]
        w, _, zones, _, cells = maps.read_matrix(grids.member(grid))
        for k, cell in enumerate(cells):
            if cell == maps.NONE or (zones and zones[k] != zone):
                continue
            words = struct.unpack_from(f"<{maps.SIDE ** 2}H", maps.read_block(blocks.member(cell))[0])
            for at, word in enumerate(words):
                free = not word & BLOCKED
                if word & 0xFF not in out or (free and not out[word & 0xFF][3]):
                    x, z = k % w * maps.SIDE + at % maps.SIDE, k // w * maps.SIDE + at // maps.SIDE
                    out[word & 0xFF] = (zone, x, z, free)
    return out


def tiles(nds: Nds) -> None:
    for kind, (zone, x, z, free) in sorted(tiles_by_kind(sys.argv[1]).items()):
        player = fs.start(nds, zone, x, z)
        flags, at = nds.u32(player), (nds.u32(player + fs.TILE_X), nds.u32(player + fs.TILE_Z))
        print(f"{kind:02x} zone {zone} {x},{z} {'free' if free else 'blocked'} there {int(at == (x, z))} "
              f"made {int(bool(flags & MADE))} none-now {int(bool(flags & NONE_NOW))}", flush=True)


def step(nds: Nds) -> None:
    quiet = er.meet_seed([(60 * 656, 0x10000)])
    nds.hook("exec", surf.CHECK, lambda a, n: nds.w32(FIELD, quiet))
    player, last = fs.start(nds, ROUTE, ROUTE_X, ROUTE_Z), None
    for frame in range(120):
        nds.hold("right" if frame < 30 else "left")
        nds.run(1)
        flags = nds.u32(player)
        row = (nds.u32(player + fs.TILE_X), bool(flags & MADE), bool(flags & NONE_NOW))
        if row != last:
            print(frame, "tile", row[0], "made", row[1], "none-now", row[2], flush=True)
            last = row
    nds.hold()


def follow(nds: Nds, player: int, key: str, frames: int, name: str = "") -> None:
    """A line at each change with `key` held; with a name also a picture every SHOT_EVERY frames."""
    last = None
    nds.hold(key)
    for frame in range(frames):
        shot = bool(name) and frame % SHOT_EVERY == 0
        nds.run(1, render=1 if shot else 0)
        flags = nds.u32(player)
        height = struct.unpack("<i", nds.read(player + HEIGHT, 4))[0] >> 12
        row = (nds.u32(player + fs.TILE_X), nds.u32(player + fs.TILE_Z), bool(flags & NONE_NOW), bool(flags & BIT), height)
        if row != last:
            print(frame, "tile", row[:2], "none-now", row[2], "bridge", row[3], "height", height, flush=True)
            last = row
        if shot:
            rgb = nds.screens()[:SCREEN]
            print(f"picture {name}-{frame}", base64.b64encode(zlib.compress(rgb, 9)).decode(), flush=True)
    nds.hold()


def jump(nds: Nds) -> None:
    quiet = er.meet_seed([(60 * 656, 0x10000)])
    nds.hook("exec", surf.CHECK, lambda a, n: nds.w32(FIELD, quiet))
    player, _ = fs.start(nds, ROUTE, LEDGE_X, LEDGE_Z), nds.run(1)
    follow(nds, player, "down", 100, "jump")


def bridge(nds: Nds) -> None:
    follow(nds, fs.start(nds, OVER, *OVER_FROM), "right", 200)


def rooms(nds: Nds) -> None:
    for zone, x, z in ROOMS:
        player = fs.start(nds, zone, x, z)
        nds.run(SETTLE // 4, render=DRAWN)
        flags = nds.u32(player)
        print(f"zone {zone} at {nds.u32(player + fs.TILE_X)},{nds.u32(player + fs.TILE_Z)} flags {flags:08x} "
              f"made {int(bool(flags & MADE))} none-now {int(bool(flags & NONE_NOW))}", flush=True)
        rgb = nds.screens()[:SCREEN]
        print("picture", zone, base64.b64encode(zlib.compress(rgb, 9)).decode(), flush=True)


def hours(nds: Nds) -> None:
    nds.load(str(ROOT / ".harness/states/sandgem-out.dst"))
    for hour in HOURS:
        for frame in range(SETTLE):
            for at, value in ((HOUR, hour), (MINUTE, 0), (SECOND, 0)):
                nds.w32(DATE + at, value)
            nds.run(1, render=1 if frame >= SETTLE - DRAWN else 0)
        rgb = nds.screens()[:SCREEN]
        print("picture", hour, base64.b64encode(zlib.compress(rgb, 9)).decode(), flush=True)


def at_hour(nds: Nds, hour: int, frames: int) -> None:
    for _ in range(frames):
        for at, value in ((HOUR, hour), (MINUTE, 0), (SECOND, 0)):
            nds.w32(DATE + at, value)
        nds.run(1)


def ease(nds: Nds) -> None:
    nds.load(str(ROOT / ".harness/states/sandgem-out.dst"))
    at_hour(nds, 12, SETTLE)
    sizes: list[tuple[int, tuple[int, ...]]] = []
    frame = [0]
    nds.hook("write", DRAWN_SCALE + 8, lambda _a, _s: sizes.append(
        (frame[0], struct.unpack("<3i", nds.read(DRAWN_SCALE, 12)))))
    for frame[0] in range(EASE):
        at_hour(nds, 18, 1)
    nds.hook("write", DRAWN_SCALE + 8, None)
    # The only models drawn 1.25 wide are the shadows.
    seen = {f: size[2] for f, size in sizes if size[0] == ONE * 5 // 4 and size[2] >= ONE}
    drawn = list(seen.items())
    turns = [b for a, b in zip(drawn, drawn[1:]) if a[1] != b[1]]
    ok = len(turns) == 64 and all(a[1] - b[1] == ONE // 256 and b[0] - a[0] == 2 for a, b in zip(turns, turns[1:]))
    print(f"\n{'ok  ' if ok else 'FAIL'} 12 to 18: the depth goes from {max(seen.values()) / ONE} to "
          f"{min(seen.values()) / ONE} in {len(turns)} steps, frames {turns[:2]} to {turns[-1:]}", flush=True)
    # A polygon attributes word whose alpha alone goes down from 18 to 8.
    shots = [array.array("I", nds.read(RAM, RAM_SIZE))]
    for _ in range(12):
        at_hour(nds, 21, 16)
        shots.append(array.array("I", nds.read(RAM, RAM_SIZE)))
    found = [i for i, (a, b) in enumerate(zip(shots[0], shots[-1])) if a != b and a >> 16 & 31 == 18
             and a & ~ALPHA == b & ~ALPHA and b >> 16 & 31 == 8]
    alphas = [[w[i] >> 16 & 31 for w in shots] for i in found]
    ok = [18 - k for k in range(11)] + [8, 8] in alphas
    print(f"{'ok  ' if ok else 'FAIL'} 18 to 21: the alpha every 16 frames {alphas}", flush=True)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    for part in sys.argv[2:]:
        print("==", part, flush=True)
        {"tiles": tiles, "step": step, "jump": jump, "bridge": bridge, "rooms": rooms, "hours": hours,
         "ease": ease}[part](nds)
    nds.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
