"""Command 674 (script-commands/600-699.md, Command 674), from the house state of script_commands.py: as the test-bed script's 73 starts,
the test-bed script after it is rewritten to `674 v`, then a cry. Save section 12 lies at the save (block 0 - 0x14) + 0x14 +
the word at save + 0x2002C + 16 x 12 (0x3C60 here). Checked, each from a fresh load:
- 674 with 135 or 136 (or a variable holding 135) sets byte +0x9D of section 12 to 1, and nothing else of its first
  0xA0 bytes changes; 134 and 137 change none of them;
- the cry comes in 674's frame, so it does not wait.
About 1 min. usage: run.sh script_mark.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14


def marked(nds: Nds, patch: bytes) -> tuple:
    """After `patch` and a cry: the offsets of section 12's first 0xA0 bytes that changed, with their new values, and
    the frames from 674 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 12)
    before = nds.read(section, 0xA0)
    frame, log, after = [0], [], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if not after:
            after.append(nds.read(section, 0xA0))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cried, sc.handler(nds, 674): lambda a, n: log.append(("674", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if after:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((f for k, f in log if k == "674"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    changed = [(i, after[0][i]) for i in range(0xA0) if after and after[0][i] != before[i]]
    return changed, None if None in (start, cry) else cry - start


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = [marked(nds, p) for p in (words(674, 135), words(674, 136), words(40, 0x8005, 135, 674, 0x8005))]
    check("674 with 135 or 136 sets +0x9D", got == [([(0x9D, 1)], 0)] * 3, got)
    got = [marked(nds, words(674, v)) for v in (134, 137)]
    check("674 with 134 or 137 changes nothing", got == [([], 0)] * 2, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
