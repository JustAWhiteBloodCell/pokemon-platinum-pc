"""Which area lists the Pokédex's area page loads (pokedex.md, The area data). From `grass-jit.dst` with the Pokédex
given (section byte + 0x31A), X, A, A opens Turtwig's entry page and a touch on (69, 22) its area page. The explainer
named the loader (overlay 21 0x021D57B4): r0 a record {list, count}, r1 the species, r2 the group. Checked, each from a
fresh load:
- with the national flag (+0x31B) clear, the page loads groups 1, 6, 3 and 8 for species 387; set, groups 1, 6, 4
  and 9;
- with r1 changed to 396 as each load starts, each record holds the words of zukan_enc_platinum.narc member
  4 + 495 x group + 396, and their count with the closing 0.
About 30 s. usage: run.sh dex_area.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from nds import ROOT, Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

DEX = 0x0227F4D8
LOAD = 0x021D57B4
AREAS = "application/zukanlist/zkn_data/zukan_enc_platinum.narc"


def loads(nds: Nds, national: int, species: int | None = None) -> list[tuple]:
    """The page's loads: (species, group, the record's words) each."""
    nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
    nds.run(2)
    nds.write(DEX + 0x31A, b"\x01")
    nds.write(DEX + 0x31B, bytes([national]))
    log = []

    def start(addr, size):
        if species is not None:
            nds.set_register("r1", species)
        record, s, group = (nds.register(f"r{i}") for i in range(3))
        back = nds.register("r14") & ~1

        def done(a, n):
            nds.hook("exec", back, None)
            at, count = nds.u32(record), nds.u32(record + 4)
            words = list(struct.unpack(f"<{min(count, 64)}I", nds.read(at, 4 * min(count, 64))))
            log.append((s, group, words))

        nds.hook("exec", back, done)

    nds.hook("exec", LOAD, start)
    nds.press("x", frames=4, release=40)
    nds.press("a", frames=4, release=200)
    nds.press("a", frames=4, release=200)
    nds.touch(69, 22)
    nds.run(4)
    nds.touch(None)
    nds.run(200)
    nds.hook("exec", LOAD, None)
    return log


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    areas = Narc(rom.file({p: i for i, p in rom.names.items()}[AREAS]))
    nds = Nds(sys.argv[1], jit=False)
    results = []

    def check(name, got, want):
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)

    def member(group, species):
        b = areas.member(4 + 495 * group + species)
        return list(struct.unpack(f"<{len(b) // 4}I", b))

    check("groups, national flag clear", [(s, g) for s, g, _ in loads(nds, 0)], [(387, 1), (387, 6), (387, 3), (387, 8)])
    check("groups, national flag set", [(s, g) for s, g, _ in loads(nds, 1)], [(387, 1), (387, 6), (387, 4), (387, 9)])
    got = loads(nds, 0, 396)
    check("Starly's lists are the members", [w for _, _, w in got], [member(g, 396) for _, g, _ in got])
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
