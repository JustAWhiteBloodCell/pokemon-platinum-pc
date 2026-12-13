"""Commands 500 and 532 (script-commands/500-599.md), from the house state with the test-bed script of
script_commands.py: after 73 the case's commands and a cry of 0x8004, whose species the cry routine is given.
- 500 V I: V gets the species a fossil item I revives into, from 7 pairs; an item not in them gives 0 (0x8004 set
  to 25 first, and the cry routine is given 0).
- 532 V: V gets save variable 0x403E (set by SetNumber first).
About 1 min. usage: run.sh script_fossils.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

FOSSIL, READ_403E, SET_NUMBER, CRY = 500, 532, 40, 76
OUT = 0x8004
# The fossils (items 99-105) and the species the explainer read for each (`likely` until this run).
REVIVED = {103: 142, 101: 138, 102: 140, 99: 345, 100: 347, 104: 410, 105: 408}


def cries(nds: Nds, script: bytes) -> list[int]:
    return [e[1] for e in sc.patched(nds, script + words(CRY, OUT, 0, 2)) if e[0] == "cry"]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(name, ok, got):
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {name}: {got}", flush=True)

    for item, species in REVIVED.items():
        got = cries(nds, words(FOSSIL, OUT, item))
        check(f"500 with item {item} gives species {species}", got == [species], got)
    got = cries(nds, words(SET_NUMBER, OUT, 25, FOSSIL, OUT, 1))
    check("500 with item 1, no fossil, gives 0", got == [0], got)
    got = cries(nds, words(SET_NUMBER, 0x403E, 25, READ_403E, OUT))
    check("532 reads 0x403E (25)", got == [25], got)
    got = cries(nds, words(SET_NUMBER, 0x403E, 133, READ_403E, OUT))
    check("532 reads 0x403E (133)", got == [133], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
