"""Command 642, whether today is the player's birthday (script-commands/600-699.md, Command 642), from the house state
of script_commands.py: as the test-bed script's 73 starts, section 0's birth month and day (block 0 + 0xE and + 0xF)
and the clock record's month and day (u32s at block 0 + 0x18 and + 0x1C) are written, and the script after 73
rewritten to `642 0x8000` with 0x8000 set to 0x55 first and a cry of 0x8000. Checked: 1 when both match (12 April
on 12 April, 1 January on 1 January), 0 when the day or the month differs or the birth date is all 0, in 642's
frame.
usage: run.sh script_birthday.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
CASES = (((4, 12), (4, 12), 1), ((4, 12), (4, 13), 0), ((4, 12), (5, 12), 0), ((1, 1), (1, 1), 1),
         ((0, 0), (1, 1), 0), ((12, 31), (12, 31), 1))


def ran(nds: Nds, birth: tuple, today: tuple) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        log.append(("73", frame[0]))
        nds.write(BLOCK0 + 0xE, bytes(birth))
        nds.w32(BLOCK0 + 0x18, today[0])
        nds.w32(BLOCK0 + 0x1C, today[1])
        patch = words(40, 0x8000, 0x55) + words(642, 0x8000) + words(76, 0x8000, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        frame[0] = f
        if f == 4:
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
    failed = False
    for birth, today, want in CASES:
        got, frames = ran(nds, birth, today)
        ok = got == want and frames == 0
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: born {birth}, today {today}: {got}, {frames} frames after 73", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
