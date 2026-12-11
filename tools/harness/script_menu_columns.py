"""Command 72, a choice menu in columns (script-commands/000-099.md, Command 72), from the house state of
script_commands.py: as
the test-bed script's 73 starts, the script after 73 is rewritten to `64 x 2 0 1 V` (x 7 unless said) (V a saved variable, 0x4080),
six `66 e e` options (e 0-5), `72 N` (a byte) or 67, and a cry. Keys are held 2 frames, 12 apart, from 30 frames after
the menu shows. Checked, each from a fresh load:
- with no key the script has not gone on 370 frames later, V 0xEEEE;
- 72 2 draws the options in 2 columns of 3 rows and 72 3 in 3 columns of 2, filled down each column first (read off
  the screen, `likely`); the presses agree: with N 2, A gives 0, down then A 1, right then A 3; with N 3, right twice
  then A 4 (at x 1); with N 1, right then A 0 and down then A 1; B gives 0xFFFE;
- the cry comes as many frames after the last key as with 67 and the same keys (A, and down then A);
- 72 3 at x 7, whose box runs past the screen's right edge: A sets V 0, and the script has not gone on 370 frames
  later (not explained; at x 1 and 4 it goes on).
About 1 min. usage: run.sh script_menu_columns.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

COLUMNS_MENU, MENU, CRY = 72, 67, 76
V, OPTIONS, UNCHOSEN, CANCELLED = sc.LEFT_SIGN, 6, 0xEEEE, 0xFFFE
X = [7]
FIRST_PRESS, GAP, HELD, FRAMES = 30, 12, 2, 400


def ran(nds: Nds, show: bytes, presses: list[str]) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    nds.write(sc.variable(V), words(0xFFFF))
    got, frame, done = {}, [0], []
    shown = sc.handler(nds, struct.unpack_from("<H", show)[0])

    def on73(addr, size):
        if not done:
            done.append(1)
            body = struct.pack("<HBBBBH", 64, X[0], 2, 0, 1, V)
            body += b"".join(struct.pack("<HBB", 66, e, e) for e in range(OPTIONS))
            nds.write(nds.u32(nds.register("r0") + 8) + 2, body + show + words(CRY, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, shown: lambda a, s: got.setdefault("shown", frame[0]),
             sc.CRY: lambda a, s: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    at = {}
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if "shown" in got and not at:
            at = {got["shown"] + FIRST_PRESS + GAP * i: k for i, k in enumerate(presses)}
        if f in at:
            nds.hold(at[f])
        if any(f == p + HELD for p in at):
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    last = max(at) if at else None
    return {"after": got["cry"] - last if "cry" in got and last is not None else got.get("cry"),
            "v": nds.u16(sc.variable(V))}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    got = ran(nds, struct.pack("<HB", COLUMNS_MENU, 2), [])
    check(f"72 2 with no key: no cry, V {UNCHOSEN:#x}", got == {"after": None, "v": UNCHOSEN}, got)
    for n, x, presses, want in ((2, 7, ["a"], 0), (2, 7, ["down", "a"], 1), (2, 7, ["right", "a"], 3),
                                (3, 1, ["right", "right", "a"], 4), (1, 7, ["right", "a"], 0), (1, 7, ["down", "a"], 1),
                                (2, 7, ["b"], CANCELLED)):
        X[0] = x
        got = ran(nds, struct.pack("<HB", COLUMNS_MENU, n), presses)
        check(f"72 {n} with {'+'.join(presses)}: V {want:#x}", got["v"] == want and got["after"] is not None, got)
        if presses in (["a"], ["down", "a"]):
            plain = ran(nds, words(MENU), presses)
            check(f"72 {n} with {'+'.join(presses)}: the cry {got['after']} frames on, as 67's",
                  plain["after"] == got["after"], plain)
    X[0] = 7
    got = ran(nds, struct.pack("<HB", COLUMNS_MENU, 3), ["a"])
    check("72 3 at x 7, its box past the screen's right edge: A sets V 0 and the script does not go on",
          got == {"after": None, "v": 0}, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
