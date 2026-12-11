"""Command 787, a check of the heaps' free space with nothing to see (script-commands/700-799.md, Command 787), from
the house
state of script_commands.py: as the test-bed script's 73 starts, the words at 0x021C07E0 + 4, + 8 and + 0xC are set to
0x11111111 and the test-bed script after 73 rewritten to the case's commands and a cry. Checked, each from a fresh load:
- `787 0`: at the cry the three words are no longer 0x11111111, and the first 0x400 bytes of block 0 (the flags at + 0x240) are unchanged;
- `787 0` then `787 1` and `787 0x8004` (0x8004 at 1): the script runs on to the cry in the same frame, and both screens
  are the same as after `787 0` alone, about 60 frames after the cry;
- the cry comes in 787's frame.
About 1 min. usage: run.sh script_heap.py ROM
"""
import hashlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

STORE = 0x021C07E0
SAVED = 0x0227E1B0 - 0x14


def ran(nds: Nds, patch: bytes) -> tuple:
    """The frames from 787 to the cry, the three words at the cry, whether block 0's first 0x400 bytes changed,
    and a hash of both screens about 60 frames after the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen, block = [0], [], [], []

    def on73(addr, size):
        for k in (4, 8, 0xC):
            nds.w32(STORE + k, 0x11111111)
        block.append(nds.read(sc.BLOCK, 0x400))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def oncry(addr, size):
        log.append(("cry", frame[0]))
        seen.append([nds.u32(STORE + k) for k in (4, 8, 0xC)])
        seen.append(nds.read(sc.BLOCK, 0x400) != block[0])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 787): lambda a, n: log.append(("787", frame[0])),
             sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    cry = None
    for f in range(200):
        frame[0] = f
        if f == 4:
            nds.hold()
        cry = next((g for k, g in log if k == "cry"), None)
        last = cry is not None and f == cry + 59
        nds.run(1, render=1 if cry is not None and f >= cry + 57 else 0)
        if last:
            break
    shot = hashlib.sha1(nds.screens()).hexdigest()
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((g for k, g in log if k == "787"), None)
    return None if None in (start, cry) else cry - start, seen[0] if seen else None, seen[1] if seen else None, shot


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    gap, stored, changed, alone = ran(nds, words(787, 0))
    check("787 0", gap == 0 and stored and 0x11111111 not in stored and not changed, (gap, stored and [hex(v) for v in stored], changed))
    gap, stored, changed, both = ran(nds, words(787, 0) + words(787, 1) + words(40, 0x8004, 1) + words(787, 0x8004))
    check("787 0, 787 1, 787 0x8004", gap == 0 and not changed and both == alone, (gap, changed, both == alone))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
