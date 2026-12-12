"""Commands 289 and 291, the Pokédex counts and rating (script-commands/200-299.md, Commands 289 and 291), from the
house state of script_commands.py, as script_party_dex.py runs a command: as 73 starts, the Pokédex's caught and seen
bits (the Pokédex, 0x0227F4D8, + 0x04 and + 0x44), the player's gender and flag 0x9BA are set for the case, and the
test-bed script after 73 is rewritten to the command and a cry of its variable plus 1. The regional species are those
with a number in pl_pokezukan.narc member 0. Checked, each from a fresh load:
- 289 counts species 1-493 with both bits set: none 0, 1-493 caught 493, caught bits without seen bits 0;
- 291 mode 0 rates the regional seen count: 15 gives 6, 16 gives 7, 209 gives 17, 210 gives 5, or 4 with flag 0x9BA;
- 291 mode 1 rates the caught count without species 151, 249-251, 385, 386 and 489-493: 39 gives 22, 40 gives 23,
  410 gives 34 for the boy and 35 for the girl, all 493 caught (482 counted) give 41 for the boy and 42 for the girl,
  and the 11 alone give 22.
About 2 min. usage: run.sh script_dex_rating.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
import script_party_dex as pd  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

DEX = 0x0227F4D8
CAUGHT, SEEN = DEX + 0x04, DEX + 0x44
COUNT, RATING = 289, 291
SPECIES = 493
UNCOUNTED = [151, 249, 250, 251, 385, 386, 489, 490, 491, 492, 493]
BRIDGE_FLAG = 0x9BA
BOY, GIRL = 0, 1


def bits(species) -> bytes:
    out = bytearray(0x40)
    for s in species:
        out[(s - 1) // 8] |= 1 << (s - 1) % 8
    return bytes(out)


frames: list = []


def answer(nds: Nds, patch: bytes, command: int, caught=(), seen=(), gender=BOY, flag=False) -> int | None:
    def at73(n: Nds) -> None:
        n.write(CAUGHT, bits(caught))
        n.write(SEEN, bits(seen))
        n.write(sc.GENDER, bytes([gender]))
        at, bit = sc.flag(BRIDGE_FLAG)
        n.write(at, bytes([(n.u8(at) & ~bit) | (bit if flag else 0)]))

    log = pd.ran(nds, patch + pd.to_cry(0x8004), command, at73=at73, frames=60)
    cries = [e for e in log if e[0] == "cry"]
    start = next((e[1] for e in log if e[0] == command), None)
    frames.append(cries[0][1] - start if cries and start is not None else None)
    return cries[0][2] - 1 if cries else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    rom = Rom(Path(sys.argv[1]).read_bytes())
    ids = {path: i for i, path in rom.names.items()}
    member = Narc(rom.file(ids["poketool/pl_pokezukan.narc"])).member(0)
    numbers = struct.unpack(f"<{len(member) // 2}H", member)
    regional = [s for s in range(1, SPECIES + 1) if s < len(numbers) and numbers[s] != 0]
    counted = [s for s in range(1, SPECIES + 1) if s not in UNCOUNTED]
    everyone = list(range(1, SPECIES + 1))
    failed = 0

    def check(name, got, want):
        nonlocal failed
        failed += got != want
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)

    count = words(COUNT, 0x8004)
    check("289, none", answer(nds, count, COUNT), 0)
    check("289, all caught", answer(nds, count, COUNT, everyone, everyone), SPECIES)
    check("289, caught bits only", answer(nds, count, COUNT, everyone, ()), 0)
    regional_rating = words(RATING) + bytes([0]) + words(0x8004)
    for k, want, flag in ((15, 6, False), (16, 7, False), (209, 17, False), (210, 5, False), (210, 4, True)):
        check(f"291 0, {k} regional seen{', flag 0x9BA' if flag else ''}",
              answer(nds, regional_rating, RATING, (), regional[:k], flag=flag), want)
    national = words(RATING) + bytes([1]) + words(0x8004)
    for k, gender, want in ((39, BOY, 22), (40, BOY, 23), (410, BOY, 34), (410, GIRL, 35)):
        check(f"291 1, {k} caught, gender {gender}", answer(nds, national, RATING, counted[:k], counted[:k], gender), want)
    for gender, want in ((BOY, 41), (GIRL, 42)):
        check(f"291 1, all caught, gender {gender}", answer(nds, national, RATING, everyone, everyone, gender), want)
    check("291 1, the 11 uncounted alone", answer(nds, national, RATING, UNCOUNTED, UNCOUNTED), 22)
    print("regional species", len(regional), "frames", frames)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
