"""Commands 826 and 827, a choice menu placed by its right or bottom edge (script-commands/800-899.md, Commands 826 and 827),
from the house state of script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to
`64 20 12 0 1 0x8004`, the case's 826 or 827 (a byte operand), two or three `66` options, `67` and a cry. The menu's
box on the top screen, 30 frames in, is the bounding box of the pixels that differ from the same script with a count
down (3) in place of 67. Checked, each from a fresh load:
- with no 826 the box (its frame included) starts at (154, 90), 6 pixels left of and above tile (20, 12);
- 826 1: the box moves left by a whole number of tiles, about its width, keeping its size, so its right side is where
  its left side was; 826 0 leaves it in place;
- 827 1 moves it up 32 pixels with two options and 48 with three: 2 tiles a row;
- 826 1 and 827 1 together move it both ways;
- each 826 or 827 holds the script for a frame: 67 comes 2 frames later per command (the frame's parity).
About 3 min. usage: run.sh script_edge.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

W, H = 256, 192


def built(x: int, y: int, edges: bytes, options=((0, 7), (1, 9)), show=True) -> bytes:
    """The menu's commands; with `show` False a 400-frame count down (3) stands where 67 is."""
    head = struct.pack("<HBBBBH", 64, x, y, 0, 1, 0x8004)
    end = words(67) if show else words(40, 0x8005, 200) + words(3, 0x8005)
    return head + edges + b"".join(struct.pack("<HBB", 66, e, k) for e, k in options) + end + words(76, 25, 0, 2)


def screen(nds: Nds, patch: bytes, at: int) -> tuple:
    """The frame 67 runs at (None: it does not), and the top screen at frame `at`."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 67): lambda a, n: log.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(at + 1):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1, render=2 if f == at else 0)
    for a in hooks:
        nds.hook("exec", a, None)
    return (log[0] if log else None), nds.screens()[:W * H * 3]


def shown(nds: Nds, x: int, y: int, edges: bytes, at: int = 30, options=((0, 7), (1, 9))) -> tuple:
    """The frame of 67 and the menu's box (left, top, right, bottom) in pixels at frame `at`: where the screen differs
    from the same script with a wait in place of 67."""
    f67, menu = screen(nds, built(x, y, edges, options), at)
    _, plain = screen(nds, built(x, y, edges, options, show=False), at)
    xs, ys = [], []
    for i in range(0, W * H * 3, 3):
        if menu[i:i + 3] != plain[i:i + 3]:
            xs.append(i // 3 % W)
            ys.append(i // 3 // W)
    return f67, ((min(xs), min(ys), max(xs), max(ys)) if xs else None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    edge = lambda *pairs: b"".join(struct.pack("<HB", c, v) for c, v in pairs)  # noqa: E731
    f0, plain = shown(nds, 20, 12, b"")
    check("no 826: the box's frame starts 6 pixels left of tile 20", plain and plain[0] == 154 and plain[1] == 90,
          (f0, plain))
    f1, right = shown(nds, 20, 12, edge((826, 1)))
    dx = plain[0] - right[0]
    check("826 1: moved left a whole number of tiles, about its width, as wide", f1 == f0 + 2 and dx % 8 == 0 and
          abs(dx - (plain[2] - plain[0])) <= 16 and right[1:4:2] == plain[1:4:2] and right[2] - right[0] == plain[2] -
          plain[0], (f1, right, dx))
    check("826 0: in place", shown(nds, 20, 12, edge((826, 0)))[1] == plain, None)
    _, down = shown(nds, 20, 12, edge((827, 1)))
    check("827 1, two rows: up 32 pixels", down == (plain[0], plain[1] - 32, plain[2], plain[3] - 32), down)
    _, three = shown(nds, 20, 12, b"", options=((0, 7), (1, 9), (2, 11)))
    _, three_up = shown(nds, 20, 12, edge((827, 1)), options=((0, 7), (1, 9), (2, 11)))
    check("827 1, three rows: up 48 pixels", three and three_up == (three[0], three[1] - 48, three[2], three[3] - 48),
          (three, three_up))
    f2, both = shown(nds, 20, 12, edge((826, 1), (827, 1)))
    check("826 1 and 827 1", f2 == f0 + 4 and both == (right[0], down[1], right[2], down[3]), (f2, both))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
