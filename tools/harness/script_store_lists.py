"""Commands 135 and 143, an entry into save section 12's other lists (script-commands/100-199.md, Commands 135 and
143), as script_store_add.py runs 131, from the house state of script_commands.py: `135 A B 0x8004` or
`143 A B 0x8004` and a cry of 0x8004, with the lists set before 73 starts and read at the cry. Checked, each from a
fresh load:
- 135 puts A's low byte in the first 0 of the 40 bytes at + 0x8D8, and 0x8004 gets 1; B changes nothing; all 40 used:
  0 and no change;
- 143 puts A's low byte in the first 0 of the 40 bytes at + 0x950 and B's at the same index of the 40 at + 0x978, and
  0x8004 gets 1; all 40 used: 0 and no change;
- neither touches the other lists, nor the 200 bytes at + 0x810 (131's);
- the cry comes in the command's frame.
About 1 min. usage: run.sh script_store_lists.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION = 12
STORE_AT, LISTS_END = 0x810, 0x9A0  # 131's 200 bytes, then the three lists of 40
SECOND, THIRD, THIRD_PAIRS, LIST = 0x8D8, 0x950, 0x978, 40


def added(nds: Nds, command: int, a: int, b: int, preset: dict) -> tuple:
    """The answer, the frames from the command to the cry, and the bytes from + 0x810 to the lists' end at the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION)

    def on73(addr, size):
        for at, data in preset.items():
            nds.write(section + at, data)
        whole = words(40, 0x8004, 0x77) + words(command, a, b, 0x8004) + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, whole)

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = (frame[0], nds.register("r0"))
            got["bytes"] = nds.read(section + STORE_AT, LISTS_END - STORE_AT)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a_, n: got.setdefault("start", frame[0]),
             sc.CRY: oncry}
    for at, f in hooks.items():
        nds.hook("exec", at, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for at in hooks:
        nds.hook("exec", at, None)
    return got["cry"][1], got["cry"][0] - got["start"], got["bytes"]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def at(b, off):
        return b[off - STORE_AT]

    zeros = {STORE_AT: bytes(LISTS_END - STORE_AT)}
    ans, late, b = added(nds, 135, 0x1205, 0x777, zeros)
    rest = bytearray(b)
    rest[SECOND - STORE_AT] = 0
    check("135 into empty lists", ans == 1 and late == 0 and at(b, SECOND) == 5 and not any(rest), (ans, late, b[SECOND - STORE_AT:SECOND - STORE_AT + 4].hex()))
    ten = {**zeros, SECOND: bytes([9] * 10)}
    ans, late, b = added(nds, 135, 6, 0, ten)
    check("135 after 10 used", ans == 1 and at(b, SECOND + 10) == 6 and at(b, SECOND + 11) == 0, (ans, at(b, SECOND + 10)))
    full = {**zeros, SECOND: bytes([9] * LIST)}
    ans, late, b = added(nds, 135, 6, 0, full)
    check("135 into a full list", ans == 0 and b[SECOND - STORE_AT:SECOND - STORE_AT + LIST] == bytes([9] * LIST), ans)
    ans, late, b = added(nds, 143, 0x0207, 0x0303, zeros)
    rest = bytearray(b)
    rest[THIRD - STORE_AT] = rest[THIRD_PAIRS - STORE_AT] = 0
    check("143 into empty lists", ans == 1 and late == 0 and at(b, THIRD) == 7 and at(b, THIRD_PAIRS) == 3 and not any(rest),
          (ans, late, at(b, THIRD), at(b, THIRD_PAIRS)))
    some = {**zeros, THIRD: bytes([1] * 3), THIRD_PAIRS: bytes([2] * 5)}
    ans, late, b = added(nds, 143, 4, 8, some)
    check("143 after 3 used", ans == 1 and at(b, THIRD + 3) == 4 and at(b, THIRD_PAIRS + 3) == 8, (ans, at(b, THIRD + 3), at(b, THIRD_PAIRS + 3)))
    full = {**zeros, THIRD: bytes([1] * LIST)}
    ans, late, b = added(nds, 143, 4, 8, full)
    check("143 into a full list", ans == 0 and not any(b[THIRD_PAIRS - STORE_AT:THIRD_PAIRS - STORE_AT + LIST]), ans)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
