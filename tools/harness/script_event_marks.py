"""Command 624, set or clear a mark in variables 0x4036-0x4039 (script-commands/600-699.md, Command 624), from the house state of
script_commands.py: as the test-bed script's 73 starts, the four variables are written 0xFFFF and the script after 73
is rewritten to `624 V B` (V a value, B a byte) and a cry. Checked, each from a fresh load:
- 624 V 1 writes the mark for V into variable 0x4036 + V, and changes no other of the four: 520, 553, 786 and 4136 for
  V 0 to 3;
- 624 V 0 writes 0 there;
- V is a value: 0x8004 holding 2 gives the same as 2;
- the cry comes in 624's frame, and the game's error routine is not called;
- 624 4 1 calls the error routine.
The explainer named the routines and the table (0x020EFA74). About 1 min. usage: run.sh script_event_marks.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

MARK, CRY, ERROR = 624, 76, 0x02022974
FIRST, COUNT, UNSET = 0x4036, 4, 0xFFFF
MARKS = [520, 553, 786, 4136]
HOLDER = 0x8004


def ran(nds: Nds, v: int, b: int, through: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            for k in range(COUNT):
                nds.write(sc.variable(FIRST + k), words(UNSET))
            run = words(40, HOLDER, v, MARK, HOLDER) if through else words(MARK, v)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + bytes([b]) + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, MARK): lambda a, n: got.setdefault("624", frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], [nds.u16(sc.variable(FIRST + k))
                                                                     for k in range(COUNT)])),
             ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(300):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = 0

    def report(ok: bool, what: str, got: dict) -> None:
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {what}" + ("" if ok else f": {got}"), flush=True)
        failed += not ok

    def expect(v: int, value: int) -> list[int]:
        return [value if k == v else UNSET for k in range(COUNT)]

    for v in range(COUNT):
        for b, value in ((1, MARKS[v]), (0, 0)):
            got = ran(nds, v, b)
            report("cry" in got and got["cry"] == (got.get("624"), expect(v, value)) and "error" not in got,
                   f"624 {v} {b}: variable {FIRST + v:#x} = {value} in 624's frame", got)
    got = ran(nds, 2, 1, through=True)
    report("cry" in got and got["cry"][1] == expect(2, MARKS[2]), f"624 {HOLDER:#x} holding 2, 1: the same as 2", got)
    got = ran(nds, 4, 1)
    report("error" in got, "624 4 1: the error routine", got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
