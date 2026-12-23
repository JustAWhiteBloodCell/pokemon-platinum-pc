"""Command 278, the link contest record (field-menus.md, The contest record; saves.md, Section 33), from the house
state of script_commands.py: as the test-bed script's 73 starts, save section 33 (block 0 + its offset in the game's
table of sections) gets the counts 100 x category + place + 1, the script after 73 becomes 278 and a cry, and the
upper screen is written to .harness/scratch/menu_contest_record.png 60 frames later. Each count shows in its
category's row and its place's column. It prints the section's offset (0xCE80). About 30 s.
usage: run.sh menu_contest_record.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORD, CRY, SECTION = 278, 76, 33
SAVE = 0x0227E1B0 - 0x14
CATEGORIES, PLACES = 5, 4
OUT = ROOT / ".harness/scratch/menu_contest_record.png"


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(addr, size):
        if done:
            return
        done.append(1)
        offset = nds.u32(SAVE + 0x2002C + 16 * SECTION)
        print(f"section {SECTION} at block 0 + {offset:#x}", flush=True)
        counts = [100 * c + p + 1 for c in range(CATEGORIES) for p in range(PLACES)]
        nds.write(SAVE + 0x14 + offset, struct.pack(f"<{len(counts)}H", *counts))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(RECORD, CRY, 1, 0, 2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(60)
    nds.run(2, render=2)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    nds.screenshot(str(OUT), "top")
    print(f"wrote {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
