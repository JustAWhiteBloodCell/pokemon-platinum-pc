"""The game's table of save blocks in RAM (script-commands/500-599.md, Command 574): from the house state of
script_commands.py, block n's offset in block 0's copy is the u32 at the save (the word at 0x021C0794) + 0x2002C +
16 n. Checked: block 0 at 0, 1 at 0x64, 0x1E at 0xA4C0 and 0x1F (the Mystery Gift's) at 0xB4C0; the RAM address of
block 0 is 0x0227E1B0. About 10 s. usage: run.sh save_block_table.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

SAVE_POINTER, TABLE, ENTRY, DATA = 0x021C0794, 0x2002C, 16, 0x14
BLOCK0 = 0x0227E1B0
WANT = {0: 0, 1: 0x64, 0x1E: 0xA4C0, 0x1F: 0xB4C0}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    save = nds.u32(SAVE_POINTER)
    failed = 0
    for block, want in WANT.items():
        got = nds.u32(save + TABLE + ENTRY * block)
        ok = got == want and save + DATA == BLOCK0
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} block {block:#x}: offset {got:#x}, block 0 at {save + DATA:#x}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
