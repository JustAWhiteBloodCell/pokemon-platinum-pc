"""Commands 538, 536, 147 and 149 (script-commands/100-199.md, Commands 147 and 149; 500-599.md, Commands 536 and
538), Solaceon Town's, from the house state of script_commands.py: as the test-bed script's 73 starts, memory is
written as each case needs and the script after 73 rewritten to the commands and a cry of 0x8000. Checked, each
from a fresh load and each answer in 73's frame:
- 538 gives variable 0x403B (written 77);
- 536 with the Pokédex's seen bits of species 1, 387 and 393 only (1 has no regional number) gives 387 or 393 by the
  field generator: s 0 and 1 give 387, s 0x12345678 393, one step each; with 387 alone, 387;
- 147 5 gives the seal case's byte for seal 5 (section 0x15 + 0x120 + 4, written 7), with no seals on the capsules;
- 149 gives a party member's form: after gifts of Giratina holding item 112 and Turtwig and `808 0`, 149 0 gives 1
  and 149 1 gives 0 (the gifts and 808 take frames, so these are not timed).
usage: run.sh script_solaceon.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds, lcg_next  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
SEEN = BLOCK0 + 0x136C  # the Pokédex's seen bits (saves.md)
SEAL_CASE = BLOCK0 + 0x6374 + 0x120  # section 0x15's seal counts, seal V at V - 1
GIVE, FORM = 150, 808
GIRATINA, TURTWIG, ORB = 487, 387, 112


def ran(nds: Nds, patch: bytes, setup) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        log.append(("73", frame[0]))
        setup(nds)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 0x8000, 0, 2))

    def oncry(addr, size):
        log.append(("cry", frame[0], nds.register("r0"), None, nds.rng()))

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


def seen(species: list[int], seed: int):
    def setup(nds: Nds):
        nds.write(SEEN, bytes(0x40))
        for s in species:
            at = SEEN + (s - 1) // 8
            nds.write(at, bytes([nds.u8(at) | 1 << ((s - 1) % 8)]))
        nds.pin_rng(seed)
    return setup


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    gifts = words(GIVE, GIRATINA, 5, ORB, 0x800C) + words(GIVE, TURTWIG, 5, 0, 0x800C) + words(FORM, 0)
    cases = [
        ("538", words(538, 0x8000), lambda n: n.w16(sc.variable(0x403B), 77), lambda v, w, r: v == 77, 0),
        ("147 5", words(147, 5, 0x8000), lambda n: n.write(SEAL_CASE + 4, bytes([7])), lambda v, w, r: v == 7, 0),
        ("149 0", gifts + words(149, 0, 0x8000), lambda n: None, lambda v, w, r: v == 1, None),
        ("149 1", gifts + words(149, 1, 0x8000), lambda n: None, lambda v, w, r: v == 0, None),
    ]
    for seed, want in ((0, 387), (1, 387), (0x12345678, 393)):
        cases.append((f"536 s {seed:#x}", words(536, 0x8000), seen([1, 387, 393], seed),
                      lambda v, w, r, seed=seed, want=want: v == want and r == lcg_next(seed), 0))
    cases.append(("536 one seen", words(536, 0x8000), seen([387], 5), lambda v, w, r: v == 387 and r == lcg_next(5), 0))
    failed = False
    for name, patch, setup, want, frames_want in cases:
        value, other, rng, frames = ran(nds, patch, setup)
        ok = value is not None and want(value, other, rng) and (frames_want is None or frames == frames_want)
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {name}: 0x8000 {value}, generator {rng:#x}, {frames} frames after 73",
              flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
