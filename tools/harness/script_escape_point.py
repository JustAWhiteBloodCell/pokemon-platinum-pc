"""Command 693, setting the escape point (script-commands/600-699.md, Command 693), from the house state of script_commands.py: as
the test-bed script's 73 starts, the script after 73 is rewritten to `693 Z X Y` and a cry (for variables, `40` into
0x8004-0x8006 first), and save section 6's record 4 (+ 0x50, 5 words) is read as the cry comes. Section n lies at the
save (block 0 - 0x14) + 0x14 + the word at save + 0x2002C + 16 x n. Checked, each from a fresh load:
- the record becomes (Z, 0xFFFFFFFF, X, Y, 1) for the ROM's two uses, (33, 58, 714) and (266, 762, 714);
- Z, X and Y are values: the same with them in 0x8004-0x8006;
- the cry comes in 73's frame.
The explainer named the routine and the record. About 1 min. usage: run.sh script_escape_point.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION, RECORD, WORDS = 6, 0x50, 5
ESCAPE, SET_NUMBER, CRY = 693, 40, 76
VARIABLES = (0x8004, 0x8005, 0x8006)
NO_WARP, FACING = 0xFFFFFFFF, 1
USES = [(33, 58, 714), (266, 762, 714)]


def ran(nds: Nds, zxy: tuple, variables: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []
    record = [0]

    def on73(addr, size):
        if not done:
            done.append(1)
            record[0] = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION) + RECORD
            got["at"] = frame[0]
            if variables:
                run = b"".join(words(SET_NUMBER, v, x) for v, x in zip(VARIABLES, zxy)) + words(ESCAPE, *VARIABLES)
            else:
                run = words(ESCAPE, *zxy)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, 1, 0, 2))

    def on_cry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["record"] = [nds.u32(record[0] + 4 * k) for k in range(WORDS)]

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
    failed = 0
    for zxy, variables in [(u, False) for u in USES] + [(USES[1], True)]:
        z, x, y = zxy
        got = ran(nds, zxy, variables)
        ok = got.get("record") == [z, NO_WARP, x, y, FACING] and got.get("cry") == got.get("at")
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 693 {zxy}{' in 0x8004-0x8006' if variables else ''}: record 4 is "
              f"({z}, -1, {x}, {y}, 1) in 73's frame" + ("" if ok else f": {got}"), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
