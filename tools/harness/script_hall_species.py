"""Command 805, the count of species with a record in the extra save data's chunk 0x20 (script-commands/800-899.md,
Command
805), from the house state of script_commands.py: as the test-bed script's 73 starts, the byte at save section 10 +
0x74D (727's bit) is written and the script after 73 is rewritten to `40 0x800C 7`, (726 first for some cases) `805
0x800C` and a cry of 0x800C. The chunk loader (0x020308A0) and the cell reader (0x020308BC) are hooked. Checked, each
from a fresh load:
- with the bit clear, 0 is written in 73's frame and nothing is loaded;
- with the bit set and no extra data made, chunk 0x20 is loaded (r1) and 0 written, the script going on a frame later;
- after 726 makes the data, the cell reader is called 1,479 times (493 species x 3), 0 is written, and the script goes
  on 2 frames after the load;
- the same, with 0x40 bytes of 1 written over the record (r1 of the first read) as the first read starts: the count is
  above 0.
The explainer named the routines. About 2 min. usage: run.sh script_hall_species.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION, BYTE = 10, 0x74D
COUNT, MAKE, SET_NUMBER, CRY, ANSWER = 805, 726, 40, 76, 0x800C
LOAD, CELL = 0x020308A0, 0x020308BC
CHUNK, SPECIES, COLUMNS, FILLED = 0x20, 493, 3, 0x40


def ran(nds: Nds, bit: int, make: bool = False, fill: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"cells": 0}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION) + BYTE, bytes([bit]))
            got["at"] = frame[0]
            run = words(SET_NUMBER, ANSWER, 7) + (words(MAKE) if make else b"") + words(COUNT, ANSWER)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, ANSWER, 0, 2))

    def on_cell(addr, size):
        got["cells"] += 1
        if fill and got["cells"] == 1:
            nds.write(nds.register("r1"), bytes([1]) * FILLED)

    hooks = {sc.handler(nds, 73): on73, CELL: on_cell,
             LOAD: lambda a, n: got.setdefault("load", (frame[0], nds.register("r1"))),
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(700):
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
    failed = 0

    def report(ok: bool, what: str, got: dict) -> None:
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {what}" + ("" if ok else f": {got}"), flush=True)
        failed += not ok

    got = ran(nds, 0)
    report(got.get("cry") == (got.get("at"), 0) and "load" not in got, "bit clear: 0 in 73's frame, nothing loaded", got)
    got = ran(nds, 1)
    report(got.get("load", (None, None))[1] == CHUNK and got.get("cry") == (got["load"][0] + 1, 0),
           "bit set, no data made: chunk 0x20 loaded, 0 a frame later", got)
    got = ran(nds, 0, make=True)
    report("load" in got and got["cells"] == SPECIES * COLUMNS and got.get("cry") == (got["load"][0] + 2, 0),
           f"726 first: {SPECIES * COLUMNS} cells read, 0, 2 frames after the load", got)
    got = ran(nds, 0, make=True, fill=True)
    report(got.get("cry", (None, 0))[1] > 0, f"726 first, the record filled: a count above 0 ({got.get('cry')})", got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
