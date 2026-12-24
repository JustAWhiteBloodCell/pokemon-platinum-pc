#!/usr/bin/env python3
"""431's word 0 after 432 (script-commands/400-499.md, The Day Care), from the house state of script_commands.py, whose
party is empty: the test-bed script after its 73 is rewritten to two gifts (150), a Turtwig for party slot 0 and a
Chimchar for slot 1, the case's commands and a cry. Three runs, the same but for these:
- A: `431 0 1 0x8004` (word 0 = the name in the last slot, Chimchar's);
- B: `431 0 0 0x8004` (word 0 = Turtwig's);
- C: `431 0 1 0x8004`, then `432 1`, which leaves the last member in the Day Care.
Word 0 is read after the cry at WORD0: a u16 capacity, a u16 length and the mark every one of the game's text buffers
has (0xB6F8D2ED), then the codes and 0xFFFF. Checked: A and B hold names of 8 and 7 letters, all characters; the party
is 2 in A and 1 in C; and C's word is A's: 431 copied the letters, and taking the member away did not change them.
About 10 s. usage: run.sh day_care_word.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_teach_move as tm  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402
from script_contest_words import ran  # noqa: E402

GIVE, SPECIES, LEAVE = 150, 431, 432
TURTWIG, CHIMCHAR, LEVEL = 387, 390, 5
FIRST_SLOT, LAST_SLOT = 0, 1
RAM, WORD0, MARK, END = 0x02000000, 0x022A6880, 0xB6F8D2ED, 0xFFFF
CHARACTERS = range(0x100, 0x200)


def word0(ram: bytes) -> list[int] | None:
    """Word 0's codes, or none when the buffer is not there or does not end where its length says."""
    at = WORD0 - RAM
    capacity, length, mark = struct.unpack_from("<HHI", ram, at)
    if mark != MARK or length >= capacity:
        return None
    codes = struct.unpack_from(f"<{length + 1}H", ram, at + 8)
    return list(codes[:-1]) if codes[-1] == END else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}", flush=True)

    gifts = words(GIVE, TURTWIG, LEVEL, 0, 0x800D) + words(GIVE, CHIMCHAR, LEVEL, 0, 0x800D)
    last = words(SPECIES, 0, LAST_SLOT, 0x8004)
    cases = {"A": last, "B": words(SPECIES, 0, FIRST_SLOT, 0x8004), "C": last + words(LEAVE, LAST_SLOT)}
    names, members = {}, {}
    for case, commands in cases.items():
        log = ran(nds, gifts + commands, SPECIES)
        check("start" in log and "cry" in log, f"{case}: 431 runs and the script reaches the cry")
        if "after" not in log:
            return 1
        names[case] = word0(log["after"])
        members[case] = nds.u32(tm.BLOCK0 + tm.PARTY_COUNT)
    a, b, c = (names[k] for k in "ABC")
    check(all(n and all(code in CHARACTERS for code in n) for n in (a, b)) and (len(a), len(b)) == (8, 7),
          f"A and B hold names, of {len(a or [])} and {len(b or [])} letters")
    check((members["A"], members["C"]) == (2, 1), f"the party is {members['A']} in A and {members['C']} after 432")
    check(a is not None and c == a, "after 432 word 0 still holds the last member's name")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
