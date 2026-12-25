"""The grass drawn over a person's legs (docs/design/overworld-view.md, Grass over the legs), from the house state of
script_commands.py with a warp, as field_snow_ice.py. Each case walks right over a row of one grass with the encounter
check pinned to meet nothing, and prints each start of a grass effect (tall 0x021F2EA4, very tall 0x021F3844, marsh
0x021F3AEC): the frame, whether it is the player's, the way it starts (1 rustles, 0 still), and the place given to
0x021DF84C: the tile it falls in and the units, 16 a tile, from that tile's corner. First the frames his tile changed.
`jump` goes down a ledge into tall grass instead. `-in` stands on the grass as the zone loads; `bike`, `run` and `hidden` (bit 0x200 of his flags) are tall grass.
usage: run.sh character_grass.py ROM [CASE...] [pictures]   pictures: `picture CASE FRAME` and base64 of the top
screen's zlib RGB, each second frame, to be kept out of the repository. About 2 min.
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

GRASS = {0x021F2EA4: "tall", 0x021F3844: "very tall", 0x021F3AEC: "marsh"}
PLACE = 0x021DF84C  # its third argument points at the place: x, height, z in 4096ths of a unit
UNIT, TILE, HIDDEN = 0x1000, 16, 0x200
TALL, DEEP, MARSH = (342, 115, 852), (407, 821, 418), (504, 44, 37)  # one tile left of a row of each
LEDGE = (342, 118, 849)  # two tiles above a row of ledge tiles with tall grass below it
WALK, SHOT_EVERY, SCREEN = 70, 2, 256 * 192 * 3
CASES = {
    "tall": (TALL, ("right",), {}),
    "tall-in": ((TALL[0], TALL[1] + 1, TALL[2]), ("right",), {}),
    "deep": (DEEP, ("right",), {}),
    "deep-in": ((DEEP[0], DEEP[1] + 1, DEEP[2]), ("right",), {}),
    "marsh": (MARSH, ("right",), {}),
    "bike": (TALL, ("right",), {"bike": True}),
    "run": (TALL, ("right", "b"), {"shoes": True}),
    "hidden": (TALL, ("right",), {}),
    "jump": (LEDGE, ("down",), {}),
}


def case(nds: Nds, name: str, quiet: int, pictures: bool) -> None:
    (zone, x, z), keys, how = CASES[name]
    now, player, starts, waiting = [-1], [0], [], [False]

    def grass(addr, size):
        starts.append([now[0], GRASS[addr], nds.register("r0"), nds.register("r1"), None])
        waiting[0] = True

    def place(addr, size):
        if waiting[0]:
            starts[-1][4] = struct.unpack("<3i", nds.read(nds.register("r2"), 12))
            waiting[0] = False

    for at in GRASS:
        nds.hook("exec", at, grass)
    nds.hook("exec", PLACE, place)
    nds.hook("exec", surf.CHECK, lambda a, n: nds.w32(FIELD, quiet))
    player[0] = fs.start(nds, zone, x, z, **how)
    loading = len(starts)
    tiles, last = [], None
    nds.hold(*keys)
    for now[0] in range(WALK):
        if name == "hidden":
            nds.w32(player[0], nds.u32(player[0]) | HIDDEN)
        shot = pictures and now[0] % SHOT_EVERY == 0
        nds.run(1, render=1 if shot else 0)
        tile = (nds.u32(player[0] + fs.TILE_X), nds.u32(player[0] + fs.TILE_Z))
        if tile != last:
            tiles.append((now[0], *tile))
            last = tile
        if shot:
            rgb = nds.screens()[:SCREEN]
            print("picture", name, now[0], base64.b64encode(zlib.compress(rgb, 9)).decode(), flush=True)
    nds.hold()
    for at in (*GRASS, PLACE, surf.CHECK):
        nds.hook("exec", at, None)
    print(f"== {name}: tiles {tiles}", flush=True)
    for k, (frame, kind, who, way, at) in enumerate(starts):
        if at is None:
            print("  no place", frame, kind, who == player[0], way)
            continue
        units = [v / UNIT for v in at]
        print("  load" if k < loading else f"  {frame}", kind, "player" if who == player[0] else "another", "way", way,
              "tile", int(units[0] // TILE), int(units[2] // TILE), "in it", units[0] % TILE, units[2] % TILE, "height",
              units[1], flush=True)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    quiet = er.meet_seed([(60 * 656, 0x10000)])
    wanted = [a for a in sys.argv[2:] if a in CASES] or list(CASES)
    for name in wanted:
        case(nds, name, quiet, "pictures" in sys.argv)
    nds.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
