"""Command 570, a party member's footprint answers (script-commands/500-599.md, Command 570), from the house state of
script_commands.py: as the test-bed script's 73 starts, a party of one is written to save section 2 (as
script_fit.py: PID 0, u16 +4 bit 0 set so it is read unencrypted; the species the u16 at +8, the form bits 3-7 of
byte +0x40), and the test-bed script after 73 rewritten to `570 0x8000 0x8001 0` and cries of 0x8000 and 0x8001.
usage: run.sh script_footstep.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SLOT = 0xEC
CASES = {(1, 0): (1, 1), (129, 0): (0, 4), (92, 0): (0, 3), (201, 0): (0, 5), (6, 0): (1, 2), (487, 0): (1, 2),
         (487, 1): (0, 2), (25, 0): None, (493, 0): None, (386, 3): None, (413, 2): None}


def ran(nds: Nds, species: int, form: int, cried: int) -> int | None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 2)

    def on73(addr, size):
        nds.w32(section, 6)
        nds.w32(section + 4, 1)
        at = section + 8
        nds.write(at, bytes(SLOT))
        nds.w16(at + 4, 1)
        nds.w16(at + 8, species)
        nds.write(at + 0x40, bytes([form << 3]))
        nds.w16(at + 0x8E, 20)
        patch = words(40, 0x8000, 0x77) + words(40, 0x8001, 0x77) + words(570, 0x8000, 0x8001, 0)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, cried, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: log.append(nds.register("r0"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(80):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if log:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return log[0] if log else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False
    for (species, form), want in CASES.items():
        got = (ran(nds, species, form, 0x8000), ran(nds, species, form, 0x8001))
        ok = want is None or got == want
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: species {species} form {form}: A, B {got} (reading {want})", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
