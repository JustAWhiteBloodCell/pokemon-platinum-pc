#!/usr/bin/env python3
"""Records the main engine's master brightness (0x0400006C) each frame of a screen fade (command 188; docs/design/
field-menus.md, Screen fades). For each case, 188 is written into the friend's mother's script after her 73, as
script_commands.py does: a fade out, 189, then a fade in with the same steps, 189, then a cry. Prints, per case, the
brightness (in sixteenths, B for black, W for white) on each frame from the first 188 to the cry.

About 30 s, without the JIT.
usage: run.sh tools/harness/menu_fade.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from script_commands import CRY, HOUSE, TO_HER, handler, keys, words  # noqa: E402

CASES = [(6, 1, 0), (4, 1, 0), (5, 2, 0x7FFF), (7, 1, 0), (3, 3, 0x7FFF), (1, 2, 0)]


def run(nds: Nds, steps: int, frames: int, colour: int) -> list[str]:
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    patch = words(188, steps, frames, 0, colour, 189, 188, steps, frames, 1, colour, 189, 76, 25, 0, 2)
    seen = {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    nds.hook("exec", handler(nds, 73), on73)
    nds.hook("exec", handler(nds, 188), lambda a, n: seen.setdefault(188, True))
    nds.hook("exec", CRY, lambda a, n: seen.setdefault("cry", True))
    nds.hold("a")
    out = []
    for f in range(600):
        if f == 4:
            nds.hold()
        nds.run(1)
        if 188 in seen:
            b = nds.u32(0x0400006C) & 0xFFFF
            mode = {0: "", 0x4000: "W", 0x8000: "B"}.get(b & 0xC000, "?")
            out.append(f"{mode}{b & 0x1F}")
        if "cry" in seen:
            break
    for a in (handler(nds, 73), handler(nds, 188), CRY):
        nds.hook("exec", a, None)
    return out


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    for steps, frames, colour in CASES:
        print(f"{steps} steps of {frames}, colour {colour:#06x}: " + " ".join(run(nds, steps, frames, colour)))
    nds.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
