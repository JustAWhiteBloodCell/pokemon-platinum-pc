"""Commands 556 and 555 (script-commands/500-599.md, Commands 556 and 555), from the house state of script_commands.py: as the test-bed script's 73
starts, the byte at save section 7 + 0x318 (block 0 + 0x1640) is set to 0, the save's blocks are read, and the script
after 73 is rewritten to `40 0x8004 0x77`, the case's commands and a cry; at the cry the blocks are read again.
Checked, each from a fresh load:
- 556 sets that byte to 1 and changes no other byte of the blocks, and the cry comes in 556's frame;
- a second 556 leaves the same;
- with no command between, no byte changes;
- 555 sets the byte at section 7 + 0x319 (block 0 + 0x1641) to 1 and no other, in its frame; twice the same.
The explainer named the routine and the byte. About 1 min. usage: run.sh script_dex_genders.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCKS = 0x0227E1B0  # block 0 in RAM (saves.md)
SPAN = 0x20000  # both blocks
GENDERS = 0x1328 + 0x318  # section 7 + 0x318
LANGUAGES = 0x1328 + 0x319  # section 7 + 0x319
COMMAND, OTHER = 556, 555


def run(nds: Nds, patch: bytes, command: int = COMMAND):
    """The blocks' changed bytes (offset: value) from 73 to the cry, and the frames from the first 556 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, snap = [0], [], {}

    def on73(addr, n):
        nds.write(BLOCKS + GENDERS, bytes([0, 0]))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x8004, 0x77) + patch + words(76, 0x8004, 0, 2))
        snap["before"] = nds.read(BLOCKS, SPAN)

    def oncry(addr, n):
        if "after" not in snap:
            snap["after"] = nds.read(BLOCKS, SPAN)
            log.append(("cry", frame[0]))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry,
             sc.handler(nds, command): lambda a, n: log.append(("command", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "after" in snap:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    if "after" not in snap:
        return None
    before, after = snap["before"], snap["after"]
    changed = {i: after[i] for i in range(SPAN) if before[i] != after[i]}
    start = next((e[1] for e in log if e[0] == "command"), None)
    cry = next(e[1] for e in log if e[0] == "cry")
    return changed, (cry - start if start is not None else None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        failed += not ok

    got = run(nds, b"")
    check("nothing between: no change", got == ({}, None), got)
    got = run(nds, words(COMMAND))
    check("556: the byte at 1, in its frame", got == ({GENDERS: 1}, 0), got)
    got = run(nds, words(COMMAND) + words(COMMAND))
    check("556 twice: the same", got == ({GENDERS: 1}, 0), got)
    got = run(nds, words(OTHER), OTHER)
    check("555: its byte at 1, in its frame", got == ({LANGUAGES: 1}, 0), got)
    got = run(nds, words(OTHER) + words(OTHER), OTHER)
    check("555 twice: the same", got == ({LANGUAGES: 1}, 0), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
