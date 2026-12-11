"""Command 791, the player's tile and height into three variables (script-commands/700-799.md, Command 791), from the house state
of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `791 V V+1 V+2` (V
0x4080, saved variables) and a cry, and as 791 starts the player's record (script_commands.PLAYER_RECORD) gets X at + 0x64, H at + 0x68
and Z at + 0x6C. Checked, each from a fresh load:
- the variables become X, H / 2 rounded toward zero (as a u16) and Z, for H 7, 8, 0 and -3;
- the cry comes in 73's frame.
The explainer named the routine and the fields. About 1 min. usage: run.sh script_player_place.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PLACE, CRY = 791, 76
OUT = (sc.LEFT_SIGN, sc.LEFT_SIGN + 1, sc.LEFT_SIGN + 2)  # saved variables, read from the save block
X_AT, HEIGHT_AT, Z_AT = 0x64, 0x68, 0x6C
CASES = [(11, 7, 9), (300, 8, 502), (5, 0, 6), (2, -3, 4)]


def ran(nds: Nds, x: int, h: int, z: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            got["at"] = frame[0]
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(PLACE, *OUT) + words(CRY, 1, 0, 2))

    def on791(addr, size):
        for offset, v in ((X_AT, x), (HEIGHT_AT, h), (Z_AT, z)):
            nds.write(sc.PLAYER_RECORD + offset, struct.pack("<i", v))

    def on_cry(addr, size):
        got.setdefault("cry", (frame[0], [nds.u16(sc.variable(v)) for v in OUT]))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, PLACE): on791, sc.CRY: on_cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        if "cry" in got:
            break
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for x, h, z in CASES:
        half = int(h / 2) & 0xFFFF
        got = ran(nds, x, h, z)
        ok = got.get("cry") == (got.get("at"), [x, half, z])
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 791 at ({x}, {h}, {z}): {x}, {half:#x}, {z} in 73's frame"
              + ("" if ok else f": {got}"), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
