"""Commands 659, 646, 647, 648 and 638, which read event variables (script-commands/600-699.md, Commands 659, 646,
647, 648 and
638), from the house state of script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73
is rewritten to `40 VARIABLE N`, the command into 0x800C, a cry of 0x800C and 2; the cry's species is the answer.
Checked, each from a fresh load:
- 659 with 0x4049 set to 0, 7 and 300: 0, 7 and 300 (it copies 0x4049); 646, 647 and
  648 the same with 0x4054, 0x4047 and 0x4048;
- 638 with 0x4042 set to 0, 4, 5 and 9: 0, 0, 1 and 1 (1 when 0x4042 is 5 or more);
- each answer comes in the command's frame.
The explainer named the routines. About 1 min. usage: run.sh script_event_counts.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SET_VARIABLE = 40
ANSWER = 0x800C
CASES = ((659, 0x4049, ((0, 0), (7, 7), (300, 300))), (646, 0x4054, ((0, 0), (3, 3), (300, 300))),
         (647, 0x4047, ((0, 0), (5, 5), (300, 300))), (648, 0x4048, ((0, 0), (6, 6), (300, 300))),
         (638, 0x4042, ((0, 0), (4, 0), (5, 1), (9, 1))))


def ran(nds: Nds, command: int, variable: int, value: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        patch = words(SET_VARIABLE, variable, value, command, ANSWER, 76, ANSWER, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0"))),
             sc.handler(nds, command): lambda a, n: got.setdefault("cmd", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(12):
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
    for command, variable, cases in CASES:
        for value, want in cases:
            got = ran(nds, command, variable, value)
            cry = got.get("cry", (None, None))
            ok = cry[1] == want and cry[0] == got.get("cmd")
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} {command} with {variable:#x} = {value}: {got} (want {want})", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
