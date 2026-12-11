"""Command 484 (script-commands/400-499.md, Command 484), from the house state of script_commands.py: as the test-bed script's
73 starts, the byte at save section 23 + 0xBDB is written and the script after 73 is rewritten to `40 0x8004 0x77`,
`484 0x8004` and a cry of 0x8004, so the cry's argument is 484's answer. Checked, each from a fresh load:
- 484 gives the byte as found (0 in this save), and 0, 1, 2, 5, 0x80 and 0xFF written there, whole;
- the cry comes in 484's frame, so the script goes on at once.
The explainer named the routine and the byte (section 23 + 0xADC + 0xFF). About 1 min.
usage: run.sh script_frontier_byte.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION = 23
BYTE = 0xADC + 0xFF
COMMAND = 484


def asked(nds: Nds, value=None) -> tuple:
    """484's answer with `value` written to the byte (None leaves it), and the frames from 484 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION)

    def on73(addr, size):
        if value is not None:
            nds.write(section + BYTE, bytes([value]))
        patch = words(40, 0x8004, 0x77) + words(COMMAND, 0x8004) + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, COMMAND): lambda a, n: log.append(("484", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "484"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        failed += not ok

    check("as found, 0, in 484's frame", asked(nds) == (0, 0), asked(nds))
    for v in (0, 1, 2, 5, 0x80, 0xFF):
        got = asked(nds, v)
        check(f"byte {v:#x}", got == (v, 0), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
