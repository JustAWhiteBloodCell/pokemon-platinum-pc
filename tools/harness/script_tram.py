"""Commands 526 and 528, the Great Marsh tram's map block and its stop (script-commands/500-599.md, Commands 526 and
528), from
the house state of script_commands.py: as the test-bed script's 73 starts, save section 10's map block (+ 0x700, 0x28
bytes) is filled with 0x55 and given a kind word and a stop word (+ 4), and the script after 73 is rewritten to the
command and a cry. Section n lies at the save (block 0 - 0x14) + 0x14 + the word at save + 0x2002C + 16 x n. Checked,
each from a fresh load:
- 526 with kind 7 in the block clears its first 0x24 bytes and writes kind 6 and stop 2; with kind 6 and stop 1 it
  changes nothing;
- `528 X 0x800C` gives 5 when the stop is X and 6 otherwise, for stops and X 0 to 2; X is as written (0x8004
  holding 1 is read as 0x8004);
- each goes on in its own frame.
The explainer named the routines and the zones (504-509, the Great Marsh). About 1 min. usage: run.sh script_tram.py
ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION, BLOCK, BLOCK_SIZE, CLEARED = 10, 0x700, 0x28, 0x24
TRAM_KIND, OTHER_KIND, STARTING_STOP, FILL = 6, 7, 2, 0x55
SET_UP, TRAM_AT, CRY, ANSWER = 526, 528, 76, 0x800C
AT_STOP, NOT_AT_STOP = 5, 6


def block(nds: Nds) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION) + BLOCK


def ran(nds: Nds, script: bytes, kind: int, stop: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        nds.write(block(nds), bytes([FILL]) * BLOCK_SIZE)
        nds.write(block(nds), struct.pack("<II", kind, stop))
        got["at"] = frame[0]
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(14):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    got["block"] = nds.read(block(nds), BLOCK_SIZE)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    set_up = words(SET_UP, CRY, 1, 0, 2)
    got = ran(nds, set_up, OTHER_KIND, 0)
    want = struct.pack("<II", TRAM_KIND, STARTING_STOP) + bytes(CLEARED - 8) + bytes([FILL]) * (BLOCK_SIZE - CLEARED)
    check("526 makes another kind's block the tram's at stop 2", got["block"] == want and got["cry"][0] == got["at"],
          got["block"].hex())
    got = ran(nds, set_up, TRAM_KIND, 1)
    want = struct.pack("<II", TRAM_KIND, 1) + bytes([FILL]) * (BLOCK_SIZE - 8)
    check("526 keeps the tram's own block", got["block"] == want, got["block"].hex())
    for stop in range(3):
        for x in range(3):
            got = ran(nds, struct.pack("<HHH", TRAM_AT, x, ANSWER) + words(CRY, ANSWER, 0, 2), TRAM_KIND, stop)
            want = (got["at"], AT_STOP if x == stop else NOT_AT_STOP)
            check(f"528 {x} at stop {stop}", got.get("cry") == want, got.get("cry"))
    got = ran(nds, words(40, 0x8004, 1) + struct.pack("<HHH", TRAM_AT, 0x8004, ANSWER) + words(CRY, ANSWER, 0, 2),
              TRAM_KIND, 1)
    check("528's stop is as written", got.get("cry", (0, 0))[1] == NOT_AT_STOP, got.get("cry"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
