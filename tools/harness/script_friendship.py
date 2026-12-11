"""Command 441, a party member's friendship (script-commands/400-499.md, Command 441), from the house state as trade_swap.py: the
test-bed script after 73 is rewritten to give two level-5 Turtwig (150), set 0x8000 to 1, and run `441 0x4000 0x8000`.
As 441 starts, member 1's friendship (section A +0x0C) is set to `value`, its section data encrypted again with the
new checksum. Checked, each in its own process: left as given it is 70, Turtwig's base friendship; set, it is 160, 60
and 10. About 1 minute.
usage: run.sh script_friendship.py ROM [value]
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

OUT, SLOT = 0x4000, 0x8000
UNSET = 0x1234
BASE = 70   # Turtwig's (personal byte 0x14)
GIVEN = -1  # the case that sets nothing
CASES = (GIVEN, 160, 60, 10)


def set_friendship(nds: Nds, slot: int, value: int) -> None:
    at = bt.PARTY + slot * bt.ENTRY
    e = nds.read(at, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    raw = bytearray(struct.pack("<64H", *bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)))
    a = 32 * bt.ORDERS[(pid >> 13 & 31) % 24].index("A")
    raw[a + 0x0C] = value
    halves = list(struct.unpack("<64H", raw))
    new_check = sum(halves) & 0xFFFF
    nds.write(at + 6, struct.pack("<H", new_check))
    nds.write(at + 8, struct.pack("<64H", *bt.crypt(halves, new_check)))


def case(rom: str, value: int) -> bool:
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    nds.write(sc.variable(OUT), sc.words(UNSET))
    give = sc.words(150, 387, 5, 0, 0x800C)

    def on73(addr, size):
        script = give + give + sc.words(40, SLOT, 1, 441, OUT, SLOT, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def on441(addr, size):
        if value != GIVEN:
            set_friendship(nds, 1, value)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 441): on441}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(300)
    got = nds.u16(sc.variable(OUT))
    nds.close()
    want = BASE if value == GIVEN else value
    ok = got == want
    print(f"{'ok  ' if ok else 'FAIL'} friendship {'as given' if value == GIVEN else value}: 441 gives {got}", flush=True)
    return ok


def main() -> int:
    if len(sys.argv) == 3:
        return 0 if case(sys.argv[1], int(sys.argv[2])) else 1
    failed = 0
    for value in CASES:
        failed += subprocess.run([sys.executable, "-I", __file__, sys.argv[1], str(value)]).returncode != 0
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
