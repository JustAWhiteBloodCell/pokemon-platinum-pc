"""The Day Care's walking step (script-commands/400-499.md, The Day Care), from the house state of script_commands.py:
the test-bed script's 73 is rewritten to give a level-20 Ditto and a level-5 Turtwig of the player's and leave both
(compatibility 20), as script_day_care.py does. Then slot 0's + 0xE8 is written 0x10 and slot 1's 0xFE, and the
player walks left and right. As the step routine the explainer named (0x021E7154) is first entered, the field
generator (0x021BFB14) is written so that its next draw is R, and the twister's table is read. Checked, each from a
fresh load, after that step:
- R = 13106 (20 > 13106 × 100 / 0xFFFF): both + 0xE8 gained 1 (0x11, 0xFF), the egg's word (+ 0x1D8) is one of the
  twister's next outputs (a tempered word of the table read, or of the table twisted once), not 0;
- R = 13107 (20 × 0xFFFF / 100 rounds to it): the gains as before and no egg;
- R = 0 with slot 1 at 0xFD: no roll (+ 0x1D8 stays 0 with the 0xFE reached).
About 1 min. usage: run.sh day_care_step.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_day_care as dc  # noqa: E402
from nds import RNG_LCG, RNG_MT, ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

STEP_ROUTINE = 0x021E7154
LCG_MUL, LCG_ADD = 0x41C64E6D, 0x6073
PASS, FAIL = 13106, 13107  # the draws either side of compatibility 20
SLOT0_GAIN, SLOT1_GAIN = 0x10, 0xFE
SETTLE_FRAMES, B_EVERY, WALK_FRAMES, TURN_FRAMES = 240, 20, 600, 48
MT_WORDS = 624


def state_before(draw: int) -> int:
    """A generator state whose next draw is `draw`."""
    after = draw << 16 | 0x1234
    return (after - LCG_ADD) * pow(LCG_MUL, -1, 1 << 32) & 0xFFFFFFFF


def tempered(y: int) -> int:
    y ^= y >> 11
    y ^= y << 7 & 0x9D2C5680
    y ^= y << 15 & 0xEFC60000
    return (y ^ y >> 18) & 0xFFFFFFFF


def twisted(w: list) -> list:
    w = list(w)
    for i in range(MT_WORDS):
        y = (w[i] & 0x80000000) | (w[(i + 1) % MT_WORDS] & 0x7FFFFFFF)
        w[i] = w[(i + 397) % MT_WORDS] ^ (y >> 1) ^ (0x9908B0DF if y & 1 else 0)
    return w


def stepped(nds: Nds, draw: int, slot1: int) -> dict:
    two = (words(dc.GIVE, dc.DITTO, 20, 0, dc.R) + words(dc.GIVE, dc.TURTWIG, 5, 0, dc.R) + words(dc.LEAVE, 0xDDDD)
           + words(dc.LEAVE, 0xEEEE) + words(dc.CRY, dc.R, 0) + words(dc.END))
    dc.ran(nds, two, {})
    for f in range(SETTLE_FRAMES):
        nds.hold(*(["b"] if f % B_EVERY == 0 else []))
        nds.run(1)
    nds.write(dc.DAY_CARE + dc.GAINED, struct.pack("<I", SLOT0_GAIN))
    nds.write(dc.DAY_CARE + dc.SLOT + dc.GAINED, struct.pack("<I", slot1))
    got = {}

    def on_step(addr, size):
        if "table" not in got:
            nds.write(RNG_LCG, struct.pack("<I", state_before(draw)))
            got["table"] = list(struct.unpack(f"<{MT_WORDS}I", nds.read(RNG_MT, 4 * MT_WORDS)))

    nds.hook("exec", STEP_ROUTINE, on_step)
    for f in range(WALK_FRAMES):
        nds.hold("left" if (f // TURN_FRAMES) % 2 == 0 else "right")
        nds.run(1)
        if "table" in got:
            break
    nds.hold()
    nds.run(2)
    nds.hook("exec", STEP_ROUTINE, None)
    got["gains"] = [nds.u32(dc.DAY_CARE + dc.SLOT * i + dc.GAINED) for i in range(2)]
    got["egg"] = nds.u32(dc.DAY_CARE + dc.EGG)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    got = stepped(nds, PASS, SLOT1_GAIN)
    table = got.get("table", [])
    outputs = {tempered(w) for w in table} | {tempered(w) for w in twisted(table)} if table else set()
    check("draw 13106: both gain 1, an egg from the twister", got["gains"] == [SLOT0_GAIN + 1, SLOT1_GAIN + 1]
          and got["egg"] != 0 and got["egg"] in outputs, {k: v for k, v in got.items() if k != "table"})
    got = stepped(nds, FAIL, SLOT1_GAIN)
    check("draw 13107: both gain 1, no egg", got["gains"] == [SLOT0_GAIN + 1, SLOT1_GAIN + 1] and got["egg"] == 0,
          {k: v for k, v in got.items() if k != "table"})
    got = stepped(nds, 0, SLOT1_GAIN - 1)
    check("slot 1 reaching 0xFE: no roll", got["gains"][1] == SLOT1_GAIN and got["egg"] == 0,
          {k: v for k, v in got.items() if k != "table"})
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
