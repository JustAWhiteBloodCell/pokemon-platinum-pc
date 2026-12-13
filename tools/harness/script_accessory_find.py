"""Command 535 (script-commands/500-599.md, Command 535), from the house state of script_commands.py, as
script_percent.py runs 658: the script after the test-bed script's 73 is rewritten to `535 0x4000 S`, a cry of 0x4000
and 2, and the field generator (0x021BFB14) is pinned to a seed as 535 starts. With r the high half of the
generator's next state % 100, the bucket b is the first i with r below [15, 30, 45, 60, 70, 80, 88, 93, 98][i], else
9, and the group g comes from the species S. Checked, each from a fresh load:
- the variable gets the u16 at ARM9 0x020EBF84 + 0x14 g + 2 b (the table as RAM holds it), for each group's species
  (387, 390, 393, 25, 54, 39 and 1 for "any other") at r 0, 14, 15, 59, 60, 97, 98 and 99, and at r 60 each other
  species of the groups (388-395, 35, 417, 440, 425, 427, 255, 285, 300) and 386, 396 and 493 for "any other";
- the generator steps once, and the cry comes in 535's frame.
The explainer named the routine, the buckets and the groups. About 3 min. usage: run.sh script_accessory_find.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import RNG_LCG, ROOT, Nds, lcg_next  # noqa: E402
from script_commands import words  # noqa: E402

FIND, CRY, ANSWER = 535, 76, 0x4000
TABLE, ROW, ROWS, COLUMNS = 0x020EBF84, 0x14, 6, 10
EDGES = [15, 30, 45, 60, 70, 80, 88, 93, 98]
GROUPS = {387: 2, 390: 0, 393: 1, 25: 4, 54: 3, 39: 5, 1: 0}
MORE = {388: 2, 389: 2, 391: 0, 392: 0, 394: 1, 395: 1, 35: 4, 417: 4, 440: 4, 425: 3, 427: 3, 255: 5, 285: 5, 300: 5,
        386: 0, 396: 0, 493: 0}
RS = (0, 14, 15, 59, 60, 97, 98, 99)


def roll(seed: int) -> int:
    return (lcg_next(seed) >> 16) % 100


def seed_for(r: int) -> int:
    s = 1
    while roll(s) != r:
        s += 1
    return s


def bucket(r: int) -> int:
    return next((i for i, e in enumerate(EDGES) if r < e), len(EDGES))


def ran(nds: Nds, species: int, seed: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(FIND, ANSWER, species, CRY, ANSWER, 0, 2))

    def started(addr, size):
        got.setdefault("at", frame[0])
        nds.pin_rng(seed)

    def cried(addr, size):
        got.setdefault("cry", (frame[0], nds.u16(sc.BLOCK), nds.u32(RNG_LCG)))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, FIND): started, sc.CRY: cried}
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
    nds.load(str(sc.HOUSE))
    table = struct.unpack(f"<{ROWS * COLUMNS}H", nds.read(TABLE, ROWS * ROW))
    print(f"     the table: {table}", flush=True)
    failed = 0
    cases = [(s, g, r) for s, g in GROUPS.items() for r in RS] + [(s, g, 60) for s, g in MORE.items()]
    for species, g, r in cases:
        if True:
            seed = seed_for(r)
            got = ran(nds, species, seed)
            frame, value, state = got.get("cry", (None, None, None))
            want = table[COLUMNS * g + bucket(r)]
            ok = value == want and state == lcg_next(seed) and frame == got.get("at")
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} 535 for species {species} (group {g}) at r {r}: variable {value}, want {want}",
                  flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
