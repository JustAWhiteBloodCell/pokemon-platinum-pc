"""Command 763, Spear Pillar's scene (script-commands/700-799.md, Command 763), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 becomes 763 and a cry of species 1; A is
held for 4 frames every 30 frames from frame 100. With its frame it logs each member read through the open archive's
handle (0x0200723C: r1 the member), each palette load (0x02003050: r1 the archive, r2 the member), each message
printed (0x021D46C8: r2 the entry of bank 234), each close of the window (0x021D4788), each cry (0x02005844: r0 the
species) and each change of the top engine's display control, its master brightness and the LCRNG state. It ends at
the script's cry, the script going on (the scene's own cries are other species), and writes both screens every 40
frames to .harness/scratch/menu_legend/. Frames count from the command. About 15 min (11,100 frames).
usage: run.sh menu_legend_scene.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LEGEND, CRY, SCRIPT_CRY = 763, 76, 1  # the script's cry is species 1's; the scene's own cries are others
MEMBER_READ, PALETTE_LOAD, PRINT, CLOSE = 0x0200723C, 0x02003050, 0x021D46C8, 0x021D4788
DISPCNT, MASTER_BRIGHT = 0x04000000, 0x0400006C  # the top engine's display control and brightness
LCRNG = 0x021BFB14  # the game's LCRNG state (the explainer's reading of 0x0201D2E8)
FRAMES, PRESS_FROM, PRESS_EVERY, PRESS_HELD, SHOT_EVERY = 12000, 100, 30, 4, 40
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
    def on_cry(a, s):
        species = nds.register("r0")
        print(f"frame {frame[0]}: cry of species {species}", flush=True)
        if species == SCRIPT_CRY:
            cry.append(frame[0])

    nds.hook("exec", sc.CRY, on_cry)
    nds.hook("exec", MEMBER_READ, lambda a, s: print(f"frame {frame[0]}: member {nds.register('r1')}", flush=True))
    nds.hook("exec", PALETTE_LOAD, lambda a, s: print(
        f"frame {frame[0]}: palette archive {nds.register('r1')} member {nds.register('r2')}", flush=True))
    nds.hook("exec", PRINT, lambda a, s: print(f"frame {frame[0]}: prints entry {nds.register('r2')}", flush=True))
    nds.hook("exec", CLOSE, lambda a, s: print(f"frame {frame[0]}: closes the window", flush=True))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    last = last_rng = None
    for f in range(FRAMES):
        frame[0] = f
        if f >= PRESS_FROM and f % PRESS_EVERY == 0:
            nds.hold("a")
        elif f >= PRESS_FROM and f % PRESS_EVERY == PRESS_HELD:
            nds.hold()
        shot = f % SHOT_EVERY == 0
        traced = nds.run(1, render=1 if shot else 0, trace=[(DISPCNT, 4), (MASTER_BRIGHT, 2), (LCRNG, 4)])[0]
        regs = struct.unpack("<IH", traced[:6])
        if regs != last:
            print(f"frame {f}: display control {regs[0]:#x}, master brightness {regs[1]:#x}", flush=True)
            last = regs
        rng = struct.unpack("<I", traced[6:])[0]
        if rng != last_rng:
            print(f"frame {f}: LCRNG {rng:#010x}", flush=True)
            last_rng = rng
        if shot:
            nds.screenshot(str(OUT / f"{f:04}_top.png"), "top")
            nds.screenshot(str(OUT / f"{f:04}_bottom.png"), "bottom")
        if cry:
            break
    print(f"the cry at frame {cry[0]}" if cry else f"no cry in {FRAMES} frames")
    return 0 if cry else 1


if __name__ == "__main__":
    sys.exit(main())
