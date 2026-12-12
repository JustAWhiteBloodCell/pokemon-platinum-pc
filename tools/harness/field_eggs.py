"""Egg cycles (field-movement.md, Egg cycles), from the house state of script_commands.py (no Pokémon in the party):
the test-bed script's 73 is rewritten to `151 387 11` and 2, which gives an egg in slot 0 and ends. Then the egg's
counter (its friendship, section A + 0x0C) is set, the section encrypted again with the new checksum (as
script_hatch.py does), and save block 0's byte + 0x1830 (the cycle's step count) is set to 250. The player walks
left and right. The tile changes as a step begins, so the values read there are those after the step before.
Checked, each from a fresh load:
- the counter 3: it is 2 after the fifth step (250 + 5 = 255), and the step count is then 0 and counts on;
- the counter 0: the fifth step starts common script 2031 (0x0203E880 with r1 2031), and the counter stays 0;
- the counter 3 and the step count left as the state has it: no change in 4 steps (the count is not at 251 or more).
The explainer named the routines. About 2 min. usage: run.sh field_eggs.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_hatch as sh  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
CYCLE_STEPS_AT = BLOCK0 + 0x1830
START_SCRIPT, HATCH_SCRIPT = 0x0203E880, 2031
STEPS_BEFORE, CYCLE = 250, 255
GIVE_FRAMES, KEY_EVERY, WALK_FRAMES, TURN_FRAMES = 400, 20, 900, 48


def given(nds: Nds) -> None:
    """The house state with an egg in slot 0, from the rewritten test-bed script."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(151, sh.SPECIES, 11, 2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hold("a")
    for f in range(GIVE_FRAMES):
        if f == 4:
            nds.hold()
        if f > 30 and f % KEY_EVERY == 0:
            nds.hold("b")
        if f > 30 and f % KEY_EVERY == 2:
            nds.hold()
        nds.run(1)
    nds.hook("exec", sc.handler(nds, 73), None)


def set_counter(nds: Nds, value: int) -> None:
    at, raw, a = sh.section(nds, "A")
    raw[a + sh.FRIENDSHIP] = value
    halves = list(struct.unpack("<64H", raw))
    check = sum(halves) & 0xFFFF
    nds.write(at + 6, struct.pack("<H", check))
    nds.write(at + 8, struct.pack("<64H", *sh.bt.crypt(halves, check)))


def walked(nds: Nds, counter: int, steps_before, steps: int) -> dict:
    given(nds)
    set_counter(nds, counter)
    if steps_before is not None:
        nds.write(CYCLE_STEPS_AT, bytes([steps_before]))
    tile = lambda: struct.unpack("<ii", nds.read(sc.PLAYER_RECORD + 0x58, 4) + nds.read(sc.PLAYER_RECORD + 0x60, 4))
    got = {"counters": [], "counts": [], "started": None}
    taken = [0]

    def on_start(addr, size):
        if nds.register("r1") == HATCH_SCRIPT and got["started"] is None:
            got["started"] = taken[0]

    nds.hook("exec", START_SCRIPT, on_start)
    last = tile()
    for f in range(WALK_FRAMES):
        nds.hold("left" if (f // TURN_FRAMES) % 2 == 0 else "right")
        nds.run(1)
        if tile() != last:
            last = tile()
            taken[0] += 1
            got["counters"].append(sh.slot0(nds)["friendship"])
            got["counts"].append(nds.u8(CYCLE_STEPS_AT))
            if taken[0] == steps or got["started"] is not None:
                break
    nds.hold()
    nds.hook("exec", START_SCRIPT, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    got = walked(nds, 3, STEPS_BEFORE, 7)
    check("counter 3, count 250: 2 after the fifth step, the count 0 then counting on",
          got["counters"] == [3, 3, 3, 3, 3, 2, 2] and got["counts"] == [250, 251, 252, 253, 254, 0, 1], got)
    got = walked(nds, 0, STEPS_BEFORE, 7)
    check("counter 0, count 250: the fifth step starts 2031, the counter stays 0",
          got["started"] == CYCLE - STEPS_BEFORE and got["counters"][-1] == 0, got)
    got = walked(nds, 3, None, 4)
    check("counter 3, the state's count: no change in 4 steps", got["counters"] == [3] * 4
          and got["counts"][0] + 3 == got["counts"][-1] and got["started"] is None, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
