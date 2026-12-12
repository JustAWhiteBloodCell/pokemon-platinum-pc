"""Commands 560, 561 and 563 (script-commands/500-599.md, Commands 560, 561 and 563), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to a gift of Turtwig (150),
then the commands asked, `38 0x800C 1` and a cry of 0x800C. As the first command asked starts, bytes of the member's
sections may be set (script_ribbons.py's setbytes); at the cry its sections are read back. Checked, each from a fresh
load:
- 561 0 K, for each K from 0 to 79, sets exactly one ribbon bit, the one its field id (the table at 0x020F51AC, by the
  explainer) gives: fields 25-52 are A + 0x1C bits 0-27, 78-109 B + 0x14 bits 0-31, 123-142 C + 0x18 bits 0-19;
- 561's K may be a variable; 561 sets the bit of the slot asked;
- 560 0x800C 0 K gives 1 with that bit set and 0 without, for K 24 (field 102) and 0 (field 98);
- 563 0x800C 0 gives the sum of A + 0x10 to + 0x15, the six effort values: 510, 63 for 1, 2, 4, 8, 16 and 32, and
  1,530 for 255 each, with no clamp;
- each goes on in its own frame: the cry comes in 561's, 560's or 563's frame.
The explainer named the routines and the table. About 3 min. usage: run.sh script_ribbon_give.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
import script_ribbons as sr  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TURTWIG, CHIMCHAR = 387, 390
# Each ribbon's field id, by the explainer's reading of the table at 0x020F51AC.
FIELDS = [98] + list(range(78, 98)) + list(range(99, 110)) + [25] + list(range(123, 143)) + list(range(26, 53))
RUNS = {"A": (0x1C, 25, 28), "B": (0x14, 78, 32), "C": (0x18, 123, 20)}  # section: offset, first field, count


def sections(nds: Nds, slot: int) -> dict:
    e = nds.read(bt.PARTY + bt.ENTRY * slot, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    s = bytes(struct.pack("<64H", *bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)))
    order = bt.ORDERS[(pid >> 13 & 31) % 24]
    return {sec: s[32 * order.index(sec):32 * order.index(sec) + 32] for sec in "ABCD"}


def ribbons(secs: dict) -> set:
    """The fields whose ribbon bit is set."""
    out = set()
    for sec, (off, first, count) in RUNS.items():
        word = struct.unpack_from("<I", secs[sec], off)[0]
        out |= {first + b for b in range(count) if word >> b & 1}
    return out


def ran(nds: Nds, asked: bytes, command: int, sets=(), species=(TURTWIG,), slot=0) -> tuple:
    """The cry's 0x800C less 1, the ribbon fields of member `slot` at the cry, and the frames from `command` to it."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(a, n):
        gifts = b"".join(words(150, s, 5, 0, 0x800D) for s in species)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, gifts + asked + words(38, 0x800C, 1, 76, 0x800C, 0, 2))

    def oncommand(a, n):
        if "at" not in got:
            got["at"] = frame[0]
            sr.setbytes(nds, 0, list(sets))

    def oncry(a, n):
        if "cry" not in got:
            got["cry"] = (frame[0], nds.register("r0") - 1, ribbons(sections(nds, slot)))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): oncommand, sc.CRY: oncry}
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
    if "cry" not in got or "at" not in got:
        return None, None, None
    return got["cry"][1], got["cry"][2], got["cry"][0] - got["at"]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    wrong = [(k, sorted(r)) for k in range(80) if (r := ran(nds, words(40, 0x800C, 0, 561, 0, k), 561)[1]) != {FIELDS[k]}]
    check("561 sets each ribbon's own bit", wrong, [])
    check("561 from a variable", ran(nds, words(40, 0x8001, 24, 40, 0x800C, 0, 561, 0, 0x8001), 561)[1:], ({102}, 0))
    check("561 on slot 1", ran(nds, words(40, 0x800C, 0, 561, 1, 24), 561, species=(TURTWIG, CHIMCHAR), slot=1)[1],
          {102})
    b102, b98 = ("B", 0x14 + (102 - 78) // 8, 1 << (102 - 78) % 8), ("B", 0x14 + (98 - 78) // 8, 1 << (98 - 78) % 8)
    got = [ran(nds, words(560, 0x800C, 0, k), 560, s)[0::2] for k, s in ((24, [b102]), (24, []), (0, [b98]), (0, []))]
    check("560 reads the bit", got, [(1, 0), (0, 0), (1, 0), (0, 0)])
    evs = [(252, 252, 6, 0, 0, 0), (1, 2, 4, 8, 16, 32), (255,) * 6]
    got = [ran(nds, words(563, 0x800C, 0), 563, [("A", 0x10 + i, v) for i, v in enumerate(e)])[0::2] for e in evs]
    check("563 sums the six effort values", got, [(510, 0), (63, 0), (1530, 0)])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
