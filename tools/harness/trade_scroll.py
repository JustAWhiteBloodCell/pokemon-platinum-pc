"""The trade demo's layer scrolls in phases 3 and 5 (docs/re/trade.md, The crossing's Pokémon; Phase 5's backdrop):
as trade_flight.py, trade 2 from the house state. Logs, by the engine's frame (the picture after the game runs demo
frame d is the engine's d + 1), from FIRST to LAST, DISPCNT, BG0-3CNT, BLDCNT and BLDALPHA of both engines at each
change, and each BG scroll write (the scroll registers read back 0, so the log shows when they are written, not
the value; the values come from the shots, trade.md), and phase 5's zoom and its rate (ZOOM, found by scanning RAM
for a word that changes every frame of the zoom) from ZOOM_FROM at each change. About 1 minute.
usage: run.sh trade_scroll.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

TRADE, GIVEN_LEVEL = 2, 17
INIT = 0x02246C20
FIRST, LAST = 1400, 2110
ENGINES = {"main": 0x04000000, "sub": 0x04001000}
SCROLLS, SCROLL_BYTES = 0x10, 16  # BG0 X, BG0 Y, ... BG3 Y, a half-word each
CONTROLS = 0x08  # BG0CNT to BG3CNT
BLEND = 0x50  # BLDCNT, BLDALPHA
ZOOM = {"zoom": 0x022C59D8, "rate": 0x022C59E0}
ZOOM_FROM = 2050  # before it the words hold other data


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    init = [None]

    def on73(addr, size):
        script = (struct.pack("<5H", 150, 387, GIVEN_LEVEL, 0, 0x800C) + struct.pack("<HB", 550, TRADE) +
                  struct.pack("<HH", 553, 0) + struct.pack("<HH", 554, 2))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", INIT, lambda a, s: init.__setitem__(0, nds.frame))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    while init[0] is None:
        nds.run(1)
    nds.run(FIRST - 1 - (nds.frame - init[0] + 1))
    for base in ENGINES.values():
        nds.watch("write", base + SCROLLS, SCROLL_BYTES)
    nds.hits()
    last: dict[tuple[str, int], int] = {}
    controls: dict[str, tuple[int, ...]] = {}
    while nds.frame - init[0] + 1 < LAST:
        nds.run(1)
        f = nds.frame - init[0] + 1
        for hit in nds.hits():
            for name, base in ENGINES.items():
                reg = hit.addr - base - SCROLLS
                if 0 <= reg < SCROLL_BYTES:
                    for half in range(hit.size // 2 or 1):
                        key, value = (name, (reg + 2 * half) // 2), hit.value >> (16 * half) & 0xFFFF
                        if last.get(key) != value:
                            bg, axis = divmod(key[1], 2)
                            print(f"{f} {name} BG{bg} {'XY'[axis]} = {value & 0x1FF}")
                            last[key] = value
        for name, addr in ZOOM.items() if f >= ZOOM_FROM else ():
            value = nds.u32(addr)
            if last.get((name, 0)) != value:
                print(f"{f} {name} {value:#x}")
                last[(name, 0)] = value
        for name, base in ENGINES.items():
            got = ((nds.u32(base),) + struct.unpack("<4H", nds.read(base + CONTROLS, 8)) +
                   struct.unpack("<2H", nds.read(base + BLEND, 4)))
            if controls.get(name) != got:
                print(f"{f} {name} DISPCNT {got[0]:#010x} BGCNT", " ".join(f"{c:#06x}" for c in got[1:5]),
                      f"BLDCNT {got[5]:#06x} BLDALPHA {got[6]:#06x}")
                controls[name] = got
    return 0


if __name__ == "__main__":
    sys.exit(main())
