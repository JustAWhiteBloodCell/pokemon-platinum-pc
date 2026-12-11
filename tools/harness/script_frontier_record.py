"""Command 712, the Battle Frontier record screen (script-commands/700-799.md, Command 712), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `712 A B C` and a cry
(for variables, as the ROM's one use has them, `40` into 0x8001, 0x8000 and 0x8003 first). Checked, each from a fresh
load:
- with no key the script has not gone on 400 frames after 712;
- B, pressed 120 frames in, closes the screen, and the cry comes 22 frames after the press, for each A and B printed
  and with C 0, 1 or 9; the game's error routine is not called;
- A, B and C are values: the same with them in 0x8001, 0x8000 and 0x8003.
Which facility and rules each A and B show was read off the screen and is not checked here. A 3 with B 0 did not
close with B in 280 frames and is left out. The explainer named the routines. About 3 min.
usage: run.sh script_frontier_record.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORD, CRY, ERROR = 712, 76, 0x02022974
PRESS, HOLD, CLOSE_FRAMES, WAITED = 120, 3, 22, 400
VARIABLES = (0x8001, 0x8000, 0x8003)
CASES = [(a, 1, 0) for a in range(3)] + [(0, b, 0) for b in range(8)] + [(3, 1, 0), (1, 0, 1), (1, 0, 9)]


def ran(nds: Nds, abc: tuple, press: bool = True, variables: bool = False, frames: int = WAITED + 1) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            if variables:
                run = b"".join(words(40, v, x) for v, x in zip(VARIABLES, abc)) + words(RECORD, *VARIABLES)
            else:
                run = words(RECORD, *abc)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RECORD): lambda a, n: got.setdefault("712", frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0]),
             ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        if press and "712" in got:
            if f - got["712"] == PRESS:
                nds.hold("b")
            elif f - got["712"] == PRESS + HOLD:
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

    got = ran(nds, (0, 1, 0), press=False)
    report("712" in got and "cry" not in got, f"712 0 1 0, no key: the script waits {WAITED} frames", got)
    for abc in CASES:
        got = ran(nds, abc)
        report("cry" in got and got["cry"] - got["712"] == PRESS + CLOSE_FRAMES and "error" not in got,
               f"712 {abc}: B closes it, cry {CLOSE_FRAMES} frames after the press", got)
    got = ran(nds, (1, 4, 0), variables=True)
    report("cry" in got and got["cry"] - got["712"] == PRESS + CLOSE_FRAMES and "error" not in got,
           "712 0x8001 0x8000 0x8003 holding 1, 4, 0: the same", got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
