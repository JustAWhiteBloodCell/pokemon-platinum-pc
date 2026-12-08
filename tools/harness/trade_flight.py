"""The trade demo's phases 2 to 5 (docs/re/trade.md, The flights): as trade_phase1.py, trade 2 from the house state.
Logs, by the engine's frame (the picture after the game runs demo frame d is the engine's d + 1), each run of the
phases' tasks: phase 2's flight step (0x02249D38), phase 3's scroll (0x0224A0C4), phase 4's flight step (0x0224A978),
phase 5's drop (0x0224B2C8) and scroll (0x0224B1F8); each change of POWCNT (which screen
engine A is on); and the ball's record in each phase (FINDS): shown flag, x, y, z, scale, the x and y angles as one
word, the z angle and alpha, at each change. About 1 minute.
usage: run.sh trade_flight.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

TRADE, GIVEN_LEVEL = 2, 17
INIT = 0x02246C20
TASKS = {"leaves": 0x02249D38, "crossing": 0x0224A0C4, "arrives": 0x0224A978, "drop": 0x0224B2C8,
         "scroll5": 0x0224B1F8}
POWCNT = 0x04000304
RAM, RAM_SIZE = 0x02000000, 0x400000
ANGLES = 0x2000 | 0xE000 << 16
# Where each phase's ball record is looked for: the frame, and the place its x, y and z are found (the flight's work
# in phases 2 and 4, words 10-12; the drop's in phase 5, y at word 4, x and z 0). The record is the word 1 (shown)
# before them, with three equal scales after them.
FLIGHT_WORK, DROP_WORK = 0x022D79DC, 0x022D7B78
FINDS = {1192: (FLIGHT_WORK, 10), 1580: (FLIGHT_WORK, 10), 1806: (DROP_WORK, None)}
LOGGED_END = 2110
BALL_WORDS = 12  # shown flag, x, y, z, three scales, three angles, alpha (trade.md, The ball)


def find(nds, where):
    work, at = where
    if at is None:
        xyz = (0, nds.u32(work + 16), 0)
    else:
        xyz = struct.unpack("<3I", nds.read(work + 4 * at, 12))
    want = [struct.unpack("<i", struct.pack("<I", v))[0] for v in xyz]
    ram = memoryview(nds.read(RAM, RAM_SIZE)).cast("i")
    found = [i for i in range(len(ram) - BALL_WORDS) if ram[i] == 1 and list(ram[i + 1:i + 4]) == want and
             ram[i + 4] == ram[i + 5] == ram[i + 6]]
    return [RAM + 4 * i for i in found]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    init, runs = [None], {}

    def on73(addr, size):
        script = (struct.pack("<5H", 150, 387, GIVEN_LEVEL, 0, 0x800C) + struct.pack("<HB", 550, TRADE) +
                  struct.pack("<HH", 553, 0) + struct.pack("<HH", 554, 2))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def engine_frame() -> int:
        return nds.frame - init[0] + 1

    def count(name):
        def on(addr, size):
            if init[0] is not None:
                runs.setdefault(name, {}).setdefault(engine_frame(), 0)
                runs[name][engine_frame()] += 1
        return on

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", INIT, lambda a, s: init.__setitem__(0, nds.frame))
    for name, addr in TASKS.items():
        nds.hook("exec", addr, count(name))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    while init[0] is None:
        nds.run(1)
    record, last = None, {}
    while engine_frame() < LOGGED_END:
        nds.run(1)
        f = engine_frame()
        v = nds.u32(POWCNT) >> 15 & 1
        if last.get("pow") != v:
            print(f"{f} powcnt bit 15 = {v}")
            last["pow"] = v
        if f in FINDS:
            found = find(nds, FINDS[f])
            print(f"{f} records found at {[hex(a) for a in found]}")
            record = found[0] if found else None
            last.pop("ball", None)
        if record is not None:
            w = struct.unpack(f"<{BALL_WORDS}i", nds.read(record, 4 * BALL_WORDS))
            got = (w[0], w[1], w[2], w[3], w[4], w[7] & 0xFFFFFFFF, w[8] & 0xFFFF, w[9])
            if last.get("ball") != got:
                print(f"{f} ball", " ".join(f"{x:#x}" for x in got))
                last["ball"] = got
    for name, frames in runs.items():
        print(name, " ".join(f"{f}x{n}" if n > 1 else str(f) for f, n in sorted(frames.items())))
    return 0


if __name__ == "__main__":
    sys.exit(main())
