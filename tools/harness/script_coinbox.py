"""Commands 117, 118 and 119, the coins box (script-commands/100-199.md, Commands 117, 118 and 119), from the house state of
script_commands.py, with script_moneybox.py's run: the test-bed script after 73 is rewritten to the case's commands, a
cry and 2, and 12 frames later the top screen's BG3 map is read. Checked, each from a fresh load:
- `117 20 1` puts a box of 10 x 2 tiles at (20, 1), numbered from 0x29 in palette 13, in the money box's frame (palette
  11, tiles from 0x3D9) one tile out all round, and nothing else;
- `117 21 3` puts it at (21, 3);
- 117 then 118 leaves BG3 empty; 117 then 119 leaves the same map as 117;
- after `114 20 1`, `117 20 6` adds the coins box below the money box, the two frames sharing a row.
About 1 min. usage: run.sh script_coinbox.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_moneybox as mb  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

OPEN, CLOSE, REDRAW, OPEN_MONEY = 117, 118, 119, 114
COLUMNS, ROWS, FIRST = 10, 2, 0x29  # the money box's 40 tiles come first


def box_at(rows: list[list[int]], x: int, y: int) -> dict:
    """The tiles of a coins box at (x, y) with its frame: {(x, y): tile}, -1 for a frame tile."""
    want = {}
    for r in range(-1, ROWS + 1):
        for c in range(-1, COLUMNS + 1):
            inside = 0 <= r < ROWS and 0 <= c < COLUMNS
            want[x + c, y + r] = mb.BOX_PALETTE << 12 | (FIRST + COLUMNS * r + c) if inside else -1
    return want


def matches(rows: list[list[int]], want: dict) -> bool:
    for (cx, cy), tile in want.items():
        got = rows[cy][cx]
        if tile == -1 and (got >> 12 != mb.FRAME_PALETTE or not mb.FRAME_FIRST <= got & 0x3FF < mb.FRAME_FIRST + 9):
            return False
        if tile != -1 and got != tile:
            return False
    return True


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)

    def used(rows):
        return sum(1 for row in rows for t in row if t)

    marker = words(mb.CRY, 1, 0, mb.END)
    opened, _ = mb.ran(nds, words(OPEN, 20, 1) + marker)
    want = box_at(opened, 20, 1)
    check("117 20 1: a 10 x 2 box at (20, 1)", matches(opened, want) and used(opened) == len(want))
    moved, _ = mb.ran(nds, words(OPEN, 21, 3) + marker)
    check("117 21 3: the box at (21, 3)", matches(moved, box_at(moved, 21, 3)) and used(moved) == len(want))
    closed, _ = mb.ran(nds, words(OPEN, 20, 1, CLOSE) + marker)
    check("117 then 118: BG3 empty", used(closed) == 0)
    redrawn, _ = mb.ran(nds, words(OPEN, 20, 1, REDRAW) + marker)
    check("117 then 119: the same map", redrawn == opened)
    both, _ = mb.ran(nds, words(OPEN_MONEY, 20, 1, OPEN, 20, 6) + marker)
    check("114 20 1 then 117 20 6: both boxes", matches(both, box_at(both, 20, 6))
          and all(both[1 + r][20 + c] == mb.BOX_PALETTE << 12 | (1 + mb.COLUMNS * r + c)
                  for r in range(mb.ROWS) for c in range(mb.COLUMNS)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
