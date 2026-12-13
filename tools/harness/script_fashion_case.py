"""Commands 466, 467 and 470 on the Fashion Case (script-commands/400-499.md, Commands 466, 467 and 470), from the
house state of script_commands.py: as the test-bed script's 73 starts, the case in RAM (block 0 + 0x4E38: 4-bit counts
of accessories 0-60, eight to a u32, then from + 0x20 a bit for each accessory 61-99, then from + 0x28 a byte for each
backdrop, 0x12 when not owned) is written, and the script after 73 is rewritten to the command and a cry of 0x4000.
Checked, each from a fresh load:
- 467 a b: 1 when a's count + b is at most 9 for a below 61, and when a's bit + b is at most 1 for 61-99; else 0;
- 466 a n for a of 61-99 sets bit a - 61 (n 1 and 2), and with n 0 leaves it clear;
- 470 i: 1 when backdrop i's byte is not 0x12, else 0.
The explainer named the routines. About 1 min. usage: run.sh script_fashion_case.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FASHION = 0x0227E1B0 + 0x4E38
OWNED_AT, BACKDROPS_AT, COUNTED, NOT_OWNED = 0x20, 0x28, 61, 0x12
ROOM, GIVE, BACKDROP, CRY, ANSWER = 467, 466, 470, 76, 0x4000


def ran(nds: Nds, run: bytes, case: bytes):
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, done = {}, []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(FASHION, case)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, ANSWER, 0, 2))

    def cried(addr, size):
        got.setdefault("v", nds.u16(sc.BLOCK))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        if "v" in got:
            break
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got.get("v")


def case(have: dict, backdrops=None) -> bytes:
    counts, bits = [0] * 8, 0
    for i, c in have.items():
        if i < COUNTED:
            counts[i // 8] |= c << 4 * (i % 8)
        elif c:
            bits |= 1 << (i - COUNTED)
    return struct.pack("<8IQ", *counts, bits) + bytes(backdrops or [NOT_OWNED] * 18)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    for a, have, b in [(0, 0, 0), (0, 0, 1), (0, 5, 4), (0, 5, 5), (0, 9, 0), (0, 9, 1), (0, 8, 1), (3, 2, 7),
                       (3, 2, 8), (60, 9, 1), (70, 0, 1), (70, 1, 1), (70, 1, 0), (61, 0, 2), (99, 1, 0)]:
        cap = 9 if a < COUNTED else 1
        v = ran(nds, words(ROOM, a, b, ANSWER), case({a: have}))
        check(f"467 {a} {b} with {have}", v == int(have + b <= cap), v)
    for a, n in [(70, 1), (70, 2), (99, 1), (61, 1), (70, 0)]:
        v = ran(nds, words(GIVE, a, n, ROOM, a, 0, ANSWER), case({}))
        bits = struct.unpack("<Q", nds.read(FASHION + OWNED_AT, 8))[0]
        want = (1 << (a - COUNTED)) if n else 0
        check(f"466 {a} {n}: bit {a - COUNTED} {'set' if n else 'clear'}", bits == want, bits)
    backdrops = [NOT_OWNED] * 18
    backdrops[3], backdrops[17] = 0, 1
    for i in (0, 3, 17):
        v = ran(nds, words(BACKDROP, i, ANSWER), case({}, backdrops))
        check(f"470 {i}", v == int(backdrops[i] != NOT_OWNED), v)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
