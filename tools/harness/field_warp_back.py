"""Warps that lead back (field-movement.md, Warps that lead back), from the house state of script_commands.py: as the
test-bed script's 73 starts, the script after 73 is rewritten to `190` to the TV station's floor zone 11, tile (18, 4)
facing up, a cry and the end. Then up is held into the floor's lift door (warp 2 at (18, 3), into car zone 18), and
in the car down is held onto its exit, the warp of zone 0xFFF and arrival 0x100. Checked, each from a fresh load:
- after the door: save section 6's record 3 (+ 0x3C) is record 1 (+ 0x14): zone 11, warp 2, (18, 3), facing up;
- out of the car: back in zone 11 on the door's tile and stepped out of it, (18, 4) facing down, record 3 unchanged;
- with record 3 set in the car to zone 11, warp 0: on zone 11's warp 0 tile (9, 18) and stepped out, (9, 19);
- with record 3 set to zone 11, no warp (-1), tile (12, 8), facing down: where the player lands is printed (it was
  (0, 1), not the record's tile).
About 3 min. usage: run.sh field_warp_back.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FIELD = 0x80  # the script context's field system
LOCATION = 0x1C  # the field system's location record: zone at + 0, tile x at + 8, z at + 0xC
# The save's section table (saves.md): the save at u32 SAVE_POINTER, a row of 16 bytes per section from + 0x20024 with
# its offset at + 0x2002C; a section's bytes from + 0x14 + offset.
SAVE_POINTER, BLOCKS, SECTION_NUMBER, SECTION_OFFSET, SECTION_ROW = 0x021C0794, 0x14, 0x20024, 0x2002C, 0x10
LOCATIONS_SECTION, RECORD_SIZE = 6, 0x14
FLOOR, CAR, DOOR_X, DOOR_Z = 11, 18, 18, 3
UP, DOWN = 0, 1
NO_WARP = 0xFFFFFFFF
SETTLE = 120  # frames after a map change before a record is read


def record(nds: Nds, n: int) -> tuple:
    save = nds.u32(SAVE_POINTER)
    row = save + LOCATIONS_SECTION * SECTION_ROW
    assert nds.u32(row + SECTION_NUMBER) == LOCATIONS_SECTION
    section = save + BLOCKS + nds.u32(row + SECTION_OFFSET)
    return struct.unpack("<5I", nds.read(section + RECORD_SIZE * n, RECORD_SIZE))


def put_record(nds: Nds, n: int, words5: tuple) -> None:
    save = nds.u32(SAVE_POINTER)
    section = save + BLOCKS + nds.u32(save + LOCATIONS_SECTION * SECTION_ROW + SECTION_OFFSET)
    nds.write(section + RECORD_SIZE * n, struct.pack("<5I", *words5))


def ride(nds: Nds, set_back: tuple | None) -> dict:
    """Through the floor's lift door and out of the car; `set_back` replaces record 3 in the car first."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    field, cried = [], []

    def on73(addr, size):
        field.append(nds.u32(nds.register("r0") + FIELD))
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(190, FLOOR, 0, DOOR_X, DOOR_Z + 1, UP) + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: cried.append(1)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(600):
        if f == 4:
            nds.hold()
        nds.run(1)
        if cried:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    zone = lambda: nds.u32(nds.u32(field[0] + LOCATION))  # noqa: E731
    out = {"floor": zone()}
    nds.run(SETTLE)

    def until(key: str, wanted: int) -> bool:
        nds.hold(key)
        for _ in range(400):
            nds.run(1)
            if zone() == wanted:
                nds.hold()
                nds.run(SETTLE)
                return True
        nds.hold()
        return False

    out["in"] = until("up", CAR)
    out["record1"], out["record3"] = record(nds, 1), record(nds, 3)
    if set_back:
        put_record(nds, 3, set_back)
    out["out"] = until("down", FLOOR)
    out["tile"] = tuple(nds.u32(sc.PLAYER_RECORD + o) for o in (0x64, 0x6C, 0x28))
    out["after3"] = record(nds, 3)
    return out


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    bad = 0

    def check(name, ok, got):
        nonlocal bad
        bad += 0 if ok else 1
        print(("ok   " if ok else "FAIL ") + name + ": " + repr(got))

    door = (FLOOR, 2, DOOR_X, DOOR_Z, UP)
    got = ride(nds, None)
    check("into the car: record 3 is record 1, the door", got["floor"] == FLOOR and got["in"]
          and got["record3"] == got["record1"] == door, got)
    check("out of the car: out of the door, record 3 kept",
          got["out"] and got["after3"] == door and got["tile"] == (DOOR_X, DOOR_Z + 1, DOWN), got)
    got = ride(nds, (FLOOR, 0, 0, 0, UP))
    check("record 3 at warp 0: out of warp 0's tile", got["out"] and got["tile"] == (9, 19, DOWN), got)
    got = ride(nds, (FLOOR, NO_WARP, 12, 8, DOWN))
    print("     record 3 with no warp, tile (12, 8): out at", got["tile"], "in", "zone 11" if got["out"] else "the car")
    print("all ok" if bad == 0 else f"{bad} failed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
