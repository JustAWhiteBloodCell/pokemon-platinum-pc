"""Commands 839 and 835, a floor's name and an accessory's name with its article into a buffer
(script-commands/800-899.md,
Commands 839 and 835), from the house state of script_commands.py: as the test-bed script's 73 starts, the script
after 73 is rewritten to the command and a cry, and the routines that fill a buffer are hooked. Checked, each from a
fresh load:
- `839 1 n` for floors 0 to 5 calls the floor-name routine at 0x0200C338 with buffer 1 in r1 and the floor in r2;
- `835 2 7` calls the accessory routine at 0x0200BFE4 with buffer 2 in r1 and the accessory 7 in r2.
The text banks and entries the routines read are not checked here. About 1 min. usage: run.sh script_buffer_floor.py
ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

BUFFER_FLOOR, BUFFER_ACCESSORY_WITH_ARTICLE = 839, 835
FLOOR_NAME, ACCESSORY_NAME = 0x0200C338, 0x0200BFE4  # the routines that fill a buffer
FLOORS = 6
CRY, CRY_SPECIES = 76, 25


def ran(nds: Nds, command: bytes, routine: int) -> list:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    seen = []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, command + struct.pack("<HHHH", CRY, CRY_SPECIES, 0, 2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", routine, lambda a, n: seen.append((nds.register("r1"), nds.register("r2"))))
    nds.hold("a")
    for f in range(12):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", sc.handler(nds, 73), None)
    nds.hook("exec", routine, None)
    return seen


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    cases = [(f"839 1 {floor}", struct.pack("<HBB", BUFFER_FLOOR, 1, floor), FLOOR_NAME, [(1, floor)])
             for floor in range(FLOORS)]
    cases.append(("835 2 7", struct.pack("<HBH", BUFFER_ACCESSORY_WITH_ARTICLE, 2, 7), ACCESSORY_NAME, [(2, 7)]))
    failed = 0
    for name, command, routine, want in cases:
        got = ran(nds, command, routine)
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got} (want {want})", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
