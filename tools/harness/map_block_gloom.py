"""What makes the dark of the Hearthome Gym's dark rooms (docs/re/map-blocks.md, Kind 2): zone 89 beside its lit
neighbour 88, from field_snow_ice.py's start. Prints the top screen's display registers of both. Then, with one part of
the picture switched off in its register on every line drawn, `picture ZONE-PART` and base64 of the screen's zlib RGB, to
be kept out of the repository: a background or the sprites, the blending, the windows, the fog and the 3D's own blending.
`rooms`: instead, for each zone of the gym, whether its fog is on, the fog's color, alpha and offset, the bytes its table
is written from, and `picture ZONE`. `beams`: in zone 95 the player faces each
way and then walks to a wall: what 0x02073BC8, which draws a model at a place, size and turn, is given. `badge`: `rooms`
of zones 89 and 90 with badge 4. `bit`: zone 89 with bit 15 of every material's polygon
attributes set, then clear. `distortion`: `rooms` of the Distortion World's zones. `canalave`: `rooms` of the
Canalave Gym (kind 3), then on its way in pictures with the fog and without.
`depth`: what ends a 3D frame, and pictures with the fog and without.
`zones`: each zone of the ROM with fog as it loads, about 10 minutes.
usage: run.sh map_block_gloom.py ROM [rooms] [beams] [badge] [bit] [distortion] [canalave] [depth] [zones]
"""
import base64
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "re"))
import check_maps as maps  # noqa: E402
import field_snow_ice as fs  # noqa: E402
from nds import Nds  # noqa: E402

DARK, LIT, SETTLE, SCREEN = (89, 12, 8), (88, 12, 8), 100, 256 * 192 * 3
CANALAVE = (35, 11, 14)
OPEN, TO_WALL = (95, 10, 12), 90
DRAW, PLACE = 0x02073BC8, 0x70  # the explainer's (hearthome-dark.txt); a person's place, 16.16 pixels
RAM, RAM_SIZE = 0x02000000, 0x400000
ATTRIBUTES_KEPT = 0x3F1FF8FF  # a material's mask of polygon attributes (models.md, Materials)
BADGES = 0x0227E232  # as in entry_moves.py
DISTORTION = range(573, 584)
SWAP, FAR = 0x04000540, ((573, 19, 42), (574, 40, 54), (89, 12, 8), (203, 17, 68))
COPIED = 12  # the copy into the table goes 12 bytes at a time, and its pointer is past them at the first write
ROOMS, FOG, TABLE = range(86, 97), 0x04000358, 0x04000360
DISPCNT, BLDCNT, DISP3D = 0x04000000, 0x04000050, 0x04000060
REGISTERS = {"DISPCNT": (DISPCNT, 4), "BG0-3CNT": (0x04000008, 8), "scroll": (0x04000010, 16), "windows": (0x04000040, 12),
             "MOSAIC": (0x0400004C, 2), "BLDCNT ALPHA Y": (BLDCNT, 6), "DISP3DCNT": (DISP3D, 2),
             "MASTER_BRIGHT": (0x0400006C, 2), "fog color, offset": (0x04000358, 8), "fog table": (0x04000360, 32)}
# A part, the register, the bits cleared in it.
PARTS = {"all": (DISPCNT, 0), "bg0": (DISPCNT, 1 << 8), "bg1": (DISPCNT, 1 << 9), "bg2": (DISPCNT, 1 << 10),
         "bg3": (DISPCNT, 1 << 11), "obj": (DISPCNT, 1 << 12), "windows": (DISPCNT, 7 << 13),
         "blend": (BLDCNT, 0xFFFF), "fog": (DISP3D, 1 << 7), "alpha3d": (DISP3D, 1 << 3)}


def shot(nds: Nds, name: str) -> None:
    print(f"picture {name}", base64.b64encode(zlib.compress(nds.screens()[:SCREEN], 9)).decode(), flush=True)


def rooms(nds: Nds, zones_wanted=ROOMS) -> None:
    tables = []

    def written(addr, size):  # the table cannot be read back: the 32 bytes each register points at, as it is written
        for name in ("r0", "r1", "r2", "r3", "r12"):
            at = nds.register(name)
            if 0x02000000 <= at < 0x02400000:
                tables.append((name, nds.read(at - COPIED, 32).hex(" ")))

    for zone in zones_wanted:
        tables.clear()
        nds.hook("write", TABLE, written)
        fs.start(nds, zone, 12, 8)
        nds.run(SETTLE, render=4)
        nds.hook("write", TABLE, None)
        print(f"zone {zone} {fog(nds)}", flush=True)
        for row in dict.fromkeys(tables):
            print("  table at", *row, flush=True)
        shot(nds, str(zone))


def fog(nds: Nds) -> str:
    color = nds.u32(FOG)
    return (f"DISP3DCNT {nds.u16(DISP3D):04x} color {color & 0x7FFF:04x} alpha {color >> 16 & 31} "
            f"offset {nds.u16(FOG + 4):04x}")


def depth(nds: Nds) -> None:
    """What is written to end each 3D frame (bit 1: its depth is w, not z), and places of the Distortion World with the
    fog as it is and off."""
    for zone, x, z in FAR:
        ends = set()
        fs.start(nds, zone, x, z)
        nds.run(SETTLE, render=4)
        shot(nds, f"{zone}-{x}")
        nds.hook("write", SWAP, lambda addr, size: ends.add(
            (hex(nds.register("pc")), *(hex(nds.register(f"r{k}")) for k in range(4)))))
        nds.run(4)
        nds.hook("write", SWAP, None)
        print(f"zone {zone} {fog(nds)}", flush=True)
        for row in sorted(ends):
            print("  ends", *row, flush=True)
        for _ in range(4):
            nds.w16(DISP3D, nds.u16(DISP3D) & ~(1 << 7))
            nds.run(1, render=1)
        shot(nds, f"{zone}-{x}-off")


