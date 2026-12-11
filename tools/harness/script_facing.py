"""Command 445, the player's facing into a variable (script-commands/400-499.md, Command 445), from the house state of
script_commands.py: as the test-bed script's 73 starts, the player's facing word (record + 0x28) is set and the test-bed script after
73 rewritten to `445 0x8004` and a cry of 0x8004, so the cry's argument is the answer. Checked, each from a fresh
load:
- as found (the player faces her, up) it gives 0;
- with the word set to 1, 2 or 3 it gives that;
- with the word set to 0x10002 it gives 2, the low halfword;
- the cry comes in 445's frame.
About 1 min. usage: run.sh script_facing.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402


def faced(nds: Nds, word: int | None) -> tuple:
    """445's answer with the player's facing word set to `word` (None: as found), and the frames from 445 to the
    cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        if word is not None:
            nds.w32(sc.PLAYER, word)
        patch = words(40, 0x8004, 0x77) + words(445, 0x8004) + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 445): lambda a, n: log.append(("445", frame[0], 0)),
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
    start = next((e[1] for e in log if e[0] == "445"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = faced(nds, None)
    check("as found, up", got == (0, 0), got)
    got = [faced(nds, w)[0] for w in (1, 2, 3)]
    check("the facing word as set", got == [1, 2, 3], got)
    got = faced(nds, 0x10002)
    check("the low halfword", got == (2, 0), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
