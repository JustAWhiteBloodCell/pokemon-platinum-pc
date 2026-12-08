"""Commands 713 and 714, the Eterna Gym's count of turns (game-scripts.md, Commands 713 and 714), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to set variable 0x404B to
k, warp (190) to the gym, zone 67, tile (11, 21), then run the command and a cry. The gym's block lies at save section
10 + 0x700 (section 10 at the save (block 0 - 0x14) + 0x14 + the word at save + 0x2002C + 16 x 10): its kind (word 0)
and count (word 1). Checked, each from a fresh load:
- on entry, the zone's level script runs 713, and then the block has kind 8 and the count k, for k 0 and 2;
- 713 in the gym sets the count to 0, leaves 0x404B as it was, and the script goes on in the same frame;
- 714 with k 0 to 3 sets the count and 0x404B to k + 1, and the script waits for the gym's turn: from k 0 and 3 it goes
  on without a key, from k 1 and 2 once A is pressed;
- 714 with k 4 changes neither, and the script goes on 2 frames later.
About 3 min. usage: run.sh script_gym.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
GYM, COUNT = 67, 0x404B
KEY_AFTER, FRAMES = 1200, 3000  # A is pressed every other 8 frames from KEY_AFTER on


def gym(nds: Nds, k: int, after: bytes) -> tuple:
    """With 0x404B at k, the warp and `after`: the frames 713 ran at, the block's kind and count and 0x404B when the
    level script's 713 is done, as the cry comes, and the frames from the last command to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    block = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 10) + 0x700

    def on73(addr, size):
        patch = words(40, COUNT, k) + words(190, GYM, 0, 11, 21, 1) + words(40, 0x8004, 0x77) + after
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 0x8004, 0, 2))

    def note(name):
        return lambda a, n: log.append((name, frame[0], nds.u32(block), nds.u32(block + 4), nds.u16(sc.variable(COUNT))))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 713): note("713"), sc.handler(nds, 714): note("714"),
             sc.CRY: note("cry")}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f >= KEY_AFTER:
            if f // 8 % 2:
                nds.hold("a")
            else:
                nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    resets = [e for e in log if e[0] == "713"]
    cry = next((e for e in log if e[0] == "cry"), None)
    last = [e for e in log if e[0] != "cry"][-1]
    return [e[1] for e in resets], cry[2:] if cry else None, cry[1] - last[1] if cry else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for k in (0, 2):
        got = gym(nds, k, b"")
        check(f"entry with 0x404B at {k}", len(got[0]) == 1 and got[1] == (8, k, k), got)
    got = gym(nds, 2, words(713))
    check("713 in the gym", got[1:] == ((8, 0, 2), 0), got)
    for k in range(4):
        got = gym(nds, k, words(714))
        check(f"714 from {k}", got[1] == (8, k + 1, k + 1) and got[2] > 2 and (got[2] > KEY_AFTER - 200) == (k in (1, 2)), got)
    got = gym(nds, 4, words(714))
    check("714 at 4", got[1:] == ((8, 4, 4), 2), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
