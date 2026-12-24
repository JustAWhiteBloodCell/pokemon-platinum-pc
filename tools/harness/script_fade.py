"""Commands 84 and 85, a fade of the current music's volume and a wait for it (script-commands/000-099.md, Commands
84 and 85),
from the house state of script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's
commands and a cry. Each frame the current music (u16 at 0x021BEB04), the fade countdown (u32 at 0x021BEAF8) and the
mode word (0x02101DF0) are read. Checked, each from a fresh load:
- `84 0 F` for F 1, 2, 3 and 30: the countdown is F at the end of 84's frame and falls by 1 on each odd frame after
  it, to 0 at frame 2F - 1; the cry comes at frame 2F + 1; the music stays the same; the mode is 4, and 2 at the end;
- `84 0 F` then `85 F` for F 2 and 3: 85 starts on a frame with a fall, and the cry comes at 4F + 3; the mode is 3
  while 85's countdown runs;
- `84 0 2` twice: the cry at 11;
- `81`, then `84 0 30`, at once or after a wait, with no music: no countdown, and the cry 3 or 4 frames after 84;
- `84 0 0x8004` with 0x8004 at 5: the countdown is 0x8004, so the operand is read as it is.
About 2 min. usage: run.sh script_fade.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HOUSE_MUSIC = 1004
MUSIC, COUNTDOWN, MODE = 0x021BEB04, 0x021BEAF8, 0x02101DF0


def faded(nds: Nds, patch: bytes, frames: int = 200) -> tuple:
    """The frame of 84 (0 here), of the cry, and per frame from 84 on (countdown, music, mode)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen = [0], [], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 84): lambda a, n: log.append(("84", frame[0])),
             sc.CRY: lambda a, n: log.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    start = None
    for f in range(600):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        start = next((g for k, g in log if k == "84"), None)
        if start is not None:
            seen.append((nds.u32(COUNTDOWN), nds.u16(MUSIC), nds.u32(MODE)))
            if f >= start + frames or any(k == "cry" for k, _ in log):
                break
    for a in hooks:
        nds.hook("exec", a, None)
    cry = next((g for k, g in log if k == "cry"), None)
    return None if None in (start, cry) else cry - start, seen


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for f in (1, 2, 3, 30):
        gap, seen = faded(nds, words(84, 0, f))
        counts = [c for c, _, _ in seen]
        want = [f - (k + 1) // 2 for k in range(2 * f)] + [0]
        check(f"84 0 {f}", gap == 2 * f + 1 and counts[:2 * f + 1] == want and len({m for _, m, _ in seen}) == 1
              and seen[0][2] == 4 and seen[-1][2] == 2, (gap, counts[:8], seen[0][2], seen[-1][2]))
    for f in (2, 3):
        gap, seen = faded(nds, words(84, 0, f) + words(85, f))
        modes = sorted({m for _, _, m in seen})
        check(f"84 0 {f}, 85 {f}", gap == 4 * f + 3 and modes == [2, 3, 4], (gap, [c for c, _, _ in seen], modes))
    gap, seen = faded(nds, words(84, 0, 2) + words(84, 0, 2))
    check("84 0 2 twice", gap == 11, (gap, [c for c, _, _ in seen]))
    for name, patch in (("84 0 30", words(84, 0, 30)), ("a wait, 84 0 30", words(3, 30, 0x8004, 84, 0, 30))):
        gap, seen = faded(nds, words(81, HOUSE_MUSIC) + patch)
        check(f"81, {name}", gap in (3, 4) and not any(c or m for c, _, m in seen), (gap, seen[0]))
    gap, seen = faded(nds, words(40, 0x8004, 5) + words(84, 0, 0x8004), frames=8)
    check("84 0 0x8004 is raw", seen[0][0] == 0x8004, (gap, [c for c, _, _ in seen]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
