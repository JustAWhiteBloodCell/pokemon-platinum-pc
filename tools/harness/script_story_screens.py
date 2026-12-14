"""Commands 178, 167, 490, 491, 768 and 622 on a save with no Wi-Fi profile, no TV records and no cartridge
(script-commands/100-199.md, 400-499.md, 600-699.md and 700-799.md), from the house state of script_commands.py: the
test-bed script after 73 rewritten to the command, with 0x8000 set to 0x55 first and a cry of 0x8000 after; B is
pressed every 20 frames from frame 120 where the command opens a screen. Checked:
- `178 0 0x8000` gives 0 and the script goes on a frame after 73;
- `167 c 0x8000` gives 1 for c of 0, 1 and 2, a frame after 73;
- 490 and 491 open a screen and wait; after the B presses the script goes on with 0x8000 as it was;
- 768 goes on in 73's frame, 0x8000 as it was;
- `622 0x8000` gives 0 (no cartridge) and the script goes on a frame after 73.
About 1 min. usage: run.sh script_story_screens.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

KEPT = 0x55
FIRST_B = 120


def ran(nds: Nds, cmd: bytes, presses: bool) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        log.append(("73", frame[0]))
        patch = words(40, 0x8000, KEPT) + cmd + words(76, 0x8000, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(700 if presses else 120):
        frame[0] = f
        if f == 4:
            nds.hold()
        if presses and f >= FIRST_B and f % 20 == 0:
            nds.hold("b")
        elif presses and f >= FIRST_B and f % 20 == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "73"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    cases = [("178", words(178, 0, 0x8000), False, lambda v, d: v == 0 and d == 1)]
    cases += [(f"167 {c}", words(167, c, 0x8000), False, lambda v, d: v == 1 and d == 1) for c in (0, 1, 2)]
    cases += [(str(c), words(c), True, lambda v, d: v == KEPT and d is not None and d > FIRST_B) for c in (490, 491)]
    cases += [("768", words(768), False, lambda v, d: v == KEPT and d == 0)]
    cases += [("622", words(622, 0x8000), False, lambda v, d: v == 0 and d == 1)]
    failed = False
    for name, cmd, presses, want in cases:
        value, frames = ran(nds, cmd, presses)
        ok = want(value, frames)
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {name}: 0x8000 {value}, {frames} frames after 73", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
