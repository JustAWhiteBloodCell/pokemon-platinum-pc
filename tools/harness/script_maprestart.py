"""Command 161, the field map starting again (script-commands/100-199.md, Command 161), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands and a cry of
25 (76 25 0). The starter screen (Commands 180 and 181, script_starter.py) is the screen 161 follows: A is pressed
for 4 frames in every 40 from frame `press` until 181 runs. The first cry of 25 counts (the screen plays its own
cry). Checked, each from a fresh load:
- in the house, `180 181 161`: the cry comes 53 frames after 161; with no 161 it comes in 181's frame;
- after `190 411 0 105 876 1` (Twinleaf) 63 frames, and after `190 342 0 105 860 1` (Route 201) 64 frames;
- `161` with the map running: the game's error routine runs and the cry comes the next frame.
About 2 min. usage: run.sh script_maprestart.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ERROR = 0x02022974


def ran(nds: Nds, patch: bytes, press: int = 100) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"cries": []}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got["cries"].append((frame[0], nds.register("r0"))),
             sc.handler(nds, 161): lambda a, n: got.setdefault("161", frame[0]),
             sc.handler(nds, 181): lambda a, n: got.setdefault("181", frame[0]),
             ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(2000):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f >= press and "181" not in got:
            nds.hold("a") if (f - press) % 40 < 4 else nds.hold()
        nds.run(1)
        if any(c[1] == 25 for c in got["cries"]):
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    got["cry"] = next((c[0] for c in got["cries"] if c[1] == 25), None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    g = ran(nds, words(180, 181, 161))
    check("house: 53 frames", g["cry"] is not None and g["cry"] - g["161"] == 53, g)
    g = ran(nds, words(180, 181))
    check("house, no 161: same frame", g["cry"] is not None and g["cry"] == g["181"], g)
    for name, warp, frames in (("Twinleaf", words(190, 411, 0, 105, 876, 1), 63),
                               ("Route 201", words(190, 342, 0, 105, 860, 1), 64)):
        g = ran(nds, warp + words(180, 181, 161), press=300)
        check(f"{name}: {frames} frames", g["cry"] is not None and g["cry"] - g["161"] == frames, g)
    g = ran(nds, words(161), press=10_000)
    check("map running: error, next frame", "error" in g and g["cry"] == g["161"] + 1, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
