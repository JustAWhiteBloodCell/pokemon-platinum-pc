"""Command 370, the Hearthome lift's ride (script-commands/300-399.md, Command 369), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to a warp (190) into zone 93
at (9, 22), 369 and 370. As 370's handler starts, the player's height (+0x74 of the player's record, fx32) is left as
it is (0 on the floor) or written 160.0. Save section 10's map block (+ 0x700) is read 20 frames after 370. Checked:
the block's kind is 2 and data byte 0 is 1 when the height was 0 (up), 0 when it was 160.0 (down). The ride itself
does not end here (the lift's prop 0x102 is not loaded after a warp, by the explainer's reading), so the run checks
only the byte.
usage: run.sh script_lift_370.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
RESET, RIDE, WARP = 369, 370, 190
ZONE, X, Z = 93, 9, 22
LIFT_KIND, TOP = 2, 160 * 4096
AFTER = 20


def ran(nds: Nds, height: int | None) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    block = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 10) + 0x700
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, ZONE, 0, X, Z, 0, RESET, RIDE, 2))

    def onride(addr, size):
        if "ride" not in got:
            got["ride"] = frame[0]
            got["before"] = struct.unpack("<i", nds.read(sc.PLAYER_RECORD + 0x74, 4))[0]
            if height is not None:
                nds.write(sc.PLAYER_RECORD + 0x74, struct.pack("<i", height))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RIDE): onride}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "ride" in got and f >= got["ride"] + AFTER:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got.get("before"), nds.u32(block), nds.u8(block + 4)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False
    for height, want in ((None, 1), (TOP, 0)):
        before, kind, byte = ran(nds, height)
        ok = kind == LIFT_KIND and byte == want
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: height {before if height is None else height} at 370: kind {kind}, byte "
              f"{byte}, want {want}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
