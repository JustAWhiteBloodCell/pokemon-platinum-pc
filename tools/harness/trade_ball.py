"""The trade demo's ball in phases 0 and 6 (docs/re/trade.md, The ball): as trade_swap.py, trade 2 from the house
state. The words of main RAM that hold 26.5 (0x1A800, the ball's start height in phase 0) from the demo's frame 20
to 350 are found. For each, the 16 words from 0x10 before it are logged on every frame that changes them, from 340
to 520 and from 2150 to 2330, with the frames (from the demo's init) on which sound 1510 starts. About 1 minute.
usage: run.sh trade_ball.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

TRADE, GIVEN_LEVEL = 2, 17
INIT, SEQUENCE, BOUNCE = 0x02246C20, 0x02005748, 1510
RAM, RAM_SIZE = 0x02000000, 0x400000
START, KEPT = 0x1A800, (20, 350)
LOGGED = ((340, 520), (2150, 2330))
BEFORE, WORDS = 0x10, 16


def words(nds: Nds) -> memoryview:
    return memoryview(nds.read(RAM, RAM_SIZE)).cast("i")


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    init, bounces = [None], []

    def on73(addr, size):
        script = (struct.pack("<5H", 150, 387, GIVEN_LEVEL, 0, 0x800C) + struct.pack("<HB", 550, TRADE) +
                  struct.pack("<HH", 553, 0) + struct.pack("<HH", 554, 2))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def on_init(addr, size):
        init[0] = nds.frame

    def on_sequence(addr, size):
        if init[0] is not None and nds.register("r0") == BOUNCE:
            bounces.append(nds.frame - init[0])

    at = sc.handler(nds, 73)
    nds.hook("exec", at, on73)
    nds.hook("exec", INIT, on_init)
    nds.hook("exec", SEQUENCE, on_sequence)
    nds.hold("a")
    for f in range(4):
        nds.run(1)
    nds.hold()
    while init[0] is None:
        nds.run(1)
    demo = lambda: nds.frame - init[0]  # noqa: E731
    while demo() < KEPT[0]:
        nds.run(1)
    ram = words(nds)
    kept = {i for i in range(len(ram)) if ram[i] == START}
    while demo() < KEPT[1]:
        nds.run(1)
        ram = words(nds)
        kept = {i for i in kept if ram[i] == START}
    addrs = sorted(RAM + 4 * i for i in kept)
    print(f"{START:#x} kept from {KEPT[0]} to {KEPT[1]}:", " ".join(f"{a:#010x}" for a in addrs))
    for first, last in LOGGED:
        while demo() < first:
            nds.run(1)
        before = None
        while demo() <= last:
            now = [struct.unpack(f"<{WORDS}i", nds.read(a - BEFORE, 4 * WORDS)) for a in addrs]
            if now != before:
                print(demo(), " | ".join(" ".join(f"{v:x}" for v in block) for block in now))
            before = now
            nds.run(1)
    ok = bool(addrs)
    print("1510 at", bounces)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
