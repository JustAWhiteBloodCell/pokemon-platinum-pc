"""Command 824 (script-commands/800-899.md, Command 824), from the house state of script_commands.py: as the test-bed
script's 73 starts,
the test-bed person's id (+0x08) is set to 0xF and her +0x64 (the test-bed person's tile x) as each case says, and the test-bed script after 73 rewritten to `824`
and a cry. Checked, each from a fresh load, as the cry comes:
- as found her +0x64 is the test-bed person's tile x (the house's event file puts her at x 3... read here, not assumed);
- +0x64 of 0x1C, 0x26, 0x28, 0x30 and 5 give her +0x74 6, 5, 3, 2 and 4 << 16 and her +0x68 twice that, and add
  0x2000 to the test-bed person's status; nothing else of her first 0x80 bytes changes but those, and nothing of the player's;
- with the test-bed person's id left as found (not 0xF), nothing changes;
- the cry comes in 824's frame.
About 2 min. usage: run.sh script_lift.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SPAN = 0x80


def lifted(nds: Nds, x: int | None) -> tuple:
    """With her id 0xF and her +0x64 set to x (None: neither changed): the changed words of the player's and her
    records from after the change to the cry, as (offset, after), her +0x64 as found, and the frames from 824 to the
    cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, before, seen, found = [0], [], [], [], []

    def words_of(at):
        return [nds.u32(at + o) for o in range(0, SPAN, 4)]

    def on73(addr, size):
        found.append(nds.u32(sc.HER_RECORD + 0x64))
        if x is not None:
            nds.w32(sc.HER_RECORD + 0x08, 0xF)
            nds.w32(sc.HER_RECORD + 0x64, x)
        before.extend([words_of(sc.PLAYER_RECORD), words_of(sc.HER_RECORD)])
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(824) + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if not seen:
            for old, at in zip(before, (sc.PLAYER_RECORD, sc.HER_RECORD)):
                seen.append([(4 * i, b) for i, (a, b) in enumerate(zip(old, words_of(at))) if a != b])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 824): lambda a, n: log.append(("824", frame[0])),
             sc.CRY: cried}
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
    start = next((f for k, f in log if k == "824"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (*seen, found[0] if found else None, None if None in (start, cry) else cry - start)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = lifted(nds, None)
    check("with no person 0xF nothing changes", got[0] == [] and got[1] == [] and got[3] == 0, got)
    print(f"     her +0x64 as found: {got[2]}", flush=True)
    for x, h in ((0x1C, 6), (0x26, 5), (0x28, 3), (0x30, 2), (5, 4)):
        got = lifted(nds, x)
        changed = dict(got[1])
        ok = (got[0] == [] and set(changed) == {0, 0x68, 0x74} and changed[0x74] == h << 16 and changed[0x68] == 2 * h
              and got[3] == 0)
        check(f"x {x:#x} lifts her to {h}", ok, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
