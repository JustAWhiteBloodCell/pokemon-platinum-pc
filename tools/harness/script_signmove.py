"""Command 395, move a sign (script-commands/300-399.md, Command 395), from the test-bed script (script_commands.patched). The
house has no signs: its loaded events (the field system +0x14) count 0 signs and point to none (+0 and +0x10). As
MOVE (the routine 395 calls, r0 the field system) starts, the count is made 2 and the pointer a made-up array at
FAKE of two 20-byte records, (243, 654) and (10, 11) as x (+4) and y (+8). Checked: 395 (1, 0x8004, 650) with 0x8004
set to 243 by a 40 first writes record 1's x and y as 243 and 650; record 0 stays as it was.
About 15 s. usage: run.sh script_signmove.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

MOVE = 0x0203A594
FAKE = 0x023F0000  # main RAM the test bed does not use
RECORD = 20


def record(i: int, x: int, y: int) -> bytes:
    return struct.pack("<HHIIII", i, 0, x, y, 0, 0)


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    before = record(0, 243, 654) + record(1, 10, 11)

    def on_move(addr, size):
        events = n.u32(n.register("r0") + 0x14)
        n.write(events, struct.pack("<I", 2))
        n.write(events + 0x10, struct.pack("<I", FAKE))
        n.write(FAKE, before)

    n.hook("exec", MOVE, on_move)
    sc.patched(n, sc.words(40, 0x8004, 243, 395, 1, 0x8004, 650, 2))
    n.hook("exec", MOVE, None)
    after = n.read(FAKE, 2 * RECORD)
    ok = after == record(0, 243, 654) + record(1, 243, 650)
    print(f"{'ok  ' if ok else 'FAIL'} record 1 to (243, 650), record 0 kept: {after.hex()}", flush=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
