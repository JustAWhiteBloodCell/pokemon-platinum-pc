"""Commands 811 and 796 (script-commands/800-899.md, Commands 811 and 796), from the house state of script_commands.py: as
the test-bed script's 73 starts, the script after 73 is rewritten to gifts (150) of two Pokémon, `811 0x800C` (or
`796 0x800C S`) and a cry of 0x800C plus 1. As the command starts, party members may get section B + 0x18 bit 0 (the
explainer's field 0x6E, `guess`: the fateful-encounter bit) or the egg bit (section B + 0x10, bit 30), their checksums
made again. 796 gives the first slot of species S with the bit and no egg bit, else 0xFF (its cry 0x100).
usage: run.sh script_event_member.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIVE, CHECK, FIND, CRY = 150, 811, 796, 76
REGIGIGAS, TURTWIG, OTHER = 486, 387, 485
EVENT_HALF, EVENT_BIT = 12, 0x0001  # section B halfword + 0x18, bit 0
EGG_HALF, EGG_BIT = 9, 0x4000  # section B halfword + 0x12 (bits 16-31 of + 0x10), bit 30


def mark(nds: Nds, slot: int, half: int, bit: int) -> None:
    at = bt.PARTY + bt.ENTRY * slot
    e = nds.read(at, bt.ENTRY)
    pid, flags, check = struct.unpack_from("<IHH", e)
    s = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
    s[16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("B") + half] |= bit
    check = sum(s) & 0xFFFF
    nds.write(at, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *bt.crypt(s, check)))


def ran(nds: Nds, species: tuple, marks=(), find=None) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        gifts = b"".join(words(GIVE, s, 5, 0, 0x800D) for s in species)
        asked = words(CHECK, 0x800C) if find is None else words(FIND, 0x800C, find)
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  gifts + words(40, 0x800C, 7) + asked + words(38, 0x800C, 1, CRY, 0x800C, 0, 2))

    def on811(addr, size):
        got["at"] = frame[0]
        for slot, half, bit in marks:
            mark(nds, slot, half, bit)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, CHECK if find is None else FIND): on811,
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0") - 1))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(20):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return (got["cry"][1], got["cry"][0] - got["at"]) if "cry" in got and "at" in got else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    event = (EVENT_HALF, EVENT_BIT)
    cases = [("Regigigas, no bit", (TURTWIG, REGIGIGAS), (), 0),
             ("Regigigas in slot 1 with the bit", (TURTWIG, REGIGIGAS), ((1, *event),), 1),
             ("Regigigas in slot 0 with the bit", (REGIGIGAS, TURTWIG), ((0, *event),), 1),
             ("Regigigas with the bit, an egg", (TURTWIG, REGIGIGAS), ((1, *event), (1, EGG_HALF, EGG_BIT)), 0),
             ("species 485 with the bit", (TURTWIG, OTHER), ((1, *event),), 0),
             ("Turtwig with the bit", (TURTWIG, OTHER), ((0, *event),), 0)]
    found = [("796: Regigigas in slot 1 with the bit", (TURTWIG, REGIGIGAS), ((1, *event),), REGIGIGAS, 1),
             ("796: both with the bit, the first", (REGIGIGAS, REGIGIGAS), ((0, *event), (1, *event)), REGIGIGAS, 0),
             ("796: the second only", (REGIGIGAS, REGIGIGAS), ((1, *event),), REGIGIGAS, 1),
             ("796: no bit", (TURTWIG, REGIGIGAS), (), REGIGIGAS, 0xFF),
             ("796: the bit, an egg", (TURTWIG, REGIGIGAS), ((1, *event), (1, EGG_HALF, EGG_BIT)), REGIGIGAS, 0xFF),
             ("796: Turtwig asked, with the bit", (TURTWIG, REGIGIGAS), ((0, *event),), TURTWIG, 0),
             ("796: species 485 asked, absent", (TURTWIG, REGIGIGAS), ((0, *event),), OTHER, 0xFF)]
    for name, species, marks, find, want in [(*c[:3], None, c[3]) for c in cases] + found:
        got = ran(nds, species, marks, find)
        ok = got == (want, 0)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
