"""The trade demo's phase 1 (docs/re/trade.md, Phase 1): as trade_ball.py, trade 2 from the house state. Logs, by
the engine's frame (the picture after the game runs demo frame d is the engine's d + 1), how many times each of phase
1's tasks runs: BG2's zoom (0x0224732C), the waves' spawner (0x02247060) and each wave (0x02247254), the ball's path
step (0x022492DC), the scroll (0x02249020) and the swap (0x02248E00); each sequence started; each change of either
engine's DISPCNT; and the ball's record (found as the one word of RAM that holds y -55.5 with three scales of 1.75
after it) from 540 to 1160: shown flag, x, y, z, angles and alpha. About 1 minute.
usage: run.sh trade_phase1.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

TRADE, GIVEN_LEVEL = 2, 17
INIT, SEQUENCE = 0x02246C20, 0x02005748
TASKS = {"zoom": 0x0224732C, "spawner": 0x02247060, "wave": 0x02247254, "path": 0x022492DC, "scroll": 0x02249020,
         "swap": 0x02248E00}
DISPCNT = {"A": 0x04000000, "B": 0x04001000}
RAM, RAM_SIZE = 0x02000000, 0x400000
BALL_Y, BALL_SCALE = -0x37800, 0x1C00
FIND_AT, LOGGED = 545, (540, 1160)
BALL_WORDS = 12  # shown flag, x, y, z, three scales, three angles, alpha (trade.md, The ball)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    init, runs, sounds = [None], {}, []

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
    nds.hook("exec", SEQUENCE, lambda a, s: init[0] is not None and sounds.append((engine_frame(), nds.register("r0"))))
    for name, addr in TASKS.items():
        nds.hook("exec", addr, count(name))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    while init[0] is None:
        nds.run(1)
    record, last = None, {}
    while engine_frame() < LOGGED[1]:
        nds.run(1)
        f = engine_frame()
        for name, reg in DISPCNT.items():
            v = nds.u32(reg)
            if last.get(name) != v:
                print(f"{f} dispcnt {name} {v:#010x}")
                last[name] = v
        if f == FIND_AT:
            ram = memoryview(nds.read(RAM, RAM_SIZE)).cast("i")
            found = [i for i in range(len(ram) - 4) if ram[i] == BALL_Y and ram[i + 2] == ram[i + 3] == ram[i + 4] ==
                     BALL_SCALE]
            print(f"ball y found at {[hex(RAM + 4 * i) for i in found]}")
            record = RAM + 4 * found[0] - 8 if found else None
        if record is not None and LOGGED[0] <= f:
            words = struct.unpack(f"<{BALL_WORDS}i", nds.read(record, 4 * BALL_WORDS))
            if last.get("ball") != words:
                print(f"{f} ball", " ".join(f"{w:#x}" for w in words))
                last["ball"] = words
    for name, frames in runs.items():
        print(name, " ".join(f"{f}x{n}" if n > 1 else str(f) for f, n in sorted(frames.items())))
    print("sounds", " ".join(f"{f}:{n}" for f, n in sounds))
    return 0


if __name__ == "__main__":
    sys.exit(main())
