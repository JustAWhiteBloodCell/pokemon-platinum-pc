"""Where the save keeps the field poison's step count (field-movement.md, Poison; saves.md, The location), from
box_deposit.py's start, one member with poison and 20 HP. Checked, as the player walks left and right in the house:
- over 9 steps one u16 alone of the save's section 6 goes up by 1 a step and round from 3 to 0, and the HP falls on
  the steps that bring it to 0;
- with the value 3, 2, 1 or 0 written there, the first HP falls on step 1, 2, 3 or 4.
Prints its place in the section and in block 0. About 1 min. usage: run.sh tools/harness/script_poison_count.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import box_deposit as bd  # noqa: E402
import field_poison as fp  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_shoes import SAVE  # noqa: E402

TABLE, ROW = SAVE + 0x2002C, 16  # the sections' offsets; the row before's length is up to the next offset
DATA, SECTION, STEPS, HP = SAVE + 0x14, 6, 9, 20


def walk(nds: Nds, steps: int, at: int, size: int) -> list:
    """After each step: the section's u16s and the member's HP."""
    def tile():
        return nds.read(sc.PLAYER_RECORD + 0x58, 4) + nds.read(sc.PLAYER_RECORD + 0x60, 4)

    out, last = [], tile()
    for f in range(fp.WALK_FRAMES):
        nds.hold("left" if (f // fp.TURN_FRAMES) % 2 == 0 else "right")
        nds.run(1)
        if tile() != last:
            last = tile()
            nds.run(2)  # the step's end, whose chain counts
            out.append((struct.unpack(f"<{size // 2}H", nds.read(at, size)), fp.member(nds, 0)[1]))
            if len(out) == steps:
                break
    nds.hold()
    return out


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=bd.ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print("\nok  " if ok else "\nFAIL", name + ":", got, flush=True)

    def start():
        bd.start(nds, [387], [])
        fp.set_member(nds, 0, fp.POISON, HP)
        first, after = (nds.u32(TABLE + ROW * k) for k in (SECTION, SECTION + 1))
        return DATA + first, after - first

    at, size = start()
    rows = walk(nds, STEPS, at, size)
    counts = [k for k in range(size // 2)
              if all(b[0][k] == (a[0][k] + 1) % fp.STRIDE for a, b in zip(rows, rows[1:]))]
    check("one u16 of section 6 counts the steps, 0 to 3", len(rows) == STEPS and len(counts) == 1,
          [hex(2 * k) for k in counts])
    if len(counts) == 1:
        place = 2 * counts[0]
        values = [r[0][counts[0]] for r in rows]
        hp = [r[1] for r in rows]
        fell = [k for k in range(1, STEPS) if hp[k] < hp[k - 1]]
        check("the HP falls as it comes to 0", fell == [k for k in range(1, STEPS) if values[k] == 0], (values, hp))
        print("\nsection 6 +", hex(place), "block 0 +", hex(at - DATA + place), flush=True)
        for value in range(fp.STRIDE):
            at, size = start()
            nds.w16(at + place, value)
            hp = [r[1] for r in walk(nds, fp.STRIDE, at, size)]
            want = fp.STRIDE - value
            check(f"{value} written: the first HP falls on step {want}",
                  [h < HP for h in hp] == [k + 1 >= want for k in range(fp.STRIDE)], hp)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
