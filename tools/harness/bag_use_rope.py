#!/usr/bin/env python3
"""The Escape Rope's sequence in the field (docs/design/field-menus.md, Escape Rope), as bag_use.py's rope-cave case:
from `grass-jit.dst` with the zone header's map type 3 and bit 14, USE on an Escape Rope from the field bag, then
each frame (1 is the first frame of the A on USE) to 650: the player's facing (sc.PLAYER), the upper screen's mean
brightness (0-255) and how many of its pixels are white, the sounds started, and the frame the location changes.
Prints the frames where the facing changes, the brightness in runs of equal values, the sounds and the warp.
About 1 minute, without the JIT. usage: run.sh tools/harness/bag_use_rope.py ROM STATE.dst
"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from nds import Nds  # noqa: E402
import bag_use as bu  # noqa: E402
import script_commands as sc  # noqa: E402

FRAMES, WHITE = 650, 248


def main() -> int:
    r = bu.Run(Nds(sys.argv[1], jit=False), None)
    nds = r.nds

    def cave() -> None:
        a = bu.ZONES + 24 * bu.ROUTE + 0x16
        nds.w16(a, nds.u16(a) & ~0x7F | 3 | 0x4000)

    r.start(sys.argv[2], [(bu.ESCAPE_ROPE, 3)], cave)
    r.to_use()
    r.played.clear()
    facings, light, moved = [], [], None
    where = nds.read(bu.LOCATION, 20)
    facing = None
    for f in range(1, FRAMES + 1):
        r.frame = f
        if f <= 2:
            nds.hold("a")
        else:
            nds.hold()
        nds.run(1, render=1)
        now = nds.u32(sc.PLAYER)
        if now != facing:
            facings.append((f, now))
            facing = now
        top = bytes(nds.screens()[:256 * 192 * 3])
        mean = sum(top) // len(top)
        white = sum(1 for i in range(0, len(top), 3) if min(top[i:i + 3]) >= WHITE)
        if not light or light[-1][1:] != (mean, white):
            light.append((f, mean, white))
        if moved is None and nds.read(bu.LOCATION, 20) != where:
            moved = (f, struct.unpack("<5i", nds.read(bu.LOCATION, 20)))
    print("facing:", facings, flush=True)
    print("light (frame, mean, white pixels):", light, flush=True)
    print("sounds:", [(f, hex(s)) for f, s in r.played], flush=True)
    print("moved:", moved, flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
