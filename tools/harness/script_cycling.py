"""Commands 703 and 201 (script-commands/700-799.md, Command 703; script-commands/200-299.md, Command 201), the
Cycling Road's (Route 206's field start, file 435 entry 1), from the house state of script_commands.py: as the
test-bed script's 73 starts, the script after 73 is rewritten to the case's commands, a cry and 2. Read at the cry:
block 0 + 0x12D0-0x12EF (the location block; + 0x64 at 0x12E4) and the player's avatar word (0x022A6438 + 0). Checked,
each from a fresh load:
- 703 writes 0x4A5 to block 0 + 0x12E4 and changes no other byte there;
- `201 1` sets bit 0x8 of the avatar's word and nothing else of it; `201 0` and `201 2` after it clear it again;
- each goes on in its own frame (the cry's, frame 1).
About 30 s. usage: run.sh script_cycling.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
LOCATION, LOCATION_SIZE, MUSIC_AT = 0x12D0, 0x20, 0x12E4
AVATAR = 0x022A6438
CYCLING_MUSIC, SLOPE_BIT = 0x4A5, 0x8


def ran(nds: Nds, patch: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        got["before"] = (nds.read(BLOCK0 + LOCATION, LOCATION_SIZE), nds.u32(AVATAR))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0) + words(2))

    def cry(addr, size):
        got.setdefault("cry", (frame[0], nds.read(BLOCK0 + LOCATION, LOCATION_SIZE), nds.u32(AVATAR)))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(12):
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
    cases = (("703", words(703), "music"), ("201 1", words(201) + b"\1", "set"),
             ("201 1, 201 0", words(201) + b"\1" + words(201) + b"\0", "clear"),
             ("201 1, 201 2", words(201) + b"\1" + words(201) + b"\2", "clear"))
    for name, patch, want in cases:
        g = ran(nds, patch)
        if "cry" not in g:
            failed += 1
            print(f"FAIL {name}: no cry", flush=True)
            continue
        (b0, s0), (f, b1, s1) = g["before"], g["cry"]
        changed = [LOCATION + i for i in range(LOCATION_SIZE) if b0[i] != b1[i]]
        music = struct.unpack_from("<H", b1, MUSIC_AT - LOCATION)[0]
        if want == "music":
            ok = music == CYCLING_MUSIC and changed == [MUSIC_AT, MUSIC_AT + 1] and s1 == s0
        else:
            ok = not changed and s1 == (s0 | SLOPE_BIT if want == "set" else s0 & ~SLOPE_BIT)
        ok = ok and f == 1
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: cry {f}, location bytes changed {[hex(c) for c in changed]}, "
              f"+ 0x64 {music:#x}, avatar {s0:#x} -> {s1:#x}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
