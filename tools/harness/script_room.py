"""Command 568, whether group 1 of save section 27 has room for an entry of a kind (script-commands/500-599.md, Command 568), from
the house state of script_commands.py: as the test-bed script's 73 starts, group 1 (section 27 + 0x18C, four entries of 0x30
bytes, kind at +0 and count at +1) is cleared and set as each case says, and the test-bed script after 73 rewritten to
`568 kind 0x8004` and a cry of 0x8004, so the cry's argument is the answer. Checked, each from a fresh load:
- an empty group gives 1 for kinds 1 and 3;
- an entry of the kind with count 0 gives 0; with count 1 0, with count 3 1;
- four entries of another kind, count 1, give 0; one of them with count 3 gives 1;
- kinds 2, 7, 11, 13, 14 and 19 give, in an empty group, the byte at section + 0xB7C, 0xB4C, 0xB7A, 0xB56, 0xB88 or
  0xBA6 as it is set (0 or 5), and 0 with no room, whatever the byte;
- kind 6 in an empty group gives bit 0 of save section 5's byte 0 (the Pokétch given, as 305 sets it): 1 set, 0
  clear; kind 9 gives 1 when section 14's record 0 starts with the u32 0x2345 and 0 with 0x1234 (empty); with no room
  both give 0, the bit set and the record 0x2345 (the explainer named both checks);
- the cry comes in 568's frame.
About 3 min. usage: run.sh script_room.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
GROUP = 0x18C
BYTES = {2: 0xB7C, 7: 0xB4C, 11: 0xB7A, 13: 0xB56, 14: 0xB88, 19: 0xBA6}
WATCH_SECTION, RECORDS_SECTION = 5, 14
RECORD_EMPTY, RECORD_USED = 0x1234, 0x2345


def answered(nds: Nds, kind: int, entries: list[tuple[int, int]], bytes_at: dict[int, int] | None = None,
             other: list[tuple] | None = None) -> tuple:
    """568's answer for `kind` with group 1 holding `entries` (kind, count) and section bytes `bytes_at` set, and the
    frames from 568 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 27)
    frame, log = [0], []

    def on73(addr, size):
        nds.write(section + GROUP, bytes(4 * 0x30))
        for i, (k, n) in enumerate(entries):
            nds.write(section + GROUP + 0x30 * i, bytes([k, n]))
        for off, v in (bytes_at or {}).items():
            nds.write(section + off, bytes([v]))
        for n, off, change in other or []:
            at = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n) + off
            nds.write(at, change(nds.read(at, 4)))
        patch = words(40, 0x8004, 0x77) + words(568, kind, 0x8004) + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 568): lambda a, n: log.append(("568", frame[0], 0)),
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
    start = next((e[1] for e in log if e[0] == "568"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = [answered(nds, 1, []), answered(nds, 3, [])]
    check("an empty group has room", got == [(1, 0), (1, 0)], got)
    got = [answered(nds, 1, [(1, n)])[0] for n in (0, 1, 3)]
    check("an entry of the kind: count 0, 1, 3", got == [0, 0, 1], got)
    got = [answered(nds, 1, [(1, 1), (5, 1), (5, 1), (5, 1)])[0], answered(nds, 1, [(1, 3), (5, 1), (5, 1), (5, 1)])[0]]
    check("the kind's entry among others, count 1 then 3", got == [0, 1], got)
    got = [answered(nds, 1, [(5, 1)] * 4)[0], answered(nds, 1, [(5, 1), (5, 1), (5, 3), (5, 1)])[0]]
    check("four of another kind, count 1, then one at 3", got == [0, 1], got)
    got = [answered(nds, k, [], {off: v})[0] for k, off in BYTES.items() for v in (0, 5)]
    check("kinds 2, 7, 11, 13, 14 and 19 give their byte", got == [0, 5] * len(BYTES), got)
    got = [answered(nds, k, [(k, 1)], {off: 5})[0] for k, off in BYTES.items()]
    check("with no room the byte is not read", got == [0] * len(BYTES), got)
    def watch(given: bool) -> list:
        return [(WATCH_SECTION, 0, lambda old: bytes([old[0] & ~1 | given]) + old[1:])]

    def record(word: int) -> list:
        return [(RECORDS_SECTION, 0, lambda old: word.to_bytes(4, "little"))]

    got = [answered(nds, 6, [], other=watch(g))[0] for g in (True, False)]
    check("kind 6 gives the Pokétch's bit", got == [1, 0], got)
    got = [answered(nds, 9, [], other=record(w))[0] for w in (RECORD_USED, RECORD_EMPTY)]
    check("kind 9 gives section 14's record 0 in use", got == [1, 0], got)
    got = [answered(nds, 6, [(6, 0)], other=watch(True))[0], answered(nds, 9, [(9, 0)], other=record(RECORD_USED))[0]]
    check("kinds 6 and 9 with no room", got == [0, 0], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
