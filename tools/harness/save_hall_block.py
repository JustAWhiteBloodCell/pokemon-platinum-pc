"""The extra save block 1, which Command 805 counts (docs/re/saves.md, Extra block 1).

From the house state of script_commands.py with a fresh battery copied from field_timing, as the test-bed script's 73
starts its script is rewritten to 726 (make the extra save data), `40 0x800C 7`, `805 0x800C` and a cry of 0x800C.
Checked:
- 726 writes block 1's copies to the battery at 0x23000 and 0x63000: 0xBA0 bytes of data and a 16-byte footer with the
  magic 0x20060623, size 0xBA0, id 1 and a CRC-16 of the copy up to the CRC that holds;
- each copy's data starts with a u32 key equal to the word save section 10 keeps for it in RAM, at + 0x75C for the copy
  at 0x23000 and + 0x770 for the one at 0x63000 (both 0xFFFFFFFF in a new block, so this does not tell the two
  apart); the rest of the data is 0, and 805 gives 0;
- with the copy in RAM that 805 reads (r1 of the cell reader 0x020308BC) given, as the first read starts, 1 in cell 492
  of column 0 (+ 0x004 + 2 x 492), 7 in cell 0 of column 2 (+ 0x7C0) and 9999 in cell 24 of column 1 (+ 0x3E2 + 2 x
  24), 805 gives 3: cell n is species n + 1's;
- with 1 in cell 493 of each column, which no species reads, 805 gives 0.
The explainer named the routines and the layout. usage: run.sh save_hall_block.py ROM
"""
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION = 10
KEYS = (0x75C, 0x770)
COPIES, DATA, FOOTER, MAGIC, BLOCK_ID = (0x23000, 0x63000), 0xBA0, 0x10, 0x20060623, 1
MAKE, SET_NUMBER, COUNT, CRY, ANSWER = 726, 40, 805, 76, 0x800C
CELL = 0x020308BC
COLUMNS = (0x004, 0x3E2, 0x7C0)
FOLDER = ROOT / ".harness" / "battery" / "hall_block"


def crc16(data: bytes) -> int:
    c = 0xFFFF
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def fresh(rom: str) -> tuple[Nds, Path]:
    shutil.rmtree(FOLDER, ignore_errors=True)
    shutil.copytree(ROOT / ".harness" / "battery" / "field_timing", FOLDER)
    dsv = next((FOLDER / "desmume").glob("*.dsv"))
    return Nds(rom, jit=False, battery=FOLDER), dsv


def ran(nds: Nds, cells: dict[int, int]) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, done = {"reads": 0}, []

    def on73(addr, size):
        if not done:
            done.append(1)
            got["section"] = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION)
            run = words(MAKE) + words(SET_NUMBER, ANSWER, 7) + words(COUNT, ANSWER)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, ANSWER, 0, 2))

    def on_cell(addr, size):
        got["reads"] += 1
        if got["reads"] == 1:
            for at, value in cells.items():
                nds.write(nds.register("r1") + at, struct.pack("<H", value))

    hooks = {sc.handler(nds, 73): on73, CELL: on_cell, sc.CRY: lambda a, n: got.setdefault("cry", nds.register("r0"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(900):
        if "cry" in got:
            break
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    got["keys"] = [nds.u32(got["section"] + k) for k in KEYS]
    return got


def main() -> int:
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print("ok  " if ok else "FAIL", name + ":", got, flush=True)

    nds, dsv = fresh(sys.argv[1])
    got = ran(nds, {})
    nds.run(120)
    chip = dsv.read_bytes()
    for i, at in enumerate(COPIES):
        copy = chip[at:at + DATA + FOOTER]
        magic, counter, size = struct.unpack_from("<III", copy, DATA)
        block, crc = struct.unpack_from("<HH", copy, DATA + 12)
        check(f"copy at {at:#x}: footer", (magic, size, block, crc) == (MAGIC, DATA, BLOCK_ID, crc16(copy[:DATA + 14])),
              (hex(magic), counter, hex(size), block, hex(crc)))
        key = struct.unpack_from("<I", copy, 0)[0]
        check(f"copy at {at:#x}: key = section 10 + {KEYS[i]:#x}, the rest 0",
              key == got["keys"][i] and not any(copy[4:DATA]), (hex(key), [hex(k) for k in got["keys"]]))
    check("805 gives 0", got.get("cry") == 0, got.get("cry"))
    got = ran(nds, {COLUMNS[0] + 2 * 492: 1, COLUMNS[2]: 7, COLUMNS[1] + 2 * 24: 9999})
    check("cells 492 of column 0, 0 of column 2 and 24 of column 1: 805 gives 3", got.get("cry") == 3, got.get("cry"))
    got = ran(nds, {COLUMNS[0] + 2 * 493: 1, COLUMNS[1] + 2 * 493: 1, COLUMNS[2] + 2 * 493: 1})
    check("cell 493 of each column: 805 gives 0", got.get("cry") == 0, got.get("cry"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
