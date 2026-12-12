"""Egg cycles (field-movement.md, Egg cycles), from the house state of script_commands.py (no Pokémon in the party):
the test-bed script's 73 is rewritten to `151 387 11` and 2, which gives an egg in slot 0 and ends. Then the egg's
counter (its friendship, section A + 0x0C) is set, the section encrypted again with the new checksum (as
script_hatch.py does), and save block 0's byte + 0x1830 (the cycle's step count) is set to 250. The player walks
left and right. The tile changes as a step begins, so the values read there are those after the step before.
Checked, each from a fresh load:
- the counter 3: it is 2 after the fifth step (250 + 5 = 255), and the step count is then 0 and counts on;
- the counter 0: the fifth step starts common script 2031 (0x0203E880 with r1 2031), and the counter stays 0;
- the counter 3 and the step count left as the state has it: no change in 4 steps (the count is not at 251 or more);
- a Magmar (species 126, only ability 49) added after the egg by `150 126 30 0 0x800C`, its section A + 0x0D read as
  49, the counter 3: 1 after the fifth step (a cycle takes 2);
- the counter 0, then 2031 run with B every 30 frames (no nickname): the member's decrypted sections change only in
  the friendship (120), the IV word's egg bit, the name, the met place (B + 0x1E and D + 0x18, the zone's place) and
  the met date (D + 0x13-0x15); the Pokédex's caught and seen bits for the species are set.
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
HATCH_FRAMES, B_EVERY = 1800, 30
GIVE, MAGMAR, MAGMAR_LEVEL, RESULT, FLAME_BODY, ABILITY = 150, 126, 30, 0x800C, 49, 0x0D
DEX, CAUGHT_AT, SEEN_AT = 0x0227F4D8, 0x04, 0x44  # the Pokédex's section, its caught and seen bits
NAME = range(0x00, 0x16)  # section C's name


def given(nds: Nds, warm: bool = False) -> None:
    """The house state with an egg in slot 0, and with `warm` a Magmar in slot 1, from the rewritten test-bed
    script."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(addr, size):
        if not done:
            done.append(1)
            magmar = words(GIVE, MAGMAR, MAGMAR_LEVEL, 0, RESULT) if warm else b""
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(151, sh.SPECIES, 11) + magmar + words(2))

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


def walked(nds: Nds, counter: int, steps_before, steps: int, warm: bool = False) -> dict:
    given(nds, warm)
    set_counter(nds, counter)
    if steps_before is not None:
        nds.write(CYCLE_STEPS_AT, bytes([steps_before]))
    return walked_on(nds, steps)


def walked_on(nds: Nds, steps: int = CYCLE) -> dict:
    """Steps left and right until `steps` are taken or 2031 starts."""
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


def member(nds: Nds) -> dict:
    """Slot 0's four sections, decrypted, by name."""
    e = nds.read(sh.bt.PARTY, sh.bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    raw = struct.pack("<64H", *sh.bt.crypt(list(struct.unpack_from("<64H", e, 8)), check))
    order = sh.bt.ORDERS[(pid >> 13 & 31) % 24]
    return {n: raw[32 * order.index(n):32 * order.index(n) + 32] for n in "ABCD"}


def hatched(nds: Nds) -> dict:
    """The counter 0 and the count 250: the walk until 2031 starts, then B every B_EVERY frames."""
    given(nds)
    set_counter(nds, 0)
    nds.write(CYCLE_STEPS_AT, bytes([STEPS_BEFORE]))
    before, dex = member(nds), nds.read(DEX, 0x80)
    got = walked_on(nds)
    for f in range(HATCH_FRAMES):
        if f % B_EVERY == 0:
            nds.hold("b")
        else:
            nds.hold()
        nds.run(1)
    after, dex_after = member(nds), nds.read(DEX, 0x80)
    got["changed"] = sorted((n, i) for n in "ABCD" for i in range(32) if before[n][i] != after[n][i]
                            and not (n == "C" and i in NAME))
    got["after"] = after
    bit = sh.SPECIES - 1
    got["dex"] = [dex_after[at + bit // 8] >> bit % 8 & 1 for at in (CAUGHT_AT, SEEN_AT)]
    got["dex before"] = [dex[at + bit // 8] >> bit % 8 & 1 for at in (CAUGHT_AT, SEEN_AT)]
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
    got = walked(nds, 3, STEPS_BEFORE, 7, warm=True)
    e = nds.read(sh.bt.PARTY + sh.bt.ENTRY, sh.bt.ENTRY)
    pid, _, seed = struct.unpack_from("<IHH", e)
    raw = struct.pack("<64H", *sh.bt.crypt(list(struct.unpack_from("<64H", e, 8)), seed))
    a = 32 * sh.bt.ORDERS[(pid >> 13 & 31) % 24].index("A")
    got["slot 1"] = (struct.unpack_from("<H", raw, a)[0], raw[a + ABILITY])
    check("a Magmar with ability 49, counter 3, count 250: 1 after the fifth step",
          got["slot 1"] == (MAGMAR, FLAME_BODY) and got["counters"] == [3, 3, 3, 3, 3, 1, 1], got)
    got = hatched(nds)
    a, b, d = got["after"]["A"], got["after"]["B"], got["after"]["D"]
    expected = [("A", sh.FRIENDSHIP), ("B", 0x13), ("B", 0x1E), ("D", 0x13), ("D", 0x14), ("D", 0x15), ("D", 0x18)]
    check("counter 0, hatched through 2031: friendship, egg bit, name, met place and date; the Pokédex marked",
          got["started"] is not None and got["changed"] == expected and a[sh.FRIENDSHIP] == sh.HATCHED_FRIENDSHIP
          and b[0x13] & 0x40 == 0 and b[0x1E] == d[0x18] != 0 and got["dex before"] == [0, 0] and got["dex"] == [1, 1],
          {k: v for k, v in got.items() if k != "after"})
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
