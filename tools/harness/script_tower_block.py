"""Command 477's cases that need no Tower work block (script-commands/400-499.md, Command 477), from the house state
of script_commands.py, each written after the test-bed script's 73 and read back by 76's cries:
- 477 100 0 V gives 1: outside the Tower there is no work block;
- 477 0x21 0 V gives 0, as every case the game leaves empty or does not know;
- 477 0x28 0 V gives 0; 477 0x28 0 0, as files 371 and 372 run it, writes its 0 to address 0, the start of the
  interrupt handler in ITCM (0x01FF8000);
- 477 5 0 V writes save section 6 + 0x3C: the zone, 0xFFFF, the player's x and z, 0 (five u32 read here as their
  low halves), and sets flag 0x966; 477 6 0 V clears the flag.
The explainer read the command (cmds-477-527-567-727.txt). About 1 min.
usage: run.sh script_tower_block.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
TOWER, V = 477, 0x8004
NO_BLOCK, EMPTY, SAVE_RETURN, CLEAR_RETURN = 100, 0x21, 5, 6
RETURN_FLAG = 0x966
ITCM = 0x01FF8000


def section(nds: Nds, n: int) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)


def ran(nds: Nds, patch: bytes) -> tuple[list, list, bool]:
    """The cries' first arguments, section 6's five words at + 0x3C, and flag 0x966, after the patch."""
    log = sc.patched(nds, patch + words(2))
    at = section(nds, 6) + 0x3C
    flag_at, bit = sc.flag(RETURN_FLAG)
    return [e[1] for e in log if e[0] == "cry"], [nds.u32(at + 4 * i) for i in range(5)], bool(nds.u8(flag_at) & bit)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        failed += not ok

    cries, _, _ = ran(nds, words(TOWER, NO_BLOCK, 0, V, 76, V, 0))
    check("100: no work block", cries == [1], cries)
    cries, _, _ = ran(nds, words(40, V, 7, TOWER, EMPTY, 0, V, 76, V, 0))
    check("0x21 writes 0", cries == [0], cries)
    cries, _, _ = ran(nds, words(40, V, 7, TOWER, 0x28, 0, V, 76, V, 0))
    check("0x28 writes 0", cries == [0], cries)
    seen = []
    cry = sc.handler(nds, 76)
    nds.hook("exec", cry, lambda _a, _n: seen.append(nds.u32(ITCM)))
    ran(nds, words(TOWER, 0x28, 0, V, 76, V, 0))
    ran(nds, words(TOWER, 0x28, 0, 0, 76, V, 0))
    nds.hook("exec", cry, None)
    check("0x28 with variable 0 clears the u16 at address 0", seen[1] == seen[0] & 0xFFFF0000 != seen[0],
          [hex(v) for v in seen])
    cries, words5, flagged = ran(nds, words(TOWER, SAVE_RETURN, 0, V))
    print("section 6 + 0x3C after 5:", [hex(w) for w in words5], "flag", flagged)
    check("5 sets flag 0x966 and -1 second", flagged and words5[1] == 0xFFFFFFFF and words5[4] == 0, (flagged, words5))
    cries, _, flagged = ran(nds, words(TOWER, SAVE_RETURN, 0, V, TOWER, CLEAR_RETURN, 0, V))
    check("6 clears it", not flagged, flagged)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
