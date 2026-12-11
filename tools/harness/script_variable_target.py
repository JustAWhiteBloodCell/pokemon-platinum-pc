"""Command 651, an event variable against its target (script-commands/600-699.md, Command 651), from the house state of
script_commands.py: as the test-bed script's 73 starts, saved variable 0x4043 + N is written (in the saved block) and
the script after 73 is rewritten to `651 N 0x4080` and a cry; 0x4080 is read as the cry comes. Checked, each from a
fresh load:
- N 0 to 3 with the variable at its target (4617, 4370, 4387 and 4355, the ARM9's table at 0x020EFA7C): 1;
- the same with the variable one past its target, and at 0: 0;
- the cry comes in 73's frame: 651 goes on at once.
The explainer named the routines and the table. About 1 min. usage: run.sh script_variable_target.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TARGETS = [4617, 4370, 4387, 4355]
FIRST, TABLE, COMPARE, CRY = 0x4043, 0x020EFA7C, 651, 76


def ran(nds: Nds, n: int, held: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            got["at"] = frame[0]
            nds.write(sc.BLOCK + 2 * (FIRST + n - 0x4000), struct.pack("<H", held))
            nds.write(sc.BLOCK + 2 * (sc.LEFT_SIGN - 0x4000), struct.pack("<H", 0xBEEF))
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      struct.pack("<HBH", COMPARE, n, sc.LEFT_SIGN) + words(CRY, 1, 0, 2))

    def on_cry(addr, size):
        if "cry" not in got:
            got["cry"], got["out"] = frame[0], nds.u16(sc.BLOCK + 2 * (sc.LEFT_SIGN - 0x4000))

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
    failed = 0
    table = [nds.u16(TABLE + 2 * n) for n in range(len(TARGETS))]
    ok = table == TARGETS
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} the table at {TABLE:#x}: {TARGETS}" + ("" if ok else f": {table}"), flush=True)
    for n, target in enumerate(TARGETS):
        for held, want in ((target, 1), (target + 1, 0), (0, 0)):
            got = ran(nds, n, held)
            ok = got.get("out") == want and got.get("cry") == got.get("at")
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} 651 {n} with {FIRST + n:#x} at {held}: {want}, in 73's frame"
                  + ("" if ok else f": {got}"), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
