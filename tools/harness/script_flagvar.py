"""Command 34, setting the flag a variable names (game-scripts.md, Variables and flags), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `40 0x8005 n`, `34 0x8005`, then a
cry. Checked, each from a fresh load, against the save's flag bytes (block + 0x240, 0x16C bytes) and the 8 bytes of
temporary flags at 0x021C07F4:
- n 1000 sets flag 1000 and nothing else of either;
- n 0x4001 sets bit 1 of the temporary flags' first byte, and the save's flags do not change;
- n 0 changes nothing;
- the cry comes in 34's frame, so it does not wait.
About 1 min. usage: run.sh script_flagvar.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FLAGS, FLAG_BYTES = sc.BLOCK + 0x240, 0x16C
TEMPORARY, TEMPORARY_BYTES = 0x021C07F4, 8


def flagged(nds: Nds, n: int) -> tuple:
    """After `34` on a variable holding n and a cry: the changed bytes of the save's flags and of the temporary flags
    as (offset, before, after), and the frames from 34 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen, before = [0], [], [], []

    def snapshot():
        return nds.read(FLAGS, FLAG_BYTES), nds.read(TEMPORARY, TEMPORARY_BYTES)

    def on73(addr, size):
        before.extend(snapshot())
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x8005, n) + words(34, 0x8005) + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if not seen:
            after = snapshot()
            for old, new in zip(before, after):
                seen.append([(i, a, b) for i, (a, b) in enumerate(zip(old, new)) if a != b])

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cried,
             sc.handler(nds, 34): lambda a, size: log.append(("34", frame[0]))}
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
    start = next((f for k, f in log if k == "34"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (*seen, None if None in (start, cry) else cry - start)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = flagged(nds, 1000)
    check("34 sets the save flag the variable names", len(got[0]) == 1 and got[0][0][0] == 1000 // 8 and
          got[0][0][2] ^ got[0][0][1] == 1 << 1000 % 8 and got[1] == [] and got[2] == 0, got)
    got = flagged(nds, 0x4001)
    check("34 on 0x4001 sets temporary flag 1 only", got[0] == [] and len(got[1]) == 1 and got[1][0][0] == 0 and
          got[1][0][2] ^ got[1][0][1] == 2 and got[2] == 0, got)
    got = flagged(nds, 0)
    check("34 on 0 changes nothing", got == ([], [], 0), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
