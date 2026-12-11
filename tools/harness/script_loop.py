"""Command 87, a sequence played only on player 7 (script-commands/000-099.md, Command 87), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `87 n` and a cry. Each frame the
sequences' playing bits (the word at [0x021CEB80] + 4) and the sound players' counts (0x021CB3AC + 0x24 x player) are
read. Checked, each from a fresh load:
- compared with the cry alone (after a 505): n 1138 and 1200 (each on player 7, never ending, as the engine reads the
  archive) add player 7's count, up within 4 frames of 87 and for the next 120 frames, and one more playing bit;
- n 1155 (a jingle, on player 2): the same counts and bits as the cry alone;
- n through a variable (0x8004 = 1138) is not read as one: the same as the cry alone;
- the cry comes in 87's frame.
About 1 min. usage: run.sh script_loop.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WORK, PLAYERS = 0x021CEB80, 0x021CB3AC


def played(nds: Nds, patch: bytes, frames: int = 124, anchor: int = 87) -> tuple:
    """For `patch` after its 73: the frames from 87 to the cry, the frames after 87 at which each player's count is
    first above what it was the frame before (None: never), whether player 7's count stays up to the end, and the new
    bits."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, anchor): lambda a, n: log.append(("87", frame[0])),
             sc.CRY: lambda a, n: log.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    base, rose, bits0, new, last7 = None, [None] * 8, None, 0, 0
    start, before = None, None
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        start = next((g for k, g in log if k == "87"), None)
        counts = [nds.u16(PLAYERS + 0x24 * p) for p in range(8)]
        bits = nds.u32(nds.u32(WORK) + 4)
        if start is None:
            before = counts, bits
            continue
        if base is None:
            base, bits0 = before
        for p in range(8):
            if rose[p] is None and counts[p] > base[p]:
                rose[p] = f - start
        new |= bits & ~bits0
        last7 = counts[7]
        if f >= start + frames:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    cry = next((g for k, g in log if k == "cry"), None)
    return None if None in (start, cry) else cry - start, rose, last7 > base[7] if base else None, new


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    # The cry alone, after a command that does nothing here (505), sets what the cases are compared with.
    _, plain, _, plain_new = played(nds, words(505, 0), anchor=505)
    for n in (1138, 1200):
        gap, rose, stays, new = played(nds, words(87, n))
        extra = [p for p in range(8) if (rose[p] is None) != (plain[p] is None)]
        check(f"87 {n}", gap == 0 and extra == [7] and rose[7] <= 4 and stays and bin(new & ~plain_new).count("1") == 1,
              (gap, rose, plain, stays, hex(new), hex(plain_new)))
    for name, patch in (("87 1155 (player 2)", words(87, 1155)), ("87 0x8004", words(40, 0x8004, 1138) + words(87, 0x8004))):
        gap, rose, _, new = played(nds, patch)
        check(name, gap == 0 and rose == plain and new == plain_new, (gap, rose, hex(new)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
