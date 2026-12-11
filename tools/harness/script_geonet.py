"""Command 517, Geonet (script-commands/500-599.md, Command 517), from the house state of script_commands.py: as the
test-bed
script's 73 starts, the script after 73 is rewritten to 517 and a cry, keys are pressed for 2 frames at set frames, and
the cry's frame is logged. The screen shows a grid behind a box of text, then a menu (read off the screen). Checked,
each from a fresh load:
- no key, A at 200, 260, 320, 380 and 440, or B at 200 and 260 only: no cry in 800 frames;
- B at 200, 260 and 320 (through the text, then on the menu): the cry, within 30 frames of the last B.
Frames count from the command, which runs at frame 1. The explainer named the routines and the overlay (92).
About 1 min. usage: run.sh script_geonet.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GEONET, CRY, FRAMES, LEFT_WITHIN = 517, 76, 800, 30
LEAVE = {200: "b", 260: "b", 320: "b"}
STAY = [{}, {200: "a", 260: "a", 320: "a", 380: "a", 440: "a"}, {200: "b", 260: "b"}]


def ran(nds: Nds, keys: dict) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(GEONET, CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, GEONET): lambda a, s: got.setdefault("at", frame[0]),
             sc.CRY: lambda a, s: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f in keys:
            nds.hold(keys[f])
        if f - 2 in keys:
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

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    for keys in STAY:
        got = ran(nds, keys)
        check(f"{keys or 'no key'}: no cry in {FRAMES} frames", got.get("at") == 1 and "cry" not in got, got)
    got = ran(nds, LEAVE)
    last = max(LEAVE)
    check(f"B at {sorted(LEAVE)}: the cry within {LEFT_WITHIN} frames of the last",
          got.get("at") == 1 and last < got.get("cry", 0) <= last + LEFT_WITHIN, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
