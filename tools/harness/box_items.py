"""The box app's move-items mode (docs/re/boxes.md, Move items), from box_deposit.py's start: the test-bed script gives
Turtwig holding a Potion and Chimchar holding nothing (150), with one Potion in the Bag, then `171 3`. The app opens on
the box; five Downs reach PARTY POKéMON and A opens the party. The context's hand (+ 0x112) is read from the app's
context (r0 at 0x021D0DA8), the Bag's Potions from the medicine pocket. Checked:
a. A on member 0 and A on the first entry (TAKE): the Potion is in the hand and member 0's entry changes at once;
b. three Downs and A on EXIT, then B on the grid asks to put it away; A (Yes): the Bag has two Potions, the hand none;
c. the hand set to the Griseous Orb (112), A on member 0 and A on the first entry (GIVE): refused, the hand keeps it
   and member 0's entry is unchanged.
About 1 min. usage: run.sh box_items.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import box_deposit as bd  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CONTEXT_AT = 0x021D0DA8
HAND = 0x112
ITEMS_MODE = 3
TURTWIG, CHIMCHAR, POTION, GRISEOUS_ORB = 387, 390, 17, 112
BAG = 0x0227E1B0 + 0x630
MEDICINE, POCKET_SLOTS = 0x51C, 40


def potions(nds: Nds) -> int:
    for i in range(POCKET_SLOTS):
        item, count = struct.unpack("<HH", nds.read(BAG + MEDICINE + 4 * i, 4))
        if item == POTION:
            return count
    return 0


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    context: list[int] = []
    nds.hook("exec", CONTEXT_AT, lambda a, s: None if context else context.append(nds.register("r0")))
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def hand() -> int:
        return nds.u32(context[0] + HAND) & 0xFFFF

    def member0() -> bytes:
        return nds.read(bd.section(nds, bd.PARTY) + bd.PARTY_FIRST, bd.PARTY_ENTRY)

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    script = words(bd.GIVE, TURTWIG, 5, POTION, bd.TAKEN) + words(bd.GIVE, CHIMCHAR, 5, 0, bd.TAKEN)
    script += words(bd.BOXES_COMMAND) + bytes([ITEMS_MODE]) + words(bd.END)

    def on73(addr, size):
        nds.write(BAG + MEDICINE, bytes(4 * POCKET_SLOTS))
        nds.write(BAG + MEDICINE, struct.pack("<HH", POTION, 1))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    nds.hook("exec", sc.handler(nds, 73), on73)
    bd.keys(nds, f"a:{bd.OPENED}")
    nds.hook("exec", sc.handler(nds, 73), None)
    bd.keys(nds, "down:30,down:30,down:30,down:30,down:30,a:60")
    before = member0()
    bd.keys(nds, "a:60,a:60,none:60")
    check("a. taken into the hand", hand() == POTION and member0() != before, (hand(), member0() != before))
    bd.keys(nds, "down:30,down:30,down:30,a:60,b:60,none:30,a:60,none:90")
    check("b. put away into the Bag", hand() == 0 and potions(nds) == 2, (hand(), potions(nds)))
    nds.write(context[0] + HAND, struct.pack("<H", GRISEOUS_ORB))
    bd.keys(nds, "down:30,down:30,down:30,down:30,down:30,a:60")
    before = member0()
    bd.keys(nds, "a:60,a:60,none:90")
    check("c. the Griseous Orb refused", hand() == GRISEOUS_ORB and member0() == before, (hand(), member0() == before))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
