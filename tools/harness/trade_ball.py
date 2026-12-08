"""The trade demo's ball in phases 0 and 6 (docs/re/trade.md, The ball): as trade_swap.py, trade 2 from the house
state. The words of main RAM that hold 26.5 (0x1A800, the ball's start height in phase 0) from the demo's frame 20
to 350 are found. For each, the 16 words from 0x10 before it are logged on every frame that changes them, from 340
to 540 and from 2095 to 2330, with the frames (from the demo's init) on which sound 1510 starts. Each logged frame's
shown flag, place, angles and (phase 6) alpha are compared with the rules of trade.md, The ball (the same rules as
apps::tradeBall), and the frames that differ are printed. With PT_BALL_SHOTS set to a folder (in .harness/, never the
repository), both screens are saved at each frame of SHOTS (named by the engine's frame they show: the picture after
the game runs demo frame d is the engine's frame d + 1, as trade_swap.py names its shots); with ENGINE_DIR also given,
the engine's pictures of trade_screen_test (PT_TRADE_PICTURES, t2-0454.ppm and t2-2204.ppm) are compared with the
game's screen at those frames, at 5 bits a colour, and the pixels that differ are counted (printed, not failed).
About 1 minute.
usage: run.sh trade_ball.py ROM [ENGINE_DIR]
"""
import os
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
LOGGED = ((340, 540), (2095, 2330))
BEFORE, WORDS = 0x10, 16


DROP = (388, 536)     # phase 0: shown, the first step
LAND = (2144, 2248, 2188, 2210)   # phase 6: shown, the spin's easing, the fall
MADE = 2107   # phase 6's record is made (before it, the words are another's)
UNEXPLAINED = [2246, 2247]   # the y angle jumps on the last step before the ball opens (trade.md, The ball)


def dropped(frame: int) -> tuple:
    """Phase 0's ball: (x, y, z), (angle x, y, z)."""
    x, y, z, speed, rate, bounces, settled, ax, az = 0, 0x1A800, 0x73800, 0x2F60, 0, 0, 0, 0, 0
    for _ in range((frame - DROP[0]) // 2 + 1):
        if bounces < 3:
            y += speed
            speed -= 0x780
            if y <= -0x4000:
                y, speed = -0x4000, -int(speed * 44 / 100)
                bounces += 1
                rate = 0xB0 if bounces == 1 else rate
                bounces = 3 if speed < 0xFA0 else bounces
                rate += 0x50 if bounces == 3 else 0
        elif settled < 30:
            rate -= 14
            settled += 1
        else:
            break
        x, z, ax, az = x + 5 * rate, z + 5 * rate, (ax + rate) & 0xFFFF, (az - rate) & 0xFFFF
    return (x, y, z), (ax, 0xF000, az)


def landed(frame: int) -> tuple:
    """Phase 6's ball: (x, y, z), (angle x, y, z), alpha."""
    y, spin, speed, rise, ay, alpha = 0x13000, 0x1000, 0, None, 0xF000, 0
    for n in range((frame - LAND[0]) // 2 + 1):
        f = LAND[0] + 2 * n
        alpha = min(31, (n + 1) * 0x18CC >> 12)
        spin -= 123 if f >= LAND[2] else 0
        ay = (ay + spin) & 0xFFFF
        if f < LAND[3]:
            continue
        if rise is None:
            y += speed
            speed -= 0x780
            rise = -speed if y < -0xB000 else None
        else:
            y = min(0x13000, y + rise)
    return (0, y, 0x78000), (0, ay, 0), alpha


def predicted(frame: int):
    if DROP[0] <= frame < DROP[1]:
        return (1, *dropped(frame), None)
    if LAND[0] <= frame < LAND[1]:
        return (1, *landed(frame))
    return None


def seen(record: tuple, phase6: bool):
    """The logged record as predicted() gives it: the record starts one word later in phase 6."""
    r = record[1:] if phase6 else record
    a, b = r[9] & 0xFFFFFFFF, r[10] & 0xFFFFFFFF
    return (r[2], (r[3], r[4], r[5]), (a & 0xFFFF, a >> 16, b & 0xFFFF), r[11] if phase6 else None)


COMPARED = {454: 192, 2204: 0}   # frame: the first row of the screen the ball is on (trade.md, The demo)
SHOTS = (380, 388, 400, 420, 428, 440, 454, 472, 500, 530, 2150, 2204, 2232)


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
    differ = []
    shots = os.environ.get("PT_BALL_SHOTS")
    for first, last in LOGGED:
        while demo() < first:
            nds.run(1)
        before = None
        while demo() <= last:
            now = [struct.unpack(f"<{WORDS}i", nds.read(a - BEFORE, 4 * WORDS)) for a in addrs]
            if now != before:
                print(demo(), " | ".join(" ".join(f"{v:x}" for v in block) for block in now))
            before = now
            want, got = predicted(demo()), seen(now[0], first > DROP[1])
            checked = demo() < DROP[1] + 4 or demo() >= MADE
            if checked and ((want is None) != (got[0] == 0) or (want is not None and want != got)):
                differ.append(demo())
            # The picture after this frame is the engine's next frame. The frame before a shot is drawn too: the
            # emulator draws 3D only on frames it renders, so a shot alone would show an older ball.
            shot = shots and demo() + 1 in SHOTS
            nds.run(1, render=1 if shot or (shots and demo() + 2 in SHOTS) else 0)
            if shot:
                nds.screenshot(Path(shots) / f"ball-{demo():04d}.png", "both")
    ok = bool(addrs) and differ == UNEXPLAINED
    print("frames that differ from the rules:", differ)
    print("1510 at", bounces)
    if shots and len(sys.argv) > 2:
        from trade_check import png, ppm
        for frame, top in COMPARED.items():
            game = png(Path(shots) / f"ball-{frame:04d}.png")[top * 256 * 3:(top + 192) * 256 * 3]
            mine = ppm(Path(sys.argv[2]) / f"t2-{frame:04d}.ppm")
            differ = sum(any(a >> 3 != b >> 3 for a, b in zip(mine[i:i + 3], game[i:i + 3]))
                         for i in range(0, 256 * 192 * 3, 3))
            print(f"frame {frame}: {differ} px differ from the engine's")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
