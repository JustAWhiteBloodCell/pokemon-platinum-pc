"""Commands 373 and 374, the walkways of zones 154-156 (script-commands/300-399.md, Commands 373 and 374). From the house state
of script_commands.py, the test-bed script after 73 is rewritten to `190 zone 0 0 0 1` (a warp to tile (0, 0)) and,
for 374, a 60-frame count (3), `374 T` and a cry. The zone's script entry 0 runs 373 as the map loads; as it starts,
its operand and the player's z (the location record 0x0227F430 + 0xC) are logged, or z is changed. Save section 10's
map block (+ 0x700) is read the frame after 373 and after 374 and at the cry; as 374 starts its rotation word (+ 4)
may be set. Checked, each from a fresh load:
- 373 in zones 154, 155 and 156 is given 0, 1 and 2 (N); it writes kind 5, a rotation of 2, 1 and 0 and N (words at
  + 0, + 4 and + 8); with z 14, 21 and 25 the rotation is 0;
- 374 0 turns the rotation from 3 to 0, 374 1 from 0 to 3, 374 2 from 1 to 3, and 374 0 from 1 to 2, written by the
  frame after 374; the cry comes 34 frames after 374 for 0 and 1, 66 for 2, in each zone;
- 374 asks the sound routine (0x02005748) for sound 0x63F once, in its own frame, and for no other sound until the cry.
The explainer named the routines; 374 needs the zone's field overlay, so it runs only once the map is up. About 2 min.
usage: run.sh script_walkways.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
LOCATION = 0x0227F430
SECTION, BLOCK, BLOCK_SIZE = 10, 0x700, 0x28
SET_UP, TURN, CRY = 373, 374, 76
TURN_SOUND = 0x63F


def block(nds: Nds) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION) + BLOCK


def ran(nds: Nds, zone: int, turn=None, z=None, rotation=None, frames=400) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"n": None}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            after_warp = b"" if turn is None else words(3, 60, 0x8004) + struct.pack("<HB", TURN, turn) + words(CRY, 1, 0, 2)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, 0, 0, 1) + after_warp + words(2))

    def on373(addr, size):
        at = nds.u32(nds.register("r0") + 8)
        got["n"] = nds.u8(at)
        got["z"] = nds.u32(LOCATION + 0xC)
        got["373"] = frame[0]
        if z is not None:
            nds.write(LOCATION + 0xC, struct.pack("<I", z))

    def after(addr, size):
        if "373" in got and "block373" not in got:
            got["block373"] = struct.unpack_from("<3I", nds.read(block(nds), 12))
        if "374" in got and "after374" not in got:
            got["after374"] = struct.unpack_from("<3I", nds.read(block(nds), 12))

    def on374(addr, size):
        got["374"] = frame[0]
        if rotation is not None:
            nds.write(block(nds) + 4, struct.pack("<I", rotation))

    def oncry(addr, size):
        got.setdefault("cry", (frame[0] - got.get("374", 0), struct.unpack_from("<3I", nds.read(block(nds), 12))))

    def onsound(addr, size):
        if "374" in got:
            got.setdefault("sounds", []).append((frame[0] - got["374"], nds.register("r0")))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, SET_UP): on373, sc.handler(nds, TURN): on374, sc.CRY: oncry,
             sc.SOUND: onsound}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        after(0, 0)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["zone"] = nds.u32(LOCATION)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for n, (zone, z) in enumerate(((154, 14), (155, 21), (156, 25))):
        got = ran(nds, zone, frames=300)
        check(f"373 in zone {zone}", got["n"] == n and got["block373"] == (5, 2 - n, n), got)
        got = ran(nds, zone, z=z, frames=300)
        check(f"373 in zone {zone} at z {z}", got["block373"] == (5, 0, n), got)
    for zone, t, r, want, frames in ((155, 0, 3, 0, 34), (155, 1, 0, 3, 34), (155, 2, 1, 3, 66), (155, 0, None, 2, 34),
                                     (154, 0, None, 3, 34), (156, 2, None, 2, 66)):
        got = ran(nds, zone, turn=t, rotation=r)
        n = zone - 154
        check(f"374 {t} in zone {zone} from {r}", got.get("after374") == (5, want, n)
              and got.get("cry") == (frames, (5, want, n)) and got.get("sounds") == [(0, TURN_SOUND)], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
