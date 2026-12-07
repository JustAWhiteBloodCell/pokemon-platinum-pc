"""Command 55, a signboard built without a message (game-scripts.md, Signboards), from the house state of
script_commands.py. A first run builds a board with 54 and opens it with 56 3, to learn the board's address (the
routine at 0x021E1B40 is given it). Then, each from a fresh load, the test-bed script after 73 is rewritten to `55 style
picture`, 57 and a cry, and the board's bytes +0x10-0x13 are read each frame. Checked:
- by the end of 55's frame the picture is at +0x10, the style at +0x12, and +0x13 is 0x80: its request (1) is
  served in the same frame;
- 57 after it lets the script on one frame later (the cry at 55's frame + 1);
- styles 2 and 3 (the one the ROM's 55s use) do the same, and a picture written as a variable's id (0x8004) is kept
  as the number, not looked up.
About 1 min. usage: run.sh script_board55.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402


def board_address(nds: Nds) -> int:
    """The board's address, from a 54 and a 56 3 after its 73."""
    patch = struct.pack("<HBBHH", 54, 11, 0, 0, 0x8004) + struct.pack("<HB", 56, 3) + words(57) + words(76, 25, 0, 2)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    at = []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.BOARD_REQUEST: lambda a, n: at.append(nds.register("r0"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(90):
        if f == 4:
            nds.hold()
        nds.run(1)
        if at:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return at[0]


def built(nds: Nds, board: int, style: int, picture: int) -> tuple:
    """Frames of 55, of the cry, and each change of the board's bytes +0x10-0x13 as (frame, picture, style,
    request byte), from just before 55 runs."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    patch = struct.pack("<HBH", 55, style, picture) + words(57) + words(76, 25, 0, 2)

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: log.append(("cry", frame[0])),
             sc.handler(nds, 55): lambda a, n: log.append(("55", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    rows, last = [], None
    for f in range(60):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(k == "55" for k, _ in log):
            picture_now, style_now, request = struct.unpack("<HBB", nds.read(board + 0x10, 4))
            row = (picture_now, style_now, request)
            if row != last:
                rows.append((f, *row))
                last = row
        if any(k == "cry" for k, _ in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((f for k, f in log if k == "55"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return start, cry, rows


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    board = board_address(nds)
    print(f"     board at {board:#x}", flush=True)
    start, cry, rows = built(nds, board, 0, 5)
    check("55 builds the board, served in its own frame", rows[:1] == [(start, 5, 0, 0x80)], (start, rows))
    check("57 lets the script on a frame later", start is not None and cry == start + 1, (start, cry))
    got = [built(nds, board, s, 0x8004)[::2] for s in (2, 3)]
    check("styles 2 and 3, a picture 0x8004 kept as written, served at once",
          [(start, rows[:1]) for start, rows in got] == [(1, [(1, 0x8004, s, 0x80)]) for s in (2, 3)], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
