"""Commands 586 and 133, two reads of save section 12 (script-commands/500-599.md, Commands 586 and 133), from the
house state of
script_commands.py: as the test-bed script's 73 starts, section 12 is changed as each case says and the test-bed script
after 73 rewritten to the command with its answer in 0x8004, then a cry of 0x8004, so the cry's argument is the
answer. Section 12 lies at the save (block 0 - 0x14) + 0x14 + the word at save + 0x2002C + 16 x 12. Checked, each from
a fresh load:
- 586 gives the low 16 bits of the low 20 bits of section 12's word at + 0x88: 0 as found, 291 for 0x123, 0xFFF00123
  and 0x10123;
- 133 gives 1 as found, 0 with all 200 bytes at + 0x810 not 0, and 1 with any one of them 0 (the first, the last);
  its first two operands change nothing;
- the cry comes in the command's frame.
About 2 min. usage: run.sh script_underground.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
COUNT_AT, STORE_AT, STORE_SLOTS = 0x88, 0x810, 200


def answered(nds: Nds, command: int, patch: bytes, writes=()) -> tuple:
    """The answer `patch` leaves in 0x8004 with section 12's (offset, bytes) `writes`, and the frames from `command`
    to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 12)

    def on73(addr, size):
        for at, data in writes:
            nds.write(section + at, data)
        whole = words(40, 0x8004, 0x77) + patch + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, whole)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: log.append(("cmd", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "cmd"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    count = words(586, 0x8004)
    got = answered(nds, 586, count)
    check("586 as found", got == (0, 0), got)
    got = [answered(nds, 586, count, [(COUNT_AT, v.to_bytes(4, "little"))]) for v in (0x123, 0xFFF00123, 0x10123)]
    check("586 keeps the low 16 of the low 20 bits", got == [(0x123, 0)] * 3, got)

    room = words(133, 1, 1, 0x8004)
    got = answered(nds, 133, room)
    check("133 as found", got == (1, 0), got)
    full = bytes([1] * STORE_SLOTS)
    got = [answered(nds, 133, p, [(STORE_AT, full)]) for p in (room, words(133, 0x8005, 7, 0x8004))]
    check("133 with every slot used", got == [(0, 0)] * 2, got)
    got = [answered(nds, 133, room, [(STORE_AT, full), (STORE_AT + i, b"\0")]) for i in (0, STORE_SLOTS - 1)]
    check("133 with one slot free", got == [(1, 0)] * 2, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
