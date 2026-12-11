"""Command 559 (script-commands/500-599.md, Command 559), from the house state of script_commands.py: as the test-bed script's 73
starts, the script after 73 is rewritten to gifts (150), `40 0x800C 7`, `559 0x800C`, `38 0x800C 1` and a cry of
0x800C. As 559 starts, bytes of the members' sections may be set (decrypted, set and encrypted again with the new
checksum). Checked, each from a fresh load, the cry giving 559's answer plus 1:
- one member with no ribbons: 0;
- one member with a byte at 0xFF: A + 0x1C, 0x1D, 0x1E, B + 0x14 to 0x17, C + 0x18, 0x19 give 8 each, A + 0x1F and
  C + 0x1A give 4; A + 0x1B, A + 0x00 and C + 0x1B give 0 (every other byte of the four sections gave 0 in a scan
  not kept here);
- A + 0x1F and C + 0x1A: bits 0-3 give 1 each, bits 4-7 0;
- two members, three of A + 0x1C's ribbons on one and two of the same and B + 0x14's first on the other: 4;
- the second member an egg (B + 0x13 bit 6) with a ribbon: 0;
- the cry comes 2 frames after 559 with one member, 4 with two and 0 with none: the scan's own time, not a wait.
The explainer named the routine and the table of 80 ribbons (0x020F51AC). About 2 min.
usage: run.sh script_ribbons.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402


def setbytes(nds: Nds, slot: int, sets: list) -> None:
    """Sets (section, offset, value) bytes of party member `slot`, its checksum made again."""
    at = bt.PARTY + bt.ENTRY * slot
    e = nds.read(at, bt.ENTRY)
    pid, flags, check = struct.unpack_from("<IHH", e)
    s = bytearray(struct.pack("<64H", *bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)))
    order = bt.ORDERS[(pid >> 13 & 31) % 24]
    for sec, off, val in sets:
        s[32 * order.index(sec) + off] = val
    h = list(struct.unpack("<64H", s))
    check = sum(h) & 0xFFFF
    nds.write(at, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *bt.crypt(h, check)))


def ran(nds: Nds, sets: list, species=(387,)) -> tuple:
    """559's answer, and the frames from 559 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(a, n):
        gifts = b"".join(words(150, s, 5, 0, 0x800D) for s in species)
        tail = words(40, 0x800C, 7, 559, 0x800C, 38, 0x800C, 1, 76, 0x800C, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, gifts + tail)

    def on559(a, n):
        got["at"] = frame[0]
        for slot, ss in sets:
            setbytes(nds, slot, ss)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 559): on559,
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0") - 1))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got.get("cry", (None, None))[1], (got["cry"][0] - got["at"]) if "cry" in got and "at" in got else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    check("no ribbons", ran(nds, []), (0, 2))
    full = {("A", 0x1C): 8, ("A", 0x1D): 8, ("A", 0x1E): 8, ("A", 0x1F): 4, ("B", 0x14): 8, ("B", 0x15): 8,
            ("B", 0x16): 8, ("B", 0x17): 8, ("C", 0x18): 8, ("C", 0x19): 8, ("C", 0x1A): 4, ("A", 0x1B): 0,
            ("A", 0x00): 0, ("C", 0x1B): 0}
    for (sec, off), want in full.items():
        check(f"{sec} + {off:#x} at 0xFF", ran(nds, [(0, [(sec, off, 0xFF)])])[0], want)
    for sec, off in (("A", 0x1F), ("C", 0x1A)):
        for bit in range(8):
            check(f"{sec} + {off:#x} bit {bit}", ran(nds, [(0, [(sec, off, 1 << bit)])])[0], 1 if bit < 4 else 0)
    shared = [(0, [("A", 0x1C, 0x07)]), (1, [("A", 0x1C, 0x03), ("B", 0x14, 0x01)])]
    check("two members, shared ribbons", ran(nds, shared, (387, 390)), (4, 4))
    check("an egg's ribbon", ran(nds, [(1, [("B", 0x14, 0x01), ("B", 0x13, 0x40)])], (387, 390))[0], 0)
    check("no party", ran(nds, [], ()), (0, 0))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
