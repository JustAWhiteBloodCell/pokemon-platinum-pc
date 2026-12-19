"""The Battle Tower's generator and a set's trainers (script-commands/400-499.md, Command 477 cases 57 and 52), from
the house state of script_commands.py: as 73 starts, the points record (save section 23 + 0x954) gets a day seed S at
+ 4, the "streak runs" flag of the mode at + 8 and the mode's counter n at + 0xA, and the test-bed script is
replaced by `475 0 M`, `477 57 0 R`, `477 52 0 R`. Predicted (the explainer's reading, frontier-tower.txt):
- 57 with no streak running: S steps once (S * 0x5D588B65 + 1) and is kept at + 4; the generator W + 8 becomes
  S' * 0x02E90EDD + 1; with a streak running: S is kept, and W + 8 is S * 0x02E90EDD + 1 stepped 24 n more times;
- 475 keeps n at W + 0x1C only with a streak running (else 0);
- 52: W + 0x3E gets seven trainers, battle b of set s (W + 0x1C, at most 7) drawn by the picker: 305 and 306 for b = 6 of
  sets 2 and 6, 200 + r % 100 from set 7, else lo + r % (hi - lo + 1) from the set's range; a repeat draws again;
  a draw steps the generator and gives the state / 0xFFFF.
About 1 min. usage: run.sh script_tower_set.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

DAY, TOWER_STEP, MASK = 0x5D588B65, 0x02E90EDD, 0xFFFFFFFF
SEED, TRAINERS = 57, 52
POINTS = 0x954
OUT = 0x4050
LAST_BATTLE = [(100, 119), (120, 139), (140, 159), (160, 179), (180, 199), (200, 219), (220, 239)]
OTHER_BATTLE = [(0, 99), (80, 119), (100, 139), (120, 159), (140, 179), (160, 199), (180, 219)]
PALMER = {2: 305, 6: 306}


def step(x: int) -> int:
    return (x * TOWER_STEP + 1) & MASK


def predicted(seed: int, running: bool, n: int) -> tuple[int, int, list]:
    if running:
        x = step(seed)
        for _ in range(24 * n):
            x = step(x)
        kept = seed
    else:
        kept = (seed * DAY + 1) & MASK
        x = step(kept)
    state, ids = x, []

    def draw() -> int:
        nonlocal x
        x = step(x)
        return (x // 0xFFFF) & 0xFFFF

    s = min(n if running else 0, 7)
    for b in range(7):
        while True:
            if b == 6 and s in PALMER:
                t = PALMER[s]
            elif s >= 7:
                t = 200 + draw() % 100
            else:
                lo, hi = (LAST_BATTLE if b == 6 else OTHER_BATTLE)[s]
                t = lo + draw() % (hi - lo + 1)
            if t not in ids:
                break
        ids.append(t)
    return kept, state, ids


def ran(nds: Nds, mode: int, seed: int, running: bool, n: int, patch: bytes) -> dict:
    got = {}

    def on73(addr, size):
        if "fs" in got:
            return
        got["fs"] = nds.u32(nds.register("r0") + tw.FIELD_SYSTEM)
        rec = tw.section(nds, 23) + POINTS
        nds.write(rec + 4, seed.to_bytes(4, "little"))
        flags = nds.u16(rec + 8) & ~(1 << (8 + mode)) | (running << (8 + mode))
        nds.write(rec + 8, flags.to_bytes(2, "little"))
        nds.write(rec + 0xA + 2 * mode, n.to_bytes(2, "little"))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2))

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    at = sc.handler(nds, 73)
    nds.hook("exec", at, on73)
    nds.hold("a")
    for f in range(200):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", at, None)
    w = nds.u32(got["fs"] + tw.WORK)
    rec = tw.section(nds, 23) + POINTS
    return {"seed": nds.u32(rec + 4), "random": nds.u32(w + 8), "sets": nds.u16(w + 0x1C),
            "ids": [nds.u16(w + 0x3E + 2 * i) for i in range(14)], "r": nds.u16(sc.variable(OUT))}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    for mode, seed, running, n in ((0, 0x12345678, False, 0), (0, 0x12345679, False, 0), (1, 0x12345678, False, 2),
                                   (0, 0xCAFEBABE, True, 3), (0, 0x0BADF00D, True, 6), (1, 0x01020304, True, 9)):
        got = ran(nds, mode, seed, running, n, words(tw.MAKE, 0, mode, tw.TOWER, SEED, 0, OUT, tw.TOWER, TRAINERS,
                                                      0, 0x8005))
        kept, state, ids = predicted(seed, running, n)
        name = f"mode {mode}, S {seed:#x}, {'running' if running else 'new'}, n {n}"
        print(name, "random after 52", hex(got["random"]))
        check(f"{name}: 475's sets played", got["sets"], n if running else 0)
        check(f"{name}: 57's kept seed", got["seed"], kept)
        check(f"{name}: 57's R", got["r"], (state // 0xFFFF) & 0xFFFF)
        check(f"{name}: 52's trainers", got["ids"][:7], ids)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
