"""Command 775 (script-commands/700-799.md), from the house state with the test-bed script of script_commands.py:
as 73 starts the Poffin case in RAM (block 0 + 0x52E8, 100 slots of 8 bytes, 0x1E at + 0 when free) is written with
the case's slots, and the script after 73 is rewritten to `775 0x4000` and a cry of 0x4000. Checked, for 0, 1, 3
(two ways), 40 and 100 slots filled: 0x4000 gets the free slots, 100 less those filled, wherever they are.
About 1 min. usage: run.sh script_poffin_count.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

CASE = 0x0227E1B0 + 0x52E8
SLOTS, SLOT, FREE = 100, 8, 0x1E
COUNT, CRY, ANSWER = 775, 76, 0x4000
POFFIN = bytes([3, 10, 0, 0, 5, 0, 20, 0])


def case(filled: list[int]) -> bytes:
    return b"".join(POFFIN if i in filled else bytes([FREE]) + bytes(SLOT - 1) for i in range(SLOTS))


def ran(nds: Nds, filled: list[int]) -> list:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = []

    def on73(a, n):
        nds.write(CASE, case(filled))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(COUNT, ANSWER) + words(CRY, ANSWER, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.append(nds.register("r0"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(120):
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False
    for filled in ([], [0], [0, 1, 2], [5, 50, 99], list(range(100)), list(range(40))):
        got = ran(nds, filled)
        ok = got == [SLOTS - len(filled)]
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {len(filled)} filled ({filled[:4]}...): cry {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
