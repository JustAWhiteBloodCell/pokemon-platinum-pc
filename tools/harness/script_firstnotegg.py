"""Command 583, the first party slot that is not an egg (script-commands/500-599.md, Command 583), from the house state as
trade_swap.py: the test-bed script after 73 is rewritten to give two level-5 Turtwig (150) and run `583 0x4000`.
As 583 starts, the egg bit (bit 30 of the IV word, section B +0x10) of the first `eggs` members is set, their
section data encrypted again with the new checksum. Checked, each in its own process: no egg gives 0, an egg in slot 0
gives 1, both eggs give 0. About 1 minute.
usage: run.sh script_firstnotegg.py ROM [eggs]
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

OUT = 0x4000
UNSET = 0x1234
EGG_BIT = 1 << 30
CASES = {0: 0, 1: 1, 2: 0}   # eggs at the front: the slot 583 gives


def make_egg(nds: Nds, slot: int) -> None:
    at = bt.PARTY + slot * bt.ENTRY
    e = nds.read(at, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    raw = bytearray(struct.pack("<64H", *bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)))
    b = 32 * bt.ORDERS[(pid >> 13 & 31) % 24].index("B")
    ivs = struct.unpack_from("<I", raw, b + 0x10)[0] | EGG_BIT
    struct.pack_into("<I", raw, b + 0x10, ivs)
    halves = list(struct.unpack("<64H", raw))
    new_check = sum(halves) & 0xFFFF
    nds.write(at + 6, struct.pack("<H", new_check))
    nds.write(at + 8, struct.pack("<64H", *bt.crypt(halves, new_check)))


def case(rom: str, eggs: int) -> bool:
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    nds.write(sc.variable(OUT), sc.words(UNSET))
    give = sc.words(150, 387, 5, 0, 0x800C)

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, give + give + sc.words(583, OUT, 2))

    def on583(addr, size):
        for slot in range(eggs):
            make_egg(nds, slot)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 583): on583}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(300)
    got = nds.u16(sc.variable(OUT))
    nds.close()
    ok = got == CASES[eggs]
    print(f"{'ok  ' if ok else 'FAIL'} {eggs} egg(s) at the front: 583 gives {got}", flush=True)
    return ok


def main() -> int:
    if len(sys.argv) == 3:
        return 0 if case(sys.argv[1], int(sys.argv[2])) else 1
    failed = 0
    for eggs in CASES:
        failed += subprocess.run([sys.executable, "-I", __file__, sys.argv[1], str(eggs)]).returncode != 0
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