def zones(nds: Nds) -> None:
    for zone in range(1, maps.ZONES):
        fs.start(nds, zone, 12, 8)
        if nds.u16(DISP3D) & 1 << 7:
            print(f"zone {zone} {fog(nds)}", flush=True)
    print("zones done", flush=True)


def drawn(nds: Nds, name: str) -> None:
    """The place, size and turn of each field effect's model as it is drawn in the next frames, and the player."""
    rows = []

    def words(at):
        return " ".join(f"{v / 4096:.3f}" for v in struct.unpack("<9i", nds.read(at, 36))) \
            if 0x02000000 <= at < 0x02800000 else hex(at)

    nds.hook("exec", DRAW, lambda a, n: rows.append(tuple(words(nds.register(r)) for r in ("r0", "r1", "r2", "r3"))))
    nds.run(2)
    nds.hook("exec", DRAW, None)
    for row in dict.fromkeys(rows):
        print(name, " | ".join(row), flush=True)


def beams(nds: Nds) -> None:
    obj = fs.start(nds, *OPEN)
    nds.run(SETTLE)
    for key in ("up", "left", "down", "right"):
        nds.hold(key)
        nds.run(2)
        nds.hold()
        nds.run(20, render=4)
        print(f"{key} facing {nds.u32(obj + fs.FACING)} at {nds.u32(obj + fs.TILE_X)} {nds.u32(obj + fs.TILE_Z)} "
              f"place {[v / 65536 for v in struct.unpack('<3i', nds.read(obj + PLACE, 12))]} flags {nds.u32(obj):08x}")
        drawn(nds, key)
        shot(nds, key)
    nds.hold("left")
    for f in range(TO_WALL):
        drawn(nds, f"walk {f * 2} x {struct.unpack('<i', nds.read(obj + PLACE, 4))[0] / 65536}")
        if f % 16 == 0:
            nds.run(4, render=4)
            shot(nds, f"walk-{f * 2}")
    nds.hold()


def bit(nds: Nds) -> None:
    """Bit 15 of the polygon attributes of every material of the models in memory: as it is, set in all, clear in all."""
    fs.start(nds, *DARK)
    nds.run(SETTLE, render=4)
    shot(nds, "bit-as-is")
    ram, at, found = nds.read(RAM, RAM_SIZE), -1, []
    while (at := ram.find(b"MDL0", at + 1)) >= 0:
        size = struct.unpack_from("<I", ram, at + 4)[0]
        for o in range(at & ~3, min(at + size, RAM_SIZE - 20), 4):
            zero, length, _, _, attributes, mask = struct.unpack_from("<2H4I", ram, o)
            if zero == 0 and 44 <= length <= 116 and mask == ATTRIBUTES_KEPT:
                found.append((RAM + o + 12, attributes))
    print(f"materials {len(found)}, bit 15 set in {sum(a >> 15 & 1 for _, a in found)}", flush=True)
    for name, change in (("set", lambda a: a | 1 << 15), ("clear", lambda a: a & ~(1 << 15))):
        for where, attributes in found:
            nds.write(where, struct.pack("<I", change(attributes)))
        nds.run(6, render=4)
        shot(nds, f"bit-{name}")


def badge(nds: Nds) -> None:
    load = nds.load
    nds.load = lambda path: (load(path), nds.write(BADGES, bytes([1 << 4])))
    rooms(nds, (89, 90))


def distortion(nds: Nds) -> None:
    rooms(nds, DISTORTION)


def canalave(nds: Nds) -> None:
    rooms(nds, CANALAVE[:1])
    fs.start(nds, *CANALAVE)
    nds.run(SETTLE, render=4)
    print(f"zone {CANALAVE[0]} way in {fog(nds)} BLDCNT {nds.u16(BLDCNT):04x} DISPCNT {nds.u32(DISPCNT):08x}", flush=True)
    shot(nds, "canalave-fog")
    for _ in range(4):
        nds.w16(DISP3D, nds.u16(DISP3D) & ~PARTS["fog"][1])
        nds.run(1, render=1)
    shot(nds, "canalave-off")


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    if modes := [mode for mode in ("rooms", "beams", "badge", "bit", "distortion", "canalave", "depth", "zones") if mode in sys.argv]:
        for mode in modes:
            {"rooms": rooms, "beams": beams, "badge": badge, "bit": bit, "distortion": distortion, "canalave": canalave,
             "depth": depth, "zones": zones}[mode](nds)
        nds.close()
        return 0
    for place in (LIT, DARK):
        fs.start(nds, *place)
        nds.run(SETTLE)
        print(f"== zone {place[0]}", flush=True)
        for name, (at, size) in REGISTERS.items():
            print(name, nds.read(at, size).hex(" ", 2), flush=True)
        for part, (at, bits) in PARTS.items():
            for frame in range(4):
                value = nds.u32(at) if at == DISPCNT else nds.u16(at)
                (nds.w32 if at == DISPCNT else nds.w16)(at, value & ~bits)
                nds.run(1, render=1)
            print(f"picture {place[0]}-{part}", hex(nds.u32(at)),
                  base64.b64encode(zlib.compress(nds.screens()[:SCREEN], 9)).decode(), flush=True)
            if bits:
                (nds.w32 if at == DISPCNT else nds.w16)(at, value | bits if part != "blend" else value)
    nds.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
