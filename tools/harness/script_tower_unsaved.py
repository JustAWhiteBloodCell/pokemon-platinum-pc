"""Command 477 case 14 (script-commands/400-499.md, Command 477): a set left unsaved. From the house state of
script_commands.py, with no work block: as 73 starts, the challenge record (save section 23 + 0x8E0) gets mode M in
bits 2-4 of its first byte, the points record (+ 0x954) a day seed S, the mode's "streak runs" bit and counter, and
the mode's current-streak record (Frontier record 2 M + 1) a value; then `477 14 0 R`. Predicted (the explainer's
reading, tower-work-cases.txt): R = M; for M other than 5 the bit and counter are cleared and the current streak is
0; for M other than 4, 5 and 6 the day seed steps (S × 0x5D588B65 + 1) and the challenge record's generator
(+ 0x28) becomes it stepped (× 0x02E90EDD + 1). About 1 min. usage: run.sh script_tower_unsaved.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_tower_set as ts  # noqa: E402
import script_tower_work as tw  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

UNSAVED, OUT = 14, 0x4050
POINTS, CHALLENGE = 0x954, 0x8E0


def ran(nds: Nds, mode: int, seed: int, counter: int, current: int) -> dict:
    got = {}

    def on73(addr, size):
        if got:
            return
        s23 = tw.section(nds, 23)
        got["s23"] = s23
        nds.write(s23 + CHALLENGE, bytes([mode << 2]) + bytes(0x3B))
        rec = s23 + POINTS
        nds.write(rec + 4, struct.pack("<I", seed))
        slot = min(mode, 5)
        nds.write(rec + 8, struct.pack("<H", nds.u16(rec + 8) | 1 << (8 + mode)))
        nds.write(rec + 0xA + 2 * slot, struct.pack("<H", counter))
        if mode < 6:
            nds.write(s23 + 4 * mode + 2, struct.pack("<H", current))
        got["before"] = nds.read(rec, 0x18)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(tw.TOWER, UNSAVED, 0, OUT, 2))

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    at = sc.handler(nds, 73)
    nds.hook("exec", at, on73)
    nds.hold("a")
    for f in range(60):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", at, None)
    s23 = got["s23"]
    return {"r": nds.u16(sc.variable(OUT)), "points": nds.read(s23 + POINTS, 0x18),
            "before": got["before"], "current": nds.u16(s23 + 4 * mode + 2) if mode < 6 else None,
            "random": nds.u32(s23 + CHALLENGE + 0x28)}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    for mode, seed, counter, current in ((0, 0x12345678, 3, 25), (1, 0xCAFEBABE, 9, 70), (4, 0x11111111, 2, 5),
                                         (5, 0x22222222, 4, 9)):
        got = ran(nds, mode, seed, counter, current)
        before = bytearray(got["before"])
        want = bytearray(before)
        slot = min(mode, 5)
        random = 0
        if mode != 5:
            struct.pack_into("<H", want, 8, struct.unpack_from("<H", before, 8)[0] & ~(1 << (8 + mode)))
            struct.pack_into("<H", want, 0xA + 2 * slot, 0)
        if mode not in (4, 5, 6):
            kept = (seed * ts.DAY + 1) & ts.MASK
            struct.pack_into("<I", want, 4, kept)
            random = ts.step(kept)
        name = f"mode {mode}"
        check(f"{name}: R", got["r"], mode)
        check(f"{name}: the points record", got["points"].hex(), want.hex())
        check(f"{name}: the current streak", got["current"], current if mode == 5 else 0)
        check(f"{name}: the challenge record's generator", got["random"], random)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
