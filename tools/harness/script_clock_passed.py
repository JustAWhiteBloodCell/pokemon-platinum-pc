"""Command 803 (script-commands/800-899.md, Command 803), from the house state of script_commands.py: as the test-bed script's 73
starts, the u64 at the field system (the script context + 0x80) + 0xC4 is set to the clock's seconds (0x30E91FDB in
this state: 2026-01-01 12:06:51, counted from 1 January 2000 as the save's clock fields are) less D, and the script
after 73 is rewritten to `40 0x8004 0x77`, `803 0x8004` and a cry of 0x8004. Checked, each from a fresh load:
- as found the u64 is 0 and 803 gives 1;
- D 120 and 121 give 1, D 119, 0 and -5 give 0: 1 when two minutes have passed since the stamp;
- the cry comes in 803's frame.
The explainer named the routine, the clock and the stamp. About 1 min. usage: run.sh script_clock_passed.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

COMMAND = 803
NOW = 0x30E91FDB  # the clock's seconds as 803 reads them in the house state
FIELD_SYSTEM, STAMP = 0x80, 0xC4


def asked(nds: Nds, back=None) -> tuple:
    """803's answer with the stamp at NOW - back (None leaves it), the stamp as found, and the frames to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, found = [0], [], []

    def on73(addr, size):
        fs = nds.u32(nds.register("r0") + FIELD_SYSTEM)
        found.append(struct.unpack("<q", nds.read(fs + STAMP, 8))[0])
        if back is not None:
            nds.write(fs + STAMP, struct.pack("<q", NOW - back))
        patch = words(40, 0x8004, 0x77) + words(COMMAND, 0x8004) + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, COMMAND): lambda a, n: log.append(("803", frame[0], 0)),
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
    start = next((e[1] for e in log if e[0] == "803"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    if not cry or start is None:
        return None, None, None
    return cry[2], found[0] if found else None, cry[1] - start


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        failed += not ok

    got = asked(nds)
    check("as found: stamp 0, 1", got == (1, 0, 0), got)
    for back, want in ((120, 1), (121, 1), (119, 0), (0, 0), (-5, 0)):
        got = asked(nds, back)
        check(f"stamp now - {back}: {want}", got[0] == want and got[2] == 0, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
