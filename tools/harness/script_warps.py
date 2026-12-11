"""Command 645, new destinations for warps 0-3 (script-commands/600-699.md, Command 645), from the house state of
script_commands.py: as the test-bed script's 73 starts, the player's tile in the location record (the field system, at script
context +0x80, holds it at +0x1C: tile x at +8, z at +0xC) is set as each case says and the test-bed script after 73
rewritten to `645 a b` and a cry; as 645 starts, the generator (0x021BFB14) is pinned to a seed found here for the
draws each case wants. The warps are the event data's (field system +0x14: the warp list at the pointer at +0x18, 12
bytes each). Checked, each from a fresh load, as the cry comes:
- at x 11, z 1 with a 0 and b 0, a first draw % 100 of 25 or more and a second % 6 of 2: the u16 at +4 of warps 1, 2
  and 3 become 273, warp 0 and every other byte stay, and the generator moved two draws;
- the same with a 1: 523;
- a first draw % 100 below 25: 269, one draw;
- a 3: 270, and b 30: 268, with no draw;
- x 20: all but warp 1; x 11, z 20: all but warp 2; x 11, z 5: all four; x 3: all but warp 3;
- a and b may be variables;
- the table at 0x020EABFC, 3 rows of 6 u16, holds 271-273 and 518-532 in order;
- the cry comes in 645's frame.
About 3 min. usage: run.sh script_warps.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import RNG_LCG, ROOT, Nds, lcg_next  # noqa: E402
from script_commands import words  # noqa: E402

FIELD, WARP = 0x80, 12


def seed_for(first_below_25: bool, second: int) -> int:
    """A seed whose first draw % 100 is below 25 or not as asked and whose second draw % 6 is `second`."""
    for s in range(1, 1 << 20):
        a, b = lcg_next(s) >> 16, lcg_next(s, 2) >> 16
        if (a % 100 < 25) == first_below_25 and (first_below_25 or b % 6 == second):
            return s
    raise ValueError("no seed")


def warped(nds: Nds, x: int, z: int, a: int, b: int, seed: int, through_variable=False) -> tuple:
    """Before and after `645 a b` at tile (x, z) with the generator at `seed` as 645 starts: the first four warp
    records, the draws made (None: the generator's state is not `seed` advanced 0-3 times), and the frames from 645
    to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen, where = [0], [], [], []

    def warps():
        return nds.read(nds.u32(where[0] + 0x18), 4 * WARP)

    def on73(addr, size):
        field = nds.u32(nds.register("r0") + FIELD)
        where.append(nds.u32(field + 0x14))
        location = nds.u32(field + 0x1C)
        nds.w32(location + 8, x)
        nds.w32(location + 0xC, z)
        if through_variable:
            patch = words(40, 0x8004, a) + words(40, 0x8005, b) + words(645, 0x8004, 0x8005)
        else:
            patch = words(645, a, b)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def on645(addr, size):
        log.append(("645", frame[0]))
        nds.pin_rng(seed)
        seen.append(warps())

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if len(seen) == 1:
            state = nds.u32(RNG_LCG)
            seen.append((warps(), next((n for n in range(4) if lcg_next(seed, n) == state), None)))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 645): on645, sc.CRY: cried}
    for h, f in hooks.items():
        nds.hook("exec", h, f)
    nds.hold("a")
    for f in range(60):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(seen) == 2:
            break
    for h in hooks:
        nds.hook("exec", h, None)
    start = next((f for k, f in log if k == "645"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (*seen, None if None in (start, cry) else cry - start)


def expected(before: bytes, kept: int | None, to: int) -> bytes:
    out = bytearray(before)
    for i in range(4):
        if i != kept:
            out[WARP * i + 4:WARP * i + 6] = to.to_bytes(2, "little")
    return bytes(out)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    nds.load(str(sc.HOUSE))
    table = [nds.u16(0x020EABFC + 2 * i) for i in range(18)]
    check("the destination table", table == [271, 272, 273] + list(range(518, 533)), table)
    two, one = seed_for(False, 2), seed_for(True, 0)
    cases = [
        ("a 0, two draws", (11, 1, 0, 0, two), 0, 273, 2),
        ("a 1, two draws", (11, 1, 1, 0, two), 0, 523, 2),
        ("a 0, one draw below 25", (11, 1, 0, 0, one), 0, 269, 1),
        ("a 3", (11, 1, 3, 0, two), 0, 270, 0),
        ("b 30", (11, 1, 0, 30, two), 0, 268, 0),
        ("x 20", (20, 1, 0, 0, two), 1, 273, 2),
        ("x 11, z 20", (11, 20, 0, 0, two), 2, 273, 2),
        ("x 11, z 5", (11, 5, 0, 0, two), None, 273, 2),
        ("x 3", (3, 1, 0, 0, two), 3, 273, 2),
    ]
    for name, args, kept, to, draws in cases:
        got = warped(nds, *args)
        if len(got) < 3:
            check(name, False, got)
            continue
        before, (after, made), frames = got
        ok = after == expected(before, kept, to) and made == draws and frames == 0
        check(name, ok, (before.hex(), after.hex(), f"{made} draws", f"{frames} frames"))
    got = warped(nds, 11, 1, 1, 0, two, through_variable=True)
    ok = len(got) == 3 and got[1][0] == expected(got[0], 0, 523) and got[2] == 0
    check("a and b through variables", ok, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
