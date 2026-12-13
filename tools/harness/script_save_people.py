"""Command 690, the map's people into save section 11 (script-commands/600-699.md, Command 690), from the house state of
script_commands.py: as the test-bed script's 73 starts, section 11 in RAM (block 0 + 0x2858, 64 records of 0x50) is
cleared, and the script after 73 is rewritten to 690 and a cry. Checked: at the cry, the section holds a record in use
(bit 0 of its u32 at + 0) for each person in the field, the player's (kind 1 at + 9, id 0xFF at + 8) among them at
the player's tile (+ 0x26 and + 0x2A), and zeros after; 690 and the cry run in the frame of 73's start. The explainer
named the routines. About 10 s. usage: run.sh script_save_people.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PEOPLE = 0x0227E1B0 + 0x2858
RECORDS, RECORD, IN_USE, PLAYER_KIND, PLAYER_ID = 64, 0x50, 1, 1, 0xFF
SAVE_PEOPLE, CRY = 690, 76


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        if "start" not in got:
            got["start"] = frame[0]
            nds.write(PEOPLE, bytes(RECORDS * RECORD))
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(SAVE_PEOPLE) + words(CRY, 0x4000, 0, 2))

    def cried(addr, size):
        if "cried" not in got:
            got["cried"] = frame[0]
            got["people"] = nds.read(PEOPLE, RECORDS * RECORD)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cried}
    for a, fn in hooks.items():
        nds.hook("exec", a, fn)
    nds.hold("a")
    for i in range(30):
        if "cried" in got:
            break
        if i == 4:
            nds.hold()
        nds.run(1)
        frame[0] += 1
    for a in hooks:
        nds.hook("exec", a, None)
    failed = 0

    def check(name, ok, why=""):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {why}"), flush=True)

    people = got.get("people")
    check("the cry ran", people is not None)
    if people is None:
        return 1
    records = [people[i * RECORD:(i + 1) * RECORD] for i in range(RECORDS)]
    used = [r for r in records if struct.unpack_from("<I", r)[0] & IN_USE]
    n = len(used)
    check(f"{n} records in use, first, then zeros", n > 1 and all(r == bytes(RECORD) for r in records[n:])
          and records[:n] == used, n)
    player = [r for r in used if r[9] == PLAYER_KIND]
    tile = tuple(struct.unpack_from("<H", player[0], at)[0] for at in (0x26, 0x2A)) if player else None
    check(f"one player's record, id 0xFF, at x and z {tile}", len(player) == 1 and player[0][8] == PLAYER_ID,
          player[0][:16].hex() if player else None)
    check("690 and the cry in 73's frame", got["cried"] == got["start"], (got["start"], got["cried"]))
    for r in used:
        x, y, z = struct.unpack_from("<HHH", r, 0x26)
        print(f"     id {r[8]:#x} kind {r[9]} at {x}, {z}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
