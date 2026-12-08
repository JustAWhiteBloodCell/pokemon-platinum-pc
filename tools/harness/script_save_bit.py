"""Command 727, bit 0 of the byte at save section 10 + 0x74D (game-scripts.md, Command 727), from the house state of
script_commands.py: as the test-bed script's 73 starts, the byte is written and the script after 73 is rewritten to
`727 0x800C` and a cry of 0x800C. Section n lies at the save (block 0 - 0x14) + 0x14 + the word at save + 0x2002C +
16 x n. Checked, each from a fresh load:
- the byte 0, 1, 0xFE and 0xFF gives 0, 1, 0 and 1: bit 0 alone;
- the cry comes in 73's frame, 727 with it.
The explainer named the byte. About 30 s. usage: run.sh script_save_bit.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION, BYTE = 10, 0x74D
SAVE_BIT, CRY, ANSWER = 727, 76, 0x800C


def ran(nds: Nds, value: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        nds.write(SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION) + BYTE, bytes([value]))
        got["at"] = frame[0]
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(SAVE_BIT, ANSWER, CRY, ANSWER, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0")))}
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
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for value in (0, 1, 0xFE, 0xFF):
        got = ran(nds, value)
        ok = got.get("cry") == (got.get("at"), value & 1)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 727 with {value:#x}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
