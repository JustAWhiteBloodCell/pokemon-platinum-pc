"""Command 94 on the special objects 0xF2 and 0xF1 (game-scripts.md, Movement lists), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's first commands, then
`94 who` with a list of one walk left (14), 95, a cry (76 25 0) and 2. The test-bed person's tile is read 120 frames on, and the game's
error routine ERROR is watched. Checked, each from a fresh load:
- after `109 0 0x30` (her movement code 0x30), 94 on 0xF2 walks her a tile left, and the cry comes 21 frames after
  the 73, as for a walk by the test-bed person's id;
- with the test-bed person's code as found, 94 on 0xF2 reaches the error routine, she does not move, and the script goes on;
- 94 on 0xF1 reaches the error routine with the test-bed person's code as found or 0x30.
About 1 min. usage: run.sh script_follower.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HER = sc.HER_RECORD
ERROR = 0x02022974


def tile(nds: Nds) -> tuple[int, int]:
    return struct.unpack("<ii", nds.read(HER + 0x58, 4) + nds.read(HER + 0x60, 4))


def ran(nds: Nds, before: bytes, who: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}
    walk = struct.pack("<HHHH", 14, 1, 0xFE, 0)

    def on73(addr, size):
        got["73"], got["from"] = frame[0], tile(nds)
        # The list starts 10 bytes after the 94: 95 (2), 76 25 0 (6) and 2 (2).
        script = before + struct.pack("<HHi", 94, who, 10) + words(95, 76, 25, 0, 2) + walk
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", frame[0]),
             ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(120):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    got["to"] = tile(nds)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    follow = words(109, 0, 0x30)
    g = ran(nds, follow, 0xF2)
    x, z = g["from"]
    check("0xF2 with code 0x30: she walks", g["to"] == (x - 1, z) and "error" not in g
          and g.get("cry") == g["73"] + 21, g)
    g = ran(nds, b"", 0xF2)
    check("0xF2 with no code 0x30: error", "error" in g and g["to"] == g["from"] and "cry" in g, g)
    for before in (b"", follow):
        g = ran(nds, before, 0xF1)
        check(f"0xF1{' with code 0x30' if before else ''}: error", "error" in g and g["to"] == g["from"], g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
