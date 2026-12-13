"""Command 620, a random accessory with room (script-commands/600-699.md, Command 620), from the house state of
script_commands.py: as the test-bed script's 73 starts, the field generator is pinned to s (and the Fashion Case's
counts may be filled to their caps), and the script after 73 rewritten to `620 0x8000` and a cry of 0x8000. Checked,
with no accessories: s of 0, 1 and 0x12345678 give 0x22, 0x28 and 0x23 (0x22 plus the draw's high half mod 16), in
620's frame, and the generator has moved one step.
usage: run.sh script_random_accessory.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds, lcg_next  # noqa: E402
from script_commands import words  # noqa: E402

CASES = ((0, 0x22), (1, 0x28), (0x12345678, 0x23))


def ran(nds: Nds, seed: int) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        log.append(("73", frame[0]))
        nds.pin_rng(seed)
        patch = words(40, 0x8000, 0x55) + words(620, 0x8000) + words(76, 0x8000, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def oncry(addr, size):
        log.append(("cry", frame[0], nds.register("r0"), nds.rng()))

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
    return (cry[2], cry[1] - start, cry[3]) if cry and start is not None else (None, None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False
    for seed, want in CASES:
        value, frames, after = ran(nds, seed)
        ok = value == want and frames == 0 and after == lcg_next(seed)
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: s {seed:#x}: {value:#x} (want {want:#x}), {frames} frames, generator "
              f"{after:#x} (one step {lcg_next(seed):#x})", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
