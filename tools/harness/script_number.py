"""Command 213, a number in a message buffer (game-scripts.md, Command 213), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `40 0x800C v`, `213 1 0x800C`
(or `213 2 5`), a cry and 2. The routine that puts a string in a message buffer (PUT, as script_othername.py) is
watched: r1 is the buffer, r2 the string. Checked, each from a fresh load: 0, 7, 123 and 65535 in 0x800C put their
decimal digits, codes 0x121 + digit with no leading zeros, in buffer 1; `213 2 5` puts 5 in buffer 2; each in the
script's frame, the cry in the same frame.
About 30 s. usage: run.sh script_number.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PUT = 0x0200B448


def ran(nds: Nds, patch: bytes) -> list:
    """Each PUT (frame, buffer, codes) and the cry's frame."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def put(addr, size):
        s = nds.register("r2")
        n = nds.u16(s + 2)
        got.append((frame[0], nds.register("r1"), list(struct.unpack(f"<{n}H", nds.read(s + 8, 2 * n)))))

    hooks = {sc.handler(nds, 73): on73, PUT: put, sc.CRY: lambda a, n: got.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(10):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def digits(v: int) -> list[int]:
    return [0x121 + int(c) for c in str(v)]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    cases = [(f"0x800C at {v}", words(40, 0x800C, v) + words(213)[:2] + bytes([1]) + words(0x800C), 1, v)
             for v in (0, 7, 123, 65535)]
    cases.append(("213 2 5", words(213)[:2] + bytes([2]) + words(5), 2, 5))
    for name, patch, buffer, v in cases:
        got = ran(nds, patch)
        cry = next((g[1] for g in got if g[0] == "cry"), None)
        ok = got[:1] == [(cry, buffer, digits(v))]
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
