"""Command 774, the list menu shown from a kept place (script-commands/700-799.md, Command 774), from the house state
of script_commands.py, as script_listmenu.py runs 71: the test-bed script after its 73 is rewritten to `40 0x8005 A`,
`40 0x8006 B`, `68 20 1 0 1 0x8004`, twenty `70 entry 0xFF n` (n = 0 to 19), `774 0x8005 0x8006` and cries of 0x8005,
0x8006 and 0x8004, so the cries give the first row shown, the cursor's row in the window and the answer. Keys are held
2 frames each, 6 frames apart, from 774's frame + 10. Checked, each from a fresh load:
- A at (5, 2) gives option 7, and (5, 2) stays;
- downs from (5, 2): the cursor runs to row 4, then the list scrolls under it: (5, 3), (5, 4), (6, 4);
- up from (5, 2), on a row at or above 3, scrolls: (4, 3);
- downs to the end stop at (12, 7), option 19; ups back stop at (0, 0); neither wraps;
- right from (0, 0) is eight downs: (4, 4);
- B gives 0xFFFE (68's cancel 1).
About 3 min. usage: run.sh script_scroll_list.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

OPTIONS = 20
SHOW_FROM = 774
CRIES = words(76, 0x8005, 0, 76, 0x8006, 0, 76, 0x8004, 0, 2)


def patch(top: int, row: int) -> bytes:
    head = words(40, 0x8005, top, 40, 0x8006, row) + struct.pack("<HBBBBH", 68, 20, 1, 0, 1, 0x8004)
    return head + b"".join(words(70, n, 0xFF, n) for n in range(OPTIONS)) + words(SHOW_FROM, 0x8005, 0x8006) + CRIES


def shown(nds: Nds, top: int, row: int, keys: list[str], frames=300) -> tuple | None:
    """(first row, cursor row, answer) from the cries, with `keys` pressed in turn."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch(top, row))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, SHOW_FROM): lambda a, n: log.append(("show", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        start = next((e[1] for e in log if e[0] == "show"), None)
        if start is not None:
            for i, key in enumerate(keys):
                at = start + 10 + 6 * i
                if f == at:
                    nds.hold(key)
                if f == at + 2:
                    nds.hold()
        nds.run(1)
        if sum(e[0] == "cry" for e in log) >= 3:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    cries = [e[2] for e in log if e[0] == "cry"]
    return tuple(cries[:3]) if len(cries) >= 3 else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = shown(nds, 5, 2, ["a"])
    check("A at (5, 2) gives option 7", got == (5, 2, 7), got)
    got = [shown(nds, 5, 2, ["down"] * n + ["a"]) for n in (1, 2, 3)]
    check("downs run the cursor to row 4, then scroll", got == [(5, 3, 8), (5, 4, 9), (6, 4, 10)], got)
    got = shown(nds, 5, 2, ["up", "a"])
    check("up on row 2 scrolls, the cursor on row 3", got == (4, 3, 7), got)
    got = [shown(nds, 0, 0, ["down"] * 25 + ["a"]), shown(nds, 12, 7, ["up"] * 25 + ["a"])]
    check("downs stop at (12, 7), ups at (0, 0)", got == [(12, 7, 19), (0, 0, 0)], got)
    got = shown(nds, 0, 0, ["right", "a"])
    check("right is eight downs", got == (4, 4, 8), got)
    got = shown(nds, 5, 2, ["b"])
    check("B cancels", got is not None and got[2] == 0xFFFE, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
