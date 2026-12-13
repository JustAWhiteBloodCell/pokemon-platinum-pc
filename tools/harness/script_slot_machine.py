"""Command 615, a slot machine (script-commands/600-699.md, Command 615), from the house state of script_commands.py:
the test-bed script after 73 rewritten to `615 M` with 0x8000 set to 0x55 first and a cry of 0x8000 after. B is
pressed every 20 frames from frame 120. Checked for machines 0 and 3: the script waits at 615 until B, then goes on
about 42 frames after the first B; game record 1 (the trainer score, read as script_records.py reads it) has gone up
by 1, score event 5's point, and the coins (block 0 + 0x88) are as they were.
About 1 min. usage: run.sh script_slot_machine.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_records as sr  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

KEPT = 0x55
FIRST_B = 120
SLACK = 60  # frames after the first B within which the script must go on
COINS = 0x0227E1B0 + 0x88
SCORE = 1  # the game record of the trainer score, which 615's score event adds to


def ran(nds: Nds, machine: int) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    before = (sr.record(nds, SCORE), nds.u32(COINS))

    def on73(addr, size):
        patch = words(40, 0x8000, KEPT) + words(615, machine) + words(76, 0x8000, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: log.append((frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FIRST_B + 200):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f >= FIRST_B and f % 20 == 0:
            nds.hold("b")
        elif f >= FIRST_B and f % 20 == 4:
            nds.hold()
        nds.run(1)
        if log:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    after = (sr.record(nds, SCORE), nds.u32(COINS))
    at, value = log[0] if log else (None, None)
    return at, value, before, after


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False
    for machine in (0, 3):
        at, value, before, after = ran(nds, machine)
        ok = (at is not None and FIRST_B < at <= FIRST_B + SLACK and value == KEPT and after[0] == before[0] + 1 and after[1] == before[1])
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: machine {machine}: cry at {at}, 0x8000 {value}; score and coins "
              f"{before} then {after}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
