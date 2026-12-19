"""Which colours the Pokétch takes from the color changer's set (docs/re/poketch-art.md, The colours), from the house
state of script_commands.py: save section 5's first byte (RAM 0x0227F310) gets colour c in bits 3-5, then the
test-bed script's 73 is rewritten to 305 (give the Pokétch) and 307 12 (the marking map). The lower screen's BG and OBJ
palettes (sub engine, 0x05000400 and 0x05000600, 16 rows of 16 colours each) are read with the clock shown and again
after the lower side button pages to the marking map, and each row is matched against the rows of `poketch.narc`
member 0's eight sets. Printed: for each c, which palette rows hold which set's rows. Checked: some BG row holds set
c's first row, with the clock and with the map, for c 0 and 5.
About 30 s. usage: run.sh poketch_colours.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import poketch_checks as pc  # noqa: E402
from ndsfs import Narc, Rom, lz10_member  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SUB_BG, SUB_OBJ = 0x05000400, 0x05000600
ROWS, ROW_BYTES = 16, 32
SETS, SET_ROWS = 8, 2
COLOUR_SHIFT, COLOUR_MASK = 3, 0x38
COLOURS = (0, 5)


def sets(rom_path: str) -> list[list[bytes]]:
    rom = Rom(Path(rom_path).read_bytes())
    ids = {path: i for i, path in rom.names.items()}
    narc = Narc(rom.file(ids["graphic/poketch.narc"]))
    b = narc.member(0)
    b = lz10_member(b) or b
    start = 0x18 + struct.unpack_from("<I", b, 0x24)[0]
    return [[b[start + (s * SET_ROWS + r) * ROW_BYTES:start + (s * SET_ROWS + r + 1) * ROW_BYTES]
             for r in range(SET_ROWS)] for s in range(SETS)]


def rows(nds: Nds, base: int) -> list[bytes]:
    return [nds.read(base + r * ROW_BYTES, ROW_BYTES) for r in range(ROWS)]


def matches(palette: list[bytes], table: list[list[bytes]]) -> dict:
    found = {}
    for i, row in enumerate(palette):
        # the backdrop colour (entry 0) is shared; compare entries 1-15 with the top bit cleared
        mine = [w & 0x7FFF for w in struct.unpack("<16H", row)][1:]
        for s in range(SETS):
            for r in range(SET_ROWS):
                theirs = [w & 0x7FFF for w in struct.unpack("<16H", table[s][r])][1:]
                if mine == theirs and any(mine):
                    found.setdefault(i, []).append((s, r))
    return found


def main() -> int:
    table = sets(sys.argv[1])
    nds = Nds(sys.argv[1], jit=False)
    ok = True
    for c in COLOURS:
        pc.scripted(nds, words(305) + words(307, 12), until_cry=False)
        print(f"section 5 byte 0 after 305: {nds.u8(pc.SECTION5):#x}")
        first = nds.u8(pc.SECTION5)
        nds.write(pc.SECTION5, bytes([(first & ~COLOUR_MASK) | (c << COLOUR_SHIFT)]))
        # the palette is loaded as an app opens: page once round to the clock again
        nds.touch(pc.BUTTON_X, pc.UPPER_Y)
        nds.run(pc.TOUCH_FRAMES)
        nds.touch(None)
        nds.run(pc.SETTLE_FRAMES)
        seen = []
        for when in ("clock", "map"):
            bg, obj = matches(rows(nds, SUB_BG), table), matches(rows(nds, SUB_OBJ), table)
            print(f"c={c} {when} (app {nds.u8(pc.SECTION5 + pc.SHOWN)}): BG rows {bg}; OBJ rows {obj}")
            seen.append(any((c, 0) in v for v in bg.values()))
            shot = Path(__file__).resolve().parents[2] / ".harness" / "scratch" / "ec" / f"poketch_c{c}_{nds.u8(pc.SECTION5 + pc.SHOWN)}.png"
            shot.parent.mkdir(parents=True, exist_ok=True)
            nds.run(2, render=2)
            nds.screenshot(shot, screen="bottom")
            nds.touch(pc.BUTTON_X, pc.LOWER_Y)
            nds.run(pc.TOUCH_FRAMES)
            nds.touch(None)
            nds.run(pc.SETTLE_FRAMES)
        ok = ok and all(seen)
    print("ok" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
