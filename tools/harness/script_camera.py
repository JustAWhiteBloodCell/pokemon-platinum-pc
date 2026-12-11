"""Commands 102 and 103, the camera on special object 0xF1 (script-commands/700-799.md, Commands 102 and 103), from
the house
state of script_commands.py, as script_standin.py: as the test-bed script's 73 starts, the test-bed script after 73 is
rewritten to the case's commands, a walk of 0xF1 three tiles left (94 and 95) and a cry. The field system is at
script context +0x80 and its camera at the field system's +0x24; 120 frames on, the camera's +0x54 (the address of
the position it follows) and its x and z (+0x48 and +0x50, 16.16 tiles) are read. Checked, each from a fresh load:
- with no command, and after `776 4 9`, the camera follows the player's record (as with no command), and its x and z
  are the player's tile's middle, (4.5, 7.5) tiles;
- after `102 4 9` it follows the address two records (0x250 bytes) on, the stand-in's record (script_standin.py), and
  its x and z are the stand-in's tile after the walk, (1.5, 9.5);
- with 103 after the 95 it follows the player's record again.
About 1 min. usage: run.sh script_camera.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FIELD, CAMERA, FOLLOWS, X, Z = 0x80, 0x24, 0x54, 0x48, 0x50
RECORDS_ON = 0x250
TILE = 1 << 16


def walked(nds: Nds, patch) -> tuple:
    """The address the camera follows, and its x and z in tiles, after the case's commands and 0xF1's walk."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    field = []

    def on73(addr, size):
        context = nds.register("r0")
        field.append(nds.u32(context + FIELD))
        nds.write(nds.u32(context + 8) + 2, patch(10) + words(76, 25, 0, 2) + struct.pack("<HHHH", 14, 3, 0xFE, 0))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hold("a")
    for f in range(120):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", sc.handler(nds, 73), None)
    camera = nds.u32(field[0] + CAMERA)
    return nds.u32(camera + FOLLOWS), nds.u32(camera + X) / TILE, nds.u32(camera + Z) / TILE


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def walk(first, after=b""):
        return lambda n: first + struct.pack("<HHi", 94, 0xF1, n + len(after)) + words(95) + after

    player = walked(nds, lambda n: words(40, 0x8000, 0))
    check("no command", player[1:] == (4.5, 7.5), player)
    got = walked(nds, walk(words(776, 4, 9)))
    check("776", got == player, got)
    got = walked(nds, walk(words(102, 4, 9)))
    check("102", got == (player[0] + RECORDS_ON, 1.5, 9.5), got)
    got = walked(nds, walk(words(102, 4, 9), words(103)))
    check("102, then 103", got[0] == player[0], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
