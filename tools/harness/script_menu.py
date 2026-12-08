"""The choice menu, commands 64-67 (game-scripts.md, Choice menus), from the house state of script_commands.py: as
the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `64 x y cursor cancel 0x8004` (or 65), `66 entry value`
for each option, `67`, and a cry of 0x8004, so the cry's argument is the answer. Keys are held 2 frames each at the
frames given, counted from 67's frame. Checked, each from a fresh load:
- 64 writes 0xEEEE to the variable (a cry of 0x8004 right after it gives 0xEEEE);
- A gives the value of the option under the cursor; down moves it; with two options a second down stays;
- B gives 0xFFFE with cancel 1, and is ignored with cancel 0;
- A at 67 + 0 to 4 is ignored and at 67 + 5 counts; the cry comes 4 frames after a press at 67 + 20 (64), 5 after one
  at 67 + 5 or + 31, and 5 after a press at 67 + 20 with 65;
- 65 runs the same flow, and so does 69, its B cancelling with cancel 1.
About 3 min. usage: run.sh script_menu.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CRY_OF = words(76, 0x8004, 0, 2)


def menu(options, cursor=0, cancel=1, command=64):
    head = struct.pack("<HBBBBH", command, 20, 1, cursor, cancel, 0x8004)
    return head + b"".join(struct.pack("<HBB", 66, e, k) for e, k in options) + words(67)


def asked(nds: Nds, patch: bytes, presses: list[tuple[int, str]], frames=120) -> tuple:
    """The cry's argument, the frame of 67 and of the cry, with `presses` (frame after 67, key)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + CRY_OF)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 67): lambda a, n: log.append(("67", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    start = None
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        start = next((e[1] for e in log if e[0] == "67"), None)
        if start is not None:
            for at, key in presses:
                if f == start + at:
                    nds.hold(key)
                if f == start + at + 2:
                    nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "67"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2] if cry else None), start, (cry[1] if cry else None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    two = [(0, 7), (1, 9)]
    got = asked(nds, struct.pack("<HBBBBH", 64, 20, 1, 0, 1, 0x8004), [])
    check("64 writes 0xEEEE", got[0] == 0xEEEE, got)
    got = asked(nds, menu(two), [(20, "a")])
    check("A on the first option, the cry 4 frames later", got[0] == 7 and got[2] - got[1] == 24, got)
    got = [asked(nds, menu(two), [(10, "down"), (20, "a")])[0], asked(nds, menu(two), [(10, "down"), (16, "down"),
                                                                                       (24, "a")])[0]]
    check("down moves to the second, a second down stays", got == [9, 9], got)
    got = [asked(nds, menu(two), [(10, "b")])[0], asked(nds, menu(two, cancel=0), [(10, "b"), (20, "a")])[0]]
    check("B cancels with cancel 1, is ignored with cancel 0", got == [0xFFFE, 7], got)
    got = [asked(nds, menu(two), [(k, "a"), (40, "down"), (50, "a")])[0] for k in (0, 1, 2, 3, 4)]
    check("A at 67 + 0 to 4 is ignored", got == [9] * 5, got)
    got = [asked(nds, menu(two), [(k, "a")]) for k in (5, 31)]
    check("A at 67 + 5 and + 31 counts, the cry 5 frames later", [(v, c - s - k) for (v, s, c), k in zip(got, (5, 31))]
          == [(7, 5), (7, 5)], got)
    got = asked(nds, menu(two, command=65), [(10, "down"), (20, "a")])
    check("65 runs the same flow, the cry 5 frames after A", got[0] == 9 and got[2] - got[1] == 25, got)
    got = [asked(nds, menu(two, command=69), keys) for keys in ([(10, "down"), (20, "a")], [(10, "b")])]
    check("69 runs as 65", got[0][0] == 9 and got[0][2] - got[0][1] == 25 and got[1][0] == 0xFFFE, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
