"""Which text banks the Pokédex's entry page reads (pokedex.md, The text). From `grass-jit.dst` with the Pokédex
given (section byte + 0x31A), X, A, then A on Turtwig (387) opens its entry page. The explainer named the routines:
0x0200B144 opens a bank of pl_msg (r2 the bank), 0x0200B1B8 fills a string from an open bank (r0 the handle, its +6
the bank; r1 the message), and overlay 21 0x021D56BC picks the entry's bank from a language code (r1). Checked, each
from a fresh load, by the banks filled while the page opens:
- as it is: message 387 of 711 (category), 710 (height), 708 (weight) and 706 (entry);
- with the language code changed to 1, 3, 5, 4 and 7 as 0x021D56BC starts: the entry from 705, 701, 702, 703, 704;
- with Giratina (487) seen and its form byte (+0x321) 0xFF, then 0xFC: height and weight from 709 and 707, then 710
  and 708.
About 1 min. usage: run.sh dex_entry.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

DEX = 0x0227F4D8
OPEN, FILL, ENTRY = 0x0200B144, 0x0200B1B8, 0x021D56BC
GENERAL = 697  # the Pokédex's own lines


def filled(nds: Nds, language: int | None = None, setup=lambda: None) -> list[tuple[int, int]]:
    """The banks and messages filled while Turtwig's entry page opens, the Pokédex's own lines left out."""
    nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
    nds.run(2)
    nds.write(DEX + 0x31A, b"\x01")
    setup()
    log = []

    def entry(addr, size):
        if language is not None:
            nds.set_register("r1", language)

    nds.press("x", frames=4, release=40)
    nds.press("a", frames=4, release=200)
    nds.hook("exec", FILL, lambda a, n: log.append((nds.u16(nds.register("r0") + 6), nds.register("r1"))))
    nds.hook("exec", ENTRY, entry)
    nds.press("a", frames=4, release=200)
    nds.hook("exec", FILL, None)
    nds.hook("exec", ENTRY, None)
    return [f for f in log if f[0] != GENERAL]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    results = []

    def check(name, got, want):
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)

    check("Turtwig's page", filled(nds), [(711, 387), (710, 387), (708, 387), (706, 387)])
    for code, bank in ((1, 705), (3, 701), (5, 702), (4, 703), (7, 704)):
        check(f"language {code}", filled(nds, code)[-1], (bank, 387))

    def giratina(form: int):
        def setup():
            a = DEX + 0x44 + (487 - 1) // 8
            nds.write(a, bytes([nds.u8(a) | 1 << (487 - 1) % 8]))
            nds.write(DEX + 0x321, bytes([form]))
        return setup

    check("Giratina first seen in form 1", filled(nds, setup=giratina(0xFF))[1:3], [(709, 387), (707, 387)])
    check("Giratina first seen in form 0", filled(nds, setup=giratina(0xFC))[1:3], [(710, 387), (708, 387)])
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
