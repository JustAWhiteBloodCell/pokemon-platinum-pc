"""Command 473, the Battle Tower's record screen (script-commands/400-499.md, Command 473), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `473 A B` and a cry (for
variables, as the ROM's one use has them, `40` into 0x8000 and 0x8001 first). Checked, each from a fresh load:
- with no key the script has not gone on 400 frames after 473;
- B, pressed 120 frames in, closes the screen, and the cry comes 24 or 25 frames after the press (the frame varies
  from run to run), for each A and B printed;
- the game's error routine is called with A 1 and not with A 0;
- A and B are values: the same with them in 0x8000 and 0x8001.
Which records each A and B show was read off the screen and is not checked here. A 2 with B 0 did not close with B
in 280 frames and is left out. The explainer named the routines.
About 2 min. usage: run.sh script_tower_record.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORD, CRY, ERROR = 473, 76, 0x02022974
PRESS, HOLD, WAITED = 120, 3, 400
CLOSE_FRAMES = (24, 25)  # from the press to the cry
VARIABLES = (0x8000, 0x8001)
CASES = [(0, b) for b in range(4)] + [(1, 0), (1, 1)]
ERRORS = {1}  # the A that call the error routine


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

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RECORD): lambda a, n: got.setdefault("473", frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0]),
             ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        if press and "473" in got:
            if f - got["473"] == PRESS:
                nds.hold("b")
            elif f - got["473"] == PRESS + HOLD:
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

    got = ran(nds, (0, 0), press=False)
    report("473" in got and "cry" not in got, f"473 0 0, no key: the script waits {WAITED} frames", got)
    for ab in CASES:
        got = ran(nds, ab)
        closed = "cry" in got and got["cry"] - got["473"] - PRESS in CLOSE_FRAMES
        report(closed and ("error" in got) == (ab[0] in ERRORS),
               f"473 {ab}: B closes it, cry 24 or 25 frames after the press"
               f"{', the error routine' if ab[0] in ERRORS else ''}", got)
    got = ran(nds, (0, 1), variables=True)
    report("cry" in got and got["cry"] - got["473"] - PRESS in CLOSE_FRAMES and "error" not in got,
           "473 0x8000 0x8001 holding 0, 1: the same", got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
