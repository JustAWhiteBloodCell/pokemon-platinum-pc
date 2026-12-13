"""Command 767 (script-commands/700-799.md, Command 767), from the house state of script_commands.py, as
script_party_dex.py runs a case: the script after the test-bed script's 73 is rewritten to `150 S 5 0 0x800C` (a gift
of species S at level 5, or `151 387 11` for an egg), `767 0 0x4050`, a cry and 2. As 767 starts, party member 0's
IV word (section B + 0x10: HP, Attack, Defense, Speed, Sp. Atk, Sp. Def, 5 bits each) is set
(script_ribbons.setbytes), except for the egg. Checked, each from a fresh load, for Turtwig (387) unless named:
- the variable gets the Hidden Power type from the IVs' low bits t = HP + 2 Atk + 4 Def + 8 Spe + 16 SpA + 32 SpD:
  t 15 / 63 + 1, and 1 more from 9 on: all 31 give 17, all 30 give 1, HP alone odd 1, Attack and Defense 2, Speed
  and Sp. Def (t 40) 11, Sp. Atk alone (t 16) 4;
- species 10, 11, 13, 14, 129, 132, 202, 235, 265, 266, 268, 360, 374, 401, 412 and 415 give 0xFFFF, and 9, 12,
  25 and 201 their type; an egg given by 151 gives a type (1-17), so eggs are not
  refused;
- in the same frame.
The explainer named the routine and the species. About 2 min. usage: run.sh script_hidden_power.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_party_dex as pd  # noqa: E402
import script_ribbons as sr  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

OUT = 0x4050
EXCLUDED = (10, 11, 13, 14, 129, 132, 202, 235, 265, 266, 268, 360, 374, 401, 412, 415)
STATS = ("hp", "atk", "def", "spe", "spa", "spd")


def ivs(odd=(), base=30) -> int:
    word = 0
    for i, stat in enumerate(STATS):
        word |= (base | (1 if stat in odd else 0)) << (5 * i)
    return word


def ran(nds: Nds, word: int | None, species: int = 387, egg: bool = False) -> dict:
    def at767(n: Nds) -> None:
        if word is not None:
            sr.setbytes(n, 0, [("B", 0x10 + k, word >> (8 * k) & 0xFF) for k in range(4)])

    gift = words(151, species, 11) if egg else words(150, species, 5, 0, 0x800C)
    log = pd.ran(nds, gift + words(767) + bytes([0, 0]) + words(OUT, 76, 25, 0, 2), 767, at_command=at767, frames=20)
    start = next((e[1] for e in log if e[0] == 767), None)
    cry = next((e[1] for e in log if e[0] == "cry"), None)
    return {"value": nds.u16(sc.BLOCK + 2 * (OUT - 0x4000)), "frames": cry - start if None not in (cry, start) else None}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for name, word, want in (("all 31", ivs(STATS, 30), 17), ("all 30", ivs(), 1), ("HP odd", ivs(["hp"]), 1),
                             ("Atk, Def odd", ivs(["atk", "def"]), 2), ("Spe, SpD odd", ivs(["spe", "spd"]), 11),
                             ("SpA odd", ivs(["spa"]), 4)):
        g = ran(nds, word)
        check(f"767, {name}", (g["value"], g["frames"]), (want, 0))
    for species in EXCLUDED + (9, 12, 25, 201):
        want = 0xFFFF if species in EXCLUDED else 17
        check(f"767, species {species}", ran(nds, ivs(STATS), species)["value"], want)
    value = ran(nds, None, egg=True)["value"]
    check("767, an egg (151): a type", 1 <= value <= 17, True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
