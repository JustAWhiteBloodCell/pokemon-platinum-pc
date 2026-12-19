"""Commands 750, 483 and 816 (script-commands/700-799.md, Command 750; 400-499.md, Command 483; 800-899.md,
Command 816), from the house state of script_commands.py, as script_hidden_power.py runs a case:
- 750 0 T S M after a gift by 150, with party member 0's IV word set as 750 starts: T gets the sum of the six IVs, M
  the highest, S its stat's message (122 HP, 123 Attack, 124 Defense, 127 Speed, 125 Sp. Atk, 126 Sp. Def). On a tie
  a later stat replaces the one kept when a field draw (rng.md, G1) is even: predicted from the generator's word as
  750 starts;
- 483 A B gives section 23's bytes + 0xBDF and + 0xBDE, written as 73 starts;
- 816 lets the script go on a frame later, with no link.
The explainer read the commands (tower-field-cmds.txt). About 2 min. usage: run.sh script_tower_judge.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_party_dex as pd  # noqa: E402
import script_ribbons as sr  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FIELD_RNG = 0x021BFB14
SAVE = 0x0227E1B0 - 0x14
T, S, M = 0x4050, 0x4051, 0x4052
MESSAGES = (122, 123, 124, 127, 125, 126)


def section(nds: Nds, n: int) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)


def word(values) -> int:
    return sum(v << (5 * i) for i, v in enumerate(values))


def predicted(values, seed: int) -> tuple[int, int, int]:
    at, top = 0, values[0]
    for i, v in enumerate(values[1:], 1):
        if v > top:
            at, top = i, v
        elif v == top:
            seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
            at = i if (seed >> 16) % 2 == 0 else at
    return sum(values), MESSAGES[at], top


def judged(nds: Nds, values) -> tuple[tuple, tuple]:
    seed = []

    def at750(n: Nds) -> None:
        sr.setbytes(n, 0, [("B", 0x10 + k, word(values) >> (8 * k) & 0xFF) for k in range(4)])
        seed.append(n.u32(FIELD_RNG))

    patch = words(150, 387, 5, 0, 0x800C, 750, 0, T, S, M, 2)
    pd.ran(nds, patch, 750, at_command=at750, frames=20)
    got = tuple(nds.u16(sc.BLOCK + 2 * (v - 0x4000)) for v in (T, S, M))
    return got, predicted(values, seed[0]) if seed else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for name, values in (("Speed highest", (1, 2, 3, 31, 4, 5)), ("HP highest", (30, 2, 3, 4, 5, 6)),
                         ("Sp. Def highest", (0, 0, 0, 0, 0, 9)), ("all 20 (ties)", (20,) * 6),
                         ("Attack and Sp. Atk tie", (3, 25, 1, 2, 25, 4))):
        got, want = judged(nds, values)
        check(f"750, {name}", got, want)

    def at73(n: Nds) -> None:
        at = section(n, 23) + 0xBDE
        n.w16(at, 0x0907)  # + 0xBDE = 7, + 0xBDF = 9

    log = pd.ran(nds, words(483, 0x8004, 0x8005, 76, 0x8004, 0, 76, 0x8005, 0, 816, 76, 25, 0, 2), 816, at73=at73,
                 frames=30)
    cries = [e[2] for e in log if e[0] == "cry"]
    check("483 gives + 0xBDF then + 0xBDE", cries[:2], [9, 7])
    start = next(e[1] for e in log if e[0] == 816)
    last = [e[1] for e in log if e[0] == "cry"][2:3]
    check("816 goes on a frame later", [f - start for f in last], [1])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
