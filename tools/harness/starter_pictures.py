"""The starter screen's pictures (docs/design/starter-screen.md, Checked), from the house state of script_commands.py
with the test-bed script after 73 rewritten to 180, 181 and a cry, as script_starter.py does. A at frame 700 takes
the first message; 250 frames on, the choice is open on the first ball (choose0, and 48 frames of it, hand00-47,
for the hand's bob); Right (choose1, and four frames after a second Right, handRR0-3); A, and 80 frames on, the
question with YES/NO (ask1). Top screens, as PNG, into OUT; never into the repository. starter_screen_test draws the
engine's (PT_STARTER_PICTURES). About 1 min. usage: run.sh starter_pictures.py ROM OUT
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
out = Path(sys.argv[2])
nds.load(str(sc.HOUSE))
sc.keys(nds, sc.TO_HER)


def on73(addr, size):
    nds.write(nds.u32(nds.register("r0") + 8) + 2, words(180, 181, 76, 0x4030, 0, 2))


def shot(name: str, after: int) -> None:
    if after > 1:
        nds.run(after - 1)
    nds.run(1, render=1)
    nds.screenshot(out / f"game_{name}.png", "top")


def tap(key: str) -> None:
    nds.hold(key)
    nds.run(3)
    nds.hold()


nds.hook("exec", sc.handler(nds, 73), on73)
nds.hold("a")
nds.run(4)
nds.hold()
nds.run(700)
tap("a")
shot("choose0", 250)
for f in range(48):
    shot(f"hand{f:02d}", 1)
tap("right")
shot("choose1", 30)
tap("right")
for f in range(4):
    shot(f"handRR{f}", 10 if f == 0 else 1)
tap("left")
nds.run(20)
tap("a")
shot("ask1", 80)
print("done")
