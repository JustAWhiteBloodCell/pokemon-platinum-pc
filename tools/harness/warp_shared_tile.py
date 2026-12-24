"""Two warps on one tile, the first moved away by a script (field-movement.md, Warps): zone 334 is entered by a script's
warp at (80, 844) with flag 318 clear, then set, and the player walks up onto (80, 843). Its event file has warps 1 (to
zone 311) and 2 (to zone 312) there, and its entry script moves warps 0 and 1 away with 394 when the flag is set.

usage: warp_shared_tile.py ROM   about 30 s"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PLAYER_ZONE = 0x0227F430  # the zone the player is in
SET_FLAG, CLEAR_FLAG, WARP, END, UP, LOAD, WALK = 30, 31, 190, 2, 0, 400, 300
ZONE, AT, FLAG = 334, (80, 844), 318
CASES = ((CLEAR_FLAG, 311), (SET_FLAG, 312))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    bad = 0
    for flag, leads in CASES:
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        done = []

        def on73(_addr, _n, done=done, flag=flag):
            if not done:
                done.append(1)
                nds.write(nds.u32(nds.register("r0") + 8) + 2, words(flag, FLAG, WARP, ZONE, 0, *AT, UP, END))

        hook = sc.handler(nds, 73)
        nds.hook("exec", hook, on73)
        nds.press("a")
        nds.run(LOAD)
        nds.hook("exec", hook, None)
        entered = nds.u32(PLAYER_ZONE)
        nds.hold("up")
        nds.run(WALK)
        nds.hold()
        at = nds.u32(PLAYER_ZONE)
        ok = entered == ZONE and at == leads
        bad += not ok
        print("ok  " if ok else "FAIL", f"flag {FLAG} {'set' if flag == SET_FLAG else 'clear'}: from zone {entered} to {at}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
