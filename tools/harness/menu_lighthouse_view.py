"""Command 634, the Vista Lighthouse's view (script-commands/600-699.md, Command 634), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 becomes 634 and a cry of species 1; A is
held for 4 frames at frame KEY_AT. Each frame it logs the changes of the zone, the player's tile (x, z) and facing in
the player's record, flag 0x97C and both screens' master brightness; it logs each sound started (0x02005748, r0 the sound) and the frame of the
script's cry, prints the game's camera block (zone_camera.py) at frame CAMERA_AT, during the view, and writes both
screens every 20 frames to .harness/scratch/menu_lighthouse/. Frames count from the
command. About 1 min. usage: run.sh menu_lighthouse_view.py ROM [KEY_AT]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import zone_camera  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

VIEW, CRY, SCRIPT_CRY = 634, 76, 1
ZONE = 0x0227F430  # the current zone (field_level_scripts.py)
FACING, TILE_X, TILE_Z = 0x28, 0x64, 0x6C  # in the player's record (script_commands.py)
VIEW_FLAG = 0x97C
BRIGHT, SUB_BRIGHT = 0x0400006C, 0x0400106C
SOUND = 0x02005748  # starts a sound effect, r0 its number (the explainer's reading)
FRAMES, KEY_AT, KEY_HELD, SHOT_EVERY, CAMERA_AT = 400, 200, 4, 20, 150
OUT = ROOT / ".harness/scratch/menu_lighthouse"


def main() -> int:
    key_at = int(sys.argv[2]) if len(sys.argv) > 2 else KEY_AT
    nds = Nds(sys.argv[1], jit=False)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    OUT.mkdir(parents=True, exist_ok=True)
    frame, done, cry = [0], [], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(VIEW, CRY, SCRIPT_CRY, 0, 2))

    def on_cry(addr, size):
        if nds.register("r0") == SCRIPT_CRY:
            cry.append(frame[0])

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.CRY, on_cry)
    nds.hook("exec", SOUND, lambda a, s: print(f"frame {frame[0]}: sound {nds.register('r0'):#x}", flush=True))
    flag_at, flag_bit = sc.flag(VIEW_FLAG)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    last = None
    for f in range(FRAMES):
        frame[0] = f
        if f == key_at:
            nds.hold("a")
        elif f == key_at + KEY_HELD:
            nds.hold()
        shot = f % SHOT_EVERY == 0
        nds.run(1, render=1 if shot else 0)
        record = sc.PLAYER_RECORD
        now = (nds.u16(ZONE), nds.u32(record + TILE_X), nds.u32(record + TILE_Z), nds.u8(record + FACING),
               bool(nds.u8(flag_at) & flag_bit), nds.u16(BRIGHT), nds.u16(SUB_BRIGHT))
        if now != last:
            print(f"frame {f}: zone {now[0]}, tile ({now[1]}, {now[2]}), facing {now[3]}, flag 0x97C {int(now[4])}, "
                  f"brightness {now[5]:#x} {now[6]:#x}",
                  flush=True)
            last = now
        if f == CAMERA_AT:
            for start in zone_camera.find_camera(bytes(nds.region("main"))):
                print(f"frame {f}: camera {zone_camera.read_camera(nds, start)}", flush=True)
        if shot:
            nds.screenshot(str(OUT / f"{f:04}.png"), "both")
        if cry:
            break
    print(f"the script's cry at frame {cry[0]}" if cry else f"no cry in {FRAMES} frames")
    return 0 if cry else 1


if __name__ == "__main__":
    sys.exit(main())
