"""The list menu, commands 68, 70 and 71 (game-scripts.md, List menus), from the house state of script_commands.py,
as script_menu.py runs 64-67: the test-bed script after its 73 is rewritten to `68 x y cursor cancel 0x8004`, a
`70 entry 0xFF value` for each option, `71` and a cry of 0x8004, so the cry's argument is the answer. Keys are held 2
frames each at the frames given, counted from 71's frame. Checked, each from a fresh load:
- 68 writes 0xEEEE to the variable;
- A gives the value of the option under the cursor, the cry 4 frames after a press at 71 + 20 and 5 after one at
  71 + 31; down moves the cursor, and a second down on the last of two stays;
- B gives 0xFFFE with cancel 1, and is ignored with cancel 0;
- A at 71 + 0 to 4 is ignored and at 71 + 5 counts;
- with 4 and with 5 options, up on the first stays and downs stop at the last: the list does not wrap, where 64's
  menu does (64 with 4 options: up on the first gives the last, five downs give the second; with 5, the first);
- 70's value may be a variable (0x8005 at 0x55 gives 0x55), and a value of 0x155 gives 0x55;
- after 64, 65 or 69 in 68's place, 70 and 71 run the same list: A, down and A, B, and up on the first of 4 stays,
  the cry 4 frames after A at 71 + 20 with 64 and 5 with 65 and 69.
About 5 min. usage: run.sh script_listmenu.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_menu as sm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402


def menu(options, cursor=0, cancel=1, command=68):
    head = struct.pack("<HBBBBH", command, 20, 1, cursor, cancel, 0x8004)
    return head + b"".join(words(70, e, 0xFF, k) for e, k in options) + words(71)


def asked(nds: Nds, patch: bytes, presses: list[tuple[int, str]], frames=120) -> tuple:
    """The cry's argument, the frame of 71 and of the cry, with `presses` (frame after 71, key)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + sm.CRY_OF)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 71): lambda a, n: log.append(("71", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        start = next((e[1] for e in log if e[0] == "71"), None)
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
    start = next((e[1] for e in log if e[0] == "71"), None)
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
    five = [(0, 7), (1, 9), (2, 11), (3, 13), (4, 15)]
    up = [(10, "up"), (20, "a")]
    downs = [(10, "down"), (16, "down"), (22, "down"), (28, "down"), (34, "down"), (42, "a")]
    got = asked(nds, struct.pack("<HBBBBH", 68, 20, 1, 0, 1, 0x8004), [])
    check("68 writes 0xEEEE", got[0] == 0xEEEE, got)
    got = [asked(nds, menu(two), [(k, "a")]) for k in (20, 31)]
    check("A on the first, the cry 4 and 5 frames later", [(v, c - s - k) for (v, s, c), k in zip(got, (20, 31))]
          == [(7, 4), (7, 5)], got)
    got = [asked(nds, menu(two), [(10, "down"), (20, "a")])[0],
           asked(nds, menu(two), [(10, "down"), (16, "down"), (24, "a")])[0]]
    check("down moves to the second, a second down stays", got == [9, 9], got)
    got = [asked(nds, menu(two), [(10, "b")])[0], asked(nds, menu(two, cancel=0), [(10, "b"), (20, "a")])[0]]
    check("B cancels with cancel 1, is ignored with cancel 0", got == [0xFFFE, 7], got)
    got = [asked(nds, menu(two), [(k, "a"), (40, "down"), (50, "a")])[0] for k in (0, 2, 4, 5)]
    check("A at 71 + 0 to 4 is ignored, at + 5 counts", got == [9, 9, 9, 7], got)
    got = [[asked(nds, menu(o), p)[0] for p in (up, downs)] for o in (five[:4], five)]
    check("the list does not wrap", got == [[7, 13], [7, 15]], got)
    got = [[sm.asked(nds, sm.menu(o), p)[0] for p in (up, downs)] for o in (five[:4], five)]
    check("64's menu wraps", got == [[13, 9], [15, 7]], got)
    got = [asked(nds, words(40, 0x8005, 0x55) + menu([(0, 0x8005), (1, 9)]), [(20, "a")])[0],
           asked(nds, menu([(0, 0x155), (1, 9)]), [(20, "a")])[0]]
    check("70's value: a variable, and its low byte", got == [0x55, 0x55], got)
    keys = ([(20, "a")], [(10, "down"), (20, "a")], [(10, "b")], up)
    got = {c: [asked(nds, menu(five[:4] if k is up else two, command=c), k) for k in keys] for c in (64, 65, 69)}
    check("64, 65 and 69 set up the list too",
          all([g[0] for g in v] == [7, 9, 0xFFFE, 7] and v[0][2] - v[0][1] == (24 if c == 64 else 25)
              for c, v in got.items()), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
