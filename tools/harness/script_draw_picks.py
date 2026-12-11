"""Command 756 (script-commands/700-799.md, Command 756), from the house state of script_commands.py: as the test-bed
script's 73
starts, the script after 73 is rewritten to `756 0x8004 0x8005 0x8006 0x8007` and a cry of each of the four; as 756
starts the field generator (0x021BFB14) is pinned to a seed. For 40 seeds, each from a fresh load, the four answers
and the generator's state at the first cry are those of `picks` below: the explainer's reading of the routine and its
two tables (0x020EAB96, 0x020EAB8C), drawn by hand. Among them are seeds where B or D is none (0xFFF). The limit of
8 tries a pick is the explainer's (`likely`): no seed here needs it. About 2 min.
usage: run.sh script_draw_picks.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import RNG_LCG, ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

COMMAND, CRY_COMMAND = 756, 76
FIRST = [0x7E, 0x7F, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x01]  # 0x020EAB96; index 8 is "none"
SECOND = [0x8D, 0x8E, 0x8F, 0x90, 0x91]  # 0x020EAB8C; index 5 is "none"
NONE, TRIES = 0xFFF, 8
OUT = (0x8004, 0x8005, 0x8006, 0x8007)


def picks(seed: int) -> tuple[list[int], int]:
    """The four answers and the generator's state after them, by the explainer's reading."""
    state = [seed]

    def draw() -> int:
        state[0] = (state[0] * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        return state[0] >> 16

    def pick(count: int, none: int, avoid: list[int]) -> int:
        for _ in range(TRIES):
            d = draw() % count
            if d == none:
                return none
            if d not in avoid:
                return d
        return none

    out = [NONE] * 4
    first = draw() & 7
    out[0] = FIRST[first]
    second = pick(len(FIRST), len(FIRST) - 1, [first])
    if second != len(FIRST) - 1:
        out[1] = FIRST[second]
    third = pick(len(FIRST), len(FIRST) - 1, [first, second])
    if third != len(FIRST) - 1:
        out[2] = FIRST[third]
    fourth = pick(len(SECOND) + 1, len(SECOND), [])
    if fourth != len(SECOND):
        out[3] = SECOND[fourth]
    return out, state[0]


def ran(nds: Nds, seed: int) -> tuple[list[int], int | None]:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    cries, state = [], []

    def on73(addr, size):
        cry = b"".join(words(CRY_COMMAND, v, 0) for v in OUT)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(COMMAND, *OUT) + cry + words(2))

    def cried(addr, size):
        if not cries:
            state.append(nds.u32(RNG_LCG))
        cries.append(nds.register("r0"))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, COMMAND): lambda a, n: nds.pin_rng(seed), sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(cries) >= len(OUT):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return cries[:len(OUT)], state[0] if state else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for i in range(40):
        seed = (0x13579BDF * (i + 1) * 0x9E3779B1 + i) & 0xFFFFFFFF
        got, want = ran(nds, seed), picks(seed)
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} seed {seed:#010x}: {[hex(v) for v in got[0]]}, state "
              f"{got[1]:#010x}" if got[1] is not None else f"FAIL seed {seed:#010x}: no cry", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
