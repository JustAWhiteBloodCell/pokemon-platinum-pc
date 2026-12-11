"""Command 447, whether the Day Care has an egg waiting (script-commands/400-499.md, Command 447), from the house state of
script_commands.py: as the test-bed script's 73 starts, the u32 at save section 8 (the Day Care's record) + 0x1D8 is
written, and the script after 73 is rewritten to `447 0x800C`, a cry of 0x800C and 2; the cry's species is the answer.
Section 8 lies at the save (block 0 - 0x14) + 0x14 + the word at save + 0x2002C + 16 x 8. Checked, each from a fresh
load:
- the u32 at 0, 1, 0x80000000 and 0x12345678 gives 0, 1, 1 and 1;
- the answer comes in the command's frame.
The explainer named the record. About 30 s. usage: run.sh script_egg_waiting.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
DAY_CARE, EGG = 8, 0x1D8  # the save section and the waiting egg's personality in it
EGG_WAITING, ANSWER = 447, 0x800C


def ran(nds: Nds, egg: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}
    record = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * DAY_CARE)

    def on73(addr, size):
        nds.write(record + EGG, struct.pack("<I", egg))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(EGG_WAITING, ANSWER, 76, ANSWER, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0"))),
             sc.handler(nds, EGG_WAITING): lambda a, n: got.setdefault("cmd", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(12):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    got["record"] = hex(record)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for egg, want in ((0, 0), (1, 1), (0x80000000, 1), (0x12345678, 1)):
        got = ran(nds, egg)
        cry = got.get("cry", (None, None))
        ok = cry[1] == want and cry[0] == got.get("cmd")
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 447 with {egg:#x} at +0x1D8: {got} (want {want})", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
