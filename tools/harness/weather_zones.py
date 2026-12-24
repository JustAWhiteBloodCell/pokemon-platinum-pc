"""The weather a zone gets with flags 0x97A (Flash) and 0x97B (Defog), docs/re/field-weather.md.

From the test-bed script: 464 and 465 set or clear the flags, then warps (190) one after the other. Printed for each
case: each zone's weather word on arrival, and the two flags after it.

usage: weather_zones.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WARP, END, LIT, CLEARED = 190, 2, 464, 465
FLAGS, WATCHED = sc.BLOCK + 0x240, (0x97A, 0x97B)
WORD = 0x0227F496
DARK, FOG, ROUTE, FOG_ROOM = 284, 219, 342, 359  # map kinds 3, 3, 2 and 4 (the header's u16 at 0x16, low 7 bits)
TILE = (8, 8)
WAIT = 700

# (the flag commands with mode 1, the zones warped to; per zone the word and the flags set after it)
CASES = [
    ((), (DARK, FOG), ((16, []), (14, []))),
    ((LIT,), (DARK, FOG, DARK), ((0, [LIT]), (14, [LIT]), (0, [LIT]))),
    ((LIT,), (ROUTE, DARK), ((0, []), (16, []))),
    ((CLEARED,), (FOG, DARK, FOG), ((0, [CLEARED]), (16, [CLEARED]), (0, [CLEARED]))),
    ((CLEARED,), (FOG_ROOM,), ((14, []),)),
    ((LIT, CLEARED), (ROUTE, FOG), ((0, []), (14, []))),
]


def flags(nds: Nds) -> list[int]:
    return [c for c, n in zip((LIT, CLEARED), WATCHED) if nds.read(FLAGS + n // 8, 1)[0] >> n % 8 & 1]


def ran(nds: Nds, given: tuple, zones: tuple) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    script = b"".join(words(c) + b"\1" for c in given)
    script += b"".join(words(WARP, z, 0, *TILE, 0) for z in zones) + words(END)
    done, seen = [], []

    def on73(addr, n):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, WARP): lambda a, n: seen.append((nds.u16(WORD), flags(nds)))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(WAIT)
    for a in hooks:
        nds.hook("exec", a, None)
    return (*seen[1:], (nds.u16(WORD), flags(nds)))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for given, zones, want in CASES:
        got = ran(nds, given, zones)
        failed += got != want
        print("ok  " if got == want else "FAIL", given, zones, got, flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
