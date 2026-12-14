"""The A press on furniture: the scripts the faced tile's behaviour starts besides the field moves' (field-movement.md,
Facing furniture), from the house state of script_commands.py as in field_facing.py: as the test-bed script's 73
starts, the script after it is rewritten to a warp (190) and 2, and A is pressed from frame 300 to 304. Which script
starts is told by the commands it runs, logged by hooks on their handlers in order: 44 (with its message), 96, 126,
170, 565 and 587; each case checks the first of them. Checked, each from a fresh load, within 300 frames:
- the PC (0x83, zone 6 at (12, 3)): facing up from below, 96, 587, then 44 0x20 (script 2018); from its left side,
  facing right, nothing;
- the town map on the wall (0x85, zone 6 at (13, 2)), facing up: 96 then 170 (script 2508);
- furniture: 0xE1 (zone 6 at (3, 3)) and 0xE0 (zone 9 at (18, 3)), facing up: 96, then 44 with message 2 and 0 (scripts 2502
  and 2500);
- the TV (0x86, zone 11 at (17, 7)), facing up: 96 then 565 (script 10100); from its left side, nothing. (Zone 5's
  0x86 tiles at (6, 3) and (7, 3) start nothing from below; not looked into.)
- the bike tile (0xDB, zone 223 at (30, 6)), facing up, with no Bicycle in the bag: 126 alone (script 2030).
About 20 s. usage: run.sh field_faced.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MESSAGE = 44
WATCHED = (MESSAGE, 96, 126, 170, 565, 587)


def started(nds: Nds, warp: tuple) -> list:
    """The watched commands the A press runs, in order; 44 as (44, its message)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    rewritten, ran = [], []
    pressed = []  # set once A is pressed: commands before it are the test-bed script's

    def on73(addr, size):
        if rewritten:
            return
        rewritten.append(1)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, *warp) + words(2))

    def watch(command):
        def hook(addr, size):
            if not pressed:
                return
            if command == MESSAGE:
                ran.append((MESSAGE, nds.u8(nds.u32(nds.register("r0") + 8))))
            else:
                ran.append(command)
        return hook

    hooks = {sc.handler(nds, 73): on73} | {sc.handler(nds, c): watch(c) for c in WATCHED}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(296)
    pressed.append(1)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(100)
    for a in hooks:
        nds.hook("exec", a, None)
    return ran


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    up, right = 0, 3
    cases = [
        ("PC from below", (6, 0, 12, 4, up), [96, 587, (MESSAGE, 0x20)]),
        ("PC from the side", (6, 0, 11, 3, right), []),
        ("town map", (6, 0, 13, 3, up), [96, 170]),
        ("furniture 0xE1", (6, 0, 3, 4, up), [96, (MESSAGE, 2)]),
        ("furniture 0xE0", (9, 0, 18, 4, up), [96, (MESSAGE, 0)]),
        ("TV from below", (11, 0, 17, 8, up), [96, 565]),
        ("TV from the side", (11, 0, 16, 7, right), []),
        ("bike tile, no Bicycle", (223, 0, 30, 7, up), [126]),
    ]
    results = []
    for name, warp, want in cases:
        got = started(nds, warp)
        ok = got[:len(want)] == want if want else got == []
        results.append(ok)
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
