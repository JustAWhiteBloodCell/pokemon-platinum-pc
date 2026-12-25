"""The trade demo's phase 1 (docs/re/trade.md, The ball in phase 1): as trade_ball.py, trade 2 from the house state. Logs, by
the engine's frame (the picture after the game runs demo frame d is the engine's d + 1), how many times each of phase
1's tasks runs: BG2's zoom (0x0224732C), the waves' spawner (0x02247060) and each wave (0x02247254), the ball's path
step (0x022492DC), the scroll (0x02249020) and the swap (0x02248E00); each sequence started; each change of either
engine's DISPCNT; and the ball's record (found as the one word of RAM that holds y -55.5 with three scales of 1.75
after it) from 540 to 1160: shown flag, x, y, z, angles and alpha. Each frame's record is compared with the rules of
trade.md, The ball in phase 1 (the same rules as apps::tradeBall, ported below), and the frames that differ are printed;
the script fails if any do. About 1 minute.
usage: run.sh trade_phase1.py ROM
"""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

TRADE, GIVEN_LEVEL = 2, 17
INIT, SEQUENCE = 0x02246C20, 0x02005748
TASKS = {"zoom": 0x0224732C, "spawner": 0x02247060, "wave": 0x02247254, "path": 0x022492DC, "scroll": 0x02249020,
         "swap": 0x02248E00, "streaks": 0x02248EC4}
DISPCNT = {"A": 0x04000000, "B": 0x04001000}
RAM, RAM_SIZE = 0x02000000, 0x400000
BALL_Y, BALL_SCALE = -0x37800, 0x1C00
FIND_AT, LOGGED = 545, (540, 1160)
BALL_WORDS = 12  # shown flag, x, y, z, three scales, three angles, alpha (trade.md, The ball)


# The rules of trade.md, The ball in phase 1, by the engine's frame of the record (the demo's frame + 1).
FIRST, GONE, BACK, END, BACK_STEPS = 599, 753, 759, 1157, 193


class Ease:
    """A value eased to `target` in `steps` equal steps (rounded toward zero), the last one setting it."""

    def __init__(self, value, target=0, steps=0, primed=False):
        self.value, self.target, self.left = value, target, steps
        self.by = int((target - value) / steps) if steps else 0
        self.value += self.by if primed else 0

    def step(self):
        if self.left > 0:
            self.left -= 1
            self.value = self.target if self.left == 0 else self.value + self.by


def table_sin(degrees):
    index = ((degrees * 65536 + 180) // 360) >> 4
    return round(math.sin(2 * math.pi * index / 4096) * 4096)


def predicted_path():
    """Each step's record from FIRST: [shown, x, y, z, scale, x and y angles as one word, z angle, alpha]."""
    y, speed, gain, leg, count = -0x37800, (-0x8000 + 0x37800) // 30, 0, "rise", 0
    rx, rz = Ease(0, 0x29000, 30, True), Ease(0, 0x14000, 30, True)
    orbit, spin = Ease(0x4000, 0xD00, 30, True), [Ease(0), Ease(0), Ease(0)]
    turn, angles, scale, out = 0, [0, 0, 0], 0x1C00, []
    gone = (GONE - FIRST) // 2 + 1
    for n in range(1, gone + BACK_STEPS + 1):
        if n == gone + 1:
            leg, speed, y, count, scale = "come", 0x58CC, 0x58CC - 0x80000, 20, 0x2000
            rx, rz = Ease(rx.value, 0, 20, True), Ease(rz.value, 0, 20, True)
            spin[1], spin[2] = Ease(spin[1].value, -orbit.value, 30), Ease(spin[2].value, 0x100, 50)
        if leg == "rise":
            y += speed
            count += 1
            if count == 30:
                leg, speed, gain = "climb", 0, 0x200
                rx, rz = Ease(rx.value, 0x4000, 60, True), Ease(rz.value, 0x4000, 60, True)
                spin[0] = Ease(spin[0].value, -0x800, 30)
        elif leg == "climb":
            speed += gain
            y += speed
        elif leg in ("come", "sink"):
            y += speed
            count -= 1
            leg = {"come": "hold", "sink": "wait"}[leg] if count == 0 else leg
        elif leg == "hold":
            count += 1
            if count > 110:
                leg, speed, count = "sink", int((-0x3A800 - y) / 53), 53
        elif leg == "wait":
            count += 1
            if count > 1:
                leg, speed = "leave", 0x20000
        else:
            y += speed
        orbit.step()
        turn = (turn + orbit.value) & 0xFFFF
        rx.step()
        rz.step()
        degrees = turn // 0xB6 % 360
        x, z = (rx.value * table_sin((degrees + 90) % 360) + 0x800) >> 12, (rz.value * table_sin(degrees) + 0x800) >> 12
        for e in spin:
            e.step()
        angles = [(angles[0] + spin[0].value) & 0xFFFF, (angles[1] + orbit.value + spin[1].value) & 0xFFFF,
                  (angles[2] + spin[2].value) & 0xFFFF]
        alpha = min(n, 24) * 31 // 24
        word = angles[0] | angles[1] << 16
        out.append([0 if n == gone else 1, x, y, z, scale, word - (1 << 32) if word >= 1 << 31 else word, angles[2],
                    alpha])
    return out


def predicted(frame, path):
    """The record at the engine's `frame`, or None where the rules do not say (before FIRST and after END)."""
    if frame < FIRST or frame >= END:
        return None
    gone = (GONE - FIRST) // 2 + 1
    if frame < GONE:
        return path[(frame - FIRST) // 2]
    if frame < BACK:
        return path[gone - 1]
    return path[min(gone + (frame - BACK) // 2, len(path) - 1)]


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
    record, last, path, differ = None, {}, predicted_path(), []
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
            want = predicted(f, path)
            got = [words[0], words[1], words[2], words[3], words[4], words[7], words[8] & 0xFFFF, words[9]]
            if want is not None and want != got:
                differ.append(f)
    for name, frames in runs.items():
        print(name, " ".join(f"{f}x{n}" if n > 1 else str(f) for f, n in sorted(frames.items())))
    print("sounds", " ".join(f"{f}:{n}" for f, n in sounds))
    print("ball records that differ from the rules:", differ)
    return 1 if differ or record is None else 0


if __name__ == "__main__":
    sys.exit(main())
