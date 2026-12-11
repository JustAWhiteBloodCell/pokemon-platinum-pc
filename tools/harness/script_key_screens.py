"""Commands 278 and 634, which open a screen and wait until it is left with A or B (script-commands/200-299.md, Commands 278 and
634), from the house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is
rewritten to the command and a cry, one key is pressed for 2 frames at a set frame, and the cry's frame is logged.
Checked, each from a fresh load:
- 278 (the player's link contest record, read off the screen): with no key or up, no cry; A at frame 14 is not taken
  and A at 17 is, with the cry 2 frames after; B at 30 is taken too;
- 634 (a screen nothing of which was seen drawn): with no key, no cry; A at frame 100 is not taken and A at 104 is,
  with the cry 106 frames after; B at 120 is taken too.
Frames count from the command, which runs at frame 1. The explainer named the routines. About 1 min.
usage: run.sh script_key_screens.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CRY, FRAMES = 76, 400
CONTEST_RECORD, UNNAMED = 278, 634
# (command, key, frame pressed, frames from the press to the cry, or None for no cry)
CASES = [(CONTEST_RECORD, None, 0, None), (CONTEST_RECORD, "up", 30, None), (CONTEST_RECORD, "a", 14, None),
         (CONTEST_RECORD, "a", 17, 2), (CONTEST_RECORD, "b", 30, 3),
         (UNNAMED, None, 0, None), (UNNAMED, "a", 100, None), (UNNAMED, "a", 104, 106), (UNNAMED, "b", 120, 106)]


def ran(nds: Nds, command: int, key: str | None, at: int) -> dict:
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
        frame[0] = f
        if f == 4:
            nds.hold()
        if key and f == at:
            nds.hold(key)
        if key and f == at + 2:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for command, key, at, after in CASES:
        got = ran(nds, command, key, at)
        want = None if after is None else at + after
        ok = got.get("at") == 1 and got.get("cry") == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {command} {key or 'no key'} at {at}: cry "
              f"{'none' if want is None else f'{after} frames after'}" + ("" if ok else f": {got}"), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
