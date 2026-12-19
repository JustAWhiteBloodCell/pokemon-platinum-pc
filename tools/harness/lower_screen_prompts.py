"""Which screen the field's prompts are on (docs/design/controls.md, Text and choices), from the house state of
script_commands.py: as the test-bed script's 73 starts (its message box open), the script after it is rewritten to 62
(YES/NO), a choice menu of two options (64, two 66s, 67) and a cry. A is pressed every 40 frames. Logged: every window
the game adds, by the layer argument of its window adder (0x0201A7E8, the explainer's reading: layers 0-3 are the
main engine's, 4-7 the sub engine's), and POWCNT1 (0x04000304) bit 15, which puts the main engine on the upper screen
when it is 1 (GBATEK, POWCNT1 "Display Swap"). Checked: some windows are added, every one on layers 0-3, and bit 15
stays 1 to the cry: the message box, YES/NO and the choice menu are all on the upper screen.
About 15 s. usage: run.sh lower_screen_prompts.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

ADD_WINDOW = 0x0201A7E8
POWCNT1 = 0x04000304
MAIN_ON_UPPER = 1 << 15
MAIN_LAYERS = range(0, 4)
PRESS_EVERY, FRAMES = 40, 600


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = (words(62, 0x8004) + struct.pack("<HBBBBH", 64, 20, 1, 0, 1, 0x8005) + struct.pack("<HBB", 66, 0, 0) +
             struct.pack("<HBB", 66, 1, 1) + words(67) + words(76, 25, 0, 2))
    frame, layers, swaps, cried = [0], [], set(), []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, ADD_WINDOW: lambda a, n: layers.append((frame[0], nds.register("r2") & 0xFF)),
             sc.CRY: lambda a, n: cried.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for f in range(FRAMES):
        frame[0] = f
        if f % PRESS_EVERY < 2:
            nds.hold("a")
        else:
            nds.hold()
        nds.run(1)
        swaps.add(nds.u16(POWCNT1) & MAIN_ON_UPPER)
        if cried:
            break
    print(f"windows (frame, layer): {layers}")
    print(f"POWCNT1 bit 15 seen: {sorted(swaps)}; cry at {cried}")
    ok = bool(layers) and all(layer in MAIN_LAYERS for _, layer in layers) and swaps == {MAIN_ON_UPPER} and bool(cried)
    print("ok" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
