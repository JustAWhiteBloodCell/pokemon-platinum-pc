"""Command 504, the field map closing (script-commands/500-599.md, Command 504), from the house state of
script_commands.py: as
the test-bed script's 73 starts, the script after 73 is rewritten to the case's commands and a cry of 25 (76 25 0).
Checked, each from a fresh load:
- `504`: the cry comes 7 frames after 504;
- `504 161`: 161 runs 7 frames after 504, and the cry 53 frames after 161, as after the starter screen
  (script_maprestart.py);
- `504 504`: the second 504 runs 7 frames after the first and calls the game's error routine, and the cry comes 2
  frames after it.
The explainer named the routines. About 30 s. usage: run.sh script_mapclose.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402
from script_maprestart import ERROR  # noqa: E402

CLOSE, RESTART = 504, 161


def ran(nds: Nds, patch: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"504": [], "cries": []}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got["cries"].append((frame[0], nds.register("r0"))),
             sc.handler(nds, RESTART): lambda a, n: got.setdefault("161", frame[0]),
             sc.handler(nds, CLOSE): lambda a, n: got["504"].append(frame[0]),
             ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(c[1] == 25 for c in got["cries"]):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["cry"] = next((c[0] for c in got.pop("cries") if c[1] == 25), None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    g = ran(nds, words(CLOSE))
    check("504: 7 frames", g["cry"] is not None and g["cry"] - g["504"][0] == 7 and "error" not in g, g)
    g = ran(nds, words(CLOSE, RESTART))
    check("504 161: 7, then 53 frames", "161" in g and g["161"] - g["504"][0] == 7 and g["cry"] is not None and
          g["cry"] - g["161"] == 53, g)
    g = ran(nds, words(CLOSE, CLOSE))
    check("504 504: an error, 2 frames", len(g["504"]) == 2 and g["504"][1] - g["504"][0] == 7 and
          g.get("error") == g["504"][1] and g["cry"] == g["504"][1] + 2, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
