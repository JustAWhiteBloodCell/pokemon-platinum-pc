"""Command 304, a word into record 0 of save section 14 (script-commands/300-399.md, Command 304), from the house state
of script_commands.py: as the test-bed script's 73 starts, record 0 (section 14 at block 0 + 0x4644, 0x74 bytes) is
written, in use (its first u32 0x2345 or 0x1234) or not (0, 0x2344), with its block at + 0x40 set to four known u16s,
and the script after 73 is rewritten to `304 v` and a cry. Checked, each from a fresh load: after 304, + 0x40 is
0xFFFF, + 0x42 unchanged, + 0x44 v and + 0x46 0xFFFF; the rest of the record and record 1 are unchanged; the script
goes on to the cry. The game writes the word whether record 0 is in use or not; the explainer named the routines.
About 30 s. usage: run.sh script_gift_word.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS = 0x0227E1B0 + 0x4644
RECORD, BLOCK_AT, NONE = 0x74, 0x40, 0xFFFF
WORD, CRY = 304, 76


def ran(nds: Nds, mark: int, v: int):
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, done = {}, []
    record = bytearray(range(RECORD))
    record[0:4] = struct.pack("<I", mark)
    record[BLOCK_AT:BLOCK_AT + 8] = struct.pack("<4H", 0x1111, 0x2222, 0x3333, 0x4444)
    two = bytes(record) * 2

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(RECORDS, two)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WORD, v) + words(CRY, 0x4000, 0, 2))

    def cried(addr, size):
        got.setdefault("cried", nds.read(RECORDS, 2 * RECORD))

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
    for a in hooks:
        nds.hook("exec", a, None)
    return two, got.get("cried")


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for mark, v in [(0x2345, 0x123), (0x1234, 0x123), (0x2345, 0), (0x2345, 0xFFFF), (0x2345, 0x1A2B), (0, 0x123),
                    (0x2344, 0x55)]:
        before, after = ran(nds, mark, v)
        want = bytearray(before)
        want[BLOCK_AT:BLOCK_AT + 8] = struct.pack("<4H", NONE, 0x2222, v, NONE)
        ok = after is not None and after == bytes(want)
        failed += not ok
        got = after[BLOCK_AT:BLOCK_AT + 8].hex() if after else None
        print(f"{'ok  ' if ok else 'FAIL'} 304 {v:#x} with record 0 marked {mark:#x}" + ("" if ok else f": {got}"),
              flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
