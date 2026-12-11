#!/usr/bin/env python3
"""Which Battle Frontier record each number of command 712's pages shows (records-screen.md, The Battle Frontier's
record; O140). As records_shots.py, but as 73 starts, the u16 of every record id below 0x64 in save section 23 is
set to 1000 + the id, so each number on a page names its id; the Hall's species record (0x24) is set to C, so its
first row shows its streak. After OPEN frames the top screen is written to OUT/values-A-B.png (not for the
repository), and the pages are compared with `pt_menu --frontier A,B --values` (records-screen.md). About 20 s a
page. usage: run.sh records_frontier_values.py ROM OUT [A,B ...]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

FRONTIER = 712
OPEN = 90
SPECIES = 1  # C, the Hall's species
# Save section 23 in RAM: the save's pointer (the explainer's reading), its blocks from + 0x14, and its table of
# sections, 16 bytes a section: the number at + 0x20024, the size at + 0x20028 and the offset in the blocks at
# + 0x2002C. Section 23 is at block 0 + 0x68E0, 0x1630 bytes, as the battery save has it (saves.md).
SAVE_POINTER, BLOCKS, SECTION_NUMBER, SECTION_OFFSET, SECTION_ROW = 0x021C0794, 0x14, 0x20024, 0x2002C, 0x10
FRONTIER_SECTION = 23
RECORD_IDS, FIRST_VALUE, HALL_SPECIES_ID = 0x64, 1000, 0x24
PAGES = [(0, 1), (2, 1), (3, 1), (0, 2), (1, 3), (2, 2), (0, 4), (1, 4), (0, 5), (2, 5), (0, 6), (1, 0)]


def shoot(nds: Nds, out: Path, a: int, b: int) -> None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, opened, frame = [], [], [0]

    def on73(addr, size):
        if done:
            return
        done.append(1)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(FRONTIER, a, b, SPECIES) + words(76, 1, 0, 2))
        save = nds.u32(SAVE_POINTER)
        row = save + FRONTIER_SECTION * SECTION_ROW
        assert nds.u32(row + SECTION_NUMBER) == FRONTIER_SECTION
        section = save + BLOCKS + nds.u32(row + SECTION_OFFSET)
        values = [FIRST_VALUE + i for i in range(RECORD_IDS)]
        values[HALL_SPECIES_ID] = SPECIES
        nds.write(section, struct.pack(f"<{RECORD_IDS}H", *values))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, FRONTIER): lambda addr, n: opened.append(frame[0])}
    for addr, f in hooks.items():
        nds.hook("exec", addr, f)
    nds.hold("a")
    for f in range(2000):
        frame[0] = f
        if f == 4:
            nds.hold()
        r = f - opened[0] if opened else -1
        nds.run(1, render=1 if r in (OPEN - 1, OPEN) else 0)
        if r == OPEN:
            nds.screenshot(out / f"values-{a}-{b}.png", "both")
            break
    for addr in hooks:
        nds.hook("exec", addr, None)
    print(a, b, "opened" if opened else "never opened", flush=True)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    pages = [tuple(int(v) for v in p.split(",")) for p in sys.argv[3:]] or PAGES
    for a, b in pages:
        shoot(nds, out, a, b)
    return 0


if __name__ == "__main__":
    sys.exit(main())
