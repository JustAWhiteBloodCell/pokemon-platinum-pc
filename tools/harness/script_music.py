"""Command 80, playing a sequence as the field's music (script-commands/000-099.md, Command 80), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands and a cry, and
each frame the current music (u16 at 0x021BEB04) is read. Checked, each from a fresh load:
- `80 1098` and `80 1002` (both on player 1 by the archive): the current music is the sequence from 80's frame for
  the next 60 frames, and the cry comes in 80's frame;
- `40 0x8004 1098`, then `80 0x8004`: the operand is not read as a variable, the music stays the house's 1004;
- `80 1098`, then `190` to zone 411 or to the house's own 412: after the warp the current music is the zone's 1004.
About 1 min. usage: run.sh script_music.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CURRENT = 0x021BEB04
HOUSE_MUSIC = 1004


def played(nds: Nds, patch: bytes, after: int = 60) -> tuple:
    """The frames of 80 and of the cry, and the current music on each frame from the first on."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, music = [0], [], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 80): lambda a, n: log.append(("80", frame[0])),
             sc.CRY: lambda a, n: log.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        music.append(nds.u16(CURRENT))
        cry = next((g for k, g in log if k == "cry"), None)
        if cry is not None and f >= cry + after:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return next((g for k, g in log if k == "80"), None), next((g for k, g in log if k == "cry"), None), music


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for seq in (1098, 1002):
        start, cry, music = played(nds, words(80, seq))
        ok = start is not None and cry == start and music[start - 1] == HOUSE_MUSIC
        check(f"80 {seq}", ok and set(music[start:]) == {seq}, (start, cry, music[start - 1], set(music[start:])))
    start, cry, music = played(nds, words(40, 0x8004, 1098) + words(80, 0x8004))
    check("80 0x8004 with 0x8004 at 1098", cry == start and set(music) == {HOUSE_MUSIC}, (start, cry, set(music)))
    for zone in (411, 412):
        start, cry, music = played(nds, words(80, 1098) + words(190, zone, 0, 5, 6, 1), after=30)
        ok = start is not None and cry is not None and 1098 in music[start:cry]
        check(f"80 1098, then 190 to {zone}", ok and set(music[cry:]) == {HOUSE_MUSIC},
              (start, cry, music.index(HOUSE_MUSIC, start) if HOUSE_MUSIC in music[start:] else None))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
