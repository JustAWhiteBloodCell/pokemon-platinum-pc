#!/usr/bin/env python3
"""Commands 413, 502 and 515 (script-commands/400-499.md and 500-599.md), three of the commands that need nobody
linked, from the house state of script_commands.py, the test-bed script rewritten after its 73:
- 413 and 502 (L 30) into variables, then 150 gives levels 29, 30 and 31 and 151 two eggs, then 413 and 502 again:
  413 grows by 2 (the eggs) and 502 by 2 (29 and 30: not 31, not an egg);
- 515 to zone 412 at (2, 3) facing 1, then a cry: the player there; save section 6's record 3 (block 0 + 0x12BC:
  zone, warp, x, z, facing, u32 each) is the house's zone and the player's tile at 515, no warp, facing 1, also with
  the player's facing (record +0x28) set to 2 or 3 first;
- 515 the same, then 516 and a cry: the player back on the house's tile.
About 1 min. usage: run.sh script_link_whole.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

EGGS, AT_MOST, GIVE, GIVE_EGG, CRY = 413, 502, 150, 151, 76
TRAVEL, BACK = 515, 516
FIELD, RECORD3 = 0x80, 0x0227E1B0 + 0x12BC
SPECIES, EGG_SPECIES, EGG_PLACE, LEVEL = 399, 447, 10, 30
OUT = (0x4010, 0x4011, 0x4012, 0x4013)
RESULT = 0x800D


def counts(nds: Nds) -> list[int]:
    patch = (words(EGGS, OUT[0]) + words(AT_MOST, OUT[1], LEVEL)
             + b"".join(words(GIVE, SPECIES, lv, 0, RESULT) for lv in (29, 30, 31))
             + words(GIVE_EGG, EGG_SPECIES, EGG_PLACE) * 2
             + words(EGGS, OUT[2]) + words(AT_MOST, OUT[3], LEVEL) + words(CRY, 25, 0, 2))
    sc.patched(nds, patch)
    return [nds.u16(sc.variable(v)) for v in OUT]


def travelled(nds: Nds, back: bool, face=None) -> tuple:
    """Returns the player's (zone, x, z, facing) as the cry comes, record 3, and the player's at the 515."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    seen, field, at515 = [], [], []

    def on73(addr, size):
        field.append(nds.u32(nds.register("r0") + FIELD))
        if face is not None:
            nds.write(sc.PLAYER_RECORD + 0x28, face.to_bytes(4, "little"))
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(TRAVEL, 412, 0, 2, 3, 1) + (words(BACK) if back else b"") + words(CRY, 25, 0, 2))

    def on515(addr, size):
        location = nds.u32(field[0] + 0x1C)
        at515.append((nds.u32(location), *(nds.u32(sc.PLAYER_RECORD + o) for o in (0x64, 0x6C, 0x28))))

    def cried(addr, size):
        if not seen:
            location = nds.u32(field[0] + 0x1C)
            seen.append((nds.u32(location), *(nds.u32(sc.PLAYER_RECORD + o) for o in (0x64, 0x6C, 0x28))))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, TRAVEL): on515, sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(600):
        if f == 4:
            nds.hold()
        nds.run(1)
        if seen:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return (seen[0] if seen else None, struct.unpack("<5I", nds.read(RECORD3, 20)), at515[0] if at515 else None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    eggs0, most0, eggs1, most1 = counts(nds)
    check("413 grows by the two eggs", eggs1 - eggs0 == 2, (eggs0, eggs1))
    check("502 L 30 grows by 2 (levels 29 and 30)", most1 - most0 == 2, (most0, most1))
    there, record, start = travelled(nds, False)
    check("515 to 412 (2, 3) facing 1", there == (412, 2, 3, 1), there)
    check("515 keeps the house's place in record 3, no warp, facing 1", start is not None and record[0] == start[0]
          and record[1] == 0xFFFFFFFF and record[2:4] == start[1:3] and record[4] == 1, (record, start))
    for face in (2, 3):
        _, record, start = travelled(nds, False, face)
        check(f"facing {face} at 515: record 3 still faces 1", record[4] == 1 and start[3] == face, (record, start))
    back, record, start = travelled(nds, True)
    check("516 after it brings the player back", start is not None and back is not None and back[:3] == start[:3],
          (back, start))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
