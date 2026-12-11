"""Command 527, the Great Marsh tram's ride (script-commands/500-599.md, Command 527), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to a warp (190) to tile
(65, 106) of zone 504, a 60-frame count, a ride to the starting stop when it is not 2 (`40 0x8006 S`, `527 0x8006 3`
from stop 2), then `40 0x8005 D`, `527 0x8005 3` (the tram alone) and a cry. The zone's own level
script runs 526 first, which puts the tram at stop 2. Checked, each from a fresh load:
- the stop has changed in the frame after 527's: from 0, D 1 gives 1 and D 0 or 2 gives 2; from 1, D 0 gives 0 and D 1 or 2 gives
  2; from 2, D 0 gives 0 and D 1 or 2 gives 1;
- the game's error routine is not called, and the cry comes after the ride: as many frames after 527 as printed, the
  same for a ride and its way back, and sound 0x6DA (the brake, by the explainer's reading) as printed;
- D is a variable: `527 0 3` from stop 2 goes to 1, as a D other than 0 does.
The explainer named the routines. About 8 min. usage: run.sh script_tram_ride.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402
from script_tram import STARTING_STOP, block  # noqa: E402

RIDE, CRY, ERROR = 527, 76, 0x02022974
ZONE, X, Z = 504, 65, 106
ALONE = 3
NEXT_STOP = {(0, 0): 2, (0, 1): 1, (0, 2): 2, (1, 0): 0, (1, 1): 2, (1, 2): 2, (2, 0): 0, (2, 1): 1, (2, 2): 1}


def ran(nds: Nds, stop: int, d: int, mode: int = ALONE, frames: int = 3000, raw: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            first = b"" if stop == STARTING_STOP else words(40, 0x8006, stop, RIDE, 0x8006, ALONE)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, ZONE, 0, X, Z, 1, 3, 60, 0x8004) + first +
                      (words(RIDE, d, mode) if raw else words(40, 0x8005, d, RIDE, 0x8005, mode)) + words(CRY, 1, 0, 2))

    def on527(addr, size):
        got["527"] = frame[0]
        got["before"] = struct.unpack("<I", nds.read(block(nds) + 4, 4))[0]
        got.pop("stop", None)
        got.pop("sounds", None)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RIDE): on527,
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0]),
             ERROR: lambda a, n: got.setdefault("error", frame[0]),
             sc.SOUND: lambda a, n: got.setdefault("sounds", []).append((frame[0] - got["527"], nds.register("r0")))
             if "527" in got else None}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "527" in got and frame[0] == got["527"] + 1:
            got["next"] = struct.unpack("<I", nds.read(block(nds) + 4, 4))[0]
        if "cry" in got:
            got["stop"] = struct.unpack("<I", nds.read(block(nds) + 4, 4))[0]
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["frames"] = got["cry"] - got["527"] if "cry" in got and "527" in got else None
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for (stop, d), want in NEXT_STOP.items():
        got = ran(nds, stop, d)
        ok = got.get("before") == stop and got.get("next") == want and got.get("stop") == want and "error" not in got and got["frames"] is not None
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 527 D {d} M 3 from stop {got.get('before')}: stop {got.get('next')} the "
              f"next frame, {got.get('stop')} at the cry, {got['frames']} "
              f"frames, sounds {[(f, hex(s)) for f, s in got.get('sounds', [])]}", flush=True)
    got = ran(nds, STARTING_STOP, 0, raw=True)
    ok = got.get("before") == STARTING_STOP and got.get("stop") == 1
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} `527 0 3` from stop 2 goes to {got.get('stop')}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
