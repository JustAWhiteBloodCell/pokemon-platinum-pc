"""The Battle Factory's save (frontier-factory.md, The save): 103 21, 22 and 10 in the scene started as in
frontier_factory_cases.py, after 93 0, 99 (rentals 5, 0, 2) and 102, with the rule, the battle, the streak and the
trades written into the work block W before each. Section 23 is read before and after each, and checked against the
engine's layout:
- the records 10 + 4 (2 mode + level) onward: the best streak, the last, the best trades, the last; 21 and 22 keep
  the best (a lower streak leaves it), 10 only the last;
- the challenge record at + 0x8E0, which W + 0x4F4 points at: 0x10 | mode << 1 | level, the battle, the 14
  trainers from + 4, the player's set ids from + 0x20 (the rentals taken) and the foe's from + 0x3C;
- 22: the battle 0, and bit mode + 4 level of + 0x1618 set.
About 2 min. usage: run.sh frontier_factory_save.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_factory_cases as fc  # noqa: E402
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14  # the save's pointer, its blocks from + 0x14 and its table of sections (box_deposit.py)
FRONTIER = 23
WORK_AT = 0x02233BAC  # a Factory routine whose r0 is the work block W
TAKE, FOE_PARTY = 99, 102
CHALLENGE, WON_BITS, RECORD_POINTER = 0x8E0, 0x1618, 0x4F4
RENTAL_SETS, FOE_SETS = 0x254, 0x3D2  # the set ids in W
TAKEN = (5, 0, 2)
# Before each case: (case, streak, trades, battle); the streaks fall so a best that is a maximum shows.
CASES = [(21, 0x200, 0x80, 3), (22, 0x1F0, 0x7F, 3), (10, 0x1E0, 0x7E, 2), (21, 0x1D0, 0x7D, 4)]


def section(nds: Nds, n: int) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)


def u16(b: bytes, at: int) -> int:
    return struct.unpack_from("<H", b, at)[0]


def run(nds: Nds, at: dict, mode: int, level: int) -> list[tuple[bool, str]]:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "done": False, "seen": [], "w": None}

    def snap():
        return nds.read(section(nds, FRONTIER), 0x1630)

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v in (0x40B8, 0x40B9, 0x4003):
            nds.w16(sc.variable(v), 0)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(504, fc.SCENE) + bytes([fc.FACTORY]) + words(fc.END))

    def on103(addr, size):
        ctx = nds.register("r0")
        if not got["done"]:
            got["done"] = True
            pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                      if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == fc.CASE)
            prog = words(fc.CASE) + bytes([19, 0, 0]) + words(0x8007, 93, 0, TAKE, FOE_PARTY)
            for case, *_ in CASES:
                prog += words(fc.CASE) + bytes([case, 0, 0]) + words(0x8007)
            nds.write(pc - 2, prog + words(fc.END))
            return
        k = len(got["seen"])  # the injected 103 19 ran in the first call, so each call here is one of CASES
        if k < len(CASES):
            _, streak, trades, battle = CASES[k]
            w = got["w"]
            nds.write(w + 4, bytes([mode, level, battle]))
            nds.write(w + 8, struct.pack("<H", trades))
            nds.write(w + 0xC, struct.pack("<H", streak))
        got["seen"].append(snap())

    def on_work(addr, size):
        if got["w"] is None:
            got["w"] = nds.register("r0")

    def on_take(addr, size):
        nds.write(got["w"] + 0x4DC, struct.pack("<3H", *TAKEN))

    def on_end(addr, size):
        if got["done"] and "end" not in got:
            got["end"] = snap()

    hooks = {sc.handler(nds, 73): on73, at[fc.CASE]: on103, WORK_AT: on_work, at[TAKE]: on_take, at[fc.END]: on_end}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        if f == 4:
            nds.hold()
        nds.run(1)
        if "end" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    if "end" not in got or len(got["seen"]) != len(CASES):
        return [(False, f"mode {mode}, level {level}: the cases did not all run ({len(got['seen'])}, {'end' in got})")]
    w = got["w"]
    after = got["seen"][1:] + [got["end"]]
    befores = got["seen"]
    best = 10 + 4 * (2 * mode + level)
    checks = []
    rule = f"mode {mode}, level {level}"
    checks.append((nds.u32(w + RECORD_POINTER) == section(nds, FRONTIER) + CHALLENGE,
                   f"{rule}: W + 0x4F4 is section 23 + 0x8E0"))
    for (case, streak, trades, battle), b0, b1 in zip(CASES, befores, after):
        ids = [u16(b1, 2 * (best + k)) for k in range(4)]
        olds = [u16(b0, 2 * (best + k)) for k in range(4)]
        if case == 10:
            want = [olds[0], streak, olds[2], trades]
        else:
            want = [max(olds[0], streak), streak, max(olds[2], trades), trades]
        checks.append((ids == want, f"{rule}, 103 {case}: records {best}-{best + 3} {[hex(v) for v in ids]}"))
        r = b1[CHALLENGE:CHALLENGE + 0x58]
        won = case == 22
        want_head = [0x10 | mode << 1 | level, 0 if won else battle]
        checks.append((list(r[:2]) == want_head, f"{rule}, 103 {case}: the record's rule and battle {r[:2].hex()}"))
        bit = 1 << (mode + 4 * level)
        if won:
            checks.append((b1[WON_BITS] & bit != 0, f"{rule}, 103 22: + 0x1618 is {b1[WON_BITS]:#x}"))
    r = got["end"][CHALLENGE:CHALLENGE + 0x58]
    trainers = [nds.u16(w + 0x18 + 2 * k) for k in range(14)]
    checks.append(([u16(r, 4 + 2 * k) for k in range(14)] == trainers, f"{rule}: the 14 trainers from + 4"))
    party = [nds.u16(w + RENTAL_SETS + 2 * t) for t in TAKEN]
    foes = [nds.u16(w + FOE_SETS + 2 * k) for k in range(3)]
    checks.append(([u16(r, 0x20 + 2 * k) for k in range(3)] == party, f"{rule}: the player's set ids {party}"))
    checks.append(([u16(r, 0x3C + 2 * k) for k in range(3)] == foes, f"{rule}: the foe's set ids {foes}"))
    return checks


def main() -> int:
    at = {k: a for a, k in ff.handlers(Path(sys.argv[1]).read_bytes()).items()}
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for mode, level in ((0, 0), (1, 1)):
        for ok, what in run(nds, at, mode, level):
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} {what}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
