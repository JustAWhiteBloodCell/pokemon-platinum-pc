"""Commands 817 and 818 (script-commands/800-899.md, Commands 817 and 818), from the house state of script_commands.py, as
script_lift.py: as the test-bed script's 73 starts, the test-bed person's id (+0x08) is set as each case says and the
test-bed script after 73 rewritten to the case's commands and a cry. Checked, each from a fresh load, as the cry comes:
- with her id 0x20 or 2, 817 sets her +0x74 to 9 << 16 and her +0x68 to 18 and adds 0x2000 to her status; nothing
  else of her first 0x80 bytes changes but those, and nothing of the player's;
- with her id as found (neither), 817 changes nothing;
- 817 then 818 leaves her status as it was (the height stays);
- the cry comes in the command's frame.
About 1 min. usage: run.sh script_raise.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SPAN, SHOWN, RAISED = 0x80, 0x2000, 9


def raised(nds: Nds, person: int | None, patch: bytes, last: int) -> tuple:
    """With her id `person` (None: as found): the changed words of the player's and her records from the 73 to the
    cry, as (offset, after), her status before, and the frames from the last command to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, before, seen = [0], [], [], []

    def words_of(at):
        return [nds.u32(at + o) for o in range(0, SPAN, 4)]

    def on73(addr, size):
        if person is not None:
            nds.w32(sc.HER_RECORD + 0x08, person)
        before.extend([words_of(sc.PLAYER_RECORD), words_of(sc.HER_RECORD)])
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if not seen:
            for old, at in zip(before, (sc.PLAYER_RECORD, sc.HER_RECORD)):
                seen.append([(4 * i, b) for i, (a, b) in enumerate(zip(old, words_of(at))) if a != b])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, last): lambda a, n: log.append(("cmd", frame[0])), sc.CRY: cried}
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
    start = next((f for k, f in log if k == "cmd"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (*seen, before[1][0] if before else None, None if None in (start, cry) else cry - start)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for person in (0x20, 2):
        got = raised(nds, person, words(817), 817)
        want = [(0, got[2] | SHOWN), (0x68, 2 * RAISED), (0x74, RAISED << 16)]
        check(f"817 with id {person:#x}", got[0] == [] and got[1] == want and got[3] == 0, got)
    got = raised(nds, None, words(817), 817)
    check("817 with neither id", got[0] == [] and got[1] == [] and got[3] == 0, got)
    got = raised(nds, 0x20, words(817, 818), 818)
    check("817 then 818", got[0] == [] and got[1] == [(0x68, 2 * RAISED), (0x74, RAISED << 16)] and got[3] == 0, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
