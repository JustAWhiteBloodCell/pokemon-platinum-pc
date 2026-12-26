"""How the player rides, in the save: the u16 at block 0 + 0x1310 (docs/re/saves.md, Block 0), 0 on foot, 1 on the
Bicycle, 2 on the water. Each case boots a copy of the p0 save (Route 201) with the word, the music override (+ 0x12E4)
and flag 0x996 set in the file, continues it, and reads the word, the state of the player's structure (+ 0x1C), the
look of its map object, the override, the music and the flag. The case `saved` rides in the game (200) and reads the
word in the save's block in RAM.
Up to a minute a case. usage: run.sh script_ride_save.py ROM [CASE ...]
"""
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import save_boot as sb  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from save_hall_block import crc16  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
HALF, CRC_AT, DATA = 0x40000, 0xCF2C - 2, 0xCF18
RIDE, OVERRIDE, LOCATION, TILE = 0x1310, 0x12E4, 0x1280, 0x287E
KEEP_BIKE, BIKE_MUSIC, MUSIC = 0x996, 0x480, 0x021BEB04
OBJECT_AT, STATE, LOOK = 0x30, 0x1C, 0x10  # in the player's structure; in it; in the map object
FOOT_LOOK, BIKE_LOOK, SURF_LOOK = 0, 0x15, 178
POND = (411, 108, 893)
# name: the word, the override, whether 0x996 is set, the place (None for p0's), and the state and look to see
CASES = {
    "foot": (0, 0, False, None, 0, FOOT_LOOK),
    "bike": (1, BIKE_MUSIC, False, None, 1, BIKE_LOOK),
    "bike-guard": (1, BIKE_MUSIC, True, None, 1, BIKE_LOOK),
    "foot-guard": (0, 0, True, None, 0, FOOT_LOOK),
    "bike-quiet": (1, 0, False, None, 1, BIKE_LOOK),
    "water": (2, 0, False, POND, 2, SURF_LOOK),
    "foot-on-water": (0, 0, False, POND, 0, FOOT_LOOK),
    "unknown": (3, 0, False, None, None, None),
}


def player(nds):
    """The structure whose + 0x30 points at the player's map object, and whose state is a small number."""
    ram = nds.read(0x02290000, 0x40000)
    want = struct.pack("<I", sc.PLAYER_RECORD)
    at = [i for i in range(OBJECT_AT, len(ram), 4) if ram[i:i + 4] == want]
    return [0x02290000 + i - OBJECT_AT for i in at if struct.unpack_from("<I", ram, i - OBJECT_AT + STATE)[0] < 16]


def booted(rom, label, word, override, guard, place):
    d = bytearray(next((ROOT / ".harness/battery/p0/desmume").glob("*.dsv")).read_bytes())
    struct.pack_into("<H", d, HALF + RIDE, word)
    struct.pack_into("<H", d, HALF + OVERRIDE, override)
    at, bit = sc.flag(KEEP_BIKE)
    if guard:
        d[HALF + at - BLOCK0] |= bit
    if place:
        zone, x, z = place
        struct.pack_into("<IIII", d, HALF + LOCATION, zone, 0xFFFFFFFF, x, z)
        struct.pack_into("<H", d, HALF + TILE, x)
        struct.pack_into("<H", d, HALF + TILE + 4, z)
    struct.pack_into("<H", d, HALF + CRC_AT, crc16(d[HALF:HALF + DATA]))
    folder = ROOT / ".harness/battery" / f"ride-{label}"
    shutil.rmtree(folder, ignore_errors=True)
    (folder / "desmume").mkdir(parents=True)
    (folder / "desmume" / (Path(rom).stem + ".dsv")).write_bytes(d)
    n = Nds(rom, battery=str(folder))
    for keys, frames in sb.STEPS:
        n.hold(*keys)
        n.run(frames)
        n.hold()
    n.run(200)
    return n


def seen(n):
    at, bit = sc.flag(KEEP_BIKE)
    return {"zone": n.u16(BLOCK0 + LOCATION), "tile": (n.u32(sc.PLAYER_RECORD + 0x64), n.u32(sc.PLAYER_RECORD + 0x6C)),
            "word": n.u16(BLOCK0 + RIDE), "state": [n.u32(p + STATE) for p in player(n)],
            "look": n.u32(sc.PLAYER_RECORD + LOOK), "override": hex(n.u16(BLOCK0 + OVERRIDE)), "music": hex(n.u16(MUSIC)),
            "flag": bool(n.read(at, 1)[0] & bit)}


def saved(rom):
    """The word after 200 1, and after 200 0."""
    out = []
    n = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    for tail in (b"", bytes([0xC8, 0x00, 0x00])):
        n.load(str(sc.HOUSE))
        sc.keys(n, sc.TO_HER)
        start = sc.handler(n, 73)
        n.hook("exec", start, lambda a, s, tail=tail: n.write(
            n.u32(n.register("r0") + 8) + 2, words(190, 411, 0, 105, 876, 3) + bytes([0xC8, 0x00, 0x01]) + tail + words(2)))
        n.hold("a")
        n.run(4)
        n.hold()
        n.run(300)
        n.hook("exec", start, None)
        out.append((n.u16(BLOCK0 + RIDE), n.u32(sc.PLAYER_RECORD + LOOK)))
    n.close()
    return out


def main() -> int:
    rom, failed = sys.argv[1], 0
    names = sys.argv[2:] or [*CASES, "saved"]
    if len(names) > 1:  # one emulator a process
        return max(subprocess.run([sys.executable, "-I", __file__, rom, name], check=False).returncode for name in names)
    for name in names:
        if name == "saved":
            got = saved(rom)
            ok = got == [(1, BIKE_LOOK), (0, FOOT_LOOK)]
        else:
            *file, state, look = CASES[name]
            n = booted(rom, name, *file)
            got = seen(n)
            n.close()
            ok = state is None or (state in got["state"] and got["look"] == look)
        failed += not ok
        print(f"\n{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
