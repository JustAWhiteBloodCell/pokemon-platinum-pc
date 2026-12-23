"""Command 763, Spear Pillar's scene (script-commands/700-799.md, Command 763), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 becomes 763 and a cry; A is held for 4
frames every 30 frames from frame 100. It logs each member read through the open archive's handle (0x0200723C: r1
the member) and each palette load (0x02003050: r1 the archive, r2 the member) with its frame, prints the frame of
the cry (the script going on), and writes both screens every 40 frames to .harness/scratch/menu_legend/. Frames count
from the command. About 2 min. usage: run.sh menu_legend_scene.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LEGEND, CRY = 763, 76
MEMBER_READ, PALETTE_LOAD = 0x0200723C, 0x02003050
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
    nds.hold("a")
    nds.run(4)
    nds.hold()
    for f in range(FRAMES):
        frame[0] = f
        if f >= PRESS_FROM and f % PRESS_EVERY == 0:
            nds.hold("a")
        elif f >= PRESS_FROM and f % PRESS_EVERY == PRESS_HELD:
            nds.hold()
        if f % SHOT_EVERY == 0:
            nds.run(1, render=1)
            nds.screenshot(str(OUT / f"{f:04}_top.png"), "top")
            nds.screenshot(str(OUT / f"{f:04}_bottom.png"), "bottom")
        else:
            nds.run(1)
        if cry:
            break
    print(f"the cry at frame {cry[0]}" if cry else f"no cry in {FRAMES} frames")
    return 0 if cry else 1


if __name__ == "__main__":
    sys.exit(main())
