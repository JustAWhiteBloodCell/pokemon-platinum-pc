"""Command 676, a count of the friend roster's entries (script-commands/600-699.md, Command 676), from the house state
of script_commands.py: as the test-bed script's 73 starts, entries of the 32 of 12 bytes at save section 29 + 0x40
are written (the section found as script_egg_waiting.py finds section 8), and the script after 73 is rewritten to
`676 0x8004` and a cry of 0x8004 plus 1. Checked, each from a fresh load:
- as found: 0;
- an entry's first u32 at 0x800 or 0x1000 (bits 11 and 12, the explainer's 2-bit state) counts; at 0x7FF or
  0xFFFFE7FF, or with any of bytes 4-11 set and that state 0, it does not; all twelve bytes 0xFF counts;
- entries 0, 5 and 31 at 0x1800 give 3;
- the answer comes in 676's frame.
About 1 min. usage: run.sh script_friend_count.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_egg_waiting as ew  # noqa: E402
import script_party_dex as pd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

COUNT = 676
SECTION, AT, ENTRY, ENTRIES = 29, 0x40, 12, 32


def answer(nds: Nds, entries: dict) -> tuple:
    def at73(n):
        base = ew.SAVE + 0x14 + n.u32(ew.SAVE + 0x2002C + 16 * SECTION) + AT
        n.write(base, bytes(ENTRY * ENTRIES))
        for i, e in entries.items():
            n.write(base + ENTRY * i, e)
    log = pd.ran(nds, words(COUNT, 0x8004) + pd.to_cry(0x8004), COUNT, at73=at73, frames=30)
    cries = [e for e in log if e[0] == "cry"]
    start = next((e[1] for e in log if e[0] == COUNT), None)
    return (cries[0][2] - 1 if cries else None, cries[0][1] - start if cries and start is not None else None)


def first(word: int) -> bytes:
    return struct.pack("<I", word) + bytes(ENTRY - 4)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    log = pd.ran(nds, words(COUNT, 0x8004) + pd.to_cry(0x8004), COUNT, frames=30)
    found = next((e[2] - 1 for e in log if e[0] == "cry"), None)
    failed += found != 0
    print(f"{'ok  ' if found == 0 else 'FAIL'} as found: {found}", flush=True)
    for name, entries, want in (("0x800", {0: first(0x800)}, 1), ("0x1000", {0: first(0x1000)}, 1),
                                ("0x7FF", {0: first(0x7FF)}, 0), ("0xFFFFE7FF", {0: first(0xFFFFE7FF)}, 0),
                                ("bytes 4-11", {0: bytes(4) + b"\xff" * 8}, 0), ("all 0xFF", {0: b"\xff" * ENTRY}, 1),
                                ("0, 5 and 31", {i: first(0x1800) for i in (0, 5, 31)}, 3)):
        got = answer(nds, entries)
        failed += got != (want, 0)
        print(f"{'ok  ' if got == (want, 0) else 'FAIL'} {name}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
