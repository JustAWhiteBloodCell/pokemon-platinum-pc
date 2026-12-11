"""Command 82, the zone's field music started again (script-commands/000-099.md, Command 82), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands, a 76 and a
cry. The current music is the u16 at 0x021BEB04 (sound slot 0x0A), slot 0x0B the u16 at 0x021BEB06, the sound mode
the word at 0x02101DF0. The handlers of 82 and 76 are hooked. Checked, each from a fresh load:
- as found the current music is 1004 (the house's), slot 0x0B 0 and the mode 2;
- `82`: 76 runs in 82's frame, and at the cry the current music is 1004, slot 0x0B 0 and the mode 1;
- with the current music set to 0 first, `82`: the same, the current music 1004 again;
- `84 0 2` then `82`: at the cry the same, 76 within a frame of 82;
- `81 0` then `82`: the current music is 0 and the mode 0 on the frames from 82's to the one before 76's, and 76
  runs 5 frames after 82 (82 reads the music's data from the card again, by the explainer's reading); then 1004 and
  mode 1.
About 1 min. usage: run.sh script_restart.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MUSIC, SLOT_B, MODE = 0x021BEB04, 0x021BEB06, 0x02101DF0


def ran(nds: Nds, patch: bytes, clear=False) -> tuple:
    """As 73 starts and at the cry: (current music, slot 0x0B, mode); the frames from 82 to 76; and (current music,
    mode) on each frame from 82's to the one before 76's."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen, rows = [0], [], [], []

    def look():
        return nds.u16(MUSIC), nds.u16(SLOT_B), nds.u32(MODE)

    def on73(addr, size):
        seen.append(look())
        if clear:
            nds.w16(MUSIC, 0)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def oncry(addr, size):
        seen.append(look())

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 82): lambda a, n: log.append(("82", frame[0])),
             sc.handler(nds, 76): lambda a, n: log.append(("76", frame[0])), sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(80):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(k == "82" for k, _ in log) and not any(k == "76" for k, _ in log):
            rows.append((nds.u16(MUSIC), nds.u32(MODE)))
        if len(seen) == 2:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((g for k, g in log if k == "82"), None)
    went = next((g for k, g in log if k == "76"), None)
    return seen, None if None in (start, went) else went - start, rows


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    played = (1004, 0, 1)
    seen, gap, _ = ran(nds, words(82))
    check("as found", seen[0] == (1004, 0, 2), seen[0])
    check("82", gap == 0 and seen[1] == played, (gap, seen[1]))
    seen, gap, _ = ran(nds, words(82), clear=True)
    check("82 with the current music 0", gap == 0 and seen[1] == played, (gap, seen[1]))
    seen, gap, _ = ran(nds, words(84, 0, 2) + words(82))
    check("84 0 2, 82", gap is not None and gap <= 1 and seen[1] == played, (gap, seen[1]))
    seen, gap, rows = ran(nds, words(81, 0) + words(82))
    check("81 0, 82", gap == 5 and seen[1] == played and rows and all(r == (0, 0) for r in rows), (gap, seen[1], rows))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
