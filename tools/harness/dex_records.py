"""The save's Pokédex records beyond the bits, and the unlocks (pokedex.md, The save). From the house state of
script_commands.py, the test-bed script after its 73 is rewritten, and block 0 (0x0227E1B0) is compared before and
after; the Pokédex section is block 0 + 0x1328. A cry of a variable (76) shows its value. Command 150 gives Pokémon
(script-commands/100-199.md, Command 150): with the field generator pinned as 73 starts, the personality values are known
before the run (saves.md, A given Pokémon's entry), and `predicted` gives the records the doc's rule makes of them.
Checked, each from a fresh load:
- 343 before and after 344, and 557 with mode 2 before and after mode 1: the cries give 0, 1, 0, 1; block 0 changes
  at +0x1642 (+0x31A) and +0x1643 (+0x31B) from 0 to 1, bit 1 of +0x85 (section 1's +0x1D), and the play time only;
- gifts of Shinx twice (each gender first), Unown three times (personalities that differ in every byte's low two bits;
  each gift's form is 0, and letter 0 is kept once), Spinda twice, Magnemite, Burmy, Shellos and Rotom: the section's bytes
  are those predicted, and nothing else in it changes.
About 1 min. usage: run.sh dex_records.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import LCG_ADD, LCG_MUL, MASK32, ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0, SIZE = 0x0227E1B0, 0xCF2C
DEX, DEX_SIZE = 0x1328, 0x324  # in block 0
FIELD = 0x021BFB14  # the field generator
PLAY_TIME = range(0x8A, 0x8E)
PERSONAL = "poketool/personal/pl_personal.narc"
SHINX, UNOWN, SPINDA, MAGNEMITE, BURMY, SHELLOS, ROTOM = 403, 201, 327, 81, 412, 422, 479


def pids(seed: int, n: int) -> list[int]:
    """The personality values of n gifts in a row from `seed`: four draws each, the first two the value's halves."""
    out, x = [], seed
    for _ in range(n):
        d = []
        for _ in range(4):
            x = (x * LCG_MUL + LCG_ADD) & MASK32
            d.append(x >> 16)
        out.append(d[0] | d[1] << 16)
    return out


class Model:
    def __init__(self, rom: Rom):
        ids = {p: i for i, p in rom.names.items()}
        personal = Narc(rom.file(ids[PERSONAL]))
        self.ratio = {s: personal.member(s)[0x10] for s in range(1, 494)}

    def gender(self, species: int, pid: int) -> int:
        r = self.ratio[species]
        return 0 if r in (0, 255) else 1 if r == 254 else int((pid & 0xFF) < r)

    def predicted(self, before: bytes, gifts: list[tuple[int, int]]) -> bytes:
        """The section after the gifts (species, personality, form 0 each), by the doc's rule."""
        d = bytearray(before)

        def bit(off, s, on=True):
            i, m = off + (s - 1) // 8, 1 << (s - 1) % 8
            d[i] = d[i] | m if on else d[i] & ~m

        def has(off, s):
            return d[off + (s - 1) // 8] >> (s - 1) % 8 & 1

        for s, pid in gifts:
            g = self.gender(s, pid)
            if not has(0x44, s):
                bit(0x84, s, g)
                bit(0xC4, s, g)
                if s == SPINDA:
                    d[0x104:0x108] = struct.pack("<I", pid)
            elif g != (has(0x84, s)):
                bit(0xC4, s, g)
            if s == UNOWN:
                letters = d[0x10C:0x128]
                if 0 not in letters:  # a given Unown is letter 0, whatever its personality
                    d[0x10C + letters.index(0xFF)] = 0
            elif s == SHELLOS and d[0x108] == 0xFF:
                d[0x108] = 0xFC
            elif s == BURMY and d[0x10A] == 0xFF:
                d[0x10A] = 0xFC
            elif s == ROTOM and d[0x31C:0x320] == b"\xff" * 4:
                d[0x31C:0x320] = struct.pack("<I", 0xFFFFFFF8)
            d[0x128 + s] |= 2  # English
            bit(0x04, s)
            bit(0x44, s)
        return bytes(d)


def run(nds: Nds, patch: bytes, seed: int = 0, frames: int = 300) -> tuple[list[int], bytes, bytes]:
    """The cries, and block 0 as 73 starts and after."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    log, snap = [], {}

    def on73(addr, size):
        snap["before"] = nds.read(BLOCK0, SIZE)
        nds.w32(FIELD, seed)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: log.append(nds.register("r0"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return log, snap["before"], nds.read(BLOCK0, SIZE)


def seed_for(want, n: int) -> int:
    return next(s for s in range(1, 1 << 16) if want(pids(s, n)))


def main() -> int:
    model = Model(Rom(Path(sys.argv[1]).read_bytes()))
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    results = []

    def check(name, got, want):
        results.append(got == want)
        if isinstance(got, bytes) and got != want:
            got = {hex(i): (a, b) for i, (a, b) in enumerate(zip(got, want)) if a != b}
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {'as predicted' if got == want else got}", flush=True)

    cry = lambda v: words(76, v, 0)  # noqa: E731
    mode = lambda m, v: struct.pack("<HBH", 557, m, v)  # noqa: E731
    patch = (words(343, 0x8006) + cry(0x8006) + words(344) + words(343, 0x8006) + cry(0x8006) + mode(2, 0x8005)
             + cry(0x8005) + mode(1, 0x8004) + mode(2, 0x8005) + cry(0x8005) + words(2))
    log, before, after = run(nds, patch)
    changed = {i: (before[i], after[i]) for i in range(SIZE) if before[i] != after[i] and i not in PLAY_TIME}
    check("343 and 557 read the flags", log, [0, 1, 0, 1])
    check("344 and 557 write", changed, {0x85: (before[0x85], before[0x85] | 2), DEX + 0x31A: (0, 1), DEX + 0x31B: (0, 1)})

    def gifts(name, species: list[int], want=lambda p: True):
        seed = seed_for(want, len(species))
        patch = b"".join(words(150, s, 5, 0, 0x800C) for s in species) + words(2)
        _, before, after = run(nds, patch, seed)
        given = list(zip(species, pids(seed, len(species))))
        check(name, after[DEX:DEX + DEX_SIZE], model.predicted(before[DEX:DEX + DEX_SIZE], given))

    g = lambda p, i: model.gender(SHINX, p[i])  # noqa: E731
    gifts("Shinx, male then female", [SHINX, SHINX], lambda p: (g(p, 0), g(p, 1)) == (0, 1))
    gifts("Shinx, female then male", [SHINX, SHINX], lambda p: (g(p, 0), g(p, 1)) == (1, 0))
    gifts("Unown three times", [UNOWN] * 3, lambda p: len({x & 0x03030303 for x in p}) == 3)
    gifts("Spinda twice", [SPINDA, SPINDA])
    gifts("Magnemite, Burmy, Shellos, Rotom", [MAGNEMITE, BURMY, SHELLOS, ROTOM])
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
