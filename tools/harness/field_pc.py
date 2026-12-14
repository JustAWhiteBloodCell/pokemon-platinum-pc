"""The PC's screen as A on a PC starts script 2018 (field-movement.md, Facing furniture; script-commands/500-599.md,
Commands 587-589): from the house state of script_commands.py as in field_faced.py, warped to zone 6 below the PC at
(12, 3) facing up, A pressed from frame 300 to 304, then A again and B to leave the menu. Hooks log, with the frame:
the handlers of 587, 588, 589, 361, 362, 44 and 64, and the entry of overlay 5's 0x021D41C8, which 587 calls with the
tag in r2 and the model in r3. How long 361 holds is the frames from it to the next logged command.
About 10 s. usage: run.sh field_pc.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SET_UP = 0x021D41C8  # overlay 5: registers a prop's animations under a tag (pc-commands.txt)
PLACE = tuple(int(v) for v in sys.argv[2].split(",")) if len(sys.argv) > 2 else (6, 0, 12, 4, 0)
WATCHED = (587, 588, 589, 361, 362, 44, 64, 67, 97)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    rewritten, log, pressed = [], [], []

    def on73(addr, size):
        if not rewritten:
            rewritten.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, *PLACE) + words(2))

    def watch(command):
        def hook(addr, size):
            if pressed:
                log.append((nds.frame, command))
        return hook

    def on_set_up(addr, size):
        if pressed:
            log.append((nds.frame, f"set up tag {nds.register('r2'):#x} model {nds.register('r3')}"))

    hooks = {sc.handler(nds, 73): on73, SET_UP: on_set_up} | {sc.handler(nds, c): watch(c) for c in WATCHED}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for keys in [("a", 4), (None, 296)]:
        nds.hold(keys[0]) if keys[0] else nds.hold()
        nds.run(keys[1])
    pressed.append(1)
    for key, frames in [("a", 4), (None, 116), ("a", 4), (None, 116), ("b", 4), (None, 116), ("b", 4), (None, 116), ("b", 4), (None, 116)]:
        nds.hold(key) if key else nds.hold()
        nds.run(frames)
    for a in hooks:
        nds.hook("exec", a, None)
    for frame, what in log:
        print(frame, what)
    return 0


if __name__ == "__main__":
    sys.exit(main())
