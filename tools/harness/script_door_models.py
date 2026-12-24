"""How long 361 waits for each kind of door (script-commands/300-399.md, Commands 360-364): a script warps the player
below a door, opens it (363), waits (361), shuts it (364) and waits again, for one door of each length of animation. The
waits are to be twice the frames of the door's animation less 3 for the opening and less 2 for the shutting.

usage: script_door_models.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_door as sd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK, TAG, SHOWN = 32, 77, 90
# The model, a zone and tile it stands at, and the frames of its animation (bm_anime.narc).
DOORS = [(67, 165, 354, 208, 8), (442, 132, 701, 603, 9), (298, 65, 312, 562, 10), (128, 7, 7, 5, 10),
         (70, 165, 353, 232, 15), (75, 11, 18, 3, 8)]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    sd.SHOTS = (420,)
    bad = 0
    for model, zone, x, z, frames in DOORS:
        sd.LEAD = (words(190, zone, 0, x, z + 1, 1, 400, SHOWN, 360, x // BLOCK, z // BLOCK, x % BLOCK, z % BLOCK)
                   + bytes([TAG]))
        log, _ = sd.run(nds, sd.door(363) + sd.door(361) + sd.door(364) + sd.door(361) + sd.door(362))
        starts = [sd.at(log, 361), sd.at(log, 364), sd.at(log, 361, 1), sd.at(log, 362)]
        waits = None if None in starts else (starts[1] - starts[0], starts[3] - starts[2])
        sounds = [e[2] for e in log if e[0] == "sound" and sd.at(log, 360) is not None and e[1] >= sd.at(log, 360)]
        ok = waits == (2 * frames - 3, 2 * frames - 2)
        bad += not ok
        print("ok  " if ok else "FAIL", f"model {model}, {frames} frames: waits {waits}, sounds {sounds}", flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
