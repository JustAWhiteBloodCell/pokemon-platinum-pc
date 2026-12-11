"""Command 101, removing a person (script-commands/100-199.md, Command 101), from the house state of
script_commands.py: as the
test-bed script's 73 starts, the test-bed person's record's flag word (+0x1C) is set to 1,000 and the test-bed script after 73 rewritten to `101 id`,
then a cry. Checked, each from a fresh load:
- 101 with the test-bed person's id (0, or a variable holding it) sets flag 1,000 and clears bit 0 of the test-bed person's record's first word (in use);
- an id no one has changes neither;
- the cry comes in 101's frame, so it does not wait.
About 1 min. usage: run.sh script_remove.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FLAG = 1000


def removed(nds: Nds, patch: bytes) -> tuple:
    """After `patch` and a cry: whether flag FLAG is set, her record's in-use bit, and the frames from 101 to the
    cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen = [0], [], []

    def on73(addr, size):
        nds.w16(sc.HER_RECORD + 0x1C, FLAG)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if not seen:
            seen.extend([nds.read(sc.BLOCK + 0x240 + FLAG // 8, 1)[0] >> FLAG % 8 & 1, nds.u32(sc.HER_RECORD) & 1])

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cried,
             sc.handler(nds, 101): lambda a, n: log.append(("101", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if seen:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((f for k, f in log if k == "101"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (*seen, None if None in (start, cry) else cry - start)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = [removed(nds, words(101, 0)), removed(nds, words(40, 0x8005, 0, 101, 0x8005))]
    check("101 sets her flag and frees her record", got == [(1, 0, 0)] * 2, got)
    got = removed(nds, words(101, 7))
    check("101 on an id no one has changes nothing", got == (0, 1, 0), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
