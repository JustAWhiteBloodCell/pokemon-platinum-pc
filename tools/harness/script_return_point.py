"""Command 283, a return point (script-commands/200-299.md, Command 283), from the house state of script_commands.py:
as the
test-bed script's 73 starts, the script after 73 is rewritten to `283 zone warp x z direction` (five values) and a cry,
and save section 6 + 0x3C (0x14 bytes) is read as 73 starts and as the cry comes. Section n lies at the save (block 0
- 0x14) + 0x14 + the word at save + 0x2002C + 16 x n. Checked, each from a fresh load:
- `283 11 2 18 2 1` (its first use, file 18): the record becomes the five as u32 words, and nothing else in the
  section changes;
- the same five through 0x8004-0x8008: the operands are values;
- the cry comes in 73's frame: 283 goes on at once.
The explainer named the routines and the record. About 30 s. usage: run.sh script_return_point.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION, RECORD, RECORD_SIZE, SECTION_READ = 6, 0x3C, 0x14, 0x100
RETURN_POINT, SET_NUMBER, CRY = 283, 40, 76
POINT = [11, 2, 18, 2, 1]
FIRST_TEMPORARY = 0x8004


def ran(nds: Nds, run: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done, base = {}, [0], [], [0]

    def on73(addr, size):
        if not done:
            done.append(1)
            base[0] = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION)
            got["at"], got["before"] = frame[0], nds.read(base[0], SECTION_READ)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, 1, 0, 2))

    def on_cry(addr, size):
        if "cry" not in got:
            got["cry"], got["after"] = frame[0], nds.read(base[0], SECTION_READ)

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
    variables = [FIRST_TEMPORARY + k for k in range(len(POINT))]
    setting = b"".join(words(SET_NUMBER, v, n) for v, n in zip(variables, POINT))
    failed = 0
    cases = [("as written", words(RETURN_POINT, *POINT)),
             ("through 0x8004-0x8008", setting + words(RETURN_POINT, *variables))]
    for name, run in cases:
        got = ran(nds, run)
        if "cry" not in got:
            failed += 1
            print(f"FAIL 283 {name}: no cry", flush=True)
            continue
        want = bytearray(got["before"])
        want[RECORD:RECORD + RECORD_SIZE] = struct.pack("<5I", *POINT)
        ok = got["after"] == bytes(want) and got["cry"] == got["at"]
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 283 {name}: section {SECTION} + {RECORD:#x} holds {POINT} as words, nothing"
              " else changed, in 73's frame"
              + ("" if ok else f": {got['after'][RECORD:RECORD + RECORD_SIZE].hex()} {got['cry']} {got['at']}"),
              flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
