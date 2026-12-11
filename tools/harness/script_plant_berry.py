"""Command 387, planting a berry (script-commands/300-399.md, Command 387), from the house state of
script_commands.py: as the
test-bed script's 73 starts, the script after 73 is rewritten to `40 0x8000 150`, `387 item` and a cry, and the save
(block 0 - 0x14 on, 0x20100 bytes) is read as 73 starts and as the cry comes. The person the script runs for (mom,
there) stands in for the tree. Checked, each from a fresh load, for item 149 and for 0x8000 (holding 150):
- outside save section 20 (the game records, kept encrypted), the only bytes that change are one 14-byte record:
  berry item - 148 (+ 0), stage 1 (+ 1), the u16 180 (+ 2), zeros (+ 4 to + 9), 100 (+ 0xA), 5 (+ 0xB), its byte
  + 0xC kept, and 1 (+ 0xD);
- the item is a value;
- the cry comes in 73's frame: 387 goes on at once.
The explainer named the routines and the record. About 1 min. usage: run.sh script_plant_berry.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE, SIZE = 0x0227E1B0 - 0x14, 0x20100
RECORDS_SECTION = 20
SET_NUMBER, PLANT, CRY = 40, 387, 76
FIRST_BERRY_ITEM, RECORD = 148, 14
GROWTH, MOISTURE, FIVE = 180, 100, 5


def ran(nds: Nds, item: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            got["at"], got["before"] = frame[0], nds.read(SAVE, SIZE)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(SET_NUMBER, 0x8000, 150, PLANT, item, CRY, 1, 0, 2))

    def on_cry(addr, size):
        if "cry" not in got:
            got["cry"], got["after"] = frame[0], nds.read(SAVE, SIZE)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: on_cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        if "cry" in got:
            break
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    offsets = sorted(nds.u32(SAVE + 0x2002C + 16 * n) for n in range(32))
    start = nds.u32(SAVE + 0x2002C + 16 * RECORDS_SECTION)
    end = min(o for o in offsets if o > start)
    failed = 0
    for item, berry in ((149, 1), (0x8000, 2)):
        got = ran(nds, item)
        if "cry" not in got:
            failed += 1
            print(f"FAIL 387 {item:#x}: no cry", flush=True)
            continue
        b, a = got["before"], got["after"]
        changed = [i for i in range(SIZE) if b[i] != a[i] and not start + 0x14 <= i < end + 0x14]
        first = changed[0] if changed else 0
        rec = a[first:first + RECORD]
        want = bytes([berry, 1]) + struct.pack("<H", GROWTH) + bytes(6) + bytes([MOISTURE, FIVE, b[first + 0xC], 1])
        ok = bool(changed) and changed[-1] < first + RECORD and rec == want and got["cry"] == got["at"]
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 387 {item:#x}: one tree record, berry {berry}, stage 1, {GROWTH}, moisture"
              f" {MOISTURE}, in 73's frame" + ("" if ok else f": {[hex(i) for i in changed[:8]]} {rec.hex()}"),
              flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
