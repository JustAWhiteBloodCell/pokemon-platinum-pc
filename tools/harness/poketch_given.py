"""305's change of the lower screen (docs/design/poketch.md, The panel), from the house state of script_commands.py:
the test-bed script's 73 is rewritten to 305 and a cry. From the frame 305 runs, the sub engine's BLDCNT (0x04001050)
and BLDY (0x04001054) are read each frame, with DISPCNT (0x04001000). Checked: a brightness decrease on every layer
(BLDCNT's effect bits 3), BLDY by frame 0, 0, 0, 8, 8, 16 x 7, 12, 12, 8, 8, 4, 4, then 0 to the cry, and the
layers DISPCNT shows change at frames 8 (black) and 13 (12 sixteenths dark), and at no other.
About 10 s. usage: run.sh poketch_given.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLDCNT, BLDY, DISPCNT = 0x04001050, 0x04001054, 0x04001000
DECREASE = 3 << 6
LAYERS = 0x1F00
LAYER_FRAMES = [8, 13]
EXPECTED = [0, 0, 0, 8, 8] + [16] * 7 + [12, 12, 8, 8, 4, 4]
FRAMES = 400


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, at = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(305) + words(76, 25, 0, 2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.handler(nds, 305), lambda a, n: at.setdefault("305", frame[0]))
    nds.hook("exec", sc.CRY, lambda a, n: at.setdefault("cry", frame[0]))
    nds.hold("a")
    rows = []
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        rows.append((nds.u16(BLDCNT), nds.u16(BLDY) & 0x1F, nds.u32(DISPCNT) & LAYERS))
        if "cry" in at:
            break
    start = at["305"]
    seen = rows[start:]
    darkness = [d for _, d, _ in seen]
    print(f"305 at {start}, cry at {at.get('cry')}; darkness by frame {darkness}")
    fading = all(c & DECREASE == DECREASE for c, d, _ in seen if d)
    layer_changes = [k for k in range(1, len(seen)) if seen[k][2] != seen[k - 1][2]]
    print(f"layers change at {layer_changes}")
    ok = (fading and darkness[:len(EXPECTED)] == EXPECTED and not any(darkness[len(EXPECTED):]) and
          layer_changes == LAYER_FRAMES)
    print("ok" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
