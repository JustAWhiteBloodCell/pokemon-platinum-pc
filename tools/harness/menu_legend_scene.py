"""Command 763, Spear Pillar's scene (script-commands/700-799.md, Command 763), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 becomes 763 and a cry; A is held for 4
frames every 30 frames from frame 100. It logs each member read through the open archive's handle (0x0200723C: r1
the member), each palette load (0x02003050: r1 the archive, r2 the member), each message printed (0x021D46C8: r2 the
entry of bank 234), each close of the window (0x021D4788) and each change of the top engine's display control and
master brightness with its frame, prints the frame of
the cry (the script going on), and writes both screens every 40 frames to .harness/scratch/menu_legend/. Frames count
from the command. About 2 min. usage: run.sh menu_legend_scene.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LEGEND, CRY = 763, 76
MEMBER_READ, PALETTE_LOAD, PRINT, CLOSE = 0x0200723C, 0x02003050, 0x021D46C8, 0x021D4788
DISPCNT, MASTER_BRIGHT = 0x04000000, 0x0400006C  # the top engine's display control and brightness
FRAMES, PRESS_FROM, PRESS_EVERY, PRESS_HELD, SHOT_EVERY = 2000, 100, 30, 4, 40
OUT = ROOT / ".harness/scratch/menu_legend"


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    OUT.mkdir(parents=True, exist_ok=True)
    frame, done, cry = [0], [], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(LEGEND, CRY, 1, 0, 2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.CRY, lambda a, s: cry.append(frame[0]))
    nds.hook("exec", MEMBER_READ, lambda a, s: print(f"frame {frame[0]}: member {nds.register('r1')}", flush=True))
    nds.hook("exec", PALETTE_LOAD, lambda a, s: print(
        f"frame {frame[0]}: palette archive {nds.register('r1')} member {nds.register('r2')}", flush=True))
    nds.hook("exec", PRINT, lambda a, s: print(f"frame {frame[0]}: prints entry {nds.register('r2')}", flush=True))
    nds.hook("exec", CLOSE, lambda a, s: print(f"frame {frame[0]}: closes the window", flush=True))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    last = None
    for f in range(FRAMES):
        frame[0] = f
        if f >= PRESS_FROM and f % PRESS_EVERY == 0:
            nds.hold("a")
        elif f >= PRESS_FROM and f % PRESS_EVERY == PRESS_HELD:
            nds.hold()
        shot = f % SHOT_EVERY == 0
        regs = struct.unpack("<IH", nds.run(1, render=1 if shot else 0, trace=[(DISPCNT, 4), (MASTER_BRIGHT, 2)])[0])
        if regs != last:
            print(f"frame {f}: display control {regs[0]:#x}, master brightness {regs[1]:#x}", flush=True)
            last = regs
        if shot:
            nds.screenshot(str(OUT / f"{f:04}_top.png"), "top")
            nds.screenshot(str(OUT / f"{f:04}_bottom.png"), "bottom")
        if cry:
            break
    print(f"the cry at frame {cry[0]}" if cry else f"no cry in {FRAMES} frames")
    return 0 if cry else 1


if __name__ == "__main__":
    sys.exit(main())
