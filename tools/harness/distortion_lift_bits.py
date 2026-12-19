"""The Distortion World's lift bits as the player first enters it (distortion-world.md, Lifts): 221's own tail into
573, as distortion_lift.py runs it, with A tapped. Logged: each run of overlay 9's first setup (0x02249CC4) and of the
routine it calls to write the lift-bits word (0x02249D68), with r0-r3. Checked: the setup runs once, in 573, and the
write gets 0x88 (bits 3 and 7) as its value (r1).
About 1 min. usage: run.sh tools/harness/distortion_lift_bits.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import distortion_lift as dl  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SETUP, SETUP_CALL = 0x02249CC4, 0x02249D68
FIRST_BITS, FRAMES, TAP = 0x88, 1500, 8


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, regs, frame = [], [], [0]

    def on73(addr, n):
        if not done:
            done.append(1)
            nds.write(sc.variable(dl.ENTRY_VAR), struct.pack("<H", dl.ENTRY_VALUE))
            sc.set_flag(dl.ENTRY_FLAG)(nds)
            tail = (words(dl.FADE, 6, 1, 0, 0, dl.FADE_WAIT, dl.OVERLAY_STEP, dl.RESTART, dl.FORMS, 1, dl.WARP,
                          dl.FIRST, 0, *dl.BESIDE, dl.FACING_DOWN) + words(dl.FADE, 6, 1, 1, 0, dl.FADE_WAIT))
            nds.write(nds.u32(nds.register("r0") + 8) + 2, tail + words(dl.END))

    def on_setup(addr, n, name):
        regs.append((frame[0], name, [nds.register(f"r{k}") for k in range(4)]))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", SETUP, lambda a, n: on_setup(a, n, "setup"))
    nds.hook("exec", SETUP_CALL, lambda a, n: on_setup(a, n, "call"))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    for frame[0] in range(FRAMES):
        nds.hold(*(("a",) if frame[0] % TAP < 2 else ()))
        nds.run(1)
    zone = nds.u16(dl.ZONE)
    nds.close()
    calls = [r for _, name, r in regs if name == "call"]
    ok = zone == dl.FIRST and len([1 for _, name, _ in regs if name == "setup"]) == 1 and len(calls) == 1 \
        and calls[0][1] == FIRST_BITS
    print(f"{'ok  ' if ok else 'FAIL'} the first setup writes lift bits 0x88 in 573: zone {zone}, "
          f"{[(f, name, hex(r[1])) for f, name, r in regs]}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
