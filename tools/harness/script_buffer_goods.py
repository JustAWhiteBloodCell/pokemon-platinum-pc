"""Commands 830, 223, 224, 225 and 829, a name into a buffer (script-commands/800-899.md, Command 830 and Command 829;
200-299.md, Commands 223, 224 and 225), as script_buffer_floor.py runs 839, from the house state of script_commands.py: as the test-bed script's
73 starts, the script after 73 is rewritten to the command and a cry, and the routines that fill a buffer and the
message archive's bank loader (0x0200B144, as script_bank_message.py) are hooked. Checked, each from a fresh load:
- `830 0 5` and `830 2 0x8004` with 0x8004 at 9 call 0x0200BCB8 with buffer 0 and 2 in r1, goods 5 and 9 in r2 (the
  slot a raw byte, the goods a value), and the loader takes bank 627;
- `223 1 0x8004` calls 0x0200BC80 with buffer 1 and 9, and the loader takes bank 626;
- `829 1 0x8004` calls 0x0200B77C with buffer 1 and 9, and the loader takes bank 394;
- `224 1 0x8004` calls 0x0200BB04 with buffer 1 and 9, and the loader takes bank 630;
- `225 1 0x8004` calls 0x0200BA94 with buffer 1 and 9, and the loader takes bank 628;
- each command's cry comes in its own frame.
About 1 min. usage: run.sh script_buffer_goods.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LOADER = 0x0200B144
# Each command: the routine that fills its buffer, and the bank it loads.
CASES = {830: (0x0200BCB8, 627), 223: (0x0200BC80, 626), 829: (0x0200B77C, 394),
         224: (0x0200BB04, 630), 225: (0x0200BA94, 628)}


def ran(nds: Nds, command: int, slot: int, value: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"calls": [], "banks": []}
    routine, _ = CASES[command]

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(40, 0x8004, 9) + words(command) + bytes([slot]) + value + words(76, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: got.setdefault("start", frame[0]),
             routine: lambda a, n: got["calls"].append((nds.register("r1"), nds.register("r2"))),
             LOADER: lambda a, n: got["banks"].append(nds.register("r2")),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(20):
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
    for command, slot, value, want in ((830, 0, words(5), 5), (830, 2, words(0x8004), 9), (223, 1, words(0x8004), 9),
                                       (829, 1, words(0x8004), 9), (224, 1, words(0x8004), 9),
                                       (225, 1, words(0x8004), 9)):
        g = ran(nds, command, slot, value)
        ok = (slot, want) in g["calls"] and CASES[command][1] in g["banks"] and g.get("cry") == g.get("start")
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {command} {slot} {want}: {g}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
