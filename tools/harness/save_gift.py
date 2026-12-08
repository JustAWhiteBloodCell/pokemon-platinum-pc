"""A given Pokémon's party entry (saves.md, A given Pokémon's entry): as script_gift.py does, from the house state the
test-bed script after 73 is rewritten to `150 species level item 0x800C`, the field generator (FIELD) pinned to a
seed as the 73 starts. Ten frames on, party entry 0 is decrypted and checked against the rule: personality = draw 1
| draw 2 << 16, IVs = (draw 3 & 0x7FFF) | (draw 4 & 0x7FFF) << 15 (the draws are the generator's high halves), the
ability by the personality's bit 0, the player's trainer id, ball 4, terrain 24, met level, the met place of the
zone (1 for zone 412), the species' caught and seen bits set. With the party's count set to 6 first, the generator
steps the same four times and the Pokédex is not changed.
Cases, each in its own process (one Nds a process): Turtwig 387 at 5, Meowth 52 at 10 (even personality: its first
ability, 53) and at 30 (odd: its second, 101), 387 with a full party, and 387 at 5 given holding a Potion (item 17):
the entry's held item (A + 2) is the item, 0 in the others, and the rest is as without it. About 2 minutes.
usage: run.sh save_gift.py ROM
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
import script_gift as sg  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = bt.PARTY - 0xA0   # saves.md: the party is block 0 + 0xA0
CAUGHT, SEEN, TRAINER_ID = BLOCK0 + 0x132C, BLOCK0 + 0x136C, BLOCK0 + 0x78
POTION = 17
CASES = {"turtwig": (0x12345678, 387, 5, False, 65, 0), "even": (0xCAFEF00D, 52, 10, False, 53, 0),
         "odd": (0x0BADBEEF, 52, 30, False, 101, 0), "full": (0x12345678, 387, 5, True, 0, 0),
         "held": (0x12345678, 387, 5, False, 65, POTION)}


def draws(seed: int) -> list[int]:
    out = []
    for _ in range(4):
        seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        out.append(seed >> 16)
    return out


def sections(n: Nds) -> tuple[int, dict]:
    e = n.read(bt.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    raw = struct.pack("<64H", *bt.crypt(list(struct.unpack_from("<64H", e, 8)), check))
    order = bt.ORDERS[(pid >> 13 & 31) % 24]
    return pid, {c: raw[32 * order.index(c):32 * order.index(c) + 32] for c in "ABCD"}


def dex(n: Nds, base: int, species: int) -> bool:
    return bool(n.read(base + (species - 1) // 8, 1)[0] >> (species - 1) % 8 & 1)


def case(rom: str, name: str) -> bool:
    seed, species, level, full, ability, item = CASES[name]
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    fresh = not dex(nds, CAUGHT, species) and not dex(nds, SEEN, species)

    def on73(addr, size):
        nds.w32(sg.FIELD, seed)
        if full:
            nds.w32(bt.PARTY - 4, 6)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(150, species, level, item, 0x800C, 76, 0x800C, 0, 2))

    at = sc.handler(nds, 73)
    nds.hook("exec", at, on73)
    nds.hold("a")
    for f in range(10):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", at, None)
    d = draws(seed)
    stepped = nds.u32(sg.FIELD) >> 16 == d[3]
    marked = dex(nds, CAUGHT, species) and dex(nds, SEEN, species)
    if full:
        ok = fresh and stepped and nds.u32(bt.PARTY - 4) == 6 and not marked
        print(f"{'ok  ' if ok else 'FAIL'} {name}: stepped {stepped}, count {nds.u32(bt.PARTY - 4)}, dex {marked}")
        return ok
    pid, s = sections(nds)
    a, b, dd = s["A"], s["B"], s["D"]
    got = {"pid": pid, "ivs": struct.unpack_from("<I", b, 0x10)[0], "species": struct.unpack_from("<H", a)[0],
           "item": struct.unpack_from("<H", a, 2)[0], "trainer": struct.unpack_from("<I", a, 4)[0],
           "ability": a[0x0D], "ball": dd[0x1B],
           "met": struct.unpack_from("<H", dd, 0x18)[0], "level": dd[0x1C] & 0x7F, "terrain": dd[0x1D]}
    want = {"pid": d[0] | d[1] << 16, "ivs": (d[2] & 0x7FFF) | (d[3] & 0x7FFF) << 15, "species": species,
            "item": item, "trainer": nds.u32(TRAINER_ID), "ability": ability, "ball": 4, "met": 1, "level": level,
            "terrain": 24}
    ok = fresh and stepped and marked and got == want
    print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" want {want}, stepped {stepped}, dex {marked}"))
    return ok


def main() -> int:
    if len(sys.argv) == 3:
        return 0 if case(sys.argv[1], sys.argv[2]) else 1
    failed = 0
    for name in CASES:
        failed += subprocess.run([sys.executable, "-I", __file__, sys.argv[1], name]).returncode != 0
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
