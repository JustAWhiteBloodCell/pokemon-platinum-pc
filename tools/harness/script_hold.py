"""Commands 813, 814 and 825 (script-commands/800-899.md, Command 813), from the house state of script_commands.py: as the test-bed script's 73 starts,
the test-bed script after 73 is rewritten to `813` and a cry. The people's records are 0x128 bytes each from the player's;
the player's is first and the test-bed person's next. Checked, each from a fresh load, as the cry comes:
- 813 adds 0x2000 to the test-bed person's status word (+0) and changes nothing else of the first 0x80 bytes of either
  record, the player's included;
- with 0x1000 added to the test-bed person's status and the player's y (+0x74) set to 0x10000, her +0x74 becomes 0x10000 and her +0x68
  2;
- 814 after 813 takes 0x2000 off again, so the test-bed person's record ends as it was; 814 alone changes nothing;
- with the test-bed person's id (+0x08) set to 0xF, 825 after 813 takes 0x2000 off her again; with the test-bed person's id as found it leaves it on;
- the cry comes in 813's frame, and in 814's and 825's.
About 1 min. usage: run.sh script_hold.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SPAN = 0x80


def held(nds: Nds, follow: bool, patch: bytes = words(813), command: int = 813, her_id: int | None = None) -> tuple:
    """The changed words of the player's and the test-bed person's records, as (offset, before, after) each, from just after
    the change at 73 to the cry, and the frames from 813 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, before, seen = [0], [], [], []

    def words_of(at):
        return [nds.u32(at + o) for o in range(0, SPAN, 4)]

    def on73(addr, size):
        if her_id is not None:
            nds.w32(sc.HER_RECORD + 0x08, her_id)
        if follow:
            nds.w32(sc.HER_RECORD, nds.u32(sc.HER_RECORD) | 0x1000)
            nds.w32(sc.PLAYER_RECORD + 0x74, 0x10000)
        before.extend([words_of(sc.PLAYER_RECORD), words_of(sc.HER_RECORD)])
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if not seen:
            for old, at in zip(before, (sc.PLAYER_RECORD, sc.HER_RECORD)):
                new = words_of(at)
                seen.append([(4 * i, hex(a), hex(b)) for i, (a, b) in enumerate(zip(old, new)) if a != b])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: log.append(("813", frame[0])),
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
    start = next((f for k, f in log if k == "813"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (*seen, None if None in (start, cry) else cry - start)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = held(nds, False)
    her = got[1]
    check("813 adds 0x2000 to her status only", got[0] == [] and len(her) == 1 and her[0][0] == 0 and
          int(her[0][2], 16) ^ int(her[0][1], 16) == 0x2000 and got[2] == 0, got)
    got = held(nds, True)
    changed = {o: b for o, a, b in got[1]}
    check("with 0x1000 she takes the player's y", got[0] == [] and changed.get(0x74) == "0x10000" and
          changed.get(0x68) == "0x2" and got[2] == 0, got)
    got = [held(nds, False, words(813) + words(814), 814), held(nds, False, words(814), 814)]
    check("814 takes 0x2000 off; alone it changes nothing", got == [([], [], 0)] * 2, got)
    got = held(nds, False, words(813) + words(825), 825, her_id=0xF)
    check("825 takes 0x2000 off person 0xF", got == ([], [], 0), got)
    got = held(nds, False, words(813) + words(825), 825)
    check("825 leaves it on another id", got[0] == [] and got[1] == [(0, "0xc021", "0xe021")] and got[2] == 0, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
