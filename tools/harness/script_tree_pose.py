"""Command 388, the player's pose at a berry tree (script-commands/300-399.md, Command 388), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `388 M` (M a value) and a
cry, and the player's form request (overlay 5's 0x021DFB54, r1 the form) is hooked. Checked, each from a fresh load:
- `388 0`, from below her and from her left, with no key and with A or B pressed every 20 frames: form 0x10 is asked
  the frame after the 388, and the cry comes 185 frames after the 388: the script is held while the pose runs, and
  keys do not end it;
- `388 1`: form 1 (walking) is asked in the 388's frame, and the cry comes the frame after: 388 1 yields one frame.
The explainer named the routines. About 1 min. usage: run.sh script_tree_pose.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

POSE, CRY = 388, 76
FORM_REQUEST = 0x021DFB54
CROUCH, WALK = 0x10, 1
POSE_FRAMES = 185
FRAMES, PRESS_FROM, PRESS_EVERY, PRESS_FOR = 260, 40, 20, 2


def ran(nds: Nds, approach: str, mode: int, key: str | None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, approach)
    got, frame, done = {"forms": []}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(POSE, mode, CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, POSE): lambda a, s: got.setdefault("at", frame[0]),
             FORM_REQUEST: lambda a, s: got["forms"].append((frame[0], nds.register("r1"))),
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
    for approach, side in sc.SIDES[:2]:
        for key in (None, "a", "b"):
            got = ran(nds, approach, 0, key)
            at = got.get("at")
            ok = at is not None and got["forms"] == [(at + 1, CROUCH)] and got.get("cry") == at + POSE_FRAMES
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} 388 0, side {side}, key {key}: form {CROUCH:#x} the next frame, the"
                  f" cry {POSE_FRAMES} frames on" + ("" if ok else f": {got}"), flush=True)
    got = ran(nds, sc.TO_HER, 1, None)
    at = got.get("at")
    ok = at is not None and got["forms"] == [(at, WALK)] and got.get("cry") == at + 1
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} 388 1: form {WALK} in its frame, the cry the next" + ("" if ok else f": {got}"),
          flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
