"""Command 621, a message in other glyphs (script-commands/600-699.md, Command 621), from the house state of script_commands.py:
as the test-bed script's 73 starts, the script after 73 is rewritten to `621 N` (N a u16) or `44 n` (a byte) and a
cry. The text routine (overlay 5, 0x021DD444) is hooked as it is called, and the top screen is read 40 frames on.
Checked, each from a fresh load:
- 621 and 44 call the routine in their frame with r2 the message's number, and r3 0 for 621 and 1 for 44;
- for the same number, the box on the top screen differs between 621 and 44: other glyphs, read off the screen as the
  Unown's (`likely`);
- with no key 44's and 621's multi-page message do not end in 1,000 frames; with A pressed every 4 frames, each ends
  and the script goes on, 621 later than 44.
The explainer named the routines. About 2 min. usage: run.sh script_other_glyphs.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

OTHER, SHOW, CRY = 621, 44, 76
TEXT = 0x021DD444
SHOT, FRAMES, PRESS_EVERY = 40, 1000, 4
NUMBER = 1


def ran(nds: Nds, command: int, keys: bool) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []
    run = words(OTHER, NUMBER) if command == OTHER else words(SHOW) + bytes([NUMBER])

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: got.setdefault("cmd", frame[0]),
             TEXT: lambda a, n: got.setdefault("text", (frame[0], nds.register("r2"), nds.register("r3"))),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if keys and f > SHOT:
            if f % PRESS_EVERY == 0:
                nds.hold("a")
            else:
                nds.hold()
        nds.run(1, render=2 if f in (SHOT - 1, SHOT) else 0)
        if f == SHOT:
            got["screen"] = nds.screens()[:len(nds.screens()) // 2]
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
        shown = {k: v for k, v in got.items() if k != "screen"}
        print(f"{'ok  ' if ok else 'FAIL'} {what}" + ("" if ok else f": {shown}"), flush=True)
        failed += not ok

    runs = {(c, k): ran(nds, c, k) for c in (SHOW, OTHER) for k in (False, True)}
    for c, r3 in ((OTHER, 0), (SHOW, 1)):
        got = runs[(c, False)]
        report("cmd" in got and got.get("text") == (got["cmd"], NUMBER, r3), f"{c} {NUMBER}: the text routine in its "
               f"frame, r2 {NUMBER}, r3 {r3}", got)
        report("cry" not in got, f"{c} {NUMBER}, no key: not ended in {FRAMES} frames", got)
    report(runs[(OTHER, False)]["screen"] != runs[(SHOW, False)]["screen"], "621's box differs from 44's", {})
    other, show = runs[(OTHER, True)], runs[(SHOW, True)]
    report("cry" in other and "cry" in show and other["cry"] > show["cry"],
           f"A every {PRESS_EVERY} frames: both end, 621 later ({show.get('cry')}, {other.get('cry')})", other)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
