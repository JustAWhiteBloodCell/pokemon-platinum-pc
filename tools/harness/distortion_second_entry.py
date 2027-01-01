"""The Distortion World entered a second time (distortion-world.md, Lifts; boulder-holes.md, The word on entering): 221's own
tail into 573, as distortion_lift.py runs it. As 573's level script comes to 754, the special slot is planted as a first
visit leaves it: kind 9, set up (bit 0 of + 4), lift bits 0x7D7 (+ 0xE) and the progress word 0xFC38 (+ 0x10), the three
boulders sunk in 579. Two cases: flag 0x9AD (the three holes filled) clear and set. Checked 1500 frames on, in 573: 754
ran once, lift bits 0x88 in both, and the word 0x7 with the flag clear, 0x1DC0 with it set.
About 2 min. usage: run.sh tools/harness/distortion_second_entry.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import distortion_lift as dl  # noqa: E402
import script_commands as sc  # noqa: E402
import script_distortion_slot as slot_at  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

KIND, SET_UP, OLD_LIFTS, OLD_WORD = 9, 1, 0x7D7, 0xFC38
LIFTS_AT, WORD_AT = 0xE, 0x10
ALL_FILLED, CLEAR_SLOT = 0x9AD, 754
LIFTS, FIRST_WORD, FILLED_WORD = 0x88, 0x7, 0x1DC0
FRAMES, TAP = 1500, 8


def planted() -> bytes:
    out = bytearray(slot_at.SLOT_SIZE)
    struct.pack_into("<II", out, 0, KIND, SET_UP)
    struct.pack_into("<HI", out, LIFTS_AT, OLD_LIFTS, OLD_WORD)
    return bytes(out)


def case(nds: Nds, filled: bool) -> tuple[int, int, int, list]:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    save = nds.u32(slot_at.SAVE_POINTER)
    slot = save + slot_at.DATA + nds.u32(save + slot_at.TABLE + slot_at.ENTRY * slot_at.SECTION) + slot_at.SLOT
    done, cleared = [], []

    def on73(addr, n):
        if not done:
            done.append(1)
            nds.write(sc.variable(dl.ENTRY_VAR), struct.pack("<H", dl.ENTRY_VALUE))
            sc.set_flag(dl.ENTRY_FLAG)(nds)
            if filled:
                sc.set_flag(ALL_FILLED)(nds)
            tail = (words(dl.FADE, 6, 1, 0, 0, dl.FADE_WAIT, dl.OVERLAY_STEP, dl.RESTART, dl.FORMS, 1, dl.WARP,
                          dl.FIRST, 0, *dl.BESIDE, dl.FACING_DOWN) + words(dl.FADE, 6, 1, 1, 0, dl.FADE_WAIT))
            nds.write(nds.u32(nds.register("r0") + 8) + 2, tail + words(dl.END))

    def on754(addr, n):
        cleared.append(nds.u16(dl.ZONE))
        if len(cleared) == 1:
            nds.write(slot, planted())

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, CLEAR_SLOT): on754}
    for at, f in hooks.items():
        nds.hook("exec", at, f)
    nds.hold("a")
    nds.run(4)
    for frame in range(FRAMES):
        nds.hold(*(("a",) if frame % TAP < 2 else ()))
        nds.run(1)
    for at in hooks:
        nds.hook("exec", at, None)
    return nds.u16(dl.ZONE), nds.u16(slot + LIFTS_AT), nds.u32(slot + WORD_AT), cleared


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for filled, word in ((False, FIRST_WORD), (True, FILLED_WORD)):
        zone, lifts, got, cleared = case(nds, filled)
        ok = (zone, lifts, got, cleared) == (dl.FIRST, LIFTS, word, [dl.FIRST])
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} flag 0x9AD {'set' if filled else 'clear'}: zone {zone}, lift bits "
              f"0x{lifts:x}, word 0x{got:x}, 754 in {cleared}", flush=True)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
