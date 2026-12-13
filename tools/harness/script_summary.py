"""Commands 406 and 407, a member's summary screen (script-commands/400-499.md, Commands 406 and 407), from the house
state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to gifts (150) of
Turtwig and Chimchar at level 5, `406 1`, `407 0x8001`, `40 0x8002 0` and cries of 0x8001 and 0x8002; only cries after
407 starts are the script's. 150 frames after 406 starts, keys are pressed 40 frames apart. Checked, each from a fresh load:
- B: the screen closes on 406's member: 0x8001 = 1;
- Up, B: Up moves to the member before: 0;
- the script waits while the screen is open (407 runs after the first key), and the screen plays the cry of each member
  it shows: Chimchar's, then Turtwig's after Up.
About 1 min. usage: run.sh script_summary.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

OPEN, RESULT = 406, 407
TURTWIG, CHIMCHAR, CRY = 387, 390, 76
FIRST_KEY, KEY_EVERY, KEY_HELD = 150, 40, 4


def picked(nds: Nds, keys: list) -> list:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"cries": []}
    script = (words(150, TURTWIG, 5, 0, 0x800C, 150, CHIMCHAR, 5, 0, 0x800C, OPEN, 1, RESULT, 0x8001, 40, 0x8002, 0)
              + words(CRY, 0x8001, 0, CRY, 0x8002, 0, 2))

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, OPEN): lambda a, n: got.setdefault("open", frame[0]),
             sc.handler(nds, RESULT): lambda a, n: got.setdefault("result", frame[0]),
             sc.CRY: lambda a, n: got["cries"].append((nds.register("r0"), "result" in got))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(1200):
        frame[0] = f
        if f == 4:
            nds.hold()
        at = f - got.get("open", 10 ** 6)
        for i, key in enumerate(keys):
            if at == FIRST_KEY + KEY_EVERY * i:
                nds.hold(key)
            if at == FIRST_KEY + KEY_EVERY * i + KEY_HELD:
                nds.hold()
        nds.run(1)
        if sum(after for _, after in got["cries"]) >= 2:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    shown = [c for c, after in got["cries"] if not after]
    return [c for c, after in got["cries"] if after] + [shown, got.get("result", 0) - got.get("open", 0) > FIRST_KEY]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for name, keys, want in [("B", ["b"], [1, 0, [CHIMCHAR], True]),
                             ("Up, B", ["up", "b"], [0, 0, [CHIMCHAR, TURTWIG], True])]:
        got = picked(nds, keys)
        check(name, got == want, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
