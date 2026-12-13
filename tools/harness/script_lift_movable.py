"""Command 605 (script-commands/600-699.md, Command 605), from the house state of script_commands.py, run as
script_lift_ride.py runs 603: as the test-bed script's 73 starts, the script after 73 is rewritten to `40 0x4081 0x77`,
a warp (190) onto a lift's tile, whose level script runs 603, 604 0-2 times, `605 0x4081`, a cry and 2. Read at the end:
0x4081 and save section 10's map block (+ 0x700: kind, floor +4, row +6, the u32 at +8). Checked:
- Iron Island (zone 291) from (11, 23) and (11, 26), with 0, 1 or 2 rides: + 8 is 1 and 0x4081 is 1;
- the League (zone 176) from (8, 15) (floor 0), with 0 or 1 ride: + 8 is 1 and 0x4081 1;
- zone 176 from (8, 16) (floor 1, where the one-way lift stays), with 0 or 1 ride: + 8 is 0 and 0x4081 0;
- with no lift, the block's kind 7 written by hand and + 8 set to 0, 1, 0x10000 and 0x80000000: 0x4081 is 0, then 1;
- each goes on in its frame (the cry comes when the rides end).
About 1 min. usage: run.sh script_lift_movable.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE_POINTER, TABLE, ENTRY, DATA = 0x021C0794, 0x2002C, 16, 0x14
MAP_BLOCK, LIFT_KIND, SECTION = 0x700, 7, 10
VARIABLES = 0x0227E1B0 + 0xDAC
TARGET = 0x4081


def ran(nds: Nds, patch: bytes, plant=None) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    save = nds.u32(SAVE_POINTER)
    block = save + DATA + nds.u32(save + TABLE + ENTRY * SECTION) + MAP_BLOCK
    frame, got = [0], {}

    def on73(addr, size):
        if plant is not None:
            nds.write(block, struct.pack("<III", LIFT_KIND, 0, plant))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, TARGET, 0x77) + patch + words(605, TARGET) +
                  words(76, 25, 0) + words(2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(700):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return nds.u16(VARIABLES + 2 * (TARGET - 0x4000)), struct.unpack("<I", nds.read(block + 8, 4))[0], got.get("cry")


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got[:2] == want and got[2] is not None
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: 0x4081 {got[0]}, + 8 {got[1]:#x}, cry {got[2]}", flush=True)

    for zone, x, z, rides, want in ((291, 11, 23, 0, 1), (291, 11, 23, 2, 1), (291, 11, 26, 0, 1), (291, 11, 26, 1, 1),
                                    (176, 8, 15, 0, 1), (176, 8, 15, 1, 1), (176, 8, 16, 0, 0), (176, 8, 16, 1, 0)):
        check(f"zone {zone} from ({x}, {z}), {rides} rides", ran(nds, words(190, zone, 0, x, z, 0) + words(604) * rides),
              (want, want))
    for word in (0, 1, 0x10000, 0x80000000):
        check(f"kind 7 by hand, + 8 {word:#x}", ran(nds, b"", plant=word), (1 if word else 0, word))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
