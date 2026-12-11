"""Commands 514 and 795, a Great Marsh visit's start and end and its catches (script-commands/500-599.md, Commands 514 and 795),
from the house state of script_commands.py: as the test-bed script's 73 starts, save section 6's balls (+ 0x98) and
steps (+ 0x96) are set to 7 and 5, the 8 bytes at save section 27 + 0xB80 to 55 66 77 88 99 AA BB and a catch count,
and flag 0x967 to the other of what 514 should leave; the script after 73 is rewritten to the command and a cry. Section
n lies at the save (block 0 - 0x14) + 0x14 + the word at save + 0x2002C + 16 x n. Checked, each from a fresh load:
- `514 0`: 30 balls, 0 steps, record byte 0 = 1 and byte 7 = 0, the rest kept, flag 0x967 set;
- `514 1`: 0 balls, 0 steps, the record kept, flag 0x967 cleared;
- `514 2`: nothing changes;
- `795 0x800C` gives record byte 7 (0, 1, 3 and 200);
- each goes on in its own frame (the cry comes in it).
The explainer named the fields. About 1 min. usage: run.sh script_marsh.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
FIELD, RECORDS = 6, 27  # save sections
STEPS, BALLS, RECORD = 0x96, 0x98, 0xB80
MARSH_FLAG = 0x967
FLAG_BYTE = sc.BLOCK + 0x240 + MARSH_FLAG // 8
VISIT_MARSH, MARSH_CATCHES, CRY, ANSWER = 514, 795, 76, 0x800C
SET_STEPS, SET_BALLS, SET_RECORD = 5, 7, bytes([0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB])


def section(nds: Nds, n: int) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)


def marsh(nds: Nds) -> tuple:
    field = section(nds, FIELD)
    flag = nds.read(FLAG_BYTE, 1)[0] >> (MARSH_FLAG % 8) & 1
    return nds.u16(field + BALLS), nds.u16(field + STEPS), nds.read(section(nds, RECORDS) + RECORD, 8), flag


def ran(nds: Nds, script: bytes, flag: int, catches: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        nds.write(section(nds, FIELD) + STEPS, struct.pack("<HH", SET_STEPS, SET_BALLS))
        nds.write(section(nds, RECORDS) + RECORD, SET_RECORD + bytes([catches]))
        bit, byte = 1 << MARSH_FLAG % 8, nds.read(FLAG_BYTE, 1)[0]
        nds.write(FLAG_BYTE, bytes([byte | bit if flag else byte & ~bit & 0xFF]))
        got["at"] = frame[0]
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(16):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    got["marsh"] = marsh(nds)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    kept = SET_RECORD + bytes([3])
    visits = [(0, 0, (30, 0, bytes([1]) + SET_RECORD[1:] + bytes([0]), 1)),
              (1, 1, (0, 0, kept, 0)), (2, 1, (SET_BALLS, SET_STEPS, kept, 1))]
    failed = 0
    for mode, flag, want in visits:
        got = ran(nds, struct.pack("<HB", VISIT_MARSH, mode) + words(CRY, 1, 0, 2), flag, 3)
        ok = got["marsh"] == want and got.get("cry", (None,))[0] == got["at"]
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 514 {mode}: {got} (want {want})", flush=True)
    for catches in (0, 1, 3, 200):
        got = ran(nds, words(MARSH_CATCHES, ANSWER, CRY, ANSWER, 0, 2), 0, catches)
        ok = got.get("cry") == (got["at"], catches)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 795 with {catches} catches: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
