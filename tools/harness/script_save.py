"""The field menu's SAVE script run through (game-scripts.md, The SAVE script), from grass-jit.dst with a copy of
field_timing's battery in .harness/battery/rom-files-save, made afresh: X, Down three times, A on SAVE, then A every
40 frames from frame 270. Checked:
- the commands start in the order 300, 705, 300, 600, 397, 301, 398, 601, 400, 706, 399;
- the script starts with a result pointer (environment + 0x34, r0 at 0x0203EA8A), and 399 writes 1 there;
- 301 holds the script: the next command (398) starts over 1,000 frames later, and the V-blank count at 0x021BF6AC
  goes up by the same frames while the main loop waits;
- the save handle (0x021C0794) words + 4, + 8 and + 0xC go from 0, 1, 1 to 1, 0, 0.
About 3 min. usage: run.sh script_save.py ROM
"""
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

HANDLE, VBLANKS, STARTED, STORE = 0x021C0794, 0x021BF67C + 0x30, 0x0203EA8A, 0x02043F60
PLAN = {0: "x", 60: "down", 75: "down", 90: "down", 112: "a"}
COMMANDS = (300, 301, 397, 398, 399, 400, 600, 601, 705, 706)


def main() -> int:
    battery = ROOT / ".harness/battery/rom-files-save"
    shutil.rmtree(battery, ignore_errors=True)
    shutil.copytree(ROOT / ".harness/battery/field_timing", battery)
    nds = Nds(sys.argv[1], jit=False, battery=battery)
    nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
    frame, log, starts = [0], [], []

    def words():
        h = nds.u32(HANDLE)
        return [nds.u32(h + o) for o in (4, 8, 0xC)]

    before = words()
    hooks = {sc.handler(nds, c): (lambda c: lambda a, n: log.append((c, frame[0], nds.u32(VBLANKS))))(c)
             for c in COMMANDS}
    hooks[STARTED] = lambda a, n: starts.append(nds.register("r0"))
    hooks[STORE] = lambda a, n: log.append(("store", frame[0], nds.register("r0")))
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for f in range(1900):
        frame[0] = f
        if f in PLAN or (f >= 270 and f % 40 == 0):
            nds.hold(PLAN.get(f, "a"))
        if f - 4 in PLAN or (f >= 270 and f % 40 == 4):
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    order = [e[0] for e in log if e[0] != "store"]
    check("command order", order == [300, 705, 300, 600, 397, 301, 398, 601, 400, 706, 399], order)
    reply = nds.u16(starts[-1]) if starts and starts[-1] else None
    check("399 writes 1 to the starter's word", reply == 1 and any(e == ("store", e[1], 1) for e in log),
          (starts, reply))
    at = {e[0]: e for e in log}
    if 301 in at and 398 in at:
        held = at[398][1] - at[301][1]
        check("301 holds the script while the V-blanks go on", held > 1000 and at[398][2] - at[301][2] == held,
              (at[301], at[398]))
    else:
        check("301 holds the script", False, log)
    check("handle words", before == [0, 1, 1] and words() == [1, 0, 0], (before, words()))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
