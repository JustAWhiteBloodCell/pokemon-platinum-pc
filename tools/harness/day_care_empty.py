"""What the game's Day Care takes for an empty slot (script-commands/400-499.md, The Day Care; saves.md, The Day Care),
from the house state of script_commands.py: as 366 starts, both slots are written, and its value goes to a variable.
- both an empty entry as the game keeps it, encrypted from checksum 0: 366 gives 0;
- both plain zeros, as our saves had them, and the same with the mark the game leaves on them (4 at + 4): 366 gives 3,
  two Pokémon, and each slot has the mark after;
- a mended slot 0 beside zeros in slot 1: 366 gives 2;
- used: a Turtwig given (150), left (432) and taken back (420) from empty slots: both slots are the empty entry again.
With DIR, the slots as they are while the Turtwig is left, and after, go to DIR/left.bin and DIR/taken.bin.
About 15 s. usage: run.sh day_care_empty.py ROM [DIR]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_day_care as dc  # noqa: E402
import script_teach_move as tm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ENTRY, MARK_AT, MARK = 0x88, 4, 4
EMPTY = bytes(8) + struct.pack("<64H", *tm.crypt([0] * 64, 0))
ZEROS = bytes(ENTRY)
MARKED = ZEROS[:MARK_AT] + bytes([MARK]) + ZEROS[MARK_AT + 1:]
# name: (the two slots, 366's value, the marks after)
CASES = {"empty": ((EMPTY, EMPTY), 0, (0, 0)), "zeros": ((ZEROS, ZEROS), 3, (MARK, MARK)),
         "marked": ((MARKED, MARKED), 3, (MARK, MARK)), "one mended": ((EMPTY, ZEROS), 2, (0, MARK))}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    script = words(dc.COUNT, dc.R) + words(dc.CRY, dc.TURTWIG, 0) + words(dc.END)
    for name, (slots, want, marks) in CASES.items():
        def write(n: Nds, _got: dict, slots=slots) -> bool:
            for i, slot in enumerate(slots):
                n.write(dc.DAY_CARE + dc.SLOT * i, slot)
            return True

        got = dc.ran(nds, script, {dc.COUNT: write})
        after = tuple(nds.u16(dc.DAY_CARE + dc.SLOT * i + MARK_AT) for i in range(2))
        ok = "cry" in got and got["vars"][0] == want and after == marks
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: 366 gives {got['vars'][0]}, + 4 is {after} after", flush=True)

    def slots_now(n: Nds) -> bytes:
        return n.read(dc.DAY_CARE, 2 * dc.SLOT)

    def write_empty(n: Nds, _got: dict) -> bool:
        for i in range(2):
            n.write(dc.DAY_CARE + dc.SLOT * i, EMPTY)
        return True

    used = (words(dc.GIVE, dc.TURTWIG, 5, 0, dc.R) + words(dc.LEAVE, 0xEEEE) + words(dc.COUNT, dc.R + 1)
            + words(dc.TAKE, dc.R + 2, 0) + words(dc.COUNT, dc.R + 3) + words(dc.CRY, dc.TURTWIG, 0) + words(dc.END))
    got = dc.ran(nds, used, {dc.GIVE: write_empty, dc.TAKE: lambda n, got: got.setdefault("left", slots_now(n))})
    left, taken = got.get("left", b""), slots_now(nds)
    ok = ("cry" in got and got["vars"][1] == 2 and got["vars"][3] == 0 and left[:ENTRY] != EMPTY
          and all(taken[dc.SLOT * i:dc.SLOT * i + ENTRY] == EMPTY for i in range(2)))
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} used: 366 gives {got['vars'][1]}, then {got['vars'][3]}; the slots after are "
          f"{'empty entries' if taken[:ENTRY] == EMPTY else taken[:16].hex()}", flush=True)
    if len(sys.argv) > 2:
        for name, slots in (("left", left), ("taken", taken)):
            (Path(sys.argv[2]) / f"{name}.bin").write_bytes(slots)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
