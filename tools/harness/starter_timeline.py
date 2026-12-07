"""The starter screen's timeline (docs/design/starter-screen.md, Timeline), from the house state of script_commands.py
with the mother's script after 73 rewritten to 180, 181 and a cry of 0x4030, as script_starter.py does. Logs, in DS
frames from the frame 180 runs on, each call of the screen's main routine with the state r1 points at (MAIN), and each
change of the logic routine's state, step, busy word and cursor (LOGIC: r0 is its work, +0 state, +4 step, +8 busy,
+0x54 cursor), and the cry. The explainer's addresses, overlay 78. Modes:
- none: no key; the screen opens and waits at its first message;
- pick: A for 3 frames in every 30 from frame 300 and Right at 520: the intro, the choice, the zoom, YES and the close.
About 1 min a mode. usage: run.sh starter_timeline.py ROM none|pick
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MAIN, LOGIC = 0x021D0EF4, 0x021D1978


def run(rom: str, keys: dict) -> None:
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(180, 181, 76, 0x4030, 0, 2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    frame, opened, mains, logic = [0], [], [], []

    def on_logic(addr, size):
        w = nds.register("r0")
        logic.append((frame[0], nds.u32(w), nds.u32(w + 4), nds.u32(w + 8), nds.u32(w + 0x54)))

    nds.hook("exec", LOGIC, on_logic)
    nds.hook("exec", MAIN, lambda a, n: mains.append((frame[0], nds.u32(nds.register("r1")))))
    nds.hook("exec", sc.handler(nds, 180), lambda a, n: opened.append(frame[0]))
    nds.hook("exec", sc.CRY, lambda a, n: print("cry at", frame[0] - opened[0]))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    for f in range(1100):
        frame[0] = f
        k = keys.get(f)
        nds.hold(*k) if k else nds.hold()
        nds.run(1)
    nds.close()
    zero = opened[0]
    print("180 runs once:", len(opened) == 1)
    last = None
    for f, m in mains:
        if m != last:
            print(f"main state {m} from frame {f - zero}")
            last = m
    print(f"main calls {len(mains)}, frames {mains[0][0] - zero} to {mains[-1][0] - zero}")
    last = None
    for f, s, step, busy, cursor in logic:
        if (s, step, busy, cursor) != last:
            print(f"frame {f - zero}: state {s} step {step} busy {busy} cursor {cursor}")
            last = (s, step, busy, cursor)
    frames = sorted({f for f, *_ in logic})
    print(f"logic on {len(frames)} frames, {frames[0] - zero} to {frames[-1] - zero}; odd only:",
          all((f - frames[0]) % 2 == 0 for f in frames))


if __name__ == "__main__":
    keys = {}
    if sys.argv[2] == "pick":
        for f in range(300, 1100, 30):
            for d in range(3):
                keys[f + d] = ("a",)
        keys[520] = keys[521] = ("right",)
    run(sys.argv[1], keys)
