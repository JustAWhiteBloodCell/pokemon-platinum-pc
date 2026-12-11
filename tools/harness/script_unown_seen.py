"""Command 644, the count of Unown forms seen (script-commands/600-699.md, Command 644), from the house state of
script_commands.py: as the test-bed script's 73 starts, the Pokédex's list of Unown forms (save section 7 + 0x10C,
28 bytes, found from the save's section table) is written, and the script after 73 is rewritten to `644 V` and a cry.
Checked, each from a fresh load:
- V gets the count of bytes before the list's first 0xFF: 0 with all 0xFF, 3 with 0, 1, 2 first, 1 with 27 first,
  27 with only the last byte 0xFF, 28 with no 0xFF; bytes after the first 0xFF do not count (0, 0xFF, 5 gives 1);
- the cry comes in the frame 644 runs, and the game's error routine is not called.
The explainer named the routines. About 1 min. usage: run.sh script_unown_seen.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

UNOWN_SEEN, CRY, ERROR = 644, 76, 0x02022974
SAVE = 0x0227E1B0 - 0x14
DEX_SECTION, SECTION_TABLE, SECTION_ROW = 7, 0x2002C, 16
UNOWN_LIST, FORMS, END = 0x10C, 28, 0xFF
OUT = sc.LEFT_SIGN
CASES = [
    ([], 0), ([0, 1, 2], 3), ([27], 1), (list(range(FORMS - 1)), FORMS - 1), (list(range(FORMS)), FORMS),
    ([0, END, 5], 1),
]


def unown_list(nds: Nds) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + SECTION_TABLE + SECTION_ROW * DEX_SECTION) + UNOWN_LIST


def ran(nds: Nds, forms: list[int], out: int = OUT) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(unown_list(nds), bytes(forms + [END] * (FORMS - len(forms))))
            nds.write(sc.variable(OUT), words(0xFFFF))
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(UNOWN_SEEN, out, CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, UNOWN_SEEN): lambda a, n: got.setdefault("644", frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.u16(sc.variable(OUT)))),
             ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(300):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = 0
    for forms, count in CASES:
        got = ran(nds, forms)
        ok = "cry" in got and got["cry"] == (got.get("644"), count) and "error" not in got
        print(f"{'ok  ' if ok else 'FAIL'} list {forms} then 0xFF: V = {count} in 644's frame" + ("" if ok else f": {got}"))
        failed += not ok
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
