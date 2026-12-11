"""Command 327's list, the badge mart (script-commands/300-399.md, Command 327; O65), from the house state of script_commands.py
with script_shop.py's run: as the test-bed script's 73 starts, the badge byte (block 0 + 0x82) is set, the ARM9 table at
0x020EBAFC (19 pairs of u16 item and u16 level, 4 bytes each) changed where a case says, and the test-bed script after 73
rewritten to `327 0` and a cry; the list the shop routine is given is read. Checked, each from a fresh load:
- for 0 to 8 badges (the low n bits set): the list is the table's items whose level is at most 1, 2, 2, 3, 3, 4, 4,
  5 and 6, in table order;
- badges 0b10000001 give the list of 2 badges: the count of bits decides, not which badges;
- with the first pair's level set to 6 and no badge, the first item is not in the list; with the last pair's level
  set to 1, the last item is.
About 3 min. usage: run.sh script_badgemart.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_shop as shop  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TABLE, PAIRS = 0x020EBAFC, 19
LEVELS = [1, 2, 2, 3, 3, 4, 4, 5, 6]


def stocked(nds: Nds, badges: int, levels: dict | None = None) -> list | None:
    """The items 327 gives the shop routine with `badges`, after setting pair i's level to levels[i]."""
    if levels:
        old = shop.Nds.load

        def load(self, path):
            old(self, path)
            for i, v in levels.items():
                self.w16(TABLE + 4 * i + 2, v)
        shop.Nds.load = load
        try:
            got = shop.shopped(nds, words(327, 0), False, frames=60, badges=badges, command=327)[1]
        finally:
            shop.Nds.load = old
    else:
        got = shop.shopped(nds, words(327, 0), False, frames=60, badges=badges, command=327)[1]
    return got[3] if got else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    nds.load(str(sc.HOUSE))
    pairs = [(nds.u16(TABLE + 4 * i), nds.u16(TABLE + 4 * i + 2)) for i in range(PAIRS)]
    print("table:", pairs, flush=True)
    for n in range(9):
        want = [item for item, level in pairs if level <= LEVELS[n]]
        got = stocked(nds, (1 << n) - 1)
        check(f"{n} badges", got == want, (len(got or []), got))
    check("badges 0b10000001", stocked(nds, 0b10000001) == [i for i, lv in pairs if lv <= LEVELS[2]], None)
    got = stocked(nds, 0, {0: 6})
    check("first pair at level 6, no badge", got == [i for i, lv in pairs[1:] if lv <= 1], got)
    got = stocked(nds, 0, {PAIRS - 1: 1})
    check("last pair at level 1, no badge", got == [i for i, lv in pairs[:-1] if lv <= 1] + [pairs[-1][0]], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
