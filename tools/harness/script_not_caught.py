"""Command 700, whether the last battle's result is not 4 (script-commands/700-799.md, Command 700), from the house
state of
script_commands.py, as script_commands.outcome runs 236 and 237: `700 0x8004` and a cry of 0x8004 after the test-bed
script's 73, with the event environment's word + 0x0C (the last battle's result) set as 700 starts. Checked, each from
a fresh load:
- results 0, 1, 2, 3 and 5 give 1, and 4 gives 0;
- the cry comes a frame after 700's: the script stops for a frame.
The explainer named the routine. About 1 min. usage: run.sh script_not_caught.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

NOT_CAUGHT, CRY, ANSWER = 700, 76, 0x800C
RESULT = sc.ENVIRONMENT + 0x0C


def frames(nds: Nds) -> tuple:
    """700's frame and the cry's (frame, answer), with the result word left as the state has it."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(NOT_CAUGHT, ANSWER, CRY, ANSWER, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, NOT_CAUGHT): lambda a, n: got.setdefault("cmd", frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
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
    return got.get("cmd"), got.get("cry")


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for result in range(6):
        got = sc.outcome(nds, NOT_CAUGHT, result)
        want = [0 if result == 4 else 1]
        failed += got != want
        print(f"{'ok  ' if got == want else 'FAIL'} 700 with result {result}: {got} (want {want})", flush=True)
    cmd, cry = frames(nds)
    ok = cmd is not None and cry is not None and cry[0] == cmd + 1
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} the cry comes a frame after 700: {cmd} {cry}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
