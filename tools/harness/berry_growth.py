"""Berry patch growth with the clock (docs/design/berries.md, Growth), from the house state of script_commands.py:
patch record 0 (save section 10, block 0 + 0x20C4, 14 bytes) is written, the emulated clock is moved forward or back
(desmume_harness_fix_rtc: the RTC is a start time plus the frames run), and the field runs until the record changes.
Berry 1's data in itemtool/itemdata/nuts_data.narc gives H 3 (T = 180 minutes), D 15 and Y 1. Checked, in one run:
- a record of berry 1 at stage 1 with 1 minute left, moisture 100, 5 yield points and active, as found with the clock
  2 minutes on: stage 2 with 179 left (T less the minute past the stage), 2 leftover minutes;
- 60 minutes more: 119 left, moisture 85 (an hour's drying of 15), the leftover 2;
- the clock set back 60 minutes and the field run 30 s: no change;
- 600 minutes on from the set-back clock: stage 5 with 599 left (4 T held, less the 121 minutes past it), berries 3
  (Y times 3 yield points: the hours dry from moisture 0 cost 2), moisture 0; so the set-back time was stored, as
  119 + 2 T + 121 = 600, where counting from the clock before it would give 540;
- each change comes within the field's first second after the clock moves.
About 1 min. usage: run.sh berry_growth.py ROM
"""
import datetime
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_egg_waiting as ew  # noqa: E402
from nds import DEFAULT_RTC, ROOT, Nds  # noqa: E402

PATCHES, RECORD = 10, 14
FIELD_SECOND = 60


def fields(r: bytes) -> dict:
    left, leftover = struct.unpack_from("<HH", r, 2)
    return {"berry": r[0], "stage": r[1], "left": left, "leftover": leftover, "regrows": r[6],
            "berries": struct.unpack_from("<H", r, 8)[0], "moisture": r[0xA], "points": r[0xB], "mulch": r[0xC],
            "active": r[0xD]}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    record = ew.SAVE + 0x14 + nds.u32(ew.SAVE + 0x2002C + 16 * PATCHES)
    nds.write(record, bytes([1, 1]) + struct.pack("<HHHH", 1, 0, 0, 0) + bytes([100, 5, 0, 1]))
    start = datetime.datetime(*DEFAULT_RTC)
    failed = 0

    def moved(minutes: int, wait: int, want: dict) -> None:
        nonlocal failed
        t = start + datetime.timedelta(minutes=minutes)
        nds.lib.desmume_harness_fix_rtc(t.year, t.month, t.day, t.hour, t.minute, t.second)
        nds.run(wait)
        got = fields(nds.read(record, RECORD))
        ok = all(got[k] == v for k, v in want.items())
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} clock at +{minutes} min: {got}", flush=True)

    moved(2, FIELD_SECOND, {"stage": 2, "left": 179, "leftover": 2, "moisture": 100, "points": 5})
    moved(62, FIELD_SECOND, {"stage": 2, "left": 119, "leftover": 2, "moisture": 85, "points": 5})
    moved(2, 30 * FIELD_SECOND, {"stage": 2, "left": 119, "leftover": 2, "moisture": 85, "points": 5})
    moved(602, FIELD_SECOND, {"stage": 5, "left": 599, "berries": 3, "moisture": 0, "points": 3, "active": 1})
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
