#!/usr/bin/env python3
"""The sequence of Dig, Teleport or Fly in the field (field-movement.md, From the party menu), as field_party_use.py
uses them: from `grass-jit.dst`, party member 0's moves rewritten to the move and Tackle, then X, A (the party), A (the
member), down and A (the move). For Dig the zone header has map type 3 and bit 14 (the RAM copy of the zone table); for
Fly every badge is written, and 120 frames after the move's A one down picks Twinleaf Town on the town map. Then each
frame (1 is the first frame of the A that picks the move, for Fly the map's A) to 760: the player's facing (sc.PLAYER),
the upper screen's mean brightness (0-255) and how many of its pixels are white or black, and the frame the location
changes. Prints the frames where the facing changes, the brightness in runs of equal values and the warp. About 1
minute, without the JIT.
usage: run.sh field_move_spin.py ROM [dig|teleport|fly]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import field_party_use as fpu  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

FRAMES, WHITE, BLACK = 760, 248, 8
MOVES = {"dig": 91, "teleport": 100, "fly": 19}
PIXELS = 256 * 192


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
    entry = nds.read(fpu.PARTY, bt.ENTRY)
    pid, _, check_sum = struct.unpack_from("<IHH", entry)
    sections = bt.crypt(list(struct.unpack_from("<64H", entry, 8)), check_sum)
    species = sections[16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("A")]
    name = sys.argv[2] if len(sys.argv) > 2 else "dig"
    nds.write(fpu.PARTY, bt.edited(entry, species, (MOVES[name], 33)))
    if name == "dig":
        a = fpu.ZONES + 24 * fpu.ROUTE + 0x16
        nds.w16(a, nds.u16(a) & ~0x7F | 3 | 0x4000)
    if name == "fly":
        nds.write(fpu.BADGES, b"\xff")
    for key, wait in fpu.MENU:
        nds.press(key)
        nds.run(wait)
    if name == "fly":
        nds.press("a", frames=4, release=116)
        nds.press("down", frames=4, release=12)
    where = fpu.location(nds)
    facings, light, moved, facing = [], [], None, None
    for f in range(1, FRAMES + 1):
        if f <= 4:
            nds.hold("a")
        else:
            nds.hold()
        nds.run(1, render=1)
        now = nds.u32(sc.PLAYER)
        if now != facing:
            facings.append((f, now))
            facing = now
        top = bytes(nds.screens()[:PIXELS * 3])
        mean = sum(top) // len(top)
        white = sum(1 for i in range(0, len(top), 3) if min(top[i:i + 3]) >= WHITE)
        black = sum(1 for i in range(0, len(top), 3) if max(top[i:i + 3]) <= BLACK)
        if not light or light[-1][1:] != (mean, white, black):
            light.append((f, mean, white, black))
        if moved is None and fpu.location(nds) != where:
            moved = (f, fpu.location(nds))
    nds.hold()
    print("facing:", facings, flush=True)
    print("light (frame, mean, white pixels, black pixels):", light, flush=True)
    print("moved:", moved, flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
