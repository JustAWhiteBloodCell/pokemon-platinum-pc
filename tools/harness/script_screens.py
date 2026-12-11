"""Commands 169, 170, 800 and 738, which open a screen and wait (script-commands/100-199.md, Commands 169, 170, 800 and 738),
from the house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to
the command and a cry, and the cry's frame is logged, with no key, or with A or B pressed every 20 frames from frame
120. Checked, each from a fresh load:
- 169 and 170: with no key or A, no cry in 700 frames; with B, the cry comes after the first B and within 120 frames
  of it: the script waits until the screen is left with B;
- 800: the cry comes 266 frames after the command, with any key or none: the screen ends by itself;
- 738: with no key, A or B, no cry in 700 frames (its screen is left another way, not looked at).
The explainer named the routines and the screens. About 4 min. usage: run.sh script_screens.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CRY = 76
FRAMES, PRESS_FROM, PRESS_EVERY, PRESS_FOR, LEFT_WITHIN = 700, 120, 20, 3, 120
TIMED, TIMED_FRAMES = 800, 266
LEFT_WITH_B, NOT_LEFT = (169, 170), (738,)


def ran(nds: Nds, command: int, key: str | None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(command, CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, s: got.setdefault("at", frame[0]),
             sc.CRY: lambda a, s: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        if "cry" in got:
            break
        frame[0] = f
        if f == 4:
            nds.hold()
        if key and f >= PRESS_FROM and f % PRESS_EVERY == 0:
            nds.hold(key)
        if key and f >= PRESS_FROM and f % PRESS_EVERY == PRESS_FOR:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def report(ok: bool, what: str, got: dict) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {what}" + ("" if ok else f": {got}"), flush=True)

    for command in LEFT_WITH_B:
        for key in (None, "a"):
            got = ran(nds, command, key)
            report("at" in got and "cry" not in got, f"{command}, key {key}: no cry in {FRAMES} frames", got)
        got = ran(nds, command, "b")
        report("at" in got and PRESS_FROM < got.get("cry", 0) <= PRESS_FROM + LEFT_WITHIN,
               f"{command}, B: the cry after the first B, within {LEFT_WITHIN} frames", got)
    for key in (None, "a", "b"):
        got = ran(nds, TIMED, key)
        report("at" in got and got.get("cry") == got["at"] + TIMED_FRAMES,
               f"{TIMED}, key {key}: the cry {TIMED_FRAMES} frames on", got)
    for command in NOT_LEFT:
        for key in (None, "a", "b"):
            got = ran(nds, command, key)
            report("at" in got and "cry" not in got, f"{command}, key {key}: no cry in {FRAMES} frames", got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
