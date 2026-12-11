"""Command 658, a roll of P in 101 (script-commands/600-699.md, Command 658), from the house state of
script_commands.py: as the
test-bed script's 73 starts, the script after 73 is rewritten to `40 0x4000 7`, `658 P 0x4000` (P a byte) and a cry
of 0x4000, and the field generator (0x021BFB14) is pinned to a seed as 658 starts. With r the high half of the
generator's next state % 101, checked, each from a fresh load:
- the variable gets 1 when r <= P and 0 otherwise, for P 10 and 25 (the ROM's) and 0, with seeds giving r on each side;
- P 100 and 150 give 1 with r 100, the highest r: from 100 on, P always gives 1;
- the generator steps once, and the cry comes in 658's frame.
The explainer named the routine. About 1 min. usage: run.sh script_percent.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import RNG_LCG, ROOT, Nds, lcg_next  # noqa: E402
from script_commands import words  # noqa: E402

ROLL, SET_NUMBER, CRY, ANSWER = 658, 40, 76, 0x4000
FACES = 101


def roll(seed: int) -> int:
    return (lcg_next(seed) >> 16) % FACES


def seed_for(want, start: int = 1) -> int:
    """The first seed from `start` whose roll passes `want`."""
    s = start
    while not want(roll(s)):
        s += 1
    return s


def ran(nds: Nds, p: int, seed: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            run = words(SET_NUMBER, ANSWER, 7) + struct.pack("<HBH", ROLL, p, ANSWER)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, ANSWER, 0, 2))

    def started(addr, size):
        got.setdefault("658", frame[0])
        nds.pin_rng(seed)

    def cried(addr, size):
        got.setdefault("cry", (frame[0], nds.register("r0"), nds.u32(RNG_LCG)))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, ROLL): started, sc.CRY: cried}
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
    cases = []
    for p in (10, 25, 0):
        cases.append((p, seed_for(lambda r, p=p: r == p)))
        cases.append((p, seed_for(lambda r, p=p: r == p + 1)))
        cases.append((p, seed_for(lambda r, p=p: r > 60)))
    hundred = seed_for(lambda r: r == 100)
    cases += [(100, hundred), (150, hundred)]
    failed = 0
    for p, seed in cases:
        r = roll(seed)
        want = 1 if r <= min(p, 100) else 0
        got = ran(nds, p, seed)
        ok = got.get("cry") == (got.get("658"), want, lcg_next(seed))
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 658 {p} with r {r}: {want}, one step, in its frame" + ("" if ok else f": {got}"),
              flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
