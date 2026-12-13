"""Commands 492 and 493, the Pokémon Mansion garden's species of the day (script-commands/400-499.md, Commands 492 and
493), from the house state of script_commands.py: as the test-bed script's 73 starts, section 0x19's pair (today's
index at block 0 + 0x7F30, the previous at + 0x7F32) is written and the field generator pinned to s, and the script
after 73 rewritten to `492`, `493 0x8000` and a cry of 0x8000 (or 493 alone). The pair is read as the cry comes.
Checked: from (0xFFFF, 0xFFFF) with s 0 the pair becomes (0, 0xFFFF) and 493 gives 133, one step; from (0, 0xFFFF)
with s 0 it becomes (14, 0) and 493 gives 113, two steps (a draw of today's species is drawn again); 493 alone with
(5, 3) gives 35; each in 73's frame.
usage: run.sh script_garden.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds, lcg_next  # noqa: E402
from script_commands import words  # noqa: E402

PAIR = 0x0227E1B0 + 0x7F30
CASES = (((0xFFFF, 0xFFFF), 0, True, (0, 0xFFFF), 133, 1), ((0, 0xFFFF), 0, True, (14, 0), 113, 2),
         ((5, 3), 0, False, (5, 3), 35, 0))


def ran(nds: Nds, pair: tuple, seed: int, draw: bool) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        log.append(("73", frame[0]))
        nds.w16(PAIR, pair[0])
        nds.w16(PAIR + 2, pair[1])
        nds.pin_rng(seed)
        patch = (words(492) if draw else b"") + words(493, 0x8000) + words(76, 0x8000, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def oncry(addr, size):
        log.append(("cry", frame[0], nds.register("r0"), (nds.u16(PAIR), nds.u16(PAIR + 2)), nds.rng()))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "73"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[3], cry[4], cry[1] - start) if cry and start is not None else (None, None, None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False
    for pair, seed, draw, want_pair, want, steps in CASES:
        value, after, rng, frames = ran(nds, pair, seed, draw)
        ok = value == want and after == want_pair and rng == lcg_next(seed, steps) and frames == 0
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: pair {pair}, s {seed}: 493 {value}, pair {after}, generator {rng:#x} "
              f"({steps} steps: {lcg_next(seed, steps):#x}), {frames} frames", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
