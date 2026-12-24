"""A person's height in memory against their event's height word (docs/re/events.md): the zone is entered by a script's
warp, and each person's object read as made. The word is in tiles: 0x10000 of the object's 16.16 y each; where the ground
is near, the object stands on it. A person given 0 stands on whatever ground there is, so only the others are checked, and
of the objects with one id the first: the neighbour zones' people come after.

usage: person_heights.py ROM ZONE...   about 20 s a zone"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
from check_events import read_events  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS, RECORD, MOST, IN_USE = 0x022A1A18, 0x128, 64, 0x1
ID, X, Z, Y = 0x8, 0x64, 0x6C, 0x74
ZONES, ZONE, EVENTS, EVENT_FILES = 0xE601C, 24, 0x10, "zone_event"
WARP, END, DOWN, LOAD = 190, 2, 1, 400
TILE = 0x10000
NEAR = 2  # tiles from the word within which a ground may hold the person


def zone_events(rom: Rom, zone: int) -> dict:
    arm9 = rom.data[rom.header.arm9[0]:]
    member = struct.unpack_from("<H", arm9, ZONES + ZONE * zone + EVENTS)[0]
    file = next(k for k, name in rom.names.items() if EVENT_FILES in str(name))
    return read_events(bytes(Narc(rom.file(file)).member(member)))


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    bad = 0
    for zone in map(int, sys.argv[2:]):
        events = zone_events(rom, zone)
        x, z = struct.unpack_from("<HH", events["warps"][0], 0)
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        done = []

        def on73(_addr, _n, done=done, zone=zone, x=x, z=z):
            if not done:
                done.append(1)
                nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, zone, 0, x, z, DOWN) + words(END))

        hook = sc.handler(nds, 73)
        nds.hook("exec", hook, on73)
        nds.press("a")
        nds.run(LOAD)
        nds.hook("exec", hook, None)
        seen = set()
        for at in range(RECORDS + RECORD, RECORDS + RECORD * MOST, RECORD):
            if not nds.u32(at) & IN_USE:
                continue
            who = nds.u32(at + ID)
            event = next((p for p in events["people"] if struct.unpack_from("<H", p)[0] == who), None)
            word = struct.unpack_from("<h", event, 30)[0] if event else 0
            if word == 0 or who in seen:
                continue
            seen.add(who)
            y, = struct.unpack("<i", nds.read(at + Y, 4))
            ok = abs(y / TILE - word) <= NEAR
            bad += not ok
            print("ok  " if ok else "FAIL", f"zone {zone} person {who} at", (nds.u32(at + X), nds.u32(at + Z)), "word", word,
                  "height in tiles", y / TILE)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
