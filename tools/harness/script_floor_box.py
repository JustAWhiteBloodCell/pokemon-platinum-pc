"""Command 285, the lift's floor box (script-commands/200-299.md, Command 285), from the house state of script_commands.py: as the
test-bed script's 73 starts, the script after 73 is rewritten to `40 0x40CE n`, `285 x y 0x40CE v` (two bytes, a
variable and a value) and a cry, and the routines are hooked (overlay 5's box routine 0x021DCB24; the window add
0x0201A7E8; the ROM read 0x02006DC8). Checked, each from a fresh load:
- `285 20 1 0x40CE 0x40CE` (its uses' operands), `285 20 1 0x40CE 7` and `285 2 10 0x40CE 0x40CE`: the box routine is
  called once in 285's frame with x and y, and a window is added on background 3 at x;
- the next command runs 2 frames after 285, with the game's ROM read routine called in each frame between: the game
  is held while the box's glyphs load (a load time, as for 43);
- with the variable at 1234 or 56 and the value 0x40CE or 7, the box is the same picture at x, y (a title line, and a
  second line empty here; by the explainer's reading it shows the variable);
- the variable reads 0xEEEE at the next command, whatever it held.
The explainer named the routines. About 30 s. usage: run.sh script_floor_box.py ROM
"""
import collections
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FLOOR_BOX, SET_NUMBER, CRY = 285, 40, 76
BOX, WINDOW, READ = 0x021DCB24, 0x0201A7E8, 0x02006DC8
VARIABLE, BACKGROUND, LOAD_FRAMES, OPENED = 0x40CE, 3, 2, 0xEEEE


def ran(nds: Nds, x: int, y: int, held: int, value: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"boxes": [], "windows": [], "reads": collections.Counter()}, [0], []
    r = nds.register

    def on73(addr, size):
        if not done:
            done.append(1)
            run = words(SET_NUMBER, VARIABLE, held) + struct.pack("<HBBHH", FLOOR_BOX, x, y, VARIABLE, value)
            nds.write(nds.u32(r("r0") + 8) + 2, run + words(CRY, 1, 0, 2))

    def on_next(addr, size):
        if "next" not in got:
            got["next"], got["held"] = frame[0], nds.u16(sc.BLOCK + 2 * (VARIABLE - 0x4000))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, FLOOR_BOX): lambda a, s: got.setdefault("at", frame[0]),
             BOX: lambda a, s: got["boxes"].append((frame[0], r("r1"), r("r2"))),
             WINDOW: lambda a, s: got["windows"].append((frame[0], r("r2"), r("r3"))),
             READ: lambda a, s: got["reads"].update([frame[0]]),
             sc.handler(nds, CRY): on_next}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(12):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1, render=1 if f == 11 else 0)
    got["screen"] = nds.screens()
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    screens = {}
    for x, y, held, value in ((20, 1, 1234, VARIABLE), (20, 1, 1234, 7), (20, 1, 56, VARIABLE), (2, 10, 56, VARIABLE)):
        got = ran(nds, x, y, held, value)
        at, nxt = got.get("at"), got.get("next")
        ok = (at is not None and got["boxes"] == [(at, x, y)] and got["windows"] == [(at, BACKGROUND, x)]
              and nxt == at + LOAD_FRAMES and all(got["reads"][f] for f in range(at, nxt)) and got.get("held") == OPENED)
        failed += not ok
        screens.setdefault((x, y), []).append(got["screen"])
        print(f"{'ok  ' if ok else 'FAIL'} 285 {x} {y} with {held} and {value:#x}: the box at {x}, {y} on background"
              f" {BACKGROUND}, the next command {LOAD_FRAMES} frames on with the ROM read, the variable {OPENED:#x}" + ("" if ok else f": {got}"),
              flush=True)
    same = all(len(set(v)) == 1 for v in screens.values())
    failed += not same
    print(f"{'ok  ' if same else 'FAIL'} 285: the same picture whatever the variable and the value", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
