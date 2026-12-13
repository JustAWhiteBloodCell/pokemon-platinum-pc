"""Command 649, a Poffin into the case (script-commands/600-699.md, Command 649), from the house state of
script_commands.py: as the test-bed script's 73 starts, the Poffin case in RAM (block 0 + 0x52E8: 100 slots of 8 bytes,
0x1E in + 0 when free) is written, and the script after 73 is rewritten to 649 R f0 f1 f2 f3 f4 v (each a u16 value)
and a cry of R. Checked, each from a fresh load:
- the record goes to the first free slot: + 0 the kind, + 1 to + 5 the flavours, + 6 v, + 7 0; R is the kind;
- the kind (`kind` below): any flavour of 50 or more 28; else none 27 (its flavours written as 0, 2, 0, 2, 2), one
  flavour i 6 i, two 5 times the stronger's index plus the other's (on a tie the lower index is the stronger), three
  25, four or five 26;
- a full case gives R 0xFFFF and stays as it was.
About 1 min. usage: run.sh script_poffin_fill.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CASE = 0x0227E1B0 + 0x52E8
SLOTS, SLOT, FREE = 100, 8, 0x1E
FILL, CRY, ANSWER, FULL = 649, 76, 0x4000, 0xFFFF
STRONG, NONE, THREE, MORE = 50, 27, 25, 26
NONE_FLAVOURS = (0, 2, 0, 2, 2)


def ran(nds: Nds, f, v, case: bytes):
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, done = {}, []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(CASE, case)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(FILL, ANSWER, *f, v) + words(CRY, ANSWER, 0, 2))

    def cried(addr, size):
        got.setdefault("v", nds.u16(sc.BLOCK))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cried}
    for a, fn in hooks.items():
        nds.hook("exec", a, fn)
    nds.hold("a")
    for i in range(30):
        if "v" in got:
            break
        if i == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got.get("v"), nds.read(CASE, SLOTS * SLOT)


def kind(f) -> int:
    given = [i for i, x in enumerate(f) if x]
    if any(x >= STRONG for x in f):
        return 28
    if not given:
        return NONE
    if len(given) == 1:
        return 6 * given[0]
    if len(given) == 2:
        a, b = sorted(given, key=lambda i: (-f[i], i))
        return 5 * a + b
    return THREE if len(given) == 3 else MORE


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    free = bytes([FREE]) + bytes(SLOT - 1)
    taken = bytes([1, 9, 9, 9, 9, 9, 9, 0])
    for f, v in [((0, 0, 0, 0, 0), 5), ((10, 0, 0, 0, 0), 20), ((0, 10, 0, 0, 0), 20), ((0, 0, 0, 0, 10), 20),
                 ((10, 20, 0, 0, 0), 20), ((20, 10, 0, 0, 0), 20), ((10, 10, 0, 0, 0), 20), ((0, 0, 10, 20, 0), 99),
                 ((30, 0, 0, 0, 40), 7), ((40, 0, 0, 0, 30), 7), ((0, 0, 7, 7, 0), 1), ((10, 20, 30, 0, 0), 20),
                 ((0, 5, 5, 5, 0), 2), ((10, 20, 30, 40, 0), 33), ((10, 10, 10, 10, 10), 20), ((1, 2, 3, 4, 5), 255),
                 ((50, 0, 0, 0, 0), 20), ((49, 0, 0, 0, 0), 20), ((60, 60, 0, 0, 0), 20), ((60, 10, 10, 0, 0), 3),
                 ((10, 60, 10, 10, 10), 3), ((0, 0, 0, 0, 99), 0)]:
        k = kind(f)
        r, c = ran(nds, f, v, free * SLOTS)
        flavours = NONE_FLAVOURS if k == NONE else f
        want = bytes([k, *flavours, v, 0])
        check(f"649 {f} {v}: kind {k}", r == k and c[:SLOT] == want and c[SLOT:] == free * (SLOTS - 1), (r, c[:16].hex()))
    case = taken * 2 + free + taken + free * (SLOTS - 4)
    r, c = ran(nds, (0, 10, 0, 0, 0), 4, case)
    check("649 into the first free slot, 2", r == 6 and c[2 * SLOT:3 * SLOT] == bytes([6, 0, 10, 0, 0, 0, 4, 0])
          and c[3 * SLOT:] == case[3 * SLOT:], (r, c[:40].hex()))
    r, c = ran(nds, (10, 0, 0, 0, 0), 20, taken * SLOTS)
    check("649 with the case full: 0xFFFF, unchanged", r == FULL and c == taken * SLOTS, r)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
