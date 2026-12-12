"""Commands 592 and 635 (script-commands/500-599.md, Command 592; 600-699.md, Command 635), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to the case's command and a
cry; as the command starts the field generator (0x021BFB14) is pinned to a seed. For 20 seeds, each from a fresh load,
at the cry:
- `592`: two draws d1 and d2 (each the generator's new state's high half); variable 0x403C holds d2 and 0x403D is
  unchanged (written as 0x5A5A before), the generator two draws on;
- `635`: one draw r; variable 0x4041 holds r % 98 + 2, the generator one draw on;
- each cry comes in the command's frame.
About 1 min. usage: run.sh script_field_draws.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import RNG_LCG, ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LOW, HIGH, PICKED = 0x403C, 0x403D, 0x4041
MARK = 0x5A5A
SPAN, LEAST = 98, 2
SEEDS = [0, 1, 0x1234, 0xFFFFFFFF, 0x80000000] + [0x9E3779B9 * k & 0xFFFFFFFF for k in range(1, 16)]


def draws(seed: int, n: int) -> tuple[list[int], int]:
    out = []
    for _ in range(n):
        seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        out.append(seed >> 16)
    return out, seed


def ran(nds: Nds, command: int, seed: int) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, got = [0], [], []

    def on73(addr, size):
        for v in (LOW, HIGH, PICKED):
            nds.w16(sc.variable(v), MARK)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(command) + words(76, 25, 0, 2))

    def started(addr, size):
        nds.pin_rng(seed)
        log.append(("start", frame[0]))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if not got:
            got.extend([*(nds.u16(sc.variable(v)) for v in (LOW, HIGH, PICKED)), nds.u32(RNG_LCG)])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): started, sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((f for k, f in log if k == "start"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (*got, None if None in (start, cry) else cry - start)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    bad592, bad635 = [], []
    for seed in SEEDS:
        (d1, d2), after = draws(seed, 2)
        got = ran(nds, 592, seed)
        if got != (d2, MARK, MARK, after, 0):
            bad592.append((hex(seed), got, (d2, hex(after))))
        (r,), after = draws(seed, 1)
        got = ran(nds, 635, seed)
        if got != (MARK, MARK, r % SPAN + LEAST, after, 0):
            bad635.append((hex(seed), got, (r % SPAN + LEAST, hex(after))))
    check(f"592: 0x403C is the second draw, 0x403D kept, over {len(SEEDS)} seeds", not bad592, bad592[:3])
    check(f"635: 0x4041 is a draw % 98 + 2, over {len(SEEDS)} seeds", not bad635, bad635[:3])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
